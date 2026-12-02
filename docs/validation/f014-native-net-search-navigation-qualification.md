# F_014 — Native .bsi Net Search and Object Navigation

**Status: candidate implementation; final exact-head qualification pending.** Baseline e31cfd7a52b1a2007f2421969f7c977353be26cf, F013 final receipt PR #684. This document records scope and intended tests, not passing evidence.

## Contract

- Reuse the existing validated, read-only F013 session. Exact case-sensitive lookup uses a sorted borrowed name index; substring matching scans that bounded name index. Results are ordered by stored name and canonical index; duplicate names retain their full ObjectId.
- Explicit 1–512 UTF-8 byte query, exact/partial modes, at most 128 rows and strictly below the existing 60,000 byte response envelope. Page continuation does not skip rows. Invalid inputs fail closed.
- Main Qt uses the existing asynchronous inspector and stored membership query. Double-click a search row to inspect its stored members, and a member to inspect its full identity and navigate to a matching visible Artwork primitive when available. Hidden/unselectable or NOT_RENDERED objects remain inspection-only. No invented geometry or connectivity.
- The latest submitted search supersedes prior in-flight publication. Existing session identity, digest, document and generation guards remain. No Native schema, BSIG or Golden changes. No physical contact or SI claim.

## Qualification ledger

| Gate | Required evidence | Current status |
|---|---|---|
| Q01 | Exact/partial, no match, duplicate spelling, Unicode, input/byte/page boundary and SQL oracle | Expanded real Worker and unit tests; final NOT_RUN |
| Q02 | Independent stored membership and full ObjectId | Existing F013 regression extended; final NOT_RUN |
| Q03 | Actual Qt member navigation and exact selected reference | Initial 4 OS Qt navigation PASS; final NOT_RUN |
| Q04 | Hidden and NOT_RENDERED, missing reference | Initial NOT_RENDERED PASS; hidden-layer test added, final NOT_RUN |
| Q05 | Latest, cancel, close, reopen, file change and worker fault | Initial latest request PASS; search-specific clear, cancel, timeout, crash, close/reopen tests added; final NOT_RUN |
| Q06 | Source-free search | Candidate real Worker test removes CAD source; final NOT_RUN |
| Q07 | 1k/10k/100k **Net count** and 100 requests each, P95 <=500 ms, max <=1000 ms, Qt gap <=100 ms, <60k bytes, <=1 GiB per process; F013 gates unchanged | Dedicated synthetic 1k/10k/100k stored-Net fixtures, 100 warm searches each, independent receipt verifier added; final NOT_RUN |
| Q08 | F001–F013 regression and actual four-platform Qt; exact HEAD independent Codex and protected-main CI | NOT_RUN |

Local checkout/build unavailable in authoring environment. Candidate tests must be compiled and executed by CI; no native platform acceptance or completion claim. Physical SI, GPU qualification, full connectivity, broader CAD import and F015 are excluded. Exact final HEAD, workflow receipts, review, verified squash and main Push must be recorded before COMPLETE.

## Initial PR #686 evidence (2026-12-02 KST)

- Initial head `26f8e1d6bf3b24288a50b7fa87ab984112c5dfb5`: 10/14 workflows SUCCESS, 4 failed. [Numerical core log](https://github.com/july-rust/BoardSI/actions/runs/46796455027) and F003/F004 logs identify rustfmt failure at the new query/mode extraction. Corrected in `799926614b15373a1348fcf8ef507e404081477d`. No test thresholds changed. Initial Windows x64 numerical job was cancelled; no PASS claimed for that job.
- [Qt runtime](https://github.com/july-rust/BoardSI/actions/runs/46796455065): four real platform jobs succeeded. Actual F014 search, membership, navigation and latest-query PASS for 128 rendered and 100k structural mixed-geometry fixtures in jobs [Windows x64](https://github.com/july-rust/BoardSI/actions/runs/46796455065/job/143172517437), [Windows ARM64](https://github.com/july-rust/BoardSI/actions/runs/46796455065/job/143172517519), [macOS ARM64](https://github.com/july-rust/BoardSI/actions/runs/46796455065/job/143172517473), [Linux provisional](https://github.com/july-rust/BoardSI/actions/runs/46796455065/job/143172517507). These fixtures do not have 100k distinct Nets.
- [Initial exact Codex receipt](https://github.com/july-rust/BoardSI/pull/686#issuecomment-7333069299) found no major issues; no unresolved threads. Superseded by subsequent test/formatting changes; new exact-head review is required.
- Added distinct-Net fixture, actual Qt performance samples, durable verifier, hidden-layer and input boundary cases, real search lifecycle/fault tests, and a real Native duplicate/Unicode/pagination/invalid-frame test. Their execution and final protected main receipt remain required. No completion claim.
