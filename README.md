<div align="center">

<img src="docs/assets/hero.svg" alt="KRYPTARA: a governed-change kernel for devices and artefacts that outlive their makers, their custodians and their cryptography" width="100%">

[![checks](https://github.com/kiruthikpurpose/KRYPTARA/actions/workflows/ci.yml/badge.svg)](https://github.com/kiruthikpurpose/KRYPTARA/actions/workflows/ci.yml)
[![licence](https://img.shields.io/badge/licence-Apache--2.0-blue.svg)](LICENSE)
![status](https://img.shields.io/badge/status-research%20%C2%B7%20pre--Phase--0-orange)
![kernel](https://img.shields.io/badge/kernel-C99%20%C2%B7%20pure%20step-informational)

[Architecture](#architecture) · [How it works](#how-it-works) · [Verification](#verification) · [Status](#honest-status) · [Quick start](#quick-start) · [Documentation](#documentation) · [Roadmap](#roadmap)

</div>

---

## What it is

Long-lived machines (pump controllers, protection relays, CA roots, satellites) must answer one question for decades:
**who may change what this machine trusts, on what evidence, and how does the machine know?**

KRYPTARA answers it with a small kernel that fits in a locked boot stage and is precise enough to prove things about:

| Primitive | Meaning |
|---|---|
| **Evidence atoms** | Up to eight things the device can check itself: a signature under a stored key hash, physical presence, publication in a witnessed log. |
| **Interval-admitted policy tables** | A policy is a monotone 256-bit truth table over the atoms. It is admitted only if it lies in the interval `[Lo, U]` that the declared fault structure allows: safe against the faults you name, live after the losses you name. |
| **Hash-chained authority record** | Every accepted change extends a genesis-bound chain, so history cannot be rewritten. |
| **Staged, haltable effects** | Changes are committed through one mutator and can be halted. A rejected message changes nothing. |

Post-quantum migration is one application of this kernel (retiring a broken assumption class while keeping authority safe and live). So are ownership transfer and CA-root governance (both modelled in this repository).

> **Scope note.** Only the governed-change kernel is verified. The wider "paradigm" in the project title is **Speculative** and unsupported by evidence. See [`docs/vision-and-scope.md`](docs/vision-and-scope.md).

## Architecture

The kernel is an hourglass: many providers and ports below, many tools above, one small frozen interface (the *waist*) in the middle.

<img src="docs/assets/architecture.svg" alt="Architecture: tools above, providers below, the pure ac_step waist in the middle" width="100%">

The waist is a **pure function over an explicit context**: no I/O, allocation, clock, global state or recursion. That makes it portable, testable exhaustively, and a closed target for a Rust twin, formal proofs and independent re-implementations. Details: [ADR-041](docs/decisions/ADR-041-the-waist-is-a-pure-step-over-an-explicit-context.md), [target architecture](docs/architecture/target-architecture.md).

## How it works

### One step, fixed check order

Every message passes the same gate, in the same order. Nothing is modified before the final apply step, so a rejection leaves the context byte-identical.

<img src="docs/assets/step-flow.svg" alt="The fixed check order inside ac_step" width="100%">

### Who can authorise what

<img src="docs/assets/tiers.svg" alt="Tiers: HALT, OPERATE, CONST and RECOVERY" width="100%">

### The three results behind the design

<img src="docs/assets/interval.svg" alt="Interval theorem: safe and live policies lie between Lo and U" width="100%">

1. **Interval theorem.** For a declared fault structure, the policies that are both safe and live are exactly the monotone tables between a computable lower bound `Lo` and upper bound `U`.
2. **Class-count law.** With `k` independent evidence classes, tolerating `t` compromised and `s` lost classes is possible if and only if `k ≥ t + s + 1`.
3. **Recovery is an attack path.** Any recovery route is also a route for an attacker; the law prices it.

Proofs and their machine checks: [`docs/theory/mathematical-foundations.md`](docs/theory/mathematical-foundations.md), [`docs/theory/proofs.md`](docs/theory/proofs.md).

## Verification

Every behaviour has four artefacts that must agree: prose, an independent model, the C code and golden vectors.

<img src="docs/assets/verification.svg" alt="Four artefacts per behaviour and the checks around them" width="100%">

| Check | What it gives |
|---|---|
| `scripts/run_all_checks.sh` | 48 steps covering theory, adversary extensions, multi-domain epoch lattice, C vs reference, CBOR and admission fuzzing, protocols, C2SP checkpoints (Python and C99), W2 evidence boundary, real LMS end-to-end, Slice-3/4 modules, exhaustive flash power-cut tear sweep, PQC conformance and migration, waist and architecture rules |
| `scripts/arch_check.py` | Rules R1–R8 on W1 core (pure and closed kernel, strict build, no mutable globals, no recursion, stack bound, ABI lock), R1–R6 on W2/Slice-3/4/W3-ref modules, Q1 legacy quarantine (`src/legacy/policy8_v1_unsafe.c`), plus negative self-test |
| `scripts/mutation_test.py` | `policy8.c`: 48 of 48 detectable mutants killed. `ac_step.c`: 125 of 125 detectable (100%), 7 proven equivalent |
| `scripts/audit_docs.py` | Document audit: links, IDs, duplicate claims |

## Honest status

Every claim carries a class (Established · Derived · Proposed · Hypothesis · Speculative · Refuted) in the [evidence register](docs/research/evidence-register.md). **"Not run" is a valid state, and it is used.**

| Gate | State |
|---|---|
| Theory, C vs Python, projection, fail-closed API, fuzzing | Passing in this repository |
| Waist `ac_step` (C vs model, golden vectors, fitness rules) | Passing on the host |
| GATE-07 · admission size ≤ 1,024 B on Cortex-M0+ | **Fails as worded** (full file 1,196 B in CI). After splitting provisioning code the runtime object measures 392 B under a different compiler (zig/LLVM); the arm-none-eabi-gcc verdict awaits the next CI run |
| GATE-08 · TLA+ base model | Not passed. Reduced models pass; 60,000 sampled traces on the base model found no violation (not exhaustive) |
| GATE-09/10 · silicon timing and torn writes | Not run, no silicon. Emulated cycle estimates exist (not silicon). A literature survey already fails GATE-10 as worded |
| GATE-11 · hash-family independence review | Not run |
| Rust twin · independent re-implementation · cryptographer review | Not run |

See [`docs/validation/validation-gates.md`](docs/validation/validation-gates.md) for the full table. Hazard rates in the governance simulations are illustrative, not measured. Novelty has not been patent-searched.

## Quick start

Requires `gcc` and `python3`. `arm-none-eabi-gcc` is optional (the size gate runs in CI).

```sh
git clone https://github.com/kiruthikpurpose/KRYPTARA.git && cd KRYPTARA
pip install -r requirements.txt            # requirements-dev.txt adds z3, cbor2 and PQC libraries
make help                                  # list targets
make check                                 # all 48 checks
make step                                  # waist: C vs model vs golden vectors
make arch                                  # architecture fitness rules and self-test
make audit                                 # documentation audit
```

## Repository map

```text
src/            W1 core (ac_step.c, policy8.c, policy8_prov.c, kernel.c, ac_waist.h, waist-v1.abi),
                W2 boundary & parsers (ac_evidence.c, ac_cbor.c, ac_c2sp.c),
                crypto providers (ac_provider_lms.c, ac_shake256.c, ac_provider_shake.c,
                ac_provider_slhdsa.c, ac_provider_mldsa.c),
                Slice-3/4 & W3 (ac_catchup.c, ac_snapshot.c, ac_waist_v2.c, ac_platform.h, ac_platform_mem.c),
                quarantined legacy (src/legacy/policy8_v1_unsafe.c), prototypes/ (C, Python, Rust twin)
models/         Independent Python models, adversary theory, multi-domain epoch lattice,
                C2SP checkpoint verifier, RFC 9162 inclusion/consistency, differential checkers
tests/          C tests, fuzzing (policy8, CBOR), power-cut tear sweep, C2SP, real LMS E2E,
                red-team R2 harness, golden vectors (tests/vectors/)
simulations/    Governance and hazard simulations, TLA+ models
scripts/        Check runners, architecture/legacy-quarantine and mutation tooling, ceremony tool
docs/           Theory, architecture, specifications, ADRs, validation, research, next-improvements roadmap
research-archive/  Historical provenance only (see research-archive/ARCHIVE_DISCLAIMER.md)
```

## Documentation

| Start with | |
|---|---|
| [`docs/vision-and-scope.md`](docs/vision-and-scope.md) | Identity, scope, what the name can defensibly mean |
| [`docs/architecture/target-architecture.md`](docs/architecture/target-architecture.md) | Where the code stands and the path forward |
| [`docs/theory/mathematical-foundations.md`](docs/theory/mathematical-foundations.md) | The three theorems |
| [`docs/research/evidence-register.md`](docs/research/evidence-register.md) | Every claim with its class and check |
| [`docs/research/next-improvements-roadmap.md`](docs/research/next-improvements-roadmap.md) | Prioritized next engineering, formal, and hardware milestones |
| [`docs/specifications/requirements.md`](docs/specifications/requirements.md) | Requirements and traceability |
| [`docs/decisions/`](docs/decisions) | Architecture decision records |
| [`docs/index.md`](docs/index.md) | Everything else |

## Roadmap

<img src="docs/assets/roadmap.svg" alt="Roadmap to the T0 freeze" width="100%">

Open decisions for the maintainer: the GATE-07 size budget, the lost-escrow-key conflict ([OQ-14](docs/research/open-questions.md)), and the meaning of "Yielding" in the project name ([OQ-01](docs/research/open-questions.md)).

## Contributing, security, citing

[CONTRIBUTING](CONTRIBUTING.md) · [Code of conduct](CODE_OF_CONDUCT.md) · [Governance](GOVERNANCE.md) · [Security policy](SECURITY.md) · [Support](SUPPORT.md) · [Changelog](CHANGELOG.md) · [Cite this work](CITATION.cff)

## Licence

Copyright 2026 Kiruthik. Licensed under the [Apache License, Version 2.0](LICENSE). Third-party material under `research-archive/` and `src/legacy/` keeps its original terms ([NOTICE](NOTICE)).

Created and maintained by **Kiruthik M R** ([@kiruthikpurpose](https://github.com/kiruthikpurpose)).
