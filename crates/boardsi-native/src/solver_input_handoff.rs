//! F052: immutable in-process handoff of a verified Native capture.
//! This is an input boundary, not a solver readiness or execution authorization.
use crate::{GerberDrillEvidence, VerifiedRunConfigurationSnapshot};
use boardsi_import::frequency_grid_snapshot::FrequencyGridSnapshot;
use boardsi_import::run_configuration_snapshot::RunConfigurationSnapshot;
use boardsi_model::{BoardModel, PortConfiguration, SignalDefinition};
use std::sync::Arc;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum SolverInputHandoffError {
    SnapshotIntegrity,
    MissingPort,
    MissingSignal,
}

impl std::fmt::Display for SolverInputHandoffError {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        write!(f, "invalid verified solver input handoff: {self:?}")
    }
}

impl std::error::Error for SolverInputHandoffError {}

/// Historical, immutable input data. The private verified wrapper establishes
/// the same-image association between the model and all snapshot identities.
/// Clones share the complete capture, including the retained model and grid.
///
/// A Core snapshot alone is not evidence of Native document/model association:
///
/// ```compile_fail
/// use boardsi_import::run_configuration_snapshot::RunConfigurationSnapshot;
/// use boardsi_native::SolverInputHandoff;
/// fn unverified(snapshot: RunConfigurationSnapshot) {
///     let _ = SolverInputHandoff::from_verified(snapshot);
/// }
/// ```
///
/// An independently supplied model is not a verified capture:
///
/// ```compile_fail
/// use boardsi_model::BoardModel;
/// use boardsi_native::SolverInputHandoff;
/// fn unverified(model: BoardModel) {
///     let _ = SolverInputHandoff::from_verified(model);
/// }
/// ```
///
/// No mutable model access is exposed:
///
/// ```compile_fail
/// use boardsi_native::SolverInputHandoff;
/// fn modify(input: &mut SolverInputHandoff) {
///     input.model().traces.clear();
/// }
/// ```
#[derive(Clone, Debug)]
pub struct SolverInputHandoff {
    verified: Arc<VerifiedRunConfigurationSnapshot>,
}

impl SolverInputHandoff {
    /// Consume a verified capture without reopening the source or copying its
    /// geometry/grid. Verify the existing digest; the model/digest association
    /// is guaranteed by the immutable, privately constructed verified type.
    /// No full-model rehash or re-materialization is necessary here.
    pub fn from_verified(
        verified: VerifiedRunConfigurationSnapshot,
    ) -> Result<Self, SolverInputHandoffError> {
        let snapshot = verified.snapshot();
        if !snapshot.verify() {
            return Err(SolverInputHandoffError::SnapshotIntegrity);
        }
        let model = verified.model();
        let port = model
            .port_configurations
            .get(snapshot.port_configuration_id())
            .ok_or(SolverInputHandoffError::MissingPort)?;
        if port.signal_definition_id != snapshot.signal_definition_id()
            || !model
                .signal_definitions
                .iter()
                .any(|signal| signal.id == snapshot.signal_definition_id())
        {
            return Err(SolverInputHandoffError::MissingSignal);
        }
        Ok(Self {
            verified: Arc::new(verified),
        })
    }

    /// Exact retained model: includes references, materials and stackup.
    pub fn model(&self) -> &BoardModel {
        self.verified.model()
    }

    /// All original identity digests, schema versions and NOT_RUN states.
    pub fn snapshot(&self) -> &RunConfigurationSnapshot {
        self.verified.snapshot()
    }

    /// Selected port record. The constructor verifies its presence.
    pub fn port_configuration(&self) -> Option<&PortConfiguration> {
        self.model()
            .port_configurations
            .get(self.snapshot().port_configuration_id())
    }

    /// Selected signal record. The constructor verifies its presence.
    pub fn signal_definition(&self) -> Option<&SignalDefinition> {
        self.model()
            .signal_definitions
            .iter()
            .find(|signal| signal.id == self.snapshot().signal_definition_id())
    }

    /// Exact captured grid; not converted to floating point or regenerated.
    pub fn frequency_grid_snapshot(&self) -> &FrequencyGridSnapshot {
        self.snapshot().frequency_grid_snapshot()
    }

    pub fn is_read_only(&self) -> bool {
        self.verified.is_read_only()
    }

    /// Preserve source observations without inferring physical connectivity.
    pub fn drill_evidence(&self) -> Option<&GerberDrillEvidence> {
        self.verified.drill_evidence()
    }
}
