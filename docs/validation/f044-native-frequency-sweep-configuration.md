# F_044 Native Fixed Frequency Sweep Configuration — Qualification Ledger

**Status: IMPLEMENTATION IN PROGRESS**  
**Branch:** `f044-frequency-sweep-configuration`  
**Baseline:** F_043 Main `914c1d8913101c5b1621e2792682e53c3a154963`  
**Scope:** Fixed Linear/Logarithmic Frequency Sweep profile configuration and lossless Native persistence only.

## 1. Scope and semantic contract

- One active Frequency Sweep profile per Native document.
- Modes: Linear and Logarithmic; both are endpoint-inclusive and require 2–100,000 RF points.
- Start/Stop values are entered with Hz/kHz/MHz/GHz units and converted exactly to Canonical Rational Hz.
- Linear mode uses exact uniform Rational spacing. If DC is included, the Linear start must be exactly 0 Hz and DC is its first grid point.
- Logarithmic mode requires a strictly positive start. Optional DC is a separate point outside the positive logarithmic grid and does not change the RF Point Count.
- Logarithmic points are not calculated in F_044. Grid algorithm version 1 identifies endpoint-inclusive geometric interpolation; a future Run Snapshot must materialize and freeze the actual binary64 frequency bit patterns before Solver execution. The profile itself preserves exact endpoints and the algorithm version.
- Maximum Point Count is 100,000. Invalid units, nonpositive Log start, reversed/equal range, invalid DC semantics, unsupported grid version, overflow and malformed profile are rejected fail-closed.
- Saved state is `CONFIGURED_NOT_RUN`. It is not a solver run, convergence result, electrical PASS or physical SI validation.

## 2. Native persistence contract

- Required extension: `org.boardsi.user.frequency-sweep`, version 1.
- Payload magic: `BFREQ001`; SHA-256 integrity trailer.
- Per-extension payload limit: 4 MiB.
- Shared F041/F042/F043/F044 aggregate user-extension limit: 16 MiB (raised from the previous 12 MiB to accommodate the fourth bounded extension).
- Exact Rational start/stop numerator and denominator, Profile ID, revision, mode, DC flag, point count and grid algorithm version are persisted.
- SQLite v1 DDL and BSIG v1 geometry encoding remain unchanged.
- Existing Reference Net, Signal Definition and Port Configuration extensions must survive Frequency edits and Save As.
- Unsupported required versions, malformed payloads, duplicate extension rows, checksum errors, aggregate overflow, stale source SHA and occupied destinations fail closed.
- Source file is never overwritten; edits publish only to a new Native Save As destination.

## 3. Worker and Qt scope

- Worker command: `save-frequency-sweep`; operations: set/replace and clear.
- Worker inspection category: `frequency-sweep`.
- Qt provides Frequency Sweep configuration and Save As, exact profile inspection, edit prefill and stale selection/session protection.
- F044 model and Worker tests run in the existing F043 native-worker workflow matrix on Windows x64, Windows ARM64 and macOS Apple Silicon; no duplicate workflow is added.
- Actual Qt qualification is added to the F_011 native Qt receipt and runs on the same three native platforms.

## 4. Verification matrix

| Gate | Required evidence | Status |
|---|---|---|
| Canonical model | Linear/Log valid cases, invalid ranges/DC/point count/algorithm rejection | PENDING |
| Exact units | Decimal and rational Hz/kHz/MHz/GHz conversion, overflow and malformed values | PENDING |
| Native extension | Round-trip, checksum, truncation, trailing bytes, unknown mode/version, noncanonical Rational | PENDING |
| Aggregate budget | 16 MiB exact boundary, +1 rejection, writer and reader parity including F043 count accounting | PENDING |
| Worker | Linear and Log Save As, clear, source digest, stale source, occupied destination, F041/F042/F043 preservation | PENDING |
| Qt | Actual dialog create/edit, inspection, Linear/Log/DC semantics, invalid Log start rejection, source-free reopen | PENDING |
| Platforms | Windows x64, Windows ARM64, macOS ARM64 | PENDING |
| Regressions | F003 resilience, F004 compatibility, F041–F043, existing Qt F011 regression | PENDING |
| Independent review | Exact PR HEAD review, all findings resolved | PENDING |
| Protected integration | Required PR checks, squash merge, exact Main Push CI | PENDING |

## 5. Explicit exclusions

- Progressive/Adaptive Sweep and Frequency Region/Analysis Group convergence.
- CPU/RAM/GPU Compute Resources configuration.
- Run Snapshot generation and actual Solver execution.
- RLGC, impedance, S-Parameter, Touchstone, NEXT/FEXT, TDR and Eye analysis.
- Material frequency-band accuracy and physical SI validation.

**No Solver or physical SI PASS may be inferred from this F_044 profile configuration.**
