//! I_003. Frozen-grid, uniform-current synthetic model. No skin effect or dispersion.
use super::{positive, property, resolve, Error, Evidence, Leakage};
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

fn check_hz(hz: f64, previous: f64, band: FrequencyRange, index: usize) -> Result<(), Error> {
    if !hz.is_finite() || hz <= previous || !(band.min_hz..=band.max_hz).contains(&hz) {
        return Err(Error::InvalidFrequency(index));
    }
    Ok(())
}

/// R is the loop resistance, L is external, C already includes Dk.
/// Only G varies with frequency. Never add conductivity to dielectric loss.
pub fn sweep<'a>(
    input: &'a SolverInputHandoff,
    solution: &Solution,
    evidence: Evidence,
    mode: Mode,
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
    let mut band = values.band;
    band.max_hz = band.max_hz.min(30e9);
    let dc_supported =
        evidence.dc_properties_supported && evidence.leakage == Leakage::None && band.min_hz == 0.0;
    if grid.includes_dc() && !dc_supported {
        return Err(Error::UnsupportedDc);
    }
    let df = match mode {
        Mode::ConductorOnly => None,
        Mode::ConductorAndDielectric if section.structure == Structure::Stripline => {
            Some(property(&values.dielectric.df, evidence.temperature_c)?)
        }
        _ => return Err(Error::MixedDielectric),
    };
    let c_f_per_m = positive(p.c_f_per_m)?;
    let l_h_per_m = positive(p.lext_h_per_m)?;
    let mut points = Vec::with_capacity(grid.points().len());
    let mut previous = -1.0;
    for (index, sample) in grid.points().iter().enumerate() {
        let hz = sample
            .to_f64_hz()
            .map_err(|_| Error::InvalidFrequency(index))?;
        check_hz(hz, previous, band, index)?;
        if (hz == 0.0) != (index == 0 && grid.includes_dc()) {
            return Err(Error::InvalidFrequency(index));
        }
        let g_s_per_m = match df {
            Some(loss) if hz > 0.0 => conductance(hz, c_f_per_m, loss)?,
            _ => 0.0,
        };
        points.push(Point {
            frequency_hz: hz,
            rlgc: Rlgc {
                r_ohm_per_m: values.loop_ohm_per_m,
                l_h_per_m,
                g_s_per_m,
                c_f_per_m,
            },
        });
        previous = hz;
    }
    Ok(Sweep {
        model: "Approximate uniform-current RLGC v1",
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
