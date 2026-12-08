# F037 Native dielectric layer thickness edit qualification

Base: F036 protected Main `5270da70b70ae59f408f51dceef61a51d969376c`.

Candidate only. Exact decimal millimetres (ASCII, maximum 30 characters, no exponent), checked i128 rational metres; selected existing dielectric, Missing or Assumed thickness only, no downstream stored Z, no change to z_m or geometry. Qt requires a complete accepted Layers page to establish downstream safety; Worker independently checks the complete model. F036 guarded new-only publication and known required evidence retained; unknown extensions remain fail-closed.

| Gate | Status |
|---|---|
| Worker and independent SQLite tests | NOT_RUN |
| Actual Main Qt dialog and reopen on four targets | NOT_RUN |
| Shared publication safety and F036 regression | NOT_RUN |
| Exact-head required CI and independent Codex | PENDING |
| Protected squash and exact-main push | PENDING |

Source mutation and target race are tested using the existing feature-gated F003 pre-publication pause, executed by the existing F004 four-target workflow; alias, Unix symlink and unknown optional/required extension cases are tested. The known F008 required drill extension is limited by its existing contract to exactly one Copper layer with no Material; a successful F037 dielectric edit on that extension is inapplicable. The real F008 fixture must reject the edit and retain the original SHA and drill evidence. No extension support expansion. All new test results remain NOT_RUN until exact-head CI. No physical SI/U/T promotion; no Z reflow; F013 #46 / EB-02 unchanged.

## Candidate d738d4c0cc3f401ab7ab2bf6ca46a8ef64ecfb54

PR workflows 10/14 SUCCESS, 4 FAIL: Numerical core, F003 resilience, F003 Rust, F004 compatibility all stopped at Rust 1.75 rustfmt (not a functional rejection). Exact-head Qt runtime passed all four platforms ([run 48166121275](https://github.com/july-rust/BoardSI/actions/runs/48166121275)); [independent Codex review](https://github.com/july-rust/BoardSI/pull/714#issuecomment-7531847088) completed with no findings and zero threads. Preserve failures. Apply exact formatting hunks emitted by CI, then requalify the new HEAD without relaxing gates.
