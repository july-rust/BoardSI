//! F042 explicit user signal definitions, independent of imported NetRole.
use crate::{BoardModel, ObjectId, ObjectKind};
use std::collections::{BTreeMap, BTreeSet};

pub const MAX_SIGNAL_DEFINITIONS: usize = 4096;

#[derive(Clone, Debug, PartialEq, Eq)]
pub enum SignalNets {
    Single(ObjectId),
    Differential {
        positive: ObjectId,
        negative: ObjectId,
    },
}

impl SignalNets {
    pub fn iter(&self) -> impl Iterator<Item = &ObjectId> {
        let (first, second) = match self {
            Self::Single(net) => (net, None),
            Self::Differential { positive, negative } => (positive, Some(negative)),
        };
        std::iter::once(first).chain(second)
    }
}

/// A nonzero definition ID is scoped to one Native document lineage.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct SignalDefinition {
    pub id: u64,
    pub nets: SignalNets,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum SignalDefinitionError {
    InvalidId,
    DuplicateId,
    UnknownDefinition,
    InvalidNet,
    UnknownNet,
    DuplicateNet,
    ReferenceConflict,
    PortConflict,
    Capacity,
}

#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct SignalDefinitions {
    records: BTreeMap<u64, SignalDefinition>,
}

impl SignalDefinitions {
    pub fn is_empty(&self) -> bool {
        self.records.is_empty()
    }

    pub fn iter(&self) -> impl Iterator<Item = &SignalDefinition> {
        self.records.values()
    }

    pub fn contains_net(&self, id: &ObjectId) -> bool {
        self.iter()
            .any(|record| record.nets.iter().any(|net| net == id))
    }

    pub fn from_records(
        board: &BoardModel,
        records: impl IntoIterator<Item = SignalDefinition>,
    ) -> Result<Self, SignalDefinitionError> {
        let mut result = Self::default();
        for record in records {
            if record.id == 0 {
                return Err(SignalDefinitionError::InvalidId);
            }
            if result.records.contains_key(&record.id) {
                return Err(SignalDefinitionError::DuplicateId);
            }
            if result.records.len() >= MAX_SIGNAL_DEFINITIONS {
                return Err(SignalDefinitionError::Capacity);
            }
            result.records.insert(record.id, record);
        }
        result.validate(board)?;
        Ok(result)
    }

    pub fn validate(&self, board: &BoardModel) -> Result<(), SignalDefinitionError> {
        if self.is_empty() {
            return Ok(());
        }
        let sources: BTreeSet<_> = board.sources.iter().map(|source| &source.id).collect();
        let mut inventory = BTreeSet::new();
        for net in &board.nets {
            let id = &net.meta.id;
            if id.kind != ObjectKind::Net
                || id.source_object.is_empty()
                || !sources.contains(&id.source)
                || !inventory.insert(id)
            {
                return Err(SignalDefinitionError::InvalidNet);
            }
        }
        let mut used = BTreeSet::new();
        for record in self.iter() {
            for id in record.nets.iter() {
                if id.kind != ObjectKind::Net || id.source_object.is_empty() {
                    return Err(SignalDefinitionError::InvalidNet);
                }
                if !inventory.contains(id) {
                    return Err(SignalDefinitionError::UnknownNet);
                }
                if board.reference_assignments.contains(id) {
                    return Err(SignalDefinitionError::ReferenceConflict);
                }
                if !used.insert(id) {
                    return Err(SignalDefinitionError::DuplicateNet);
                }
            }
        }
        Ok(())
    }

    pub fn insert(
        &mut self,
        board: &BoardModel,
        record: SignalDefinition,
    ) -> Result<(), SignalDefinitionError> {
        *self = Self::from_records(board, self.iter().cloned().chain([record]))?;
        Ok(())
    }

    pub fn replace(
        &mut self,
        board: &BoardModel,
        record: SignalDefinition,
    ) -> Result<(), SignalDefinitionError> {
        let previous = self
            .records
            .get(&record.id)
            .ok_or(SignalDefinitionError::UnknownDefinition)?;
        if previous != &record
            && board
                .port_configurations
                .references_signal_definition(record.id)
        {
            return Err(SignalDefinitionError::PortConflict);
        }
        let id = record.id;
        *self = Self::from_records(
            board,
            self.iter()
                .filter(|old| old.id != id)
                .cloned()
                .chain([record]),
        )?;
        Ok(())
    }

    pub fn remove(&mut self, board: &BoardModel, id: u64) -> Result<(), SignalDefinitionError> {
        if !self.records.contains_key(&id) {
            return Err(SignalDefinitionError::UnknownDefinition);
        }
        if board.port_configurations.references_signal_definition(id) {
            return Err(SignalDefinitionError::PortConflict);
        }
        *self = Self::from_records(board, self.iter().filter(|old| old.id != id).cloned())?;
        Ok(())
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::{
        BoardKind, GeometryProvenance, ImportCapability, ImportSource, Net, NetRole, ObjectMeta,
        ReferenceAssignment, ReferenceAssignmentError, SourceFormat, SourceId, SourceIdentity,
    };
    use std::sync::Arc;

    fn fixture(version: &str) -> (BoardModel, ObjectId, ObjectId) {
        let source: SourceId = Arc::new(SourceIdentity {
            format: SourceFormat::Synthetic,
            format_version: version.into(),
            files: Vec::new(),
            importer_version: "test".into(),
            conditions: Vec::new(),
        });
        let mut board = BoardModel::empty(BoardKind::Pcb);
        board.sources.push(ImportSource {
            id: source.clone(),
            producer: "test".into(),
            producer_version: "1".into(),
            capability: ImportCapability::default(),
        });
        let a = ObjectId::new(&source, ObjectKind::Net, "a", "");
        let b = ObjectId::new(&source, ObjectKind::Net, "b", "");
        for id in [&a, &b] {
            board.nets.push(Net {
                meta: ObjectMeta {
                    id: (*id).clone(),
                    provenance: GeometryProvenance {
                        source_object_type: "synthetic-net".into(),
                        history: Vec::new(),
                    },
                },
                name: "GND".into(),
                role: NetRole::Unknown,
            });
        }
        (board, a, b)
    }

    fn single(id: u64, net: &ObjectId) -> SignalDefinition {
        SignalDefinition {
            id,
            nets: SignalNets::Single(net.clone()),
        }
    }

    fn pair(id: u64, p: &ObjectId, n: &ObjectId) -> SignalDefinition {
        SignalDefinition {
            id,
            nets: SignalNets::Differential {
                positive: p.clone(),
                negative: n.clone(),
            },
        }
    }

    #[test]
    fn exact_identity_swap_and_remove() {
        let (board, a, b) = fixture("1");
        let mut defs = SignalDefinitions::default();
        defs.insert(&board, single(1, &a)).unwrap();
        defs.replace(&board, pair(1, &a, &b)).unwrap();
        defs.replace(&board, pair(1, &b, &a)).unwrap();
        assert_eq!(defs.iter().next(), Some(&pair(1, &b, &a)));
        defs.remove(&board, 1).unwrap();
        assert!(defs.is_empty());
    }

    #[test]
    fn invalid_candidate_preserves_state() {
        let (board, a, b) = fixture("1");
        let (_, foreign, _) = fixture("2");
        let mut defs = SignalDefinitions::from_records(&board, [pair(1, &a, &b)]).unwrap();
        let before = defs.clone();
        assert_eq!(
            defs.insert(&board, single(2, &b)),
            Err(SignalDefinitionError::DuplicateNet)
        );
        assert_eq!(
            defs.replace(&board, pair(1, &a, &a)),
            Err(SignalDefinitionError::DuplicateNet)
        );
        assert_eq!(
            defs.replace(&board, single(1, &foreign)),
            Err(SignalDefinitionError::UnknownNet)
        );
        assert_eq!(
            defs.insert(&board, single(1, &a)),
            Err(SignalDefinitionError::DuplicateId)
        );
        assert_eq!(defs, before);
        assert_eq!(
            SignalDefinitions::from_records(&board, [single(0, &a)]),
            Err(SignalDefinitionError::InvalidId)
        );
    }

    #[test]
    fn reference_conflicts_are_bidirectional() {
        let (mut board, a, b) = fixture("1");
        let reference = ReferenceAssignment {
            net_id: a.clone(),
            document: "synthetic".into(),
            revision: "1".into(),
        };
        let mut refs = std::mem::take(&mut board.reference_assignments);
        refs.assign(&board, reference.clone()).unwrap();
        board.reference_assignments = refs;
        assert_eq!(
            SignalDefinitions::from_records(&board, [pair(1, &a, &b)]),
            Err(SignalDefinitionError::ReferenceConflict)
        );
        let mut refs = std::mem::take(&mut board.reference_assignments);
        refs.remove(&board, &a).unwrap();
        board.reference_assignments = refs;
        board.signal_definitions =
            SignalDefinitions::from_records(&board, [single(1, &a)]).unwrap();
        let mut refs = std::mem::take(&mut board.reference_assignments);
        assert_eq!(
            refs.assign(&board, reference),
            Err(ReferenceAssignmentError::SignalConflict)
        );
        assert!(refs.is_empty());
    }
}
