# BoardSI verification hub — evidence, exclusions and negative results

[← Documentation hub](../README.md) · [Development checklist](../development-checklist.md) · [Developer Quickstart](../developer-quickstart.md) · [Architecture](../architecture/README.md)

> **As of 2026-12-13 KST:** This directory contains **bounded verification evidence and historical executed reports**, not a blanket statement that the BoardSI product is validated. **Current implementation and the authoritative first-check/evidence dates belong to the [single checklist](../development-checklist.md).** Frozen PH case contracts and original historical failure results must not be redefined as part of documentation cleanup.

**전체 원본 보고서를 파일 단위로 찾으려면 [158개 검증 보고서 전체 색인](INDEX.md)을 사용하십시오.** 이 색인은 과거 단위 테스트와 미완·실패 데이터를 보존하며 공식 제품 인수 PASS를 의미하지 않습니다.

## Which evidence are you looking for?

| Test family | Entry points | Qualified scope / still blocked |
| :--- | :--- | :--- |
| M0 scalar math | [Numerical foundation](m0-numerical-foundation.md), [numerical contract](../architecture/numerical-contract.md) | Externally supplied scalar R/L/G/C → mathematical two-port S. **NOT** PCB geometry→R/L/G/C |
| M0 Canonical geometry | [Canonical model verification](m0-canonical-board-model.md), [model contract](../architecture/canonical-board-model.md) | Type/identity/coordinate/integrity invariants; not vendor exporter compatibility or whole-board Open/Short |
| M0 Qt, Worker, IPC | [Qt native evidence](m0-qt-native-runtime.md), [follow-up](m0-qt-runtime-followup.md), [M0 gate](m0-completion-gate.md) | Synthetic Native GUI and Worker; **M0 exit BLOCKED** and redistributability NOT_VERIFIED |
| A-series / Preview | [A_035 scoped handoff](a035-p2z-final-preview-acceptance.md), [Qt Preview guide](../../apps/boardsi-qt-prototype/README.md) | Public synthetic PADS subset/Qt 2D Viewer, no SI product acceptance |
| B-series / Reference | [B_009 bounded audit](b009-b-series-final-acceptance.md), [checklist stage B](../development-checklist.md) | Source-owned candidate reference geometry, not full physical return-path or solver approval |
| C-series / Reference & Qt | [Single checklist stage C](../development-checklist.md), [development history](../development-history.md) | Restricted Copper/Gap/Layer/Qt risk evidence, not real PCB electrical acceptance |
| D-series / local Copper | [D_039 contact foundation](d039-same-layer-copper-connectivity-qualification.md), [D_054–D_055 generalized contacts](d054-d055-general-trace-contact-qualification.md) | Any-angle Trace/arc; off-centre Via annulus/SMD pad overlap candidates, **not** canonical full-board electrical graph |
| Native `.bsi` F-series | [F_010 cross-format](f010-native-cross-format-artwork-qualification.md), [F_011 large artwork](f011-native-large-board-artwork-qualification.md), [F_012 inspection](f012-native-board-inspection-qualification.md), [F_013 persistent inspection](f013-native-persistent-inspection-qualification.md), [F_014 Net Search/navigation](f014-native-net-search-navigation-qualification.md), [F_015 Net Highlight/Fit](f015-native-net-highlight-qualification.md), [F_036 Material edit](f036-native-dielectric-material-edit-qualification.md), [F_037 Thickness edit](f037-native-dielectric-layer-thickness-edit-qualification.md), [F_038 Stackup Z reflow](f038-native-stackup-z-reflow-qualification.md), [F_039 Copper thickness](f039-native-copper-layer-thickness-edit-qualification.md), [F_040 integrated Stackup](f040-native-stackup-final-qualification.md), [F_041 Reference Net](f041-native-reference-net-assignment.md), [F_042 Signal Definition](f042-native-signal-definition-qualification.md), [F_043 Manual Port Configuration](f043-native-port-configuration-qualification.md), [F_044 Frequency Sweep Configuration](f044-native-frequency-sweep-configuration.md), [F_045 Frequency Grid Snapshot](f045-deterministic-frequency-grid.md) | F_042 is merged and qualified. F_043 defined software scope is qualified on implementation HEAD `1898904`: PR CI 17/17, Native Worker 3/3 and actual Qt 3/3 native target platforms; physical contact and physical SI remain unqualified. F_044 fixed Linear/Logarithmic Sweep profile configuration is defined-scope qualified (PR #723 17/17, Main Push 13/13, Native/Worker/Qt 3 native platforms); F_045 grid materialization is DEFINED-SCOPE QUALIFIED under PR #727 (exact-head PR CI 17/17, Codex no major findings, Native Model/Snapshot/Worker and actual Qt 3/3 native platforms, exact Main Push CI 13/13); Solver execution and physical SI remain excluded |
| M2 numerical and synthetic fields | [Physical RLGC independent verification plan](m2-rlgc-independent-verification-plan.md) and PH-03/05/06/07 sections below | Ideal mathematically bounded PEC/lossless coupons; not 30 GHz measured PCB or qualified losses |
| PH-08 historical original HMM | [Stage 5B original replay](m2-g2-ph08-stage5b-original-replay-evidence.md) and PH-08 section below | **Gate Q FAIL** retained; no physical go/no-go promotion |
| Formal product acceptance | [U01–U48/T01–T54 checklist](../development-checklist.md) and [v1.0 specification](../specification/BoardSI_Development_Spec_v1.0.md) | A requirement/test number, fixture, or prototype gate is **not** a completed official product acceptance test |

## Evidence label rules

| Label | Meaning | Required documentation |
| :--- | :--- | :--- |
| **PASS (scoped)** | Precisely stated cases and checks passed on specified code/source and host | Date, fixture provenance, exact SHA, OS/toolchain, expected/observed evidence, excluded inputs |
| **PARTIAL** | Supported subset only | What is implemented *and* what fails closed/not accepted |
| **FAIL** | The acceptance condition did **not** pass | Preserve failing evidence and causal uncertainty; no reclassification from newer unrelated tests |
| **BLOCKED** | Required dependency/approval is missing | Named missing gate and how to verify it later |
| **NOT_RUN** | No executed test result | Never convert into PASS by writing a specification or synthetic test |
| **NOT_VERIFIED** | Insufficient evidence for claimed product scope | Do not equate an algorithmic candidate with physical electrical contact |
| **PROPOSED** | Design or reference method, not frozen/accepted | State who/what must approve, and separate from executed cases |

The v1.0 development specification contains T01–T54 acceptance test definitions. These tests are NOT implemented merely because IDs appear in documentation. Separate: format parsing fidelity, electrical/numerical reference solutions, coupling/port conventions, adaptive vs direct sweep, GUI responsiveness, crash recovery, confidentiality and native platform execution. Each future PASS must include sample provenance, reference, model validity, method/units, hash, OS/compiler and observed results.

## M2 PH-03 exact mathematical plate (2026-10-15)

- [Pre-registered PH-03 acceptance contract](m2-ph03-parallel-plate-acceptance-contract.md)
- [G1 FEM evidence and PH-03 test results](m2-g1-lossless-fem-evidence.md)
- [Independent M2 plan and G1→G2 order](m2-rlgc-independent-verification-plan.md)

PH-03 is a numerical mathematical anchor only; no real PCB or 30 GHz physical qualification is implied.

## M2 G2 PH-05 ideal symmetric stripline (2026-10-15)

- [Pre-registered PH-05 acceptance contract](m2-g2-ph05-acceptance-contract.md)
- [Independent FVM method, SHA-256 and numeric reference](m2-g2-ph05-independent-reference.md)
- [FEM PH-05 limited acceptance and regression report](m2-g2-ph05-fem-evidence.md)

The PH-05 class-F **limited synthetic PEC/lossless** coupon passed 81 independent acceptance checks in [CI 38666133102](https://github.com/july-rust/BoardSI/actions/runs/38666133102). It does NOT validate actual PCB loss/roughness, 30 GHz, discontinuities or overall M2.

## M2 G2 PH-06 asymmetric and two-region PEC stripline (2026-10-15)

- [PH-06 immutable acceptance contract](m2-g2-ph06-acceptance-contract.md) — preregistered SHA `15da48ef3753e361d009decd03dbd4516dfd9868`.
- [Independent cell-centred FVM, material interface, source/fixture SHA-256](m2-g2-ph06-independent-reference.md).
- [Measured FEM/FVM comparisons, independent upper/lower ground charge, mesh/geometry/material sweeps](m2-g2-ph06-fem-evidence.md).

PH-06 limited synthetic lossless 2D field acceptance recorded 201 numerical and 57 invariant PASS gates in [CI 38669970099](https://github.com/july-rust/BoardSI/actions/runs/38669970099). This **does not** validate a real PCB, 30 GHz, multilayer microstrip, loss or full M2. The existing PH-05 and PH-03 tests remain mandatory.

## M2 G2 PH-07 multilayer microstrip with mask — 2026-10-15

- [Pre-registered PH-07 acceptance contract](m2-g2-ph07-acceptance-contract.md) (first commit `c11440a1`)
- [Independent Python FVM reference and SHA-256](m2-g2-ph07-independent-reference.md)
- [Rust FEM actual calculation/mesh/boundary/charge evidence](m2-g2-ph07-fem-evidence.md)
- [PR #40](https://github.com/july-rust/BoardSI/pull/40), initial [PH-07 CI run 38674095933](https://github.com/july-rust/BoardSI/actions/runs/38674095933): 740 numerical checks PASS (8 C/C0 cross-method comparisons plus 8 derived Z0/delay comparisons), 0 FAIL.

Only restricted synthetic ideal PEC/quasi-TEM electrostatic class F is supported, with explicit rectangular mask/top/side and layered substrate. PR #40 merged at `c6dce055`; final HEAD `875f314a`, [CI 38674727369](https://github.com/july-rust/BoardSI/actions/runs/38674727369) PASS; real PCB, 30 GHz full-wave and R/G loss models remain Not Run.

## M2 validation audit hardening (#41)

[Executed audit, check taxonomy, native platform ledger and administrative limits](m2-validation-audit-hardening.md). Frozen acceptance contracts remain unchanged.

## PH-08 Stage 4 / Stage 5B (historical FAIL; no physical approval)

- [Original Stage 4 36-row HMM FAIL reproduction](m2-g2-ph08-stage4-original-gateq-reexecution.md): 36/36 rows reproduced, historical uniform quadratic gradient ratios below 1.8, FAIL unchanged.
- [Original Stage 4 Recovery operator selected-case audit](m2-g2-ph08-original-recovery-operator-evidence.md): selected captured binary64 matrices and exact rational algebra, not physical forward-error certification.
- [Gate Q captured binary64 T/R proposals](m2-g2-ph08-gateq-tr-exact-captured-proposed.md): proposed synthetic-only registry; original dataset/reduction proof and prospective policy NOT VERIFIED.
- [Stage 5B private original HMM replay runbook](m2-g2-ph08-stage5b-private-replay-runbook.md): SHA-pinned executable source runs only on an approved isolated private host, never in public GitHub CI; it reproduces the historical FAIL rather than physics approval.
- [Stage 5B archive preflight / original replay boundary](m2-g2-ph08-stage5b-original-replay-evidence.md): previous private archive digest record, GitHub public synthetic integrity tests only. **Original Stage 5B privately re-executed after initial preflight: historical FAIL reproduced with 12/12 rows and 1761/1761 deterministic numerical scalars; public CI remains synthetic only.**

Stage 5B archived and newly reproduced Gate Q remain FAIL; AC-P1 PENDING, PH-08 contract NOT FROZEN, Rust FEM NO-GO, Gate M NOT VERIFIED, physical bound BOUND_NOT_CERTIFIED. Synthetic GitHub CI does not change these statuses.

### F039 Native copper thickness reflow — implemented scope qualified

[Qualification ledger](f039-native-copper-layer-thickness-edit-qualification.md). Copper Missing/Assumed thickness only, exact upper-face reflow, preserved XY and layer IDs, new-only Save As. No physical SI or formal U/T promotion. [Final receipt](https://github.com/july-rust/BoardSI/pull/716#issuecomment-7575692935); original exhaustive scope PARTIAL.

## F040 integrated Stackup qualification — implemented scope qualified

[F040 evidence ledger](f040-native-stackup-final-qualification.md). PR #717 passed 14/14 and Main code commit `3dc3eee30a546a085af459ae17361d3f4d854e33` passed 12/12. Worker four OS targets and Qt B_001 three native platforms passed. F004 binary unit-test execution and source-race diagnostics are added in [PR #718](https://github.com/july-rust/BoardSI/pull/718). Original F038/F039 exhaustive commands remain PARTIAL.

## F041 reference assignment, F042 signal definition, F043 manual Port and F044 Frequency Sweep configuration

[F041 reference assignment ledger](f041-native-reference-net-assignment.md): [PR #719 final receipt](https://github.com/july-rust/BoardSI/pull/719#issuecomment-7610749213), defined scope complete. [F042 signal definition ledger](f042-native-signal-definition-qualification.md): **defined-scope complete** — PR #720 16/16, exact-head Codex zero findings, protected merge `314fcc022e893f4031506516a7cfc7bf1bdf8e7f`; initial Main Windows ARM64 failure was retained and the targeted retry passed, making the corresponding Main Push run SUCCESS. F042 Qt checks passed on four targets (Linux offscreen provisional). Neither stage establishes physical SI, physical continuity or port readiness.

[F043 manual Port configuration ledger](f043-native-port-configuration-qualification.md): **DEFINED-SCOPE QUALIFIED** — PR #722, implementation/test HEAD `18989041181a4eb3c8497d564e2b7e3cadfc3824`; PR CI 17/17, F043 Worker 3/3 native platforms, actual Qt create/edit/remove/reopen 3/3 native platforms, F003 6/6, F004 5/5, exact-HEAD Codex review with no major findings. `CONFIGURED_UNVALIDATED` remains distinct from physical acceptance: physical contact `NOT_VERIFIED`, physical SI and solver readiness `NOT_RUN`.

[F044 fixed Frequency Sweep ledger](f044-native-frequency-sweep-configuration.md): **DEFINED-SCOPE QUALIFIED** — [PR #723](https://github.com/july-rust/BoardSI/pull/723) passed 17/17 CI workflows, exact-HEAD Codex found no major findings and all three review threads were resolved. Protected squash merge Main commit `f0021d0d1606c064f0a68dcf7b3a6788348dcbe0`; exact Main Push CI passed 13/13. Native Model/Extension/Worker and actual Qt create/edit/fail-closed/reopen passed on Windows x64, Windows ARM64 and macOS ARM64. Linux offscreen Qt remains provisional. Profile state is `CONFIGURED_NOT_RUN`; frequency-grid materialization, Solver execution and physical SI are excluded.

F_048 follow-up: [Verified Document–Snapshot Binding](f048-verified-document-snapshot-binding.md) — **DEFINED-SCOPE QUALIFIED**; PR #733 CI 16/16, exact-HEAD Codex no findings, Main Push 13/13; solver and physical SI remain `NOT_RUN`.

F_049: [Retained Verified BoardModel Snapshot](f049-retained-verified-boardmodel.md) — implementation PR #735 merged; unchanged v2 identity with retained immutable model and optional drill-evidence access. [Final qualification receipt](https://github.com/july-rust/BoardSI/pull/735#issuecomment-7700399802). No Worker, IPC, Solver or physical SI promotion.
F_050: [Native Worker Snapshot Capture](f050-worker-snapshot-capture.md) — same-image persisted sweep and bounded read-only Worker receipt; [COMPLETE](https://github.com/july-rust/BoardSI/pull/738#issuecomment-7755571149). No Qt or Solver promotion.

F_051: [Native Qt Snapshot Capture](f051-qt-snapshot-capture.md) — [COMPLETE](https://github.com/july-rust/BoardSI/pull/739#issuecomment-7760210648); read-only F050 capture in the GUI; no Solver authorization.
F_052: [Native Solver Input Handoff](f052-solver-input-handoff.md) — [COMPLETE](https://github.com/july-rust/BoardSI/pull/740#issuecomment-7767602247); immutable verified capture; no Solver authorization.

F_053: [Native Solver Input Preflight](f053-solver-input-preflight.md) — [COMPLETE](https://github.com/july-rust/BoardSI/pull/741#issuecomment-7803307422) for stackup and material diagnostics only. Solver execution remains `NOT_RUN`.

F_054 — [Worker Solver Input Preflight](f054-worker-preflight.md) returns scoped input diagnostics. Solver execution remains `NOT_RUN`.
F_055 — [Qt Solver Input Preflight](f055-qt-preflight.md) displays verified Worker diagnostics. Solver execution remains `NOT_RUN`.
F_056 — [Electrical Connectivity Preflight](f056-electrical-connectivity.md) checks explicit paths in the captured graph.
F_057 — [Worker Connectivity Preflight](f057-worker-connectivity.md) exposes F_056 through the read-only Worker.
F_058 — [Qt Connectivity Preflight](f058-qt-connectivity.md) displays F_057 evidence for the selected port and sweep.
F_059 — [Physical Port Validity Preflight](f059-physical-port.md) checks contact coordinates and differential terminal planes.
F_060 — [Worker Physical Port Preflight Integration](f060-worker-physical-port.md) exposes ordered F059 diagnostics.
F_061 — [Qt Physical Port Preflight Integration](f061-qt-physical-port.md) displays F060 diagnostics.
F_062 — [Physical Port End-to-End Qualification](f062-physical-port.md) compares Core, Worker and Qt.
F_063 — [Solver Readiness Assessment](f063-solver-readiness.md) combines F053, F056 and F059 in Core.

F_064 — [Worker Solver Readiness Integration](f064-worker-readiness.md) exposes F063 in one receipt.
F_065 — [Qt Solver Readiness Integration](f065-qt-readiness.md) displays the combined assessment.
F_066 — [Solver Readiness End-to-End Qualification](f066-readiness.md) checks seven saved configurations.
