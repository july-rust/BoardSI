# F_056 Electrical Connectivity Preflight

The Rust API `ElectricalConnectivityPreflight::inspect(&SolverInputHandoff)`
checks the immutable F052 capture. Compare the receipt's snapshot digest to
the active selection before reuse. Callers requiring current file identity
must use the F049 verified capture's verify_against before handoff. There
is no file polling in this historical inspection.

F043 fixes SE 1–2 and differential 1–3 (P), 2–4 (N). All references
must reach the first reference, including both near contacts. A shared
node is sufficient for that pair. Distinct reference nets are reported
as indeterminate. Diagnostics follow signal then physical port order,
at most five per inspection.

BoardModel validation rejects cross-net edges, malformed sites, invalid
barrels, bad witnesses and mismatched port nets before admission. An
invalid selection or validation error during inspection blocks the check.
BoardView traverses explicit edges only, including SameLayerContact,
ViaBarrel and AreaContinuity. Same conductor, coordinates, net ID or
display name alone never add edges. Missing paths are indeterminate,
even on one continuous-looking trace. Pass means stored paths only.
Unrecorded shorts, physical isolation, copper completeness, return
current, solver readiness and physical SI remain unverified. No changes
to F053, Qt, Worker, storage or CI policy.

## Reproduction

Run `cargo test -p boardsi-native-file --test f056_electrical_connectivity`
and `cargo test -p boardsi-native --doc`. The persisted fixtures exercise
EC01/02 SE and differential, EC03 plated barrels and removal, EC04 exact
area interior, EC05–08 missing paths, EC14 cycle, EC15 duplicate display
names, EC16 repeat/reopen, EC17 changed capture and EC18 unchanged bytes.
EC09–13 test cross-net conflicts, membership and missing references at
the rejecting model boundary.

[PR, review and Main qualification record](https://github.com/july-rust/BoardSI/pulls?q=is%3Apr+in%3Atitle+F_056).
Use the final receipt for exact revisions, actual test coverage and outcomes.
