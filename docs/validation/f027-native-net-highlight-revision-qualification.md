# F_027 — Native Net Highlight In-Flight Query Revision / ABA

Candidate; no PASS until actual evidence inspected. Base `7c33a202d4f1be20a4fedf6d29432bc539527f75`. [F026 final acceptance](https://github.com/july-rust/BoardSI/pull/703#issuecomment-7450247445) is authoritative; checklist reconciled here. Initial F026 Windows x64 timer gap 104 ms failure and same-SHA retry retained. #46/EB-02 OPEN.

## Contract
Source review: in-flight Highlight uses net-members category; F026 search latch does not cover it. Current text/mode equality cannot distinguish ABA. Baseline runtime reproduction NOT RUN; no local Qt execution. Scope is a sticky per-Highlight edit latch, pending discard, compact frame drain/validation before dropping stale results without append or new batch, preservation of completed Highlight and search page, new explicit request and same-value assignments. Existing accepted=false cancellation route retained. No changes to Rust/IPC/schema/geometry/solver/performance gates/protection. Additional file f0031_native_qt.h contains only runtime-test Artwork accessors for actual staged/accepted/matched counts.

## Acceptance gates (NOT RUN)
| Gate | Required actual evidence |
|---|---|
| Q01 | Text ABA on real outstanding Highlight, no stale Artwork, exact page/ref and same worker |
| Q02 | Mode ABA under same conditions |
| Q03 | Pending ABA and actual 10k multibatch edit after nonempty staging and next request sent; staged/accepted/matched zero after drain |
| Q04 | Explicit fresh exact duplicate fixture identity, same-value assignment |
| Q05 | Committed Highlight and Fit/Restore preserved, existing F015–F026 lifecycle, source digest |
| Q06 | Four actual Qt targets, independent receipt verifier, exact-head required CI and Codex, protected SHA-guarded squash, exact-main push CI and Qt receipts |

Eight exact f027_state booleans and f027_evidence with actual staged/accepted/matched counts and fresh Net/member identity required. Existing performance samples and limits unchanged; additional multibatch check outside timing samples. Linux remains provisional; physical SI NOT_RUN. Retain first failures and cancellations. Same-PR final receipt authoritative; no recursive docs-only PR.
