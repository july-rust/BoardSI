# F_036 — Native dielectric material edit and safe Save As

Status: **candidate / NOT_RUN**. Baseline [F035 protected main 5bd423f5](https://github.com/july-rust/BoardSI/commit/5bd423f5a03c1d76c31c4fe063550d9717169299), exact main Push 12/12 SUCCESS, PR #712 14/14 workflows and 55/55 checks, independent exact-head Codex zero findings. This qualifies only the owner-approved F013 provisional 200 ms gate; #46/EB-02 remain OPEN.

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
