# F042 Native Signal Definition — candidate qualification

**TARGETED CODE CANDIDATE QUALIFIED; FINAL EXACT-HEAD PROTECTED INTEGRATION PENDING.** F041 accepted Main `d8b34b535bbab01c18f29ae4f0b19bae0f36d6c8`, [final receipt](https://github.com/july-rust/BoardSI/pull/719#issuecomment-7610749213). F038/F039 original exhaustive scope remains PARTIAL.

## Candidate contract

- A nonzero u64 definition ID is scoped to a Native document lineage, represented as canonical decimal text in JSON to avoid double rounding. A definition is either one explicit Net or an ordered P/N pair of distinct full ObjectIds. Imported NetRole is unchanged. Explicit add/edit/swap/remove, no automatic name inference. Duplicate IDs, duplicate Net participation, unknown/non-Net identity and Reference conflicts are rejected. The one-definition-per-Net restriction is a current UI/model policy, not a physical law.
- SQLite v1 DDL unchanged. Required extension `org.boardsi.user.signal-definition`, v1, present only for nonempty definitions. Payload: BSIGDEF1 magic, little-endian u32 count, ascending nonzero u64 definition IDs, one-byte type 1/2, each ordered Net represented by i64 object row key and a length-prefixed complete identity using F041 identity encoding, SHA-256 over preceding bytes. 4096 definitions and 4 MiB payload bounds. Known extension requires version 1 and required=1; unsupported required extension fails closed on older readers. Legacy absence means empty. Checksum is corruption detection, not authentication.
- Native canonical equality includes definitions. Existing-target replacement cannot discard an established definition set. Edits reuse guarded new-only staged Save As, source digest and actual Native validation; accepted new snapshots retire prior inspection context. Reference assignment checks both directions.
- Real Worker `save-signal-definition` request contains operation, decimal definition_id, and for add/edit type and exact current snapshot Net references. Swap/remove use explicit ID. `signal-definitions` inspection is bounded and uses existing persistent ObjectId positions. No port endpoints, physical contact, reference continuity, results or solver-readiness claim.
- Qt UI uses explicitly captured P and/or edit target from current published pages, then current selected Net for Single/N; direct selected definition supports swap/remove. Captures are scoped to document/session/generation; modal and Save As use sticky selection revision and exact selected row. Successful save clears captures. ID is explicitly entered for new definitions. Structural validity is not physical validation.

## Qualification gates and evidence scope

| Gate | Candidate test evidence |
| --- | --- |
| T01–T05 | Model unit tests and real f042_signal Worker edit/identity/invalid cases |
| T06 | Bidirectional model and real Worker reference conflict tests |
| T07–T09 | Existing compatibility suite, required extension, independent SQL identity/P/N oracle, malformed payload tests and repeated source-free edit/reopen |
| T10 | Rich F040 4/6/8-layer repeated Stackup edits retaining signal/reference extension; reverse signal swap retaining canonical and geometry evidence |
| T11–T12 | Actual Qt F011 harness: current rows, capture, dialog cancellation/ABA, Single to Differential edit, P/N swap, duplicate rejection, reopen and remove |
| T13 | New-only Worker save and source digest guard; existing file preservation tests |

Final acceptance requires exact-head CI and independent review, protected merge and actual Main push validation. No new release or physical SI claim. F042 uses existing guarded publication and persistent session lifecycle; independent old F041 executable replay and F042-specific fault injection at every inherited I/O race boundary are not separately demonstrated by the targeted tests. Do not interpret the implemented-scope evidence as exhaustive physical or lifecycle qualification.

## Observed first candidate results

- Exact HEAD `9ff3a1ec3c320407a0f63e51ce2ecfb5f1b9e14e`: 10/16 workflows PASS; actual Qt F042 PASS on Windows x64/ARM64, macOS ARM64 and Linux offscreen ([Qt runtime](https://github.com/july-rust/BoardSI/actions/runs/48721584420)). All three model tests and two of three Worker integration tests passed in the observed Debug runs on all four targets. Third Worker test failed because the test changed the nonzero definition ID 1 into another valid nonzero ID 254 and recomputed SHA-256, then incorrectly expected rejection. Historical failures retained. Rustfmt diffs separately caused formatting failures. [Numerical core](https://github.com/july-rust/BoardSI/actions/runs/48721584444); [Codex exact-head review](https://github.com/july-rust/BoardSI/pull/720#issuecomment-7611151458) reported zero findings.
- Follow-up applies the logged rustfmt changes and replaces the ambiguous mutation with explicit zero-ID rejection, unsigned checksum damage, malformed lengths/count/type, forged row identity, truncated/trailing data, over-budget and unsupported flag/version checks; adds a positive valid re-signed ID case. No validation rule weakened. Actual CI and independent review of the new exact HEAD are required.

## Second candidate evidence and final integration

- Exact code HEAD `6856536dd478bb035b277c5fd8974e3779f7346c`: [Numerical core](https://github.com/july-rust/BoardSI/actions/runs/48726241603) 5/5, [F004 Compatibility](https://github.com/july-rust/BoardSI/actions/runs/48726241544) 5/5, [Qt runtime](https://github.com/july-rust/BoardSI/actions/runs/48726241622) 5/5. Actual logs confirm all three F042 integration tests and F040 rich Stackup preservation on four targets; native Debug and Release repeat all three F042 model tests, three Worker tests and F040 preservation on Windows x64, Windows ARM64, macOS ARM64. Actual Qt F042 PASS on all four targets (Linux offscreen provisional). Exact-head [Codex](https://github.com/july-rust/BoardSI/pull/720#issuecomment-7611866292) zero findings. Overall 15/16: [M0 F6 restricted Qt](https://github.com/july-rust/BoardSI/actions/runs/48726241617/job/149784358510) failed before building because rustup Clippy installation conflicted with `bin/cargo-clippy`; missing downstream evidence was consequential. No waiver. Final documentation-only follow-up reconciles README, checklist and validation index together; final full PR HEAD and Main receipts must be recorded in PR #720. No change to product source or tests in this follow-up.
