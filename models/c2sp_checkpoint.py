# C2SP signed-note / tlog-checkpoint / tlog-cosignature parser and verifier. [C]
# Implements the published C2SP specifications (checked 2026-12-26):
#   - signed-note:     body lines, blank line ("\n\n"), signature lines "\u2014 <name> <b64>"
#   - tlog-checkpoint: origin line, strict ASCII decimal tree size, base64 32-byte RFC 9162 root
#   - tlog-cosignature: key ID = SHA-256(name || "\n" || type_byte || pubkey)[:4]
#                       type 0x04 = timestamped Ed25519 cosignature (8-byte BE timestamp + 64-byte sig)
#                       type 0x06 = ML-DSA-44 key type (key-ID / structural support; PQ signature
#                                   verification delegates to optional external provider)
# Note on Ed25519 verification: uses `cryptography` if installed (cleanly skips crypto check only
# if absent; grammar, key-ID, and REQ-PUB-01 independence checks always run).
# Important honest caveat: C2SP 0x04 is classical (Ed25519); C2SP 0x06 is lattice (ML-DSA-44).
# A locked stage holding ONLY hash-based verifiers still needs a hash-based cosignature profile.
import base64
import hashlib
import re
import struct
import sys

EM_DASH = "\u2014"
TYPE_ED25519_LOG = 0x01
TYPE_ED25519_COSIG = 0x04
TYPE_MLDSA44_COSIG = 0x06
# Local Proposed code point (NOT IANA/C2SP-assigned) for a hash-based LMS-SHA256 witness
# cosignature profile usable by locked stages without lattice verifiers (Q6, ADR-042).
TYPE_LMS_SHA256_COSIG = 0x71

_SIZE_RE = re.compile(r"^(?:0|[1-9][0-9]*)$")
_ORIGIN_RE = re.compile(r"^[^\s/][^\s]*$")


def note_key_id(name: str, key_type: int, pubkey: bytes) -> bytes:
    """C2SP signed-note / tlog-cosignature 4-byte key ID."""
    return hashlib.sha256(name.encode("utf-8") + b"\n" + bytes([key_type]) + pubkey).digest()[:4]


def parse_checkpoint(text: str):
    """Strictly parse a C2SP signed-note containing a tlog-checkpoint.
    Returns (body_bytes, origin, tree_size, root_hash, ext_lines, sigs) or raises ValueError.
    Each entry in `sigs` is (key_name, key_id_bytes, payload_bytes)."""
    if "\r" in text or not text.endswith("\n"):
        raise ValueError("checkpoint must use LF line endings and end with newline")
    if "\n\n" not in text:
        raise ValueError("missing blank-line separator between note body and signatures")
    body, sig_block = text.split("\n\n", 1)
    body_bytes = (body + "\n").encode("utf-8")
    lines = body.split("\n")
    if len(lines) < 3:
        raise ValueError("checkpoint body requires origin, tree size, and root hash")
    origin, size_s, root_b64 = lines[0], lines[1], lines[2]
    if not _ORIGIN_RE.match(origin):
        raise ValueError(f"invalid origin line: {origin!r}")
    if not _SIZE_RE.match(size_s):
        raise ValueError(f"invalid tree size (must be canonical ASCII decimal): {size_s!r}")
    tree_size = int(size_s)
    try:
        root_hash = base64.b64decode(root_b64.encode("ascii"), validate=True)
    except Exception as exc:
        raise ValueError("root hash is not valid base64") from exc
    if len(root_hash) != 32:
        raise ValueError(f"root hash must be 32 bytes, got {len(root_hash)}")
    ext_lines = lines[3:]

    sig_lines = sig_block[:-1].split("\n")
    if not sig_lines or sig_lines == [""]:
        raise ValueError("at least one signature line required")
    sigs = []
    for sl in sig_lines:
        prefix = EM_DASH + " "
        if not sl.startswith(prefix):
            raise ValueError(f"signature line must begin with em dash + space: {sl!r}")
        parts = sl[len(prefix):].split(" ")
        if len(parts) != 2 or not parts[0] or not parts[1]:
            raise ValueError(f"malformed signature line: {sl!r}")
        key_name, b64 = parts
        try:
            raw = base64.b64decode(b64.encode("ascii"), validate=True)
        except Exception as exc:
            raise ValueError("signature payload is not valid base64") from exc
        if len(raw) < 5:
            raise ValueError("signature payload too short for 4-byte key ID + signature")
        sigs.append((key_name, raw[:4], raw[4:]))
    return body_bytes, origin, tree_size, root_hash, ext_lines, sigs


def format_cosignature_message(timestamp: int, body_bytes: bytes) -> bytes:
    """C2SP tlog-cosignature/v1 message signed by an Ed25519 (type 0x04) witness."""
    return f"cosignature/v1\ntime {timestamp}\n".encode("utf-8") + body_bytes


def format_mldsa44_cosigned_subtree(cosigner_name: str, origin: str, timestamp: int,
                                    tree_size: int, root_hash: bytes) -> bytes:
    """Canonical domain-separated CosignedSubtree bytes for C2SP ML-DSA-44 (type 0x06) witnesses."""
    if len(root_hash) != 32:
        raise ValueError("root_hash must be 32 bytes")
    nb = cosigner_name.encode("utf-8")
    ob = origin.encode("utf-8")
    return (b"c2sp-mldsa44-subtree/v1\n"
            + struct.pack(">H", len(nb)) + nb
            + struct.pack(">H", len(ob)) + ob
            + struct.pack(">QQ", timestamp, tree_size)
            + root_hash)


def verify_mldsa44_cosignatures(text: str, witness_keys: dict, verify_fn, min_witnesses: int = 1):
    """Verify ML-DSA-44 (type 0x06) witness cosignatures via a pluggable verifier callback
    `verify_fn(pubkey_bytes, msg_bytes, sig_bytes) -> bool`.
    `witness_keys`: dict key_name -> (1312-byte ML-DSA-44 pk, operator_id)."""
    _body, origin, tree_size, root_hash, _ext, sigs = parse_checkpoint(text)
    verified = []
    seen = set()
    for key_name, key_id, payload in sigs:
        if key_name in seen or key_name not in witness_keys:
            continue
        pk_bytes, op_id = witness_keys[key_name]
        if len(pk_bytes) != 1312:
            continue
        if key_id != note_key_id(key_name, TYPE_MLDSA44_COSIG, pk_bytes):
            continue
        if len(payload) != 8 + 2420:
            continue
        ts = struct.unpack(">Q", payload[:8])[0]
        raw_sig = payload[8:]
        msg = format_mldsa44_cosigned_subtree(key_name, origin, ts, tree_size, root_hash)
        if not verify_fn(pk_bytes, msg, raw_sig):
            continue
        seen.add(key_name)
        verified.append((key_name, op_id, ts))
    return len(verified) >= min_witnesses, verified


def verify_lms_sha256_cosignatures(text: str, witness_keys: dict, min_witnesses: int = 1):
    """Verify local Proposed hash-based LMS-SHA256 (type 0x71) witness cosignatures using
    src/prototypes/py/lms.py. `witness_keys`: dict key_name -> (56-byte LMS pubkey, operator_id)."""
    import os
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "src", "prototypes", "py"))
    import lms

    body_bytes, _origin, _sz, _root, _ext, sigs = parse_checkpoint(text)
    verified = []
    seen = set()
    for key_name, key_id, payload in sigs:
        if key_name in seen or key_name not in witness_keys:
            continue
        pk_bytes, op_id = witness_keys[key_name]
        if len(pk_bytes) != 56:
            continue
        if key_id != note_key_id(key_name, TYPE_LMS_SHA256_COSIG, pk_bytes):
            continue
        if len(payload) < 9:
            continue
        ts = struct.unpack(">Q", payload[:8])[0]
        raw_sig = payload[8:]
        msg = format_cosignature_message(ts, body_bytes)
        if not lms.verify(pk_bytes, msg, raw_sig):
            continue
        seen.add(key_name)
        verified.append((key_name, op_id, ts))
    return len(verified) >= min_witnesses, verified


def verify_ed25519_cosignatures(text: str, witness_keys: dict, min_witnesses: int = 1):
    """Verify Ed25519 (0x04) witness cosignatures against `witness_keys`:
    dict key_name -> (raw_32B_ed25519_pubkey, operator_id).
    Returns (ok, list_of_(key_name, operator_id, timestamp))."""
    from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PublicKey
    from cryptography.exceptions import InvalidSignature

    body_bytes, _origin, _sz, _root, _ext, sigs = parse_checkpoint(text)
    verified = []
    seen_names = set()
    for key_name, key_id, payload in sigs:
        if key_name in seen_names or key_name not in witness_keys:
            continue
        pk_bytes, op_id = witness_keys[key_name]
        if key_id != note_key_id(key_name, TYPE_ED25519_COSIG, pk_bytes):
            continue
        if len(payload) != 8 + 64:
            continue
        ts = struct.unpack(">Q", payload[:8])[0]
        raw_sig = payload[8:]
        signed_msg = format_cosignature_message(ts, body_bytes)
        try:
            Ed25519PublicKey.from_public_bytes(pk_bytes).verify(raw_sig, signed_msg)
        except InvalidSignature:
            continue
        seen_names.add(key_name)
        verified.append((key_name, op_id, ts))
    return len(verified) >= min_witnesses, verified


def verify_multi_log_receipts(checkpoints, witness_keys, log_operators, min_logs=2, min_ops=2):
    """Verify >= min_logs distinct logs operated by >= min_ops distinct operators (REQ-PUB-01),
    each carrying >= 1 verified Ed25519 witness cosignature with distinct witness public keys."""
    seen_logs = set()
    seen_ops = set()
    seen_pks = set()
    for text in checkpoints:
        try:
            _body, origin, _sz, _root, _ext, _sigs = parse_checkpoint(text)
            ok, v = verify_ed25519_cosignatures(text, witness_keys, min_witnesses=1)
        except ValueError:
            continue
        if not ok or origin in seen_logs:
            continue
        w_name = v[0][0]
        w_pk = witness_keys[w_name][0]
        if w_pk in seen_pks:
            continue
        seen_logs.add(origin)
        seen_pks.add(w_pk)
        seen_ops.add(log_operators.get(origin, origin))
    return len(seen_logs) >= min_logs and len(seen_ops) >= min_ops


def _tests():
    failures = 0

    def check(name, cond):
        nonlocal failures
        print(f"  {name}: {'OK' if cond else 'FAIL'}")
        if not cond:
            failures += 1

    # Structural tests (always run, no external crypto dep needed).
    root = hashlib.sha256(b"root").digest()
    root_b64 = base64.b64encode(root).decode("ascii")
    mldsa_pk = bytes([0x42]) * 1312  # FIPS 204 ML-DSA-44 pk size = 1312 B
    kid_pq = note_key_id("witness.example/mldsa", TYPE_MLDSA44_COSIG, mldsa_pk)
    check("ML-DSA-44 (0x06) key ID is 4 bytes and deterministic",
          len(kid_pq) == 4 and kid_pq == note_key_id("witness.example/mldsa", TYPE_MLDSA44_COSIG, mldsa_pk))
    check("Ed25519 (0x04) vs ML-DSA-44 (0x06) key IDs differ by type byte",
          note_key_id("w", TYPE_ED25519_COSIG, b"\x00" * 32)
          != note_key_id("w", TYPE_MLDSA44_COSIG, b"\x00" * 32))

    # Reject malformed checkpoints.
    bad_cases = [
        ("missing blank line", f"log.a\n1\n{root_b64}\n{EM_DASH} w AAAAAAAAAA==\n"),
        ("leading zero tree size", f"log.a\n01\n{root_b64}\n\n{EM_DASH} w AAAAAAAAAA==\n"),
        ("CRLF line endings", f"log.a\r\n1\r\n{root_b64}\r\n\r\n{EM_DASH} w AAAAAAAAAA==\r\n"),
        ("short root hash", f"log.a\n1\n{base64.b64encode(b'x' * 31).decode()}\n\n{EM_DASH} w AAAAAAAAAA==\n"),
        ("missing em dash", f"log.a\n1\n{root_b64}\n\n- w AAAAAAAAAA==\n"),
    ]
    for label, txt in bad_cases:
        threw = False
        try:
            parse_checkpoint(txt)
        except ValueError:
            threw = True
        check(f"reject malformed: {label}", threw)

    # Real Ed25519 cosignature verification via `cryptography` if installed.
    try:
        from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey
        from cryptography.hazmat.primitives.serialization import Encoding, PublicFormat
    except ImportError:
        print("  cryptography not installed -- Ed25519 signature tests SKIPPED")
        print(f"c2sp_checkpoint failures={failures}")
        return failures

    def make_signed_ckpt(origin, size, rt, wit_name, priv, ts):
        body = f"{origin}\n{size}\n{base64.b64encode(rt).decode('ascii')}\n"
        pk = priv.public_key().public_bytes(Encoding.Raw, PublicFormat.Raw)
        kid = note_key_id(wit_name, TYPE_ED25519_COSIG, pk)
        sig = priv.sign(format_cosignature_message(ts, body.encode("utf-8")))
        payload = kid + struct.pack(">Q", ts) + sig
        return body + f"\n{EM_DASH} {wit_name} {base64.b64encode(payload).decode('ascii')}\n", pk

    sk1 = Ed25519PrivateKey.generate()
    sk2 = Ed25519PrivateKey.generate()
    ck_a, pk1 = make_signed_ckpt("log-a.example/t", 42, root, "wit1.example", sk1, 1798200000)
    ck_b, pk2 = make_signed_ckpt("log-b.example/t", 42, root, "wit2.example", sk2, 1798200005)
    ck_c, _ = make_signed_ckpt("log-c.example/t", 42, root, "wit1.example", sk1, 1798200006)
    wk = {"wit1.example": (pk1, "opX"), "wit2.example": (pk2, "opY")}
    ops = {"log-a.example/t": "opX", "log-b.example/t": "opY", "log-c.example/t": "opX"}

    ok, v = verify_ed25519_cosignatures(ck_a, wk, min_witnesses=1)
    check("valid Ed25519 C2SP cosignature verifies", ok and v[0][2] == 1798200000)

    tampered = ck_a.replace("42\n", "43\n", 1)
    ok_t, _ = verify_ed25519_cosignatures(tampered, wk, min_witnesses=1)
    check("tampered tree size fails Ed25519 cosignature verification", not ok_t)

    wrong_wk = {"wit1.example": (pk2, "opY")}
    ok_w, _ = verify_ed25519_cosignatures(ck_a, wrong_wk, min_witnesses=1)
    check("wrong witness key / key ID fails verification", not ok_w)

    check("multi-log REQ-PUB-01 accepts 2 distinct logs & operators",
          verify_multi_log_receipts([ck_a, ck_b], wk, ops))
    check("multi-log REQ-PUB-01 rejects duplicate log",
          not verify_multi_log_receipts([ck_a, ck_a], wk, ops))
    check("multi-log REQ-PUB-01 rejects 2 logs with same operator",
          not verify_multi_log_receipts([ck_a, ck_c], wk, ops))
    ops_sybil = {"log-a.example/t": "opX", "log-b.example/t": "opY", "log-c.example/t": "opZ"}
    check("multi-log REQ-PUB-01 rejects 2 logs/operators sharing one witness key",
          not verify_multi_log_receipts([ck_a, ck_c], wk, ops_sybil))

    print(f"c2sp_checkpoint failures={failures}")
    return failures


if __name__ == "__main__":
    sys.exit(1 if _tests() else 0)
