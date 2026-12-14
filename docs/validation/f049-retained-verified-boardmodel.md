# F_049 — Native Retained Verified BoardModel Snapshot

**Status:** Implementation merged; final qualification disposition is recorded in the [authoritative closure receipt](https://github.com/july-rust/BoardSI/pull/735#issuecomment-7700399802).  
**Baseline:** protected `main@c3ab408eabac3152dfaee55a55f78cee4cd63e14`.  
**Branch:** `feature/f049-retained-verified-boardmodel`.

## Objective

Retain the exact `LoadedBoard` decoded from the same private SQLite image used by F_048 to calculate the Native document SHA-256 and the unchanged F_047 v2 `RunConfigurationSnapshot`.

Expose immutable access to the retained `BoardModel`, the Native read-only disposition and optional `GerberDrillEvidence`. Do not reopen or independently reload the source file to provide these values.

## Implementation contract

- `VerifiedRunConfigurationSnapshot` owns an `Arc<LoadedBoard>` captured by the existing `store::load_bound()` call.
- `model()` returns an immutable reference to the original decoded `BoardModel`.
- `is_read_only()` and `drill_evidence()` forward the exact Native reader metadata/evidence.
- Cloning the wrapper shares the same retained `LoadedBoard`; it does not deep-copy board geometry.
- Equality remains based on the unchanged `RunConfigurationSnapshot` identity.
- F_047 v2 canonical encoding, F_048 exact-image SHA, Native schema and F_045 grid contracts remain unchanged.
- `verify_against()` recaptures the requested path. A changed file that can be recaptured with the original selection and grid returns `Ok(false)` if its identity differs. Native or configuration capture failures return `Err`, preserving F048 fail-closed behavior. The original wrapper retains its captured model.

## Regression coverage

The existing F043/F044 saved Native fixture is extended to check:

- Retained BoardModel semantics and full BoardModel digest match the v2 snapshot.
- Native read-only state and optional drill-evidence presence match the independently loaded F043/F044 fixture. The fixture checks presence, not a dedicated positive Gerber evidence payload or a read-only=true case.
- Cloned wrappers point to the same retained BoardModel allocation. Immutable access and lack of public mutation/constructor are verified by API inspection; no dedicated compile-fail or clone-drop test is claimed.
- Replacing the original path with a different valid Native document makes `verify_against()` return false without changing the retained model or its original document digest.
- Existing invalid port, unsupported extension, wrong grid, source preservation and F_048 binding checks remain in place.

## Explicit exclusions

No Worker/IPC, Qt, Solver, RLGC, S-parameter, physical connectivity, physical SI, Native schema, file format or dependency changes. The run remains `RUN_CONFIGURATION_SNAPSHOT_CAPTURED_NOT_RUN`; Solver readiness and physical SI remain `NOT_RUN`.

## Qualification evidence — 2026-12-15 KST

- [Implementation PR #735](https://github.com/july-rust/BoardSI/pull/735), exact HEAD `b7f19accd45930566b2d90404e59ebf733033f59`.
- Final PR: 13/13 push-independent pull-request workflows and 52/52 exact-HEAD check runs successful; CodeQL successful. [Codex code review](https://github.com/july-rust/BoardSI/pull/735#issuecomment-7698798161) completed on exact HEAD without findings; unresolved threads 0. Separate Codex security review not run.
- Initial Rustfmt failure corrected. Native Worker macOS job initially cancelled and then passed on targeted rerun. Qt Windows x64 A_021 failed on first attempt and passed on exact-HEAD targeted rerun; root cause remains undetermined. No test or CI gate relaxed.
- Protected squash merge: [`298027407bd12e08d0eb6252a09d84331ab7c3f0`](https://github.com/july-rust/BoardSI/commit/298027407bd12e08d0eb6252a09d84331ab7c3f0). PR HEAD and implementation Main tree both `91bebfffa9b4679ce001ff948453697d178565b6`.
- Main implementation CI: [Numerical core](https://github.com/july-rust/BoardSI/actions/runs/49413003255), [Qt runtime](https://github.com/july-rust/BoardSI/actions/runs/49413003252), [F004 compatibility](https://github.com/july-rust/BoardSI/actions/runs/49413003215) passed; initial Main Push 12/13 passed, with macOS Native Worker cancelled and [targeted rerun](https://github.com/july-rust/BoardSI/actions/runs/49413003340) requested.
- The [authoritative closure receipt](https://github.com/july-rust/BoardSI/pull/735#issuecomment-7700399802) records the final exact implementation Main Push result and documentation-only synchronization result. A cancelled, pending or failed gate is not a PASS; no final completion is asserted before those results are verified.
- Existing saved Native fixture regression passed in Debug and Release on Windows x64, Windows ARM64, macOS ARM64 and Linux x64 at the qualified PR HEAD. Linux Qt offscreen remains provisional.

Run configuration remains `RUN_CONFIGURATION_SNAPSHOT_CAPTURED_NOT_RUN`; Solver readiness and physical SI remain `NOT_RUN`.
