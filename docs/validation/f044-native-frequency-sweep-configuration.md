# F_044 Native Fixed Frequency Sweep Configuration — Qualification Ledger

**Status: DEFINED-SCOPE QUALIFIED**  
**Implementation PR:** [#723](https://github.com/july-rust/BoardSI/pull/723)  
**PR implementation HEAD:** `02d3eee8ec0b084ce426ca8a2643cf95ceb83169`  
**Main merge commit:** [`f0021d0d1606c064f0a68dcf7b3a6788348dcbe0`](https://github.com/july-rust/BoardSI/commit/f0021d0d1606c064f0a68dcf7b3a6788348dcbe0)  
**Baseline:** F_043 Main `914c1d8913101c5b1621e2792682e53c3a154963`  
**Scope:** Fixed Linear/Logarithmic Frequency Sweep profile configuration and lossless Native persistence only.

## 1. Final qualification receipt

- PR #723 required CI: **17/17 workflows SUCCESS**.
- Exact-HEAD Codex review: **no major findings**; all three review threads (one P1 and two P2 findings) were resolved before merge.
- Protected squash merge: **SUCCESS**; Main commit `f0021d0d1606c064f0a68dcf7b3a6788348dcbe0`.
- Exact Main Push CI for that commit: **13/13 workflows SUCCESS**.
- Native Model / Native Extension / Worker qualification: Windows x64, Windows ARM64 and macOS ARM64 all PASS.
- Actual Main Qt create/edit/fail-closed/reopen qualification: Windows x64, Windows ARM64 and macOS ARM64 all PASS.
- Linux x86_64 Qt offscreen workflow also passed; it remains provisional and is not counted as a native desktop platform.
- F003 resilience, F004 compatibility, SQLite v1, Qt runtime and the other required Main regression workflows all passed in the 13/13 Main Push result.

## 2. Scope and semantic contract

- One active Frequency Sweep profile per Native document.
- Supported modes: Linear and Logarithmic; both define endpoint-inclusive profiles with 2–100,000 RF points.
- Start/Stop values accept Hz/kHz/MHz/GHz and are converted exactly to Canonical Rational Hz.
- Linear mode requires DC inclusion if and only if Start is exactly 0 Hz. Validation also proves that the exact Rational linear step is representable.
- Logarithmic mode requires a strictly positive Start. Optional DC is a separate point outside the positive logarithmic RF grid and does not change the RF Point Count.
- **F_044 stores and validates the profile; it does not materialize the frequency grid.** Grid algorithm version 1 identifies the endpoint-inclusive grid contract. A future Run Snapshot must materialize and freeze the actual frequency values before Solver execution.
- Maximum Point Count is 100,000. Invalid units, nonpositive Log Start, reversed/equal range, invalid DC semantics, unsupported grid version, Rational overflow and malformed profiles are rejected fail-closed.
- Saved state is `CONFIGURED_NOT_RUN`. It is not a Solver run, convergence result, electrical PASS or physical SI validation.

## 3. Native persistence contract

- Required extension: `org.boardsi.user.frequency-sweep`, version 1.
- Payload magic: `BFREQ001`; SHA-256 integrity trailer.
- Per-extension payload limit: 4 MiB.
- Shared F041/F042/F043/F044 aggregate user-extension limit: 16 MiB.
- Exact Rational Start/Stop numerator and denominator, Profile ID, revision, mode, DC flag, Point Count and grid algorithm version are persisted.
- SQLite v1 DDL and BSIG v1 geometry encoding remain unchanged.
- Existing Reference Net, Signal Definition and Port Configuration extensions survive Frequency edits and Save As.
- Unsupported required versions, malformed payloads, duplicate extension rows, checksum errors, aggregate overflow, stale source SHA and occupied destinations fail closed.
- Source files are never overwritten; edits publish only to a new Native Save As destination.
- Native Reader and Writer both include F044 in the shared aggregate-byte accounting. The shared budget helper is tested at the exact 16 MiB limit, at +1 byte, and for checked-add overflow.

## 4. Worker and Qt behavior

- Worker command: `save-frequency-sweep`; operations: set/replace and clear.
- Worker inspection category: `frequency-sweep`.
- Qt provides Frequency Sweep configuration, exact profile inspection, edit prefill and Save As, with stale selection/session protection.
- Actual Qt receipt confirms:
  - Linear profile round-trip: PASS.
  - Logarithmic profile round-trip: PASS.
  - Invalid Log Start of 0 Hz rejected: PASS.
  - Save As creates a new destination only: PASS.
  - Original source SHA-256 unchanged: PASS.
  - Persisted status: `CONFIGURED_NOT_RUN`.
  - Physical SI status: `NOT_RUN`.

## 5. Verification matrix

| Gate | Executed evidence | Result |
|---|---|---|
| Canonical model | 4 tests: Linear DC-inclusive validation; Logarithmic DC separation; invalid ranges/DC/point counts; unsupported algorithm/empty revision rejection | PASS |
| Exact units and Worker | 4 tests: exact bounded unit conversion; invalid profile/stale source/occupied destination fail-closed; identity-checked clear/source preservation; Linear/Log Save As round-trip and previous-extension preservation | PASS |
| Native extension | 2 tests: exact Rational Linear/Log round-trip; checksum, truncation, trailing bytes, unknown mode and noncanonical Rational rejection | PASS |
| Aggregate budget | Exact 16 MiB limit accepted; +1 byte and arithmetic overflow rejected; Reader/Writer F044 accounting and prior-extension preservation verified | PASS |
| Qt | Actual create/edit/inspection/reopen; Linear/Log round-trip; invalid Log Start rejection; new-only Save As; unchanged source SHA | PASS |
| Native platforms | Windows x64, Windows ARM64, macOS ARM64 | 3/3 PASS |
| Actual Qt platforms | Windows x64, Windows ARM64, macOS ARM64 | 3/3 PASS |
| Existing regressions | F003, F004, F041–F043, SQLite v1, Qt runtime and required Main workflows | PASS |
| Independent review | Exact PR HEAD Codex review; all 3 review threads resolved | PASS |
| Protected integration | PR CI 17/17; squash merge; exact Main Push CI 13/13 | PASS |

## 6. Explicit exclusions and remaining product boundary

- Progressive/Adaptive Sweep and Frequency Region/Analysis Group convergence.
- CPU/RAM/GPU Compute Resources configuration.
- Frequency-grid materialization and Run Snapshot generation.
- Actual Solver execution.
- RLGC, impedance, S-Parameter, Touchstone, NEXT/FEXT, TDR and Eye analysis.
- Material frequency-band accuracy and physical SI validation.

**F_044 is complete for its defined software scope: saved fixed Linear/Logarithmic Sweep profile configuration and lossless Native persistence. It does not qualify a frequency-grid execution, Solver result or physical SI.**
