# F_049 — Native Retained Verified BoardModel Snapshot

**Status:** IMPLEMENTATION IN PROGRESS — qualification pending.  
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
- `verify_against()` recaptures the requested path. A valid changed file returns `Ok(false)`; the original wrapper continues to expose the original retained model.

## Regression coverage

The existing F043/F044 saved Native fixture is extended to check:

- Retained BoardModel semantics and full BoardModel digest match the v2 snapshot.
- Native read-only state and optional drill-evidence presence are preserved.
- Cloned wrappers point to the same retained BoardModel allocation.
- Replacing the original path with a different valid Native document makes `verify_against()` return false without changing the retained model or its original document digest.
- Existing invalid port, unsupported extension, wrong grid, source preservation and F_048 binding checks remain in place.

## Explicit exclusions

No Worker/IPC, Qt, Solver, RLGC, S-parameter, physical connectivity, physical SI, Native schema, file format or dependency changes. The run remains `RUN_CONFIGURATION_SNAPSHOT_CAPTURED_NOT_RUN`; Solver readiness and physical SI remain `NOT_RUN`.

## Qualification evidence

The following evidence will be filled from the exact final PR HEAD and protected Main merge; pending items are not PASS:

- Implementation PR and exact HEAD: PENDING
- PR workflow results: PENDING
- Exact-HEAD Codex review and unresolved review threads: PENDING
- Protected squash merge SHA: PENDING
- Exact Main Push workflow results: PENDING
- Final documentation synchronization: PENDING

A successful unit test or PR run alone does not complete F_049. Defined-scope completion requires the exact final source, review, protected merge, Main Push and synchronized evidence.
