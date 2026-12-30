//! I_004 and J_004. Approximate two-port response on the complete saved RLGC grid.
use super::{rlgc, series, Error, Evidence};
use crate::{lossless::Solution, SolverInputHandoff};
use boardsi_numerics::{max_singular_value, Complex, LineResult, ModelStatus, UniformLine};

#[derive(Debug)]
pub struct Response<'a> {
    pub parameters: rlgc::Sweep<'a>,
    /// Same order as parameters.points. Rows are outgoing ports.
    pub results: Vec<LineResult>,
}

/// Resolve the current capture internally so callers cannot substitute an
/// edited RLGC vector or bypass the DC leakage and material checks.
pub fn sweep<'a>(
    input: &'a SolverInputHandoff,
    solution: &Solution,
    evidence: Evidence,
    mode: rlgc::Mode,
) -> Result<Response<'a>, Error> {
    response(rlgc::sweep(input, solution, evidence, mode)?)
}

/// Convert the full slab sweep using the same port convention and DC
/// limit as the uniform-current model. Never fall back on a rejected grid.
pub fn skin_sweep<'a>(
    input: &'a SolverInputHandoff,
    solution: &Solution,
    evidence: Evidence,
    mode: rlgc::Mode,
    permeability_h_per_m: f64,
) -> Result<Response<'a>, Error> {
    response(rlgc::skin_sweep(
        input,
        solution,
        evidence,
        mode,
        permeability_h_per_m,
    )?)
}

fn response(parameters: rlgc::Sweep<'_>) -> Result<Response<'_>, Error> {
    let results = convert(
        &parameters.points,
        parameters.length_m,
        parameters.reference_ohm,
    )?;
    Ok(Response {
        parameters,
        results,
    })
}

fn convert(
    points: &[rlgc::Point],
    length_m: f64,
    reference_ohm: f64,
) -> Result<Vec<LineResult>, Error> {
    let mut results = Vec::with_capacity(points.len());
    for (index, point) in points.iter().enumerate() {
        let frequency_hz = point.frequency_hz;
        let rlgc = point.rlgc;
        let result = if frequency_hz == 0.0 {
            if index != 0 || rlgc.g_s_per_m != 0.0 {
                return Err(Error::UnsupportedDc);
            }
            let real = series(rlgc.r_ohm_per_m * length_m, reference_ohm)?;
            let s = real.map(|row| row.map(|v| Complex::new(v, 0.0)));
            LineResult {
                frequency_hz,
                zc_ohm: None,
                gamma_per_m: None,
                s,
                model_status: ModelStatus::Approximate,
                passivity_residual: (max_singular_value(s) - 1.0).max(0.0),
                reciprocity_residual: (s[0][1] - s[1][0]).abs(),
            }
        } else {
            UniformLine {
                rlgc,
                length_m,
                reference_ohm,
            }
            .at(frequency_hz)
            .map_err(|cause| Error::Numerical(index, cause))?
        };
        results.push(result);
    }
    Ok(results)
}

#[cfg(test)]
mod tests;
