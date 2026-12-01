# F_013 — Native persistent inspection session, indexed access and interactive qualification

**Status: implementation, latency hardening, protected code merges and final code-main Push PASS for the tested scope.** Documentation-main acceptance remains a separate gate; see [PR #682](https://github.com/july-rust/BoardSI/pull/682). Evidence collected 2026-11-30/12-01 KST. Baseline `44a76209584883d8fa9987caad3549e988c53e68`; exact candidate `be2285787d03e4e3535b5a1cc7350bd98b6ebf7c`; protected squash `c95c010635b61f75e4df62de1fa772ac7fc7762e`, verified signature, identical tree `245c072ec14086672d1407db2b59c7768d4e8a12`.

## Implementation contract

Native Open validates the single-file SQLite/BSIG snapshot and SHA-256, builds bounded borrowed ObjectId and membership indices and hands the same managed Rust Worker to the Main Qt Inspector. One native load per normal open; queries use BSI_NATIVE_SESSION_V1 identities and bounded BSI_NATIVE_INSPECT_V1 receipts. One-shot inspect CLI retained. Full ObjectId lookup via artwork selection and member reference activation; category/parent/child and page queries remain available. No new free-form ObjectId text-entry UI. Stored Net/Layer membership describes stored relations, not inferred contact; a stored relation may have multiple entries. Exact integer ticks/rationals, unknowns and provenance retained. Geometry length is approximate, not electrical length.

Windows lifetime read-sharing guard plus file identity/change time prevents ordinary concurrent modifications/replacements; Unix device/inode/ctime and sidecar checks invalidate changed snapshots. Initial full SHA checks, not a full rehash per query. Explicit reopen after detected change. No native writes during inspection. Cancel/timeout/crash/close and stale request handling retain fail-closed behavior; no claim of adversarial OS/kernel resistance. Reader reuses prepared SQL statements and a 16 MiB page cache; exact validation retained. Via/Drill structural checks use full ObjectId indices. No DDL/BSIG v1 or Golden change.

## Acceptance evidence

| Gate | Verified evidence / scope |
|---|---|
| T01 | Persistent Worker adopted at Native Open, one load, session/document/generation/SHA checks |
| T02 | Exact indexed full IDs, stored memberships, nested detail, independent frozen and SQL oracles |
| T03 | F012 one-shot equivalence plus independent fixture and literal synthetic oracles |
| T04 | Five restricted CAD imports, source deletion, fresh Main Qt open, inspection, Save As and reopen |
| T05 | Actual Qt selection/latest publication and member navigation; bounded NOT_RENDERED inspection |
| T06 | Actual cold/warm timing and timer-gap gate on four OS, no threshold relaxation |
| T07 | 100k trace and mixed (50k Trace + 50k Via + 50k related Drill) structural open/inspection, not rendered |
| T08 | Bounded reply/page, measured RSS and single-load checks; sampled RSS not exhaustive peak/leak proof |
| T09 | Real QProcess cancellation, timeout, crash, close/reopen and recovery; stress receipts |
| T10 | Wrong identity, source mutation / Windows sharing guard, stale publication and unchanged file checks |
| T11 | F001–F012 regressions, frozen compatibility, model/storage validation and 4 OS debug/release |
| T12 | Exact PR HEAD CI/Codex and verified protected squash PASS; final code-main Push PASS (see follow-up below); docs-main acceptance pending |

## Historical measured performance — initial PR #681 HEAD

[Qt runtime 46394400891](https://github.com/july-rust/BoardSI/actions/runs/46394400891), actual receipt verifier PASS on Linux provisional job 141764705904, Windows ARM64 141764705975, Windows x64 141764706066, macOS ARM64 141764706084. Rust 1.75, Qt 6.8.3; runner tests, not universal latency guarantees.

| Platform | 100k trace cold s / warm P95 / max ms | 100k mixed cold s / warm P95 / max ms | Mixed sampled Worker RSS bytes |
|---|---|---|---:|
| Windows x64 | 19.541 / 26 / 32 | 32.151 / 26 / 27 | 427249664 |
| Windows ARM64 | 33.801 / 36 / 38 | 56.401 / 36 / 38 | 440770560 |
| macOS ARM64 | 18.989 / 60 / 76 | 29.712 / 36 / 68 | 387039232 |
| Linux x64 provisional | 10.151 / 19 / 20 | 17.031 / 21 / 21 | 442298368 |

Fixed cold limit 20 s through 10k, 60 s above; warm P95 100/250/500 ms for 1k/10k/100k, max 1000 ms at 100k, GUI timer gap 100 ms, each process 1 GiB measured RSS, response strictly below 60,000 bytes. All measured gates passed. Windows ARM64 100k mixed cold margin only 3.599 s. Max measured timer gap 94 ms, warm sampled Worker RSS 442298368 bytes, Qt 211423232 bytes, response 58238 bytes. 128/129/1k/10k/10001/100k trace and mixed structural cases; 1300 trace warm samples and 600 mixed warm samples per platform = 7600 total. The trace warm comparison uses first/middle/last/nested; mixed covers Trace, Via, Drill, trace-point, Net and Layer. 36 same-run fresh CLI / persistent Qt trace-page comparisons exact; distinct timing boundaries (worker-only vs Qt publication), no claim of controlled old-GUI speedup or mixed A/B. 400 rapid selections, 0 stale publication, 80 close/reopen, 0 retained managed worker. Physical SI NOT_RUN.

## Exact PR qualification and preserved history

- 16/16 workflows and 58/58 check runs SUCCESS, [Numerical core 46394400821](https://github.com/july-rust/BoardSI/actions/runs/46394400821) attempt 2, Windows x64 job 141787632795 after original cancellation at cleanup. [Codex exact HEAD](https://github.com/july-rust/BoardSI/pull/681#issuecomment-7274822706), zero findings, zero unresolved threads.
- Earlier [mixed selection ordering failure 46145809685](https://github.com/july-rust/BoardSI/actions/runs/46145809685), [mixed seed and GUI timer failures 46207638877](https://github.com/july-rust/BoardSI/actions/runs/46207638877), [ARM64 cold Open timeout and Win x64 job cancellation 46212871844](https://github.com/july-rust/BoardSI/actions/runs/46212871844) retained. Earlier same-SHA macOS Qt mirror retry recorded in PR. No acceptance gate relaxed.
- [Protected implementation merge](https://github.com/july-rust/BoardSI/commit/c95c010635b61f75e4df62de1fa772ac7fc7762e). Code-main Push [Qt 46520104585](https://github.com/july-rust/BoardSI/actions/runs/46520104585) and [Numerical 46520104397](https://github.com/july-rust/BoardSI/actions/runs/46520104397) are separate from PR evidence; Qt failed the original 100 ms gate (Windows x64 103 ms then 109 ms, Linux 105 ms then passed). The failure triggered PR #683, not a threshold waiver.

No actual GPU/monitor, unrestricted CAD, manufacturing/electrical Open/Short, PCB RLGC/impedance/S-parameters, PH-08, installer/release or U/T promotion. Linux offscreen provisional. Final administrative receipt on PR #682 must record documentation PR HEAD CI/Codex, protected docs squash and exact docs-main Push. Do not infer unconditional 100% from this ledger alone.

## Final latency hardening and code-main qualification (2026-12-02 KST)

[PR #683](https://github.com/july-rust/BoardSI/pull/683) preserves the original failures and corrective history. Bounded stdout draining, staged scene retirement, lazy nested Inspector rows, sliced atomic page publication and bounded 2048×2048 overview raster reduce event-loop work. Exact vector geometry, picking, storage, detail zoom and layer-filter fallback remain; independent pixel and cancellation oracles added. All 12 cold cases enforce the original timer gap, including first visible paint. Aggregate CI job budgets changed for Windows x64 and Linux, not individual acceptance limits. No physical GPU claim.

Exact PR HEAD `4042dee70a7d63c925c1bce964960bc6d74b8fc4`: 14/14 workflows success; [Qt 46608093879](https://github.com/july-rust/BoardSI/actions/runs/46608093879) four native jobs success; [Codex receipt](https://github.com/july-rust/BoardSI/pull/683#issuecomment-7305550696) no major issues, zero unresolved threads. Protected squash `492fc7674b7963ed9169900eafa244165ea78170`. Exact code-main Push: 12/12 workflows success; [Qt 46640804558](https://github.com/july-rust/BoardSI/actions/runs/46640804558), [Numerical 46640804505](https://github.com/july-rust/BoardSI/actions/runs/46640804505). All four actual job logs explicitly report F013 exact-head cold/warm and lifecycle receipt verified.

| Platform / main Qt job | 100k trace cold s / P95 / max ms | 100k mixed cold s / P95 / max ms | Mixed Worker sampled RSS bytes |
|---|---|---|---:|
| Windows x64 / 142619261855 | 25.321 / 48 / 52 | 41.231 / 44 / 47 | 427044864 |
| Windows ARM64 / 142619261435 | 35.081 / 47 / 47 | 58.313 / 46 / 47 | 440770560 |
| macOS ARM64 / 142619261318 | 15.840 / 61 / 61 | 26.222 / 62 / 75 | 371212288 |
| Linux x64 provisional / 142619261375 | 10.331 / 35 / 36 | 17.161 / 36 / 36 | 442359808 |

All four mixed 100k rows show exact_oracle=true, native_loads=1, 100 warm samples, response 58211 bytes. ARM64 cold margin only 1.687 s; no universal timing guarantee. These are structural inspections, not 100k rendered artwork. The historical PR #681 measurements above are not final-main values. Documentation-only closure is not a new functional stage; no F_014 start.
