# End-to-end real-crypto integration test:
#   Python RFC 8554 LMS-SHA256 keys (src/prototypes/py/lms.py)
#   + RFC 9162 Merkle trees/inclusion proofs (models/merkle_inclusion.py)
#   + canonical CBOR AC1 bundle (models/wire_format.py)
#   -> C strict CBOR decoder (src/ac_cbor.c)
#   -> C W2 evidence boundary with real LMS-SHA256 provider (src/ac_evidence.c + src/ac_provider_lms.c)
#   -> C W1 pure step kernel (src/ac_step.c). [C]
import hashlib
import os
import struct
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "..", "src", "prototypes", "py"))

import lms
import step_model as sm
from hash_chain import domain_hash
from merkle_inclusion import inclusion_proof, tree_head
from wire_format import ac1_bundle, ac1_receipt, encode_canonical


def encode_ckpt(log_id, op_id, tree_size, root_hash):
    return b"AC1_CKPT" + struct.pack(">IIQ", log_id, op_id, tree_size) + root_hash


def canonical_tx(kind, action, evidence, atom, bundle, tier, digest, table=0):
    return (bytes([kind, action, evidence, atom, bundle, tier]) + digest
            + b"".join(((table >> (32 * i)) & 0xffffffff).to_bytes(4, "little") for i in range(8)))


def main():
    exe = os.path.join(HERE, "lms_e2e_test")
    # Deterministic seeds for reproducibility (RFC 8554 H5/W4 = fast).
    keys = [lms.LmsKey(h=5, w=4, I=bytes([0x10 + i]) * 16, seed=bytes([0x30 + i]) * 32) for i in range(6)]
    log1 = lms.LmsKey(h=5, w=4, I=bytes([0x71]) * 16, seed=bytes([0x81]) * 32)
    log2 = lms.LmsKey(h=5, w=4, I=bytes([0x72]) * 16, seed=bytes([0x82]) * 32)

    proc = subprocess.Popen([exe], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
    for k in keys:
        proc.stdin.write(k.pub().hex() + "\n")
    proc.stdin.flush()
    head_hex = proc.stdout.readline().strip()
    head = bytes.fromhex(head_hex)
    assert len(head) == 32, f"bad genesis head: {head_hex}"

    # Build a real ACTIVATE_IMAGE transition authorised by OEM1 (0) + OWN2 (3) + WIT (7) = 0x89.
    digest = bytes([0x5A]) * 32
    tx = canonical_tx(sm.MSG_PROPOSE_TX, sm.ACTIVATE, 0x89, 0, 1, 0, digest)
    link_hash = domain_hash(b"AC1_ACTIVATE_IMAGE", head, tx)
    tbs = domain_hash(b"AC1_TBS", link_hash, b"")

    sig0 = keys[0].sign(tbs, q=0)
    sig3 = keys[3].sign(tbs, q=0)

    # Real 3-leaf unbalanced RFC 9162 trees in two independent logs (leaf 1 is our transition).
    leaves = [b"prior-entry", link_hash, b"later-entry"]
    root1 = tree_head(leaves)
    _, sz1, path1 = inclusion_proof(leaves, 1)
    ckpt1 = encode_ckpt(1, 100, sz1, root1)
    lsig1 = log1.sign(ckpt1, q=0)

    leaves2 = [b"other-0", b"other-1", link_hash, b"other-3", b"other-4"]
    root2 = tree_head(leaves2)
    _, sz2, path2 = inclusion_proof(leaves2, 2)
    ckpt2 = encode_ckpt(2, 200, sz2, root2)
    lsig2 = log2.sign(ckpt2, q=0)

    evd = [[0, keys[0].pub(), sig0], [3, keys[3].pub(), sig3]]
    r1 = ac1_receipt(1, 100, 1, sz1, root1, path1, ckpt1, log1.pub(), lsig1)
    r2 = ac1_receipt(2, 200, 2, sz2, root2, path2, ckpt2, log2.pub(), lsig2)

    valid_bytes = encode_canonical(ac1_bundle(tx, b"image-meta", evd, [r1, r2]))

    # Negative 1: tampered LMS signature byte
    bad_sig0 = bytearray(sig0); bad_sig0[20] ^= 0x01
    bad_sig_bytes = encode_canonical(ac1_bundle(tx, b"image-meta", [[0, keys[0].pub(), bytes(bad_sig0)], evd[1]], [r1, r2]))

    # Negative 2: only 1 log receipt (violates REQ-PUB-01)
    one_log_bytes = encode_canonical(ac1_bundle(tx, b"image-meta", evd, [r1]))

    # Negative 3: tampered RFC 9162 audit path
    bad_path = list(path1); bad_path[0] = bytes([bad_path[0][0] ^ 0xFF]) + bad_path[0][1:]
    r1_bad = ac1_receipt(1, 100, 1, sz1, root1, bad_path, ckpt1, log1.pub(), lsig1)
    bad_path_bytes = encode_canonical(ac1_bundle(tx, b"image-meta", evd, [r1_bad, r2]))

    # Negative 4: Sybil log using log1's key under a different log_id and operator_id
    ckpt_sybil = encode_ckpt(99, 999, sz2, root2)
    lsig_sybil = log1.sign(ckpt_sybil, q=1)
    r_sybil = ac1_receipt(99, 999, 2, sz2, root2, path2, ckpt_sybil, log1.pub(), lsig_sybil)
    sybil_bytes = encode_canonical(ac1_bundle(tx, b"image-meta", evd, [r1, r_sybil]))

    # Negative 5: trailing byte appended to valid canonical CBOR
    trailing_bytes = valid_bytes + b"\x00"

    cases = [
        ("tampered LMS signature refused", bad_sig_bytes, "ST=-2 UNCHANGED=1 SEQ=0"),
        ("single-log receipt refused (REQ-PUB-01)", one_log_bytes, "ST=-2 UNCHANGED=1 SEQ=0"),
        ("tampered RFC 9162 audit path refused", bad_path_bytes, "ST=-2 UNCHANGED=1 SEQ=0"),
        ("Sybil log key refused", sybil_bytes, "ST=-2 UNCHANGED=1 SEQ=0"),
        ("trailing CBOR byte refused", trailing_bytes, "CBOR=-5"),
        ("valid real LMS+RFC9162+CBOR bundle accepted", valid_bytes, "ST=0 UNCHANGED=0 SEQ=1"),
    ]

    failures = 0
    for label, blob, expect in cases:
        proc.stdin.write(blob.hex() + "\n")
        proc.stdin.flush()
        got = proc.stdout.readline().strip()
        ok = got == expect
        print(f"  {label:46s} got={got!r} {'OK' if ok else 'FAIL (want ' + repr(expect) + ')'}")
        if not ok:
            failures += 1

    proc.stdin.close()
    rc = proc.wait()
    if rc != 0:
        print(f"  lms_e2e_test exited {rc}")
        failures += 1
    print(f"lms_e2e_check failures={failures}")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
