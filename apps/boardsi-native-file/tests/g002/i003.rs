use super::*;
use boardsi_native::material_loss::{
    rlgc::{sweep, Mode},
    scattering, Error, Evidence, Leakage,
};

#[test]
fn i003_saved_rlgc() {
    let dir = Directory::new();
    for (n, dual) in [(200, false), (375, true)] {
        let path = dir.0.join(format!("rlgc-{n}.bsi"));
        let mut board = coupon(n, false);
        for m in &mut board.materials {
            for p in [&mut m.dk, &mut m.df, &mut m.conductivity_s_per_m] {
                if let Property::Assumed { source, .. } = p {
                    source.temperature_c = Some(23.0);
                }
            }
        }
        h003::configure(&mut board, !dual, dual);
        save(&path, &board).unwrap();
        let input = capture(&path);
        let request = || Evidence {
            snapshot_digest: input.snapshot().digest(),
            source: "I003 synthetic coupon revision A".into(),
            temperature_c: 23.0,
            dc_properties_supported: dual,
            leakage: Leakage::None,
            lower_width_m: 0.0002,
            upper_width_m: dual.then_some(0.0004),
            parallel_at_both_ends: dual,
        };
        let solution = if dual {
            boardsi_native::stripline::solve(&input, || false).unwrap()
        } else {
            boardsi_native::microstrip::solve(&input, false, || false).unwrap()
        };
        let (_, p) = solution.for_input(&input).unwrap();
        let grid = input.frequency_grid_snapshot();
        let run = |e, mode| sweep(&input, &solution, e, mode);
        let metal = run(request(), Mode::ConductorOnly).unwrap();
        assert_eq!(metal.grid_digest, grid.digest());
        assert_eq!(metal.points.len(), grid.grid().total_point_count());
        let ground = if dual { 500.0 / 609.0 } else { 500.0 / 203.0 };
        for (sample, point) in grid.grid().points().iter().zip(&metal.points) {
            assert_eq!(point.frequency_hz, sample.to_f64_hz().unwrap());
            let v = point.rlgc;
            assert!((v.r_ohm_per_m - (100.0 / 87.0 + ground)).abs() < 1e-14);
            assert_eq!(v.l_h_per_m, p.lext_h_per_m);
            assert_eq!(v.c_f_per_m, p.c_f_per_m);
            assert_eq!(v.g_s_per_m, 0.0);
        }
        let mode = if dual {
            Mode::ConductorAndDielectric
        } else {
            Mode::ConductorOnly
        };
        let response = scattering::sweep(&input, &solution, request(), mode).unwrap();
        i005::verify(&path, &input, &response, dual);
        assert_eq!(response.parameters.grid_digest, grid.digest());
        assert_eq!(response.results.len(), metal.points.len());
        for (sample, result) in metal.points.iter().zip(&response.results) {
            assert_eq!(result.frequency_hz, sample.frequency_hz);
            assert!(result.passivity_residual <= 1e-6);
            assert!(result.reciprocity_residual <= 1e-6);
            let s = result.s;
            assert!(s[0][0].abs().powi(2) + s[1][0].abs().powi(2) < 1.0);
            if sample.frequency_hz == 0.0 {
                let rs = sample.rlgc.r_ohm_per_m * metal.length_m;
                let expected = rs / (rs + 2.0 * metal.reference_ohm);
                assert!((s[0][0].re - expected).abs() < 1e-14);
                assert!(result.zc_ohm.is_none());
            } else {
                assert!(result.gamma_per_m.unwrap().re > 0.0);
            }
        }
        let mut stale = request();
        stale.snapshot_digest[0] ^= 1;
        assert_eq!(
            run(stale, Mode::ConductorOnly).unwrap_err(),
            Error::StaleInput
        );
        let both = run(request(), Mode::ConductorAndDielectric);
        if !dual {
            assert_eq!(both.unwrap_err(), Error::MixedDielectric);
            continue;
        }
        let full = both.unwrap();
        let df = *board.materials[1].df.value().unwrap();
        assert_eq!(full.points.len(), metal.points.len());
        assert_eq!(full.points.last().unwrap().frequency_hz, 30e9);
        for (a, b) in full.points.iter().zip(&metal.points) {
            assert_eq!(a.frequency_hz, b.frequency_hz);
            assert_eq!(a.rlgc.r_ohm_per_m, b.rlgc.r_ohm_per_m);
            assert_eq!(a.rlgc.l_h_per_m, b.rlgc.l_h_per_m);
            assert_eq!(a.rlgc.c_f_per_m, b.rlgc.c_f_per_m);
            let target = df * p.c_f_per_m * a.frequency_hz * std::f64::consts::TAU;
            assert!((a.rlgc.g_s_per_m - target).abs() <= target * 1e-14);
        }
        let mut unknown = request();
        unknown.leakage = Leakage::Unknown;
        assert_eq!(
            scattering::sweep(&input, &solution, unknown, mode).unwrap_err(),
            Error::UnsupportedDc
        );

        // Make a valid sweep that fits the allocation guard but not the wire.
        use sha2::{Digest, Sha256};
        board.frequency_sweep.as_mut().unwrap().point_count = 301;
        let large = dir.0.join("large.bsi");
        save(&large, &board).unwrap();
        let saved = std::fs::read(&large).unwrap();
        let sha = format!("{:x}", Sha256::digest(&saved));
        let large_input = capture(&large);
        let snapshot = large_input.snapshot();
        for (action, code) in [
            ("execute-lossy", "BSI_I005_OUTPUT_LIMIT"),
            ("execute-conductor-loss", "BSI_J005_OUTPUT_LIMIT"),
        ] {
            let mut cmd = g006::request(
                action,
                &large,
                &large_input,
                &sha,
                snapshot.frequency_profile_revision(),
                "stripline",
            );
            cmd.arg(snapshot.digest_hex())
                .args(["b010", "combined", "synthetic", "23", "true"])
                .args(["none", "0.0002", "0.0004", "true"]);
            if action == "execute-conductor-loss" {
                cmd.arg("1.2566370614359173e-6");
            }
            let out = cmd.output().unwrap();
            assert!(!out.status.success() && out.stdout.is_empty());
            assert!(String::from_utf8_lossy(&out.stderr).contains(code));
        }
        assert_eq!(saved, std::fs::read(large).unwrap());
    }
}
