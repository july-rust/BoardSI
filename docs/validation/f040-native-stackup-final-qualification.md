# F040 Integrated Native Stackup final qualification

**IMPLEMENTED SCOPE QUALIFIED (2026-12-10 KST); F004 binary unit-test runner closure is in PR #718.** Code Main commit: `3dc3eee30a546a085af459ae17361d3f4d854e33`. PR #717: 14/14 workflows, exact-head Codex no major findings, no unresolved inline review threads. Main push: 12/12 workflows PASS.

F038 and F039 are merged and qualified only in their implemented scopes; their original exhaustive command scopes remain PARTIAL. F038 receipt: https://github.com/july-rust/BoardSI/pull/715#issuecomment-7569276735. F039 receipt: https://github.com/july-rust/BoardSI/pull/716#issuecomment-7575692935. F040 code PR: https://github.com/july-rust/BoardSI/pull/717. F004 test-runner/diagnostic follow-up: https://github.com/july-rust/BoardSI/pull/718.

## Final evidence mapping

- **F040-01/02 — 4/6/8 copper-layer stacks:** `f040_multilayer_repeated_worker_roundtrip_with_rich_geometry` exercises 7/11/15 Canonical layers, material editing followed by repeated dielectric/copper thickness reflow and new-only Save As. It independently checks exact micrometre stackup values.
- **F040-03/05 — lossless native preservation:** populated traces, arcs, areas, padstacks, pads, vias, plated drills, outlines, pins and nets are compared through Canonical semantics, raw SQLite tables, BSIG payloads, property provenance, source identity and conversion history. Original and earlier Save As outputs are hash-checked unchanged.
- **F040-04 — boundaries and fail-closed behavior:** F038/F039 Worker tests cover overflow, missing/invalid upstream Z, confirmed-Z conflicts, source mutation and competing targets. F040 adds hardlink/symlink alias rejection, Windows symlink evidence and Gerber/Excellon source-only reflow rejection while preserving original bytes and required drill evidence. The high-precision dielectric Worker regression passed all four F004 OS targets. The 30-character decimal/31-character rejection, rational-overflow and upstream-Z unit test is present in `f038_reflow.rs`; the previous F004 workflow invoked only integration targets, so PR #718 adds an explicit `cargo +1.75.0 test -p boardsi-native-file --locked --bin boardsi-native-file --features f004-qualification` command to execute binary unit tests on the F004 matrix. That follow-up command must pass before its CI closure is considered complete.
- **F040-06 — Qt preview and Save As:** the real Main Qt harness checks exact previous total, thickness delta, ASSUMED property states, stale-preview invalidation, cancellation, new-only Save As, original source preservation and exact reopen. It includes a 1024×768 logical window/dialog containment check; this is not a physical display/DPI/multi-monitor qualification.
- **F040-07 — inspection and indexed membership:** after final reopen, the test compares Native inspection rows and Layer identity. A real F013 indexed session compares six stored Net member identities and detail rows against an independent SQLite oracle.
- **F040-08/09/10/11 — CI, review and merge:** PR #717 passed 14/14 workflows; exact-head Codex found no major issues; P2 review thread resolved; PR squash-merged. Exact Main commit `3dc3eee30a546a085af459ae17361d3f4d854e33` passed 12/12 push workflows. Main F004 Worker matrix passed four OS targets. Main Qt B_001 Stackup regression passed Windows x64, Windows ARM64 and macOS ARM64; Linux offscreen provisional job passed. Main numerical-core macOS retry also passed.
- **F040-12 — scope reconciliation:** implemented Stackup edit and qualification behavior is accepted. This does not close original F038/F039 exhaustive command gaps or claim general Stackup editing, physical stackup validation, physical SI, reference assignment, Solver readiness or formal U/T promotion.

## Main CI retry record

The first Main F004 Windows 2022 attempt failed in the pre-existing F039 staged-source-mutation assertion because the expected `BSI_SOURCE_CHANGED` text was absent. The targeted same-job rerun passed; the same test had passed in the prior F039 Main acceptance and in PR #717's four-OS F004 matrix. PR #718 improves the assertion to print actual stdout/stderr if it recurs. This initial failure is retained, not erased.

The first Main Numerical Core macOS ARM64 job was cancelled; the targeted retry completed successfully. Final Main push workflow result is 12/12 PASS.

## Qualification boundaries

No schema or solver change. No physical SI, U/T promotion, electrical reference assignment, actual hardware display/DPI or general Stackup-editor claim. F038/F039 original command scopes remain PARTIAL. Historical candidate failures remain recorded below and in their source PRs.

## Candidate failure history

- `56dfb01`: 8/14 PR workflows passed, 6 failed. F004/F003 logs identified Rust 1.75 rustfmt differences before execution of F040 tests. Qt runtime succeeded. Exact-head Codex P2 found high-precision dielectric summary subtraction could reject previously valid F038 edits. Correct actual rustfmt differences, fix test-only i128 constructor, reduce display-summary operands and explicitly distinguish missing/unavailable summary; add real Worker high-precision regression. New-head CI and review pending.

- `b1cee63`: 11/14 PR workflows passed. F004 four targets passed all new Worker tests (two F040 tests and high-precision F038 regression per target); Qt runtime four targets passed. Exact-head Codex no findings; previous P2 administrative thread pending. Three remaining workflows failed with E0599 because test-only BoardModel has no Clone implementation. Use independent fixture construction, not a production Clone change. Add targeted Gerber source-only rejection, F013 indexed session, compact logical Qt layout, and explicit symlink execution evidence. New-head CI pending.

