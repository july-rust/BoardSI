# F_015 — Native .bsi Net Highlight, Artwork Fit & Fail-Closed Qualification

Status: **CANDIDATE / QUALIFICATION PENDING**. Baseline `d30916140f0d6da7eb4fb212aa688417dbff725b`, F014 final acceptance PR #686/#687.

## Contract and limits
- Use accepted Native snapshot, full canonical Net reference and the existing bounded membership pages. Worker verifies the requested Net reference against the same indexed model.
- Stage only exact full-reference matches to accepted Artwork. Commit the overlay after all membership pages are validated; no physical connectivity inference, no schema/BSIG change.
- Clear and supersede incomplete requests; retain normal picking. Fit uses finite visible Scene bounds; hidden layers remain hidden. NOT_RENDERED remains inspection-only.
- Existing display ceiling 10,000; structural ceiling unchanged. Existing F013/F014 gates unchanged.

| Gate | Evidence needed | Status |
|---|---|---|
| Q01 | Full membership, distinct identical-name Net, independent Oracle, malformed reference | Candidate exact reference check; tests incomplete |
| Q02 | Actual Qt Highlight/Fit/Clear and exact member Oracle | Runtime test candidate, NOT_RUN |
| Q03 | Hidden/nonrendered and visibility | Runtime test candidate, NOT_RUN |
| Q04 | Latest request, Clear/Cancel, Close/Reopen, file/Worker failure | Clear-in-flight candidate; remaining F015-specific lifecycle tests required |
| Q05 | 128/1k/10k x30, P95 <=500 ms/max <=1000 ms/timer gap <=100 ms/<60000 bytes/RSS <=1 GiB, source-free SHA | Runtime and verifier candidate, NOT_RUN |
| Q06 | Existing regression, actual four OS, exact-head Codex, protected merge and exact main Push | PENDING |

No local Rust/Qt toolchain or network checkout in authoring environment. GitHub Actions and independent review are required. Candidate performance is not known; do not weaken gates. Further tests must distinguish duplicate names and nonmember objects, verify actual final paint and full identity, and exercise F015-specific cancellation/close/file replacement/fault. All existing source-free and lifecycle regression remains mandatory. No product/SI/GPU claim.
