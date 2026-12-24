# F_066 Solver Readiness End-to-End Qualification

The F063 Rust test and F051 Qt runtime use the same qualification-only
board builder. Each run saves fresh synthetic Native files. No production
command or file format changes.

| Saved cases | Required assessment |
| --- | --- |
| single, differential | PREFLIGHTS_PASSED |
| missing-paths | INDETERMINATE |
| material, collision, incomplete, mixed | BLOCKED |

Run `cargo test -p boardsi-native-file --test f056_electrical_connectivity`
and the Qt runtime workflow. Rust compares Core with the Worker, including
snapshot identity, ordered subreports and repeated requests. Qt compares
the combined receipt to a separate capture and three independent commands,
then checks the actual button result against the full rendered report.
Require distinct snapshot digests, unchanged file hashes, rejection of
contradictory status, cancellation without stale output and a maximum
event gap of 200 ms. F065 also covers selection and source invalidation.

Inspect F051 evidence keys `f066_readiness_results` and
`f066_max_event_gap_ms`. Record PR and main outcomes separately.
Passing the three preflights leaves six physical checks unevaluated.
Solver and physical SI remain NOT_RUN.
