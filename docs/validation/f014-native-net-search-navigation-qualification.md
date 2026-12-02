# F_014 — Native .bsi Net Search and Object Navigation

**Status: candidate implementation; qualification pending.** Baseline e31cfd7a52b1a2007f2421969f7c977353be26cf, F013 final receipt PR #684. This document records scope and intended tests, not passing evidence.

## Contract

- Reuse the existing validated, read-only F013 session. Exact case-sensitive lookup uses a sorted borrowed name index; substring matching scans that bounded name index. Results are ordered by stored name and canonical index; duplicate names retain their full ObjectId.
- Explicit 1–512 UTF-8 byte query, exact/partial modes, at most 128 rows and strictly below the existing 60,000 byte response envelope. Page continuation does not skip rows. Invalid inputs fail closed.
- Main Qt uses the existing asynchronous inspector and stored membership query. Double-click a search row to inspect its stored members, and a member to inspect its full identity and navigate to a matching visible Artwork primitive when available. Hidden/unselectable or NOT_RENDERED objects remain inspection-only. No invented geometry or connectivity.
- The latest submitted search supersedes prior in-flight publication. Existing session identity, digest, document and generation guards remain. No Native schema, BSIG or Golden changes. No physical contact or SI claim.

## Qualification ledger

| Gate | Required evidence | Current status |
|---|---|---|
| Q01 | Exact/partial, no match, duplicate spelling, Unicode, input/byte/page boundary and SQL oracle | Candidate tests added; NOT_RUN |
| Q02 | Independent stored membership and full ObjectId | Existing F013 regression extended; NOT_RUN |
| Q03 | Actual Qt member navigation and exact selected reference | Candidate Qt tests added; NOT_RUN |
| Q04 | Hidden and NOT_RENDERED, missing reference | NOT_VERIFIED |
| Q05 | Latest, cancel, close, reopen, file change and worker fault | Candidate latest/clear test added; remaining qualification NOT_RUN |
| Q06 | Source-free search | Candidate real Worker test removes CAD source; NOT_RUN |
| Q07 | 1k/10k/100k **Net count** and 100 requests each, P95 <=500 ms, max <=1000 ms, Qt gap <=100 ms, <60k bytes, <=1 GiB per process; F013 gates unchanged | NOT_RUN; existing F013 structural fixture is not a 100k-net search benchmark |
| Q08 | F001–F013 regression and actual four-platform Qt; exact HEAD independent Codex and protected-main CI | NOT_RUN |

Local checkout/build unavailable in authoring environment. Candidate tests must be compiled and executed by CI; no native platform acceptance or completion claim. Physical SI, GPU qualification, full connectivity, broader CAD import and F015 are excluded. Exact final HEAD, workflow receipts, review, verified squash and main Push must be recorded before COMPLETE.
