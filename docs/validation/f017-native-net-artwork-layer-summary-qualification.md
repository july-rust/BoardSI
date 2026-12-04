# F_017 — Native .bsi Net Artwork Layer Summary

**Status: implementation, exact-head PR CI/review, protected code merge and
four-platform code-main Native Qt qualification PASS (defined scope). Full
code-main Push and protected documentation acceptance require final PR receipts.**

## Contract

The Native Inspector's Net Artwork Layer Summary tab lists matched, scene-visible,
and hidden primitives from the committed F015 highlight. Accepted layer names are
unique in the existing validated Artwork envelope; the layer list is the accepted
scene identity namespace, not an unvalidated display alias. A '*' shared primitive
is counted once in a separate row (not duplicated across pad layers). Visibility
uses the existing scene/filter state, not viewport clipping or physical copper
connectivity. No schema, worker protocol, geometry, importer, release, or physical
SI changes. Counts are invalidated on Clear, supersession, document or session loss.
Unknown layer metadata fails closed. NOT_RENDERED is not a zero count.

## Qualification

Existing mixed synthetic Native fixtures supply independent front-trace and via
counts, with the back-layer filter and shared bucket verified at 128/1k/10k.
The 100k structural case remains NOT_RENDERED. Existing duplicate-name fixture
checks distinct full references, multiple primitives, all hidden, Fit/Restore,
invalid layer metadata, lifecycle and unchanged file SHA. Existing F011–F016
thresholds are unchanged. The actual Qt receipt must include all six F017 keys
and match the exact source SHA in the independent verifier.

| Gate | Status |
|---|---|
| Q01–Q08 actual four-platform Qt + verifier | PASS on PR and code-main; existing regression gates retained |
| Exact PR HEAD CI and Codex review | 14/14 SUCCESS; zero findings/unresolved threads |
| Protected code merge | PASS; all six changed blobs and contents equal reviewed HEAD |
| Exact code-main Push and documentation closure | Final linked PR receipts required |

macOS intermittent timer gap mechanism remains not proven eliminated; F015's
100 ms gate is retained. No physical SI or hardware GPU qualification claim.
Final evidence is to be recorded in the linked PR receipt without recursive
documentation-only commits.


## Acceptance evidence — 2026-12-04 KST

- Exact reviewed PR HEAD `28dba0307bb5e7f083b09700a519c7a325e6e9f5`:
  14/14 workflows SUCCESS; [Codex receipt](https://github.com/july-rust/BoardSI/pull/692#issuecomment-7374403342) completed, zero findings and unresolved threads.
  Two cancelled macOS F003 jobs passed on retry; original log blobs unavailable.
- Protected squash [0eb87b79](https://github.com/july-rust/BoardSI/commit/0eb87b79903e7f877ce1f319ec966184194b7b52);
  [merge receipt](https://github.com/july-rust/BoardSI/pull/692#issuecomment-7375262529) confirms six changed blobs and contents match.
- Actual [PR Qt](https://github.com/july-rust/BoardSI/actions/runs/47080119601)
  and [code-main Qt](https://github.com/july-rust/BoardSI/actions/runs/47086141087):
  four platforms PASS; F017 receipt verifier, source-free SHA and existing gates PASS.

| Platform | PR 10k P95 ms | Main 10k P95 ms | Main max ms | Main timer gap ms |
|---|---:|---:|---:|---:|
| Windows x64 | 212 | 257 | 258 | 42 |
| Windows ARM64 | 265 | 284 | 306 | 39 |
| macOS ARM64 | 267 | 203 | 205 | 37 |
| Linux x64 provisional | 208 | 167 | 170 | 41 |

PR and main: 30 committed-overlay samples per scale/platform; these are F015
regression metrics, not separate F017 rendering speed claims. Main max response
44888 bytes; unchanged native SHA. Initial main macOS [F013 failure](https://github.com/july-rust/BoardSI/actions/runs/47086141087/job/144182660531)
was a warm GUI gap of 102 ms (gate 100 ms) before F017. Same-SHA
[retry](https://github.com/july-rust/BoardSI/actions/runs/47086141087/job/144200636890)
passed; intermittent mechanism not proven eliminated. No thresholds relaxed.

At documentation preparation, exact code-main Push was 11/12 SUCCESS;
[Numerical core](https://github.com/july-rust/BoardSI/actions/runs/47086140901)
Windows x64 was cancelled twice and retried on the same SHA; cancellation cause
unknown, emitted test summaries showed zero failures, but cancellation is not PASS.
See [code-main acceptance receipt](https://github.com/july-rust/BoardSI/pull/692#issuecomment-7393826148) and the PR conversation for
final numerical retry outcome, all code-main checks, and protected documentation
merge/push evidence. Do not declare COMPLETE until all are confirmed.

### CI execution-budget correction — 2026-12-04 KST

The original code-main Numerical core Windows x64 job was cancelled on three
attempts: [1](https://github.com/july-rust/BoardSI/actions/runs/47086140901/job/144182678829),
[2](https://github.com/july-rust/BoardSI/actions/runs/47086140901/job/144200655553),
[3](https://github.com/july-rust/BoardSI/actions/runs/47086140901/job/144639471834).
Runner log spans were approximately 604, 608 and 597 seconds respectively,
consistent with the configured 10-minute aggregate job budget. The exact
external cancellation trigger is not independently established, but exhaustion
of the job budget is strongly supported. The original SHA remains 11/12;
cancelled is not PASS. The Windows x64 aggregate budget alone is increased
from 10 to 20 minutes; all debug/release/stress commands, individual acceptance
limits and product source remain unchanged. PR #693 is therefore no longer
documentation-only and must undergo full exact-head CI, independent Codex
review and protected merge followed by full exact final-main CI. Record both
the original SHA result and final corrected SHA result in PR receipts; do not
represent the original cancellation as success. No F018 or release changes.
