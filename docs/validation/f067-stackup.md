# F_067 Stackup Edit Qualification Closure

The [F038 receipt](https://github.com/july-rust/BoardSI/pull/715#issuecomment-7569276735)
and [F039 receipt](https://github.com/july-rust/BoardSI/pull/716#issuecomment-7575692935)
record coverage at their respective merges. Keep those verdicts and the
[F040 retry history](f040-native-stackup-final-qualification.md) intact.
The matrix below tracks the gaps identified in those receipts.

| Requirement | Executable evidence and expected result |
| --- | --- |
| Middle layers and repeated Save As | F004 runs f040_stackup on 4, 6 and 8 copper layers. Edit D2/L3, D3/L4 and D4/L5 respectively. The central dielectric goes from 100 to 110 µm and the adjacent inner copper from 35 to 25 µm. Verify each intermediate file before the opposite deltas cancel. Restore both and compare all original Z and thickness fractions. |
| Lossless persistence and provenance | At each of 14 thickness saves per stack, check_oracle checks Canonical equality and SQLite little-endian fractions, status and five source fields for every Z and thickness. check_preserved compares raw geometry, references, nets, objects and source history. Recheck prior hashes, final inspection and indexed membership. |
| Wrong inputs | f067_rejects_wrong_layer_identity_precision_and_provenance checks both Worker commands for wrong layer kind, absent ID, 31 digits, blank document and 513-byte revision. Require the specific error, unchanged SHA and absent target. |
| Exact arithmetic and continuity | F004 binary tests f067_dielectric_overflow_is_rejected and f040_decimal_boundary_and_reflow_overflow cover the positive i128 limit for both edit types, the decimal length limit, discontinuous and missing upstream Z. Invalid source geometry can fail in model validation before reflow. |
| Source safety | f038_reflow and f039_copper cover missing values, Confirmed conflicts, stale sources and publication races. f040_stackup checks hardlink and symlink aliases for both commands. Check Windows logs for actual symlink creation because a privilege skip supplies no evidence. |
| Actual Qt preview | F011 selftest checks Core and Copper before/after thickness with state, unchanged Confirmed rows, missing Z becoming Assumed and copper-driven Z changing from 153 to 170 µm. Require exact totals and deltas, Cancel, stale input rejection, Save As and reopen. |

Record review, PR and main workflow results against their respective SHAs
in the F_067 PR receipt. Linux Qt runs offscreen. Scope is synthetic file
editing. No schema, physical SI, solver execution or F-stage acceptance change.
