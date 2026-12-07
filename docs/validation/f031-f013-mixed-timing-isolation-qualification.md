# F_031 — F013 mixed 10K event-loop timing isolation

Base: `6a1f23b7a4826efb2214800b85195c3b0f4ba0b2`. F030 final acceptance: [PR #707](https://github.com/july-rust/BoardSI/pull/707#issuecomment-7466665406).

## Scope

Test-only measurement attribution of the existing mixed 10K `ask()` timer gaps. Retain exactly nine pre-warm asks (including mandatory offset 5000) and 100 warm requests, 5 ms precise timer, original combined maximum and 100 ms gate. This does not measure time outside the existing polling windows and does not establish callback/OS causation. No production, Rust, schema, IPC, CI budget or gate changes.

Historical F030 Windows x64 maximum gap: [PR first 110 ms](https://github.com/july-rust/BoardSI/actions/runs/47637836357/job/146045073366), PR retry 65 ms, [main first 103 ms](https://github.com/july-rust/BoardSI/actions/runs/47642776228/job/146060756506), [main retry 99 ms](https://github.com/july-rust/BoardSI/actions/runs/47642776228/job/146253085846). These are not F031 reruns. Root cause NOT_VERIFIED.

Each request records phase, sequence, category, parent/offset, local maximum, elapsed time and actual PID. Bounded 256 records; no logging during the timer. Earliest maximum wins ties. Logs emitted before the inherited performance gate; passing receipt includes source SHA, exact oracle linkage, same PID and before/after SHA-256. Python recomputes both phase maxima and combined maximum from observations, checks warm order and elapsed times, and rejects six mutated copies (wrong combined, missing field, negative gap, coherent over-limit gap, wrong peak, missing mandatory via request with repaired sequences and maxima). The first candidate accepted eight pre-warm requests; Codex P2 identified this incomplete-schedule acceptance, corrected before merge.

## Acceptance (candidate)

| ID | Requirement | Status |
|---|---|---|
| Q01 | Exact phase and combined maxima | PENDING actual runtime |
| Q02 | Request attribution and pre-gate diagnostics | PENDING actual runtime |
| Q03 | Unchanged gate and independent positive/negative verifier | PENDING actual runtime |
| Q04 | Four actual Qt receipts, Windows x64 focus, inherited regression | PENDING |
| Q05 | Exact-head required CI and Codex | PENDING |
| Q06 | Protected squash, exact-main receipts, same-PR final acceptance | PENDING |

F030 checklist reconciled. Baseline runtime NOT_RUN; root cause/permanent remediation NOT_VERIFIED; physical SI NOT_RUN; Linux provisional; #46/EB-02 OPEN. Final authoritative receipt belongs on the same PR; no recursive docs-only PR.

## Final acceptance (reconciled in F032)

[PR #708 final receipt](https://github.com/july-rust/BoardSI/pull/708#issuecomment-7469901466): Q01–Q06 PASS, final head `3d64cef8091d2f4222a3d5341e3d7892bdd12e04`, 14/14 PR workflows, main `567a5be70e4217f7ed9be9f3e6c07f5b1a6fa8a6` 12/12 push workflows, 4/4 actual Qt receipts, Codex zero final findings. Main pre-warm/warm: Windows x64 92/10, ARM64 86/8, macOS ARM64 57/14, Linux offscreen 80/8 ms. All 12 observed peaks at pre-warm request 3, parent 0, offset 5000. Initial F005 main Windows staging-marker failure preserved; one exact-SHA retry PASS, cause NOT_VERIFIED. #46/EB-02 OPEN, physical SI NOT_RUN. F031 100% COMPLETE (diagnostic scope).
