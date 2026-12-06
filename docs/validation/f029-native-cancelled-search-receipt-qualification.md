# F_029 — Native Cancelled Net Search Page Receipt Consistency

Candidate only; runtime qualification NOT_RUN until actual receipts inspected. Baseline `ea9ec05a4a6a4226e06bd396debd4460da585ac9`. [F028 final acceptance](https://github.com/july-rust/BoardSI/pull/705#issuecomment-7452825750) authoritative; checklist reconciled. #46/EB-02 OPEN.

SOURCE_CONFIRMED: resetSearchPagination clears expectedSearchTotal_ while an outstanding Next/Previous/Return reply is still in flight; a cancelled/superseded frame can lose the prior total validation. BASELINE_RUNTIME_NOT_RUN (no target-native runtime here). Snapshot the expected total at startPage, consume it in finishPage before any subsequent dispatch, clear on invalidation/worker termination/document adoption. Do not change active request identity, ABA handling, Rust, IPC, schema, thresholds, CI job budget or protection.

| Gate | Evidence required |
|---|---|
| Q01 | Actual Next from 257-name fixture; Clear before readyRead; one valid receipt, zero publication, same Worker |
| Q02 | Actual Next then distinct empty-result search; two receipts, one publication, exact zero-result range; fresh original search same Worker with exact identity oracle |
| Q03 | Actual cancelled Next; internally consistent total 258 instead of 257, offset 128, rows 128, next 256; fail closed |
| Q04 | Same fault with replacement queued; zero publication, no pending, dead Worker, exact failure reason |
| Q05 | Existing pagination/return/ABA/lifecycle and SHA regression; no weakened receipts |
| Q06 | Independent verifier; exact-head CI, four actual Qt targets, final Codex, SHA-guarded protected squash, exact-main push and four Qt receipts |

Fault injection operates only under BOARDSI_RUNTIME_TEST on actual Worker reply after valid_=false; no change to common identity envelope or row/next consistency. Linux offscreen provisional; physical SI NOT_RUN. Preserve failures. No PASS by queued CI or compilation alone. Same-PR final acceptance authoritative; no recursive documentation-only PR.
