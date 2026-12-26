# Differential check of src/ac_evidence.c's iterative RFC 9162 verifier against
# models/merkle_inclusion.py across balanced, unbalanced, single-leaf, and tampered trees. [C]
import os
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from merkle_inclusion import inclusion_proof, tree_head


def main():
    exe = os.path.join(os.path.dirname(os.path.abspath(__file__)), "evidence_test")
    lines = []
    expected = []

    for sz in (1, 2, 3, 5, 7, 8, 13, 16, 31, 32):
        leaves = [f"leaf-{sz}-{i}".encode() for i in range(sz)]
        root = tree_head(leaves)
        for idx in range(sz):
            lh, n, path = inclusion_proof(leaves, idx)
            p_str = " ".join(p.hex() for p in path)
            lines.append(f"{lh.hex()} {idx} {n} {root.hex()} {len(path)}" + (f" {p_str}" if p_str else ""))
            expected.append(0)

            # Negative: wrong leaf hash
            bad_lh = bytes([lh[0] ^ 0x01]) + lh[1:]
            lines.append(f"{bad_lh.hex()} {idx} {n} {root.hex()} {len(path)}" + (f" {p_str}" if p_str else ""))
            expected.append(-1)

            # Negative: wrong root
            bad_rt = bytes([root[0] ^ 0x80]) + root[1:]
            lines.append(f"{lh.hex()} {idx} {n} {bad_rt.hex()} {len(path)}" + (f" {p_str}" if p_str else ""))
            expected.append(-1)

            # Negative: tampered audit-path node (when non-empty)
            if path:
                bad_p = list(path)
                bad_p[0] = bytes([bad_p[0][0] ^ 0xFF]) + bad_p[0][1:]
                bp_str = " ".join(p.hex() for p in bad_p)
                lines.append(f"{lh.hex()} {idx} {n} {root.hex()} {len(bad_p)} {bp_str}")
                expected.append(-1)

            # Negative: wrong leaf index (when tree has > 1 leaf)
            if sz > 1:
                wrong_idx = (idx + 1) % sz
                lines.append(f"{lh.hex()} {wrong_idx} {n} {root.hex()} {len(path)}" + (f" {p_str}" if p_str else ""))
                expected.append(-1)

    r = subprocess.run([exe, "merkle"], input="\n".join(lines) + "\n", capture_output=True, text=True)
    if r.returncode != 0:
        print(f"evidence_test merkle exited {r.returncode}: {r.stderr}")
        return 1
    got = [int(x) for x in r.stdout.strip().split("\n") if x]
    mism = sum(1 for a, b in zip(got, expected) if a != b) + abs(len(got) - len(expected))
    print(f"RFC 9162 C vs Python differential: {len(expected)} cases, mismatches={mism}")
    return 1 if mism else 0


if __name__ == "__main__":
    sys.exit(main())
