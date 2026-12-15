# F_050 — Native Worker Snapshot Capture

**Status:** Implementation proposed; qualification pending. No PASS claimed before exact-HEAD review, protected merge and exact Main Push verification.

**Baseline:** `9326dd7c75aa43c78ba86431d1d6a061088595b1`; [F049 COMPLETE receipt](https://github.com/july-rust/BoardSI/pull/735#issuecomment-7700399802).

## Defined scope

`capture-run-snapshot <source> <expected SHA-256> <port ID> <profile ID> <profile revision>` adds one read-only Native Worker action. `capture_saved` derives the frequency grid from the same private image decoded by `store::load_bound`; the existing F047 v2 digest and F049 retained model contracts are unchanged. The caller's expected SHA and selection must match the captured identity. No second path load is performed. The receipt is bounded below 60,000 serialized bytes and contains only scalar identity/status fields. It is not a live path lease, persistent Worker session or Solver authorization.

## Targeted regression

Real Worker subprocesses using synthetic persisted F043 fixtures exercise single-ended and differential ports, Linear/Logarithmic grids, DC inclusion/exclusion, full-width decimal IDs, deterministic direct API identity comparison, receipt boundary, source preservation, stale replacement, missing sweep, invalid IDs/SHA/revision and corrupt Native input. Test results are pending existing CI. No new dependency or workflow policy.

## Qualification and boundaries

Required: existing PR CI, exact final HEAD Codex review, protected squash merge, exact Main Push CI and final PR qualification receipt. No Qt, Solver, physical connectivity, SI, Native schema or file format changes. Run configuration remains `RUN_CONFIGURATION_SNAPSHOT_CAPTURED_NOT_RUN`; Solver readiness and physical SI remain `NOT_RUN`.
