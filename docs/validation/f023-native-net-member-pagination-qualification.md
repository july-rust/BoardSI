# F_023 — Native Net Member Bidirectional Page Navigation

Candidate only. Baseline `c4ed8eae1c55dfb50dea9d7b65532e57edb9f399`. F022 [final acceptance](https://github.com/july-rust/BoardSI/pull/699#issuecomment-7433247866). #46 / EB-02 OPEN.

## Bounded contract
Previous/Next stored Net Members with actual published offset and total. Worker limits by bytes as well as 128 rows; retain at most 8192 visited offsets (no member row cache) for exact reverse traversal of visited pages. At a directly entered or evicted origin use max(0, offset-128); that is an offset window, not an assertion of identical page partition. No Rust/IPC/schema/importer/geometry/solver changes. Keep read-only Worker and F021/F022 context within the existing contract.

## Qualification ledger
- Q01–Q08: candidate tests for 0/1/127/128/129/255/256/257 and a 300-member byte-budget fixture, exact indexed rows and reverse offsets, direct nonaligned offset, empty end, malformed actual receipt injection, superseded request, cancellation, timeout, crash, hide, close/reopen and file replacement. New long-ID fixture is qualification-only; no production Rust changes. Actual execution and inspection pending. 100k structural only.
- Q09: actual four-target Qt and independent verifier, exact-head CI and Codex pending.
- Q10: F022 final receipt reconciled; protected squash, exact-main push and actual Qt pending. Final same-PR receipt, no recursive docs PR.

Preserve F021 initial Windows timer failure and #46/EB-02 OPEN. No physical SI or release claim.

## Historical candidates
- `b8ce9906`: F004 independent golden jobs failed `cargo fmt --all -- --check` (three qualification-only seed formatting hunks); golden oracle itself passed. Exact logged hunks applied, no threshold or golden change. [CI](https://github.com/july-rust/BoardSI/actions/runs/47489705893/job/145579387711).

- `964b4b18`: 12/14 PR workflows passed; Linux and macOS actual F023 verifier passed. Windows x64/ARM64 Qt and F7 relocation builds failed C4456/C2220 (three shadowed test locals, /W4 /WX); subsequent missing artifact errors are downstream. Rename targeted locals, no warning suppression. [Windows Qt log](https://github.com/july-rust/BoardSI/actions/runs/47489887081/job/145580648460). Retest all exact-head workflows.
