# [I_008] BoardSI — Final Acceptance & I Stage Closure

**ACCEPTED · 2026-12-30 KST** · [Candidate 4807bcc3f472ca89d45f5fff57720535a1fd23a8](https://github.com/july-rust/BoardSI/commit/4807bcc3f472ca89d45f5fff57720535a1fd23a8) · [Criteria](i001-lossy-line-baseline.md) · [Checklist](../development-checklist.md#stage-i)

## Platform evidence

[Qt display PR](https://github.com/july-rust/BoardSI/pull/781) and [Touchstone PR](https://github.com/july-rust/BoardSI/pull/782) are merged. These results come from the candidate main jobs. Numerical core also executes the Native/Worker comparison.

| Platform | Numerical core and Worker | Qt runtime | Worst ABCD error | Worst Worker error | Worst file error |
| --- | --- | --- | ---: | ---: | ---: |
| Windows x64 | [PASS](https://github.com/july-rust/BoardSI/actions/runs/52526025717/job/162507456759) | [PASS](https://github.com/july-rust/BoardSI/actions/runs/52526025583/job/162507569400) | 1.687e-14 | 1.145e-16 | 0 |
| Windows ARM64 | [PASS](https://github.com/july-rust/BoardSI/actions/runs/52526025717/job/162507456771) | [PASS](https://github.com/july-rust/BoardSI/actions/runs/52526025583/job/162507569505) | 1.687e-14 | 1.145e-16 | 0 |
| macOS ARM64 | [PASS](https://github.com/july-rust/BoardSI/actions/runs/52620536144/job/162842315797) | [PASS](https://github.com/july-rust/BoardSI/actions/runs/52620536051/job/162833733939) | 1.687e-14 | 1.145e-16 | 0 |

Errors are absolute complex differences rounded upward. The [independent ABCD test](i004-lossy-s.md) peaked at S12 at 30 GHz against a 1e-6 limit. [Worker](i005-worker.md) compared 31 conductor-only and 31 combined points per platform. Worker and file limits are each 1e-12.

[Qt](i006-qt-lossy.md) checked PH-05 and PH-06A with combined loss and PH-07A top and bottom with conductor loss. Each platform covered 4 × 31 points, 496 RLGC values and 496 magnitude/phase pairs. [Independent file readback](i007-lossy-touchstone.md) checked 496 complex entries per platform. Zero file error measures serialization fidelity only.

## Independent check

Regenerating the eight [reference rows](../../crates/boardsi-native/src/material_loss/scattering/i004.csv) at 80 decimal digits reproduced every line. A second calculation used the DC series divider and, for AC, the interface reflection r and single-pass propagation p. The diagonal is r(1−p²)/(1−r²p²) and transmission is p(1−r²)/(1−r²p²). Across 32 complex entries the largest difference from the rounded table was below 5e-31. This checks the reference data separately from the product errors above.

## Qualification history

All three macOS workflows used run_macos=true on the candidate. Qt passed on its first attempt. Numerical core passed after one cancellation before runner assignment. [Native Worker](https://github.com/july-rust/BoardSI/actions/runs/52620535976/job/162850952605) passed after two cancellations before runner assignment. Only cancelled jobs were retried for macOS. The dedicated job confirmed the response size boundary and both 31-point comparisons.

The Windows x64 compatibility tests missed staging markers in [F037 on main](https://github.com/july-rust/BoardSI/actions/runs/52526025838/job/162507212634) and [F006 on the draft PR](https://github.com/july-rust/BoardSI/actions/runs/52618507040/job/162826685842). The [main retry](https://github.com/july-rust/BoardSI/actions/runs/52526025838/job/162825763527) and [PR retry](https://github.com/july-rust/BoardSI/actions/runs/52618507040/job/162833018188) passed without code changes. The cause remains unconfirmed. [PR #783](https://github.com/july-rust/BoardSI/pull/783) tracks final documentation checks and merge. No product or workflow changes.

Synthetic uniform-current model only. Physical SI NOT_RUN. PH-08 Gate Q FAIL. U/T unchanged.
