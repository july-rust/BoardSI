# F_025 — Native Net Search Query State Consistency, Stale Result Protection

Candidate only. Base `ceba7e3baf611589fb95050013aead028cbf63fa`. [F024 final acceptance](https://github.com/july-rust/BoardSI/pull/701#issuecomment-7437144790). #46/EB-02 OPEN. Preserve the initial F024 Windows x64 A_021 PADS POUROUT failure (root cause unestablished), all existing thresholds and history.

## Bounded contract
- Draft text/mode exact comparison with submitted values. A completed mismatched page is visibly previous, read-only, and cannot paginate, enter membership, or start Highlight/fit/layer navigation. Restoring the draft restores the existing exact page without a Worker request. Inspect with a mismatched draft explicitly starts a fresh first-page search as in F024; no old offset is used.
- Actual responses still validated by request/session/document/generation/digest/query and ordered reference inventory. An in-flight or sliced publication for a mismatched draft is not published; a staged Highlight may not commit for that draft. Existing committed Artwork is not cleared by editing a draft alone.
- F021 explicit Back restores the saved query even after edits while viewing members. F022/F023/F024 and persistent read-only Worker contracts unchanged. The Worker accepts exactly one outstanding frame; supersession drains the previous request before sending the next. A B-then-A reordered response cannot occur under the supported protocol; unsolicited/wrong-request frames remain fail-closed, not silently accepted. Actual delayed/superseded request and bad request identity tested; no claim of simultaneous Worker requests.
- No production Rust, IPC, schema, importer, geometry, solver, release or threshold changes.

| Gate | Required evidence (all NOT RUN until inspected) |
|---|---|
| Q01 | Actual Main Qt draft text/mode stale guard; direct stale row signal rejected |
| Q02 | Exact JSON, selection, page range and same Worker after draft restoration |
| Q03 | Explicit fresh first-page query and latest submission |
| Q04 | Edit during request and sliced publication, serialized supersession, malformed mode/request plus F024 faults |
| Q05 | Existing F021-F024 and Artwork regression receipts |
| Q06 | Existing lifecycle and source digest receipts |
| Q07 | Four-target actual Qt and independent receipt verifier, exact HEAD |
| Q08 | Exact-head CI/Codex, protected SHA-guarded squash, exact-main push/Qt, same-PR final acceptance |

No PASS by compilation or queued CI. Final receipt must identify exact reviewed HEAD and verified main. No physical SI/product acceptance claim.

## Historical CI interruption and correction — 2026-12-06 KST

Candidate `982f820f3d66b730129404cd2faff9dfc0861c70`: 13/14 PR workflows passed; exact-HEAD Codex zero findings. All four F025 actual Qt receipts passed their eight query-state flags and independent verifier. Windows ARM64 original job [145680256984](https://github.com/july-rust/BoardSI/actions/runs/47522012642/job/145680256984) started 12:53:18 UTC, cancelled 13:23:23 UTC; retry [145860257984](https://github.com/july-rust/BoardSI/actions/runs/47522012642/job/145860257984) started 22:53:57 UTC, cancelled 23:23:58 UTC (both December 5). Both stopped during additional Qt Quick install after successful F025 receipt; retry artifact 15957864996. The ~30-minute elapsed times match the configured 30-minute job timeout, strongly indicating aggregate budget exhaustion rather than a demonstrated product failure. The specific cancellation reason is not independently exposed by the API. Increase only the Windows ARM64 aggregate job budget to 45 minutes, retaining all required steps, individual test timeouts, performance thresholds, and protection rules. Revalidate the new exact HEAD on every required workflow and Codex. Q07/Q08 not yet accepted.
