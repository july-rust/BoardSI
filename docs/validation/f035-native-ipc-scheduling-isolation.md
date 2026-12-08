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
