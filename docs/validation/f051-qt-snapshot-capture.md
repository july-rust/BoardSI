# F_051 — Native Qt Snapshot Capture Integration

**Status:** Qualification pending. No PASS asserted before exact-HEAD and protected Main qualification.

Baseline: `8c91687f69befd4c031ffd10dcfe11ab03582d80`, [F050 COMPLETE](https://github.com/july-rust/BoardSI/pull/738#issuecomment-7755571149).

The Inspector exposes Port Configurations and Frequency Sweep on separate pages. Explicitly stage a verified Port row, then inspect and select the saved sweep. The existing asynchronous Worker invokes F050 with exact decimal IDs and accepted Native SHA. A dedicated plain-text status label accepts only the validated scalar receipt; schema and request identities are checked. Document replacement, source-watch invalidation, selection changes, category ABA, cancellation and failed receipts cannot authorize a current capture. Inspector suspension intentionally clears its page. The result is historical evidence, not a live path lease.

Targeted qualification: existing Qt runtime selftest runs actual F050 subprocess with shared F050 wide-ID fixtures, single-ended/differential, linear/log, DC/no DC, displayed digest versus direct CLI, required-field omissions, wrong identities/schema/ID type, selection ABA, cancellation, source-watch invalidation, missing port/sweep and source preservation. The actual capture heartbeat is measured against the existing 200 ms GUI event-gap goal; existing timing gates unchanged. Actual native CI evidence pending.

Existing PR CI, exact HEAD review, protected signed squash merge, exact Main push CI and final PR receipt required. No Solver authorization, Native schema, dependencies or CI policy change. Run configuration `RUN_CONFIGURATION_SNAPSHOT_CAPTURED_NOT_RUN`; Solver readiness and physical SI `NOT_RUN`.
