# F_063 Solver Readiness Assessment

Assess one immutable F052 handoff in Rust. Collect F053 input and layer
diagnostics, F056 explicit graph evidence and F059 contact geometry in full.
The assessment accepts no separate receipts or live document path.

| Condition in priority order | Assessment |
| --- | --- |
| Any blocker | Blocked |
| No blocker, incomplete path or port evidence | Indeterminate |
| All three checks passed | PreflightsPassed |

These statuses describe historical evidence only. F053 retains its original
eight exclusions. The combined report lists six unexamined areas including
reference plane continuity, return path, coupled lines, via and 3D modeling,
RLGC extraction and physical solver qualification. Graph evidence and point
checks alone cannot establish physical correctness. The captured readiness
and physical SI fields remain NOT_RUN. No solver execution, schema, Worker
protocol or Qt changes.

## Reproduction

- `cargo test -p boardsi-native f063` checks all 18 status combinations.
- `cargo test -p boardsi-native --doc` checks the unverified-model rejection.
- `cargo test -p boardsi-native-file --test f056_electrical_connectivity f063`
  checks seven saved files. Connected single-ended with DC and differential
  without DC pass the scoped checks. Missing paths are indeterminate.
  Missing material, coincident contacts, incomplete stackup and mixed faults
  block. Compare each full report to the individual checks, verify digest
  identity, exclusions and unchanged bytes, then repeat after file removal.

Baseline [F062](f062-physical-port.md), main `f0668b1`.
