# F_052 — Native Solver Input Handoff

**Status:** COMPLETE — [authoritative final receipt](https://github.com/july-rust/BoardSI/pull/740#issuecomment-7767602247); PR and Main CI 13/13, exact HEAD Codex zero findings.

Baseline: `c192c36f02e0d6345518f39433dbdedc8f7d9216`; [F051 COMPLETE](https://github.com/july-rust/BoardSI/pull/739#issuecomment-7760210648).

## Contract

The in-process `boardsi_native::SolverInputHandoff` consumes a privately constructed `VerifiedRunConfigurationSnapshot`, verifies its existing digest and selected port/signal, then shares that entire verified capture through Arc. It exposes the exact model, selected port/signal, grid, original identity, read-only disposition and source drill observations by immutable references. No separate data copies, path access, board rehash, grid rematerialization, receipt-to-input conversion, new dependency or solver call. Clones share model and snapshot. F049 supplies the proof-by-construction model/digest binding; the new type is not a live lease or authorization.

## Targeted qualification

Shared F050 persisted fixture cases cover single/differential, linear/log, DC/no DC, wide port/profile IDs, independently computed file/model digest, exact grid and pointer identity, lifetime after replacing/deleting the file, and unchanged original bytes before deliberate replacement. Additional tests cover optional-extension read-only disposition, missing configuration, compile-fail API boundaries and existing F008 source-only drill evidence rejection. Positive drill-present handoff is not applicable with current F008 source-only schema: drill evidence requires no nets or connectivity nodes, whereas a selected F043 port requires them. Do not manufacture a supposedly verified input to test it. Pointer identity demonstrates no model/grid clone by construction; not a large-board throughput benchmark.

Existing PR CI, exact HEAD review, protected squash merge and exact Main push CI required. All required results passed per the final receipt. No change to schema, Worker/Qt, numerical engine or CI policy. Snapshot remains `RUN_CONFIGURATION_SNAPSHOT_CAPTURED_NOT_RUN`; Solver readiness and physical SI remain `NOT_RUN`. F053 preflight is separate.
