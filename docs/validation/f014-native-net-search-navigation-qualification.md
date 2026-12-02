# F_014 — Native .bsi Net Search and Object Navigation

**Status: implementation, exact-head PR qualification and code squash merge PASS (defined/tested scope); main Push and documentation acceptance require final PR receipts.** Baseline `e31cfd7a52b1a2007f2421969f7c977353be26cf`, F013 final receipt PR #684. Code main `9bd515ed93eee08e604d8f4e249d2399a9a06236`.

## Contract

- Reuse the existing validated, read-only F013 session. Exact case-sensitive lookup uses a sorted borrowed name index; substring matching scans that bounded name index. Results are ordered by stored name and canonical index; duplicate names retain their full ObjectId.
- Explicit 1–512 UTF-8 byte query, exact/partial modes, at most 128 rows and strictly below the existing 60,000 byte response envelope. Page continuation does not skip rows. Invalid inputs fail closed.
- Main Qt uses the existing asynchronous inspector and stored membership query. Double-click a search row to inspect its stored members, and a member to inspect its full identity and navigate to a matching visible Artwork primitive when available. Hidden/unselectable or NOT_RENDERED objects remain inspection-only. No invented geometry or connectivity.
- The latest submitted search supersedes prior in-flight publication. Existing session identity, digest, document and generation guards remain. No Native schema, BSIG or Golden changes. No physical contact or SI claim.

## Qualification ledger

| Gate | Required evidence | Current status |
|---|---|---|
| Q01 | Exact/partial, no match, duplicate spelling, Unicode, input/byte/page boundary and SQL oracle | PASS — real Worker, literal duplicate/Unicode and invalid frame tests, SQL oracle |
| Q02 | Independent stored membership and full ObjectId | PASS — SQL membership and canonical identity |
| Q03 | Actual Qt member navigation and exact selected reference | PASS — 4 OS actual Qt |
| Q04 | Hidden and NOT_RENDERED, missing reference | PASS — hidden/unselectable and NOT_RENDERED fixtures; missing ID guarded by existing F013 lookup |
| Q05 | Latest, cancel, close, reopen, file change and worker fault | PASS — latest, clear, cancel, timeout, crash, close/reopen; inherited F013 snapshot identity guards |
| Q06 | Source-free search | PASS — real Worker, removed CAD source, unchanged native bytes |
| Q07 | 1k/10k/100k **Net count** and 100 requests each, P95 <=500 ms, max <=1000 ms, Qt gap <=100 ms, <60k bytes, <=1 GiB per process; F013 gates unchanged | PASS — 1,200 timed Qt searches, independent verifier; see measurements below |
| Q08 | F001–F013 regression and actual four-platform Qt; exact HEAD independent Codex and protected-main CI | PR 14/14 PASS; exact Codex 0; code squash merged; main Push and final documentation acceptance pending receipt |

Local checkout/build unavailable in authoring environment; executed through actual GitHub CI. Physical SI, GPU qualification, full connectivity, broader CAD import and F015 are excluded. Exact final HEAD, workflow receipts, review, verified squash and main Push must be recorded before COMPLETE.

## Initial PR #686 evidence (2026-12-02 KST)

- Initial head `26f8e1d6bf3b24288a50b7fa87ab984112c5dfb5`: 10/14 workflows SUCCESS, 4 failed. [Numerical core log](https://github.com/july-rust/BoardSI/actions/runs/46796455027) and F003/F004 logs identify rustfmt failure at the new query/mode extraction. Corrected in `799926614b15373a1348fcf8ef507e404081477d`. No test thresholds changed. Initial Windows x64 numerical job was cancelled; no PASS claimed for that job.
- [Qt runtime](https://github.com/july-rust/BoardSI/actions/runs/46796455065): four real platform jobs succeeded. Actual F014 search, membership, navigation and latest-query PASS for 128 rendered and 100k structural mixed-geometry fixtures in jobs [Windows x64](https://github.com/july-rust/BoardSI/actions/runs/46796455065/job/143172517437), [Windows ARM64](https://github.com/july-rust/BoardSI/actions/runs/46796455065/job/143172517519), [macOS ARM64](https://github.com/july-rust/BoardSI/actions/runs/46796455065/job/143172517473), [Linux provisional](https://github.com/july-rust/BoardSI/actions/runs/46796455065/job/143172517507). These fixtures do not have 100k distinct Nets.
- [Initial exact Codex receipt](https://github.com/july-rust/BoardSI/pull/686#issuecomment-7333069299) found no major issues; no unresolved threads. Superseded by subsequent test/formatting changes; new exact-head review is required.
- Added distinct-Net fixture, actual Qt performance samples, durable verifier, hidden-layer and input boundary cases, real search lifecycle/fault tests, and a real Native duplicate/Unicode/pagination/invalid-frame test. Their final exact-head results follow below.

## Final PR qualification and merge — 2026-12-02 KST

- Exact reviewed HEAD `30255153a9302a26955c85209f2738b2dd040ad9`, 14/14 workflows SUCCESS; cancelled macOS ARM64 Numerical job retried successfully in [Numerical core run 46801619468](https://github.com/july-rust/BoardSI/actions/runs/46801619468), replacement job [143211729436](https://github.com/july-rust/BoardSI/actions/runs/46801619468/job/143211729436). Original cancelled job logs unavailable (404); no inferred cause.
- [Codex exact-head review](https://github.com/july-rust/BoardSI/pull/686#issuecomment-7333791016): zero findings and unresolved threads. No separate security-review claim.
- [PR #686](https://github.com/july-rust/BoardSI/pull/686) squash merged to [code main 9bd515ed](https://github.com/july-rust/BoardSI/commit/9bd515ed93eee08e604d8f4e249d2399a9a06236). All nine changed file blob SHAs compared equal between reviewed HEAD and code main. No schema/Golden or acceptance threshold changes. Main Push evidence must be attached to the PR receipt; no recursive documentation PR solely to embed its own future SHA.
- Actual [Qt runtime run 46801619499](https://github.com/july-rust/BoardSI/actions/runs/46801619499): 4/4 platform jobs pass both F013 unchanged regression and independent F014 receipt verifier. 100 searches per scale per platform = 1,200 timed searches; same Worker, source-free fixture, exact expected names and ID oracle, unchanged SHA. Separate one-shot pagination and search cancellation/timeout/crash/close/reopen tests pass. The 100k-Net fixture has minimal geometry; the 100k-primitive fixture separately tests structural inspection, not rendered artwork.

| Platform (Linux provisional) | 1k P95 ms | 10k P95 ms | 100k P95 ms | 100k cold Open ms | 100k max search ms |
|---|---:|---:|---:|---:|---:|
| [Windows x64](https://github.com/july-rust/BoardSI/actions/runs/46801619499/job/143189960480) | 21 | 22 | 37 | 11600 | 41 |
| [Windows ARM64](https://github.com/july-rust/BoardSI/actions/runs/46801619499/job/143189960567) | 23 | 26 | 47 | 21635 | 47 |
| [macOS ARM64](https://github.com/july-rust/BoardSI/actions/runs/46801619499/job/143189960457) | 31 | 36 | 45 | 8653 | 50 |
| [Linux x64](https://github.com/july-rust/BoardSI/actions/runs/46801619499/job/143189960503) | 20 | 21 | 36 | 8860 | 42 |

Worst observed across all scales: P95 47 ms (gate 500), max 50 ms (gate 1000), warm timer gap 15 ms (gate 100), sampled Worker RSS 185999360 bytes and Qt peak/sampled RSS 257294336 bytes (1 GiB per process), max response 27629 bytes (strictly <60000). All 12 performance cases pass. Synthetic fixture measurements are not arbitrary vendor-board or instantaneous memory peak guarantees. No direct full electrical connectivity, SI, GPU or product release claim. Search-specific fault cases plus inherited session guards are not an exhaustive adversarial lifecycle proof.

Final code-main and documentation-main acceptance will be recorded on the PR receipts, linked from the single F014 checklist row. Do not claim 100% COMPLETE until those exact main checks are verified.
