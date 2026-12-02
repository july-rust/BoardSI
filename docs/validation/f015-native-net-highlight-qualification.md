# F_015 — Native .bsi Net Highlight, Artwork Fit & Fail-Closed Qualification

**Status: implementation, exact-head PR qualification, protected code merge and four-platform F015 code-main functional receipts PASS (defined/tested scope). Full main Push regression and documentation acceptance require final linked PR receipts.** Baseline `d30916140f0d6da7eb4fb212aa688417dbff725b`; code main `166aa3b53d96737602b3d5363374e5937b2cad5b`.

## Contract and limits

- Reuse the accepted read-only F013 session, full canonical Net reference, and stored Net membership; no name-based or physical connectivity inference. Compact transport preserves the full ObjectId, up to eight individually bounded 128-row logical pages per frame, strictly below 60,000 bytes.
- Stage exact reference matches only and commit after all membership pages validate. Match multiple primitives per logical object; preserve picking and layer visibility. Fit uses finite scene bounds, viewport scale and explicit center. Clear, supersede, close, file change and worker faults invalidate stale results. No persistent UI state or native file mutation.
- Existing 10,000-primitive display ceiling and structural inspection limits unchanged. Larger structural fixtures remain NOT_RENDERED; no schema/BSIG/Golden changes, physical connectivity/SI or GPU/product qualification.

## Qualification ledger

| Gate | Evidence | Status |
|---|---|---|
| Q01 | Exact stored membership, duplicate names and independent SQL oracle; malformed reference | PASS — real Rust tests and Qt receipts |
| Q02 | Actual Highlight/Fit/Clear, picking, multiple primitives | PASS — four Qt platforms |
| Q03 | Hidden layers, visible counts, NOT_RENDERED | PASS — four Qt platforms |
| Q04 | Latest request, A/B/A stale queued target, deselection, Clear/Cancel, timeout/crash, Close/Reopen, replacement | PASS — four Qt platforms; Windows denies replacement under read guard, Unix invalidates and requires reopen |
| Q05 | 128/1k/10k x30, P95 <=500 ms, max <=1000 ms, timer gap <=100 ms, frame <60000 bytes, RSS <=1 GiB/process, source-free SHA | PASS — 360 samples each at PR and code main; independent verifier |
| Q06 | Existing regression, actual four-platform Qt, exact-head Codex, protected merge and exact-main Push | PR 14/14 PASS, Codex zero, code merge and 11/11 blobs PASS; all four F015 code-main receipts PASS; full Push and final documentation acceptance via PR receipt |

## Development and defect closure

| Evidence | Disposition |
|---|---|
| Initial review P2: Fit could use previous Net; early empty-paint timing | Fixed: bind selected full reference and measure actual committed-overlay paint |
| Initial Windows relocation C4456 local shadowing | Fixed without weakening warnings |
| [Initial Qt run 46830316766](https://github.com/july-rust/BoardSI/actions/runs/46830316766): 10k P95 616/701/676/348 ms (Win x64/ARM64/macOS/Linux) | Failed 500 ms gate on three platforms; no waiver |
| [Intermediate Qt run 46834542194](https://github.com/july-rust/BoardSI/actions/runs/46834542194): 400/612/607/320 ms; narrow viewport Fit failed | Compact bounded full-reference transport, explicit center and viewport scale |
| [Qt run 46841937863](https://github.com/july-rust/BoardSI/actions/runs/46841937863): 4/4 Qt PASS, 10k P95 196/250/247/150 ms | Codex P2 exposed stale queued B after A/B/A; fixed selection-change, launch and commit guards; added regression and receipt verification |
| Final exact HEAD `63e98d9f9b59f5a18d1d33e30545e220b45fde7b` | 14/14 PR workflows SUCCESS after retries; [Codex](https://github.com/july-rust/BoardSI/pull/688#issuecomment-7337680321) completed, zero findings/unresolved threads |

## Final code PR and code-main evidence

[PR #688](https://github.com/july-rust/BoardSI/pull/688) squash merged to [166aa3b5](https://github.com/july-rust/BoardSI/commit/166aa3b53d96737602b3d5363374e5937b2cad5b). All 11 changed file blob SHAs and contents matched exact reviewed HEAD ([merge receipt](https://github.com/july-rust/BoardSI/pull/688#issuecomment-7344207730)). PR [Qt runtime](https://github.com/july-rust/BoardSI/actions/runs/46859780507), [Numerical core](https://github.com/july-rust/BoardSI/actions/runs/46859780729), [SQLite schema](https://github.com/july-rust/BoardSI/actions/runs/46859780779) all ultimately SUCCESS. Initial cancelled jobs and Windows ARM64 A021 exit 1 were retried at unchanged HEAD; causes not established. No gates changed.

Actual [code-main Qt run 46873198483](https://github.com/july-rust/BoardSI/actions/runs/46873198483), 30 timed committed-overlay paints per scale/platform. Same Worker and unchanged SHA throughout; independent receipt verifier passed on all four jobs. The measurements below are from the initial main Push attempt, not an assumed later retry.

| Platform | PR P95 128/1k/10k (ms) | main P95 128/1k/10k (ms) | main maximum (ms) |
|---|---:|---:|---:|
| [Windows x64](https://github.com/july-rust/BoardSI/actions/runs/46873198483/job/143432918310) | 18/49/235 | 19/52/242 | 245 |
| [Windows ARM64](https://github.com/july-rust/BoardSI/actions/runs/46873198483/job/143432918320) | 14/42/252 | 14/40/254 | 261 |
| [macOS ARM64](https://github.com/july-rust/BoardSI/actions/runs/46873198483/job/143432918294) | 30/59/294 | 26/63/214 | 225 |
| [Linux x64 provisional](https://github.com/july-rust/BoardSI/actions/runs/46873198483/job/143432918463) | 9/28/148 | 9/27/149 | 152 |

Worst main measurement: P95 254 ms, maximum 261 ms, timer gap 44 ms, frame 44888 bytes, Qt RSS 231227392 bytes, Worker RSS 101888000 bytes. All defined resource limits PASS. PR initial worst: P95 294 ms, max 331 ms, timer gap 57 ms, frame 44888 bytes, Qt RSS 244350976 bytes, Worker RSS 101883904 bytes.

As of 2026-12-03 KST, code-main Push: 11/12 workflows SUCCESS; macOS Qt F015 receipt passed before later A024 regression step was cancelled; specific job rerun requested. Overall Qt workflow not accepted solely on the F015 receipt. The final code-main and documentation-main receipts are recorded in [PR #688](https://github.com/july-rust/BoardSI/pull/688); no recursive documentation PR solely to embed future SHAs. Do not claim 100% COMPLETE until both exact-main checks and documentation review are verified.

Local checkout/toolchain unavailable in authoring environment; actual qualification used GitHub Actions. Synthetic fixture timings and sampled RSS are not arbitrary vendor-board guarantees. No full physical connectivity, SI solver, GPU, release or F016 claim.
