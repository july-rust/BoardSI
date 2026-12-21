# F_062 Physical port end-to-end qualification

Run `cargo test -p boardsi-native-file --test f056_electrical_connectivity f059`
and the existing Qt F051 runtime qualification with the qualification Worker.
Both use the same synthetic geometries saved to fresh Native files.
The qualification-only seed command accepts a path and a case name.

| Case | Expected status | Ordered findings |
| --- | --- | --- |
| single | PASS | none |
| differential | PASS | none, separate ground contacts |
| collision | BLOCKED | Port 1 signal and reference coincide |
| offset | BLOCKED | NEAR then FAR plane offsets |
| cross-layer | INDETERMINATE | Ports 1 and 2, including equal XY across layers |
| shared | PASS | none, shared ground at each end |
| mixed | BLOCKED | Cross-layer ports 1 through 4, then NEAR and FAR offsets |

Rust compares the full ordered Worker receipt to Core and a saved capture.
Qt opens each file, selects the port and sweep, checks a separate capture and
CLI response against the expected report, then clicks Check Physical Port
and compares the entire visible report. Snapshot digests must be distinct.
The original file hash must remain unchanged. The maximum Qt event gap is
200 ms. The F051 evidence includes f062_physical_port_results and timing.
Existing malformed-response, cancellation and stale-result tests still apply.

This checks [F061](f061-qt-physical-port.md) point and plane diagnostics only.
Solver readiness and physical SI remain NOT_RUN.
