# F_065 Qt Solver Readiness Integration

In the native Inspector, stage a saved Port Configuration and select a saved
Frequency Sweep. **Assess Solver Readiness** requests one [F064](f064-worker-readiness.md)
assessment asynchronously. It replaces any previous report.

BLOCKED takes precedence over incomplete evidence (INDETERMINATE).
PREFLIGHTS_PASSED covers only the three checks. Six physical areas remain
unevaluated overall. The input section retains its own eight exclusions.
Solver and physical SI stay NOT_RUN. Cancellation, selection changes,
invalid source watches or inconsistent sections prevent publication.

## Verification

Run the F051 Qt runtime qualification in Native Resilience CI. The five F055
files exercise single-ended and differential missing paths, input failures,
and capped layer diagnostics. Compare CLI and button reports, original input
details, source hashes and the shared 200 ms event gap limit. Exercise
cancellation, selection restoration and source invalidation. Constructed
receipts check the all-pass case, inconsistent status, missing fields,
nested action injection and invalid issue arrays.
