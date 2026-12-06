# F_030 — Native Cancelled Net Member Page Receipt Consistency

Candidate only; runtime qualification NOT_RUN until actual receipts inspected. Baseline `9b9cef5f049e4b4d8db7d060f457896f2f7f8fd6`. [F029 final acceptance](https://github.com/july-rust/BoardSI/pull/706#issuecomment-7454047663) authoritative; checklist reconciled. #46/EB-02 OPEN.

SOURCE_CONFIRMED: resetMemberPagination clears expectedMemberTotal_ while an outstanding Member Next/Previous/Return receipt can still be in flight. Snapshot the expected Total at startPage and consume before any subsequent dispatch; clear on invalidation, actual Worker termination and document adoption. No Rust/IPC/schema/threshold/CI budget/protection changes. BASELINE_RUNTIME_NOT_RUN.

| Gate | Evidence required |
|---|---|
| Q01 | Actual Next, 257 Member fixture, Clear before readyRead; one valid Member receipt, zero publication, same Worker |
| Q02 | Actual Next then distinct empty Search; Member discarded, one Search dispatch/receipt/publication, exact zero-result page; fresh CLK exact identity oracle |
| Q03 | Cancelled Next; only Total changed to 258, offset 128, rows 128, next 256; fail closed |
| Q04 | Same fault with replacement queued; no Search dispatch/publication, no pending, dead Worker, exact reason |
| Q05 | Existing Member Return, pagination, Search/Highlight ABA, lifecycle, file replacement and SHA regressions |
| Q06 | Independent verifier; exact-head CI, four actual Qt targets, final Codex, SHA-guarded protected squash, exact-main push and four actual Qt receipts |

Fault hook only under BOARDSI_RUNTIME_TEST on a real discarded Worker page. Independent verifier checks actual numeric counts, Worker identities and original/final SHA-256, not just flags. Linux offscreen provisional; physical SI NOT_RUN. Preserve failures. No PASS by queued CI or compilation alone. Same-PR final acceptance authoritative; no recursive documentation-only PR.
