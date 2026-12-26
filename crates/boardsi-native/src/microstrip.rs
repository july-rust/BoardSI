//! G_004. PH-07 A only. Local +z points from the ground towards exposed air.
pub use crate::lossless::{Error, Mesh, Model, Parameters, Solution};
use crate::{
    cross_section::{Section, Structure},
    SolverInputHandoff,
};
use boardsi_m2_lossless_fem::multilayer_microstrip::{
    extract_microstrip, DielectricLayer, MicrostripCoupon,
};

fn qualify(s: &Section) -> Result<Model, Error> {
    if s.upper.is_some()
        || (s.width_m, s.thickness_m, s.lower.height_m) != (0.00030, 0.00005, 0.00020)
        || (s.domain_height_m, s.half_span_m, s.lower.dk) != (0.00080, 0.00120, 3.4)
    {
        return Err(Error::UnqualifiedSection);
    }
    Ok(Model::Ph07A)
}

fn solve_mesh(s: &Section, _: Model, n: usize) -> Result<Mesh, Error> {
    let coupon = MicrostripCoupon {
        width_m: s.width_m,
        copper_thickness_m: s.thickness_m,
        layers: vec![DielectricLayer {
            height_m: s.lower.height_m,
            epsilon_r: s.lower.dk,
        }],
        mask: None,
        air_epsilon_r: 1.0,
        ..MicrostripCoupon::ph07('A', n, s.half_span_m, s.domain_height_m).map_err(Error::Fem)?
    };
    let r = extract_microstrip(&coupon).map_err(Error::Fem)?;
    for f in [&r.dielectric, &r.vacuum] {
        if !(f.charge_balance_relative <= 1e-6
            && f.ground_charge_c_per_m < 0.
            && f.max_x_reflection_error_v <= 1e-6
            && f.max_pec_potential_error_v <= 1e-12
            && f.max_pec_interior_field_v_per_m <= 1e-6
            && f.max_fringe_ex_v_per_m > 0.)
        {
            return Err(Error::InvalidEvidence);
        }
    }
    Ok(Mesh {
        nx: r.nx,
        nz: r.nz,
        dx_m: r.dx_m,
        dielectric: r.dielectric.evidence,
        vacuum: r.vacuum.evidence,
    })
}

/// Require the specified face. Never retry on the opposite side.
pub fn solve(
    input: &SolverInputHandoff,
    bottom: bool,
    cancelled: impl FnMut() -> bool,
) -> Result<Solution, Error> {
    crate::lossless::solve(
        Structure::Microstrip { bottom },
        qualify,
        solve_mesh,
        input,
        cancelled,
    )
}
