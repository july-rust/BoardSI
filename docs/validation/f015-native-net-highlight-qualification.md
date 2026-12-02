# F_015 — Native .bsi Net Highlight, Artwork Fit & Fail-Closed Qualification

Status: **CANDIDATE / QUALIFICATION PENDING**. Baseline `d30916140f0d6da7eb4fb212aa688417dbff725b`, F014 final acceptance PR #686/#687.

## Contract and limits
- Use accepted Native snapshot, full canonical Net reference and the existing bounded membership pages. Worker verifies the requested Net reference against the same indexed model.
- Stage only exact full-reference matches to accepted Artwork. Commit the overlay after all membership pages are validated; no physical connectivity inference, no schema/BSIG change.
- Clear and supersede incomplete requests; retain normal picking. Fit uses finite visible Scene bounds; hidden layers remain hidden. NOT_RENDERED remains inspection-only.
- Existing display ceiling 10,000; structural ceiling unchanged. Existing F013/F014 gates unchanged.

| Gate | Evidence needed | Status |
|---|---|---|
| Q01 | Full membership, distinct identical-name Net, independent Oracle, malformed reference | Exact reference check, SQL distinct duplicate-name oracle and mismatched-parent negatives; NOT_RUN |
| Q02 | Actual Qt Highlight/Fit/Clear and exact member Oracle | Runtime test candidate, NOT_RUN |
| Q03 | Hidden/nonrendered and visibility | Runtime test candidate, NOT_RUN |
| Q04 | Latest request, Clear/Cancel, Close/Reopen, file/Worker failure | Clear/latest/cancel/timeout/crash/close-reopen candidate; NOT_RUN |
| Q05 | 128/1k/10k x30, P95 <=500 ms/max <=1000 ms/timer gap <=100 ms/<60000 bytes/RSS <=1 GiB, source-free SHA | Runtime and verifier candidate, NOT_RUN |
| Q06 | Existing regression, actual four OS, exact-head Codex, protected merge and exact main Push | PENDING |

No local Rust/Qt toolchain or network checkout in authoring environment. GitHub Actions and independent review are required. Candidate performance is not known; do not weaken gates. Second candidate adds duplicate-name/nonmember and multi-primitive actual Qt fixture, independent SQL membership oracle, committed-overlay paint timing, and real Highlight Worker fault/close tests. File replacement remains inherited F013 snapshot guard and requires F015-specific confirmation. Initial Codex identified two P2 findings (Fit target mismatch and early paint timing); both corrected, final-head review required. Initial Windows x64/ARM64 relocation builds failed on MSVC C4456 shadowed local `elapsed`; renamed without disabling warnings. All existing source-free and lifecycle regression remains mandatory. No product/SI/GPU claim.
