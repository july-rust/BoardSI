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

## Evidence checkpoint — 2026-12-05

Candidate HEAD `a65740535a84e17dc63fb10a1c0897021cb887b1` produced actual F011 Qt qualification receipts on all four targets. Each receipt has `pass=true`, exact `source_sha`, nine boundary cases, two large-result cases and all seven negative/lifecycle fields. Independent SHA-256 recomputation of each page's ordered source-object IDs passed for every target.

| Target | Artifact ID | Receipt |
|---|---:|---|
| Ubuntu x86_64 | 15925364666 | PASS |
| macOS ARM64 | 15926562360 | PASS |
| Windows x64 | 15926427373 | PASS |
| Windows ARM64 | 15927066763 | PASS |

Cross-platform receipt verification:
- Boundary totals: 0, 1, 127, 128, 129, 255, 256, 257, 300.
- Byte-budget split: 78 / 78 / 78 / 66.
- Large result totals: 10,000 and 99,999; first three pages verified in both directions.
- Negative cases: bounded trail, duplicate/partial return history, manual offset and empty end, superseded search, malformed offset/total/reference/query, cancel/timeout/crash/hide/close/reopen and file replacement.
- Same worker and unchanged source SHA confirmed.

Independent Codex code review completed on `a65740535a84e17dc63fb10a1c0897021cb887b1` with no findings.

**Required CI exception still open at this checkpoint:** the first Windows x64 Qt Runtime attempt failed the separate A_021 PADS POUROUT fixture-import/source-parity assertion (receipt `pass=false`); the same test passed on base `6ddb6d1`. A retry of that Windows x64 job is running. Windows ARM64's first attempt was cancelled by fail-fast, although its actual F011/F024 receipt had already been generated and passed; rerun after the active Windows x64 attempt is required. Do not merge until the complete required Qt Runtime workflow is green and exact-head checks are current.

Q01–Q08: actual four-target F024 receipts PASS. Q09: BLOCKED by required Qt Runtime workflow completion (Codex code review PASS). Q10: NOT RUN; protected merge and exact-main post-merge receipt pending.
