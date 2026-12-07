# F_034 — Windows x64 Net Member IPC Delivery & GUI Event-Loop Latency Attribution

Baseline `23a5548771779928e8add4f577b428dfa5d4ffb9`; [F033 final acceptance](https://github.com/july-rust/BoardSI/pull/710#issuecomment-7479814957). Existing mixed-10K pre-warm sequence 3, net-members:0 offset 5000, 128 rows. Windows x64 only, runtime test / qualification feature, raw QPC ticks and independent frequencies, same launched worker and GUI, correlated F032/F033 identity, exact source/fixture, process IDs, CI run/attempt/job/runner and raw response SHA-256. Other platforms N/A for new QPC only; inherited regressions remain required. Existing bounded sidecar and test receipt; no request, protocol, threshold, workflow or timing schedule change. GUI first readyRead is callback observation, not OS pipe arrival. QPC cross-thread comparisons permit one tick of ambiguity; write/flush and receiving can overlap. No independent OS pipe vs GUI scheduling attribution; no causal inference from a difference. F032 publication remains independently verified. QPC and F033 durations are independent observations. Initial historical 106 ms failures preserved. Root cause/remediation NOT VERIFIED; #46/EB-02 OPEN; physical SI NOT_RUN; Linux offscreen PROVISIONAL.

| ID | Requirement | Status |
|---|---|---|
| Q01 | F033 baseline and final acceptance | PASS |
| Q02 | Bounded QPC implementation | candidate |
| Q03 | Actual Windows x64 correlated receipt and independent calculations | pending |
| Q04 | Six negatives, inherited regressions, other targets N/A for QPC | pending |
| Q05 | Exact-head required CI and independent Codex | pending |
| Q06 | SHA-guarded protected merge and exact-main qualification | pending |

Same-PR final acceptance policy; no F035. One exact-SHA failed-job retry per stage maximum, original failures preserved. A pass without failure reproduction does not establish permanent remediation.
