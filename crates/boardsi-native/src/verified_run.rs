//! F048/F049: verified Native document identity with retained decoded BoardModel.
use crate::{store, GerberDrillEvidence, LoadedBoard, NativeError};
use boardsi_import::frequency_grid_snapshot::FrequencyGridSnapshot;
use boardsi_import::run_configuration_snapshot::{
    RunConfigurationSnapshot, RunConfigurationSnapshotError,
};
use boardsi_model::{materialize_frequency_grid, BoardModel};
use std::path::Path;
use std::sync::Arc;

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
/// Native image. The exact LoadedBoard decoded from the private image is retained
/// alongside the unchanged v2 identity. No public constructor accepts an
/// arbitrary digest, model or previously captured (caller-asserted) Core snapshot.
/// Not a signature, live path lease or solver authorization.
#[derive(Clone)]
pub struct VerifiedRunConfigurationSnapshot {
    snapshot: RunConfigurationSnapshot,
    // Arc makes Clone share the same immutable, already-validated BoardModel.
    // It avoids deep-copying potentially large board geometry.
    loaded: Arc<LoadedBoard>,
}

impl std::fmt::Debug for VerifiedRunConfigurationSnapshot {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        f.debug_struct("VerifiedRunConfigurationSnapshot")
            .field("snapshot", &self.snapshot)
            .field("retained_board_model", &true)
            .finish()
    }
}

// Preserve the pre-F049 equality contract: verified identity is determined by
// the unchanged RunConfigurationSnapshot. The retained model is privately
// constructed from the exact image and its full digest is part of that snapshot.
impl PartialEq for VerifiedRunConfigurationSnapshot {
    fn eq(&self, other: &Self) -> bool {
        self.snapshot == other.snapshot
    }
}

impl Eq for VerifiedRunConfigurationSnapshot {}

impl VerifiedRunConfigurationSnapshot {
    pub fn capture(
        path: impl AsRef<Path>,
        port_configuration_id: u64,
        grid: &FrequencyGridSnapshot,
    ) -> Result<Self, VerifiedRunSnapshotError> {
        let (loaded, digest) =
            store::load_bound(path.as_ref()).map_err(VerifiedRunSnapshotError::Native)?;
        Self::from_loaded(loaded, digest, port_configuration_id, grid)
    }

    /// Capture the persisted sweep from the very same verified Native image.
    /// No independent path load or caller-asserted document digest is used.
    pub fn capture_saved(
        path: impl AsRef<Path>,
        port_configuration_id: u64,
    ) -> Result<Self, VerifiedRunSnapshotError> {
        let (loaded, digest) =
            store::load_bound(path.as_ref()).map_err(VerifiedRunSnapshotError::Native)?;
        let profile = loaded.model().frequency_sweep.as_ref().ok_or(
            VerifiedRunSnapshotError::Configuration(
                RunConfigurationSnapshotError::MissingFrequencySweep,
            ),
        )?;
        let grid = materialize_frequency_grid(profile).map_err(|error| {
            VerifiedRunSnapshotError::Configuration(
                RunConfigurationSnapshotError::InvalidFrequencySweep(error),
            )
        })?;
        let grid = FrequencyGridSnapshot::capture(grid);
        Self::from_loaded(loaded, digest, port_configuration_id, &grid)
    }

    fn from_loaded(
        loaded: LoadedBoard,
        digest: [u8; 32],
        port_configuration_id: u64,
        grid: &FrequencyGridSnapshot,
    ) -> Result<Self, VerifiedRunSnapshotError> {
        let snapshot =
            RunConfigurationSnapshot::capture(loaded.model(), digest, port_configuration_id, grid)
                .map_err(VerifiedRunSnapshotError::Configuration)?;
        Ok(Self {
            snapshot,
            loaded: Arc::new(loaded),
        })
    }

    /// The unchanged v2 snapshot; exposing a reference cannot promote an
    /// independently created Core snapshot into this verified wrapper.
    pub fn snapshot(&self) -> &RunConfigurationSnapshot {
        &self.snapshot
    }

    /// The exact BoardModel decoded from the same private Native image used
    /// to compute the document digest and the bound RunConfigurationSnapshot.
    /// The reference is immutable and remains valid for this wrapper's lifetime.
    pub fn model(&self) -> &BoardModel {
        self.loaded.model()
    }

    /// Preserve the Native reader's read-only disposition.
    pub fn is_read_only(&self) -> bool {
        self.loaded.is_read_only()
    }

    /// Preserve any source-qualified Gerber/Excellon evidence decoded with the
    /// same Native image. This evidence is not inferred from BoardModel geometry.
    pub fn drill_evidence(&self) -> Option<&GerberDrillEvidence> {
        self.loaded.drill_evidence()
    }

    /// Re-read a Native document and compare against this captured selection.
    /// Native/read/invalid-configuration failures remain errors (fail closed).
    /// This does not claim the path remains unchanged after the check returns;
    /// the retained model remains the original captured model if the path changes.
    pub fn verify_against(&self, path: impl AsRef<Path>) -> Result<bool, VerifiedRunSnapshotError> {
        let current = Self::capture(
            path,
            self.snapshot.port_configuration_id(),
            self.snapshot.frequency_grid_snapshot(),
        )?;
        Ok(self == &current)
    }
}
