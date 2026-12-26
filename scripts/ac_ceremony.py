#!/usr/bin/env python3
"""ac-ceremony (item 32, 50-things list; ADR-017/D-33): a small, real, runnable tool that captures
a custody graph (who holds which key, in which HSM, wrapped by what) and emits the T2
label-declaration record that ADR-017 says labels must come from, instead of hand-written labels.

What this is: a working reference tool matching the CDDL `label-declaration` object already
specified in docs/specifications/wire-format-vectors.md, built on the SAME canonical CBOR encoder
as models/wire_format.py (so a ceremony record and a transition-bundle are byte-compatible, not two
incompatible formats). "Signing" here is a placeholder HMAC-SHA256 under a ceremony key, clearly
labelled as such -- this tool does not implement or claim a real multi-party signature scheme; the
real `ac-ceremony` (roadmap, Phase 1/2) would use the project's actual LMS/ML-DSA providers, not a
tool built by this session. What IS real: the custody-graph digest, the canonical encoding, and the
replay property (item 32's "done when").

Usage:
    python3 ac_ceremony.py capture custody_graph.json ceremony_key.hex > ceremony_record.cbor.hex
    python3 ac_ceremony.py replay ceremony_record.cbor.hex ceremony_key.hex
"""
import sys, os, json, hmac, hashlib, binascii

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "models"))
from wire_format import encode_canonical

LOCKED_LABEL_BITS = {"group": (16, 8), "site": (24, 4), "infra": (28, 3)}  # (shift, width) per mathematical-foundations.md 3.1

def custody_graph_digest(graph):
    """graph: list of {holder, key_id, hsm, wrapped_by, labels: {kind: value}}. Canonical CBOR
    encode, then SHA-256 -- this IS the "evidence-backed" part: the digest is reproducible by
    anyone given the same graph, not asserted out of band."""
    canon = encode_canonical(graph)
    return hashlib.sha256(canon).digest(), canon

def detect_shared_dependencies(graph):
    """Surface undeclared common-cause dependencies across distinct custody groups:
    shared HSM model/instance, shared wrapping key, or duplicate key_id. Returns a dict mapping
    dependency key -> sorted list of holder/key_id entries sharing it across >=2 groups."""
    by_dep = {}
    for i, entry in enumerate(graph):
        grp = entry.get("labels", {}).get("group")
        ident = entry.get("key_id", f"atom{i}")
        for field in ("hsm", "wrapped_by", "key_id"):
            val = entry.get(field)
            if not val:
                continue
            by_dep.setdefault((field, val), []).append((grp, ident))
    shared = {}
    for (field, val), members in sorted(by_dep.items()):
        distinct_groups = {g for g, _ in members}
        if field == "key_id" and len(members) > 1:
            shared[f"{field}:{val}"] = sorted(ident for _, ident in members)
        elif len(distinct_groups) >= 2:
            shared[f"{field}:{val}"] = sorted(ident for _, ident in members)
    return shared

def derive_label_declaration(graph, digest):
    """Builds the label-declaration object per docs/specifications/wire-format-vectors.md's CDDL:
    {1: [atom-decl...], 2: {label_name: bit_index}, 3: [out-of-scope pairs], 4: custody-graph-digest}.
    Encodes group/site/infra labels as BITMASKS (1 << idx) within their assigned bit ranges.
    Assumption labels (family:*) are intentionally EXCLUDED from declared_bits (REQ-EVD-02 / ADR-002:
    assumption bits are derived by the device from verifier alg_id, never caller-declared)."""
    atom_decls = []
    label_names = {}
    next_bit = {k: 0 for k in LOCKED_LABEL_BITS}
    for i, entry in enumerate(graph):
        kind = 1  # SIG, matching ac_labels_valid's convention (kind 1 = SIG)
        declared_bits = 0
        for label_kind, value in sorted(entry.get("labels", {}).items()):
            if label_kind not in LOCKED_LABEL_BITS:
                # Assumption/family labels must come from device verifier descriptor (alg_id), not declared bits.
                continue
            shift, width = LOCKED_LABEL_BITS[label_kind]
            name = f"{label_kind}:{value}"
            if name not in label_names:
                idx = next_bit[label_kind]
                if idx >= width:
                    raise ValueError(f"too many distinct {label_kind} labels (max {width})")
                label_names[name] = shift + idx
                next_bit[label_kind] += 1
            declared_bits |= 1 << label_names[name]
        alg_id = int(entry.get("alg_id", 0))
        atom_decls.append({1: kind, 2: alg_id, 3: declared_bits, 4: digest})
    return {1: atom_decls, 2: label_names, 3: [], 4: digest}

def sign_placeholder(data, key):
    """NOT a real signature scheme -- HMAC-SHA256 placeholder, explicitly labelled. The real tool
    would use this project's own LMS/ML-DSA verify-only providers (see models/pqc_conformance.py
    for maintained implementations already integrated elsewhere in this repo)."""
    return hmac.new(key, data, hashlib.sha256).digest()

def capture(graph_path, key_path):
    graph = json.load(open(graph_path))
    key = binascii.unhexlify(open(key_path).read().strip())
    digest, canon_graph = custody_graph_digest(graph)
    decl = derive_label_declaration(graph, digest)
    decl_bytes = encode_canonical(decl)
    sig = sign_placeholder(decl_bytes, key)
    record = {1: decl, 2: sig, 3: canon_graph}   # {declaration, placeholder-sig, raw graph for replay}
    return encode_canonical(record)

def replay(record_hex, key_path):
    import cbor2  # only needed for replay's decode step; capture doesn't need it
    key = binascii.unhexlify(open(key_path).read().strip())
    record = cbor2.loads(binascii.unhexlify(record_hex))
    decl, sig, canon_graph = record[1], record[2], record[3]
    graph = cbor2.loads(canon_graph)
    digest, recomputed_canon = custody_graph_digest(graph)
    recomputed_decl = derive_label_declaration(graph, digest)
    decl_bytes = encode_canonical(recomputed_decl)
    sig_ok = hmac.compare_digest(sign_placeholder(decl_bytes, key), sig)
    labels_match = (recomputed_decl == decl)
    return sig_ok, labels_match, recomputed_decl

def _tests():
    import tempfile
    failures = 0
    def check(name, cond):
        nonlocal failures
        print(f"  {name}: {'OK' if cond else 'FAIL'}")
        if not cond: failures += 1

    graph = [
        {"holder": "OEM-HSM-1", "key_id": "oem1", "hsm": "Thales-nShield", "wrapped_by": "KEK-A",
         "labels": {"group": "OEM", "family": "H1"}},
        {"holder": "OWN-HSM-1", "key_id": "own1", "hsm": "AWS-CloudHSM", "wrapped_by": "KEK-B",
         "labels": {"group": "OWN", "family": "H2"}},
    ]
    key = os.urandom(32)
    with tempfile.TemporaryDirectory() as d:
        gpath, kpath = os.path.join(d, "g.json"), os.path.join(d, "k.hex")
        json.dump(graph, open(gpath, "w"))
        open(kpath, "w").write(key.hex())

        record_bytes = capture(gpath, kpath)
        check("A: capture produces a nonempty canonical record", len(record_bytes) > 0)

        # F: label encoding uses bitmasks in the right field ranges and excludes family:* (REQ-EVD-02)
        dg, _ = custody_graph_digest(graph)
        decl_obj = derive_label_declaration(graph, dg)
        b0, b1 = decl_obj[1][0][3], decl_obj[1][1][3]
        check("F: group labels are distinct non-zero bitmasks in bits 16..23 (no family leakage)",
              ((b0 >> 16) & 0xff) != 0 and ((b1 >> 16) & 0xff) != 0 and b0 != b1
              and (b0 & 0xffff) == 0 and (b1 & 0xffff) == 0
              and "family:H1" not in decl_obj[2] and "family:H2" not in decl_obj[2])
        # G: shared HSM / wrapping-key detection across distinct custody groups
        shared_graph = [
            {"holder": "OEM-1", "key_id": "k1", "hsm": "VendorX", "wrapped_by": "KEK-S", "labels": {"group": "OEM"}},
            {"holder": "OWN-1", "key_id": "k2", "hsm": "VendorX", "wrapped_by": "KEK-S", "labels": {"group": "OWN"}},
        ]
        sh = detect_shared_dependencies(shared_graph)
        check("G: shared HSM and wrapping key across distinct groups detected",
              "hsm:VendorX" in sh and "wrapped_by:KEK-S" in sh and not detect_shared_dependencies(graph))
        # H: overflow beyond group field capacity (8 bits) raises ValueError instead of colliding
        over_graph = [{"holder": f"H{i}", "key_id": f"k{i}", "labels": {"group": f"G{i}"}} for i in range(9)]
        overflow_rejected = False
        try:
            derive_label_declaration(over_graph, dg)
        except ValueError:
            overflow_rejected = True
        check("H: more than 8 distinct group labels rejected (no silent bit collision)", overflow_rejected)

        try:
            import cbor2
            sig_ok, labels_match, decl = replay(record_bytes.hex(), kpath)
            check("B: replayed signature verifies against the same key", sig_ok)
            check("C: replayed label declaration EXACTLY matches the original (item 32's 'done when')",
                  labels_match)

            wrong_key = os.path.join(d, "wrong.hex")
            open(wrong_key, "w").write(os.urandom(32).hex())
            sig_ok2, _, _ = replay(record_bytes.hex(), wrong_key)
            check("D: replay with the WRONG key fails signature verification", not sig_ok2)

            tampered_graph = [dict(graph[0], labels={"group": "OEM", "family": "H2"}), graph[1]]
            gpath2 = os.path.join(d, "g2.json")
            json.dump(tampered_graph, open(gpath2, "w"))
            record2 = capture(gpath2, kpath)
            check("E: a different custody graph produces a different canonical record",
                  record2 != record_bytes)
        except ImportError:
            print("  cbor2 not installed -- replay-dependent checks B/C/D SKIPPED (pip install cbor2)")

    print(f"ac_ceremony failures={failures}")
    return failures

if __name__ == "__main__":
    if len(sys.argv) >= 2 and sys.argv[1] == "capture":
        sys.stdout.write(capture(sys.argv[2], sys.argv[3]).hex() + "\n")
    elif len(sys.argv) >= 2 and sys.argv[1] == "replay":
        ok, match, decl = replay(sys.argv[2], sys.argv[3])
        print(f"signature_ok={ok} labels_match={match}")
        sys.exit(0 if (ok and match) else 1)
    elif len(sys.argv) >= 2 and sys.argv[1] == "test":
        sys.exit(1 if _tests() else 0)
    else:
        print(__doc__)
        sys.exit(2)
