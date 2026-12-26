//! Audit the actual saved-coupon solves without repeating a field solve.
use boardsi_native::stripline::{Model, Parameters};

pub(super) fn verify(p: &Parameters, bottom: bool) {
    let model = p.model;
    let outer = model == Model::Ph07A;
    let mesh_limit = if outer { 0.02 } else { 0.015 };
    let limit = if outer { 0.03 } else { 0.02 };
    // Independent FVM n=128 reports linked in docs/validation/g005-accuracy.md.
    let (pf, vacuum_pf, z, ns) = match model {
        Model::Ph05 => (111.764461981, 32.8719005825, 55.0319654, 6.15061801),
        Model::Ph06A => (116.862304258, 34.3712659584, 52.6313258, 6.15061801),
        Model::Ph07A => (86.3034973531, 33.6251585682, 61.920282471, 5.343936934),
    };
    let (c, c0, tau) = (pf * 1e-12, vacuum_pf * 1e-12, ns * 1e-9);
    let check = |name: &str, actual: f64, expected: f64, bound: f64| {
        let error = (actual / expected - 1.).abs();
        println!(
            "G005 {model:?} bottom={bottom} {name} SI {actual:e} ref {expected:e} err {error:e} max {bound:e}"
        );
        assert!(actual > 0. && error <= bound, "{model:?} {name}");
    };
    for (mesh, n) in [(&p.coarse, 64), (&p.fine, 128)] {
        assert_eq!((mesh.nx, mesh.nz), (3 * n, n));
        assert!((mesh.dx_m * n as f64 / 0.0008 - 1.).abs() <= 1e-12);
        for (name, f) in [("C", &mesh.dielectric), ("C0", &mesh.vacuum)] {
            let residual = f.residual;
            let mismatch = (f.c_from_conductor_charge_f_per_m / f.c_f_per_m - 1.).abs();
            println!(
                "G005 {model:?} bottom={bottom} n={n} {name} residual {residual:e} mismatch {mismatch:e}"
            );
            assert!((0.0..=1e-8).contains(&residual));
            assert!(mismatch <= 1e-6);
        }
    }
    let fine = p.fine.dielectric.c_f_per_m;
    let vacuum = p.fine.vacuum.c_f_per_m;
    assert_eq!(p.c_f_per_m.to_bits(), fine.to_bits());
    assert_eq!(p.c0_f_per_m.to_bits(), vacuum.to_bits());
    check("mesh-C", fine, p.coarse.dielectric.c_f_per_m, mesh_limit);
    check("mesh-C0", vacuum, p.coarse.vacuum.c_f_per_m, mesh_limit);
    check("C", fine, c, limit);
    check("C0", vacuum, c0, limit);
    check("Z0", p.z0_ohm, z, limit);
    check("tau", p.delay_s_per_m, tau, limit);
    check("delay", p.delay_s, tau * 0.001, limit);
    check("L", p.lext_h_per_m, z * tau, limit);
    let er = if outer { c / c0 } else { 3.4 };
    let er_limit = if outer { limit } else { 0.001 };
    check("er", p.epsilon_effective, er, er_limit);
}
