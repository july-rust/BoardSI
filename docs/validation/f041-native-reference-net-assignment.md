# F041 Native Reference Net assignment — candidate qualification ledger

**IMPLEMENTATION CANDIDATE — FINAL ACCEPTANCE RECORDED IN PR #719.** Baseline `3e6095c88f6a2c0a58b313989290948810e5219c`: F040 exact Main 12/12 workflows passed, including the macOS ARM64 retry. Historical cancellation remains recorded. F038/F039 original exhaustive scopes remain PARTIAL.

## Contract
- User selections are independent of imported NetRole. Full ObjectId plus document/revision; no name inference. Duplicate assignment retains original provenance; removal of a valid absent ID is a no-op.
- Existing SQLite v1 DDL is unchanged. Required extension `org.boardsi.user.reference-net-assignment` v1 is present only for a nonempty assignment set. Older readers reject the required extension rather than silently dropping it. Legacy files without the extension remain unassigned. The extension stores BREF0001 magic, little-endian u32 record count, ordered records (i64 SQLite object key, length-prefixed full source identity and Net object identity, document/revision UTF-8), then SHA-256 over preceding bytes. Reader cross-checks complete identity against the referenced object, verifies ordering, bounds and checksum. Checksum is corruption detection, not authentication. Limit: 4096 assignments, 4 MiB extension payload, 512 UTF-8 bytes per provenance field.
- Existing staged new-only publication and source digest revalidation are reused. Canonical roundtrip includes the assignment set. Existing Native edits preserve it; existing destination replacement cannot drop or replace an established assignment set. Required Gerber drill evidence handling remains unchanged; the F008 source-only subset has no Net inventory to assign. Unknown optional evidence remains read-only.
- Real Qt Native Inspector shows assignment state in indexed Net Search and a bounded reference-nets page. Select a current top-level row, open Assign/Remove Reference Net (Save As), enter provenance for assignment, choose a new file. Existing asynchronous QProcess and staged receipt publication are reused. Document/session/generation plus sticky selection revision protect modal authorization against stale and ABA selections; the Worker rechecks exact snapshot SHA and indexed reference.
- Every successful changed Qt save accepts a new Native document and retires the prior inspection context. No persisted physical solver result exists in this Native workflow to invalidate; no solver or return-path readiness is granted. Explicit Net selection is not evidence of copper or continuity.

## Candidate qualification
| Gate | Evidence to execute |
|---|---|
| T01–T05 | Model tests; real f041_reference Worker test; Qt duplicate-name search/list, assign/remove, repeated edits/no-op |
| T06–T07 | Exact ID/digest rejection, model foreign-ID rejection, forged SQLite object reference, modal ABA rejection |
| T08–T10 | SHA preservation, new-only save, source-free reopen, independent SQL/payload identity oracle, full Canonical comparator, existing thickness save and rich 4/6/8-copper-layer F036/F038/F039/F040 repeated edits preserving assignments |
| T11 | Real Qt F011 selftest extension, 1024x768 logical dialog containment, cancel/accept |
| T12 | Duplicate no-op and preserved provenance; old inspection context invalidated; physical analysis not implemented in Native |

## Observed qualification history

- `f917e503b94a63e8aa086260ab4f32ef9108ea8a`: 12/16 workflows passed; Qt F041 assign/remove, ABA and reopen PASS messages in all four target logs. Rustfmt failures and macOS fixture directory collision retained as historical failures. Codex found three P2 items (pre-copy payload limit, adversarial decoder tests, stackup preservation).
- `adb1d395ef09ccf0b41dbb3a4df1289484c65ef3`: addressed all three P2 items, fixed fixture collision, added 14 malformed/unsupported payload cases and independent extension equality on existing stackup sequence. Numerical Core native Windows x64, Windows ARM64 and macOS ARM64 passed Debug and Release: three reference model tests, three Worker integration tests and rich F040 preservation test per configuration. Qt workflow passed. Codex exact-head summary: zero findings, zero unresolved findings. Four workflows failed on two rustfmt hunks in the newly added tests; functional failures not observed in native jobs. See [Numerical logs](https://github.com/july-rust/BoardSI/actions/runs/48700829946), [format failure](https://github.com/july-rust/BoardSI/actions/runs/48700830096/job/149699699449), [Codex receipt](https://github.com/july-rust/BoardSI/pull/719#issuecomment-7608030325).
- Follow-up applies the exact two CI rustfmt hunks and reconciles documentation only. Final exact-head CI, independent review, protected merge and exact Main CI are still required; see [PR #719](https://github.com/july-rust/BoardSI/pull/719) for the authoritative final receipt. No physical SI, U/T promotion or release.
