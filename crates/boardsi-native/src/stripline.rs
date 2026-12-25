//! G_003. Single-ended, homogeneous, lossless quasi-TEM coupons only.
//! PEC signal at 1 V, planes at 0 V, finite Neumann sides, mu_r = 1.
//! No frequency dependence, internal inductance or measured PCB qualification.
use crate::{
    cross_section::{extract, Extraction, Rejection, Section, Structure},
    SolverInputHandoff,
};
use boardsi_m2_lossless_fem::{
    asymmetric_stripline::{extract_asymmetric, AsymmetricCoupon},
    stripline::{extract_stripline, StriplineCoupon},
    FieldEvidence, EPS0, MU0,
};

#[derive(Debug, PartialEq)]
pub enum Error {
    Input(Rejection),
    UnqualifiedSection,
    Cancelled,
    Fem(String),
    InvalidEvidence,
    MeshConvergence,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Model {
    Ph05,
    Ph06A,
}

#[derive(Debug)]
pub struct Mesh {
    pub nx: usize,
    pub nz: usize,
    pub dx_m: f64,
    pub dielectric: FieldEvidence,
    pub vacuum: FieldEvidence,
}

#[derive(Debug)]
pub struct Parameters {
    pub model: Model,
    pub coarse: Mesh,
    pub fine: Mesh,
    pub c_f_per_m: f64,
    pub c0_f_per_m: f64,
    pub lext_h_per_m: f64,
    pub epsilon_effective: f64,
    pub z0_ohm: f64,
    pub delay_s_per_m: f64,
    pub delay_s: f64,
}

#[derive(Debug)]
pub struct Solution {
    source: Extraction,
    values: Parameters,
}
impl Solution {
    pub fn for_input(&self, current: &SolverInputHandoff) -> Option<(&Section, &Parameters)> {
        self.source.for_input(current).map(|s| (s, &self.values))
    }
    pub fn snapshot_digest(&self) -> [u8; 32] {
        self.source.snapshot_digest()
    }
}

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

fn positive(x: f64) -> bool {
    x.is_finite() && x > 0.
}
fn valid(f: &FieldEvidence) -> bool {
    positive(f.c_f_per_m)
        && positive(f.c_from_conductor_charge_f_per_m)
        && (0.0..=1e-8).contains(&f.residual)
        && (0.0..=1e-6).contains(&f.charge_energy_relative_difference)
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
    };
    if !valid(&mesh.dielectric) || !valid(&mesh.vacuum) {
        return Err(Error::InvalidEvidence);
    }
    Ok(mesh)
}

/// Run one refinement pair per capture, independent of sweep point count.
/// Cancellation is cooperative between complete FEM calls and before publication.
pub fn solve(
    input: &SolverInputHandoff,
    mut cancelled: impl FnMut() -> bool,
) -> Result<Solution, Error> {
    let mut check = || {
        if cancelled() {
            Err(Error::Cancelled)
        } else {
            Ok(())
        }
    };
    check()?;
    let source = extract(input, Structure::Stripline).map_err(Error::Input)?;
    let s = source.for_input(input).ok_or(Error::UnqualifiedSection)?;
    let model = qualify(s)?;
    check()?;
    let coarse = solve_mesh(s, model, 64)?;
    check()?;
    let fine = solve_mesh(s, model, 128)?;
    let c = fine.dielectric.c_f_per_m;
    let c0 = fine.vacuum.c_f_per_m;
    if (c / coarse.dielectric.c_f_per_m - 1.).abs() > 0.015
        || (c0 / coarse.vacuum.c_f_per_m - 1.).abs() > 0.015
    {
        return Err(Error::MeshConvergence);
    }
    let l = MU0 * EPS0 / c0;
    let delay = (l * c).sqrt();
    let total = delay * s.length_m;
    let z = (l / c).sqrt();
    let er = c / c0;
    if ![l, delay, total, z, er].into_iter().all(positive)
        || (er / s.lower.dk - 1.).abs() > 0.001
        || (delay / (MU0 * EPS0 * s.lower.dk).sqrt() - 1.).abs() > 0.001
    {
        return Err(Error::InvalidEvidence);
    }
    check()?;
    Ok(Solution {
        source,
        values: Parameters {
            model,
            coarse,
            fine,
            c_f_per_m: c,
            c0_f_per_m: c0,
            lext_h_per_m: l,
            epsilon_effective: er,
            z0_ohm: z,
            delay_s_per_m: delay,
            delay_s: total,
        },
    })
}
