# F_028 — Native Cancelled Net Highlight Compact Receipt Validation

Candidate only; all actual qualification NOT RUN until inspected. Baseline `64359ae8a130e08dea0b8351e7ef8aa8ea7f5801`. [F027 final acceptance](https://github.com/july-rust/BoardSI/pull/704#issuecomment-7451435409) authoritative; checklist reconciled. #46/EB-02 OPEN.

Source-confirmed: accepted=false skipped compact validation; clearNetHighlight reset the preceding total. Baseline runtime NOT_RUN (no local Qt/Worker). Validate compact frames before discarding, preserve preceding total/order until drain or invalidation. Valid cleared/superseded Highlight reuses Worker; invalid frame invalidates the session and drops pending requests. Existing Inspector Cancel hard-stop unchanged. No Rust, IPC, schema, thresholds, job budget or protection changes.

| Gate | Evidence required |
|---|---|
| Q01 | Actual Clear Highlight during in-flight reply; one frame, zero commit, zero Artwork counts, same Worker |
| Q02 | Actual latest explicit Highlight; two frames, one commit, exact duplicate-name reference |
| Q03 | Actual cancelled malformed tuple with pending replacement and grouped offset faults; fail-closed |
| Q04 | Actual 10k multibatch staging then cancel; internally consistent changed total and cross-batch order fault independently rejected |
| Q05 | F015–F027 inherited regression, actual Artwork counts and unchanged source digest |
| Q06 | Independent receipt verifier, exact-head CI/Codex, four actual Qt targets, SHA-guarded protected squash and exact-main push receipts |

Test-only fault injection modifies real Worker receipts after cancellation, without altering the common identity envelope. Large negative cases after inherited performance samples. Linux offscreen provisional; physical SI NOT_RUN. Preserve first failures, no PASS by compilation or queued CI. Same-PR final receipt authoritative; no recursive documentation-only PR.

## Initial CI failure retained — 2026-12-06 KST

Candidate `36dd425837f13efca960a2df5440924d26565baa`: 11/14 workflows SUCCESS; M0 F6, F7 and Qt runtime failed due to test compilation warnings treated as errors. [Windows x64](https://github.com/july-rust/BoardSI/actions/runs/47608583846/job/145952995806): MSVC C4456 local summary shadows earlier declaration, C2220. [Linux x64](https://github.com/july-rust/BoardSI/actions/runs/47608583846/job/145952995848): GCC -Werror=misleading-indentation in hash helper. [macOS ARM64](https://github.com/july-rust/BoardSI/actions/runs/47608583846/job/145952995844): actual F028 receipt and independent verifier PASS for initial HEAD only. Rename test-local variable and split return statement, no test/gate/threshold relaxation. Revalidate final exact HEAD, including Codex and all actual targets. Initial [Codex receipt](https://github.com/july-rust/BoardSI/pull/705#issuecomment-7451584908) zero findings, superseded by new HEAD.
