//! F059 scoped point geometry on one verified F052 selection.
use crate::SolverInputHandoff;
use boardsi_model::{ObjectId, PortConfigurations, PortEndpoint, Rational};

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum PhysicalPortStatus {
    /// Only the stored point and plane checks passed.
    Pass,
    Indeterminate,
    Blocked,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum PhysicalPortIssue {
    InvalidInput,
    /// Port numbers and contact roles (true for reference).
    CoincidentContacts {
        first: (u8, bool),
        second: (u8, bool),
    },
    OffsetPlanes(PortEndpoint),
    CrossLayer(u8),
    UnresolvedPlane(PortEndpoint),
}

struct Contact<'a> {
    key: (u8, bool),
    xy: [Rational; 2],
    layer: &'a ObjectId,
    net: &'a ObjectId,
}

/// Read-only historical evidence. No solver authorization or SI result.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct PhysicalPortPreflight {
    snapshot_digest: [u8; 32],
    status: PhysicalPortStatus,
    issues: Vec<PhysicalPortIssue>,
}

impl PhysicalPortPreflight {
    pub fn inspect(input: &SolverInputHandoff) -> Self {
        use PhysicalPortIssue::*;
        let mut result = Self {
            snapshot_digest: input.snapshot().digest(),
            status: PhysicalPortStatus::Blocked,
            issues: Vec::new(),
        };
        if result.check(input).is_err() {
            result.issues.clear();
            result.issues.push(InvalidInput);
        } else if result.issues.is_empty() {
            result.status = PhysicalPortStatus::Pass;
        } else if result
            .issues
            .iter()
            .all(|i| matches!(i, CrossLayer(_) | UnresolvedPlane(_)))
        {
            result.status = PhysicalPortStatus::Indeterminate;
        }
        result
    }

    fn check(&mut self, input: &SolverInputHandoff) -> Result<(), ()> {
        use PhysicalPortIssue::*;
        let board = input.model();
        let ports = &input.port_configuration().ok_or(())?.ports;
        if !matches!(ports.len(), 2 | 4) {
            return Err(());
        }
        let mut contacts: Vec<Contact<'_>> = Vec::with_capacity(8);
        for port in ports {
            for (reference, id, net) in [
                (false, &port.signal_contact, &port.signal_net),
                (true, &port.reference_contact, &port.reference_net),
            ] {
                let (xy, layer) =
                    PortConfigurations::contact_location(board, id).map_err(|_| ())?;
                let key = (port.number, reference);
                for other in &contacts {
                    // A common reference is allowed, even for distinct node IDs.
                    if reference && other.key.1 && other.net == net {
                        continue;
                    }
                    if other.layer == layer && other.xy == xy {
                        self.issues.push(CoincidentContacts {
                            first: other.key,
                            second: key,
                        });
                    }
                }
                contacts.push(Contact {
                    key,
                    xy,
                    layer,
                    net,
                });
            }
        }
        for (port, pair) in ports.iter().zip(contacts.chunks_exact(2)) {
            if pair[0].layer != pair[1].layer {
                self.issues.push(CrossLayer(port.number));
            }
        }
        // F043 already enforces identical normals and validates each S/R pair.
        if ports.len() == 4 {
            for (pair, sites) in ports.chunks_exact(2).zip(contacts.chunks_exact(4)) {
                let end = pair[0].endpoint;
                match pair[0].terminal_plane.same_plane(sites[0].xy, sites[2].xy) {
                    Ok(true) => {}
                    Ok(false) => self.issues.push(OffsetPlanes(end)),
                    Err(_) => self.issues.push(UnresolvedPlane(end)),
                }
            }
        }
        Ok(())
    }

    pub fn snapshot_digest(&self) -> [u8; 32] {
        self.snapshot_digest
    }

    pub fn status(&self) -> PhysicalPortStatus {
        self.status
    }

    pub fn issues(&self) -> &[PhysicalPortIssue] {
        &self.issues
    }
}
