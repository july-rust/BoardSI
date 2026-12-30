use super::*;
use boardsi_native::{
    cross_section::Structure,
    material_loss::{
        rlgc::{self, Mode},
        scattering, skin, Error, Evidence, Leakage,
    },
    SolverInputHandoff,
};
use std::f64::consts::{PI, TAU};

const MU: f64 = 4e-7 * PI;

// Independent exponential form of coth, safe over the saved AC grids.
// The two planes have equal thickness and conductivity, so widths add.
fn reference(hz: f64, w: f64, t: f64) -> (f64, f64) {
    let dc = 1.0 / (58e6 * w * t);
    if hz == 0.0 {
        return (dc, MU * t / (12.0 * w));
    }
    let u = t * (PI * hz * MU * 58e6).sqrt();
    let e = (-u).exp();
    let scale = dc * u / 2.0 / (1.0 - 2.0 * e * u.cos() + e * e);
    let a = 1.0 - e * e;
    let b = 2.0 * e * u.sin();
    (scale * (a + b), scale * (a - b) / (TAU * hz))
}

pub(super) fn verify(
    path: &std::path::Path,
    input: &SolverInputHandoff,
    kind: Structure,
    request: impl Fn() -> Evidence,
    metal: &skin::Sweep,
) {
    let solution = match kind {
        Stripline => boardsi_native::stripline::solve(input, || false),
        Microstrip { bottom } => boardsi_native::microstrip::solve(input, bottom, || false),
    }
    .unwrap();
    let (_, p) = solution.for_input(input).unwrap();
    let run = |e, mode| scattering::skin_sweep(input, &solution, e, mode, MU);
    let only = Mode::ConductorOnly;
    let uniform = rlgc::sweep(input, &solution, request(), only).unwrap();
    assert_eq!(uniform.permeability_h_per_m, None);
    let mut worst = 0.0_f64;
    for mode in [only, Mode::ConductorAndDielectric] {
        let result = run(request(), mode);
        if mode != only && kind != Stripline {
            assert_eq!(result.unwrap_err(), Error::MixedDielectric);
            continue;
        }
        let response = result.unwrap();
        super::j004::verify(input, &solution, request(), &response);
        super::j005::verify(path, input, kind, p.model, &response);
        let result = response.parameters;
        assert_ne!(result.model, uniform.model);
        assert_eq!(result.permeability_h_per_m, Some(MU));
        assert_eq!(result.mode, mode);
        assert_eq!(result.evidence, request());
        assert_eq!(result.grid_digest, metal.grid_digest);
        assert_eq!(result.band, metal.band);
        assert_eq!(result.points.len(), metal.points.len());
        assert_eq!(result.reference_ohm, 50.0);
        assert_eq!(result.length_m, 0.001);
        let df = *input.model().materials[1].df.value().unwrap();
        for (point, slab) in result.points.iter().zip(&metal.points) {
            let hz = slab.frequency_hz;
            assert_eq!(point.frequency_hz, hz);
            let v = point.rlgc;
            let (rs, ls) = reference(hz, 300e-6, 50e-6);
            let width = if kind == Stripline { 600e-6 } else { 200e-6 };
            let (rr, lr) = reference(hz, width, 35e-6);
            let g = if mode == only {
                0.0
            } else {
                TAU * hz * df * p.c_f_per_m
            };
            assert_eq!(v.r_ohm_per_m, slab.loop_ohm_per_m);
            assert_eq!(v.c_f_per_m, p.c_f_per_m);
            for (actual, expected) in [
                (slab.return_lint_h_per_m, lr),
                (slab.loop_lint_h_per_m, ls + lr),
                (v.r_ohm_per_m, rs + rr),
                (v.l_h_per_m, p.lext_h_per_m + ls + lr),
                (v.g_s_per_m, g),
                (v.c_f_per_m, p.c_f_per_m),
            ] {
                if expected == 0.0 {
                    assert_eq!(actual, 0.0);
                } else {
                    let error = (actual / expected - 1.0).abs();
                    assert!(error <= 1e-9, "{hz} Hz: {actual} vs {expected}");
                    worst = worst.max(error);
                }
            }
        }
    }
    println!(
        "J003 {:?} {kind:?} points={} max_relative={worst:e}",
        p.model,
        metal.points.len()
    );
    let mut stale = request();
    stale.snapshot_digest[0] ^= 1;
    assert_eq!(run(stale, only).unwrap_err(), Error::StaleInput);
    if input.frequency_grid_snapshot().grid().includes_dc() {
        let mut unknown = request();
        unknown.leakage = Leakage::Unknown;
        assert_eq!(run(unknown, only).unwrap_err(), Error::UnsupportedDc);
    }
    assert_eq!(
        scattering::skin_sweep(input, &solution, request(), only, f64::NAN).unwrap_err(),
        Error::InvalidValue
    );
}
