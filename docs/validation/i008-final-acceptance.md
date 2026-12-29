# [I_008] BoardSI — Final Acceptance & I Stage Closure

**OPEN · 2026-12-30 KST** · [Candidate 4807bcc3f472ca89d45f5fff57720535a1fd23a8](https://github.com/july-rust/BoardSI/commit/4807bcc3f472ca89d45f5fff57720535a1fd23a8) · [Criteria](i001-lossy-line-baseline.md) · [Checklist](../development-checklist.md#stage-i)

## Windows evidence

[Qt display PR](https://github.com/july-rust/BoardSI/pull/781) and [Touchstone PR](https://github.com/july-rust/BoardSI/pull/782) are merged. These results come from the candidate main jobs. Numerical core also executes the Native/Worker comparison.

| Platform | Numerical core and Worker | Qt runtime | Worst ABCD error | Worst Worker error | Worst file error |
| --- | --- | --- | ---: | ---: | ---: |
| Windows x64 | [PASS](https://github.com/july-rust/BoardSI/actions/runs/52526025717/job/162507456759) | [PASS](https://github.com/july-rust/BoardSI/actions/runs/52526025583/job/162507569400) | 1.687e-14 | 1.145e-16 | 0 |
| Windows ARM64 | [PASS](https://github.com/july-rust/BoardSI/actions/runs/52526025717/job/162507456771) | [PASS](https://github.com/july-rust/BoardSI/actions/runs/52526025583/job/162507569505) | 1.687e-14 | 1.145e-16 | 0 |

Errors are absolute complex differences rounded upward. The [independent ABCD test](i004-lossy-s.md) peaked at S12 at 30 GHz against a 1e-6 limit. [Worker](i005-worker.md) compared 31 conductor-only and 31 combined points per platform. Worker and file limits are each 1e-12.

[Qt](i006-qt-lossy.md) checked PH-05 and PH-06A with combined loss and PH-07A top and bottom with conductor loss. Each platform covered 4 × 31 points, 496 RLGC values and 496 magnitude/phase pairs. [Independent file readback](i007-lossy-touchstone.md) checked 496 complex entries per platform. Zero file error measures serialization fidelity only.

## Remaining checks

- [F004 Windows x64](https://github.com/july-rust/BoardSI/actions/runs/52526025838/job/162507212634) missed the F037 staging marker. [Targeted retry](https://github.com/july-rust/BoardSI/actions/runs/52526025838/job/162825763527) requested.
- macOS ARM64 needs Numerical core, F043 Native Port Worker Qualification and Qt runtime with run_macos=true on the candidate. Ordinary push jobs skipped macOS.
- Review documentation checks on the PR and main. No product or workflow changes.

Synthetic uniform-current model only. Physical SI NOT_RUN. PH-08 Gate Q FAIL. U/T unchanged.
