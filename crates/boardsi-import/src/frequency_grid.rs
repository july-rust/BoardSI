//! F045 deterministic fixed-frequency grid materialization.
//!
//! Linear samples remain exact Canonical Rational Hz. Logarithmic interior
//! samples use a versioned, platform-independent binary64 algorithm; configured
//! endpoints remain exact Rational values. This is a grid snapshot only, never
//! a Solver result or proof of physical SI correctness.
use crate::digest::sha256;
use boardsi_model::{FrequencySweepConfiguration, FrequencySweepMode, ModelError, Rational};
use std::cmp::Ordering;

pub const FREQUENCY_GRID_MATERIALIZATION_ALGORITHM_VERSION: u16 = 1;
const SNAPSHOT_SCHEMA: &str = "boardsi-frequency-grid-snapshot-v1";
const SNAPSHOT_DOMAIN: &[u8] = b"BoardSI F045 frequency-grid snapshot v1\0";
const LN_2: f64 = std::f64::consts::LN_2;
const SQRT_2: f64 = std::f64::consts::SQRT_2;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum FrequencyGridError {
    InvalidProfile,
    RationalOverflow,
    NonFinite,
    PrecisionCollapse,
    NonMonotonic,
    UnsupportedAlgorithm,
}

impl From<ModelError> for FrequencyGridError {
    fn from(value: ModelError) -> Self {
        match value {
            ModelError::CoordinateOverflow | ModelError::InvalidRational => Self::RationalOverflow,
            ModelError::PrecisionLoss => Self::PrecisionCollapse,
            _ => Self::InvalidProfile,
        }
    }
}

/// A point is either an exact Rational Hz value or a canonical IEEE-754 bit pattern.
/// The latter is used only for interior Logarithmic samples.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum FrequencyGridPoint {
    ExactRational(Rational),
    Binary64 { bits: u64 },
}

impl FrequencyGridPoint {
    pub fn as_f64(self) -> Result<f64, FrequencyGridError> {
        let value = match self {
            Self::ExactRational(value) => value.to_f64()?,
            Self::Binary64 { bits } => f64::from_bits(bits),
        };
        if value.is_finite() {
            Ok(value)
        } else {
            Err(FrequencyGridError::NonFinite)
        }
    }

    /// Stable, locale-independent representation for a compact UI receipt.
    pub fn display_hz(self) -> Result<String, FrequencyGridError> {
        match self {
            Self::ExactRational(value) if value.denominator() == 1 => {
                Ok(value.numerator().to_string())
            }
            Self::ExactRational(value) => {
                Ok(format!("{}/{}", value.numerator(), value.denominator()))
            }
            Self::Binary64 { bits } => {
                let value = f64::from_bits(bits);
                if value.is_finite() && value > 0.0 {
                    Ok(format!("{value:.17e}"))
                } else {
                    Err(FrequencyGridError::NonFinite)
                }
            }
        }
    }
}

/// Owned immutable frequency-grid input. Its fields are private and no mutable
/// access to the sample vector is exposed.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct FrequencyGridSnapshot {
    profile: FrequencySweepConfiguration,
    points: Vec<FrequencyGridPoint>,
    digest: [u8; 32],
}

impl FrequencyGridSnapshot {
    pub fn build(profile: &FrequencySweepConfiguration) -> Result<Self, FrequencyGridError> {
        profile
            .validate()
            .map_err(|_| FrequencyGridError::InvalidProfile)?;
        if profile.grid_algorithm_version == 0 {
            return Err(FrequencyGridError::UnsupportedAlgorithm);
        }

        let mut points = match profile.mode {
            FrequencySweepMode::Linear => linear_points(profile)?,
            FrequencySweepMode::Logarithmic => logarithmic_points(profile)?,
        };

        // F044 Logarithmic DC is a separate zero-Hz point and is deliberately
        // excluded from the configured positive RF Point Count.
        if profile.mode == FrequencySweepMode::Logarithmic && profile.include_dc {
            points.insert(0, FrequencyGridPoint::ExactRational(Rational::integer(0)));
        }

        validate_monotonic(&points)?;
        let digest = snapshot_digest(profile, &points)?;
        Ok(Self {
            profile: profile.clone(),
            points,
            digest,
        })
    }

    pub fn profile(&self) -> &FrequencySweepConfiguration {
        &self.profile
    }

    pub fn points(&self) -> &[FrequencyGridPoint] {
        &self.points
    }

    pub fn sample_count(&self) -> usize {
        self.points.len()
    }

    /// Configured RF points; excludes the separately represented Logarithmic DC.
    pub fn rf_point_count(&self) -> u32 {
        self.profile.point_count
    }

    pub fn sha256(&self) -> [u8; 32] {
        self.digest
    }

    pub fn sha256_hex(&self) -> String {
        hex(&self.digest)
    }

    /// This F045 snapshot is not a complete PCB Run Snapshot.
    pub fn solver_ready(&self) -> bool {
        false
    }

    pub fn point_display_hz(&self, index: usize) -> Option<String> {
        self.points.get(index)?.display_hz().ok()
    }

    pub fn point_hz(&self, index: usize) -> Option<f64> {
        self.points.get(index)?.as_f64().ok()
    }
}

fn linear_points(
    profile: &FrequencySweepConfiguration,
) -> Result<Vec<FrequencyGridPoint>, FrequencyGridError> {
    let intervals = i128::from(profile.point_count - 1);
    let span = profile
        .stop_hz
        .checked_add(profile.start_hz.checked_neg()?)?;
    let mut points = Vec::with_capacity(profile.point_count as usize);

    for index in 0..profile.point_count {
        let value = if index == 0 {
            profile.start_hz
        } else if index + 1 == profile.point_count {
            profile.stop_hz
        } else {
            let fraction = Rational::new(i128::from(index), intervals)?;
            profile.start_hz.checked_add(span.checked_mul(fraction)?)?
        };
        points.push(FrequencyGridPoint::ExactRational(value));
    }
    Ok(points)
}

fn logarithmic_points(
    profile: &FrequencySweepConfiguration,
) -> Result<Vec<FrequencyGridPoint>, FrequencyGridError> {
    let start = profile.start_hz.to_f64()?;
    let stop = profile.stop_hz.to_f64()?;
    // Distinct exact Rational endpoints can collapse to the same binary64
    // value. Such a Logarithmic grid cannot be represented by this algorithm.
    if !start.is_finite() || !stop.is_finite() || start <= 0.0 || stop <= start {
        return Err(FrequencyGridError::PrecisionCollapse);
    }

    let log_start = deterministic_ln(start)?;
    let log_stop = deterministic_ln(stop)?;
    let intervals = f64::from(profile.point_count - 1);
    let mut points = Vec::with_capacity(profile.point_count as usize);

    for index in 0..profile.point_count {
        if index == 0 {
            points.push(FrequencyGridPoint::ExactRational(profile.start_hz));
        } else if index + 1 == profile.point_count {
            points.push(FrequencyGridPoint::ExactRational(profile.stop_hz));
        } else {
            let fraction = rounded_div(f64::from(index), intervals);
            let log_span = rounded_sub(log_stop, log_start);
            let log_offset = rounded_mul(log_span, fraction);
            let logarithm = rounded_add(log_start, log_offset);
            let value = deterministic_exp(logarithm)?;
            if !value.is_finite() || value <= 0.0 {
                return Err(FrequencyGridError::NonFinite);
            }
            points.push(FrequencyGridPoint::Binary64 {
                bits: value.to_bits(),
            });
        }
    }
    Ok(points)
}

// Explicit call boundaries force each IEEE-754 operation to round before
// the next one. This prevents target-specific FMA contraction from changing
// the canonical Logarithmic sample bit patterns.
#[inline(never)]
fn rounded_add(left: f64, right: f64) -> f64 {
    left + right
}

#[inline(never)]
fn rounded_sub(left: f64, right: f64) -> f64 {
    left - right
}

#[inline(never)]
fn rounded_mul(left: f64, right: f64) -> f64 {
    left * right
}

#[inline(never)]
fn rounded_div(left: f64, right: f64) -> f64 {
    left / right
}

/// Deterministic binary64 natural logarithm.
///
/// Range reduction extracts the exponent and a mantissa in [1, sqrt(2)].
/// ln(m) is evaluated with 2 * atanh((m-1)/(m+1)); the odd series is fixed
/// through denominator 39. No platform libm call or fused multiply-add is used.
fn deterministic_ln(value: f64) -> Result<f64, FrequencyGridError> {
    if !value.is_finite() || value <= 0.0 {
        return Err(FrequencyGridError::NonFinite);
    }
    let bits = value.to_bits();
    let exponent_bits = ((bits >> 52) & 0x7ff) as i32;
    if exponent_bits == 0 || exponent_bits == 0x7ff {
        return Err(FrequencyGridError::NonFinite);
    }

    let mut exponent = exponent_bits - 1023;
    let fraction = bits & ((1_u64 << 52) - 1);
    let mut mantissa = f64::from_bits((1023_u64 << 52) | fraction);
    if mantissa > SQRT_2 {
        mantissa = rounded_mul(mantissa, 0.5);
        exponent += 1;
    }

    let z = rounded_div(rounded_sub(mantissa, 1.0), rounded_add(mantissa, 1.0));
    let z_squared = rounded_mul(z, z);
    let mut term = z;
    let mut sum = z;
    for denominator in (3..=39).step_by(2) {
        term = rounded_mul(term, z_squared);
        sum = rounded_add(sum, rounded_div(term, f64::from(denominator)));
    }
    let doubled_sum = rounded_mul(2.0, sum);
    let exponent_term = rounded_mul(f64::from(exponent), LN_2);
    let result = rounded_add(doubled_sum, exponent_term);
    if result.is_finite() {
        Ok(result)
    } else {
        Err(FrequencyGridError::NonFinite)
    }
}

/// Deterministic binary64 exponential.
///
/// The argument is reduced to k*ln(2)+r with |r| <= ln(2)/2. A fixed 20-term
/// Taylor series evaluates exp(r), and the exact power-of-two scale is created
/// directly from IEEE-754 exponent bits.
fn deterministic_exp(value: f64) -> Result<f64, FrequencyGridError> {
    if !value.is_finite() {
        return Err(FrequencyGridError::NonFinite);
    }
    let rounded = rounded_div(value, LN_2).round();
    if !rounded.is_finite() || !(-1022.0..=1023.0).contains(&rounded) {
        return Err(FrequencyGridError::NonFinite);
    }
    let exponent = rounded as i32;
    let exponent_term = rounded_mul(f64::from(exponent), LN_2);
    let remainder = rounded_sub(value, exponent_term);

    let mut term = 1.0;
    let mut sum = 1.0;
    for denominator in 1..=20 {
        let scaled_remainder = rounded_div(remainder, f64::from(denominator));
        term = rounded_mul(term, scaled_remainder);
        sum = rounded_add(sum, term);
    }

    let scale_bits = (exponent + 1023) as u64;
    let scale = f64::from_bits(scale_bits << 52);
    let result = rounded_mul(sum, scale);
    if result.is_finite() && result > 0.0 {
        Ok(result)
    } else {
        Err(FrequencyGridError::NonFinite)
    }
}

fn validate_monotonic(points: &[FrequencyGridPoint]) -> Result<(), FrequencyGridError> {
    if points.len() < 2 {
        return Err(FrequencyGridError::InvalidProfile);
    }
    for pair in points.windows(2) {
        let order = match (pair[0], pair[1]) {
            (FrequencyGridPoint::ExactRational(a), FrequencyGridPoint::ExactRational(b)) => {
                a.checked_cmp(b)?
            }
            (a, b) => a
                .as_f64()?
                .partial_cmp(&b.as_f64()?)
                .ok_or(FrequencyGridError::NonFinite)?,
        };
        if order != Ordering::Less {
            return Err(FrequencyGridError::NonMonotonic);
        }
    }
    Ok(())
}

fn snapshot_digest(
    profile: &FrequencySweepConfiguration,
    points: &[FrequencyGridPoint],
) -> Result<[u8; 32], FrequencyGridError> {
    let mut bytes = Vec::with_capacity(128 + points.len() * 33);
    append_text(&mut bytes, SNAPSHOT_SCHEMA)?;
    bytes.extend_from_slice(&FREQUENCY_GRID_MATERIALIZATION_ALGORITHM_VERSION.to_be_bytes());
    bytes.extend_from_slice(&profile.grid_algorithm_version.to_be_bytes());
    bytes.extend_from_slice(&profile.id.to_be_bytes());
    append_text(&mut bytes, &profile.revision)?;
    bytes.push(match profile.mode {
        FrequencySweepMode::Linear => 0,
        FrequencySweepMode::Logarithmic => 1,
    });
    append_rational(&mut bytes, profile.start_hz);
    append_rational(&mut bytes, profile.stop_hz);
    bytes.extend_from_slice(&profile.point_count.to_be_bytes());
    bytes.push(u8::from(profile.include_dc));
    bytes.extend_from_slice(
        &u32::try_from(points.len())
            .map_err(|_| FrequencyGridError::InvalidProfile)?
            .to_be_bytes(),
    );
    for point in points {
        match point {
            FrequencyGridPoint::ExactRational(value) => {
                bytes.push(0);
                append_rational(&mut bytes, *value);
            }
            FrequencyGridPoint::Binary64 { bits } => {
                bytes.push(1);
                bytes.extend_from_slice(&bits.to_be_bytes());
            }
        }
    }
    let mut domain_separated = Vec::with_capacity(SNAPSHOT_DOMAIN.len() + bytes.len());
    domain_separated.extend_from_slice(SNAPSHOT_DOMAIN);
    domain_separated.extend_from_slice(&bytes);
    Ok(sha256(&domain_separated))
}

fn append_text(bytes: &mut Vec<u8>, value: &str) -> Result<(), FrequencyGridError> {
    let len = u32::try_from(value.len()).map_err(|_| FrequencyGridError::InvalidProfile)?;
    bytes.extend_from_slice(&len.to_be_bytes());
    bytes.extend_from_slice(value.as_bytes());
    Ok(())
}

fn append_rational(bytes: &mut Vec<u8>, value: Rational) {
    bytes.extend_from_slice(&value.numerator().to_be_bytes());
    bytes.extend_from_slice(&value.denominator().to_be_bytes());
}

fn hex(bytes: &[u8]) -> String {
    const DIGITS: &[u8; 16] = b"0123456789abcdef";
    let mut output = String::with_capacity(bytes.len() * 2);
    for byte in bytes {
        output.push(DIGITS[(byte >> 4) as usize] as char);
        output.push(DIGITS[(byte & 0x0f) as usize] as char);
    }
    output
}

#[cfg(test)]
mod tests {
    use super::*;

    fn profile(
        mode: FrequencySweepMode,
        start: Rational,
        stop: Rational,
        count: u32,
        include_dc: bool,
    ) -> FrequencySweepConfiguration {
        FrequencySweepConfiguration {
            id: 7,
            revision: "F045-test-A".into(),
            mode,
            start_hz: start,
            stop_hz: stop,
            point_count: count,
            include_dc,
            grid_algorithm_version: 1,
        }
    }

    #[test]
    fn linear_grid_preserves_fractional_rational_points_and_endpoints() {
        let value = profile(
            FrequencySweepMode::Linear,
            Rational::new(1, 3).unwrap(),
            Rational::new(10, 3).unwrap(),
            4,
            false,
        );
        let grid = FrequencyGridSnapshot::build(&value).unwrap();
        let expected = [
            Rational::new(1, 3).unwrap(),
            Rational::new(4, 3).unwrap(),
            Rational::new(7, 3).unwrap(),
            Rational::new(10, 3).unwrap(),
        ];
        assert_eq!(grid.points().len(), 4);
        for (actual, expected) in grid.points().iter().zip(expected) {
            assert_eq!(*actual, FrequencyGridPoint::ExactRational(expected));
        }
    }

    #[test]
    fn linear_dc_is_the_first_configured_rf_point() {
        let value = profile(
            FrequencySweepMode::Linear,
            Rational::integer(0),
            Rational::integer(30_000_000_000),
            31,
            true,
        );
        let grid = FrequencyGridSnapshot::build(&value).unwrap();
        assert_eq!(grid.rf_point_count(), 31);
        assert_eq!(grid.sample_count(), 31);
        assert_eq!(
            grid.points()[0],
            FrequencyGridPoint::ExactRational(Rational::integer(0))
        );
        assert_eq!(
            grid.points()[30],
            FrequencyGridPoint::ExactRational(Rational::integer(30_000_000_000))
        );
    }

    #[test]
    fn logarithmic_grid_has_exact_endpoints_and_separate_dc() {
        let value = profile(
            FrequencySweepMode::Logarithmic,
            Rational::integer(1_000_000),
            Rational::integer(1_000_000_000),
            4,
            true,
        );
        let grid = FrequencyGridSnapshot::build(&value).unwrap();
        assert_eq!(grid.rf_point_count(), 4);
        assert_eq!(grid.sample_count(), 5);
        assert_eq!(
            grid.points()[0],
            FrequencyGridPoint::ExactRational(Rational::integer(0))
        );
        assert_eq!(
            grid.points()[1],
            FrequencyGridPoint::ExactRational(Rational::integer(1_000_000))
        );
        assert_eq!(
            grid.points()[4],
            FrequencyGridPoint::ExactRational(Rational::integer(1_000_000_000))
        );
        assert!((grid.point_hz(2).unwrap() - 10_000_000.0).abs() < 1e-6);
        assert!((grid.point_hz(3).unwrap() - 100_000_000.0).abs() < 1e-5);
    }

    #[test]
    fn logarithmic_algorithm_matches_fixed_cross_platform_bit_patterns() {
        let value = profile(
            FrequencySweepMode::Logarithmic,
            Rational::integer(1_250_000),
            Rational::integer(30_000_000_000),
            61,
            false,
        );
        let grid = FrequencyGridSnapshot::build(&value).unwrap();
        let expected = [
            (1usize, 0x4136_909d_eed3_22af_u64),
            (7, 0x414e_eee5_a506_274a),
            (15, 0x416d_acd6_8dd4_ae33),
            (30, 0x41a7_15b4_1e9e_e8f4),
            (45, 0x41e1_f541_191a_afc3),
            (59, 0x4217_9ddb_3e9b_e606),
        ];
        for (index, bits) in expected {
            assert_eq!(grid.points()[index], FrequencyGridPoint::Binary64 { bits });
        }
    }

    #[test]
    fn logarithmic_samples_agree_with_independent_high_precision_oracle() {
        // Reference values were independently evaluated at 100 decimal digits.
        let value = profile(
            FrequencySweepMode::Logarithmic,
            Rational::integer(1_250_000),
            Rational::integer(30_000_000_000),
            61,
            false,
        );
        let grid = FrequencyGridSnapshot::build(&value).unwrap();
        let references = [
            (1usize, "1478813.9329091715671352658"),
            (7, "4054475.2892502931484291136"),
            (15, "15558324.4322119583226486082"),
            (30, "193649167.3103708442589632699"),
            (45, "2410285256.8339551887200808656"),
            (59, "25358159782.974699571904236544"),
        ];
        for (index, reference) in references {
            let reference = reference.parse::<f64>().unwrap();
            let actual = grid.point_hz(index).unwrap();
            let relative_error = (actual - reference).abs() / reference;
            assert!(
                relative_error < 5e-15,
                "index={index}, relative_error={relative_error:e}"
            );
        }
    }

    #[test]
    fn logarithmic_binary64_endpoint_collapse_is_rejected() {
        let start = Rational::integer(1_000_000_000);
        let stop = Rational::new(
            100_000_000_000_000_000_000_000_000_001,
            100_000_000_000_000_000_000,
        )
        .unwrap();
        let value = profile(FrequencySweepMode::Logarithmic, start, stop, 3, false);
        assert_eq!(
            FrequencyGridSnapshot::build(&value),
            Err(FrequencyGridError::PrecisionCollapse)
        );
    }

    #[test]
    fn maximum_linear_grid_is_bounded_and_complete() {
        let value = profile(
            FrequencySweepMode::Linear,
            Rational::integer(0),
            Rational::integer(30_000_000_000),
            100_000,
            true,
        );
        let grid = FrequencyGridSnapshot::build(&value).unwrap();
        assert_eq!(grid.sample_count(), 100_000);
        assert_eq!(
            grid.points().first(),
            Some(&FrequencyGridPoint::ExactRational(Rational::integer(0)))
        );
        assert_eq!(
            grid.points().last(),
            Some(&FrequencyGridPoint::ExactRational(Rational::integer(
                30_000_000_000
            )))
        );
    }

    #[test]
    fn snapshot_digest_is_stable_and_binds_profile_revision() {
        let value = profile(
            FrequencySweepMode::Logarithmic,
            Rational::integer(1_000_000),
            Rational::integer(1_000_000_000),
            61,
            false,
        );
        let first = FrequencyGridSnapshot::build(&value).unwrap();
        let second = FrequencyGridSnapshot::build(&value).unwrap();
        assert_eq!(first.sha256(), second.sha256());
        let mut changed_grid = value.clone();
        changed_grid.stop_hz = Rational::integer(2_000_000_000);
        let changed_grid_snapshot = FrequencyGridSnapshot::build(&changed_grid).unwrap();
        assert_ne!(first.sha256(), changed_grid_snapshot.sha256());

        let mut reordered = first.points().to_vec();
        reordered.reverse();
        assert_ne!(snapshot_digest(&value, &reordered).unwrap(), first.sha256());
        assert_eq!(
            validate_monotonic(&reordered),
            Err(FrequencyGridError::NonMonotonic)
        );

        let mut changed = value;
        changed.revision.push_str("-changed");
        let third = FrequencyGridSnapshot::build(&changed).unwrap();
        assert_ne!(first.sha256(), third.sha256());
        assert!(!first.solver_ready());
    }
}
