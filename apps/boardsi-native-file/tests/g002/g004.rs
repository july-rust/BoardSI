use super::{capture, coupon, save, Directory};
use boardsi_native::{
    cross_section::Structure,
    microstrip::{solve, Error, Model, Solution},
};

#[test]
fn g004_saved_microstrip_vs_independent_fvm() {
    let dir = Directory::new();
    let mut previous: Option<Solution> = None;
    for bottom in [false, true] {
        let path = dir.0.join(format!("outer-{bottom}.bsi"));
        let mut b = coupon(200, bottom);
        super::h003::configure(&mut b, true, bottom);
        save(&path, &b).unwrap();
        let bytes = std::fs::read(&path).unwrap();
        let input = capture(&path);
        let worker = super::g006::execute(
            &path,
            &input,
            if bottom {
                "microstrip-bottom"
            } else {
                "microstrip-top"
            },
        );
        assert_eq!(bytes, std::fs::read(&path).unwrap());
        std::fs::remove_file(path).unwrap();
        if let Some(old) = previous {
            super::h002::reject_stale(&input, &old);
            assert!(old.for_input(&input).is_none());
        }
        assert!(matches!(
            solve(&input, !bottom, || false),
            Err(Error::Input(_))
        ));
        let result = solve(&input, bottom, || false).unwrap();
        assert_eq!(result.snapshot_digest(), input.snapshot().digest());
        let (s, p) = result.for_input(&input).unwrap();
        assert_eq!(s.structure, Structure::Microstrip { bottom });
        assert_eq!(s.trace, b.traces[0].meta.id);
        assert_eq!(p.model, Model::Ph07A);
        assert_eq!(
            (p.coarse.nx, p.coarse.nz, p.fine.nx, p.fine.nz),
            (192, 64, 384, 128)
        );
        // PH-07 A independent cell-centred FVM, n=128.
        for (name, actual, reference) in [
            ("C", p.c_f_per_m, 86.3034973531e-12),
            ("C0", p.c0_f_per_m, 33.6251585682e-12),
            ("Z0", p.z0_ohm, 61.920282471),
            ("delay/m", p.delay_s_per_m, 5.343936934e-9),
            ("delay", p.delay_s, 5.343936934e-12),
        ] {
            let error = (actual / reference - 1.).abs();
            println!(
                "G004 {bottom} {name} SI {actual:e} expected {reference:e} relative {error:e}"
            );
            assert!(error <= 0.03);
        }
        assert!((p.lext_h_per_m / (p.z0_ohm * p.delay_s_per_m) - 1.).abs() <= 1e-10);
        assert!((p.epsilon_effective - p.c_f_per_m / p.c0_f_per_m).abs() <= 1e-10);
        super::g006::compare(&worker, p);
        super::h002::verify(&input, &result);
        super::h003::verify(&input, &result, &worker["s_parameters"]);
        super::g005::verify(p, bottom);
        previous = Some(result);
    }
}

#[test]
fn g004_rejects_unsupported_and_cancelled() {
    let dir = Directory::new();
    let path = dir.0.join("outer.bsi");
    save(&path, &coupon(200, false)).unwrap();
    let input = capture(&path);
    for stop in [1, 3, 4] {
        let mut i = 0;
        assert_eq!(
            solve(&input, false, || {
                i += 1;
                i == stop
            })
            .unwrap_err(),
            Error::Cancelled
        );
    }
    let mut wide = coupon(200, false);
    wide.traces[0].width_m = super::um(325);
    let path = dir.0.join("wide.bsi");
    save(&path, &wide).unwrap();
    assert_eq!(
        solve(&capture(&path), false, || false).unwrap_err(),
        Error::UnqualifiedSection
    );
    let path = dir.0.join("inner.bsi");
    save(&path, &coupon(375, false)).unwrap();
    let inner = capture(&path);
    assert!(matches!(
        solve(&inner, false, || false),
        Err(Error::Input(_))
    ));
}
