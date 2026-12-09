# F_034 — Windows x64 Net Member IPC Delivery & GUI Event-Loop Latency Attribution

**Final disposition — BLOCKED (Q06 FAIL), retry budget exhausted.** PR #711 is merged, but F034 is not 100% complete. Exact protected Main `33568f50f05784fe76ac8556bc1e8f8e967abb34`; Q01–Q05 PASS, Q06 FAIL. The actual Windows x64 Main Qt gate failed twice at 108 ms and 105 ms against the then-current 100 ms limit; the one permitted exact-Main retry was consumed. The full Windows x64 F034 receipt verifier and six negatives were NOT_RUN on Main because the inherited F013 gate failed first. Preserve both failures and the earlier PR F6 installation failure. The observed delay remains between Worker flush and GUI readyRead; OS pipe delivery versus GUI scheduling is UNATTRIBUTED, root cause/permanent remediation NOT VERIFIED. Issue [#46](https://github.com/july-rust/BoardSI/issues/46) / EB-02 remains OPEN. F035's later owner-approved 200 ms provisional policy is a separate acceptance policy and does not rewrite these historical F034 failures.

Baseline `23a5548771779928e8add4f577b428dfa5d4ffb9`; [F033 final acceptance](https://github.com/july-rust/BoardSI/pull/710#issuecomment-7479814957). Existing mixed-10K pre-warm sequence 3, net-members:0 offset 5000, 128 rows. Windows x64 only, runtime test / qualification feature, raw QPC ticks and independent frequencies, same launched worker and GUI, correlated F032/F033 identity, exact source/fixture, process IDs, CI run/attempt/job/runner and raw response SHA-256. Other platforms N/A for new QPC only; inherited regressions remain required. Existing bounded sidecar and test receipt; no request, protocol, threshold, workflow or timing schedule change. GUI first readyRead is callback observation, not OS pipe arrival. QPC cross-thread comparisons permit one tick of ambiguity; write/flush and receiving can overlap. No independent OS pipe vs GUI scheduling attribution; no causal inference from a difference. F032 publication remains independently verified. QPC and F033 durations are independent observations. Initial historical 106 ms failures preserved. Root cause/remediation NOT VERIFIED; #46/EB-02 OPEN; physical SI NOT_RUN; Linux offscreen PROVISIONAL.

| ID | Requirement | Status |
|---|---|---|
| Q01 | F033 baseline and final acceptance | PASS |
| Q02 | Bounded QPC implementation | PASS (merged implementation) |
| Q03 | Actual Windows x64 correlated receipt and independent calculations | PASS (PR evidence; Main gate blocked before verifier) |
| Q04 | Six negatives, inherited regressions, other targets N/A for QPC | PASS on PR HEAD; Windows x64 Main inherited gate blocked |
| Q05 | Exact-head required CI and independent Codex | PASS |
| Q06 | SHA-guarded protected merge and exact-main qualification | FAIL — exact-Main Windows x64 gate failed twice; retry exhausted |

Same-PR final acceptance policy; no F035. One exact-SHA failed-job retry per stage maximum, original failures preserved. A pass without failure reproduction does not establish permanent remediation.
