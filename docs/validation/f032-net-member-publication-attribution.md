# F_032 — F013 Net Member Page Publication Latency Attribution

Baseline: `567a5be70e4217f7ed9be9f3e6c07f5b1a6fa8a6`; [F031 final acceptance](https://github.com/july-rust/BoardSI/pull/708#issuecomment-7469901466).

One existing mixed-10K pre-warm ask (sequence 3, net-members:0 offset 5000). Test-only request-local bounded GUI clock trace; QElapsedTimer copy shares the ask epoch. Record request setup, send/write, collect chunks, parse, receipt validation, preparation, each publication slice and final publication, plus unchanged 5 ms precise timer callback timestamps. The zero origin participates in the original gap; unobserved tail is not a callback gap. Existing F031 schedule, same PID, exact page oracle, SHA-256 and 100 ms gate unchanged. Worker execution NOT MEASURED; send to first collect is a GUI-observed wait, not isolated IPC or Worker CPU time. Millisecond quantization, instrumentation overhead and unmeasured gaps preclude causal conclusions. Existing inner publication timing retained. No production, Rust, schema, IPC, CI budget or threshold changes.

Independent verifier enforces chronological complete span sequence, actual matching request/response identities, source and file SHA, PID, slice count and raw maximum recomputation. Reports non-overlapping peak intersection and unattributed remainder; eight mutations cover five negative categories (request, time, missing evidence, gap, provenance). No artificial sleeps or extra requests. All measurements pending actual native execution.

| ID | Requirement | Status |
|---|---|---|
| Q01 | Baseline and existing measurement paths | candidate |
| Q02 | Actual target instrumentation | candidate |
| Q03 | Independent verifier and negatives | pending runtime |
| Q04 | Four native Qt receipts | pending |
| Q05 | Regression and final Codex | pending |
| Q06 | Protected merge, exact-main acceptance | pending |

F031 reconciliation included. Prior F005 failure preserved; root cause and remediation NOT VERIFIED. #46/EB-02 OPEN; Linux offscreen provisional; physical SI NOT_RUN. No F033. Same-PR final receipt authoritative; no recursive docs-only PR.
