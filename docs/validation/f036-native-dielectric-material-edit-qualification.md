# F_036 — Native dielectric material edit and safe Save As

Status: **100% COMPLETE (defined scope; final acceptance receipt below)**. Baseline [F035 protected main 5bd423f5](https://github.com/july-rust/BoardSI/commit/5bd423f5a03c1d76c31c4fe063550d9717169299), exact main Push 12/12 SUCCESS, PR #712 14/14 workflows and 55/55 checks, independent exact-head Codex zero findings. This qualifies only the owner-approved F013 provisional 200 ms gate; #46/EB-02 remain OPEN.

Select a top-level Materials row in the Native Inspector, then Edit selected dielectric Material / Save As. Existing single-layer dielectric only; Missing/Assumed Dk and Df, explicit document and revision, ASSUMED only. No source CAD access, no original overwrite, no schema change. Existing destination is rejected even if created concurrently: atomic hard-link publication of the fully validated staged file in the same directory, unsupported filesystem fails closed. Known required drill extension is carried through; unknown optional/required data remain rejected by existing Reader. Existing Native save paths unchanged. No SI or reference/return-path claims.

## Qualification (candidate, no results yet)

| Gate | Planned evidence | Verdict |
|---|---|---|
| T01–T03 | Real Worker fixture; Missing and Assumed edits, exact identity | NOT_RUN |
| T04–T06 | Invalid values/source, confirmed/shared, stale SHA and dialog cancel | NOT_RUN |
| T07–T10 | New-only target, independent SQLite bits, source integrity, exact canonical comparisons | NOT_RUN |
| Qt | Main Qt Inspector selected Material, edit/cancel and Save As/reopen on 4 OS | NOT_RUN |
| Integration | Required PR checks, independent exact-head Codex, protected squash and exact-main Push | NOT_RUN |

No formal product U/T, physics, actual GPU, broader CAD, or root-cause promotion. Record final receipts on the implementation PR; no recursive documentation PR.

## First candidate historical evidence (7b96a329)

[Initial PR](https://github.com/july-rust/BoardSI/pull/713): 9/14 workflows SUCCESS, 5 FAIL. Rust format checks failed on two rustfmt changes; three native Rust debug/release jobs passed, each logging F036 worker test success twice. [Qt runtime 48036423745](https://github.com/july-rust/BoardSI/actions/runs/48036423745) logged F036 selection/cancel/save/reopen PASS on all four environments but failed the inherited F011 suite after the new test left the shared Inspector state changed. The follow-up isolates the new test in a separate window after existing measurements and drives the actual accepted editor dialog with a qualification-only destination injection; exact receipt required. No historic FAIL relabeling and no threshold changes. Final candidate CI and Codex pending.

## Second candidate historical evidence (3eca2900)

12/14 workflows SUCCESS; Windows x64/ARM64 Qt and relocation builds FAIL due to MSVC C4456 (eight shadowed local declarations; C2220 under /WX). All Rust and non-Qt gates SUCCESS, Linux offscreen and macOS ARM64 full Qt suite and independent F036 receipt SUCCESS ([Qt runtime 48040135053](https://github.com/july-rust/BoardSI/actions/runs/48040135053)). Independent Codex exact-head review zero findings. Extract the already passing isolated F036 block into a standalone test helper to eliminate all shadow declarations without changing test assertions, production code, flags or acceptance limits. Fresh full CI and independent exact-head review required. Preserve both historical failures.


## Final F036 acceptance reconciliation

[PR #713 final acceptance receipt](https://github.com/july-rust/BoardSI/pull/713#issuecomment-7516995746): reviewed HEAD `a6678eeb3c28cee9b7b53a4d4d6172c2ea38098e`; required workflows 14/14, Codex zero findings, zero unresolved threads, protected verified squash `5270da70b70ae59f408f51dceef61a51d969376c`, exact Main push 12/12, native Qt and Rust four targets PASS. COMPLETE in F036 scope only. Historical candidate failures remain unchanged.
