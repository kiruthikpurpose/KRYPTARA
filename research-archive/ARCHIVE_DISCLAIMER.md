# Research Archive — Non-Normative Provenance Notice

All files under `research-archive/` are **historical provenance and exploratory research material** (`legacy-blueprints/L1..L5`, `sources/S01..S11`, `streams/`, and `analysis-memos/`).

They are **not normative specifications**, **not verified claims**, and **not implementation contracts**.

## Rules for Reading and Reviewing

1. **Normative sources live outside this directory:**
   - Architecture decisions: [`docs/decisions/`](../docs/decisions/README.md)
   - Requirements and traceability: [`docs/specifications/requirements.md`](../docs/specifications/requirements.md) and [`docs/specifications/traceability-matrix.md`](../docs/specifications/traceability-matrix.md)
   - Claim status and verification evidence: [`docs/research/evidence-register.md`](../docs/research/evidence-register.md)
   - Frozen waist ABI and golden vectors: `src/waist-v1.abi` and `tests/vectors/waist-v1.txt`
2. **Do not cite archive drafts as established fact.** Any claim promoted out of `research-archive/` must be entered in `docs/research/evidence-register.md` with an explicit epistemic tag (`Established`, `Derived`, `Proposed`, `Hypothesis`, `Speculative`, or `Refuted`) and a reproducible check where required by `ADR-013`.
3. **Why kept:** Retaining primary drafts, transcripts, and early blueprints preserves design provenance and enables independent reviewers to trace how assumptions were refined or refuted over time.
