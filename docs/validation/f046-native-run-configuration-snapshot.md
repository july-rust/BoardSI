# F_046 Native .bsi Run Configuration Snapshot Core

**Scope:** one immutable, deterministic Rust Core identity for a selected run configuration.  
**Repository:** july-rust/BoardSI  
**Baseline:** Main commit `b86c55d218b497450492d021ce6b9db29d5e00f6`  
**Issue:** [#729](https://github.com/july-rust/BoardSI/issues/729)  
**Final implementation, review, merge and CI receipt:** maintained in Issue #729.

## 1. Objective and boundary

Bind the exact Native .bsi document identity, one selected F043 Port Configuration, its F042 Signal Definition, and the exact F045 FrequencyGridSnapshot into one immutable-by-interface RunConfigurationSnapshot.

This is a configuration identity boundary only. It is not a full Canonical BoardModel geometry snapshot, a solver-ready run, or physical SI validation.

## 2. Source-model facts and caller contract

- F043 PortConfiguration contains both `document` and `revision`; both are retained and bound.
- F042 SignalDefinition has an ID and Single/Differential net mapping, but no revision field. The snapshot does not invent one; it binds the selected definition's canonical semantic digest.
- The Native-file caller supplies the SHA-256 computed from the exact saved .bsi bytes that produced the in-memory BoardModel. The import Core cannot independently prove this byte-to-model relationship. This is an explicit caller precondition, not an authentication claim.
- The existing F045 FrequencyGridSnapshot is reused; no duplicate grid format or Native persistence extension is introduced.

## 3. Capture contract

Capture validates, in order:

1. Existing ReferenceAssignments against the current BoardModel.
2. All SignalDefinitions against the current net inventory.
3. All PortConfigurations against the current contacts, nets, reference assignments and signal definitions.
4. The requested Port Configuration ID and its referenced Signal Definition.
5. The F045 grid snapshot's own schema and digest.
6. The current F044 FrequencySweepConfiguration by re-materializing it and requiring exact FrequencyGrid equality with the supplied F045 snapshot.

Matching profile IDs or revisions alone are insufficient. A stale or different materialized grid fails closed.

## 4. Canonical identity and digest

Run Snapshot schema version: **1**

Domain separation:

```text
BoardSI/RunConfigurationSnapshot/v1\0
```

Nested semantic digests use:

```text
BoardSI/PortConfiguration/v1\0
BoardSI/SignalDefinition/v1\0
```

Canonical serialization uses fixed field order, length-prefixed UTF-8 strings, Little Endian integers, stable enum tags, and the existing SHA-256 implementation.

The Port Configuration digest binds its ID, linked Signal Definition ID, type, document, revision, status, and every ordered PhysicalPort field, including net/contact ObjectIds, impedance and terminal-plane normal.

The Signal Definition digest binds its ID, Single/Differential kind, and ordered net ObjectIds. ObjectId encoding includes the full SourceIdentity, source files and hashes, importer version, import conditions, object kind, source object and part.

The top-level digest binds the Native document SHA-256, BoardKind, Port Configuration ID/document/revision/digest, Signal Definition ID/digest, Frequency Profile ID/revision, F045 snapshot schema version and F045 grid digest.

Digest is a content identity/integrity binding only. It is not a signature, authorization token, proof that the Native-file caller supplied matching bytes, or evidence of physical correctness.

## 5. Immutability and state

All Snapshot fields are private and exposed through read-only accessors.

- State: `RUN_CONFIGURATION_SNAPSHOT_CAPTURED_NOT_RUN`
- Solver readiness: `NOT_RUN`
- Physical SI: `NOT_RUN`
- F043 Port status remains `CONFIGURED_UNVALIDATED`.

`verify()` checks the retained F045 snapshot, its profile identity and the top-level digest. `verify_against()` recaptures from the current BoardModel, caller-supplied Native document digest and selected Port ID; it returns false for a valid but stale identity and returns an error for invalid current configuration.

## 6. Qualification coverage

The F_046 tests cover:

- Single-Ended + Linear capture.
- Differential + Logarithmic capture.
- Native document digest binding.
- Port Configuration revision binding.
- Signal Definition semantic content binding without a fabricated revision.
- Stale F044 profile / F045 grid rejection.
- Unknown Port Configuration rejection.
- Current-state comparison after Port revision or Native document digest changes.
- Stable independent top-level Golden Digest vector.
- Explicit non-promotion of solver readiness and physical SI state.

Repository-wide debug and release qualification is performed by the existing Numerical core workflow on Windows x64, Windows ARM64 and macOS ARM64. Documentation validation is performed by the existing docs workflow.

## 7. Explicit exclusions

- Full BoardModel geometry serialization or full-board Run Snapshot.
- Native .bsi / SQLite schema changes or persistence of this runtime snapshot.
- Native Worker, IPC, Qt UI or run scheduling.
- Solver execution, RLGC, impedance or S-Parameter calculation.
- Physical contact, copper continuity, return-path or physical SI sign-off.
- Progressive/adaptive sweep, CPU/GPU resource selection or result caching.

## 8. Final qualification receipt

The authoritative final receipt is maintained in [Issue #729](https://github.com/july-rust/BoardSI/issues/729), including the exact PR HEAD, test/workflow outcomes, Codex review, actionable finding disposition, protected merge SHA, and Main Push CI result.

This ledger records the implemented scope and its limits. It must not be read as claiming solver readiness or physical SI acceptance.


## 9. F_047 schema v2 successor

F_046 schema v1 remains the historical bounded implementation described above. F_047 extends this identity boundary without changing Native persistence:

- Adds a separately calculated full Canonical BoardModel digest.
- Upgrades RunConfigurationSnapshot to schema v2.
- Makes `verify_against()` detect changes to unselected geometry and all other modeled BoardModel content.
- Keeps the Native document digest as a caller-supplied exact-byte claim; the BoardModel digest is independently calculated from the in-memory model.

Implementation and final qualification are tracked in [F_047 validation ledger](f047-boardmodel-content-digest.md), [Issue #731](https://github.com/july-rust/BoardSI/issues/731) and [PR #731](https://github.com/july-rust/BoardSI/pull/731). The F_047 ledger records the completed defined-scope qualification, including exact-head CI, independent code review, protected merge and Main Push evidence.
