# [J_004] BoardSI — Conductor Loss Accuracy Verification

2026-12-30 KST · [J_001 limits](j001-conductor-loss-baseline.md) · [J_003 RLGC](j003-internal-inductance.md) · [Checklist](../development-checklist.md#stage-j)

**PASS (scoped)** for the Native synthetic slab two-port. Physical SI NOT_RUN · PH-08 Gate Q FAIL · U/T unchanged. This comparison shares the static FEM inputs and does not validate the field solve or measured copper loss. Worker integration belongs to J_005.

## Method

[Native scattering](../../crates/boardsi-native/src/material_loss/scattering.rs) computes the complete snapshot-bound slab sweep before applying the I conversion. A failed sweep returns no response. The two ports use 50 Ω, Near 1 and Far 2. At DC the series divider requires explicit DC evidence and zero leakage. At AC the line uses the total loop impedance and shunt admittance.

The [saved coupon test](../../apps/boardsi-native-file/tests/g002/j004.rs) passes static external L′ and C′, frequencies and actual S to the [independent Python reference](../../apps/boardsi-native-file/tests/g002/j004.py). It recomputes each slab with σ = 58 MS/m, μ = 4π × 10⁻⁷ H/m, a 300 × 50 µm signal and a 200 × 35 µm return. Stripline adds a 400 × 35 µm return in parallel. Only combined stripline uses Df = 0.02. The length is 1 mm.

The 80-digit Decimal calculation evaluates cosh(x) and sinh(x)/x by series and doubling. Their ratio gives the slab factor. For x² = Z′Y′ℓ² the same functions give the ABCD matrix, including DC. S12 uses the determinant. A separate local check with mpmath 1.3.0 at 100 digits used direct q coth(q), added equal-thickness return widths and exponentiated the 2 × 2 transmission matrix generator. Maximum reference disagreement across all 748 entries was below 1.15e-79.

## Local results

Linux x86-64 · Rust 1.75.0 · Python 3.12.16 · [J_003 base](https://github.com/july-rust/BoardSI/commit/768ee2a7d8ee30237cd1e7f9476f6ab0786e294d) with code and tests at Git tree `bff7678bc610c6a07ef6b11d6c5db903d43f7599` before documentation. PR and main CI report platform results separately.

| Coupon | Loss | Samples | Maximum absolute complex S error | First worst entry | Frequency (Hz) |
| --- | --- | ---: | ---: | --- | ---: |
| PH-05 | Conductor | 31 | 2.842e-16 | S12 | 19000000000 |
| PH-05 | Combined | 31 | 2.212e-16 | S11 | 27000000000 |
| PH-06A | Conductor | 31 | 3.443e-16 | S12 | 24000200000 |
| PH-06A | Combined | 31 | 4.211e-16 | S12 | 28000066666.666668 |
| PH-07A top | Conductor | 31 | 2.689e-16 | S12 | 7860030.855966225 |
| PH-07A bottom | Conductor | 32 | 2.689e-16 | S12 | 7860030.855966225 |

Errors are rounded up. All 187 matrices were symmetric with zero reciprocity error. The largest positive singular-value excess from the even and odd modes was below 5.609e-17 at PH-05 DC. All three J_001 metrics meet the 1e-6 limit.

Both single-port excitations dissipated power by symmetry. For 25 Ω, 100 Ω and (50 + j25) Ω loads, all 561 terminations dissipated positive line power after subtracting reflected and delivered power. The largest absolute difference between S feedback and ABCD input reflection was below 2.912e-16. DC matched I exactly. AC differed from I on every sample. The saved source bytes were unchanged.

## Reproduction

- `cargo test --locked -p boardsi-native --lib -- --nocapture` passed 29 tests including the I ABCD reference and interior failure check.
- `cargo test --locked -p boardsi-native-file --test f056_electrical_connectivity -- --nocapture` passed 26 tests including H and I regressions. Filter with `j004` for the saved slab sweeps. The test uses the Python 3 standard library.
- `cargo fmt --all -- --check` and `cargo clippy --locked --workspace --all-targets -- -D warnings` passed.
