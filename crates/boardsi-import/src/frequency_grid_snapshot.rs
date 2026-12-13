//! Immutable content-bound capture of a materialized F044 frequency grid.
//! This is a runtime-derived snapshot; it is not persisted as a Native extension.
use crate::digest::sha256;
use boardsi_model::{FrequencyGrid, FrequencyGridPoint, FrequencySweepMode};

pub const FREQUENCY_GRID_SNAPSHOT_SCHEMA_VERSION: u16 = 1;
const DOMAIN: &[u8] = b"BoardSI/FrequencyGridSnapshot/v1\0";

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct FrequencyGridSnapshot {
    schema_version: u16,
    grid: FrequencyGrid,
    digest: [u8; 32],
}

impl FrequencyGridSnapshot {
    /// Capture a fully materialized grid and bind every identity/configuration/sample field.
    pub fn capture(grid: FrequencyGrid) -> Self {
        let schema_version = FREQUENCY_GRID_SNAPSHOT_SCHEMA_VERSION;
        let digest = digest_grid(schema_version, &grid);
        Self {
            schema_version,
            grid,
            digest,
        }
    }

    pub fn schema_version(&self) -> u16 {
        self.schema_version
    }
    pub fn grid(&self) -> &FrequencyGrid {
        &self.grid
    }
    pub fn digest(&self) -> [u8; 32] {
        self.digest
    }
    pub fn digest_hex(&self) -> String {
        const HEX: &[u8; 16] = b"0123456789abcdef";
        let mut out = String::with_capacity(64);
        for byte in self.digest {
            out.push(HEX[(byte >> 4) as usize] as char);
            out.push(HEX[(byte & 0x0f) as usize] as char);
        }
        out
    }

    /// Recompute the canonical digest. A mismatch fails closed.
    pub fn verify(&self) -> bool {
        self.schema_version == FREQUENCY_GRID_SNAPSHOT_SCHEMA_VERSION
            && digest_grid(self.schema_version, &self.grid) == self.digest
    }
}

fn digest_grid(schema_version: u16, grid: &FrequencyGrid) -> [u8; 32] {
    let mut bytes = Vec::with_capacity(96 + grid.total_point_count() * 40);
    bytes.extend_from_slice(DOMAIN);
    bytes.extend_from_slice(&schema_version.to_le_bytes());
    bytes.extend_from_slice(&grid.profile_id().to_le_bytes());
    let revision = grid.profile_revision().as_bytes();
    bytes.extend_from_slice(&(revision.len() as u64).to_le_bytes());
    bytes.extend_from_slice(revision);
    bytes.push(match grid.mode() {
        FrequencySweepMode::Linear => 0,
        FrequencySweepMode::Logarithmic => 1,
    });
    bytes.extend_from_slice(&grid.configuration_version().to_le_bytes());
    bytes.extend_from_slice(&grid.algorithm_version().to_le_bytes());
    bytes.extend_from_slice(&grid.rf_point_count().to_le_bytes());
    bytes.push(u8::from(grid.includes_dc()));
    bytes.extend_from_slice(&(grid.total_point_count() as u64).to_le_bytes());
    for point in grid.points() {
        match point {
            FrequencyGridPoint::ExactHz(value) => {
                bytes.push(0);
                bytes.extend_from_slice(&value.numerator().to_le_bytes());
                bytes.extend_from_slice(&value.denominator().to_le_bytes());
            }
            FrequencyGridPoint::LogarithmicHzQ32(value) => {
                bytes.push(1);
                bytes.extend_from_slice(&value.to_le_bytes());
            }
        }
    }
    sha256(&bytes)
}

#[cfg(test)]
mod tests {
    use super::*;
    use boardsi_model::{
        materialize_frequency_grid, FrequencySweepConfiguration, Rational,
        FREQUENCY_SWEEP_GRID_ALGORITHM_VERSION,
    };

    fn grid(revision: &str, stop: i64) -> FrequencyGrid {
        let profile = FrequencySweepConfiguration {
            id: 9,
            revision: revision.into(),
            mode: FrequencySweepMode::Logarithmic,
            start_hz: Rational::integer(1_000_000),
            stop_hz: Rational::integer(stop),
            point_count: 17,
            include_dc: true,
            grid_algorithm_version: FREQUENCY_SWEEP_GRID_ALGORITHM_VERSION,
        };
        materialize_frequency_grid(&profile).unwrap()
    }

    #[test]
    fn identical_grid_has_identical_domain_separated_digest() {
        let a = FrequencyGridSnapshot::capture(grid("r1", 30_000_000_000));
        let b = FrequencyGridSnapshot::capture(grid("r1", 30_000_000_000));
        assert_eq!(a.schema_version(), FREQUENCY_GRID_SNAPSHOT_SCHEMA_VERSION);
        assert_eq!(a.digest(), b.digest());
        assert!(a.verify());
        assert_eq!(a.digest_hex().len(), 64);
    }

    #[test]
    fn profile_revision_and_grid_changes_change_digest() {
        let base = FrequencyGridSnapshot::capture(grid("r1", 30_000_000_000));
        let revision = FrequencyGridSnapshot::capture(grid("r2", 30_000_000_000));
        let stop = FrequencyGridSnapshot::capture(grid("r1", 29_000_000_000));
        assert_ne!(base.digest(), revision.digest());
        assert_ne!(base.digest(), stop.digest());
    }

    #[test]
    fn snapshot_exposes_no_mutable_grid_reference() {
        let snapshot = FrequencyGridSnapshot::capture(grid("r1", 30_000_000_000));
        assert_eq!(snapshot.grid().total_point_count(), 18);
        assert!(snapshot.verify());
    }
}
