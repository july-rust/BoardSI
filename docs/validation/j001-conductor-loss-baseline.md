# [J_001] BoardSI — Conductor Loss Baseline & Scope Definition

2026-12-30 KST · [Reviewed main](https://github.com/july-rust/BoardSI/commit/3d132072456c8910ab501e954d707341e6f192d4) · [Checklist](../development-checklist.md#stage-j)

J_001 freezes the analytical reference, supported coupons and acceptance limits. Implementation starts at J_002. Physical SI NOT_RUN · PH-08 Gate Q FAIL · U/T unchanged.

## Regression baseline

- [I_008](i008-final-acceptance.md) recorded maximum complex differences of 1.687e-14 against ABCD, 1.145e-16 for Worker and zero for file readback across three platforms. These are I results only.
- [Material evidence](../../crates/boardsi-native/src/material_loss.rs) binds conductivity, temperature, band and explicit return widths to a snapshot. [I sweep](../../crates/boardsi-native/src/material_loss/rlgc.rs) uses constant loop DC resistance and external inductance at every frequency. Keep H lossless and I uniform-current modes independently reproducible. Give J a distinct version and bind its assumptions and inputs to result identity.
- Retain the [I scattering path](../../crates/boardsi-native/src/material_loss/scattering.rs), equal positive real port references, Near 1 and Far 2, positive length and original linear/log grid order, Hz and digest. Preserve the [I DC divider](i001-lossy-line-baseline.md) only with DC material evidence and explicit zero leakage.

## Approximate model for synthetic coupons

Use PH-05 and PH-06A single-ended uniform striplines and PH-07A top and bottom microstrips. Both support conductor-only G′=0. Only homogeneous stripline permits combined loss G′=2πf C′ Df. Keep the same static C′ and external L′ for unchanged geometry and Dk. Intersect all material and model bands with 0 < f ≤ 30 GHz. This cap limits tests and carries no physical accuracy claim.

Choose a smooth, nonmagnetic, symmetric two-face slab for each rectangular conductor. Ignore edge currents and mutual fields. This is a one-dimensional diffusion benchmark even for asymmetric coupons. See the [ETH foil loss derivation](https://www.ams-publications.ee.ethz.ch/uploads/tx_ethpublications/UBAdissOnline.pdf#page=290) for the resistive factor and the [physical model ADR](../architecture/m2-rlgc-physical-model-adr.md) for the remaining field-solver requirements.

For exp(+jωt), require finite positive width w and thickness t in m, conductivity σ in S/m at the stated temperature and explicit permeability μ in H/m. At AC use δ=1/√(πfμσ), q=(1+j)t/(2δ). The symmetric field E(x) proportional to cosh(2qx/t) gives surface E divided by integrated current wσ∫E dx over −t/2 to t/2:

**Z′int = R′dc q coth(q)**, R′dc=1/(σwt). At DC use R′dc directly. The low-frequency expansion q coth(q)=1+q²/3−q⁴/45+… gives L′int(0)=μt/(12w). Avoid cancellation at small q and overflow at large q. For t ≫ δ, Z′int tends to (1+j)/(2wσδ).

Add signal impedance to the return impedance. For two explicit returns tied at both ends use 1/(1/Z′a+1/Z′b) before splitting real and imaginary parts. At DC the parallel inductance limit is (La Rb²+Lb Ra²)/(Ra+Rb)² for per-length branch values. Use R′=Re Z′loop and L′=L′ext+Im Z′loop/ω at AC. Do not add DC resistance twice or count internal flux in the external term.

Reject unknown widths, topology, material conflicts, stale inputs, nonfinite values, negative frequencies and any out-of-band point as a whole request. Never substitute I on failure. Exclude proximity, copper roughness, dielectric dispersion, differential and coupled lines, NEXT/FEXT, via/pad solving, physical PCB correlation and TDR/Eye.

## Independent reference and limits

Single conductor at 20 °C with synthetic σ=5 × 10⁷ S/m, μ=4π × 10⁻⁷ H/m by definition, w=100 µm and t=20 µm. Values below precede return combination. DC has no finite skin depth.

| f (Hz) | δ (µm) | R′ (Ω/m) | L′int (nH/m) |
| ---: | ---: | ---: | ---: |
| 0 | — | 10 | 20.943951023932 |
| 1 | 71176.2543417177 | 10.0 | 20.943951023932 |
| 1000000 | 71.1762543417177 | 10.000346338294 | 20.9437437757679 |
| 10000000 | 22.5079079039277 | 10.0345830165274 | 20.9232584565373 |
| 1000000000 | 2.25079079039277 | 44.4245885112667 | 7.06838485397949 |
| 30000000000 | 0.410936296041 | 243.346720558417 | 1.29099444873581 |

Reproduce at 80 decimal digits with u=t/δ and k=R′dc u/[2(cosh u−cos u)]. Evaluate R′=k(sinh u+sin u), L′int=k(sinh u−sin u)/(2πf). The two forms agreed within 1e-68 Ω/m before rounding at all five AC points. This checks arithmetic only. For identical conductors multiply impedance by 2 for one return and 1.5 for two parallel returns. Also test unlike thicknesses to expose incorrect real-only parallel reduction.

## Acceptance by command

| Command | Required evidence |
| --- | --- |
| J_002 Skin Effect & AC Resistance Integration | δ and R′ relative errors ≤1e-9 for nonzero references, DC continuity, R′ ≥ R′dc within rounding, high-frequency square-root scaling, invalid inputs rejected. |
| J_003 Internal Inductance & RLGC Integration | L′int and nonzero RLGC relative errors ≤1e-9, explicit zeros exact. Test DC limits, unequal returns, both band edges, just outside and a failed interior point. |
| J_004 Conductor Loss Accuracy Verification | Independent high-precision ABCD using reference RLGC. Record worst port and Hz. Maximum complex S error, reciprocity error and positive excess of largest singular value above one each ≤1e-6. Verify dissipation, mismatched loads and H/I regression. |
| J_005 Worker Conductor Loss Integration | Native versus Worker complex error ≤1e-12. Verify grid and model identity, cancellation, stale responses and rejection at 59,000 response bytes or more. |
| J_006 Qt Conductor Loss Analysis & Result Display | All four coupons, model limitations, SI units, magnitude and phase including undefined phase at zero. Invalidate display and export on change or failure. |
| J_007 Conductor Loss Touchstone Export & End-to-End Verification | Independent .s2p readback, Hz S RI order S11/S21/S12/S22, matching count, frequencies and reference, maximum complex error ≤1e-12. Preserve source and existing destination on failure. |
| J_008 Final Acceptance & J Stage Closure | Verify numerical, Worker, Qt and file evidence on Windows x64, Windows ARM64 and macOS ARM64 per [platform policy](../../AGENTS.md), then reconcile PR, main and checklist. |
