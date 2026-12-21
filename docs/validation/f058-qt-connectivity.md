# F_058 Qt Connectivity Preflight

In the native Inspector select a saved Port Configuration, use it for the snapshot, select a saved Frequency Sweep and click **Check Connectivity**. The asynchronous [F057 Worker](f057-worker-connectivity.md) receives the current source digest, configuration ID, sweep ID and revision. The read-only report replaces any prior input check.

PASS confirms explicit paths in the stored graph. INDETERMINATE lists missing signal paths by role and reference issues by physical port relative to port 1. BLOCKED reports INVALID_INPUT. A failed or cancelled request publishes no result. Selection or source invalidation clears the report. No physical open, isolation, return current or solver readiness can be inferred. Solver and physical SI remain NOT_RUN.

## Verification

Run the Qt runtime F051 snapshot qualification. F058 compares real single-ended and differential INDETERMINATE results with the CLI and checks unchanged source bytes, busy controls, cancellation, category ABA, source invalidation and a maximum GUI event gap of 200 ms. Validator tests use constructed PASS, BLOCKED and five-issue responses, reject missing fields, wrong identity, malformed roles, port numbers, duplicate or unordered diagnostics and status conflicts. See [F056](f056-electrical-connectivity.md) for connected graph tests and the [PR and Main record](https://github.com/july-rust/BoardSI/pulls?q=is%3Apr+in%3Atitle+F_058) for actual runs.
