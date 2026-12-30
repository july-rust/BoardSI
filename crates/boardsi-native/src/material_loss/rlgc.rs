//! I_003 and J_003. Frozen-grid synthetic models with a shared dielectric path.
use super::{positive, property, resolve, Error, Evidence};
use crate::{cross_section::Structure, lossless::Solution, SolverInputHandoff};
use boardsi_model::{FrequencyRange, Material};
use boardsi_numerics::Rlgc;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Mode {
    ConductorOnly,
    ConductorAndDielectric,
}

#[derive(Debug)]
pub struct Point {
    pub frequency_hz: f64,
    /// At DC only R enters the series limit. L and C are static parameters.
    pub rlgc: Rlgc,
}

#[derive(Debug)]
pub struct Sweep<'a> {
    pub model: &'static str,
    pub mode: Mode,
    /// Explicit common slab permeability for J, absent for uniform current.
    pub permeability_h_per_m: Option<f64>,
    pub evidence: Evidence,
    pub grid_digest: [u8; 32],
    pub dielectric: &'a Material,
    pub band: FrequencyRange,
    pub reference_ohm: f64,
    pub length_m: f64,
    pub points: Vec<Point>,
}

fn conductance(hz: f64, c: f64, df: f64) -> Result<f64, Error> {
    positive(std::f64::consts::TAU * positive(hz)? * positive(c)? * positive(df)?)
}

/// R is the loop resistance, L is external, C already includes Dk.
/// Only G varies with frequency. Never add conductivity to dielectric loss.
pub fn sweep<'a>(
    input: &'a SolverInputHandoff,
    solution: &Solution,
    evidence: Evidence,
    mode: Mode,
) -> Result<Sweep<'a>, Error> {
    evaluate(input, solution, evidence, mode, None)
}

/// J_003. Use total slab loop resistance and add internal flux exactly once.
/// The permeability assumption applies only to the internal conductor model.
pub fn skin_sweep<'a>(
    input: &'a SolverInputHandoff,
    solution: &Solution,
    evidence: Evidence,
    mode: Mode,
    permeability_h_per_m: f64,
) -> Result<Sweep<'a>, Error> {
    evaluate(
        input,
        solution,
        evidence,
        mode,
        Some(positive(permeability_h_per_m)?),
    )
}

fn evaluate<'a>(
    input: &'a SolverInputHandoff,
    solution: &Solution,
    evidence: Evidence,
    mode: Mode,
    permeability_h_per_m: Option<f64>,
) -> Result<Sweep<'a>, Error> {
    let (section, p) = solution.for_input(input).ok_or(Error::StaleInput)?;
    if evidence.snapshot_digest != solution.snapshot_digest() {
        return Err(Error::StaleInput);
    }
    if evidence.source.trim().is_empty() {
        return Err(Error::MissingEvidence);
    }
    let capture = input.frequency_grid_snapshot();
    let grid = capture.grid();
    let values = resolve(input, section, &evidence)?;
    let band = super::validated_band(values.band, grid, &evidence)?;
    let df = match mode {
        Mode::ConductorOnly => None,
        Mode::ConductorAndDielectric if section.structure == Structure::Stripline => {
            Some(property(&values.dielectric.df, evidence.temperature_c)?)
        }
        _ => return Err(Error::MixedDielectric),
    };
    let c_f_per_m = positive(p.c_f_per_m)?;
    let external = positive(p.lext_h_per_m)?;
    let points = super::map_grid(grid, band, |hz| {
        let g_s_per_m = match df {
            Some(loss) if hz > 0.0 => conductance(hz, c_f_per_m, loss)?,
            _ => 0.0,
        };
        let (r_ohm_per_m, l_h_per_m) = match permeability_h_per_m {
            Some(mu) => {
                let metal = super::skin::point(&values, hz, mu)?;
                (
                    metal.loop_ohm_per_m,
                    positive(external + metal.loop_lint_h_per_m)?,
                )
            }
            None => (values.loop_ohm_per_m, external),
        };
        Ok(Point {
            frequency_hz: hz,
            rlgc: Rlgc {
                r_ohm_per_m,
                l_h_per_m,
                g_s_per_m,
                c_f_per_m,
            },
        })
    })?;
    Ok(Sweep {
        model: match permeability_h_per_m {
            Some(_) => "Approximate symmetric two-face slab RLGC v1",
            None => "Approximate uniform-current RLGC v1",
        },
        permeability_h_per_m,
        mode,
        evidence,
        grid_digest: capture.digest(),
        dielectric: values.dielectric,
        band,
        reference_ohm: values.reference_ohm,
        length_m: positive(section.length_m)?,
        points,
    })
}

#[cfg(test)]
mod tests {
    use super::super::check_hz;
    use super::*;

    #[test]
    fn i003_reference_and_band() {
        let g = conductance(1e9, 100e-12, 0.01).unwrap();
        assert!((g - 0.006_283_185_307_179_586).abs() < 2e-18);
        let band = FrequencyRange {
            min_hz: 1.0,
            max_hz: 30e9,
        };
        for hz in [1.0, 30e9] {
            check_hz(hz, 0.0, band, 1).unwrap();
        }
        for hz in [0.99, 30e9 + 1.0, f64::NAN, f64::INFINITY] {
            assert_eq!(check_hz(hz, 0.0, band, 1), Err(Error::InvalidFrequency(1)));
        }
        for bad in [0.0, -1.0, f64::NAN, f64::INFINITY] {
            assert!(conductance(bad, 1.0, 1.0).is_err());
            assert!(conductance(1.0, bad, 1.0).is_err());
            assert!(conductance(1.0, 1.0, bad).is_err());
        }
    }
}
