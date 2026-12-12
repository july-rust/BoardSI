# F_043 Native Manual Port Configuration — Qualification Ledger

**Status: DEFINED-SCOPE QUALIFIED — PR #722**  
**Qualification date:** 2026-12-12 KST  
**Branch:** `f043-manual-port-configuration`  
**Implementation and test HEAD:** `18989041181a4eb3c8497d564e2b7e3cadfc3824`  
**PR:** [#722](https://github.com/july-rust/BoardSI/pull/722)

This ledger records the executed acceptance evidence for the defined F_043 software scope. The result does not qualify physical electrical connectivity, physical SI, or solver readiness.

## 1. Scope

F_043 adds manually configured Native Port definitions on top of F_041 Reference Net Assignment and F_042 Signal Definition.

- Single-Ended: two physical single-ended ports, Near then Far.
- Differential: four physical single-ended ports in canonical order: Near P, Near N, Far P, Far N.
- Each port stores exact Signal Net, Reference Net, Signal Contact and Reference Contact identities.
- Contact identity is a persisted Canonical `ConnectivityNode` ObjectId; geometry remains owned by the Canonical ConnectivityGraph.
- Each port stores an exact positive rational single-ended Zref in ohms, integer XY terminal-plane normal, Source/Load direction and explicit termination state.
- Saved records remain `CONFIGURED_UNVALIDATED`.

F_043 does not certify copper continuity, return-path continuity, physical contact suitability, solver readiness, mixed-mode conversion, or S-Parameter results.

## 2. Native persistence contract

- Required extension: `org.boardsi.user.port-configuration`, version 1.
- Payload magic: `BPORT001`; SHA-256 integrity trailer.
- Per-extension payload limit: 4 MiB; aggregate F041/F042/F043 user-extension limit: 12 MiB.
- Full ObjectId identity is persisted in addition to the SQLite object-row reference.
- Unsupported required versions, malformed payloads, invalid object references, checksum errors, invalid model records, stale source snapshots, and invalid destinations fail closed.
- SQLite v1 DDL, BSIG v1 geometry encoding and existing F041/F042 extension formats are preserved.

## 3. Implementation accepted

- Worker `save-port-configuration` supports add/edit/remove.
- Worker verifies the accepted source digest and writes only to a new Save As destination; the original source remains unchanged.
- Port configurations are available through Native inspection alongside Connectivity Nodes.
- Qt provides manual create/edit/remove flows and displays the unvalidated physical status.
- Editing preserves the selected configuration identity; stale selection and configuration-ID collision attempts are rejected.
- Full-width positive i128 rational Zref text is accepted up to the complete 79-character numerator/denominator representation.

## 4. Exact-HEAD execution evidence

All evidence below is tied to implementation/test HEAD `18989041181a4eb3c8497d564e2b7e3cadfc3824`.

### Required PR workflows

- PR CI: **17/17 workflows completed successfully** on the exact implementation HEAD.
- F043 Native Port Worker Qualification: [run #48965273326](https://github.com/july-rust/BoardSI/actions/runs/48965273326) — Windows x64, macOS ARM64 and Windows ARM64 jobs all PASS (3/3). Each job passed `cargo fmt --all -- --check`, `cargo test -p boardsi-model --locked` and `cargo test -p boardsi-native-file --locked`.
- Model test output per platform: 25 unit tests and 27 integrity integration tests passed. Native-file main test binary: 21/21 passed; subsequent test suites in the job also passed.
- F043 Worker regressions passed on all three platforms: full-width positive i128 Zref; invalid-contact/no-file-change; stale snapshot and missing Reference Assignment; Single-Ended two-port round-trip and corrupt-payload fail-closed; Differential four-port round-trip and independent SQLite oracle.
- Qt Runtime: [run #48965273361](https://github.com/july-rust/BoardSI/actions/runs/48965273361) — actual native Qt jobs passed on Windows x64, macOS ARM64 and Windows ARM64 (3/3).
- The Qt native jobs execute the F043 actual UI qualification through `runF043PortQualification()` in `apps/boardsi-qt-prototype/f011_selftest.h`. Logs on all three platforms record `F043 actual Native Qt Single-Ended/Differential Port create/remove/fail-closed/reopen PASS`; the F043 evidence is included in each verified F011 durable qualification receipt.
- The Qt evidence covers nine exact ConnectivityNode identities including an unassigned contact; Differential 4-port creation and edit; Single-Ended 2-port creation; full-width Zref edit/reopen; immutable configuration ID and collision rejection; stale-selection rejection; invalid/unassigned Reference Contact rejection; removal of both configurations; source digest preservation; and source-free reopen.
- Receipt artifacts: `f011-native-artwork-Windows x64`, `f011-native-artwork-Windows ARM64`, and `f011-native-artwork-macOS ARM64` from Qt Runtime run #48965273361.
- Linux x86_64 Qt offscreen job also passed in run #48965273361, but remains provisional and is not counted as one of the three native target platforms.
- F003 Native Resilience: [run #48965273267](https://github.com/july-rust/BoardSI/actions/runs/48965273267) — 6/6 jobs PASS.
- F004 Native Compatibility: [run #48965273311](https://github.com/july-rust/BoardSI/actions/runs/48965273311) — 5/5 jobs PASS.

### Independent review

- Codex independently reviewed the exact implementation/test HEAD `18989041181a4eb3c8497d564e2b7e3cadfc3824` and reported: “Didn't find any major issues.”
- All five F_043 inline review threads are resolved. The full-width i128 finding was fixed by accepting 79 characters and adding a regression test that asserts the complete `i128::MAX / (i128::MAX - 1)` representation is 79 characters.

## 5. Qualification matrix

| Area | Result | Evidence / boundary |
|---|---|---|
| Single-Ended 2-port model and Worker round-trip | PASS | Exact Near/Far mapping, Native reopen and Zref checks |
| Differential 4-port model and Worker round-trip | PASS | Near P, Near N, Far P, Far N; independent SQLite payload oracle |
| F040 Stackup and board geometry preservation | PASS | Stackup layers, traces and Connectivity Nodes remain unchanged |
| F041/F042 data preservation | PASS | Signal Definitions and Reference Assignments survive Port edits/removal |
| Exact contact identity and net resolution | PASS | ConnectivityNode identity lookup and contact-to-net validation |
| Invalid/unassigned contacts, missing Reference Assignment and stale source | PASS | Negative Worker tests fail closed |
| Existing destination and original source preservation | PASS | Save As only; occupied destination bytes and source digest preserved |
| Extension integrity and compatibility | PASS | Checksum, full ObjectId identity, unsupported version and oversized payload rejection |
| Zref and terminal-plane validation | PASS | Zero/negative Zref, invalid plane and full-width i128 regression |
| Qt create/edit/remove, stale selection and reopen | PASS | Actual Qt execution on Windows x64, Windows ARM64 and macOS ARM64 |
| Physical contact suitability / copper continuity | NOT_VERIFIED | Requires separate physical geometry/electrical evidence |
| Physical SI / solver readiness | NOT_RUN | Explicitly outside F_043 scope |

## 6. Explicit exclusions

- Physical Port/contact certification, copper continuity and return-path continuity.
- Solver readiness, RLGC extraction, S-Parameter analysis, mixed-mode transformation, TDR and Eye analysis.
- Automatic Port candidate discovery or automatic mapping.
- Unrestricted vendor-CAD compatibility beyond the qualified Native workflow.

`CONFIGURED_UNVALIDATED` is a saved configuration state, not a physical or electrical PASS.

## 7. Acceptance

**F_043 defined software scope is QUALIFIED.** Implementation, Native persistence, Worker tests, actual Qt create/edit/remove/reopen workflow, three native target platforms, regression checks and exact-HEAD independent review have passed. Physical contact remains `NOT_VERIFIED`; physical SI remains `NOT_RUN`. These exclusions are intentional and must not be promoted to product acceptance.
