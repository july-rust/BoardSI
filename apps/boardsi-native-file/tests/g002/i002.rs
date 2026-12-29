use super::*;
use boardsi_native::material_loss::{dc, Error, Evidence, Leakage};

#[test]
fn i002_saved_material_and_returns() {
    let dir = Directory::new();
    for (n, kind, dual) in [
        (200, Microstrip { bottom: false }, false),
        (375, Stripline, true),
    ] {
        let path = dir.0.join(format!("dc-{n}.bsi"));
        let mut board = coupon(n, false);
        for m in &mut board.materials {
            for p in [&mut m.dk, &mut m.df, &mut m.conductivity_s_per_m] {
                if let Property::Assumed { source, .. } = p {
                    source.temperature_c = Some(23.0);
                }
            }
        }
        save(&path, &board).unwrap();
        let input = capture(&path);
        let section = extract(&input, kind).unwrap();
        let request = || Evidence {
            snapshot_digest: input.snapshot().digest(),
            source: "I002 synthetic coupon revision A".into(),
            temperature_c: 23.0,
            dc_properties_supported: true,
            leakage: Leakage::None,
            lower_width_m: 0.0002,
            upper_width_m: dual.then_some(0.0004),
            parallel_at_both_ends: dual,
        };
        let run = |e| dc(&input, &section, e);
        let result = run(request()).unwrap();
        assert_eq!(result.signal.material, &board.materials[0]);
        assert_eq!(result.dielectric, &board.materials[1]);
        assert_eq!(result.reference_ohm, 50.0);
        // 58 MS/m, areas of 15000, 7000 and optionally 14000 square micrometres.
        let signal = 100.0 / 87.0;
        let ground = 500.0 / 203.0;
        let ret = if dual { ground / 3.0 } else { ground };
        assert!((result.signal.r_ohm_per_m - signal).abs() < 1e-14);
        assert!((result.lower.r_ohm_per_m - ground).abs() < 1e-14);
        assert!((result.return_ohm_per_m - ret).abs() < 1e-14);
        assert!((result.series_ohm - (signal + ret) / 1000.0).abs() < 1e-16);
        for leakage in [Leakage::Finite, Leakage::Unknown] {
            let mut e = request();
            e.leakage = leakage;
            assert_eq!(run(e), Err(Error::UnsupportedDc));
        }
        let mut e = request();
        e.dc_properties_supported = false;
        assert_eq!(run(e), Err(Error::UnsupportedDc));
        let mut e = request();
        e.snapshot_digest[0] ^= 1;
        assert_eq!(run(e), Err(Error::StaleInput));
        let mut e = request();
        e.temperature_c = 24.0;
        assert_eq!(run(e), Err(Error::Temperature));
        let mut e = request();
        e.parallel_at_both_ends = !dual;
        assert_eq!(run(e), Err(Error::ReturnGeometry));
        let mut e = request();
        e.upper_width_m = (!dual).then_some(0.001);
        assert_eq!(run(e), Err(Error::ReturnGeometry));
        let mut e = request();
        e.lower_width_m = 0.01;
        assert_eq!(run(e), Err(Error::ReturnGeometry));
    }
}
