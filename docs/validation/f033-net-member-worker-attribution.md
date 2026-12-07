# F_033 — F013 Net Member Worker Execution Latency Attribution

Baseline `02836e33183009425c72f49d1c27ee275d414c30`; [F032 final acceptance](https://github.com/july-rust/BoardSI/pull/709#issuecomment-7472413131).

Existing mixed-10K pre-warm ask 3, net-members:0 offset 5000. Existing qualification-only feature and one armed session; first matching ordinary query, independently correlated with the actual F032 request ID, PID, response fields, source and file SHA, rows and response bytes. One bounded create-new sidecar after stdout flush, not part of timed interval. No new protocol fields, requests, sleeps, fixture, threshold, timeout or workflow changes. Clock starts after complete newline frame receipt, then decode, dispatch/validation, member query, response preparation (including final stamp), serialization, write, flush. Worker monotonic wall time in microseconds is not CPU time; stdin blocking/read time, sidecar write overhead, IPC buffering and OS scheduling are not isolated. No cross-process epoch comparison or subtraction as pure IPC latency. Existing GUI 100 ms gate unchanged.

| ID | Requirement | Status |
|---|---|---|
| Q01 | Baseline and actual native session path | PASS |
| Q02 | Bounded qualification trace | PASS |
| Q03 | Independent receipt and six negatives | PASS |
| Q04 | Four actual native Qt receipts | PASS |
| Q05 | Required CI and exact-head Codex | PASS |
| Q06 | Protected merge and exact-main evidence | PASS |

Prior F005 failure preserved; #46/EB-02 OPEN; root cause and permanent remediation NOT VERIFIED; physical SI NOT_RUN; Linux offscreen provisional. Same-PR final acceptance policy. F034 follows as a separate diagnostic scope.


## Final acceptance

[PR #710 final receipt](https://github.com/july-rust/BoardSI/pull/710#issuecomment-7479814957): Q01–Q06 PASS; PR 14/14, main 12/12, Qt 4/4, 24/24 negatives, exact-head Codex zero findings. Main `23a5548771779928e8add4f577b428dfa5d4ffb9`. Initial PR and main Windows x64 106 ms failures remain FAIL; retries 100 ms and 97 ms, respectively. F033 COMPLETE in its defined diagnostic scope; root cause and remediation NOT VERIFIED. #46/EB-02 OPEN.
