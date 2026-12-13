//! Deterministic materialization of F044 frequency-sweep profiles.
//!
//! Linear samples remain exact Canonical Rational Hz values. Logarithmic
//! samples use deterministic Q32.32 output with Q8.56 internal logarithmic
//! arithmetic. No platform libm transcendental function participates in grid generation.
use crate::{FrequencySweepConfiguration, FrequencySweepMode, ModelError, Rational};

const Q32_ONE: u128 = 1_u128 << 32;
const Q56_ONE: u128 = 1_u128 << 56;
const Q56_ONE_I: i128 = 1_i128 << 56;
pub const FREQUENCY_GRID_MATERIALIZATION_ALGORITHM_VERSION: u16 = 1;
/// Rounded Q8.56 representation of ln(2), fixed by algorithm version 1.
const LN_2_Q56: i128 = 49_946_518_145_322_874;

/// A frequency point retains its canonical representation.
/// Linear and DC values are exact Rational Hz; logarithmic RF points are
/// unsigned Q32.32 Hz (algorithm version 1).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum FrequencyGridPoint {
    ExactHz(Rational),
    LogarithmicHzQ32(u128),
}

impl FrequencyGridPoint {
    /// Convert only at a downstream numerical boundary. The stored value is unchanged.
    pub fn to_f64_hz(self) -> Result<f64, ModelError> {
        match self {
            Self::ExactHz(value) => value.to_f64(),
            Self::LogarithmicHzQ32(value) => {
                let hz = value as f64 / Q32_ONE as f64;
                if hz.is_finite() && hz > 0.0 {
                    Ok(hz)
                } else {
                    Err(ModelError::PrecisionLoss)
                }
            }
        }
    }
}

/// Materialized immutable-by-interface grid. Fields are private; callers can
/// inspect points but cannot mutate the captured configuration or sample list.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct FrequencyGrid {
    profile_id: u64,
    profile_revision: String,
    mode: FrequencySweepMode,
    configuration_version: u16,
    algorithm_version: u16,
    rf_point_count: u32,
    includes_dc: bool,
    points: Vec<FrequencyGridPoint>,
}

impl FrequencyGrid {
    pub fn profile_id(&self) -> u64 {
        self.profile_id
    }
    pub fn profile_revision(&self) -> &str {
        &self.profile_revision
    }
    pub fn mode(&self) -> FrequencySweepMode {
        self.mode
    }
    pub fn configuration_version(&self) -> u16 {
        self.configuration_version
    }
    pub fn algorithm_version(&self) -> u16 {
        self.algorithm_version
    }
    pub fn rf_point_count(&self) -> u32 {
        self.rf_point_count
    }
    pub fn includes_dc(&self) -> bool {
        self.includes_dc
    }
    pub fn total_point_count(&self) -> usize {
        self.points.len()
    }
    pub fn points(&self) -> &[FrequencyGridPoint] {
        &self.points
    }
}

/// Materialize the validated F044 profile without changing its persisted source.
/// Failure is atomic: no partial FrequencyGrid is returned.
pub fn materialize_frequency_grid(
    config: &FrequencySweepConfiguration,
) -> Result<FrequencyGrid, ModelError> {
    config.validate()?;
    let total = usize::try_from(config.point_count)
        .map_err(|_| ModelError::InvalidFrequencySweep)?
        .checked_add(
            if config.mode == FrequencySweepMode::Logarithmic && config.include_dc {
                1
            } else {
                0
            },
        )
        .ok_or(ModelError::InvalidFrequencySweep)?;
    let mut points = Vec::new();
    points
        .try_reserve_exact(total)
        .map_err(|_| ModelError::InvalidFrequencySweep)?;

    match config.mode {
        FrequencySweepMode::Linear => materialize_linear(config, &mut points)?,
        FrequencySweepMode::Logarithmic => materialize_logarithmic(config, &mut points)?,
    }

    if points.len() != total {
        return Err(ModelError::InvalidFrequencySweep);
    }
    Ok(FrequencyGrid {
        profile_id: config.id,
        profile_revision: config.revision.clone(),
        mode: config.mode,
        configuration_version: config.grid_algorithm_version,
        algorithm_version: FREQUENCY_GRID_MATERIALIZATION_ALGORITHM_VERSION,
        rf_point_count: config.point_count,
        includes_dc: config.include_dc,
        points,
    })
}

fn materialize_linear(
    config: &FrequencySweepConfiguration,
    points: &mut Vec<FrequencyGridPoint>,
) -> Result<(), ModelError> {
    let intervals = i128::from(config.point_count - 1);
    let span = config.start_hz.checked_neg()?.checked_add(config.stop_hz)?;
    // F044 validation already proves this exact step is representable.
    let step_denominator = span
        .denominator()
        .checked_mul(intervals)
        .ok_or(ModelError::CoordinateOverflow)?;
    let step = Rational::new(span.numerator(), step_denominator)?;
    for index in 0..config.point_count {
        let value = if index == 0 {
            config.start_hz
        } else if index + 1 == config.point_count {
            config.stop_hz
        } else {
            let offset = step.checked_mul(Rational::integer(index as i64))?;
            config.start_hz.checked_add(offset)?
        };
        points.push(FrequencyGridPoint::ExactHz(value));
    }
    Ok(())
}

fn materialize_logarithmic(
    config: &FrequencySweepConfiguration,
    points: &mut Vec<FrequencyGridPoint>,
) -> Result<(), ModelError> {
    if config.include_dc {
        points.push(FrequencyGridPoint::ExactHz(Rational::integer(0)));
    }
    let start_q = rational_to_q32(config.start_hz)?;
    let stop_q = rational_to_q32(config.stop_hz)?;
    if start_q == 0 || stop_q <= start_q {
        return Err(ModelError::PrecisionLoss);
    }

    let ln_start = ln_rational_q56(config.start_hz)?;
    let ln_stop = ln_rational_q56(config.stop_hz)?;
    let delta = ln_stop
        .checked_sub(ln_start)
        .ok_or(ModelError::CoordinateOverflow)?;
    if delta <= 0 {
        return Err(ModelError::PrecisionLoss);
    }
    let intervals = i128::from(config.point_count - 1);
    let mut previous = 0_u128;
    for index in 0..config.point_count {
        let value = if index == 0 {
            start_q
        } else if index + 1 == config.point_count {
            stop_q
        } else {
            let fraction = delta
                .checked_mul(i128::from(index))
                .ok_or(ModelError::CoordinateOverflow)?
                / intervals;
            let ln_value = ln_start
                .checked_add(fraction)
                .ok_or(ModelError::CoordinateOverflow)?;
            exp_q32(ln_value)?
        };
        if value <= previous || value > stop_q {
            return Err(ModelError::PrecisionLoss);
        }
        if index + 1 != config.point_count && value >= stop_q {
            return Err(ModelError::PrecisionLoss);
        }
        previous = value;
        points.push(if index == 0 || index + 1 == config.point_count {
            // Preserve configured endpoints exactly, not merely as Q32.32 approximations.
            FrequencyGridPoint::ExactHz(if index == 0 {
                config.start_hz
            } else {
                config.stop_hz
            })
        } else {
            FrequencyGridPoint::LogarithmicHzQ32(value)
        });
    }
    Ok(())
}

/// Convert a positive Rational to unsigned Q32.32 using exact binary long division.
/// Truncation is part of algorithm version 1 and is independent of host floating point.
fn rational_to_q32(value: Rational) -> Result<u128, ModelError> {
    if !value.positive() {
        return Err(ModelError::InvalidFrequencySweep);
    }
    let numerator = value.numerator() as u128;
    let denominator = value.denominator() as u128;
    let whole = numerator / denominator;
    let mut remainder = numerator % denominator;
    if whole > (u128::MAX >> 32) {
        return Err(ModelError::PrecisionLoss);
    }
    let mut result = whole << 32;
    for bit in (0..32).rev() {
        // remainder < denominator <= i128::MAX, so doubling fits u128.
        remainder = remainder
            .checked_mul(2)
            .ok_or(ModelError::CoordinateOverflow)?;
        if remainder >= denominator {
            remainder -= denominator;
            result |= 1_u128 << bit;
        }
    }
    if result == 0 {
        Err(ModelError::PrecisionLoss)
    } else {
        Ok(result)
    }
}

fn q56_mul(a: u128, b: u128) -> Result<u128, ModelError> {
    a.checked_mul(b)
        .map(|product| product >> 56)
        .ok_or(ModelError::CoordinateOverflow)
}

/// ln(value) in signed Q8.56, using ln(m)=2(z+z^3/3+...) and
/// value=m*2^exponent, where 1<=m<2. All operations are integer-only.
fn ln_u128_q56(value: u128) -> Result<i128, ModelError> {
    if value == 0 {
        return Err(ModelError::InvalidFrequencySweep);
    }
    let exponent = 127_i32 - value.leading_zeros() as i32;
    let mantissa = if exponent >= 56 {
        value >> (exponent - 56)
    } else {
        value
            .checked_shl((56 - exponent) as u32)
            .ok_or(ModelError::CoordinateOverflow)?
    };
    let mantissa = i128::try_from(mantissa).map_err(|_| ModelError::CoordinateOverflow)?;
    let one = Q56_ONE_I;
    let numerator = (mantissa - one)
        .checked_mul(one)
        .ok_or(ModelError::CoordinateOverflow)?;
    let denominator = mantissa
        .checked_add(one)
        .ok_or(ModelError::CoordinateOverflow)?;
    let z = numerator / denominator;
    let z_u = u128::try_from(z).map_err(|_| ModelError::PrecisionLoss)?;
    let z2 = q56_mul(z_u, z_u)?;
    let mut power = z_u;
    let mut sum = z;
    for odd in (3_i128..=59).step_by(2) {
        power = q56_mul(power, z2)?;
        sum = sum
            .checked_add(i128::try_from(power).map_err(|_| ModelError::CoordinateOverflow)? / odd)
            .ok_or(ModelError::CoordinateOverflow)?;
    }
    sum.checked_mul(2)
        .and_then(|fraction| fraction.checked_add(i128::from(exponent) * LN_2_Q56))
        .ok_or(ModelError::CoordinateOverflow)
}

fn ln_rational_q56(value: Rational) -> Result<i128, ModelError> {
    if !value.positive() {
        return Err(ModelError::InvalidFrequencySweep);
    }
    let numerator =
        u128::try_from(value.numerator()).map_err(|_| ModelError::InvalidFrequencySweep)?;
    let denominator =
        u128::try_from(value.denominator()).map_err(|_| ModelError::InvalidFrequencySweep)?;
    ln_u128_q56(numerator)?
        .checked_sub(ln_u128_q56(denominator)?)
        .ok_or(ModelError::CoordinateOverflow)
}

/// exp(value) in unsigned Q32.32. Range reduction uses Q8.56 ln(2),
/// followed by a 40-term Taylor series on [0, ln(2)); all arithmetic is integer-only.
fn exp_q32(value: i128) -> Result<u128, ModelError> {
    let exponent = value.div_euclid(LN_2_Q56);
    let remainder = value.rem_euclid(LN_2_Q56) as u128;
    let mut term = Q56_ONE;
    let mut sum = Q56_ONE;
    for divisor in 1_u128..=40 {
        term = q56_mul(term, remainder)? / divisor;
        sum = sum
            .checked_add(term)
            .ok_or(ModelError::CoordinateOverflow)?;
    }
    // Restore the binary exponent before converting Q8.56 to Q32.32.
    let shift = exponent
        .checked_sub(24)
        .ok_or(ModelError::CoordinateOverflow)?;
    if shift >= 0 {
        let left = u32::try_from(shift).map_err(|_| ModelError::PrecisionLoss)?;
        if left >= 128 || sum > (u128::MAX >> left) {
            return Err(ModelError::PrecisionLoss);
        }
        Ok(sum << left)
    } else {
        let right = u32::try_from(-shift).map_err(|_| ModelError::PrecisionLoss)?;
        if right >= 128 {
            return Err(ModelError::PrecisionLoss);
        }
        let result = sum >> right;
        if result == 0 {
            Err(ModelError::PrecisionLoss)
        } else {
            Ok(result)
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn profile(
        mode: FrequencySweepMode,
        start: Rational,
        stop: Rational,
        count: u32,
        dc: bool,
    ) -> FrequencySweepConfiguration {
        FrequencySweepConfiguration {
            id: 17,
            revision: "rev-A".into(),
            mode,
            start_hz: start,
            stop_hz: stop,
            point_count: count,
            include_dc: dc,
            grid_algorithm_version: crate::FREQUENCY_SWEEP_GRID_ALGORITHM_VERSION,
        }
    }

    #[test]
    fn ln2_q8_56_constant_is_correctly_rounded() {
        assert_eq!(LN_2_Q56, 49_946_518_145_322_874);
    }

    #[test]
    fn linear_grid_is_exact_and_endpoint_inclusive() {
        let p = profile(
            FrequencySweepMode::Linear,
            Rational::integer(0),
            Rational::integer(10),
            6,
            true,
        );
        let grid = materialize_frequency_grid(&p).unwrap();
        let expected = [0, 2, 4, 6, 8, 10];
        for (point, expected) in grid.points().iter().zip(expected) {
            assert_eq!(
                *point,
                FrequencyGridPoint::ExactHz(Rational::integer(expected))
            );
        }
        assert_eq!(grid.total_point_count(), 6);
    }

    #[test]
    fn linear_grid_preserves_fractional_rational_samples() {
        let p = profile(
            FrequencySweepMode::Linear,
            Rational::new(1, 3).unwrap(),
            Rational::new(10, 3).unwrap(),
            4,
            false,
        );
        let grid = materialize_frequency_grid(&p).unwrap();
        let expected = [
            Rational::new(1, 3).unwrap(),
            Rational::new(4, 3).unwrap(),
            Rational::new(7, 3).unwrap(),
            Rational::new(10, 3).unwrap(),
        ];
        for (point, expected) in grid.points().iter().zip(expected) {
            assert_eq!(*point, FrequencyGridPoint::ExactHz(expected));
        }
    }

    #[test]
    fn logarithmic_grid_matches_decade_reference_and_preserves_endpoints() {
        let p = profile(
            FrequencySweepMode::Logarithmic,
            Rational::integer(1),
            Rational::integer(1000),
            4,
            false,
        );
        let grid = materialize_frequency_grid(&p).unwrap();
        assert_eq!(
            grid.points()[0],
            FrequencyGridPoint::ExactHz(Rational::integer(1))
        );
        assert_eq!(
            grid.points()[3],
            FrequencyGridPoint::ExactHz(Rational::integer(1000))
        );
        let middle: Vec<f64> = grid.points()[1..3]
            .iter()
            .map(|point| point.to_f64_hz().unwrap())
            .collect();
        assert!(
            (middle[0] - 10.0).abs() < 1e-7,
            "first decade point: {}",
            middle[0]
        );
        assert!(
            (middle[1] - 100.0).abs() < 1e-6,
            "second decade point: {}",
            middle[1]
        );
    }

    #[test]
    fn logarithmic_grid_matches_independent_high_precision_reference_vector() {
        // Decimal reference values generated independently at 60-digit precision:
        // f(i)=exp(ln(1000)*i/6), i=1..5.
        let p = profile(
            FrequencySweepMode::Logarithmic,
            Rational::integer(1),
            Rational::integer(1000),
            7,
            false,
        );
        let grid = materialize_frequency_grid(&p).unwrap();
        let reference = [
            3.162_277_660_168_379_f64,
            10.0,
            31.622776601683793,
            100.0,
            316.227_766_016_837_9,
        ];
        for (point, expected) in grid.points()[1..6].iter().zip(reference) {
            let actual = point.to_f64_hz().unwrap();
            assert!(
                (actual - expected).abs() < 1.0e-6,
                "actual={actual:.15}, expected={expected:.15}"
            );
        }
    }

    #[test]
    fn logarithmic_dc_is_separate_from_rf_point_count() {
        let p = profile(
            FrequencySweepMode::Logarithmic,
            Rational::integer(1),
            Rational::integer(100),
            3,
            true,
        );
        let grid = materialize_frequency_grid(&p).unwrap();
        assert_eq!(grid.rf_point_count(), 3);
        assert_eq!(grid.total_point_count(), 4);
        assert_eq!(
            grid.points()[0],
            FrequencyGridPoint::ExactHz(Rational::integer(0))
        );
    }

    #[test]
    fn logarithmic_grid_is_strictly_increasing_and_fails_on_precision_collapse() {
        let p = profile(
            FrequencySweepMode::Logarithmic,
            Rational::integer(1),
            Rational::integer(1_000_000),
            100_000,
            false,
        );
        let grid = materialize_frequency_grid(&p).unwrap();
        assert_eq!(grid.total_point_count(), 100_000);
        let q: Vec<u128> = grid
            .points()
            .iter()
            .map(|point| match point {
                FrequencyGridPoint::ExactHz(value) => rational_to_q32(*value).unwrap(),
                FrequencyGridPoint::LogarithmicHzQ32(value) => *value,
            })
            .collect();
        assert!(q.windows(2).all(|pair| pair[0] < pair[1]));

        let collapsed = profile(
            FrequencySweepMode::Logarithmic,
            Rational::integer(1),
            Rational::new(1_000_000_001, 1_000_000_000).unwrap(),
            100_000,
            false,
        );
        assert_eq!(
            materialize_frequency_grid(&collapsed),
            Err(ModelError::PrecisionLoss)
        );
    }

    #[test]
    fn two_point_grids_and_fractional_logarithmic_endpoints_are_exact() {
        let linear = profile(
            FrequencySweepMode::Linear,
            Rational::new(1, 3).unwrap(),
            Rational::new(10, 3).unwrap(),
            2,
            false,
        );
        let linear_grid = materialize_frequency_grid(&linear).unwrap();
        assert_eq!(linear_grid.total_point_count(), 2);
        assert_eq!(
            linear_grid.points()[0],
            FrequencyGridPoint::ExactHz(Rational::new(1, 3).unwrap())
        );
        assert_eq!(
            linear_grid.points()[1],
            FrequencyGridPoint::ExactHz(Rational::new(10, 3).unwrap())
        );

        let logarithmic = profile(
            FrequencySweepMode::Logarithmic,
            Rational::new(1, 3).unwrap(),
            Rational::new(1000, 3).unwrap(),
            4,
            false,
        );
        let logarithmic_grid = materialize_frequency_grid(&logarithmic).unwrap();
        assert_eq!(
            logarithmic_grid.points()[0],
            FrequencyGridPoint::ExactHz(Rational::new(1, 3).unwrap())
        );
        assert_eq!(
            logarithmic_grid.points()[3],
            FrequencyGridPoint::ExactHz(Rational::new(1000, 3).unwrap())
        );
        let q: Vec<u128> = logarithmic_grid
            .points()
            .iter()
            .map(|point| match point {
                FrequencyGridPoint::ExactHz(value) => rational_to_q32(*value).unwrap(),
                FrequencyGridPoint::LogarithmicHzQ32(value) => *value,
            })
            .collect();
        assert!(q.windows(2).all(|pair| pair[0] < pair[1]));

        let logarithmic_two = profile(
            FrequencySweepMode::Logarithmic,
            Rational::integer(2),
            Rational::integer(200),
            2,
            false,
        );
        let two_grid = materialize_frequency_grid(&logarithmic_two).unwrap();
        assert_eq!(two_grid.total_point_count(), 2);
        assert_eq!(
            two_grid.points()[0],
            FrequencyGridPoint::ExactHz(Rational::integer(2))
        );
        assert_eq!(
            two_grid.points()[1],
            FrequencyGridPoint::ExactHz(Rational::integer(200))
        );
    }

    #[test]
    fn narrow_ghz_logarithmic_sweeps_preserve_sub_hz_spacing() {
        let three = profile(
            FrequencySweepMode::Logarithmic,
            Rational::integer(1_000_000_000),
            Rational::integer(1_000_000_001),
            3,
            false,
        );
        let three_grid = materialize_frequency_grid(&three).unwrap();
        let midpoint = three_grid.points()[1].to_f64_hz().unwrap();
        assert!(
            (midpoint - 1_000_000_000.5).abs() < 1.0e-5,
            "three-point midpoint: {midpoint:.9}"
        );

        let ten = profile(
            FrequencySweepMode::Logarithmic,
            Rational::integer(1_000_000_000),
            Rational::integer(1_000_000_001),
            10,
            false,
        );
        let ten_grid = materialize_frequency_grid(&ten).unwrap();
        assert_eq!(ten_grid.total_point_count(), 10);
        let actual: Vec<f64> = ten_grid
            .points()
            .iter()
            .map(|point| point.to_f64_hz().unwrap())
            .collect();
        for (index, frequency) in actual.iter().enumerate() {
            let expected = 1_000_000_000.0 + index as f64 / 9.0;
            assert!(
                (*frequency - expected).abs() < 1.0e-5,
                "point {index}: actual={frequency:.9}, expected={expected:.9}"
            );
        }
        assert!(actual.windows(2).all(|pair| pair[0] < pair[1]));
    }

    #[test]
    fn logarithmic_grid_rejects_values_outside_q32_32_frequency_range() {
        let below_resolution = profile(
            FrequencySweepMode::Logarithmic,
            Rational::new(1, 1_i128 << 40).unwrap(),
            Rational::integer(1),
            2,
            false,
        );
        assert_eq!(
            materialize_frequency_grid(&below_resolution),
            Err(ModelError::PrecisionLoss)
        );

        let above_range = profile(
            FrequencySweepMode::Logarithmic,
            Rational::integer(1),
            Rational::new(1_i128 << 100, 1).unwrap(),
            2,
            false,
        );
        assert_eq!(
            materialize_frequency_grid(&above_range),
            Err(ModelError::PrecisionLoss)
        );
    }

    #[test]
    fn identical_profile_materializes_identical_grid() {
        let p = profile(
            FrequencySweepMode::Logarithmic,
            Rational::integer(1_000_000),
            Rational::integer(30_000_000_000),
            101,
            true,
        );
        assert_eq!(
            materialize_frequency_grid(&p).unwrap(),
            materialize_frequency_grid(&p).unwrap()
        );
    }
}
