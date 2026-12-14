# F_048 — Native .bsi Verified Document–Snapshot Binding

**Status:** IMPLEMENTATION SUBMITTED — CI, independent review, merge and Main receipt pending.  
**Baseline:** `main@9ff5d2c01d0163b4fbd8337e3eceb12fe7331809`.

## Defined scope

`boardsi_native::VerifiedRunConfigurationSnapshot::capture(path, port_id, grid)` reads a single private SQLite image, validates it with the existing Native Reader and derives the exact-byte SHA-256 from the very image deserialized read-only. The unchanged F047 v2 snapshot binds the decoded BoardModel, selected F043/F042 configuration and exact F045 grid. The wrapper has private fields and no constructor from a caller-provided digest, BoardModel or v2 snapshot. `snapshot()` is read-only; `verify_against(path)` recaptures rather than treating the original file path as a live lease.

## Safety and limits

- Existing 512 MiB file budget, header and v1 schema validation, foreign key/integrity and canonical checks are retained.
- The private buffer is allocated once using SQLite's allocator; the existing pinned rusqlite 0.30 serialize feature transfers ownership to a read-only in-memory connection. Allocation, I/O and validation failure reject capture. No SQLite source reopen, scratch file or original-file write.
- WAL, SHM and rollback-journal companions are rejected before and after capture. A bounded second source hash rejects observed path replacement and byte changes; the actual digest/model association is independent of that check.
- The guarantee refers to the exact validated captured bytes, not a persistent path lock, immunity to hostile concurrent writers or a cryptographic source signature. Native opaque extensions are covered by document SHA, not by the BoardModel digest.
- Existing `RunConfigurationSnapshot::capture` remains caller-asserted; it cannot construct the verified wrapper. The v2 encoding and golden vectors are unchanged.

## Required evidence

- Exact document SHA and independently decoded BoardModel digest; valid saved F043/F044 fixture; repeatability.
- Deterministic replacement between capture and decode; sidecar, missing and corrupt input rejection; source preservation.
- Stale changed geometry and wrong port/grid/unsupported extension rejected or distinguished.
- Existing Native Compatibility, workspace debug/release and three native platform qualification, documentation checks, exact-HEAD review, protected merge and exact Main Push evidence.
- Final receipt will be recorded on the implementation PR after evidence exists.

No Native SQLite schema, Worker/IPC, Qt, solver, RLGC or S-parameter implementation changes.

Run configuration: `RUN_CONFIGURATION_SNAPSHOT_CAPTURED_NOT_RUN`. Solver readiness and physical SI remain `NOT_RUN`.
