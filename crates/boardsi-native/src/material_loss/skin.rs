//! J_002 and J_003. Symmetric two-face diffusion in smooth, isolated synthetic slabs.
//! No proximity, edge current, roughness or measured-board qualification.
use super::{map_grid, positive, resolve, validated_band, Conductor, Error, Evidence};
use crate::{cross_section::Extraction, SolverInputHandoff};
use boardsi_model::FrequencyRange;
use boardsi_numerics::Complex;
use std::f64::consts::{PI, TAU};

#[derive(Clone, Copy, Debug)]
pub struct Branch {
    /// None at DC.
    pub skin_depth_m: Option<f64>,
    /// Total resistance, including the uniform-current limit.
    pub r_ohm_per_m: f64,
    /// Internal inductance, including its finite DC limit.
    pub lint_h_per_m: f64,
}

#[derive(Debug)]
pub struct Point {
    pub frequency_hz: f64,
    pub signal: Branch,
    pub lower: Branch,
    pub upper: Option<Branch>,
    pub return_ohm_per_m: f64,
    pub loop_ohm_per_m: f64,
    pub return_lint_h_per_m: f64,
    pub loop_lint_h_per_m: f64,
}

#[derive(Debug)]
pub struct Sweep {
    pub model: &'static str,
    pub evidence: Evidence,
    pub permeability_h_per_m: f64,
    pub grid_digest: [u8; 32],
    pub band: FrequencyRange,
    pub points: Vec<Point>,
}

// q coth(q), q = (1+j)u/2. Keep both components until after return reduction.
fn factor(u: f64) -> Complex {
    if u < 0.1 {
        // Series avoids subtracting nearly equal sinh(u) and sin(u).
        let u2 = u * u;
        let u4 = u2 * u2;
        return Complex::new(
            1.0 + u4 * (1.0 / 180.0 - u4 / 75600.0),
            u2 * (1.0 / 6.0 - u4 / 3780.0),
        );
    }
    if u >= 40.0 {
        // The relative correction is below binary64 precision.
        return Complex::new(u / 2.0, u / 2.0);
    }
    let scale = u / (2.0 * (u.cosh() - u.cos()));
    Complex::new(u.sinh() + u.sin(), u.sinh() - u.sin()) * scale
}

fn slab(hz: f64, mu: f64, rho: f64, thickness: f64, dc: f64) -> Result<(Branch, Complex), Error> {
    positive(mu)?;
    positive(rho)?;
    positive(thickness)?;
    positive(dc)?;
    let (skin_depth_m, z) = if hz == 0.0 {
        (None, Complex::new(dc, 0.0))
    } else {
        let depth = positive(rho.sqrt() / (PI * positive(hz)?).sqrt() / mu.sqrt())?;
        (Some(depth), factor(positive(thickness / depth)?) * dc)
    };
    if !z.is_finite() || z.im < 0.0 {
        return Err(Error::InvalidValue);
    }
    let lint = if hz == 0.0 {
        // Rdc = rho/(w*t), so mu*t/(12*w) needs no second width input.
        mu * thickness / 12.0 * (dc * thickness / rho)
    } else {
        z.im / (TAU * hz)
    };
    Ok((
        Branch {
            skin_depth_m,
            r_ohm_per_m: positive(z.re)?,
            lint_h_per_m: positive(lint)?,
        },
        z,
    ))
}

fn parallel(a: Complex, b: Complex) -> Result<Complex, Error> {
    // Divide by the larger branch first to avoid forming a*b.
    let (small, large) = if a.re <= b.re { (a, b) } else { (b, a) };
    let z = small / (Complex::new(1.0, 0.0) + small / large);
    if !z.is_finite() || z.im < 0.0 {
        return Err(Error::InvalidValue);
    }
    positive(z.re)?;
    Ok(z)
}

fn parallel_return(
    hz: f64,
    (lower, a): (Branch, Complex),
    (upper, b): (Branch, Complex),
) -> Result<(f64, f64), Error> {
    let z = parallel(a, b)?;
    let lint = if hz == 0.0 {
        // Differentiate Za || Zb at DC. Each weight is its DC current fraction.
        lower.lint_h_per_m * (z.re / a.re).powi(2) + upper.lint_h_per_m * (z.re / b.re).powi(2)
    } else {
        z.im / (TAU * hz)
    };
    Ok((z.re, positive(lint)?))
}

pub(super) fn point(values: &super::Resolved, hz: f64, mu: f64) -> Result<Point, Error> {
    let branch = |c: &Conductor| slab(hz, mu, c.rho_ohm_m, c.thickness_m, c.r_ohm_per_m);
    let (signal, _) = branch(&values.signal)?;
    let lower = branch(&values.lower)?;
    let upper = values.upper.as_ref().map(branch).transpose()?;
    let (return_ohm_per_m, return_lint_h_per_m) = match upper {
        Some(other) => parallel_return(hz, lower, other)?,
        None => (lower.0.r_ohm_per_m, lower.0.lint_h_per_m),
    };
    Ok(Point {
        frequency_hz: hz,
        signal,
        lower: lower.0,
        upper: upper.map(|(branch, _)| branch),
        return_ohm_per_m,
        return_lint_h_per_m,
        loop_ohm_per_m: positive(signal.r_ohm_per_m + return_ohm_per_m)?,
        loop_lint_h_per_m: positive(signal.lint_h_per_m + return_lint_h_per_m)?,
    })
}

/// Use one explicit nonmagnetic permeability assumption for all three slabs.
/// The model, evidence (including snapshot), permeability and grid identify the result.
pub fn sweep(
    input: &SolverInputHandoff,
    extraction: &Extraction,
    evidence: Evidence,
    permeability_h_per_m: f64,
) -> Result<Sweep, Error> {
    let section = extraction.for_input(input).ok_or(Error::StaleInput)?;
    if evidence.snapshot_digest != extraction.snapshot_digest() {
        return Err(Error::StaleInput);
    }
    if evidence.source.trim().is_empty() {
        return Err(Error::MissingEvidence);
    }
    let mu = positive(permeability_h_per_m)?;
    let values = resolve(input, section, &evidence)?;
    let capture = input.frequency_grid_snapshot();
    let grid = capture.grid();
    let band = validated_band(values.band, grid, &evidence)?;
    let points = map_grid(grid, band, |hz| point(&values, hz, mu))?;
    Ok(Sweep {
        model: "Approximate symmetric two-face slab v1",
        evidence,
        permeability_h_per_m,
        grid_digest: capture.digest(),
        band,
        points,
    })
}

#[cfg(test)]
mod tests;
