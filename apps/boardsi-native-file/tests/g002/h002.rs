//! Reuse the four saved G coupons and their already computed field solutions.
use boardsi_native::{
    s_parameters::{at, Error},
    stripline::Solution,
    SolverInputHandoff,
};

pub(super) fn reject_stale(input: &SolverInputHandoff, old: &Solution) {
    assert_eq!(at(input, old, 1e9).unwrap_err(), Error::StaleInput);
}

pub(super) fn verify(input: &SolverInputHandoff, solution: &Solution) {
    let (_, p) = solution.for_input(input).unwrap();
    let point = at(input, solution, 1e9).unwrap();
    assert_eq!(point.snapshot_digest, input.snapshot().digest());
    assert_eq!(point.reference_ohm, 50.0);
    assert_eq!(point.result.frequency_hz, 1e9);
    let s = point.result.s;
    // ABCD spot check using G impedance and end-to-end delay.
    let (sin, cos) = (std::f64::consts::TAU * 1e9 * p.delay_s).sin_cos();
    let ratio = p.z0_ohm / 50.0;
    let a = 2.0 * cos;
    let b = (ratio + ratio.recip()) * sin;
    let c = (ratio - ratio.recip()) * sin;
    let norm = a * a + b * b;
    for (i, row) in s.iter().enumerate() {
        let reflection = row[i];
        let through = row[1 - i];
        assert!((reflection.re - c * b / norm).hypot(reflection.im - c * a / norm) < 1e-12);
        assert!((through.re - 2.0 * a / norm).hypot(through.im + 2.0 * b / norm) < 1e-12);
    }
    println!("H002 {:?} 1 GHz 50 ohm {s:?}", p.model);
    let dc = at(input, solution, 0.0).unwrap().result.s;
    for (i, row) in dc.iter().enumerate() {
        assert_eq!(row[i].abs(), 0.0);
        assert_eq!((row[1 - i].re, row[1 - i].im), (1.0, 0.0));
    }
    for hz in [-1.0, f64::NAN, f64::INFINITY] {
        assert!(matches!(at(input, solution, hz), Err(Error::Numerical(_))));
    }
}
