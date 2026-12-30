# [J_003] BoardSI — Internal Inductance & RLGC Integration

2026-12-30 KST · [J_001 limits](j001-conductor-loss-baseline.md) · [J_002 resistance](j002-skin-effect.md) · [Checklist](../development-checklist.md#stage-j)

**PASS (scoped)** for synthetic Native RLGC. Physical SI NOT_RUN · PH-08 Gate Q FAIL · U/T unchanged. J_004 covers S-parameter accuracy. Worker, Qt, Touchstone and the saved format are unchanged.

## Calculation

[Skin](../../crates/boardsi-native/src/material_loss/skin.rs) reports internal inductance in H/m per slab, return and loop. At AC divide the imaginary part of the combined impedance by 2πf. At DC use μt/(12w) per slab. For two returns tied at both ends, weight each branch inductance by the square of its DC current fraction. This is the zero-frequency derivative of the parallel impedance.

[RLGC](../../crates/boardsi-native/src/material_loss/rlgc.rs) exposes `skin_sweep` for J and keeps `sweep` for I. J uses the full loop R′ in Ω/m and adds loop internal L′ once to the external FEM value. C′ in F/m stays fixed. G′ in S/m is zero at DC and for conductor-only results. Only homogeneous stripline supports combined AC loss with G′ = 2πf C′ Df.

The model version, mode, permeability in H/m, snapshot-bound evidence and grid digest identify the calculation. The saved band, 30 GHz cap and explicit DC evidence checks apply to the entire request. No fallback or partial grid is returned. The symmetric slab omits edge currents, proximity and roughness.

## Reproduction

Local Linux x86-64 with Rust 1.75.0 and locked dependencies. The six changed Rust files on [J_002 main](https://github.com/july-rust/BoardSI/commit/9129478dd9c01cef483923f7ea405494afc3771d) give Git tree `7f4be349593c9fce08bb53244df52ba7463f23a5` before documentation. PR and main CI record platform results separately.

- [Native tests](../../crates/boardsi-native/src/material_loss/skin/tests.rs) · `cargo test --locked -p boardsi-native --lib -- --nocapture` passed 29 tests. Maximum relative L′int error against the rounded J_001 slab table was 9.953e-15. Tests include identical returns, both band edges, 1 Hz outside each edge and a forced invalid interior calculation.
- With μ = 4π × 10⁻⁷ H/m and σ = 58 MS/m, the 200 × 35 µm and 400 × 70 µm returns in parallel give 12.461650859239513 nH/m at DC and 9.276666349418628 nH/m at 10 MHz. Reference values use 80 decimal digits with q coth(q), Za Zb/(Za + Zb) and the DC derivative. Both branch orders pass within 1e-9.
- [Saved coupon tests](../../apps/boardsi-native-file/tests/g002/j003.rs) · `cargo test --locked -p boardsi-native-file --test f056_electrical_connectivity -- --nocapture` passed 26 tests including H and I regressions. The reference uses exponential coth, combines equal-thickness return widths directly and uses the same static FEM inputs. Across 125 grid positions (PH-05, PH-06A, PH-07A top and bottom) and 187 supported mode samples, the maximum relative error for nonzero return and loop L′int and RLGC was 7.772e-16 against a 1e-9 limit. Explicit zeros matched exactly. Mixed dielectric loss, stale evidence, invalid permeability and unknown DC leakage were rejected. Source bytes were unchanged.
