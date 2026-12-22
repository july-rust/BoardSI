//! F063 evaluates the available preflights on one verified selection.
use crate::{
    ConnectivityStatus, ElectricalConnectivityPreflight, PhysicalCheckNotEvaluated,
    PhysicalPortPreflight, PhysicalPortStatus, PreflightStatus, SolverInputHandoff,
    SolverInputPreflight,
};

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum SolverReadinessStatus {
    Blocked,
    Indeterminate,
    /// Only the three scoped preflights passed. Physical qualification is outstanding.
    PreflightsPassed,
}

fn classify(
    input: PreflightStatus,
    connectivity: ConnectivityStatus,
    ports: PhysicalPortStatus,
) -> SolverReadinessStatus {
    use SolverReadinessStatus::*;
    match (input, connectivity, ports) {
        (PreflightStatus::Blocked, _, _)
        | (_, ConnectivityStatus::Blocked, _)
        | (_, _, PhysicalPortStatus::Blocked) => Blocked,
        (_, ConnectivityStatus::Indeterminate, _) | (_, _, PhysicalPortStatus::Indeterminate) => {
            Indeterminate
        }
        (PreflightStatus::ChecksPassed, ConnectivityStatus::Pass, PhysicalPortStatus::Pass) => {
            PreflightsPassed
        }
    }
}

/// Historical diagnostics only. Never grants permission to run a solver.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct SolverReadinessAssessment {
    input: SolverInputPreflight,
    connectivity: ElectricalConnectivityPreflight,
    ports: PhysicalPortPreflight,
}

impl SolverReadinessAssessment {
    /// Collect all findings even when an earlier check blocks the selection.
    ///
    /// ```compile_fail
    /// use boardsi_native::SolverReadinessAssessment;
    /// fn unverified(board: &boardsi_model::BoardModel) {
    ///     let _ = SolverReadinessAssessment::inspect(board);
    /// }
    /// ```
    pub fn inspect(input: &SolverInputHandoff) -> Self {
        Self {
            input: SolverInputPreflight::inspect(input),
            connectivity: ElectricalConnectivityPreflight::inspect(input),
            ports: PhysicalPortPreflight::inspect(input),
        }
    }

    pub fn snapshot_digest(&self) -> [u8; 32] {
        self.input.snapshot_digest()
    }

    pub fn status(&self) -> SolverReadinessStatus {
        classify(
            self.input.status(),
            self.connectivity.status(),
            self.ports.status(),
        )
    }

    pub fn input(&self) -> &SolverInputPreflight {
        &self.input
    }

    pub fn connectivity(&self) -> &ElectricalConnectivityPreflight {
        &self.connectivity
    }

    pub fn physical_ports(&self) -> &PhysicalPortPreflight {
        &self.ports
    }

    /// F053's own exclusions remain historical. F056 and F059 add scoped evidence.
    pub fn physical_not_evaluated(&self) -> impl Iterator<Item = PhysicalCheckNotEvaluated> {
        use PhysicalCheckNotEvaluated::*;
        self.input
            .physical_not_evaluated()
            .iter()
            .copied()
            .filter(|check| !matches!(check, ElectricalConnectivity | PhysicalPortValidity))
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn f063_all_status_combinations() {
        use ConnectivityStatus as C;
        use PhysicalPortStatus as P;
        use PreflightStatus as I;
        use SolverReadinessStatus::*;
        for input in [I::ChecksPassed, I::Blocked] {
            for graph in [C::Pass, C::Indeterminate, C::Blocked] {
                for ports in [P::Pass, P::Indeterminate, P::Blocked] {
                    let blocked = input == I::Blocked || graph == C::Blocked || ports == P::Blocked;
                    let result = classify(input, graph, ports);
                    assert_eq!(result == Blocked, blocked);
                    assert_eq!(
                        result == PreflightsPassed,
                        input == I::ChecksPassed && graph == C::Pass && ports == P::Pass
                    );
                }
            }
        }
    }
}
