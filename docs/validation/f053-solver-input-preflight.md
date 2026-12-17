# F_053 — Native Solver Input Preflight

**COMPLETE** for the input checks defined below. First PR evidence on 2026-12-16 KST. [Final verification on 2026-12-17 KST](https://github.com/july-rust/BoardSI/pull/741#issuecomment-7803307422). Solver readiness and physical SI remain `NOT_RUN`.

Baseline: `58398708b067cee8c7c74e619d4d9e5a85f02be3`; [F052 COMPLETE](https://github.com/july-rust/BoardSI/pull/740#issuecomment-7767602247).

## Contract

`SolverInputPreflight::inspect(&SolverInputHandoff)` returns deterministic scoped diagnostics bound to the original snapshot, document/model digests and selected port/signal/profile IDs. No source access, model clone, rehash or grid regeneration. Read-only disposition preserved. Existing Native structural admission guarantees known contiguous adjacent faces and unique layer order; missing dimensions/material are now explicit blockers. Entire stackup is inspected, including masks; unsupported Other blocks. C004 material audit is reused at exact captured first/last grid endpoints (including DC), projected through its existing binary64 boundary. Exact checked rational comparison against binary64 band bounds prevents accepting a rounded-outside endpoint; unrepresentable comparison blocks conservatively. No fabricated lossless or smooth-copper evidence. C004 supports assumed input only; confirmed, zero-Df without explicit lossless evidence, missing properties and unsupported conditions block.

CHECKS_PASSED means only these checks passed. Eight physical checks remain NOT_EVALUATED. Original snapshot/solver readiness/physical SI remain NOT_RUN (snapshot state CAPTURED_NOT_RUN); no solver execution, S data, cache authorization or new schema. Diagnostic receipt is not a solver model or authority.

## Qualification

F050 shared persisted fixture plus explicit synthetic assumptions; single/differential, linear/log, DC/no DC, exact identity, repeated inspection, source deletion, missing dimensions/material, missing properties/band, unsupported confirmed, zero Df, incomplete provenance, out-of-band including rounded endpoint, Native rejection of invalid contiguous stackup and read-only extension. Compile-fail unverified model. F008 restriction remains. Missing entire stackup/copper cannot coexist with the F043 selected contact geometry and is defensively blocked; no forged handoff. Existing CI policy unchanged. Rust results come from GitHub Actions.

## Verification results

[PR #741](https://github.com/july-rust/BoardSI/pull/741) and the [signed Main commit](https://github.com/july-rust/BoardSI/commit/6bea6c2a8852fd372bde3850b22cf460628cf9f4) each passed 13/13 workflows. [Codex](https://github.com/july-rust/BoardSI/pull/741#issuecomment-7769694631) reported no findings on `2a6ed967c84f9801ff81e1a944cdd8f6c016eac9`. Its tree matches Main at `677d44d0bdb5f99d074706e4e09d1581fa9b510d`.

The [PR](https://github.com/july-rust/BoardSI/actions/runs/49789981303) and [Main](https://github.com/july-rust/BoardSI/actions/runs/49932312072) numerical workflows each passed 32/32 F_053 cases. Linux x64, Windows x64, Windows ARM64 and macOS ARM64 each ran the [three integration tests](../../apps/boardsi-native-file/tests/f053_solver_input_preflight.rs) and the [compile-fail test](../../crates/boardsi-native/src/solver_input_preflight.rs) in Debug and Release.

Earlier revisions required formatting and a test-only Clippy correction. [PR Qt](https://github.com/july-rust/BoardSI/actions/runs/49789981240) recorded a macOS cancellation and a Windows x64 A_021 failure. Main recorded a macOS numerical cancellation and a [Windows ARM64 A_022 failure](https://github.com/july-rust/BoardSI/actions/runs/49932312136/job/153898914154). All affected jobs passed on retries of their respective commits without relaxing the tests. The initial causes remain unconfirmed. The [final receipt](https://github.com/july-rust/BoardSI/pull/741#issuecomment-7803307422) preserves the run and artifact IDs.
