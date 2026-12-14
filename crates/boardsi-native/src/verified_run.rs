//! F048: verified Native document identity without caller-asserted bytes/model.
use crate::{store, NativeError};
use boardsi_import::frequency_grid_snapshot::FrequencyGridSnapshot;
use boardsi_import::run_configuration_snapshot::{
    RunConfigurationSnapshot, RunConfigurationSnapshotError,
};
use std::path::Path;

#[derive(Debug)]
pub enum VerifiedRunSnapshotError {
    Native(NativeError),
    Configuration(RunConfigurationSnapshotError),
}

impl std::fmt::Display for VerifiedRunSnapshotError {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        match self {
            Self::Native(error) => write!(f, "{error}"),
            Self::Configuration(error) => write!(f, "invalid run configuration: {error:?}"),
        }
    }
}

impl std::error::Error for VerifiedRunSnapshotError {}

/// Proof by construction of the document/model association for the accepted
/// Native image. No public constructor accepts an arbitrary digest, model or
/// previously captured (caller-asserted) Core snapshot.
/// Not a signature, live path lease or solver authorization.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct VerifiedRunConfigurationSnapshot {
    snapshot: RunConfigurationSnapshot,
}

impl VerifiedRunConfigurationSnapshot {
    pub fn capture(
        path: impl AsRef<Path>,
        port_configuration_id: u64,
        grid: &FrequencyGridSnapshot,
    ) -> Result<Self, VerifiedRunSnapshotError> {
        let (loaded, digest) =
            store::load_bound(path.as_ref()).map_err(VerifiedRunSnapshotError::Native)?;
        let snapshot =
            RunConfigurationSnapshot::capture(loaded.model(), digest, port_configuration_id, grid)
                .map_err(VerifiedRunSnapshotError::Configuration)?;
        Ok(Self { snapshot })
    }

    /// The unchanged v2 snapshot; exposing a reference cannot promote an
    /// independently created Core snapshot into this verified wrapper.
    pub fn snapshot(&self) -> &RunConfigurationSnapshot {
        &self.snapshot
    }

    /// Re-read a Native document and compare against this captured selection.
    /// Native/read/invalid-configuration failures remain errors (fail closed).
    /// This does not claim the path remains unchanged after the check returns.
    pub fn verify_against(
        &self,
        path: impl AsRef<Path>,
    ) -> Result<bool, VerifiedRunSnapshotError> {
        let current = Self::capture(
            path,
            self.snapshot.port_configuration_id(),
            self.snapshot.frequency_grid_snapshot(),
        )?;
        Ok(self == &current)
    }
}
