# ADR-042: W2 evidence boundary and waist v2 migration path

**Status:** Proposed
**Date:** 2026-12-26
**Legacy IDs:** Legacy: none (new; extends ADR-041 toward Slice 2/3)

## Context
An adversarial audit of the draft waist v1 implementation (`src/ac_step.c`, `src/policy8_prov.c`) and its host tooling found four issues relevant to the kernel trust boundary:
1. **BUG-1 (downward closure of pairwise exclusions):** `covered()` in `src/policy8_prov.c` (mirrored in `models/step_model.py` and `models/lint.py`) enumerated only exact `k`-tuples excluding pairs `excl`, causing isolated classes or excluded pairs at `nf == k == 2` to disappear completely (`U = ALL_ONES`, `Lo = 0`). Fixed directly in W1/policy8 with zero impact on `tests/vectors/waist-v1.txt` or `src/waist-v1.abi`.
2. **BUG-2 (unfiltered evidence bits):** `ac_step` trusts the caller-supplied `m->evidence` bitmask without checking `present`, `kinds`, or `key_present`. Thirty-four lines in the draft golden vectors (`tests/vectors/waist-v1.txt`) exercise acceptance with absent or retired atom bits set.
3. **BUG-3 (slot-count retirement heuristic):** `RETIRE_SLOT` checks `popcount(key_present & ~(1 << slot)) >= t + s + 1` on `T1_OPERATE` only. Retiring `ESC1` then `ESC2` leaves 4 key slots but only 2 custody groups, breaking `OPERATE` liveness even though the slot check passes.
4. **Provider-registry comment vs FIPS 205:** `AC_PROVIDER_ASSUMPTION[2]` in `src/policy8_prov.c` carries a generic `0x04` bit for SLH-DSA while its comment claimed folding into the base hash family. FIPS 205 assigns SHA-256 to `SLH-DSA-SHA2-128s/f`, a SHA-256/SHA-512 mix to `192s/f` and `256s/f`, and SHAKE256 to `SLH-DSA-SHAKE-*`.

In addition, `ac_step` did not check full dual-table consistency (`ac_tbl_dual_consistent`) before `TIGHTEN_TABLE`, nor guard `c->seq` / `c->epoch` against `UINT32_MAX` wraparound; both were fixed directly in `src/ac_step.c` without changing the ABI or any golden vector.

## Decision
1. **Keep draft waist v1 (`src/ac_step.c`, `src/waist-v1.abi`, `tests/vectors/waist-v1.txt`) ABI-stable and backward-compatible** until a formal waist v2 version bump or pre-freeze vector revision is explicitly approved.
2. **Introduce a separate pure C99 W2 evidence-boundary and receipt-verification layer (`src/ac_evidence.h`, `src/ac_evidence.c`)** sitting above `ac_step`:
   - Rejects non-canonical unused fields in `ac_msg_t` (`ac_msg_unused_fields_zero`).
   - Computes `ac_live_evidence_mask(ctx)` and refuses any absent, retired, or `kind == 0` atom bit in `evidence` (including for `HALT`).
   - Verifies every claimed `SIG` atom through a pluggable `ac_sig_ops_t` callback bound to `SHA-256(pk) == ctx->key[slot]` and domain-separated `AC1_TBS` bytes distinct from the public chain head.
   - Verifies `>= 2` distinct logs, distinct operators, and distinct log public keys (Sybil guard) with iterative RFC 9162 §2.1.1 Merkle inclusion proofs (`ac_merkle_verify_rfc9162`) and canonical 56-byte `AC1_CKPT` checkpoints whenever `WIT` exists and `PRES` is absent (`REQ-PUB-01`).
   - Replaces the slot-count heuristic on `RETIRE_SLOT` with `ac_tier_health_mask(ctx, live_after)` requiring `T1_OPERATE`'s projected table to remain inside `[Lo, U]` under the reduced live atom set.
3. **Preserve `AC_PROVIDER_ASSUMPTION[2] = 0x04` in v1** and plan a versioned provider table for waist v2 that separates `SLH-DSA-SHA2-128` (`H1`), `SLH-DSA-SHA2-192/256` (`H1` / SHA-512), `SLH-DSA-SHAKE` (`H2`), and `ML-DSA` (`LATTICE | H2`, since FIPS 204 uses SHAKE128/256 internally).

## Consequences
- Callers that route transitions through `ac_verify_and_step` gain strict live-atom enforcement, canonical message checking, real class-retirement liveness checks, cryptographic signature binding, and RFC 9162 multi-log receipt verification without altering W1's frozen ABI or vectors.
- Direct callers of `ac_step` still inherit the W1 draft contract (caller responsible for evidence verification and live-atom masking). This remains a documented migration boundary until waist v2 folds `live_mask` and `ac_tier_health_mask` checks into the core step itself.
- Real LMS-SHA256 verification is wired behind `ac_sig_ops_t` in `src/ac_provider_lms.c` (with the versioned v2 assumption registry splitting SLH-DSA SHA2-128, 192/256, and SHAKE, and marking ML-DSA/ML-KEM as `LATTICE | H_SHAKE`), and strict canonical CBOR bundle decoding lives in `src/ac_cbor.c`; both are verified end-to-end by `models/lms_e2e_check.py` and `tests/fuzz_cbor.c`. Remaining device providers: LMS-SHAKE256, SLH-DSA, and C2SP ML-DSA-44 / hash-based witness cosignature.
- `scripts/arch_check.py` enforces R1–R6 on the W2 files (`ac_evidence`, `ac_cbor`, `ac_provider_lms`) alongside W1's R1–R8 core checks (strict `-std=c99 -pedantic -Wall -Wextra -Wconversion -Wsign-conversion -Wshadow -Wstrict-prototypes -Wcast-qual -Wformat=2 -Wundef -Wdouble-promotion -Wnull-dereference -fanalyzer -Werror` clean).

## Alternatives considered
- **Rewrite `src/ac_step.c` and regenerate `tests/vectors/waist-v1.txt` immediately.** Rejected: violates the golden-vector stability principle and conflates the W1 pure decision core with W2 cryptographic verification.
- **Keep `AC_PROVIDER_ASSUMPTION[2]` silently remapped to `0x01`.** Rejected: breaks callers expecting `SLH-DSA` to distinguish parameter sets that actually use SHAKE256 or SHA-512.
- **Add callbacks directly inside `ac_step`.** Rejected for the same reason as ADR-041: keeps W1 deterministic and independently testable.
