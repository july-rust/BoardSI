# F_054 — Worker Solver Input Preflight Integration

Baseline `ff66d2ff9ecf1644055296f4a89af0422a57e1d8`. See the [F_054 pull request](https://github.com/july-rust/BoardSI/pulls?q=is%3Apr+in%3Atitle+F_054) for final HEAD review, protected merge and Main push evidence. Qualification requires all three.

## Native File Worker

`preflight-solver-input <source> <expected SHA-256> <port ID> <profile ID> <profile revision>`

The command shares [F_050](f050-worker-snapshot-capture.md) admission and identity fields. It consumes that single verified capture through [F_052](f052-solver-input-handoff.md) and invokes [F_053](f053-solver-input-preflight.md) once. The source can change after capture. Match the receipt to the requested snapshot before presentation. Read-only disposition is preserved.

A successful request returns BSI_NATIVE_FILE_V1 JSON with preflight_status CHECKS_PASSED or BLOCKED. Both exit successfully. Admission failures retain the capture errors. Handoff rejection and excessive output fail with BSI_F054_HANDOFF and BSI_F054_OUTPUT_LIMIT respectively. No partial result is returned.

- issues contains all global blockers. physical_not_evaluated lists the eight unchecked physical criteria.
- layer_count and blocked_layer_count cover the entire stackup. layer_diagnostics contains the first 128 blocked layers at most. layer_index is the zero-based position in ascending stackup order within the identified snapshot. dimensions and material each carry an error code or null for success.
- diagnostics_truncated and omitted_layer_count describe omitted blocked layers. The unframed JSON is below 59,000 bytes to reserve space within the 60,000-byte budget.
- Solver readiness and physical SI remain NOT_RUN. No Qt, solver, cache, schema or persistence change.

## Regression evidence

[Worker process tests](../../apps/boardsi-native-file/tests/f054/mod.rs) run inside the F_053 test target. They compare direct inspection and F_050 identity across single-ended and differential ports, linear and logarithmic sweeps, DC choices, optional extensions and repeat runs. They exercise missing data, band rejection, invalid requests, replacement, corruption and 130 blocked layers with two omissions. Local Rust 1.75.0 targeted tests passed on Linux x64. Platform results are tracked in the PR.
