# F_024 — Native Net Search Bidirectional Page Navigation

**Candidate; not a final qualification.** Baseline `6ddb6d1f8a6c19ddc11e8261ac11e2f6227a8bd7`. [F023 final receipt](https://github.com/july-rust/BoardSI/pull/700#issuecomment-7435416029). Issue #46 / EB-02 OPEN.

## Contract
- Use the actual returned offset, row count and total; Previous uses up to 8192 retained visited offsets, falling back to max(0, offset-128) at a direct/evicted origin. A fallback is not an assertion of identical prior page partition.
- Same read-only persistent Worker and active case-sensitive search query/mode. Search button starts a fresh search; Inspect offset uses the current query if the controls match that query and the selected offset is nonzero. Otherwise start a new search. Range is actual published rows, including 0 / 0.
- Validate returned search identity, total continuity, ordered reference inventory and exact name matching before publication. No accumulated result cache. Retain search context (including bounded trail and total) across F021/F022 member/object returns. Preserve F023 member path and visual state.
- No production Rust, IPC, schema, importer, geometry, solver or release change. Rust fixture seed is test-only. 100k distinct-Net structural inspection is not a 100k rendered Artwork claim.

## Gates
| Gate | Candidate test and required evidence |
|---|---|
| Q01 | Actual Main Qt Previous/Next and range |
| Q02 | 0/1/127/128/129/255/256/257 matches and 300 long-ID matches |
| Q03 | Actual reverse JSON equality, manual 137→9, empty end; 8192-entry bound helper |
| Q04 | Exact duplicate names / partial mode, independent deterministic identity hash |
| Q05 | F021/F022/F023 regressions and byte-truncated duplicate search return history |
| Q06 | Actual malformed offset/total/duplicate/query, supersession, cancel/timeout/crash, hide/close/reopen, replacement |
| Q07 | Existing visual state regressions and source SHA unchanged |
| Q08 | 10k matches and 99999 matches on a 100k-Net fixture, bounded first three pages and reverse, existing performance gates |
| Q09 | Actual four-target Qt, independent verifier, exact-head CI and Codex |
| Q10 | F023 checklist reconciliation, protected squash, exact merged-main CI and Qt receipt |

All gates remain NOT_VERIFIED until their actual evidence is inspected. Existing failures (F021 timer, F023 A022/timer, #46/EB-02) remain recorded. No threshold relaxation. Final same-PR receipt must identify exact HEAD and merged main; no recursive documentation PR. No physical contact/SI or product acceptance claim.
