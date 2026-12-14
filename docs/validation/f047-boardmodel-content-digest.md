# F_047 — Native .bsi Full BoardModel Content Digest Binding

**Status:** DEFINED-SCOPE QUALIFICATION COMPLETE — implemented, merged, and Main Push CI verified on 2026-12-14 KST.  
**Repository:** july-rust/BoardSI  
**Baseline:** `main@848b2546a749be2b194f749026688611fa702904`  
**Issue:** [#731](https://github.com/july-rust/BoardSI/issues/731)  
**Implementation PR:** [#731](https://github.com/july-rust/BoardSI/pull/731)  
**Branch:** `f047-full-boardmodel-digest`

## 1. Objective

Add an independently calculated, deterministic digest for the complete current Canonical `BoardModel` and bind it into F_046's `RunConfigurationSnapshot`.

F_046 schema v1 identified the Native document claim, selected F043 Port Configuration, F042 Signal Definition and exact F045 FrequencyGridSnapshot. It did not identify every unselected physical object. F_047 upgrades the Run Configuration Snapshot to schema v2 and binds the full BoardModel content digest so a change to any modeled board object invalidates the captured snapshot.

## 2. Complete top-level field coverage

The BoardModel currently declares 22 top-level fields. The F_047 encoder explicitly covers all of them:

| # | BoardModel field | Canonical encoding |
|---:|---|---|
| 1 | `kind` | Stable BoardKind tag |
| 2 | `sources` | Full SourceIdentity, producer, producer version and import capability |
| 3 | `frames` | ObjectId-sorted CoordinateFrame records |
| 4 | `stackup` | ObjectId-sorted Layer records |
| 5 | `materials` | ObjectId-sorted Material records and Property states |
| 6 | `nets` | ObjectId-sorted Net records |
| 7 | `reference_assignments` | Canonically ordered assignment records |
| 8 | `signal_definitions` | Canonically ordered Single/Differential definitions |
| 9 | `port_configurations` | Canonically ordered physical port configurations |
| 10 | `frequency_sweep` | Explicit Option and complete sweep configuration |
| 11 | `components` | ObjectId-sorted component records |
| 12 | `pins` | ObjectId-sorted pin records |
| 13 | `traces` | ObjectId-sorted traces, ordered centreline points |
| 14 | `arcs` | ObjectId-sorted analytic arcs |
| 15 | `areas` | ObjectId-sorted copper areas, boundaries and cutouts |
| 16 | `padstacks` | ObjectId-sorted padstacks and ordered entries |
| 17 | `pads` | ObjectId-sorted pad records |
| 18 | `drills` | ObjectId-sorted drill records and spans |
| 19 | `vias` | ObjectId-sorted vias, spans and connected-layer sequences |
| 20 | `outlines` | ObjectId-sorted outlines and cutouts |
| 21 | `connectivity` | ObjectId-sorted nodes and edges, including contact/evidence variants |
| 22 | `persistence_read_only` | Explicit Boolean policy bit |

All nested fields and currently supported enum variants are encoded explicitly. The implementation must be reviewed against the actual BoardModel declaration whenever that declaration changes.

## 3. Canonical serialization contract

BoardModel digest schema: **1**  
Domain separation: `BoardSI/BoardModelDigest/v1\0`

Run Configuration Snapshot schema: **2**  
Domain separation: `BoardSI/RunConfigurationSnapshot/v2\0`

- Fixed field order and stable explicit enum tags.
- Length-prefixed UTF-8 strings.
- Little Endian integer fields.
- Exact Rational numerator and denominator.
- IEEE-754 binary64 bit patterns, preserving signed zero and NaN payload identity.
- Full structural SourceIdentity and ObjectId; no pointer or allocation identity.
- Identity-keyed BoardModel collections sorted by full ObjectId, matching Native semantic equality. Sources are sorted by full SourceIdentity.
- Nested sequences whose order is part of their stored meaning remain in source order.
- ReferenceAssignments, SignalDefinitions and PortConfigurations use their canonical ordered iterators.
- The `persistence_read_only` policy is included even though it is not a physical geometry field.

## 4. Streaming SHA-256

The existing one-shot `sha256(&[u8])` API is retained. The implementation adds an incremental SHA-256 state with `update()` and `finalize()`.

The BoardModel encoder feeds canonical fields directly into the incremental hasher. It does not create a second complete serialized PCB byte buffer. Sorting identity-keyed collections may allocate reference lists, not copies of the BoardModel payload.

## 5. Run Configuration Snapshot v2 integration

Capture calculates BoardModelDigest internally from the supplied in-memory BoardModel. A caller-supplied BoardModel digest is not accepted.

The v2 top-level digest binds the BoardModel digest in addition to the existing Native document digest, selected port, signal and frequency-grid identities.

- `verify()` validates the retained snapshot schema, nested F045 snapshot and v2 digest.
- `verify_against()` recaptures from the current BoardModel and compares the complete identity.
- A valid change to unselected geometry, such as a trace width, must return stale/false.
- Solver readiness and physical SI remain `NOT_RUN`.

## 6. Qualification evidence

The following qualification receipt was verified against GitHub and the Main numerical job logs on 2026-12-14 KST.

Required evidence:
- SHA-256 published vectors and incremental chunk-boundary equivalence.
- Stable empty-model and independent canonical-order vectors.
- Complete top-level and nested field coverage.
- Geometry, source provenance, Property state, enum and exact numeric changes.
- Collection-order independence where Native semantic equality defines order as non-semantic.
- Unselected geometry mutation invalidates F_046/F_047 verification.
- Full workspace debug/release tests.
- Numerical core on Windows x64, Windows ARM64 and macOS ARM64.
- Documentation validation.
- Exact-HEAD independent review and resolution of actionable findings.
- Protected squash merge and exact Main Push CI.

### Final receipt

- Reviewed PR HEAD: `ec7117eb6d0db8b5cd269af5f66d32095a330bd6`.
- [Codex exact-HEAD code-review summary](https://github.com/july-rust/BoardSI/pull/731#issuecomment-7670967633): completed; no findings or unresolved findings. The separate security-review request has no completed receipt in that summary.
- [PR Numerical core](https://github.com/july-rust/BoardSI/actions/runs/49101663594) and [PR Qt runtime](https://github.com/july-rust/BoardSI/actions/runs/49101663820): success.
- Protected squash merge [d45f84f4](https://github.com/july-rust/BoardSI/commit/d45f84f4da0692f9b0851d4cab5b90e08c8747bb), full SHA `d45f84f4da0692f9b0851d4cab5b90e08c8747bb`, completed 2026-12-13 20:34:38 KST.
- [Main Numerical core](https://github.com/july-rust/BoardSI/actions/runs/49104518349), [Main Qt runtime](https://github.com/july-rust/BoardSI/actions/runs/49104518388), [Main documentation validation](https://github.com/july-rust/BoardSI/actions/runs/49104518326), and [Main CodeQL workflow](https://github.com/july-rust/BoardSI/actions/runs/49104517479): success. CodeQL workflow success is not a claim of zero open alerts.
- Exact merge SHA: 12/12 Push workflows plus the dynamic CodeQL workflow succeeded; 48/48 check runs succeeded. Last Push workflow completed 2026-12-13 21:06:34 KST.

| Main numerical job | Debug + release passed | Failed |
|---|---:|---:|
| [Linux x64](https://github.com/july-rust/BoardSI/actions/runs/49104518349/job/151050038867) | 2294 | 0 |
| [macOS ARM64](https://github.com/july-rust/BoardSI/actions/runs/49104518349/job/151050038845) | 2294 | 0 |
| [Windows x64](https://github.com/july-rust/BoardSI/actions/runs/49104518349/job/151050038880) | 2292 | 0 |
| [Windows ARM64](https://github.com/july-rust/BoardSI/actions/runs/49104518349/job/151050038895) | 2292 | 0 |

These counts sum test executions across debug and release, not unique test cases. Each platform's logs explicitly show successful 22-field coverage, independent BoardModel golden-vector, and unselected-geometry stale-snapshot tests in both profiles. Qt runtime also succeeded on all four platforms. Scope limitations in section 7 remain unchanged.

## 7. Explicit limitations

A digest is a deterministic content identity/integrity binding, not a cryptographic signature, authorization token, source-authenticity proof or physical correctness proof.

The Native .bsi document SHA-256 remains supplied by the Native-file caller. F_047 independently hashes the in-memory BoardModel but does not independently prove that the caller's saved bytes produced that model, authenticate original CAD bytes, or cover opaque Native extensions that are not represented in BoardModel.

This work does not change Native SQLite schema/persistence, Qt, Worker/IPC, solver execution, RLGC, S-Parameters, physical connectivity, return-path validation, solver cache authorization or physical SI sign-off.

Required state remains:
- `RUN_CONFIGURATION_SNAPSHOT_CAPTURED_NOT_RUN`
- Solver readiness: `NOT_RUN`
- Physical SI: `NOT_RUN`

F_048 follow-up: [Verified Document–Snapshot Binding](f048-verified-document-snapshot-binding.md) tracks the Native byte/model association separately from the unchanged F047 Core API.
