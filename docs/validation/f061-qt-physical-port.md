# F_061 Qt Physical Port Preflight

In the native Inspector, select a saved Port Configuration, stage it for a snapshot, then select a saved Frequency Sweep and click **Check Physical Port**. Qt requests [F060](f060-worker-physical-port.md) asynchronously using the source digest, port ID, sweep ID and revision. The read-only report replaces the previous check and identifies the captured snapshot.

PASS covers only stored contact points and differential terminal planes. CROSS_LAYER and UNRESOLVED_PLANE alone give INDETERMINATE. COINCIDENT_CONTACTS or OFFSET_PLANES give BLOCKED even with incomplete evidence. INVALID_INPUT is a standalone BLOCKED result. Cancellation, invalid responses and stale selections publish no result. Solver and physical SI remain NOT_RUN.

## Verification

The F051 Qt runtime qualification compares single-ended and differential PASS reports with independent CLI requests and checks source bytes, busy controls, cancellation, category changes and restoration, source invalidation, and a maximum event gap of 200 ms. Constructed responses exercise blocked and indeterminate diagnostics, mixed severity, malformed fields, identity mismatches, order and duplicates. See [F059](f059-physical-port.md) for the underlying geometry tests.
