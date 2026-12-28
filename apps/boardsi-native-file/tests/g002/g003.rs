use super::{capture, coupon, save, Directory};
use boardsi_native::stripline::{solve, Error, Model, Solution};

#[test]
fn g003_saved_stripline_vs_independent_fvm() {
    let dir = Directory::new();
    let mut previous: Option<Solution> = None;
    // PH-05 and PH-06A independent finite-volume reports, n=128.
    for (gap, model, c, c0, z) in [
        (
            375,
            Model::Ph05,
            111.764461981e-12,
            32.8719005825e-12,
            55.0319654,
        ),
        (
            275,
            Model::Ph06A,
            116.862304258e-12,
            34.3712659584e-12,
            52.6313258,
        ),
    ] {
        let path = dir.0.join(format!("{gap}.bsi"));
        let mut b = coupon(gap, false);
        super::h003::configure(&mut b, false, gap == 375);
        save(&path, &b).unwrap();
        let bytes = std::fs::read(&path).unwrap();
        let input = capture(&path);
        let worker = super::g006::execute(&path, &input, "stripline");
        assert_eq!(bytes, std::fs::read(&path).unwrap());
        std::fs::remove_file(path).unwrap();
        if let Some(old) = previous {
            super::h002::reject_stale(&input, &old);
            assert!(old.for_input(&input).is_none())
        }
        let result = solve(&input, || false).unwrap();
        assert_eq!(result.snapshot_digest(), input.snapshot().digest());
        let (s, p) = result.for_input(&input).unwrap();
        assert_eq!(s.trace, b.traces[0].meta.id);
        assert_eq!(p.model, model);
        assert_eq!(
            (p.coarse.nx, p.coarse.nz, p.fine.nx, p.fine.nz),
            (192, 64, 384, 128)
        );
        for (name, actual, reference, limit) in [
            ("C", p.c_f_per_m, c, 0.02),
            ("C0", p.c0_f_per_m, c0, 0.02),
            ("Z0", p.z0_ohm, z, 0.02),
            ("er", p.epsilon_effective, 3.4, 0.001),
            ("delay/m", p.delay_s_per_m, 6.150618010e-9, 0.001),
            ("delay", p.delay_s, 6.150618010e-12, 0.001),
            ("L", p.lext_h_per_m, p.z0_ohm * p.delay_s_per_m, 1e-12),
        ] {
            let error = (actual / reference - 1.).abs();
            println!(
                "G003 {model:?} {name} SI {actual:e} expected {reference:e} relative {error:e}"
            );
            assert!(error <= limit);
        }
        super::g006::compare(&worker, p);
        super::h002::verify(&input, &result);
        super::h003::verify(&input, &result, &worker["s_parameters"]);
        super::g005::verify(p, false);
        previous = Some(result);
    }
}

#[test]
fn g003_rejects_unsupported_and_cancelled() {
    let dir = Directory::new();
    for gap in [200, 325, 375] {
        let path = dir.0.join(format!("{gap}.bsi"));
        save(&path, &coupon(gap, false)).unwrap();
        let input = capture(&path);
        match gap {
            200 => assert!(matches!(solve(&input, || false), Err(Error::Input(_)))),
            325 => assert_eq!(
                solve(&input, || false).unwrap_err(),
                Error::UnqualifiedSection
            ),
            _ => {
                for stop in [1, 3, 4] {
                    let mut i = 0;
                    assert_eq!(
                        solve(&input, || {
                            i += 1;
                            i == stop
                        })
                        .unwrap_err(),
                        Error::Cancelled
                    );
                }
            }
        }
    }
}
