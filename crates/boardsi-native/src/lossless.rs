//! Capture binding and two-grid checks shared by Native lossless solvers.
use crate::{
    cross_section::{extract, Extraction, Rejection, Section, Structure},
    SolverInputHandoff,
};
use boardsi_m2_lossless_fem::{FieldEvidence, EPS0, MU0};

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
    Ph07A,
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

fn positive(x: f64) -> bool {
    x.is_finite() && x > 0.
}
fn valid(f: &FieldEvidence) -> bool {
    positive(f.c_f_per_m)
        && positive(f.c_from_conductor_charge_f_per_m)
        && (0.0..=1e-8).contains(&f.residual)
        && (0.0..=1e-6).contains(&f.charge_energy_relative_difference)
}

/// Run one refinement pair per capture, independent of sweep point count.
/// Cancellation is cooperative between complete FEM calls and before publication.
pub(crate) fn solve(
    structure: Structure,
    qualify: fn(&Section) -> Result<Model, Error>,
    solve_mesh: fn(&Section, Model, usize) -> Result<Mesh, Error>,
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
    let source = extract(input, structure).map_err(Error::Input)?;
    let s = source.for_input(input).ok_or(Error::UnqualifiedSection)?;
    let model = qualify(s)?;
    check()?;
    let coarse = solve_mesh(s, model, 64)?;
    check()?;
    let fine = solve_mesh(s, model, 128)?;
    let c = fine.dielectric.c_f_per_m;
    let c0 = fine.vacuum.c_f_per_m;
    for mesh in [&coarse, &fine] {
        if !valid(&mesh.dielectric) || !valid(&mesh.vacuum) {
            return Err(Error::InvalidEvidence);
        }
    }
    let limit = match model {
        Model::Ph07A => 0.02,
        Model::Ph05 | Model::Ph06A => 0.015,
    };
    if (c / coarse.dielectric.c_f_per_m - 1.).abs() > limit
        || (c0 / coarse.vacuum.c_f_per_m - 1.).abs() > limit
    {
        return Err(Error::MeshConvergence);
    }
    let l = MU0 * EPS0 / c0;
    let delay = (l * c).sqrt();
    let total = delay * s.length_m;
    let z = (l / c).sqrt();
    let er = c / c0;
    let physical = match model {
        Model::Ph07A => er > 1. && er < s.lower.dk,
        Model::Ph05 | Model::Ph06A => {
            (er / s.lower.dk - 1.).abs() <= 0.001
                && (delay / (MU0 * EPS0 * s.lower.dk).sqrt() - 1.).abs() <= 0.001
        }
    };
    if !physical || ![l, delay, total, z, er].into_iter().all(positive) {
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
