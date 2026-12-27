# BoardSI

**Lightweight PCB & BGA Substrate Signal Integrity Program**

BoardSI aims to make **offline, resource-conscious PCB signal-integrity review** practical: import layout data, inspect copper and stackup, identify signal paths and reference nets, configure ports, and eventually calculate validated RLGC, impedance and S-parameters. The design uses a **format-neutral Canonical Board Model**, a Rust core and a Qt desktop UI. **ODB++ is one supported restricted input format, not the internal data model.**

> **G stage closed — 2026-12-28 KST.** Native .bsi analysis now displays impedance, delay and lossless line parameters for four synthetic single-ended stripline and microstrip coupons. Measured PCB accuracy remains unverified. [G acceptance](docs/validation/g008-final-acceptance.md) · [Current checklist](docs/development-checklist.md#stage-g)

> **F stage closed — 2026-12-25 KST.** Native `.bsi` v1 is accepted within its documented scope. This includes supported round trips, stackup edits, port and sweep configuration, deterministic grids, verified snapshots and readiness checks. F covered readiness only. BoardSI remains a Developer Preview. [Final acceptance](docs/validation/f068-final-acceptance.md) · [F checklist](docs/development-checklist.md#stage-f)

> **Earlier milestones — 2026-12-13 KST: Developer Preview / partial functionality.** Native `.bsi` v1 Reader/Writer and restricted five-format source-free Artwork replay passed F_010. F_011 qualifies bounded 10,000-primitive Native Qt replay and 100,000-primitive structural-open/NOT_RENDERED stress. F_012 adds exact stored metadata, stackup, object and provenance inspection. F_013 retains one validated read-only Rust session per open Native document, indexed full ObjectId and stored membership access, and bounded asynchronous Main Qt queries. Four OS passed final code-main Push performance gates (100k mixed cold Open 17.161–58.313 s, warm P95 36–62 ms); implementation and latency hardening protected-merged. F_014 adds exact/substring case-sensitive Net Search, duplicate-name ObjectId separation, stored member navigation and bounded asynchronous selection. PR #686 passed 14/14 workflows and four real Qt platform tests (1,200 timed searches, 100k distinct-Net warm P95 36–47 ms); code is squash-merged. See [F_014 evidence](docs/validation/f014-native-net-search-navigation-qualification.md) and [PR #686](https://github.com/july-rust/BoardSI/pull/686) for acceptance status. See [F_013 evidence](docs/validation/f013-native-persistent-inspection-qualification.md) and [final receipt](https://github.com/july-rust/BoardSI/pull/681) for code-main acceptance and separate documentation-main acceptance. F_015 adds stored Net Highlight, Fit and Clear, exact-reference matching, bounded membership transport and fail-closed selection/lifecycle guards. PR #688 passed 14/14 workflows and exact-head Codex with zero findings; code is squash-merged. Actual code-main Qt F015 receipts passed on four platforms (360 measured highlights, 10k P95 149–254 ms). See [F_015 qualification](docs/validation/f015-native-net-highlight-qualification.md) and [PR #688 final receipt](https://github.com/july-rust/BoardSI/pull/688) for complete acceptance status. F_036 dielectric Material assumption editing and F_037 dielectric Thickness assumption editing now have defined-scope completion receipts, guarded new-only Save As and exact Native round-trip evidence. F_038 exact-Rational downstream Stackup Z reflow passed four-target implemented-scope qualification; original-command gaps remain documented. F_039 Copper Layer thickness reflow is merged and implemented-scope qualified (original scope PARTIAL; [final receipt](https://github.com/july-rust/BoardSI/pull/716#issuecomment-7575692935)). F_040 integrates 4/6/8-copper-layer Native Stackup edits, exact Rational Z reflow, repeated new-only Save As, lossless Canonical/SQLite/BSIG checks and indexed F013 membership inspection. PR #717 passed 14/14 workflows and exact-head Codex found no major issue; Main commit 3dc3eee30a546a085af459ae17361d3f4d854e33 passed 12/12 push workflows. Main Worker tests passed four OS targets and Qt B_001 passed Windows x64/ARM64 and macOS ARM64 (Linux offscreen provisional). F004 binary unit-test execution and improved source-race diagnostics are included in follow-up PR #718. [F_067](docs/validation/f067-stackup.md) maps the original F_038/F_039 gaps to regression tests. F_041 adds explicit Native Reference Net assignment/removal by full ObjectId, independent of imported NetRole, bounded required-extension persistence, indexed inspection and new-only Save As. F041 protected integration passed PR 16/16 and Main 12/12 ([PR #719 final receipt](https://github.com/july-rust/BoardSI/pull/719#issuecomment-7610749213)). F042 adds explicit Single-Ended and ordered Differential P/N signal definitions, stable IDs, required Native extension persistence, conflict rejection, indexed inspection and guarded new-only Save As. Defined-scope acceptance is complete: PR #720 passed 16/16 workflows, exact-head Codex found zero findings, and the change was protected-squash-merged as Main commit `314fcc022e893f4031506516a7cfc7bf1bdf8e7f`. Main push CI passed 11/12; the sole failure is the separate A_021 POUROUT V9 regression on Windows ARM64, while F042-specific Qt checks passed on Windows x64/ARM64, macOS ARM64 and Linux offscreen (provisional). See the [F042 final qualification ledger](docs/validation/f042-native-signal-definition-qualification.md) and [PR #720 final receipt](https://github.com/july-rust/BoardSI/pull/720). F_043 adds manually configured Single-Ended 2-Port and Differential 4-Port Native Port mappings with required-extension persistence, Worker/Qt Save As and source-free reopen; its defined software scope is qualified on three native target platforms (PR #722). F_044 fixed Linear/Logarithmic Frequency Sweep profile configuration and lossless Native persistence are defined-scope qualified: PR #723 passed 17/17 CI, exact-head Codex found no major findings, and Main Push passed 13/13; Native Model/Extension/Worker and actual Qt qualification passed on Windows x64, Windows ARM64 and macOS ARM64 ([qualification ledger](docs/validation/f044-native-frequency-sweep-configuration.md)). The saved profile remains CONFIGURED_NOT_RUN; frequency-grid materialization and Solver execution are not included. Signal definitions do not configure physical ports or prove electrical continuity. Reference selections do not establish physical continuity or solver readiness. No production CAD converter, full electrical connectivity analyzer, shipping installer or physically validated PCB SI solver claim. [What is actually verified?](docs/development-checklist.md)

[**Documentation hub / 문서 시작**](docs/README.md) · [Developer Quickstart](docs/developer-quickstart.md) · [Specification v1.0](docs/specification/BoardSI_Development_Spec_v1.0.md) · [Development checklist](docs/development-checklist.md) · [Validation](docs/validation/README.md)

## What works, what is planned

| Area | Implemented and scope-tested today | Not yet product-qualified |
| :--- | :--- | :--- |
| **Import & Artwork** | Restricted PADS V9.4-MILS, bounded ODB++, KiCad 9 straight tracks/normal through vias, IPC-2581C inline Line/Polyline, Gerber X2 circular D03 flashes + decimal metric Excellon drill observations; Native `.bsi` v1 source-free Qt Artwork for supported subsets, bounded 10,000-primitive display | Full CAD dialects/vendor exports, full-board normalization, unrestricted geometry/render capacity, independent vendor equivalence |
| **Native inspection** | F_012/F_013/F_014 read-only Main Qt Inspector; persistent validated snapshot, full ObjectId and stored Net/Layer membership index, case-sensitive exact/substring Net Search and visible member navigation, exact stored coordinates/dimensions, paged provenance, structural-only inspection when artwork is NOT_RENDERED; measured interactive warm queries on four OS | Unrestricted geometry/vendor coverage, arbitrary-board performance guarantee, physical contact or electrical SI |
| **Native Reference Net assignment** | F_041 explicit user assignment/removal, source-bound selection, source-free reopen, required-extension persistence and preservation across Stackup edits; see [qualification ledger](docs/validation/f041-native-reference-net-assignment.md) | Physical reference geometry, return paths and solver readiness not qualified; final acceptance in PR #719 |
| **Native Signal Definition** | F_042 explicit Single-Ended and ordered Differential P/N, full Net ObjectId, add/edit/swap/remove, conflict rejection, bounded required extension, indexed inspection and guarded new-only Save As; PR #720 16/16, exact-head Codex 0, protected Main merge | Physical ports, automatic pairing inference, electrical continuity, return path and physical SI are not qualified; Main 11/12 due to separate A_021 Windows ARM64 regression |
| **Native Stackup editing** | F_036 Material Dk/Df and F_037 Thickness edits; F_038 exact downstream Z reflow; F_039 Copper thickness reflow; F_040 integrated 4/6/8-layer exact Stackup editing, repeated new-only Save As and independent Canonical/SQLite/BSIG/Indexed-session qualification | [F_067 evidence and limits](docs/validation/f067-stackup.md); no general Stackup editor, physical stackup validation or Solver readiness |
| **Copper contact** | Source-local finite-width trace-to-trace and off-centre trace-to-Via conductive annulus / circular, square, rectangular SMD-pad **geometry candidates** ([D_054/D_055 evidence](docs/validation/d054-d055-general-trace-contact-qualification.md)) | Proven whole-board electrical Open/Short, thermal/pour/plating completeness, new-candidate integration into the actual Qt global connectivity graph |
| **Execution** | Rust Canonical integrity model, isolated Worker IPC, Qt Widgets and optional GPU-first artwork backends; native regression evidence on supported platforms | Complete Import→Port→Solver→Results user journey, resilience/packaging/clean-system redistributable release |
| **Numerics** | Mathematical **supplied scalar** RLGC→uniform 2-port S; research-only restricted PEC/lossless 2D FEM coupons | Accurate board-geometry→frequency-dependent physical RLGC, multiconductor coupling, 30 GHz PCB validation, final Touchstone workflow |
| **PH-08 physical gate** | Historical failure reproduced in controlled evidence | Gate Q **FAIL**; original physical acceptance **not approved** |

**The planned product** targets Windows x64, Windows ARM64 and macOS Apple Silicon (arm64); Linux is also used for provisional native CI. Successful source build or synthetic CI is **not** an installer, release, physical qualification or formal acceptance of U01–U48/T01–T54. See the [M0 completion gate](docs/validation/m0-completion-gate.md).

## Developer starting point

Requirements for the documented source baseline: Rust **1.75.0** (repository toolchain), C++17, CMake **≥3.21**, Qt **≥6.5** (tested configurations document Qt 6.8.3). From the repository root:

```sh
cargo fmt --all -- --check
cargo clippy --locked --workspace --all-targets -- -D warnings
cargo test --locked --workspace

# Restricted PADS signature / geometry examples (public synthetic only).
cargo run --locked -p boardsi-import --bin boardsi-import-probe -- \
  crates/boardsi-import/tests/fixtures/pads_via_round_through_v94.asc
cargo run --locked -p boardsi-import --bin boardsi-import-artwork -- \
  crates/boardsi-import/tests/fixtures/pads_via_round_through_v94.asc \
  --trace-pad-via-contacts-v1
```

The last command reports **local copper-area candidates only**, not electrical network connectivity or SI. For **Qt Widgets/Worker build instructions, Windows developer launcher, model fixtures and troubleshooting**, use the [complete Quickstart](docs/developer-quickstart.md). The [importer](crates/boardsi-import/README.md) and [Qt Preview](apps/boardsi-qt-prototype/README.md) READMEs provide component-specific details.

## Project structure and documentation

| Path | Responsibility |
| :--- | :--- |
| `crates/boardsi-import/` | Restricted CAD source parsing, geometry/provenance and local contact candidates |
| `crates/boardsi-native/` | SQLite v1 / BSIG Native Reader, Writer and compatibility |
| `apps/boardsi-native-file/` | Native file Worker, bounded source-free Artwork and snapshot-bound inspection receipts |
| `crates/boardsi-model/` | Shared Canonical Board Model and structural validation |
| `crates/boardsi-numerics/` | Supplied scalar RLGC and single-ended 2-port mathematics |
| `crates/boardsi-ipc/` | Versioned local Worker IPC contracts |
| `apps/boardsi-worker/` | Isolated Rust Worker and synthetic model evidence |
| `apps/boardsi-qt-prototype/` | Qt Widgets Preview, Artwork viewer, runtime/harness |
| `docs/specification/` | **Normative** approved v1.0 product requirements and U/T definitions |
| `docs/architecture/` | Architecture decisions and scope-bound contracts |
| `docs/validation/` | Per-test executed evidence, failures, accepted limits |
| `docs/development-checklist.md` | **Only** authoritative live A/B/C/D and U/T implementation ledger |
| `docs/audits/` | Date-pinned audits; historical snapshots, not guaranteed current truth |

[Architecture map](docs/architecture/README.md) · [Validation index](docs/validation/README.md) · [Project management](docs/project-management.md) · [Preview-first development policy](docs/preview-delivery-playbook.md) · [Recent documentation audit](docs/audits/2026-11-07-documentation-audit.md).

## Product boundary and evidence integrity

The v1.0 *target workflow* is **Import → Artwork → Stackup/Materials → Reference Nets → Signals/Ports → Frequency & Resources → Run/Results**. This **is not** a declaration that the whole workflow currently works. The initial product excludes whole-board 3D full-wave EM and unvalidated discontinuity models; BGA/Substrate support does not imply full bump, solder-ball, Cu-pillar or wirebond physics.

Historical PH-08 Stage 4 and authorized private **Stage 5B** original HMM replay preserved **Gate Q FAIL**; synthetic mathematical CI does not overturn it. **AC-P1 PENDING; T/R PROPOSED_NOT_FROZEN; PH-08 contract NOT_FROZEN; Rust FEM NO_GO; Gate M NOT_VERIFIED; physical BOUND_NOT_CERTIFIED.** See the [PH-08 evidence and limitations](docs/validation/README.md), the [independent M2 validation audit](docs/validation/m2-validation-audit-hardening.md) and [original replay record](docs/validation/m2-g2-ph08-stage5b-original-replay-evidence.md).

## Security, licensing and contributing

- **Offline/confidential first:** never commit or upload employer PCB artwork, design exports, netlists, stackup, Touchstone data, customer results, credentials or private filesystem paths. CI uses public-licensed or synthetic fixtures only.
- **No implied distribution grant:** public source visibility does not establish open-source reuse rights or satisfy Qt/third-party distribution obligations. Production installers and licensing remain unqualified.
- **Strict verification:** keep source SHA, platform, test scope, evidence date and negative/uncertain outcomes. A green build is not physical model validation.
- **Efficient documentation:** the current classifier skips many Rust/Qt/FEM jobs for eligible root and `docs/` Markdown edits, **but component READMEs and some M0 F6/F7 workflows are not yet covered**. [CI gap #513](https://github.com/july-rust/BoardSI/issues/513) documents the required one-time workflow correction. Required branch-protection checks are never bypassed.

[Contributing guide](CONTRIBUTING.md) · [Security policy](SECURITY.md) · [Documentation conventions](docs/README.md).
