//! G_003. Single-ended, homogeneous, lossless quasi-TEM coupons only.
//! PEC signal at 1 V, planes at 0 V, finite Neumann sides, mu_r = 1.
//! No frequency dependence, internal inductance or measured PCB qualification.
pub use crate::lossless::{Error, Mesh, Model, Parameters, Solution};
use crate::{
    cross_section::{Section, Structure},
    SolverInputHandoff,
};
use boardsi_m2_lossless_fem::{
    asymmetric_stripline::{extract_asymmetric, AsymmetricCoupon},
    stripline::{extract_stripline, StriplineCoupon},
};

fn qualify(s: &Section) -> Result<Model, Error> {
    // G002 already verified exact face alignment. Admit only sections with
    // independent references. Never snap the input to the nominal dimensions.
    let upper = s.upper.as_ref().ok_or(Error::UnqualifiedSection)?;
    if (
        s.width_m,
        s.thickness_m,
        s.domain_height_m,
        s.half_span_m,
        s.lower.dk,
        upper.dk,
    ) != (0.00030, 0.00005, 0.00080, 0.00120, 3.4, 3.4)
    {
        return Err(Error::UnqualifiedSection);
    }
    if (s.lower.height_m, upper.height_m) == (0.000375, 0.000375) {
        Ok(Model::Ph05)
    } else if (s.lower.height_m, upper.height_m) == (0.000275, 0.000475) {
        Ok(Model::Ph06A)
    } else {
        Err(Error::UnqualifiedSection)
    }
}

fn solve_mesh(s: &Section, model: Model, n: usize) -> Result<Mesh, Error> {
    let center = s.lower.height_m + s.thickness_m / 2.;
    let mesh = match model {
        Model::Ph05 => {
            let r = extract_stripline(&StriplineCoupon {
                width_m: s.width_m,
                thickness_m: s.thickness_m,
                ground_separation_m: s.domain_height_m,
                center_z_m: center,
                epsilon_r: s.lower.dk,
                ..StriplineCoupon::ph05(n, s.half_span_m)
            })
            .map_err(Error::Fem)?;
            for f in [&r.dielectric, &r.vacuum] {
                if !(f.charge_balance_relative <= 1e-6
                    && f.ground_asymmetry_relative <= 0.001
                    && f.max_z_reflection_error_v <= 1e-6
                    && f.max_x_reflection_error_v <= 1e-6)
                {
                    return Err(Error::InvalidEvidence);
                }
            }
            Mesh {
                nx: r.nx,
                nz: r.nz,
                dx_m: r.dx_m,
                dielectric: r.dielectric.evidence,
                vacuum: r.vacuum.evidence,
            }
        }
        Model::Ph06A => {
            let r = extract_asymmetric(&AsymmetricCoupon {
                width_m: s.width_m,
                thickness_m: s.thickness_m,
                ground_separation_m: s.domain_height_m,
                center_z_m: center,
                epsilon_bottom: s.lower.dk,
                epsilon_top: s.lower.dk,
                ..AsymmetricCoupon::ph06(n, s.half_span_m)
            })
            .map_err(Error::Fem)?;
            for f in [&r.dielectric, &r.vacuum] {
                if !(f.charge_balance_relative <= 1e-6
                    && f.max_x_reflection_error_v <= 1e-6
                    && f.max_electrode_potential_error_v <= 1e-12
                    && f.max_z_reflection_error_v >= 0.01
                    && f.lower_ground_charge_c_per_m.abs()
                        >= 1.05 * f.upper_ground_charge_c_per_m.abs())
                {
                    return Err(Error::InvalidEvidence);
                }
            }
            Mesh {
                nx: r.nx,
                nz: r.nz,
                dx_m: r.dx_m,
                dielectric: r.dielectric.evidence,
                vacuum: r.vacuum.evidence,
            }
        }
        Model::Ph07A => return Err(Error::UnqualifiedSection),
    };
    Ok(mesh)
}

pub fn solve(
    input: &SolverInputHandoff,
    cancelled: impl FnMut() -> bool,
) -> Result<Solution, Error> {
    crate::lossless::solve(Structure::Stripline, qualify, solve_mesh, input, cancelled)
}
