# F_053 — Native Solver Input Preflight

**Status:** Qualification pending. No PASS asserted before exact HEAD and Main evidence.

Baseline: `58398708b067cee8c7c74e619d4d9e5a85f02be3`; [F052 COMPLETE](https://github.com/july-rust/BoardSI/pull/740#issuecomment-7767602247).

## Contract

`SolverInputPreflight::inspect(&SolverInputHandoff)` returns deterministic scoped diagnostics bound to the original snapshot, document/model digests and selected port/signal/profile IDs. No source access, model clone, rehash or grid regeneration. Read-only disposition preserved. Existing Native structural admission guarantees known contiguous adjacent faces and unique layer order; missing dimensions/material are now explicit blockers. Entire stackup is inspected, including masks; unsupported Other blocks. C004 material audit is reused at exact captured first/last grid endpoints (including DC), projected through its existing binary64 boundary. Exact checked rational comparison against binary64 band bounds prevents accepting a rounded-outside endpoint; unrepresentable comparison blocks conservatively. No fabricated lossless or smooth-copper evidence. C004 supports assumed input only; confirmed, zero-Df without explicit lossless evidence, missing properties and unsupported conditions block.

CHECKS_PASSED means only these checks passed. Eight physical checks remain NOT_EVALUATED. Original snapshot/solver readiness/physical SI remain NOT_RUN (snapshot state CAPTURED_NOT_RUN); no solver execution, S data, cache authorization or new schema. Diagnostic receipt is not a solver model or authority.

## Qualification

F050 shared persisted fixture plus explicit synthetic assumptions; single/differential, linear/log, DC/no DC, exact identity, repeated inspection, source deletion, missing dimensions/material, missing properties/band, unsupported confirmed, zero Df, incomplete provenance, out-of-band including rounded endpoint, Native rejection of invalid contiguous stackup and read-only extension. Compile-fail unverified model. F008 restriction remains. Missing entire stackup/copper cannot coexist with the F043 selected contact geometry and is defensively blocked; no forged handoff. Existing CI policy unchanged. Local Rust unavailable; exact PR CI, exact HEAD Codex, protected signed merge and Main push evidence required.
