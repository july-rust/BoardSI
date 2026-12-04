# F_019 — Native Cold-Open Latency Isolation

**Candidate — not accepted.** Baseline `7fed242221944fdef401d618242cc6ae0a1b20cc`. F_018 final acceptance [PR #694 receipt](https://github.com/july-rust/BoardSI/pull/694#issuecomment-7404562403) is confirmed, exact main Push inventory 12/12. Issue [#46](https://github.com/july-rust/BoardSI/issues/46) / EB-02 remains open.

## Q01: original evidence (raw job logs independently read)
| Job | Fixture | F013 cold gap ms | drain / paint / publish / render / retire maxima ms |
| --- | --- | ---: | --- |
| 144765128110 (PR) | 10k trace | 203 | 7 / 91 / 8 / 86 / 0 |
| 144798575384 (main) | 1k trace | 136 | 1 / 2 / 2 / 0 / 0 |
| 144873211927 (main retry) | 10k mixed | 106 | 10 / 36 / 27 / 12 / 1 |
| 144878436957 (main retry) | existing full matrix | PASS | see F018 receipt |

These are overlapping maxima, not causal timing attribution. The historical F011/F013 artwork step explicitly sets Qt offscreen even on macOS; the later native Cocoa runtime is distinct. E029 M0 whole-test 1500 ms provisional criterion is distinct from F013 100 ms.

## Q02–Q03: narrow diagnostic contract
Opt-in test CLI only; existing F013 finish() and all acceptance gates remain unchanged. Capture bounded monotonic GUI spans, exact timer callback timestamps, dispatcher awake/about-to-block markers, and actual open/first paint. A/B hypothesis: per-callback Worker RSS sampling contributes to measured delay. A samples, B omits sampling only in diagnostic; both use the existing 10 ms default-type timer and the same fresh-process open path. Three pairs for each fixture on actual Cocoa and Windows; two supplementary pairs per macOS offscreen fixture (maximum ten trials per macOS fixture). Fresh process is not a cold host or identical to previous-scene F013 reopen. Native Windows x64 is comparison only. Record all trial outcomes and SHA, including failures, in workflow artifact; independently reconstruct raw callback gaps. Nested intervals may overlap; dispatcher markers are not proof of OS scheduling or thread CPU time. No inference of common cause or universal performance. Diagnostic-valid does not mean GUI-gate PASS. No production remediation unless evidence establishes a cause; not yet verified.

## Q04–Q06: acceptance
No thresholds, format, IPC, geometry, solver, Golden fixture or release changes. Diagnostic results, any causal remedy, exact-head independent Codex, mandatory four-platform Qt regression, protected merge and exact main Push acceptance pending. Final PR receipt supersedes candidate after evidence. Preserve Issue #46 open unless its full scope is independently resolved. Physical SI NOT_RUN.
