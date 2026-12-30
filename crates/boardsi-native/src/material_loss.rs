//! Approximate material and conductor loss for a saved, isolated coupon.
use crate::cross_section::Extraction;
use crate::{s_parameters, SolverInputHandoff};
use boardsi_model::{FrequencyGrid, FrequencyRange, Material, ObjectId, Property};

#[derive(Debug, PartialEq)]
pub enum Error {
    StaleInput,
    Ports(s_parameters::Error),
    MissingMaterial,
    Temperature,
    UnsupportedDc,
    ReturnGeometry,
    InvalidValue,
    InvalidFrequency(usize),
    MixedDielectric,
    MissingEvidence,
    Numerical(usize, boardsi_numerics::Error),
}

#[derive(Clone, Copy, Debug, PartialEq)]
pub enum Leakage {
    Unknown,
    Finite,
    None,
}

/// Explicit synthetic assumptions for this capture only. Widths refer to
/// lower, then upper plane, in the local orientation of the extraction.
#[derive(Debug, PartialEq)]
pub struct Evidence {
    pub snapshot_digest: [u8; 32],
    pub source: String,
    pub temperature_c: f64,
    pub dc_properties_supported: bool,
    pub leakage: Leakage,
    pub lower_width_m: f64,
    pub upper_width_m: Option<f64>,
    pub parallel_at_both_ends: bool,
}

#[derive(Debug, PartialEq)]
pub struct Conductor<'a> {
    pub layer: &'a ObjectId,
    /// Includes original conductivity (S/m), source, temperature and band.
    pub material: &'a Material,
    pub width_m: f64,
    pub thickness_m: f64,
    pub rho_ohm_m: f64,
    pub r_ohm_per_m: f64,
}

#[derive(Debug, PartialEq)]
pub struct Dc<'a> {
    pub model: &'static str,
    pub evidence: Evidence,
    /// Dk and Df are dimensionless. Neither is a DC leakage model.
    pub dielectric: &'a Material,
    pub signal: Conductor<'a>,
    pub lower: Conductor<'a>,
    pub upper: Option<Conductor<'a>>,
    pub return_ohm_per_m: f64,
    pub loop_ohm_per_m: f64,
    pub series_ohm: f64,
    pub reference_ohm: f64,
    /// Real DC matrix, outgoing rows, incident columns.
    pub s: [[f64; 2]; 2],
}

fn positive(x: f64) -> Result<f64, Error> {
    if x.is_finite() && x > 0.0 {
        Ok(x)
    } else {
        Err(Error::InvalidValue)
    }
}

fn resistance(rho: f64, width: f64, thickness: f64) -> Result<f64, Error> {
    let area = positive(positive(width)? * positive(thickness)?)?;
    positive(positive(rho)? / area)
}

fn series(rs: f64, z: f64) -> Result<[[f64; 2]; 2], Error> {
    let ports = positive(2.0 * positive(z)?)?;
    let denominator = positive(positive(rs)? + ports)?;
    let r = positive(rs / denominator)?;
    let t = positive(ports / denominator)?;
    Ok([[r, t], [t, r]])
}

fn property(p: &Property<f64>, temperature: f64) -> Result<f64, Error> {
    let source = p.source().ok_or(Error::MissingMaterial)?;
    if source.temperature_c != Some(temperature) {
        return Err(Error::Temperature);
    }
    p.value().copied().ok_or(Error::MissingMaterial)
}

fn material<'a>(input: &'a SolverInputHandoff, id: &ObjectId) -> Result<&'a Material, Error> {
    input
        .model()
        .materials
        .iter()
        .find(|m| &m.meta.id == id)
        .ok_or(Error::MissingMaterial)
}

fn conductor<'a>(
    input: &'a SolverInputHandoff,
    id: &ObjectId,
    width_m: f64,
    temperature: f64,
) -> Result<Conductor<'a>, Error> {
    let layer = input
        .model()
        .stackup
        .layers
        .iter()
        .find(|l| &l.meta.id == id)
        .ok_or(Error::MissingMaterial)?;
    let m = material(
        input,
        layer.material.as_ref().ok_or(Error::MissingMaterial)?,
    )?;
    let thickness_m = layer
        .thickness_m
        .value()
        .ok_or(Error::MissingMaterial)?
        .to_f64()
        .map_err(|_| Error::InvalidValue)?;
    let sigma = positive(property(&m.conductivity_s_per_m, temperature)?)?;
    let rho_ohm_m = positive(1.0 / sigma)?;
    Ok(Conductor {
        layer: &layer.meta.id,
        material: m,
        width_m,
        thickness_m,
        rho_ohm_m,
        r_ohm_per_m: resistance(rho_ohm_m, width_m, thickness_m)?,
    })
}

struct Resolved<'a> {
    dielectric: &'a Material,
    signal: Conductor<'a>,
    lower: Conductor<'a>,
    upper: Option<Conductor<'a>>,
    return_ohm_per_m: f64,
    loop_ohm_per_m: f64,
    reference_ohm: f64,
    band: boardsi_model::FrequencyRange,
}

fn resolve<'a>(
    input: &'a SolverInputHandoff,
    section: &crate::cross_section::Section,
    evidence: &Evidence,
) -> Result<Resolved<'a>, Error> {
    let temp = evidence.temperature_c;
    if !temp.is_finite() || temp <= -273.15 {
        return Err(Error::Temperature);
    }
    let reference_ohm = s_parameters::port_reference(input).map_err(Error::Ports)?;
    let dielectric = material(input, &section.lower.material)?;
    positive(property(&dielectric.dk, temp)?)?;
    positive(property(&dielectric.df, temp)?)?;
    let signal = conductor(input, &section.layer, section.width_m, temp)?;
    let plane = |id: &ObjectId, width: f64| {
        if positive(width)? > 2.0 * section.half_span_m {
            return Err(Error::ReturnGeometry);
        }
        conductor(input, id, width, temp)
    };
    let lower = plane(&section.lower.plane, evidence.lower_width_m)?;
    let upper = match (&section.upper, evidence.upper_width_m) {
        (None, None) if !evidence.parallel_at_both_ends => None,
        (Some(gap), Some(w)) if evidence.parallel_at_both_ends => Some(plane(&gap.plane, w)?),
        _ => return Err(Error::ReturnGeometry),
    };
    let a = lower.r_ohm_per_m;
    let return_ohm_per_m = if let Some(other) = &upper {
        let b = other.r_ohm_per_m;
        positive(a.min(b) / (1.0 + a.min(b) / a.max(b)))?
    } else {
        a
    };
    let loop_ohm_per_m = positive(signal.r_ohm_per_m + return_ohm_per_m)?;
    let mut band = section.lower.band;
    for metal in [&signal, &lower].into_iter().chain(upper.iter()) {
        let b = metal
            .material
            .valid_band
            .value()
            .ok_or(Error::MissingMaterial)?;
        band.min_hz = band.min_hz.max(b.min_hz);
        band.max_hz = band.max_hz.min(b.max_hz);
    }
    Ok(Resolved {
        dielectric,
        signal,
        lower,
        upper,
        return_ohm_per_m,
        loop_ohm_per_m,
        reference_ohm,
        band,
    })
}

fn validated_band(
    mut band: FrequencyRange,
    grid: &FrequencyGrid,
    evidence: &Evidence,
) -> Result<FrequencyRange, Error> {
    band.max_hz = band.max_hz.min(30e9);
    let dc_supported =
        evidence.dc_properties_supported && evidence.leakage == Leakage::None && band.min_hz == 0.0;
    if grid.includes_dc() && !dc_supported {
        return Err(Error::UnsupportedDc);
    }
    Ok(band)
}

fn check_hz(hz: f64, previous: f64, band: FrequencyRange, index: usize) -> Result<(), Error> {
    if !hz.is_finite() || hz <= previous || !(band.min_hz..=band.max_hz).contains(&hz) {
        return Err(Error::InvalidFrequency(index));
    }
    Ok(())
}

// Both models evaluate the complete frozen grid or return an error.
fn map_grid<T>(
    grid: &FrequencyGrid,
    band: FrequencyRange,
    mut at: impl FnMut(f64) -> Result<T, Error>,
) -> Result<Vec<T>, Error> {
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
        points.push(at(hz)?);
        previous = hz;
    }
    Ok(points)
}

pub mod rlgc;
pub mod scattering;
pub mod skin;

/// Evaluate only the explicit DC limit. Never fall back to lossless through.
pub fn dc<'a>(
    input: &'a SolverInputHandoff,
    extraction: &Extraction,
    evidence: Evidence,
) -> Result<Dc<'a>, Error> {
    let section = extraction.for_input(input).ok_or(Error::StaleInput)?;
    if evidence.snapshot_digest != extraction.snapshot_digest() {
        return Err(Error::StaleInput);
    }
    if !evidence.dc_properties_supported
        || evidence.leakage != Leakage::None
        || evidence.source.trim().is_empty()
    {
        return Err(Error::UnsupportedDc);
    }
    let Resolved {
        dielectric,
        signal,
        lower,
        upper,
        return_ohm_per_m,
        loop_ohm_per_m,
        reference_ohm,
        band,
    } = resolve(input, section, &evidence)?;
    if band.min_hz != 0.0 {
        return Err(Error::UnsupportedDc);
    }
    let series_ohm = positive(section.length_m * loop_ohm_per_m)?;
    Ok(Dc {
        model: "Approximate uniform-current DC v1",
        evidence,
        dielectric,
        signal,
        lower,
        upper,
        return_ohm_per_m,
        loop_ohm_per_m,
        series_ohm,
        reference_ohm,
        s: series(series_ohm, reference_ohm)?,
    })
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn i002_series_reference() {
        let missing = property(&Property::Missing, 23.0);
        assert_eq!(missing, Err(Error::MissingMaterial));
        let r = resistance(1.0 / 5e7, 100e-6, 20e-6).unwrap();
        assert!((r - 10.0).abs() < 1e-14);
        let s = series((r + r) * 0.1, 50.0).unwrap();
        assert!((s[0][0] - 1.0 / 51.0).abs() < 1e-15);
        assert!((s[1][0] - 50.0 / 51.0).abs() < 1e-15);
        assert_eq!(s[0], [s[1][1], s[1][0]]);
        for bad in [0.0, -1.0, f64::NAN, f64::INFINITY] {
            assert!(resistance(bad, 1.0, 1.0).is_err());
            assert!(resistance(1.0, bad, 1.0).is_err());
            assert!(resistance(1.0, 1.0, bad).is_err());
            assert!(series(bad, 50.0).is_err());
            assert!(series(1.0, bad).is_err());
        }
    }
}
