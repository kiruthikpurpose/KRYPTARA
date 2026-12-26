# Next Improvements & Engineering Evolution Roadmap

**Updated:** 2026-12-26  
**Status:** Living roadmap reconciling external manifest-level audit recommendations with the verified state of `main` (through commit `017d109` plus follow-up P0/theory hardening).

> **Why this file exists:** An external manifest-level review (`KRYPTARA.zip`, 1,616 entries) proposed phases `P0`–`P4`. Because that review could inspect only the archive manifest (not live Git state or source contents), some findings were already resolved or misstated. This document separates what is **DONE**, what is **NOW IMPLEMENTED**, and what **GENUINELY REMAINS NEXT**.

---

## 1. Reconciliation With Actual Repository State

| Audit ID | External Finding | Actual Repo Reality | Current Status |
| :--- | :--- | :--- | :--- |
| **AUD-01** | Tracked/archived `build/` artifacts | `build/` is in `.gitignore`; `git ls-files build/` returns **0 tracked files**. | **Done (already clean)** |
| **AUD-02** | Unquarantined `src/legacy/policy8_v1_unsafe.c` | Real gap: no `#error` guard existed. Now guarded behind `#ifndef AC_ALLOW_LEGACY_UNSAFE` and checked by `scripts/arch_check.py`. | **Done (quarantined)** |
| **AUD-03** | Cross-language parity drift (`C` / `Py` / `Rust`) | C ↔ Python parity is verified (`step_check.py` 542 scenarios, golden 750 lines, `evidence_check.py`, `lms_e2e_check.py`). Rust twin (`src/prototypes/rust/`) still needs CI execution (`cargo`/`rustc` not installed locally). | **Partial — Rust CI pending** |
| **AUD-04** | NV persistence, torn reads & rollback | Resolved in `src/ac_snapshot.c` + `src/ac_platform_mem.c` + `tests/test_ac_powerfail.c` (1,648 tear offsets checked, 0 failures) and `src/prototypes/c/fs_core.c` epoch-sentinel guard. Real MCU silicon testing remains external. | **Host-verified — silicon pending** |
| **AUD-05** | PQC provider & downgrade boundary | Real LMS-SHA256 (`src/ac_provider_lms.c`) and LMS-SHAKE256 (`src/ac_provider_shake.c`) implemented; `src/ac_provider_slhdsa.c` and `src/ac_provider_mldsa.c` are fail-closed adapters awaiting audited FIPS 204/205 libraries. | **Partial — external backends pending** |
| **AUD-06** | Archive signal-to-noise (`research-archive/`) | Real gap: no disclaimer file existed. Now addressed by `research-archive/ARCHIVE_DISCLAIMER.md`. | **Done** |

---

## 2. Prioritized Next Improvements (What To Build Next)

### Priority 1 — Audited PQC Provider Backends & KAT Vectors (High Impact)
- **Goal:** Connect `src/ac_provider_slhdsa.c` (FIPS 205) and `src/ac_provider_mldsa.c` (FIPS 204) to audited external C libraries (e.g., `liboqs`, `PQClean`, or `mlkem-native`/`mldsa-native` once reviewed for the target tier) behind the existing `ac_sig_ops_t` interface.
- **Keep out of W1:** Never link PQC libraries into `src/ac_step.c` or `src/policy8*.c`.
- **Verification:** Add official NIST ACVP / KAT vector checks to `models/pqc_conformance.py` and a C-side KAT runner under ASan+UBSan.

### Priority 2 — Independent Rust Differential Twin in CI (`AUD-03`)
- **Goal:** Run `cargo test` in `.github/workflows/` over `src/prototypes/rust/` and expand `src/prototypes/rust/tests/diff.rs` to replay all 750 lines of `tests/vectors/waist-v1.txt` plus `tests/vectors/` W2 CBOR bundles.
- **Value:** Catches shared C/Python implementation assumptions through a genuinely independent memory-safe language.

### Priority 3 — C-Side C2SP `signed-note` / Cosignature Parser (Implemented — Pending Execution)
- **Status:** Pure C99 parser/verifier implemented in `src/ac_c2sp.h` / `src/ac_c2sp.c` (strict RFC 4648 base64, canonical ASCII decimal tree size, `0x04` Ed25519 / `0x06` ML-DSA-44 `CosignedSubtree` / local Proposed `0x71` LMS-SHA256 cosignature framing, Sybil witness-key deduplication) and wired into `scripts/arch_check.py` W2 rules.
- **Remaining:** Compile and run differential tests between `src/ac_c2sp.c` and `models/c2sp_checkpoint.py` on a CI / higher-resource host (not compiled/executed locally due to resource constraint).

### Priority 4 — Concrete W3 MCU Platform Port & Hardware Fault Injection (`GATE-07`, `GATE-09`, `GATE-10`)
- **Goal:** Implement `src/ac_platform.h` on a real target (e.g., Cortex-M0+ / STM32 / RP2040 / ESP32-C3 with hardware monotonic counter or secure element), measure exact RAM/flash/stack/cycle budgets, and run real power-cut testing against NOR flash.
- **Why external:** Cannot be completed on a host laptop without target hardware and `arm-none-eabi-gcc`.

### Priority 5 — Formal Verification Expansion (`GATE-08`)
- **Goal:** Run exhaustive TLC on `simulations/tla/FirstStage.tla` and `z3-solver` over `models/z3_mechanised.py` in CI, and extend the formal model to cover:
  - Cross-domain partial-order lattice invariants from `models/multidomain_lattice.py`
  - Partition/freshness liveness bounds under `AC_HALT` budgets (`ADR-009`, `ADR-016`, `ADR-040`)
  - Failure-mode partitioned common-cause fault budgets (`models/common_cause.py`)

### Priority 6 — External Cryptographic & Governance Review (`GATE-11`, `EXP-18`)
- **Goal:** Independent human cryptographer review of:
  - `src/ac_evidence.c` domain separation (`AC1_TBS`, `AC1_CKPT`) and Sybil witness guards
  - `src/ac_cbor.c` canonical RFC 8949 §4.2.1 decoding assumptions
  - `docs/theory/adversary-structure-extensions.md` and downward-closure proofs
  - Open decisions `OQ-01`, `OQ-08`, `OQ-13`, `OQ-14`, and ADRs `ADR-040`, `ADR-041`, `ADR-042`
  - Human triage of the 143 legacy gap candidates in `docs/research/legacy-requirements-reconciliation.md`

### Priority 7 — Reproducible Multi-Compiler Release Bundle
- **Goal:** Produce signed, bit-for-bit reproducible release verification logs across GCC, Clang, and `arm-none-eabi-gcc` in CI, attaching coverage and mutation outputs as workflow artifacts rather than committing them to Git.

---

## 3. Quick Verification Commands (When Running Full CI)

```bash
bash scripts/run_all_checks.sh          # full suite (steps [1]–[47])
bash scripts/run_slow_checks.sh         # extended/slow checks ([S1]–[S2])
python3 scripts/arch_check.py --self-test
python3 scripts/health_check.py --self-test
python3 scripts/ci/file_hygiene.py
```

## 4. Honest Classification

KRYPTARA is currently **Research / Reference-Candidate Grade**. Moving to production-candidate grade requires closing **Priorities 1, 2, 4, 5, and 6** above with archived, reproducible CI and hardware evidence.
