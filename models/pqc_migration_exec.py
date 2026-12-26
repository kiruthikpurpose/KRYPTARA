# End-to-end execution of PQC migration (swap-in-place with holder co-signature) on the real
# C kernel (src/ac_step.c via ./step_test). [C]
# Verifies:
#   1. Without holder co-signature, swapping an ACTIVE classical slot (ECC -> H2) is refused
#      by the C kernel with AC_E_HOLDER (-4), leaving state unchanged.
#   2. With holder co-signature + T2 evidence, all three custody groups migrate sequentially
#      (OEM, OWN, ESC) on the actual C kernel with valid chain continuity and distinct key hashes.
#   3. Mid-migration (after OEM migrates, OWN/ESC still on ECC), compromising ECC alone cannot
#      satisfy T1 OPERATE or T2 RECOVERY (checked against the C kernel's admitted tables).
#   4. Re-using an already-installed key hash during migration is refused with AC_E_DUPKEY (-5).
import os
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import step_model as sm
import step_check as sc


def run_c(lines):
    r = subprocess.run(["./step_test", "run"], input="\n".join(lines) + "\n", capture_output=True, text=True)
    assert r.returncode == 0, f"step_test failed: {r.stderr}"
    return r.stdout.split("\n")[:-1]


def main():
    g = sc.reference_genesis(False)
    lines = [sm.genesis_line(g)]
    expectations = [("genesis", sm.OK)]

    # Start with slot 1, 3, 5 conceptually holding ECC keys (key bytes 0x11, 0x13, 0x15).
    # Step 1a: attempt OEM2 (slot 1) swap WITHOUT slot 1 holder bit -> must fail AC_E_HOLDER (-4).
    lines.append(sm.message_line(sm.msg(sm.MSG_PROPOSE_TX, action=sm.KEY_INSTALL,
                                        evidence=0x45, atom=1, digest=bytes([0xA1]) * 32)))
    expectations.append(("swap OEM2 without holder", sm.HOLDER))

    # Step 1b: attempt OEM2 swap reusing OWN1's key hash (0x12) WITH holder -> AC_E_DUPKEY (-5).
    lines.append(sm.message_line(sm.msg(sm.MSG_PROPOSE_TX, action=sm.KEY_INSTALL,
                                        evidence=0x47, atom=1, digest=bytes([0x12]) * 32)))
    expectations.append(("swap OEM2 with duplicate key", sm.DUPKEY))

    # Step 1c: valid swap of OEM2 (slot 1) with holder co-signature (0x47 = OEM1 + OEM2 + PRES).
    lines.append(sm.message_line(sm.msg(sm.MSG_PROPOSE_TX, action=sm.KEY_INSTALL,
                                        evidence=0x47, atom=1, digest=bytes([0xA1]) * 32)))
    expectations.append(("swap OEM2 -> H2", sm.OK))
    lines.append("A 1")
    expectations.append(("ack 1", sm.OK))

    # Mid-migration check: attacker holding ECC (slots 3, 5 = 0x28) + free WIT (0x80) = 0xa8.
    # Neither T1 OPERATE (needs 2 groups & 2 families) nor T2 RECOVERY (needs PRES) may accept it!
    lines.append(sm.message_line(sm.msg(sm.MSG_PROPOSE_TX, action=sm.EPOCH, evidence=0xa8)))
    expectations.append(("mid-migration ECC compromise blocked at T1", sm.AUTH))
    lines.append(sm.message_line(sm.msg(sm.MSG_PROPOSE_TX, action=sm.KEY_INSTALL,
                                        evidence=0xa8, atom=1, digest=bytes([0xE1]) * 32)))
    expectations.append(("mid-migration ECC compromise blocked at T2", sm.AUTH))

    # Step 2: valid swap of OWN2 (slot 3) with holder co-signature + PRES + WIT (0xcc = OWN1 + OWN2 + PRES + WIT).
    lines.append(sm.message_line(sm.msg(sm.MSG_PROPOSE_TX, action=sm.KEY_INSTALL,
                                        evidence=0xcc, atom=3, digest=bytes([0xA3]) * 32)))
    expectations.append(("swap OWN2 -> H2 (witnessed)", sm.OK))
    lines.append("A 2")
    expectations.append(("ack 2", sm.OK))

    # Step 3: valid swap of ESC2 (slot 5) with holder co-signature + PRES + WIT (0xf0 = ESC1 + ESC2 + PRES + WIT).
    lines.append(sm.message_line(sm.msg(sm.MSG_PROPOSE_TX, action=sm.KEY_INSTALL,
                                        evidence=0xf0, atom=5, digest=bytes([0xA5]) * 32)))
    expectations.append(("swap ESC2 -> H2 (witnessed)", sm.OK))
    lines.append("A 3")
    expectations.append(("ack 3", sm.OK))

    # Post-migration: H1 + H2 still operate (e.g. OEM1 + OWN2_new + WIT = 0x89).
    lines.append(sm.message_line(sm.msg(sm.MSG_PROPOSE_TX, action=sm.EPOCH, evidence=0x89)))
    expectations.append(("post-migration T1 advance epoch", sm.OK))
    lines.append("A 4")
    expectations.append(("ack 4", sm.OK))

    c_out = run_c(lines)
    py_out = sm.run(lines)
    failures = 0
    for (label, want), co, po in zip(expectations, c_out, py_out):
        got = int(co.split()[1].split("=")[1])
        ok = (got == want) and (co == po)
        print(f"  {label:46s} status={got:3d} (want {want:3d}) C==Py:{co == po} {'OK' if ok else 'FAIL'}")
        if not ok:
            failures += 1
    if len(c_out) != len(expectations) or len(py_out) != len(expectations):
        failures += 1
    print(f"pqc_migration_exec failures={failures}")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
