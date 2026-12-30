# [J_002] BoardSI — Skin Effect & AC Resistance Integration

2026-12-30 KST · [J_001 reference](j001-conductor-loss-baseline.md) · [Checklist](../development-checklist.md#stage-j) · [Native implementation](../../crates/boardsi-native/src/material_loss/skin.rs)

**PASS (scoped)** for synthetic conductor resistance. Physical SI NOT_RUN · PH-08 Gate Q FAIL · U/T unchanged. Internal inductance and RLGC integration belong to J_003. Worker, Qt, Touchstone and the saved format are unchanged.

## Model and inputs

`material_loss::skin::sweep` takes a current handoff, its extraction, material and return evidence, and an explicit common nonmagnetic permeability in H/m. Identify results by model version, complete evidence including snapshot digest, permeability and frozen grid digest. Layer geometry and conductivity at the stated temperature come from the saved capture. Return widths and the two-ended connection are synthetic assumptions.

The I and J paths share material resolution, the intersection of valid bands capped at 30 GHz, the DC evidence and zero-leakage gate, and atomic grid traversal. The I path retains uniform current. J reports total R′ in Ω/m and depth in m per slab. DC has no finite depth. Any failed point rejects the sweep.

With u = t/δ and q = (1+j)u/2, evaluate q coth(q) by series below u = 0.1, the real hyperbolic/trigonometric form up to u = 40 (exclusive), and q thereafter. Multiply by DC resistance once. Combine two returns as complex impedances before taking the real part. The model omits proximity, edges, roughness and mutual fields.

## Reproduction

Local Linux x86-64, Rust 1.75.0, locked dependencies. The six Rust files tested on [J_001 main](https://github.com/july-rust/BoardSI/commit/5e12abf4e8383818ab2f8fd1baebb66bddd3a2ec) give Git tree `c51183f08dfad68e0ac0ea9b0c26276d96fae43b` before the two documentation changes. The PR and main Actions runs record platform results separately.

- [Unit tests](../../crates/boardsi-native/src/material_loss/skin/tests.rs) · `cargo test --locked -p boardsi-native --lib j002 -- --nocapture`. Maximum relative errors against the rounded J_001 table were 2.070e-15 for δ and 1.417e-15 or less for R′, both below 1e-9. The tests cover DC continuity, the DC lower bound at 2,001 logarithmically spaced points, both formula transitions, square-root scaling from 7.5 to 30 GHz, invalid inputs and rejection beyond the model or material band.
- At 10 MHz and 58 MS/m with μ = 4π × 10⁻⁷ H/m, the 300 × 50 µm signal and 200 × 35 µm and 400 × 70 µm returns give 2.0709557720050347 Ω/m. The independent reference used 80 decimal digits with Z = q coth(q)/(σwt) and Zloop = Zsignal + Za Zb/(Za + Zb).
- [Saved coupon test](../../apps/boardsi-native-file/tests/g002/j002.rs) · `cargo test --locked -p boardsi-native-file --test f056_electrical_connectivity j002`. PH-05, PH-06A and both PH-07A orientations preserve the original grid and source bytes. With 35 µm returns, 30 GHz loop values matched 112.97087892092932 Ω/m for stripline and 188.28479820154888 Ω/m for microstrip within 1e-9 relative error. Invalid topology, width, permeability, provenance, temperature, DC evidence and stale requests were rejected.
- Removing the `j002` filters ran 26 native library and 26 connectivity tests successfully, including H and I regressions.
