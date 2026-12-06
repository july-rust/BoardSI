# F_026 — Native Net Search In-Flight Query Revision and ABA Protection

Candidate only. Base `3bc91c2cf9814ed6ef677b95a6bd9b721fcf56e9`. [F025 final receipt](https://github.com/july-rust/BoardSI/pull/702#issuecomment-7448516291) is authoritative; the single checklist reconciles it here. #46/EB-02 OPEN.

## Contract and source review

F025 compares current draft values with the active text/mode. In the baseline, a page that is still awaiting a Worker reply can therefore pass that comparison after A→B→A. A queued submission has the analogous issue before dispatch. This is a source-level observation, not a measured baseline runtime result: local Qt and direct repository network access are unavailable. The tests-first commit `e6924d91b4f1ff0fa70629488588cd8a0576055c` was not executed against the unmodified baseline; actual candidate execution is required.

Use a sticky per-page edit latch rather than an unbounded revision counter. An actual text/mode signal invalidates the unfinished Net Search page until startPage establishes a new request. Drop a pending search submission on an edit; a later explicit submission can replace it. Continue draining the sole outstanding Worker frame, including full identity/inventory validation, before deciding whether to publish. Do not weaken malformed-frame handling. Sliced publication aborts without exposing partial rows. F025 completed-page equality/selection restoration and F021 explicit Back (restore inputs before starting the return page) remain unchanged. Same-value assignment is not an edit. Existing committed Artwork is not modified by a draft edit; Highlight remains outside the new page-request contract.

No production Rust, Worker protocol, schema, geometry, solver, release, protection, individual test limit or performance threshold changes. Retain the F025 Windows ARM64 45-minute aggregate job budget. Physical SI NOT_RUN.

## Qualification (all NOT RUN until actual evidence inspected)

| Gate | Required evidence |
|---|---|
| Q01 | Actual Qt text ABA during outstanding page; rejected reply, empty published state, same Worker |
| Q02 | Mode ABA under same conditions |
| Q03 | ABA while real sliced publication is active; no committed partial page |
| Q04 | Queued submission ABA, fresh explicit submission, same-value assignment; exact identity oracle and same Worker |
| Q05 | Completed exact page/selection/range restoration and F021 Back after edit |
| Q06 | Existing F021–F025/lifecycle/source digest, four-target Qt, independent verifier, final exact HEAD CI/Codex, protected SHA-guarded squash, exact merged-main push and Qt receipts |

The test drives actual Qt controls synchronously without pumping the event loop between page click and edits. It requires a busy page and same persistent Worker, and checks that publication has not begun. For sliced publication it uses the existing hold hook. No simultaneous Worker request claim. Eight exact boolean fields in `f026_state` are required by the independent verifier in addition to every existing receipt.

Retain failures/cancellations. Final acceptance must identify reviewed HEAD, verified merged-main SHA, actual receipts and review. Record in the same PR after verification; no recursive docs-only PR. No PASS by queued workflows or compilation alone.
