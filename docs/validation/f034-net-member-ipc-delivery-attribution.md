# F_034 — Windows x64 Net Member IPC Delivery & GUI Event-Loop Latency Attribution

Baseline `23a5548771779928e8add4f577b428dfa5d4ffb9`; [F033 final acceptance](https://github.com/july-rust/BoardSI/pull/710#issuecomment-7479814957). Existing mixed-10K pre-warm sequence 3, net-members:0 offset 5000, 128 rows. Windows x64 only, runtime test / qualification feature, raw QPC ticks and independent frequencies, same launched worker and GUI, correlated F032/F033 identity, exact source/fixture, process IDs, CI run/attempt/job/runner and raw response SHA-256. Other platforms N/A for new QPC only; inherited regressions remain required. Existing bounded sidecar and test receipt; no request, protocol, threshold, workflow or timing schedule change. GUI first readyRead is callback observation, not OS pipe arrival. QPC cross-thread comparisons permit one tick of ambiguity; write/flush and receiving can overlap. No independent OS pipe vs GUI scheduling attribution; no causal inference from a difference. F032 publication remains independently verified. QPC and F033 durations are independent observations. Initial historical 106 ms failures preserved. Root cause/remediation NOT VERIFIED; #46/EB-02 OPEN; physical SI NOT_RUN; Linux offscreen PROVISIONAL.

| ID | Requirement | Status |
|---|---|---|
| Q01 | F033 baseline and final acceptance | PASS |
| Q02 | Bounded QPC implementation | PASS |
| Q03 | Actual Windows x64 correlated receipt and independent calculations | PASS (PR scope) |
| Q04 | Six negatives, inherited regressions, other targets N/A for QPC | PASS (PR scope) |
| Q05 | Exact-head required CI and independent Codex | PASS |
| Q06 | SHA-guarded protected merge and exact-main qualification | FAIL (merged; Windows x64 main gate failed twice) |

Same-PR final acceptance policy; F035 is a separately authorized diagnostic scope. One exact-SHA failed-job retry per stage maximum, original failures preserved. A pass without failure reproduction does not establish permanent remediation.

## Final disposition (2026-12-08 KST)

**MERGED / BLOCKED — Q06 FAIL; NOT 100% COMPLETE.** [Authoritative PR #711 final disposition](https://github.com/july-rust/BoardSI/pull/711#issuecomment-7501824156). Exact protected main `33568f50f05784fe76ac8556bc1e8f8e967abb34`; PR 14/14 workflows, 55/55 checks, independent exact-head Codex zero findings, six PR F034 negatives PASS. Main 11/12 workflows; Qt Windows ARM64, macOS ARM64, Linux offscreen PASS; Windows x64 FAIL on [attempt 1](https://github.com/july-rust/BoardSI/actions/runs/47941309479/attempts/1) (108 ms) and [attempt 2](https://github.com/july-rust/BoardSI/actions/runs/47941309479/attempts/2) (105 ms) against 100 ms. Exact-main retry exhausted. Full Windows x64 receipt verifier and six negatives NOT_RUN due to inherited gate. No Windows x64 F011 artifact. First PR F6 failure and both main failures preserved. Actual failing QPC evidence: Worker decode→flush 5.9394 / 4.9311 ms; flush→readyRead 102.8509 / 100.4135 ms. Native IPC delivery versus GUI scheduling UNATTRIBUTED. Root cause and permanent remediation NOT VERIFIED; #46 / EB-02 OPEN. No gate relaxation or reclassification.
