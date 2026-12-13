# F_045 Deterministic Frequency Grid Materialization & Immutable Sweep Snapshot

**Status: DEFINED-SCOPE QUALIFIED — implementation merged; exact-head CI, independent review, and Main Push CI passed**  
**Date:** 2026-12-13 KST  
**Repository:** july-rust/BoardSI  
**Prerequisite:** F_044, PR #723  
**Issue:** https://github.com/july-rust/BoardSI/issues/726  
**Implementation PR:** https://github.com/july-rust/BoardSI/pull/727  
**Branch:** f045-deterministic-frequency-grid

## 1. Objective and scope

Materialize the persisted F_044 Linear or Logarithmic frequency profile into an ordered runtime grid. Capture that grid in an immutable-by-interface, content-bound Frequency Grid Snapshot and expose a bounded read-only Qt preview.

The grid snapshot is not a full Board/Run Snapshot. It does not prove electrical connectivity, port contact, solver readiness, or physical SI correctness.

## 2. Materialization contract

### Linear

- Uses exact Canonical Rational Hz values.
- Uses an endpoint-inclusive formula with N-1 intervals.
- Avoids cumulative floating-point addition.
- Preserves the exact configured first and last values.
- Checked Rational arithmetic fails closed on overflow.

### Logarithmic

- Uses endpoint-inclusive RF points.
- Preserves configured start and stop as exact Rational values.
- Uses deterministic integer-only Q8.56 logarithm/exponential arithmetic.
- Stores interior RF samples as unsigned Q32.32 Hz.
- Does not call platform log() or pow().
- Checks strict monotonicity and rejects precision collapse, underflow, or out-of-range endpoints.
- Optional DC is a separate exact zero-frequency point and does not increase the RF Point Count.

Algorithm version 1 uses:
- Rounded Q8.56 ln(2): 49946518145322874.
- ln(m) = 2 × (z + z³/3 + … + z⁵⁹/59), with z=(m-1)/(m+1), normalized 1≤m<2.
- A 40-term range-reduced Taylor expansion for the exponential.
- Q32.32 output truncation as part of the versioned representation.

The Q32.32 Hz representation has a positive representable range from 2^-32 Hz up to, but not including, 2^96 Hz. Values outside this range fail closed. Exact configured endpoints remain Rational and are not replaced by their Q32.32 approximations.

No formal global forward-error bound is claimed. Numerical acceptance uses independently generated high-precision reference vectors and monotonicity/precision-collapse tests.

## 3. Immutable Frequency Grid Snapshot

Snapshot schema version: **1**  
Materialization algorithm version: **1**

The canonical SHA-256 input is domain-separated with:

    BoardSI/FrequencyGridSnapshot/v1\0

Canonical serialization includes:
- Snapshot schema version.
- Profile ID and revision (length-prefixed UTF-8).
- Sweep mode.
- F_044 configuration version.
- Materialization algorithm version.
- RF Point Count, DC policy, and total sample count.
- Every ordered point, tagged as exact Rational or Q32.32, with integer fields serialized little-endian.

The digest is a content identity/integrity binding, not an authentication signature or proof of physical correctness. The source file SHA-256 is separately checked by the Native preview worker before loading, after loading, and after materialization; it is included in the preview receipt.

The snapshot is runtime-derived. No new Native .bsi extension or SQLite schema is introduced.

## 4. Native Worker and Qt preview

The read-only preview-frequency-grid Native-file operation receives the source path, expected source SHA-256, profile ID, and profile revision.

It:
1. Verifies the source digest.
2. Loads the existing Native document and confirms the expected profile identity.
3. Materializes the complete grid.
4. Captures and verifies the immutable snapshot.
5. Rechecks the source digest.
6. Returns a compact receipt with the snapshot digest and first/middle/last representative samples.

Qt invokes the Native-file process asynchronously. It validates the receipt against the currently loaded source and selected profile. At most three representative samples cross the Qt boundary; the full 100,000-point array is not transferred or rendered.

The accepted state is GRID_MATERIALIZED_NOT_RUN. Solver readiness and physical SI remain NOT_RUN.

## 5. Qualification coverage

Implemented tests include:
- Exact Linear Rational grid and fractional Rational samples.
- Two-point Linear and Logarithmic grids.
- Logarithmic decade and independent high-precision reference vectors.
- Fractional Logarithmic endpoints.
- Separate Logarithmic DC point semantics.
- 100,000-point materialization and strict monotonicity.
- Precision-collapse and Q32.32 range rejection.
- Repeatability and snapshot digest binding.
- Native Logarithmic and Linear preview, stale profile rejection, and source SHA preservation.
- Actual Qt preview receipt validation and source preservation.

**Final qualification receipt — 2026-12-13 KST**

- Implementation PR: [#727](https://github.com/july-rust/BoardSI/pull/727), final source HEAD `199472b2a5a0cb8f788fb795b91f8073392787b4`.
- Exact-HEAD PR CI: **17/17 workflows SUCCESS**.
- Native model / snapshot / Worker qualification: **Windows x64, Windows ARM64, and macOS ARM64 — 3/3 PASS**.
- Actual Qt runtime qualification: **Windows x64, Windows ARM64, and macOS ARM64 — 3/3 PASS**. Linux x86_64 offscreen Qt is provisional and is not counted as a native-platform PASS.
- Exact-HEAD Codex review: reviewed `199472b2a5a0cb8f788fb795b91f8073392787b4`; [final review receipt](https://github.com/july-rust/BoardSI/pull/727#issuecomment-7667440380) reported no major issues. The two earlier actionable P2 findings (logarithmic exponent restoration and Qt source-watch invalidation) were corrected, and both review threads are resolved.
- Protected squash merge: [main commit `7088eed9fe8d450e0f9fea57d9179eec6265b938`](https://github.com/july-rust/BoardSI/commit/7088eed9fe8d450e0f9fea57d9179eec6265b938), parent `e1b5bb7a255bcedf3a0764ee2abc69cff3769a85`; merge completed 2026-12-13 16:04:14 KST.
- Exact merge-commit Main Push CI: **13/13 workflows SUCCESS**.
- [Issue #726](https://github.com/july-rust/BoardSI/issues/726) is closed as completed.

The three native target platforms are counted separately from the provisional Linux offscreen Qt job. The result qualifies the implemented F_045 software scope only; it is not a full product or physical-SI acceptance.

## 6. Explicit exclusions

- Full canonical PCB Model Run Snapshot.
- Solver execution or Solver readiness.
- RLGC extraction, impedance, or S-Parameter calculations.
- Touchstone export.
- Progressive/adaptive sweeps or frequency regions.
- CPU/RAM/GPU resource scheduling.
- Physical electrical continuity, port contact, or physical SI qualification.

## 7. Definition of completion

**F_045 defined-scope qualification is COMPLETE (2026-12-13 KST).** All required implementation, model/snapshot/Worker tests, three-native-platform qualification, actual Qt runtime qualification, exact-HEAD Codex review, actionable finding closure, protected squash merge, exact Main Push CI, and final validation index/checklist updates are verified.

The accepted runtime states remain `GRID_MATERIALIZED_NOT_RUN`, Solver readiness `NOT_RUN`, and physical SI `NOT_RUN`. This completion does not claim a full PCB Run Snapshot, Solver execution, RLGC/S-parameter analysis, physical connectivity validation, or physical SI qualification.

The F_045 prerequisite for F_046 is satisfied; F_046 itself has not been started.
