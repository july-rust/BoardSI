# [J_005] BoardSI — Worker Conductor Loss Integration

2026-12-30 KST · [Acceptance limits](j001-conductor-loss-baseline.md) · [Native reference](j004-conductor-loss-accuracy.md) · [Worker](../../apps/boardsi-native-file/src/i005.rs)

## Request and result

`boardsi-native-file execute-conductor-loss FILE SHA256 PORT_ID PROFILE_ID REVISION STRUCTURE SNAPSHOT_SHA256 REQUEST_ID MODE SOURCE TEMP_C DC_SUPPORTED LEAKAGE LOWER_M UPPER_M PARALLEL MU_H_PER_M`

Use [I_005](i005-worker.md) argument conventions through PARALLEL. Supply finite positive common permeability in H/m for the internal conductor calculation. For the synthetic nonmagnetic slab use 1.2566370614359173e-6. A combined PH-05 example after REQUEST_ID is `combined "J002 synthetic nonmagnetic slab A" 23 true none 0.0002 0.0004 true 1.2566370614359173e-6`. Both stripline modes and conductor-only top and bottom microstrip use the saved frequency grid. Native enforces the DC evidence and material band constraints. The existing execute-lossy command retains uniform current.

Expect action execute-conductor-loss and lossy.schema BSI_CONDUCTOR_LOSS_TWO_PORT_V1. The lossy object carries model "Approximate symmetric two-face slab RLGC v1", permeability_h_per_m, mode, evidence, band_hz, length_m, reference_ohm and the complete ordered points. Each point uses Hz, total loop R (Ω/m), external plus internal L (H/m), G (S/m), C (F/m) and complex [real, imaginary] pairs in rows [[S11,S12],[S21,S22]].

Issue a fresh hexadecimal request ID per invocation. Invalidate it before killing a cancelled child. Accept only a successful exit and one complete JSON line below 59,000 bytes including LF. Check request ID, document, snapshot and grid hashes, structure and section model, schema, model, permeability, mode, evidence, reference, count and frequency order against the active request. The [process test](../../apps/boardsi-native-file/tests/g002/j005.rs) exercises this contract. Qt consumption belongs to J_006.

## Verification

Linux x86-64, Rust 1.75.0. Run `cargo test --locked -p boardsi-native-file -- --nocapture`. Compare all entries to Native skin_sweep. Relative tolerances are 1e-15 for Hz and 1e-12 for RLGC with exact zeros. Complex absolute error limit is 1e-12.

| Section | Mode | Points | Maximum complex error |
| --- | --- | ---: | ---: |
| PH-05 | conductor | 31 | 1.111e-16 or less |
| PH-05 | combined | 31 | 1.111e-16 or less |
| PH-06A | conductor | 31 | 1.111e-16 or less |
| PH-06A | combined | 31 | 1.242e-16 or less |
| PH-07A top | conductor | 31 | 1.111e-16 or less |
| PH-07A bottom | conductor | 32 | 1.111e-16 or less |

Six sweeps, 187 matrices, 748 complex entries. Maximum absolute error 1.2412670766236366e-16. Negative cases cover stale snapshot, changed response identity, invalid ID or permeability, artwork framing, mixed dielectric combined mode and process cancellation. Verify empty stdout on failure and unchanged input bytes. The shared size check accepts 58,999 bytes and rejects 59,000. A saved 301-point sweep exercises actual oversized output rejection.

Synthetic coupons only. Physical SI NOT_RUN · PH-08 Gate Q FAIL · U/T unchanged.
