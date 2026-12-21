//! F056 reads only explicit, validated graph evidence in one F052 capture.
use crate::SolverInputHandoff;
use boardsi_model::PortSignalRole;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum ConnectivityStatus {
    /// Every requested path has explicit graph evidence. No physical SI claim.
    Pass,
    /// Invalid selection, graph or contradictory evidence.
    Blocked,
    /// At least one path lacks evidence. This does not establish an open.
    Indeterminate,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum ConnectivityIssue {
    InvalidInput,
    MissingSignal(PortSignalRole),
    /// Compare this physical port's reference with port 1's reference.
    MissingReference(u8),
    /// Different references cannot be assumed to form one return path.
    DifferentReference(u8),
}

/// Historical receipt bound to the selected input, never permission to run.
/// The canonical validator rejects cross-net edges (including P/N and
/// signal/reference) before handoff. Isolation is not physically certified.
///
/// ```compile_fail
/// use boardsi_native::ElectricalConnectivityPreflight;
/// fn unverified(board: &boardsi_model::BoardModel) {
///     let _ = ElectricalConnectivityPreflight::inspect(board);
/// }
/// ```
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct ElectricalConnectivityPreflight {
    snapshot_digest: [u8; 32],
    status: ConnectivityStatus,
    issues: Vec<ConnectivityIssue>,
}

impl ElectricalConnectivityPreflight {
    pub fn inspect(input: &SolverInputHandoff) -> Self {
        let mut result = Self {
            snapshot_digest: input.snapshot().digest(),
            status: ConnectivityStatus::Blocked,
            issues: Vec::new(),
        };
        if result.check_paths(input).is_err() {
            result.issues.clear();
            result.issues.push(ConnectivityIssue::InvalidInput);
        } else if result.issues.is_empty() {
            result.status = ConnectivityStatus::Pass;
        } else {
            result.status = ConnectivityStatus::Indeterminate;
        }
        result
    }

    fn check_paths(&mut self, input: &SolverInputHandoff) -> Result<(), ()> {
        // Reuse exact conductor, layer, evidence, net and F043 order checks.
        let view = input.model().validated_view().map_err(|_| ())?;
        let ports = &input.port_configuration().ok_or(())?.ports;
        let half = match ports.len() {
            2 => 1,
            4 => 2,
            _ => return Err(()),
        };
        // At most two signal searches and three reference searches. Each
        // uses BoardView's iterative, cycle-safe traversal of explicit edges.
        let (near, far) = ports.split_at(half);
        for (a, b) in near.iter().zip(far) {
            if !view
                .connected(&a.signal_contact, &b.signal_contact)
                .map_err(|_| ())?
            {
                self.issues
                    .push(ConnectivityIssue::MissingSignal(a.signal_role));
            }
        }
        let first = &ports[0];
        for port in &ports[1..] {
            if port.reference_net != first.reference_net {
                self.issues
                    .push(ConnectivityIssue::DifferentReference(port.number));
            } else if port.reference_contact != first.reference_contact
                && !view
                    .connected(&first.reference_contact, &port.reference_contact)
                    .map_err(|_| ())?
            {
                self.issues
                    .push(ConnectivityIssue::MissingReference(port.number));
            }
        }
        Ok(())
    }

    pub fn snapshot_digest(&self) -> [u8; 32] {
        self.snapshot_digest
    }

    pub fn status(&self) -> ConnectivityStatus {
        self.status
    }

    /// Canonical signal order, then ascending reference port. At most five.
    pub fn issues(&self) -> &[ConnectivityIssue] {
        &self.issues
    }
}
