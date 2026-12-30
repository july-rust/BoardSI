use super::*;

const MU: f64 = 4e-7 * PI;

fn reference(hz: f64) -> (Branch, Complex) {
    let rho = 1.0 / 5e7;
    let t = 20e-6;
    let dc = super::super::resistance(rho, 100e-6, t).unwrap();
    slab(hz, MU, rho, t, dc).unwrap()
}

fn relative(actual: f64, expected: f64) -> f64 {
    let error = (actual - expected).abs() / expected;
    assert!(error <= 1e-9, "{actual} vs {expected}, error {error:e}");
    error
}

#[test]
fn j002_frozen_reference() {
    let (dc, z) = reference(0.0);
    assert_eq!(dc.skin_depth_m, None);
    assert_eq!(z.im, 0.0);
    let mut max_r = relative(dc.r_ohm_per_m, 10.0);
    let mut max_depth = 0.0_f64;
    for (hz, um, r) in [
        (1.0, 71176.2543417177, 10.0),
        (1e6, 71.1762543417177, 10.000346338294),
        (1e7, 22.5079079039277, 10.0345830165274),
        (1e9, 2.25079079039277, 44.4245885112667),
        (30e9, 0.410936296041, 243.346720558417),
    ] {
        let (branch, z) = reference(hz);
        max_r = max_r.max(relative(branch.r_ohm_per_m, r));
        max_depth = max_depth.max(relative(branch.skin_depth_m.unwrap(), um * 1e-6));
        relative((z + z).re, 2.0 * r);
        relative((z + parallel(z, z).unwrap()).re, 1.5 * r);
    }
    println!("J002 max_relative_depth={max_depth:e} max_relative_r={max_r:e}");
}

#[test]
fn j002_limits_and_transitions() {
    let dc = reference(0.0).0.r_ohm_per_m;
    assert_eq!(reference(1e-9).0.r_ohm_per_m, dc);
    for i in 0..=2000 {
        let hz = 1e-9 * 3e19_f64.powf(i as f64 / 2000.0);
        let r = reference(hz).0.r_ohm_per_m;
        assert!(r >= dc * (1.0 - f64::EPSILON));
    }
    // Independent q*coth(q) evaluated at 80 decimal digits.
    for (u, r, x) in [
        (0.099999, 1.0000005555332014, 0.0016666330689656748),
        (0.1, 1.0000005555554232, 0.0016666664021164688),
        (39.999, 19.9995, 19.9995),
        (40.0, 20.0, 20.0),
        (1000.0, 500.0, 500.0),
    ] {
        relative(factor(u).re, r);
        relative(factor(u).im, x);
    }
    let low = reference(7.5e9).0;
    let high = reference(30e9).0;
    relative(high.r_ohm_per_m, 2.0 * low.r_ohm_per_m);
    relative(low.skin_depth_m.unwrap(), 2.0 * high.skin_depth_m.unwrap());
}

#[test]
fn j002_unlike_returns() {
    let branch = |width, t| {
        let rho = 1.0 / 58e6;
        let dc = super::super::resistance(rho, width, t).unwrap();
        slab(1e7, MU, rho, t, dc).unwrap().1
    };
    let signal = branch(300e-6, 50e-6);
    let a = branch(200e-6, 35e-6);
    let b = branch(400e-6, 70e-6);
    let ret = parallel(a, b).unwrap();
    relative((signal + ret).re, 2.0709557720050347);
    assert!((ret.re - a.re * b.re / (a.re + b.re)).abs() > 1e-3);
    assert_eq!(parallel(b, a).unwrap(), ret);
}

#[test]
fn j002_invalid_inputs() {
    for bad in [0.0, -1.0, f64::NAN, f64::INFINITY, f64::NEG_INFINITY] {
        if bad != 0.0 {
            assert!(slab(bad, MU, 2e-8, 20e-6, 10.0).is_err());
        }
        assert!(slab(0.0, bad, 2e-8, 20e-6, 10.0).is_err());
        assert!(slab(1.0, MU, bad, 20e-6, 10.0).is_err());
        assert!(slab(1.0, MU, 2e-8, bad, 10.0).is_err());
        assert!(slab(1.0, MU, 2e-8, 20e-6, bad).is_err());
    }
    assert!(slab(30e9, MU, 2e-8, 20e-6, f64::MAX).is_err());
}

#[test]
fn j002_reject_entire_grid() {
    use boardsi_model::{
        materialize_frequency_grid, FrequencySweepConfiguration, FrequencySweepMode, Rational,
        FREQUENCY_SWEEP_GRID_ALGORITHM_VERSION,
    };
    let grid = materialize_frequency_grid(&FrequencySweepConfiguration {
        id: 17,
        revision: "J002".into(),
        mode: FrequencySweepMode::Linear,
        start_hz: Rational::integer(1),
        stop_hz: Rational::integer(30_000_000_001),
        point_count: 3,
        include_dc: false,
        grid_algorithm_version: FREQUENCY_SWEEP_GRID_ALGORITHM_VERSION,
    })
    .unwrap();
    let evidence = Evidence {
        snapshot_digest: [0; 32],
        source: "J002 band check".into(),
        temperature_c: 20.0,
        dc_properties_supported: false,
        leakage: super::super::Leakage::Unknown,
        lower_width_m: 1e-4,
        upper_width_m: None,
        parallel_at_both_ends: false,
    };
    for (limit, index) in [(31e9, 2), (10e9, 1)] {
        let band = validated_band(
            FrequencyRange {
                min_hz: 1.0,
                max_hz: limit,
            },
            &grid,
            &evidence,
        )
        .unwrap();
        assert_eq!(
            map_grid(&grid, band, Ok),
            Err(Error::InvalidFrequency(index))
        );
    }
}

#[test]
fn j003_internal_inductance() {
    let mut worst = 0.0_f64;
    for (hz, nh) in [
        (0.0, 20.943951023932),
        (1.0, 20.943951023932),
        (1e6, 20.9437437757679),
        (1e7, 20.9232584565373),
        (1e9, 7.06838485397949),
        (30e9, 1.29099444873581),
    ] {
        let slab = reference(hz);
        worst = worst.max(relative(slab.0.lint_h_per_m, nh * 1e-9));
        let (_, ret) = parallel_return(hz, slab, slab).unwrap();
        relative(ret, nh * 0.5e-9);
    }
    println!("J003 max_relative_lint={worst:e}");
}

#[test]
fn j003_unequal_return_inductance() {
    // Independent 80-digit q*coth(q) and DC derivative, in nH/m.
    for (hz, nh) in [
        (0.0, 12.461650859239513),
        (1.0, 12.461650859239449),
        (1e6, 12.397293738568082),
        (1e7, 9.276666349418628),
        (30e9, 0.19977637561891006),
    ] {
        let branch = |width, t| {
            let rho = 1.0 / 58e6;
            let dc = super::super::resistance(rho, width, t).unwrap();
            slab(hz, MU, rho, t, dc).unwrap()
        };
        let a = branch(200e-6, 35e-6);
        let b = branch(400e-6, 70e-6);
        for (lower, upper) in [(a, b), (b, a)] {
            let (_, lint) = parallel_return(hz, lower, upper).unwrap();
            relative(lint, nh * 1e-9);
        }
    }
}

#[test]
fn j003_atomic_band_and_interior_failure() {
    use boardsi_model::{
        materialize_frequency_grid, FrequencySweepConfiguration, FrequencySweepMode, Rational,
        FREQUENCY_SWEEP_GRID_ALGORITHM_VERSION,
    };
    let grid = materialize_frequency_grid(&FrequencySweepConfiguration {
        id: 18,
        revision: "J003".into(),
        mode: FrequencySweepMode::Linear,
        start_hz: Rational::integer(1_000_000),
        stop_hz: Rational::integer(30_000_000_000),
        point_count: 3,
        include_dc: false,
        grid_algorithm_version: FREQUENCY_SWEEP_GRID_ALGORITHM_VERSION,
    })
    .unwrap();
    let band = FrequencyRange {
        min_hz: 1e6,
        max_hz: 30e9,
    };
    let valid = map_grid(&grid, band, Ok).unwrap();
    assert_eq!(valid, [1e6, 15_000_500_000.0, 30e9]);
    for (band, index) in [
        (
            FrequencyRange {
                min_hz: 1e6 + 1.0,
                ..band
            },
            0,
        ),
        (
            FrequencyRange {
                max_hz: 30e9 - 1.0,
                ..band
            },
            2,
        ),
    ] {
        assert_eq!(
            map_grid(&grid, band, Ok),
            Err(Error::InvalidFrequency(index))
        );
    }
    let mut visited = Vec::new();
    let failed = map_grid(&grid, band, |hz| {
        visited.push(hz);
        let mu = if hz == valid[1] { f64::NAN } else { MU };
        Ok(slab(hz, mu, 2e-8, 20e-6, 10.0)?.0.lint_h_per_m)
    });
    assert_eq!(failed, Err(Error::InvalidValue));
    assert_eq!(visited, valid[..2]);
}
