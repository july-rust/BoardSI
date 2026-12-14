# F_048 — Native .bsi Verified Document–Snapshot Binding

**Status:** DEFINED-SCOPE QUALIFICATION COMPLETE — verified 2026-12-14 KST.  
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
- [Final receipt on implementation PR #733](https://github.com/july-rust/BoardSI/pull/733#issuecomment-7687818459).

No Native SQLite schema, Worker/IPC, Qt, solver, RLGC or S-parameter implementation changes.

Run configuration: `RUN_CONFIGURATION_SNAPSHOT_CAPTURED_NOT_RUN`. Solver readiness and physical SI remain `NOT_RUN`.

## Final qualification receipt — 2026-12-14 KST

- [Implementation PR #733](https://github.com/july-rust/BoardSI/pull/733), corrected final source HEAD `ba7764a3d07e20fc9391be08180e250eb2675a1d`.
- Initial HEAD: 10/16 workflows succeeded; six failed due to E0596 fixture ownership and Clippy test-module ordering. Both corrected without changing product logic or reducing CI gates.
- Corrected PR: 16/16 workflows succeeded. [Numerical core](https://github.com/july-rust/BoardSI/actions/runs/49196250128), [Qt runtime](https://github.com/july-rust/BoardSI/actions/runs/49196250130), [Native Worker](https://github.com/july-rust/BoardSI/actions/runs/49196250171), [F004 compatibility](https://github.com/july-rust/BoardSI/actions/runs/49196250082).
- [Exact-HEAD Codex code review](https://github.com/july-rust/BoardSI/pull/733#issuecomment-7683197642): complete, no findings or unresolved review threads. Separate security review not run.
- Protected squash merge [90b6170e](https://github.com/july-rust/BoardSI/commit/90b6170e5425d88db57c89ef54dfc95eefa4a106), full SHA `90b6170e5425d88db57c89ef54dfc95eefa4a106`, at 12:15:51 KST.
- Exact implementation Main Push: 13/13 workflows succeeded. [Numerical core](https://github.com/july-rust/BoardSI/actions/runs/49204106865), [Qt runtime](https://github.com/july-rust/BoardSI/actions/runs/49204106782), [Native Worker](https://github.com/july-rust/BoardSI/actions/runs/49204106831), [F004 compatibility](https://github.com/july-rust/BoardSI/actions/runs/49204106717).
- Main numerical job logs confirm both bound-image tests and the saved F043/F044/F048 fixture regression in debug and release on all four platforms.

| Main numerical job | Debug + release passed | Failed |
|---|---:|---:|
| [Windows x64](https://github.com/july-rust/BoardSI/actions/runs/49204106865/job/151368255956) | 2296 | 0 |
| [Windows ARM64](https://github.com/july-rust/BoardSI/actions/runs/49204106865/job/151368255988) | 2296 | 0 |
| [macOS ARM64](https://github.com/july-rust/BoardSI/actions/runs/49204106865/job/151368255925) | 2298 | 0 |
| [Linux x64](https://github.com/july-rust/BoardSI/actions/runs/49204106865/job/151368255931) | 2298 | 0 |
| Total test executions | 9188 | 0 |

Counts are test executions, not unique test cases. Qt and Native Worker qualification on Windows x64, Windows ARM64 and macOS ARM64 passed; Linux Qt offscreen remains provisional. The defined implementation scope is complete; existing safety limitations and NOT_RUN solver/physical SI states remain unchanged.
