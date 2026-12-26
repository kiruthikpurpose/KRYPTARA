<!-- Title: Adversary-structure extensions, counterexamples, and OQ-14 analysis -->
> **Level:** L2. **Date:** 2026-12-26. Evidence labels follow `docs/research/evidence-register.md`.
> Machine checks: `models/adversary_theory.py`, `tests/redteam_r2/fixcheck.c` (AF–AG), `tests/fuzz_policy8.c`, `tests/step_test.c` (L4).

# Adversary-structure extensions

This note extends `docs/theory/mathematical-foundations.md` with four results produced during the 2026-12-26 adversarial review. None invalidates Theorems 1–3; the first corrects a mismatch between the mathematical definition of an adversary structure and its C/Python implementations.

## 1. Downward closure under pairwise exclusions (Derived, bug fix)

**Problem.** `src/policy8_prov.c` `covered()`, `models/step_model.py` `_combos()`, and `models/lint.py` `structures()` modelled a budget `(t, excl)` by enumerating only combinations of *exact* size `t` that avoid pairs in `excl`.

**Counterexample (Refuted exact-`k` assumption).** Excluding a simultaneous pair `(a, b)` means classes `a` and `b` are assumed not to fail *together*, not that either class is immune to failing *alone*.
- With `nf = 2`, `k = 2`, `excl = {(0, 1)}`, zero pairs remain. The exact-`k` implementation returns `U = 0xffff...` (admitting even `S = ∅`, zero evidence) and `Lo = 0` (requiring no liveness at all). `ac_genesis` accepted an `ALL_ONES` table under this budget.
- With `nf = 3`, `k = 2`, `excl = {(0, 1), (0, 2)}`, class `0` is absent from every surviving pair, so `U({class 0}) = 1`.
- In `policy8_prov.c`, `excl` was also checked only in the upper triangle (`excl[a] >> b` for `a < b`), ignoring `excl[b] >> a`.

**Corrected definition (Derived).** For classes `F = {f_0, ..., f_{n-1}}`, budget `k ∈ {0, 1, 2}`, and symmetric exclusion relation `E`, define the downward-closed adversary structure:
$$\mathcal{A}_{\le k}(F, E) = \{\, \text{extra} \cup \bigcup_{i \in I} f_i \;:\; I \subseteq \{0,\dots,n-1\},\; |I| \le k,\; \forall \{a,b\} \subseteq I,\; \{a,b\} \notin E \,\}.$$
Every singleton `{f_a}` satisfies the exclusion constraint trivially when `k ≥ 1`, so `covered()` checks every singleton as well as every non-excluded pair `(a, b)`.

**Verification.** `models/adversary_theory.py` [1] exhaustively checks all 225 triples `(nf, k, G)` for `nf ∈ {1..4}`, `k ∈ {0..2}`, and every exclusion graph `G`:
- Fixed downward-closed implementation: **0 failures**.
- Pre-fix exact-`k` implementation: **29 unsound `U` tables** and **4 vacuous `Lo = 0` tables**.
- Also verified in C via `fixcheck.c` (AF–AG), `step_test.c` (L4), and 200,000 randomized `excl` iterations in `fuzz_policy8.c`. Zero lines of `tests/vectors/waist-v1.txt` are affected.

## 2. Generalization to arbitrary independence complexes (Derived)

For any downward-closed families $\mathcal{A}_c, \mathcal{A}_l \subseteq 2^P$ (for instance, forbidding a *triple* such as "H1, H2, and PRES all lost simultaneously", which pairwise `excl` cannot express), the interval bounds `U` and `Lo` and the mixed Q² existence test depend **only on the inclusion-maximal antichains** $\max(\mathcal{A}_c)$ and $\max(\mathcal{A}_l)$:
- $S \subseteq A$ for some $A \in \mathcal{A}_c \iff S \subseteq A^*$ for some $A^* \in \max(\mathcal{A}_c)$.
- $S \supseteq P \setminus L$ for some $L \in \mathcal{A}_l \iff S \supseteq P \setminus L^*$ for some $L^* \in \max(\mathcal{A}_l)$.
- $[Lo, U] \neq \emptyset \iff \forall A^* \in \max(\mathcal{A}_c),\, \forall L^* \in \max(\mathcal{A}_l),\; A^* \cup L^* \neq P$.

**Verification.** `models/adversary_theory.py` [2] confirms exact equivalence on an 8-atom layout with a 3-way forbidden loss triple and on 200 random downward-closed families (`n = 5`, 0 failures). This does not change the `k ≤ 2` cap of `policy8_prov.c`; it defines the exact mathematical target for any future host lint or waist-v2 generalization.

## 3. Exact class-retirement condition vs slot-count heuristic (Derived)

**Problem.** Draft `src/ac_step.c` guards `RETIRE_SLOT` with `popcount(key_present & ~(1 << slot)) >= bud[T1].t + bud[T1].s + 1`.

**Counterexample.** Starting from the 6-key terrestrial profile, retiring `ESC1` leaves 5 slots and retiring `ESC2` leaves 4 slots (`4 ≥ 3`), so draft W1 accepts both. Yet only 2 custody groups (`OEM`, `OWN`) remain. While `PRES` keeps the *existence* interval non-empty (`{OEM, OWN, PRES}` = 3 classes), the *installed* `T1_OPERATE` table (which requires `C ≥ 2` even with `PRES`) is **no longer live** against a single group loss. Moreover, `T2_RECOVERY` `(1, 2)` loses double-group-loss liveness as soon as *one* escrow key (`ESC1`) is retired, because losing `OEM` and `OWN` leaves only `ESC2` (`K = 1 < 2`).

**Exact condition.** Let $P_{\text{live}}' = P_{\text{live}} \setminus \{\text{slot}\}$. Retiring `slot` preserves tier $T$'s installed policy if and only if:
$$\mathrm{project}(f_T, P_{\text{live}}') \in \big[\mathrm{Lo}_T(\overline{P_{\text{live}}'}),\, U_T(\mathrm{WIT}(P_{\text{live}}') \cup \overline{P_{\text{live}}'})\big]$$
with $\mathrm{Lo}_T \le U_T$. This is implemented as `ac_tier_health_mask()` in `src/ac_evidence.c` and enforced on `RETIRE_SLOT` in `ac_verify_and_step` for `T1_OPERATE` (while reporting the health bit across all tiers for renewal monitoring, ADR-011).

**Verification.** `models/adversary_theory.py` [3] and `tests/evidence_test.c` (section D) reproduce both the draft W1 gap and the W2 refusal (`AC_E_NOCLASS`).

## 4. Temporal cumulative faults and OQ-14 escrow trade-offs (Derived)

### 4a. Cumulative faults during sleep (Minkowski union)
If a device sleeps across `[t_0, t_3]` during which compromise structures $\mathcal{A}_c^{(1)}$ and $\mathcal{A}_c^{(2)}$ occur sequentially (e.g., `H1` breaks, then `H2` breaks), the effective compromise structure on wake is the Minkowski union $\{A_1 \cup A_2 : A_1 \in \mathcal{A}_c^{(1)}, A_2 \in \mathcal{A}_c^{(2)}\}$. `models/adversary_theory.py` [4a] confirms that while `T1_OPERATE` is safe against either single break, it is unsafe under the cumulative `H1 ∪ H2` break; terrestrial `T2_CONST` and `T2_RECOVERY` stay safe because `PRES` lies outside `H1 ∪ H2`.

### 4b. Quantitative comparison of OQ-14 options (lost escrow key vs PAM rule)
In `simulations/tla/FirstStage.tla`, the PAM rule requires the escrow slot's own signature plus presence to revoke any current key, making a lost escrow key unrecoverable (CLM-63). Evaluating the three candidate resolutions in `OQ-14`:

| Option | Mechanism | Revoke/recover min-cut | Live if `ESC` lost? | Live if `ESC` + `H1` lost? | Preserves F-R2-03? |
|---|---|---|---|---|---|
| **A (status quo)** | Keep strict PAM rule; physical re-provision on escrow loss | Unreachable without re-provision | No | No | Yes |
| **B (self-revoke exemption)** | Exempt revoking the escrow slot's own key when `PRES` + disjoint `{OEM, OWN}` pair sign (re-install still needs T2) | **3 classes** (`OEM + OWN + PRES`, or `H1 + H2 + PRES`) [M, `adversary_theory.py` 4b] | Yes | **No** (single remaining family `H2`) | Weakens absolute consent for `ESC` only; requires `PRES` + 2 groups (needs TLA+ re-check of `Inv_PAM` / `Inv_HolderConsent`) |
| **C (spare escrow slot)** | Add an offline spare escrow key slot | Unchanged (PAM preserved) | Yes (in 8-atom kernel; exceeds 3-slot `FirstStage` budget) | Depends on spare key family | Yes |

**Recommendation (Proposed, awaits maintainer decision on OQ-14).** On 8-atom devices, Option C avoids modifying the PAM rule; on 3-slot first-stage hardware where no spare slot fits, Option B is defensible **only** if a separate TLA+ check confirms it preserves all base invariants and `Inv_HolderConsent` under `MaxFail = 1` (and the operator accepts physical re-provisioning if `ESC` and a hash family are lost simultaneously).

## Limits
- Section 1 fixes the pairwise-exclusion bug for `k ≤ 2`; `policy8_prov.c` still caps `k ≤ 2`.
- Section 2's antichain reduction is verified for small `n` and is not implemented in C.
- Section 4b does not replace an updated TLA+ run for Option B (`simulations/tla/FirstStage.tla` was not modified pending maintainer resolution of `OQ-14`).
