# F_023 — Native Net Member Bidirectional Page Navigation

Candidate only. Baseline `c4ed8eae1c55dfb50dea9d7b65532e57edb9f399`. F022 [final acceptance](https://github.com/july-rust/BoardSI/pull/699#issuecomment-7433247866). #46 / EB-02 OPEN.

## Bounded contract
Previous/Next stored Net Members with actual published offset and total. Worker limits by bytes as well as 128 rows; retain at most 8192 visited offsets (no member row cache) for exact reverse traversal of visited pages. At a directly entered or evicted origin use max(0, offset-128); that is an offset window, not an assertion of identical page partition. No Rust/IPC/schema/importer/geometry/solver changes. Keep read-only Worker and F021/F022 context within the existing contract.

## Qualification ledger
- Q01–Q08: candidate implementation and actual fixture tests; full boundary, negative and lifecycle coverage still pending inspection. 100k structural only.
- Q09: actual four-target Qt and independent verifier, exact-head CI and Codex pending.
- Q10: F022 final receipt reconciled; protected squash, exact-main push and actual Qt pending. Final same-PR receipt, no recursive docs PR.

Preserve F021 initial Windows timer failure and #46/EB-02 OPEN. No physical SI or release claim.
