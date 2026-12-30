use super::*;
use boardsi_native::material_loss::{dc, skin, Error, Evidence, Leakage};
use std::f64::consts::PI;

#[test]
fn j002_j003_j004_saved_skin_sweeps() {
    let dir = Directory::new();
    let mu = 4e-7 * PI;
    for (n, bottom, kind, include_dc) in [
        (375, false, Stripline, true),
        (275, false, Stripline, false),
        (200, false, Microstrip { bottom: false }, false),
        (200, true, Microstrip { bottom: true }, true),
    ] {
        let dual = kind == Stripline;
        let path = dir.0.join(format!("skin-{n}-{bottom}.bsi"));
        let mut board = coupon(n, bottom);
        for m in &mut board.materials {
            for p in [&mut m.dk, &mut m.df, &mut m.conductivity_s_per_m] {
                if let Property::Assumed { source, .. } = p {
                    source.temperature_c = Some(23.0);
                }
            }
        }
        h003::configure(&mut board, !dual, include_dc);
        save(&path, &board).unwrap();
        let saved = std::fs::read(&path).unwrap();
        let input = capture(&path);
        let section = extract(&input, kind).unwrap();
        let request = || Evidence {
            snapshot_digest: input.snapshot().digest(),
            source: "J002 synthetic nonmagnetic slab A".into(),
            temperature_c: 23.0,
            dc_properties_supported: include_dc,
            leakage: if include_dc {
                Leakage::None
            } else {
                Leakage::Unknown
            },
            lower_width_m: 0.0002,
            upper_width_m: dual.then_some(0.0004),
            parallel_at_both_ends: dual,
        };
        let run = |e| skin::sweep(&input, &section, e, mu);
        let result = run(request()).unwrap();
        super::j003::verify(&path, &input, kind, request, &result);
        let capture = input.frequency_grid_snapshot();
        assert_eq!(result.grid_digest, capture.digest());
        assert_eq!(result.evidence, request());
        assert_eq!(result.permeability_h_per_m, mu);
        assert_eq!(result.band.max_hz, 30e9);
        assert_eq!(result.points.len(), capture.grid().total_point_count());
        let dc_r = 100.0 / 87.0 + if dual { 500.0 / 609.0 } else { 500.0 / 203.0 };
        for (point, sample) in result.points.iter().zip(capture.grid().points()) {
            let hz = sample.to_f64_hz().unwrap();
            assert_eq!(point.frequency_hz, hz);
            assert_eq!(point.upper.is_some(), dual);
            assert!(point.loop_ohm_per_m >= dc_r * (1.0 - 1e-14));
            if hz == 0.0 {
                let uniform = dc(&input, &section, request()).unwrap();
                assert_eq!(point.loop_ohm_per_m, uniform.loop_ohm_per_m);
                assert_eq!(point.signal.skin_depth_m, None);
            } else {
                let delta = (PI * hz * mu * 58e6).sqrt().recip();
                assert!((point.signal.skin_depth_m.unwrap() / delta - 1.0).abs() < 1e-9);
                assert!(point.loop_ohm_per_m > dc_r);
            }
        }
        let last = result.points.last().unwrap();
        assert_eq!(last.frequency_hz, 30e9);
        let expected = if dual {
            112.97087892092932
        } else {
            188.28479820154888
        };
        assert!((last.loop_ohm_per_m / expected - 1.0).abs() < 1e-9);
        if include_dc {
            let mut e = request();
            e.leakage = Leakage::Unknown;
            assert_eq!(run(e).unwrap_err(), Error::UnsupportedDc);
            let mut e = request();
            e.dc_properties_supported = false;
            assert_eq!(run(e).unwrap_err(), Error::UnsupportedDc);
        }
        let mut e = request();
        e.snapshot_digest[0] ^= 1;
        assert_eq!(run(e).unwrap_err(), Error::StaleInput);
        let mut e = request();
        e.source.clear();
        assert_eq!(run(e).unwrap_err(), Error::MissingEvidence);
        let mut e = request();
        e.temperature_c += 1.0;
        assert_eq!(run(e).unwrap_err(), Error::Temperature);
        let mut e = request();
        e.parallel_at_both_ends = !dual;
        assert_eq!(run(e).unwrap_err(), Error::ReturnGeometry);
        let mut e = request();
        e.lower_width_m = f64::NAN;
        assert_eq!(run(e).unwrap_err(), Error::InvalidValue);
        assert_eq!(
            skin::sweep(&input, &section, request(), 0.0).unwrap_err(),
            Error::InvalidValue
        );
        assert_eq!(saved, std::fs::read(&path).unwrap());
    }
}
