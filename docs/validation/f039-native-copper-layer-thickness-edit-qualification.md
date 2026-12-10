# F039 Native Copper Layer thickness reflow

**Implementation candidate, not yet qualified.** Base Main deb8bda59f9b38881abc6da52a3cffec30ba0212.

Reuse F038 exact Rational engine with distinct Copper-only Worker operations and shared Qt dialog. Only Missing/Assumed copper thickness; Confirmed source immutable. Preserve dielectric thickness, XY geometry, IDs, layer references and drill evidence. Canonical Trace/Arc/Pad/CopperArea geometry is XY; Drill/Via uses layer IDs, not stored independent Z/thickness. No solver geometry or physical SI claim.

Oracle: L1 35, D1 100, L2 18→35, D2 200, L3 35 µm; Z 0, 35, 135, 153→170, 353→370 µm. Total 388→405 µm; delta 17 µm. Missing old thickness yields null old total/delta.

Candidate tests: independent SQLite numeric oracle, canonical equality, decrease/Missing/Confirmed exact match, rejection, staged races, Qt actual dialog/cancel/stale-preview/Save As/reopen. Existing F004 and F011 paths extended. All results PENDING until CI. Review original command for remaining coverage gaps before final acceptance. F038 original-scope gaps retained in its ledger.

Required PR CI, exact-head Codex, protected merge, exact Main CI and actual Worker/Qt evidence PENDING. Do not declare 100% COMPLETE.

## Candidate failure history

- e8656a2: 10/14 PR workflows, actual Qt 4/4, Codex zero; four rustfmt failures.
- 1e8742b: 11/14 PR workflows, Codex zero, Qt 4/4. F004 12/16 F039 tests passed; the staged source mutation fixture changed thickness without adjusting Z and was rejected by Canonical validation before reaching the intended race assertion. Numerical core rejected the complex return type; M0 F7 macOS relocation job cancelled (log unavailable). Fix the fixture by changing provenance only, preserving exact contiguous geometry; retain source SHA rejection and competing target assertions. Introduce a named result type without changing behavior. All final-head results pending.

## Final exact-Main acceptance (2026-12-10 KST)

[Final receipt](https://github.com/july-rust/BoardSI/pull/716#issuecomment-7575692935) supersedes candidate language above. Main 1144746bd5cc2f31d11f87a318251f9c89d4e951; PR 14/14, Main 12/12, Worker 16/16, Qt 4/4, exact-head Codex no findings. **Implemented scope qualified; original exhaustive scope PARTIAL.** Gaps documented in receipt are tracked in [F040](f040-native-stackup-final-qualification.md). Historical candidate failures retained.


## F040 Main regression observation (2026-12-10 KST)

On Main commit `3dc3eee30a546a085af459ae17361d3f4d854e33`, the first F004 Windows 2022 attempt failed in `f039_staged_source_mutation_and_target_race_are_rejected` because the expected `BSI_SOURCE_CHANGED` text was absent. The same job was rerun and passed; the test also passed in the prior F039 Main acceptance and the four-OS F040 PR matrix. This first-attempt failure is retained as a non-reproduced CI observation, not silently discarded. [PR #718](https://github.com/july-rust/BoardSI/pull/718) improves the assertion to include actual Worker stdout/stderr if it recurs. No production behavior change.
