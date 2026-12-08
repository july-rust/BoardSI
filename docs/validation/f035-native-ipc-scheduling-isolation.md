# F_035 — Native Windows x64 IPC Delivery Notification & GUI Scheduling Isolation

## Disposition (2026-12-08 KST)

**BLOCKED at Q02; NOT COMPLETE.** Baseline protected main `33568f50f05784fe76ac8556bc1e8f8e967abb34`. F034 remains MERGED/BLOCKED, Q06 FAIL, 108/105 ms vs 100 ms. No F034 reruns. No production or existing required workflow changes. No PR or merge.

## Capability probes (not F013 qualification)

| | Probe 1 | Probe 2 |
|---|---|---|
| Source | `0198da41790f1d125abd189e9a9a7a2eab778def` | `ab35fc301580b87affb76a38a952a94616cdca53` |
| Run | [47963277904](https://github.com/july-rust/BoardSI/actions/runs/47963277904) | [47963414004](https://github.com/july-rust/BoardSI/actions/runs/47963414004) |
| Job | 147130776472 | 147131246585 |
| Workflow result | FAIL (dumper option ordering) | SUCCESS (capture only, UNCORRELATED) |
| Artifact | [16125106138](https://github.com/july-rust/BoardSI/actions/runs/47963277904/artifacts/16125106138) | [16124202081](https://github.com/july-rust/BoardSI/actions/runs/47963414004/artifacts/16124202081) |
| Artifact ZIP SHA-256 | b6a9192ae3818a9aa7b4ae63bd3f064f7ebcc8b249a3236ac5eb44e44da99dd1 | 93ef36d47741a6f817a09c0fc43e9dc28dc916bac0253c482ee4726c754d5d14 |
| ETL SHA-256 (reported, not independently rehashed) | 69a0a80ef33b55b4b220f1a7cbfc9b7243d91716458102fe717c5e091cf0c539 | 5d9387eb113262041af6e40a381a6fb338a913f6f90552fef5e5e3b74555e736 |
| ETL bytes | 7929856 | 8650752 |
| Administrator / start / stop | true / true / true | true / true / true |
| xperf | 10.0.26100.9457 | 10.0.26100.9457 |
| PID/TID | 5432/6496 | 6300/5200 |
| QPC frequency Hz | 10000000 | 10000000 |
| read submit / write begin | 11701684114 / 11701718188 | 1738405721 / 1738435725 |
| flush return / read observed | 11701742876 / 11701765422 | 1738455700 / 1738473794 |
| Synthetic bytes | 41 | 41 |
| Stats / dumper exit | 0 / -2147418113 | 0 / 0 |
| CSwitch / ReadyThread text matches | NOT VERIFIED | 2124 / 1212 |
| Unique synthetic pipe name text matches | NOT VERIFIED | 0 |

Artifacts expire 2026-12-15 UTC. System-wide raw ETL and dump files were not uploaded to the public repository (unrelated runner metadata); only receipt/statistics and their hashes remain. Thus no independent raw ETL replay or trace-loss verification. Neither probe used actual BoardSI target, exact request/response correlation, or measured trace ON/OFF effect. No claim that pipe events do not exist: zero text matches is insufficient. Synthetic read observation is not native completion. Thread counts are system-wide; no GUI scheduling causality.

Microsoft documents file I/O correlation via FileObject/FileIo_Name and IRP pointer/OperationEnd, but these relationships were not established for the synthetic or actual request: https://learn.microsoft.com/en-us/windows/win32/etw/fileio-readwrite ; https://learn.microsoft.com/en-us/windows/win32/etw/fileio-opend . Correct xperf command ordering: https://learn.microsoft.com/en-us/windows-hardware/test/wpt/xperf-actions .

## Acceptance

| ID | Result |
|---|---|
| Q01 | PASS on candidate branch; historical F034 ledger/checklist reconciled, not merged |
| Q02 | BLOCKED — kernel capture/decoder demonstrated; independent target Native Completion/GUI TID correlation NOT VERIFIED |
| Q03 | NOT_RUN — actual mixed-10K sequence 3 ON/OFF target trials not started because Q02 evidence path unqualified |
| Q04 | NOT_RUN — independent correlation and negative cases not implemented/executed |
| Q05 | NOT VERIFIED — no actual target attribution |
| Q06 | NOT_RUN — no PR, Codex or required full CI/merge |

Root cause and permanent remediation NOT VERIFIED; #46 / EB-02 OPEN. F013 gate 100 ms unchanged, M0 1500 ms separate. Physical SI NOT_RUN. No F036. No unbounded probe loop. Further work requires a verified, non-invasive request-specific completion correlation path (not just named-pipe existence or system-wide scheduling counts); no third-party driver installation or Qt/production IPC change authorized.

## Bounded continuation: regular-file positive control / structured event probe (2026-12-08 KST)

Source `ff8f60922cb21927eae46e74a4905ca4ebeddcb9`; [run 47965146077](https://github.com/july-rust/BoardSI/actions/runs/47965146077), job 147137053016, attempt 1. [Artifact 16125019335](https://github.com/july-rust/BoardSI/actions/runs/47965146077/artifacts/16125019335), expires 2026-12-15 01:45:12 UTC; ZIP SHA-256 `9a214e51a3d97b76afc84f4a18f6038c3f404e21da22990df2a29bb31679901d` (reported by artifact metadata). ETL 7733248 bytes, reported SHA-256 `2910023b3a833ceeca4be2b48757f28f274d23658c09c9db8c995d4115ecc590`; raw ETL not retained for independent replay. Administrator, trace start/stop, stats and dumper exit 0, synthetic pipe and regular file both exact 41 bytes. Added DISK_IO/DISK_IO_INIT and same-run regular-file control; structured reader Get-WinEvent succeeded. PID/TID 7976/4496, QPC 10 MHz. Pipe ticks read submit 34336092741, write begin 34336127340, flush return 34336153004, read observed 34336175430. File begin/end 34336262532/34336300625. Independent arithmetic from log: pipe write→observed 4.8090 ms, flush→observed 2.2426 ms; regular-file application operation 3.8093 ms. These are application observations, NOT native completion events or performance comparisons between unlike operations.

| Observation | Result |
|---|---:|
| Regular-file name text matches | 19 |
| Unique synthetic pipe name text matches | 0 |
| CSwitch text matches (system-wide) | 2202 |
| ReadyThread text matches (system-wide) | 1297 |
| Structured caller PID/TID records (bounded to 128) | 98 |
| Structured record decode errors in selected records | 0 |
| Structured caller records with regular-file name match | 0 |
| Structured caller records with pipe name match | 0 |

Regular-file text positive control demonstrates file-name visibility in this xperf dump, not IRP correlation. Structured PID/TID/name filter missed even the regular-file name, so it is not validated for name or IRP pairing; no conclusion that Named Pipe events are universally absent. No matched FileObject/IrpPtr/OperationEnd, trace loss proof, actual F013 identity or target GUI thread timeline. Windows ETW source docs: https://learn.microsoft.com/en-us/windows/win32/etw/fileio-readwrite and https://learn.microsoft.com/en-us/windows/win32/etw/fileio-opend . The fixed Qt 6.8.3 public QProcess readyRead callback is an observation of data availability, not a kernel completion boundary: https://doc.qt.io/qt-6.8/qprocess.html .

**Final continuation disposition: BLOCKED Q02, NOT COMPLETE.** Third probe completed SUCCESS for capture only (CAPTURED_UNCORRELATED). All three attempts preserved; no further identical capability probes, no F034 retries, no new PR, no production/required CI changes. Q01 candidate branch PASS, Q03/Q04/Q06 NOT_RUN, Q05 NOT VERIFIED. A proven target-correlated non-invasive completion event source (or explicit approved scope change to diagnostic Qt-internal observation with limitations) is required. Do not imply Qt callback equals kernel completion. Do not auto-start F036; #46/EB-02 OPEN; 100 ms F013 gate unchanged. No product qualification or root cause closure.

## Actual target continuation — final disposition (2026-12-08 KST)

**BLOCKED Q02/Q03/Q05; NOT COMPLETE.** Exact executed source `9589332fec52dcf6726dea2bb2331fe5452a3ee8`, [workflow 47966452362](https://github.com/july-rust/BoardSI/actions/runs/47966452362), job 147141382271, attempt 1, conclusion FAIL. Both pinned builds, both real F011 runs and both inherited receipt verifiers exited 0. [Artifact 16127586153](https://github.com/july-rust/BoardSI/actions/runs/47966452362/artifacts/16127586153), expires 2026-12-15 02:17:48 UTC, reported ZIP SHA-256 `617b693723629d173a0c934a22fb708fcf081211bb2a870c90ac03fb410cc946`. Actual executable SHA-256 `F39B6623E599A4BA3F860DEA03DE28F200F0583D534E85EF6E070E9532A37DCC`, worker `6E4251565C0AFF0AF665EE7114F99802339FB1F1D0D5C7617EEC5D0A8E8400DC`.

| Observation | Control | Diagnostic |
|---|---|---|
| Fixture SHA-256 | ce98a534213ef385f6002816bc65204665a2da384e9cfef59a006eac5d655808 | 253007586041f05aec8e93f9c2b5ad5f571da2b566f01018e48086318b08f8a1 |
| Request | 9a2057f4ebc24409ba4b024b407eff14 | 2be7a35a46774b8c89450033b51c83e6 |
| Response SHA-256 | 0f01e25b0adc8c019322173d2899af9c1625c5147fd4a14760ca3866c91a71fd | 183da747260752d80731a522712b06017472aa72517527822ed6062adef7b218 |
| GUI/worker PID | 748/2308 | 3544/3808 |
| GUI TID | NOT MEASURED | 6440 |
| QPC Hz | 10000000 | 10000000 |
| Worker receive/decode | 4261143775 / 4261143779 | 10102129663 / 10102129665 |
| Worker write begin/end/flush | 4261183966 / 4261184375 / 4261184379 | 10102169638 / 10102170122 / 10102170125 |
| GUI send/write return | 4261143018 / 4261143507 | 10102128965 / 10102129431 |
| GUI readyRead/first collect/complete/validate | 4262039159 / 4262039168 / 4262039359 / 4262047154 | 10103008833 / 10103008839 / 10103009036 / 10103016567 |
| Qt Dispatch/extra callback | N/A | 10103008726 / 10103008834 |
| Timer callbacks ms | 89,91,99,101,106,113 | 88,89,94,99,104,109 |
| Target/combined/warm gap ms | 89/89/9 | 88/88/8 |
| Worker decode→flush ms | 4.0600 | 4.0460 |
| Worker flush→readyRead ms | 85.4780 | 83.8708 |
| Send→complete ms | 89.6341 | 88.0071 |
| Worker flush→Qt dispatch ms | N/A | 83.8601 |
| Qt dispatch→readyRead µs | N/A | 10.7 |

Independent log recheck verified selected identity, source, per-arm fixture immutability, raw response digest equality across worker/GUI, run/attempt/job, 128 rows/24130 bytes, target sequence 3/net-members:0/offset 5000, worker duration differences, timer maxima and dispatch order. Existing F034 six negative tests passed for both arms in actual CI. New dispatch checks completed before the final fixture assertion according to executed control flow; no durable generated target-summary.json due to assertion. Historical workflow FAIL preserved. Same executable does not imply same fixture: each F011 invocation calls f011-seed separately; native writer calls write_board with uuid() based on time and process ID (see crates/boardsi-native/src/store.rs). Strict byte equality failed; no matched A/B, no overhead claim. This is not a product file-format defect. The report-persistence correction `4294c3b93a9f14743e361298acffbb3e7f1266ad` keeps strict rejection but saves individual observations even on mismatch; isolated local comparison/persistence block checks for matching, mismatching and missing evidence passed 3/3; full corrected script not rerun on native CI. A future matched test would need one generated fixture reused byte-for-byte in both arms, not relaxed digest checks.

Diagnostic trace reported 539557888 bytes, ETL SHA-256 `6A2CD6807CB7C7993A529633228267CEF8F203F99156CFD5A8014858C4CD2AEC`, CSwitch 62786 and ReadyThread 33593 system-wide text matches; zero matches for each of DrvMjFnCall/DrvMjFnRet/DrvComplReq/DrvComplReqRet. No independent loss proof or request-correlated kernel event; circular trace might have overwritten data. Raw full-system ETL not published. Qt dispatch is not native completion or event posting. In this one sub-threshold diagnostic trial the observed pre-dispatch interval dominates (83.8601 ms vs 10.7 µs after dispatch); no claim that the actual F034 >100 ms failure was reproduced or that its cause is known. Do not infer from two unmatched trials or aggregate event counts that ETW driver events are absent universally.

| ID | Final status |
|---|---|
| Q01 | PASS on candidate branch only |
| Q02 | BLOCKED — no independent native completion/scheduling correlation |
| Q03 | FAIL — two actual native trials individually PASS, same-fixture comparison FAIL |
| Q04 | PARTIAL — existing F034 negatives PASS and dispatch observation validated; native evidence negative suite NOT_RUN |
| Q05 | NOT VERIFIED / NOT REPRODUCED (>100 ms) |
| Q06 | NOT_RUN — no full required CI, Codex, PR or protected merge |

This section supersedes previous continuation status, not historical results. No further identical rerun: the native correlation gap remains and replaying the failed comparison cannot establish causality. Main stays `33568f50f05784fe76ac8556bc1e8f8e967abb34`. F034 MERGED/BLOCKED Q06 FAIL, original 108/105 ms failures retained; no gate or existing required workflow changes. F035 diagnostic candidate remains unmerged, #46/EB-02 OPEN, root cause and permanent remediation NOT VERIFIED, physical SI NOT_RUN; F036 not started.

## Shared fixture and target scheduling continuation — 2026-12-08 KST

Exact tested HEAD `9f93ef93484188eb4b1da0c84f549c48c2e5670a`, [run 47977611397](https://github.com/july-rust/BoardSI/actions/runs/47977611397), job 147178791694, attempt 1, FAIL. Both native builds, both full F011 trials, both inherited verifiers, and the matched fixture/dispatch verifier passed. [Artifact 16131842284](https://github.com/july-rust/BoardSI/actions/runs/47977611397/artifacts/16131842284), expires 2026-12-15 03:38:48 UTC; downloaded ZIP SHA-256 independently matched `de46e00ebbf22400e58828934d442d564bc2326968f9281037a36382b94ca768`. Shared fixture before/after and both trial digests equal `62395225aab12890b58b3348383194c909f38adc5f668eb604f31c389e214b4b`. Same executable SHA `1ED2751808706C351FCB64405A3A09BD4F6CF828B16185EA9DBBD818525AF5C6`; worker `4BC1A4E20FA2723694CC1D1D025ECE978BB5CB18D13A97D27FCB568EDA0E7D17`.

| Observation | Control | Diagnostic |
|---|---:|---:|
| Target/combined gap ms | 83 | 87 |
| Worker decode→flush ms | 3.9901 | 4.0384 |
| Worker flush→readyRead ms (recomputed from logged durations) | 79.2656 | 83.4795 |
| Send→complete ms | 83.3558 | 87.6316 |
| Qt dispatch→readyRead µs | N/A | 10.7 |

Both target requests below 100 ms; F034 failure NOT REPRODUCED. F034 six negatives per arm and new dispatch four negatives passed. One synthetic scheduling positive and four synthetic negatives passed, but actual scheduling verification failed. No overhead/causal claim from one pair.

Direct review of downloaded `target-scheduling.jsonl` and `tracestats.txt`: sequential/relogged mode 65537, 10 MHz QPC, trace header events/buffers lost 0/0, process status 0, no overflow, system-wide 4117906 switches/2193118 ready events, 25176 unsupported, 0 decode errors. ETL 232194048 bytes, reported SHA `4C88A0C13933CDA3DA87C3CD22DA29C3046FC3AF7274AF0E6A7F2E73C39D1CB7`. Target retained 613 rows: 611 ReadyThread v2, 1 thread start v3 and 1 thread end v3; **no target CSwitch rows**. PID/TID 6648/7108; start/end ticks 11180391253/16805284437, target send 12162214247, dispatch 12163090234, readyRead 12163090341. Header first/last QPC 11179959771/16809589897. The trace reported no loss, but the unsupported events and absent switches prevent a complete target timeline. Raw ETL not retained. Do not treat absence of retained CSwitch as actual absence of thread switches. The previous fixed version=2/payload=24 decoder is a candidate explanation, not a proven event-version diagnosis.

Correction candidate: `d3c94b303f02840d8704e9d9c56c5faeb0fbd8c9` decodes CSwitch named TDH fields for each in-window record, cross-checks IDs against raw prefix and target old state against raw byte, retains rejection on unidentified or inconsistent records; aggregate opcode/version/size counts without unrelated payloads. `9c8e91b500024cec34fb73a9620c1b67dc631952` retains failure location and header. [Native retest exact source](https://github.com/july-rust/BoardSI/commit/9c8f07537c39e616c2e0f9bda6868a1c67d071e3), [run 47986328214](https://github.com/july-rust/BoardSI/actions/runs/47986328214), IN_PROGRESS at recording, no result asserted. Only one additional corrected run triggered; no historical failure reruns or gate relaxation. Microsoft schema reference: https://learn.microsoft.com/en-us/windows/win32/etw/cswitch .

Current disposition: Q01 candidate PASS; Q02 BLOCKED (independent kernel completion missing); Q03 matched-fixture A/B subtest PASS, native scheduling trace qualification FAIL/pending corrected retest; Q04 PARTIAL (native completion-specific negatives NOT_RUN); Q05 NOT VERIFIED / >100 ms NOT REPRODUCED; Q06 NOT_RUN. Main unchanged `33568f50f05784fe76ac8556bc1e8f8e967abb34`, no PR/merge, no F036. #46/EB-02 remains OPEN. **F035 NOT COMPLETE**. This entry supersedes prior state for the additional matched trial only.

## Corrected native trace and independent retained-event replay — 2026-12-08 KST

**F035 BLOCKED / NOT COMPLETE.** [Run 47986328214](https://github.com/july-rust/BoardSI/actions/runs/47986328214), job 147207559044, attempt 1, exact source `9c8f07537c39e616c2e0f9bda6868a1c67d071e3`, both builds PASS, both inherited F013 gates FAIL (102/106 ms). Both full F011 receipt verifiers NOT_RUN because the inherited gate aborted before producing the full receipt. Target-level F034 verification and six negative cases per arm PASS; matched-fixture target receipt and four dispatch negatives PASS. [Artifact 16135161956](https://github.com/july-rust/BoardSI/actions/runs/47986328214/artifacts/16135161956), expires 2026-12-15 04:31:31 UTC. Downloaded ZIP independently SHA-256 verified `1f30433271fdbf841f0cf927f4f388e9fd404631765c5ce716ea4a6fe77db067`. Both arms and shared original before/after fixture SHA `9a70e21eee3a0f643915a98f1dadc9eb8bdcc0edb49866c810d5ee2835a11440`; same exe SHA `886BEF924E0DCDA40E822C53A6E15C8FAE0A83020A4B05107E316F6C790B9D51`, worker `9BE7965D8CC69EC32E6D96A9150A9D47A84CE9861A49D9E64BB86209533E7C9E`.

| Observation | Control | Diagnostic |
|---|---|---|
| Request ID | f622209181a741998187eae3005a972e | abeb517eddff4051945083015de71dda |
| GUI/worker PID | 644/5476 | 3856/6576 |
| GUI TID | N/A | 5108 |
| Response digest | 739c4c61bfc4aabf140922ac0762265e8d22b80208333a6c0df39ffbd4aec8e6 | 50be67c40bfdb74b7ee7714c2a6437a1497dde43c48e67f33d6b679687859c2b |
| QPC Hz | 10000000 | 10000000 |
| Send begin | 5863768019 | 7036761877 |
| Worker flush end | 5863816193 | 7036838214 |
| Qt dispatch | N/A | 7037825316 |
| GUI readyRead | 5864787739 | 7037825439 |
| GUI complete collect | 5864787988 | 7037825685 |
| Target/combined gap ms | 102/102 | 106/106 |
| Worker decode→flush ms | 4.7324 | 7.5266 |
| Flush→readyRead ms | 97.1546 | 98.7225 |
| Send→complete ms | 101.9969 | 106.3808 |
| Dispatch→readyRead µs | N/A | 12.3 |

Actual F034 >100 ms failure now REPRODUCED, not repaired. Native scheduler decoder correction confirmed: in-window schema counts opcode36 v4 length24 =18941; opcode50 v2 length8 =10985; system-wide switches 1553273, readies 882747, unsupported/decode errors 0/0, trace-header events/buffers lost 0/0, no overflow, sequential mode 65537, clock 1/QPC10MHz. ETL size 93716480, reported SHA `8E7CB514800CA6D972645D52609BE907409ADBCECCB54BD08256B500DF688875`. Retained target rows 3014: 1017 switch-in and 1017 switch-out v4, 978 ReadyThread v2, 1 start and 1 end v3. Thread start/end 5916637970/7082513863, PID/TID3856/5108. Original scheduling verifier correctly returned FAIL on line 33: three identical QPC pairs in the retained wider interval, all after the target dispatch and after the next switch-out. Original FAIL retained; no claim of full trace verification.

Independent **partial observation** replay, [script a0808760](https://github.com/july-rust/BoardSI/commit/a0808760a84e915ba9cca50ad94987cba42a8ecd), executed on downloaded exact ZIP in local Python. Checks hash, selected request/fixture/source/response identity, QPC frequency, trace header, PID/TID lifetime, bracketing switches, unique timestamps within target bracket, schema/flags, transitions and exact integer tick conservation. Bracket 7034601363..7037853420 contains 52 events (including boundary switches), no timestamp ties inside. Outside-bracket ties 3. Actual retained record mutations rejected 5/5 (trace loss, wrong PID, wrong frequency, missing switches, duplicate target timestamp). Original native verification is NOT upgraded; unknown switch-out state 3 is deliberately UNKNOWN, not guessed.

| Observed state (ms) | GUI send→dispatch | Worker flush→dispatch |
|---|---:|---:|
| SCHEDULED (between switch-in/out) | 106.0314 | 98.3977 |
| READY | 0.2080 | 0.2080 |
| WAITING | 0.0873 | 0.0873 |
| UNKNOWN | 0.0172 | 0.0172 |
| Total | 106.3439 | 98.7102 |

The observed scheduled intervals dominate (~99.68% of flush→dispatch); READY+WAITING account for 0.2953 ms in this retained target timeline. **Scheduled does not prove actual CPU instruction execution, especially on a hosted virtual runner; no sampled stack, ISR/DPC, hypervisor scheduling or Qt event-post timestamp is established.** Thus this does not prove GUI event-loop processing as root cause, nor does it establish independent native pipe completion. Full-system raw ETL is not retained; only filtered events and header are replayed. Q05 classification remains UNATTRIBUTED with partial scheduling evidence, not root-cause closure.

Final disposition: Q01 candidate PASS; Q02 BLOCKED (native completion/notification absent); Q03 FAIL (matched input PASS, inherited gates 102/106 FAIL); Q04 PARTIAL (target receipt and replay negatives PASS, native completion negatives NOT_RUN); Q05 PARTIAL OBSERVATION / FAILURE REPRODUCED / ROOT CAUSE NOT VERIFIED; Q06 NOT_RUN. No extra native rerun, no gate relaxation, no PR or merge. Main `33568f50f05784fe76ac8556bc1e8f8e967abb34`; F034 historical 108/105 ms failures retained. #46/EB-02 OPEN. F036 not started. Further investigation requires genuinely independent completion/posting and CPU execution evidence, not another identical run.

## Guest CPU accounting continuation — 2026-12-08 KST

Previous actual failure and retained scheduler partial replay remain unchanged (102/106 ms, 98.3977 ms scheduled of 98.7102 ms flush→dispatch). New evidence objective: compare guest-accounted GUI user/kernel CPU time and raw cycle deltas with the elapsed send→readyRead interval, without asserting physical instruction execution or pipe completion. API references: https://learn.microsoft.com/en-us/windows/win32/api/processthreadsapi/nf-processthreadsapi-getthreadtimes and https://learn.microsoft.com/en-us/windows/win32/api/realtimeapiset/nf-realtimeapiset-querythreadcycletime .

- `eb0218590f472075000b6f9795bad6dd6a620b66`: opt-in GetThreadTimes/QueryThreadCycleTime two samples with QPC brackets, TID, thread creation time, success flags and absolute counter strings. No exit-time use, no cycles-to-time conversion.
- `b7b95f4760960e06af0a4f9582439ff60f9493d8`: first sample before existing send_begin, second after readyRead/callback mark and before first_collect; separate receipt, no original marker relocation.
- `0966742008030a2a6f8b11b2b20c54ded7cc4920`: independent receipt identity/order/monotonic counters and five negative mutation checks; not yet executed on native data.
- [Exact candidate 7181ef9392276255c7e9797c4493514109fa7009](https://github.com/july-rust/BoardSI/commit/7181ef9392276255c7e9797c4493514109fa7009), [run 47995130151](https://github.com/july-rust/BoardSI/actions/runs/47995130151): one additional matched fixture control/diagnostic pair, new CPU probe enabled only in diagnostic. No results asserted before run completion. Existing F011 schedule and 100 ms gate unchanged.

Limitations: sample interval encloses send→readyRead, not exact flush→dispatch; API overhead is observed with brackets, guest accounting granularity/virtualization can affect results; no physical execution claim. No independent native kernel IPC completion, no Qt event-post marker, no sampled stack evidence. The previous strict native scheduler rejection is not relaxed. Q01 candidate PASS, Q02 BLOCKED, Q03 previous FAIL/new trial pending, Q04 PARTIAL, Q05 partial observation/root cause NOT VERIFIED, Q06 NOT_RUN. Main unchanged; #46/EB-02 OPEN; no PR/merge/F036. F035 NOT COMPLETE.
