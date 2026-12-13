//! F044 fixed-frequency sweep configuration.
//! This is persisted user intent only; it does not execute or validate a solver.
use crate::Rational;

pub const MAX_FREQUENCY_SWEEP_POINTS: u32 = 100_000;
pub const FREQUENCY_SWEEP_GRID_ALGORITHM_VERSION: u16 = 1;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum FrequencySweepMode {
    Linear,
    Logarithmic,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct FrequencySweepConfiguration {
    pub id: u64,
    pub revision: String,
    pub mode: FrequencySweepMode,
    pub start_hz: Rational,
    pub stop_hz: Rational,
    pub point_count: u32,
    pub include_dc: bool,
    /// Version 1 defines endpoint-inclusive grids. Logarithmic points are
    /// materialized and frozen in a future Run Snapshot, not in this profile.
    pub grid_algorithm_version: u16,
}

impl FrequencySweepConfiguration {
    pub fn validate(&self) -> Result<(), crate::ModelError> {
        if self.id == 0
            || self.revision.trim().is_empty()
            || self.revision.as_bytes().len() > 512
            || !(2..=MAX_FREQUENCY_SWEEP_POINTS).contains(&self.point_count)
            || self.grid_algorithm_version != FREQUENCY_SWEEP_GRID_ALGORITHM_VERSION
            || self.start_hz.numerator() < 0
            || !self.stop_hz.positive()
            || self.stop_hz.checked_cmp(self.start_hz)? != std::cmp::Ordering::Greater
        {
            return Err(crate::ModelError::InvalidFrequencySweep);
        }
        match self.mode {
            FrequencySweepMode::Linear => {
                if self.include_dc != (self.start_hz.numerator() == 0) {
                    return Err(crate::ModelError::InvalidFrequencySweep);
                }
                // The exact linear step must itself fit the Canonical Rational domain.
                let span = self.start_hz.checked_neg()?.checked_add(self.stop_hz)?;
                let intervals = i128::from(self.point_count - 1);
                let denominator = span
                    .denominator()
                    .checked_mul(intervals)
                    .ok_or(crate::ModelError::InvalidFrequencySweep)?;
                Rational::new(span.numerator(), denominator)
                    .map_err(|_| crate::ModelError::InvalidFrequencySweep)?;
            }
            FrequencySweepMode::Logarithmic => {
                if !self.start_hz.positive() {
                    return Err(crate::ModelError::InvalidFrequencySweep);
                }
            }
        }
        Ok(())
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn config(
        mode: FrequencySweepMode,
        start: Rational,
        stop: Rational,
        count: u32,
        dc: bool,
    ) -> FrequencySweepConfiguration {
        FrequencySweepConfiguration {
            id: 1,
            revision: "A".into(),
            mode,
            start_hz: start,
            stop_hz: stop,
            point_count: count,
            include_dc: dc,
            grid_algorithm_version: FREQUENCY_SWEEP_GRID_ALGORITHM_VERSION,
        }
    }

    #[test]
    fn linear_profile_accepts_exact_dc_inclusive_grid() {
        let value = config(
            FrequencySweepMode::Linear,
            Rational::integer(0),
            Rational::integer(30_000_000_000),
            31,
            true,
        );
        assert!(value.validate().is_ok());
    }

    #[test]
    fn logarithmic_profile_keeps_dc_outside_positive_log_grid() {
        let value = config(
            FrequencySweepMode::Logarithmic,
            Rational::integer(1_000_000),
            Rational::integer(30_000_000_000),
            61,
            true,
        );
        assert!(value.validate().is_ok());
    }

    #[test]
    fn invalid_ranges_dc_semantics_and_point_counts_fail_closed() {
        assert!(config(
            FrequencySweepMode::Linear,
            Rational::integer(0),
            Rational::integer(10),
            2,
            false
        )
        .validate()
        .is_err());
        assert!(config(
            FrequencySweepMode::Logarithmic,
            Rational::integer(0),
            Rational::integer(10),
            2,
            true
        )
        .validate()
        .is_err());
        assert!(config(
            FrequencySweepMode::Linear,
            Rational::integer(10),
            Rational::integer(10),
            2,
            false
        )
        .validate()
        .is_err());
        assert!(config(
            FrequencySweepMode::Linear,
            Rational::integer(1),
            Rational::integer(10),
            1,
            false
        )
        .validate()
        .is_err());
        assert!(config(
            FrequencySweepMode::Linear,
            Rational::integer(1),
            Rational::integer(10),
            MAX_FREQUENCY_SWEEP_POINTS + 1,
            false
        )
        .validate()
        .is_err());
    }

    #[test]
    fn unsupported_grid_algorithm_and_empty_revision_fail_closed() {
        let mut value = config(
            FrequencySweepMode::Logarithmic,
            Rational::integer(1),
            Rational::integer(10),
            2,
            false,
        );
        value.grid_algorithm_version += 1;
        assert!(value.validate().is_err());
        value.grid_algorithm_version = FREQUENCY_SWEEP_GRID_ALGORITHM_VERSION;
        value.revision.clear();
        assert!(value.validate().is_err());
    }
}
