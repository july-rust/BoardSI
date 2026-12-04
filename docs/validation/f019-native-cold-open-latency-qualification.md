# F_019 — Native Cold-Open Latency Isolation

**Initial diagnostic merged; Q02 completion candidate.** [PR #695 final receipt](https://github.com/july-rust/BoardSI/pull/695#issuecomment-7407342264) verifies 14/14 PR and 12/12 main workflows; 96/96 diagnostic receipts valid; Cocoa 0/36 met 100 ms, offscreen 23/24, Windows 36/36. Original Q02 trace overhead remained unverified. Baseline `7fed242221944fdef401d618242cc6ae0a1b20cc`. F_018 final acceptance [PR #694 receipt](https://github.com/july-rust/BoardSI/pull/694#issuecomment-7404562403) is confirmed, exact main Push inventory 12/12. Issue [#46](https://github.com/july-rust/BoardSI/issues/46) / EB-02 remains open.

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

## Q02 completion: matched phase-trace overhead
Baseline `25627168c8a779cff248181e35a3f7eed8eab9ba`. The same fresh-process GUI path, fixture bytes, Qt backend, 10 ms timer, minimal raw callback oracle and Worker RSS sampling are held constant. Only the added F019 phase timeline and dispatcher hooks vary. Both arms retain the existing product timing counters. Trace-off leaves no phase records and no dispatcher connections; trace-on must match the independent callback array. Three paired AB/BA/AB trials on each of three Cocoa fixtures and a 1k offscreen control (24 opens per exact SHA). Report actual paired gap and cold-open deltas, not an arbitrary new latency threshold or a claim of zero overhead. Existing original 48 diagnostic trials and all official gates remain intact. Preserve failures; no cause or product repair claim. Final exact-head review, CI, protected merge and main receipts required. This is the sole remaining F019 diagnostic verification, not F020.
