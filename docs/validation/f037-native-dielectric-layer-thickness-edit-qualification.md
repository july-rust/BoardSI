# F037 Native dielectric layer thickness edit qualification

**Final status: 100% COMPLETE (defined scope).** PR #714 is CLOSED/MERGED. Exact reviewed PR HEAD `c9ce2191d778ef89157dd3423150823e7b4b4b88`: 14/14 required PR workflows PASS, independent Codex completed with zero findings and zero unresolved threads. Verified protected Main `394bdb81419ab9037a2d1dc939adb4e3e6875280`; exact-Main Push checks 12/12 SUCCESS. Post-merge F004 Worker/SQLite tests passed on Linux x64, Windows x64, Windows ARM64 and macOS ARM64 (16/16); actual Main Qt F037 dialog/cancel/accept/new-only Save As/reopen passed on all four targets. Linux Qt is offscreen/provisional, not a physical display test. See [final acceptance receipt](https://github.com/july-rust/BoardSI/pull/714#issuecomment-7536238328).

Base: F036 protected Main `5270da70b70ae59f408f51dceef61a51d969376c`.

Completed limited feature. Exact decimal millimetres (ASCII, maximum 30 characters, no exponent), checked i128 rational metres; selected existing dielectric, Missing or Assumed thickness only, no downstream stored Z reflow, no change to z_m or geometry. F_038 is the separately qualified follow-up for constrained downstream Z reconstruction. Qt requires a complete accepted Layers page to establish downstream safety; Worker independently checks the complete model. F036 guarded new-only publication and known required evidence retained; unknown extensions remain fail-closed.

| Gate | Status |
|---|---|
| Worker and independent SQLite tests | PASS — four targets, 16/16 |
| Actual Main Qt dialog and reopen on four targets | PASS — 4/4 |
| Shared publication safety and F036 regression | PASS — F004 four-target workflow |
| Exact-head required CI and independent Codex | PASS — 14/14, Codex zero findings/threads |
| Protected squash and exact-main push | PASS — Main `394bdb81`, 12/12 |

Source mutation and target race are tested using the existing feature-gated F003 pre-publication pause, executed by the existing F004 four-target workflow; alias, Unix symlink and unknown optional/required extension cases are tested. The known F008 required drill extension is limited by its existing contract to exactly one Copper layer with no Material; a successful F037 dielectric edit on that extension is inapplicable. The real F008 fixture must reject the edit and retain the original SHA and drill evidence. No extension support expansion. All F037 results are complete as recorded in the final acceptance receipt. No physical SI/U/T promotion; no Z reflow; F013 #46 / EB-02 unchanged.

## Candidate d738d4c0cc3f401ab7ab2bf6ca46a8ef64ecfb54

PR workflows 10/14 SUCCESS, 4 FAIL: Numerical core, F003 resilience, F003 Rust, F004 compatibility all stopped at Rust 1.75 rustfmt (not a functional rejection). Exact-head Qt runtime passed all four platforms ([run 48166121275](https://github.com/july-rust/BoardSI/actions/runs/48166121275)); [independent Codex review](https://github.com/july-rust/BoardSI/pull/714#issuecomment-7531847088) completed with no findings and zero threads. Preserve failures. Apply exact formatting hunks emitted by CI, then requalify the new HEAD without relaxing gates.
