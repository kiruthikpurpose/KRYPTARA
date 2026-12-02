# Changelog

## 2026-11-09: initial repository
- Imported research archive S01–S11, legacy blueprints Rev 1–4, working streams.
- Sliced Rev 4 into 18 topic documents (`scripts/build_docs_from_rev4.py`).
- New: vision-and-scope, evidence register (18 claims), source inventory, requirements (24), ADR-001..015, simulation specs (4), validation gates, traceability matrix, open questions.
- Model fix: absent atoms count as compromised and lost; projection-canonical tables (F-R2-01/02).
- C: `ac_tbl_project`, `ac_tbl_is_projected`; hardened API per R2. Admission code size: 682 B (Rev 4) → 812 B (hardened) → 902 B (with projection), Cortex-M0+ -Os.
- Reconciled: Rev 4 T0 HALT popcount 254 refers to `K≥1 ∨ p` (`tiers_extra.py`); `lint.py` HALT (`K≥1`) gives 252. Both correct for their definitions.

## 2026-11-09: REQ-LIFE-02 and REQ-LINT-03 (next-work items 1–3)
- REQ-LIFE-02 (slot-holder co-signature, F-R2-03): added `ac_key_install_authorised` to `src/policy8.c`
  (tested by `tests/redteam_r2/fixcheck.c` cases I/J/K, 0 failures); `Repl3OK` in
  `simulations/tla/FirstStage.tla` now requires `ValidSig(r.sg, Esc)` whenever slot 3 is active.
  ADR-015 moved Proposed → Accepted. GATE-08 (TLA+ base run) re-run against the updated model: killed
  after 14m43s without finishing (249M states generated, 40M distinct; queue falling from an 8.5M peak
  to 4.9M when stopped — converging, not diverging, but too slow for the time available). No invariant
  violation was reported before termination, but a run that didn't finish proves nothing either way.
  GATE-08 remains **not passed**; the state space is too large for a laptop-class run in this time
  budget and needs either more time/memory or a reduced/abstracted config to actually complete.
- REQ-LINT-03 (declared site-controller group mode, F-R2-04): added `site_controller=` to
  `structures()`/`lint()` in `models/lint.py`. Demonstrates that OPERATE's claimed 1-safe/live interval
  is empty when `OWN` is declared site controller, confirming F-R2-04's correlated-presence finding at
  the lint level (CLM-21). REQ-PRES-02, the matching device-side guard, remains not implemented.
- Fixed `simulations/tla/run.sh` to resolve its own directory instead of a hardcoded path, and to take
  the TLA+ tools jar from `$TLA_JAR`.
- Updated: requirements.md, traceability-matrix.md, validation-gates.md (GATE-13), red-team-r2-findings.md,
  evidence-register.md (CLM-19..21), ADR-015.
- GATE-12 (SIM-01 hazard sweep) completed: `simulations/hazard_sweep.py`, 16 points over `h_group`
  1–10%/yr × `h_family` 0.1–3%/yr, 20,000 trials/point. 0/16 points violate the claimed ordering
  terrestrial ≤ remote_degraded ≤ {remote, rev2_renewal, rev2_no_renewal}. HYP-01's rejection
  condition was not triggered over this range (CLM-22). Hazards remain illustrative (CLM-08).
- The legacy-requirements reconciliation (221 items, next-work item 4) and ADR migration (item 5) were
  not started in this pass — see `docs/research/open-questions.md`.

## 2026-11-09: simulated datasets, host measurements, literature grounding
- Added `simulations/fleet_uncertainty.py` (CLM-24): propagates hazard-rate PARAMETER uncertainty
  (log-normal, σ=0.5) through the existing `models/brick_mc.py` Monte Carlo, 200 draws × 1,500
  trials/design/draw (1.5M device-trials, ~5 min, <40 MB RAM). Produces a 1,000-row dataset
  (`simulations/data/fleet_uncertainty.csv`, 72 KiB) and confirms CLM-08's governance-loss ordering
  holds in all 200/200 individual draws, not just at the single illustrative point. `--quick` mode
  (20 draws × 300 trials, ~5 s) wired into `run_all_checks.sh` step [10].
- Added `tests/bench_policy8.c` (CLM-23): real host-measured timing (gcc -O2, `clock_gettime`) of the
  admission table primitives in `src/policy8.c`. `ac_tbl_upper` at nf=12/k≤2 (the case resource-
  estimates.md's "admission, 12 classes" row describes) measures ≈21.4 µs on a 2026 x86 laptop —
  scaling by clock+throughput to a 64 MHz Cortex-M0+ lands inside the existing 3–10 ms [E] estimate,
  corroborating it. The actual per-transition hot path, `ac_tbl_authorises`, is sub-nanosecond (a
  single bit test); `ac_tbl_upper`/`lower` run once at provisioning, not per admission. No ARM
  toolchain or silicon was available in this environment, so this is a host measurement used to sanity
  check an existing estimate, not a replacement for EXP-19.
- Updated CLM-11 (hash-family independence) with a real citation for the *structural* independence of
  SHA-2 (Merkle–Damgård lineage) vs SHA-3/Keccak (sponge, chosen by public competition explicitly as
  insurance against a SHA-2 break): NIST's SHA-3 project rationale and the CRYPTREC SHA-3 security
  evaluation report. This grounds the claim that the *designs* are independent; "independent enough"
  as a cryptanalytic security property is still EXP-18, not run — searched for published quantitative
  HSM/key-custody failure-rate data for CLM-08 and found none public, confirming "illustrative, not
  measured" was the honest label rather than an oversight.
- Environment note: this machine has ~8.7 GB free disk and ~1 GB free RAM under normal desktop load
  (Brave + VS Code already using most of 8 GB). All new scripts were kept small and pure-Python/numpy
  (already installed, nothing new downloaded) or a single tiny C file; no ARM toolchain, Docker, or
  other heavy tooling was installed. The TLA+ GATE-08 run from the previous pass was identified as the
  actual risk (it had grown its on-disk state to 1.2 GB before being killed) — `simulations/tla/states/`
  is now gitignored so a future run can't silently fill the disk.

## 2026-11-09: nine requirements implemented, legacy requirements reconciled, 23 ADRs migrated
Closes out next-work items 4 and 5, and clears every remaining non-hardware "not yet verified"/
"not implemented" requirement row.

- **REQ-EVD-02, REQ-EVD-03** (`src/policy8.c`): `ac_derive_assumption_label`/`ac_derive_labels`
  (assumption bits come only from a closed provider table, never caller input) and
  `ac_no_duplicate_keys` (rejects two present SIG atoms with identical key hashes). Tested by
  `fixcheck.c` cases S–W and Q–R.
- **REQ-NV-01** (`src/policy8.c`): `ac_tbl_dual_init`/`ac_tbl_dual_consistent`/`ac_tbl_dual_authorises`
  — dual storage with complements, decisions evaluated twice, fails closed on a single-bit-flip
  disagreement between the two copies. Tested by `fixcheck.c` cases L–P.
- **REQ-TIER-02** (`models/tiers_extra.py`): T1 is never itself 2-safe, and REQ-LIFE-02 never shrinks
  the minimum-cut distance to full control relative to allowing unco-signed rotation. 0 failures,
  both reference profiles.
- **REQ-PRES-02** (`models/lint.py` `site_controller_guard`): RECOVERY and CONST both reject OEM,
  OWN, and ESC as candidate site controllers (0/6 violations) — the lint-level guard F-R2-04 asked for.
- **REQ-PUB-01** (`models/witness_receipt.py`): reference check of the ≥2-independent-logs counting
  rule, 7/7 cases. Explicitly not a real C2SP/Tessera verifier — that component doesn't exist yet.
- **REQ-STALE-01** (`models/stale_bound.py`): catch-up gate requiring presence only when staleness is
  measurable (RTC trusted, age > window), 5/5 cases.
- **REQ-CHAIN-01** (`models/hash_chain.py`): reference hash-chain algorithm — tamper detection, domain
  separation, per-link (not current-table) policy verification, 5/5 cases.
- **REQ-HALT-01** (`models/halt_budget.py`): property test of the three stated invariants over 2,000
  random action sequences, 0 violations. A Python reference state machine, not the planned exhaustive
  TLA+ spec (still incomplete, rides on GATE-08).
- All nine wired into `run_all_checks.sh` (steps [2]/[3]/[11]–[14]) as GATE-15.
- **Legacy requirements reconciliation** (next-work item 4): `scripts/reconcile_legacy_requirements.py`
  mechanically classifies all 221 `FR-`/`NFR-` rows in `research-archive/streams/R_requirements.md`
  against the 23 current `REQ-` rows → `docs/research/legacy-requirements-reconciliation.md`: 11
  likely covered, 62 out of scope for the kernel today (update/migration/enclave/ownership/
  provisioning/governance/certification — Phase 2+ features), 148 gap candidates still needing a
  human semantic triage pass. This is a classification pass, not a verification — explicitly flagged
  as such in the output.
- **Legacy decision migration** (next-work item 5): `scripts/migrate_legacy_decisions.py` generated
  ADR-016..038 directly from `legacy-decision-record.md`'s own Decision/Why/Alternatives columns for
  every remaining `D-xx` item (D-01..D-19, D-32..D-34, D-36) not already covered by ADR-001..015.
  Every "DECIDED" legacy item now has an ADR. The C-xx/X-xx/J-xx tables (~80 items, conditional/
  research/rejected) were deliberately NOT split into individual ADRs — see `docs/decisions/README.md`
  for why.
- Not done, and not claimable as done: GATE-08 (TLA+ model check, still not passed — see
  `.github/workflows/gate-08-tla.yml`), REQ-PRES-01 and silicon measurements (EXP-19, E-A1 — no MCU
  hardware available), and the 148 gap-candidate legacy requirements (need human judgment, not a
  script).

## 2026-11-12: kernel in C, TLA+ reduced model passes, R2 review of sliced docs, lost-holder rule
- **Kernel (items 12, 13, 16):** `src/kernel.c` adds a tier engine over complement-stored tables,
  an action-to-tier table, the image-commit boot check (`ac_image_bootable`) and the chain hash.
  `models/kernel_check.py`: the C engine matches the reference tables for 7 actions x 256 evidence
  sets; 2,048 injected single-bit flips widen nothing and are all detected; C and Python chain
  hashes agree on 503 vectors (CLM-53, CLM-54). The chain hash now length-prefixes its domain tag.
- **Power-cut sweep (items 14, 19):** the existing journal prototype survives 72,816 injected cuts
  (CLM-55). Too slow for the main suite; moved to `scripts/run_slow_checks.sh` and a CI job.
- **TLA+ (items 21, 22):** the holder co-signature rule is now switchable (`HolderCoSign`) and has
  its own invariant (`Inv_HolderConsent`). A reduced configuration (one request) completes with no
  violation; removing the rule is caught at once (GATE-08r, CLM-61). Mutations M4 and M6 are not
  caught at that size. At MaxReq = 2 with a 7-minute cap each (2026-11-12), M4 and M6 were still not caught (about 35M and 26M distinct states), but the reachability witness `w_reach2` also found no second floor advance within the same cap (about 28M distinct states, BFS depth 12). The search therefore never reached the depth where M4/M6 could show, so their survival is inconclusive, not evidence that the guards are unnecessary. Configs `simulations/tla/cfg_m4b_nocap2`, `simulations/tla/cfg_m6b_nopam2`, `simulations/tla/cfg_w_reach2` are kept for a longer run on the GitHub runner. GATE-08 itself (base constants) is still not passed. `run.sh` now writes
  TLC state to a temporary directory and accepts a time cap.
- **Rust twin (items 13, 28):** `.github/workflows/rust-twin.yml` runs the existing Rust vs C
  differential tests on GitHub. Not yet run.
- **Hash-family independence (item 42):** `docs/research/hash-family-independence.md`. CLM-11
  reduced to structural breaks of one primitive. Under a shared break, terrestrial T2 and nano
  with presence stay safe; terrestrial T1 and the whole remote profile do not (CLM-56).
- **PQC migration (item 45):** `models/pqc_migration.py` and
  `docs/applications/pqc-migration-profile.md`. Swap one group's key at a time; retiring the old
  class first leaves every tier below budget for two years (CLM-57).
- **TUF mapping (item 36):** `models/tuf_mapping.py` (CLM-59). It exposed a bug in
  `models/lint.py`: for layouts with fewer than 8 atoms, unused bit positions were neither
  compromised nor lost, so `exists` was too optimistic. Fixed by treating them as absent; ten
  dependent scripts produce identical output before and after (CLM-58).
- **Standards mapping (items 35, 37, 38):** `docs/research/standards-mapping.md`, with a worked
  ownership transfer. Only the TUF and RFC 9162 rows have executable checks.
- **R2 review of the 18 sliced documents (item 49):** 34 conflicting passages corrected in place
  (absent atoms, projection, holder co-signature, correlated presence, stale sizes and paths);
  the "Rev 4 predates R2" banner is replaced by a reviewed-on note in all 18 files.
- **OQ-12, lost holder:** the review found that REQ-LIFE-02 left no way to re-key a slot whose
  holder lost the key. Proposed answer, ADR-040: retire the slot at T1, then install at T2 into
  the empty slot. `models/lost_holder.py` (CLM-60) shows it adds no shorter attack path and stays
  live after any single group loss (terrestrial profile).
- **GATE-07** was still marked "Passed (902 B)" although the figure is stale; now "Unknown,
  re-measure" (OQ-13).
- **Lost escrow key (OQ-14, follow-up to ADR-040):** TLA+ switch `EscLost` added. With three requests
  (enough to revoke both key generations and then replace), the escrow slot can be replaced only
  if the PAM revocation rule is off; with it on, never (exhaustive, 11.8M states; CLM-63,
  GATE-08e). A lost escrow key is unrecoverable in the first-stage design; ADR-040 stays Proposed
  until OQ-14 is decided. Also: a two-request reduced model (`cfg_small2`) passes all invariants
  over 27.6M states (GATE-08s, CLM-62); `models/lost_holder.py` part 3 asserts that the remote
  profile cannot refill a slot after losing a whole custody group; mechanisms.md 6.3 listing
  refreshed; legacy `code/X/rt.py` mapped to `tests/redteam_r2/rt_r1.py`.
- **Citations verified (item 8):** every source in `docs/research/reproducibility-and-sources.md` was
  fetched and compared with its claim (Crossref for DOIs behind bot checks). One was wrong: the
  Syta et al. witness-cosigning link pointed to ePrint 2014/1004, which is CONIKS; corrected to the
  IEEE S&P 2016 DOI. IR 8547's final status and 2030/2035 dates are now confirmed at csrc.nist.gov,
  so the "trade press, re-verify" caveats were removed (CLM-14, CLM-57). Not checked: CNSA 2.0 PDF
  (refuses automated access).

## 2026-11-13: waist v1 and architecture plan
- Pure `ac_step` kernel (ADR-041, Proposed), independent model, golden vectors, `arch_check.py` R1-R8, ABI lock, `docs/architecture/target-architecture.md`.
- REQ-WAIST-01..04, CLM-64..68. Mutation score for `ac_step.c` is 81% with 24 survivors, unresolved. Not run: Rust twin, ARM size (GATE-07), GATE-08 base.
- First CI run (2026-11-13): GATE-07 measured 1,196 B (budget 1,024 B), recorded as failed as worded; step [30] fixed (the kernel test and `kernel_check.py` still iterated actions where the engine now takes a tier).
- `ac_step.c` mutation testing closed: 122/122 detectable killed, 7 proven equivalent (CLM-68). The model gained the genesis duplicate-key check the C already had.
- GATE-07: provisioning code split into `src/policy8_prov.c` (behaviour unchanged, mutation 46/46); runtime object 392 B under zig/LLVM, full file 1,242 B LLVM vs 1,196 B gcc. Step [7] now fails above `scripts/emu/size_budget.txt`. Emulated cycle estimates (CLM-71/72). New: health check, CI workflow suite, emulation tooling in `scripts/emu/`.
- GATE-08: sampled TLC runs on the base model (CLM-73..76); `gate-08-tla.yml` gains config, simulate and checkpoint inputs. Gate still not passed.
- README diagrams are now generated SVGs (`scripts/make_diagrams.py`, `make diagrams`, `--check` detects drift) in `docs/assets/`, replacing Mermaid.
- CI fixes (2026-12-02): sanitizers workflow quoting (actionlint/shellcheck SC2086), `ac_step.c` slot check split in two so no mutant reaches an out-of-range shift, `run_slow_checks.sh` no longer truncates mutation output, `MUT_OPT` selects the mutation build's optimisation level. Mutation score now 121/121 detectable, 7 proven equivalent. Dependabot action bumps applied (checkout v7, setup-python v7, upload-artifact v7, setup-java v6, codeql-action v4); the numpy floor bump was declined (needs Python 3.12+, CI already installs the newest release) and dependabot's pip strategy set to increase-if-necessary.
- README diagrams redesigned for the real column width: 900 px canvas, no text under 13 px, shorter labels (`scripts/make_diagrams.py` refuses smaller text).
- README diagrams redesigned again: light theme, strict grid, one aligned label column, orthogonal arrows, factual tier table taken from `models/lint.py`.
