# F_043 Native Manual Port Configuration — Qualification Ledger

**Status: IN PROGRESS — NOT QUALIFIED — Draft PR #722**  
**Date:** 2026-12-12 KST  
**Branch:** `f043-manual-port-configuration`  
**Current implementation HEAD at ledger creation:** `0591f22d5098519def5ae66c193cc26ab45f2413`  
**Base:** `main` at `73856f9c1f4bd0039842f655e143868041042a90`

This ledger records implementation scope and executed evidence only. It does not convert an implemented feature or a queued workflow into a PASS.

## 1. Scope

F_043 adds manually configured Native physical Port definitions on top of F_041 Reference Net Assignment and F_042 Signal Definition.

- Single-Ended: two physical single-ended ports, Near then Far.
- Differential: four physical single-ended ports in canonical order: Near P, Near N, Far P, Far N.
- Each physical port stores exact Signal Net, Reference Net, Signal Contact and Reference Contact identities.
- Contact identity is a persisted Canonical `ConnectivityNode` ObjectId. Contact geometry remains owned by the Canonical ConnectivityGraph.
- Each port stores an exact positive rational single-ended Zref in ohms, an integer XY terminal-plane normal, Source/Load direction and explicit termination state.
- Every saved record remains `CONFIGURED_UNVALIDATED`; physical SI status remains `NOT_RUN`.

F_043 does not certify copper continuity, return-path continuity, physical port validity, solver readiness or S-Parameter results.

## 2. Native persistence contract

Required extension:

- Name: `org.boardsi.user.port-configuration`
- Extension version: 1
- Payload magic: `BPORT001`
- SHA-256 integrity trailer
- Per-extension payload limit: 4 MiB
- Aggregate F041/F042/F043 user-extension limit: 12 MiB
- Full ObjectId identity is encoded in addition to the SQLite object row reference.
- Unsupported required versions, malformed payloads, invalid object references, invalid checksum and invalid model records must fail closed.

SQLite v1 DDL, BSIG v1 geometry encoding and the F041/F042 extension formats are not intentionally changed.

## 3. Worker and Qt behavior implemented in the branch

- Worker operation: `save-port-configuration`, supporting add/edit/remove.
- Source SHA-256 is checked before loading and again in the guarded Save As callback.
- Output must be a new destination; the source is not modified.
- Port configuration is exposed in Native inspection alongside Connectivity Nodes.
- Qt provides manual Port Configuration and removal flows.
- The Qt editor explicitly displays that configuration is unvalidated and physical SI is not run.
- Existing selection/session token checks are used to reject stale edits.

These are source-level implementation observations. Runtime acceptance remains pending until the exact PR HEAD workflows and actual UI evidence pass.

## 4. Test source coverage present

- Model unit tests: Single-Ended contact/plane mapping; invalid terminal plane and Signal/Reference mismatch; Signal Definition and Reference Net dependency visibility.
- Worker differential test: four-port create/edit/remove, Native reopen, independent SQLite extension/version/required-flag/checksum oracle, and F041/F042 preservation.
- Worker Single-Ended test: two-port create/reopen, Near/Far ordering, exact Zref and corrupted extension checksum rejection.
- Worker negative test: invalid contact rejection without creating the destination or modifying the source.

Test source presence is not an executed test result. Exact-HEAD execution is pending.

## 5. First CI attempt and remediation record

Initial PR run on branch HEAD `6ee98fc467c21155072e88f81f58ff4ec9e5e7d9`:

- F003 Native Rust, F003 Resilience and F004 Compatibility failed the project formatting gate.
- PH-07 independent FEM workflow exposed Rust compile error E0502 in the F043 model-test fixture: mutable ReferenceAssignments borrow overlapped an immutable BoardModel borrow.
- The same fixture also had unused imports.

Follow-up commits applied Rust formatting corrections and changed the fixture to the established take/restore borrow pattern. The latest exact-HEAD CI result must be checked before any PASS claim. Earlier failed runs remain historical evidence and must not be deleted or relabelled.

## 6. Qualification matrix

| Area | Source coverage | Executed acceptance |
|---|---|---|
| Single-Ended model mapping | Present | NOT_RUN on final HEAD |
| Differential model mapping | Model path exercised indirectly by Worker fixture | NOT_RUN on final HEAD |
| Single-Ended Worker create/reopen | Added | NOT_RUN on final HEAD |
| Differential Worker create/edit/remove | Present | NOT_RUN on final HEAD |
| Exact ObjectId/contact mismatch rejection | Partial negative coverage | NOT_RUN on final HEAD |
| Missing Reference Assignment rejection | Validation implemented; dedicated negative test pending | NOT_RUN |
| Duplicate configuration/port identity | Validation implemented; dedicated negative test pending | NOT_RUN |
| Invalid/zero/negative Zref rejection | Validation implemented; dedicated Worker negative test pending | NOT_RUN |
| Terminal-plane invalid geometry rejection | Model negative test present | NOT_RUN on final HEAD |
| Required-extension checksum corruption | Single-Ended Worker test added | NOT_RUN on final HEAD |
| Payload/aggregate size boundaries | Bounds implemented; boundary tests pending | NOT_RUN |
| Independent SQLite payload oracle | Differential Worker test present | NOT_RUN on final HEAD |
| Source-free Native reopen | Worker tests present | NOT_RUN on final HEAD |
| F040 Stackup preservation | Dedicated F043 test pending | NOT_RUN |
| F041/F042 extension preservation | Differential Worker test checks both | NOT_RUN on final HEAD |
| Existing destination preservation | Dedicated Worker negative test pending | NOT_RUN |
| Qt stale-selection/ABA behavior | Existing session-token checks reused | F043-specific runtime evidence pending |
| Actual Qt manual Port workflow | UI source implemented | F043-specific runtime evidence pending |
| Windows x64 / Windows ARM64 / macOS ARM64 | CI queued/pending for current HEAD | NOT_RUN until completed |
| Linux x86_64 Qt offscreen | Provisional target | NOT_RUN until completed |

## 7. Explicit exclusions / later stages

- P001–P012 physical validation and physical copper/return-path continuity certification.
- Automatic Port candidate discovery and auto mapping.
- Mixed-mode transformation, S-Parameter solver, RLGC solver, TDR and Eye.
- Any assertion that `CONFIGURED_UNVALIDATED` means physically valid or solver-ready.

These remain later M1b/F044/F045 work or broader solver scope. Do not merge this PR as complete until the required CI, actual Qt runtime evidence, independent exact-HEAD review, and documentation gates are all satisfied.

## 8. Acceptance rule

F_043 is not COMPLETE while this ledger says IN PROGRESS. Do not merge PR #722, remove the Draft state, or start F_044 until all required checks and outstanding test/documentation gaps are resolved on one exact HEAD.
