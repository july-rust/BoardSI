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

Source mutation/race, extension-specific evidence and full rejection matrix must be explicitly verified before final acceptance. No physical SI/U/T promotion; no Z reflow; F013 #46 / EB-02 unchanged.
