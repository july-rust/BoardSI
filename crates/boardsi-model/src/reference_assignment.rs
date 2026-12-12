//! F041 candidate: explicit user reference assignments, separate from imported NetRole.
//! This model does not prove copper continuity, physical SI, or session freshness.
use crate::{BoardModel, ObjectId, ObjectKind};
use std::collections::{BTreeMap, BTreeSet};

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct ReferenceAssignment {
    pub net_id: ObjectId,
    pub document: String,
    pub revision: String,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum ReferenceAssignmentError {
    UnknownNet,
    InvalidIdentity,
    DuplicateIdentity,
    InvalidProvenance,
    DuplicateAssignment,
    Capacity,
    SignalConflict,
    PortConflict,
}

/// All entries are explicit user selections. A Net's imported role is never changed.
/// Callers must supply the current validated board and enforce the document/session
/// revision before editing. Neither matching names nor matching source hashes alone
/// establish that a request belongs to the active document.
#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct ReferenceAssignments {
    records: BTreeMap<ObjectId, ReferenceAssignment>,
}

fn net_inventory(board: &BoardModel) -> Result<BTreeSet<&ObjectId>, ReferenceAssignmentError> {
    let sources: BTreeSet<_> = board.sources.iter().map(|source| &source.id).collect();
    let mut nets = BTreeSet::new();
    for net in &board.nets {
        let id = &net.meta.id;
        if id.kind != ObjectKind::Net
            || id.source_object.is_empty()
            || !sources.contains(&id.source)
        {
            return Err(ReferenceAssignmentError::InvalidIdentity);
        }
        if !nets.insert(id) {
            return Err(ReferenceAssignmentError::DuplicateIdentity);
        }
    }
    Ok(nets)
}

fn check_id(
    inventory: &BTreeSet<&ObjectId>,
    id: &ObjectId,
) -> Result<(), ReferenceAssignmentError> {
    if id.kind != ObjectKind::Net || id.source_object.is_empty() {
        return Err(ReferenceAssignmentError::InvalidIdentity);
    }
    if !inventory.contains(id) {
        return Err(ReferenceAssignmentError::UnknownNet);
    }
    Ok(())
}

fn check_record(
    inventory: &BTreeSet<&ObjectId>,
    record: &ReferenceAssignment,
) -> Result<(), ReferenceAssignmentError> {
    check_id(inventory, &record.net_id)?;
    if [&record.document, &record.revision].iter().any(|value| {
        value.trim().is_empty() || value.len() > 512 || value.chars().any(char::is_control)
    }) {
        return Err(ReferenceAssignmentError::InvalidProvenance);
    }
    Ok(())
}

impl ReferenceAssignments {
    /// Validate decoded records before exposing any assignment state.
    pub fn from_records(
        board: &BoardModel,
        records: impl IntoIterator<Item = ReferenceAssignment>,
    ) -> Result<Self, ReferenceAssignmentError> {
        let inventory = net_inventory(board)?;
        let mut result = Self::default();
        for record in records {
            check_record(&inventory, &record)?;
            if result.records.contains_key(&record.net_id) {
                return Err(ReferenceAssignmentError::DuplicateAssignment);
            }
            if result.records.len() >= 4096 {
                return Err(ReferenceAssignmentError::Capacity);
            }
            result.records.insert(record.net_id.clone(), record);
        }
        Ok(result)
    }

    pub fn is_empty(&self) -> bool {
        self.records.is_empty()
    }

    pub fn validate(&self, board: &BoardModel) -> Result<(), ReferenceAssignmentError> {
        if self.is_empty() {
            return Ok(());
        }
        self.check_existing(&net_inventory(board)?)
    }

    pub fn iter(&self) -> impl Iterator<Item = &ReferenceAssignment> {
        self.records.values()
    }

    pub fn contains(&self, id: &ObjectId) -> bool {
        self.records.contains_key(id)
    }

    fn check_existing(
        &self,
        inventory: &BTreeSet<&ObjectId>,
    ) -> Result<(), ReferenceAssignmentError> {
        for record in self.records.values() {
            check_record(inventory, record)?;
        }
        Ok(())
    }

    /// True only for a changed assignment. A duplicate preserves original provenance.
    pub fn assign(
        &mut self,
        board: &BoardModel,
        record: ReferenceAssignment,
    ) -> Result<bool, ReferenceAssignmentError> {
        let inventory = net_inventory(board)?;
        self.check_existing(&inventory)?;
        check_record(&inventory, &record)?;
        if board.signal_definitions.contains_net(&record.net_id) {
            return Err(ReferenceAssignmentError::SignalConflict);
        }
        if self.records.contains_key(&record.net_id) {
            return Ok(false);
        }
        if self.records.len() >= 4096 {
            return Err(ReferenceAssignmentError::Capacity);
        }
        self.records.insert(record.net_id.clone(), record);
        Ok(true)
    }

    /// True only for a changed assignment; absent valid IDs are a no-op.
    pub fn remove(
        &mut self,
        board: &BoardModel,
        id: &ObjectId,
    ) -> Result<bool, ReferenceAssignmentError> {
        let inventory = net_inventory(board)?;
        self.check_existing(&inventory)?;
        check_id(&inventory, id)?;
        if board.port_configurations.references_reference_net(id) {
            return Err(ReferenceAssignmentError::PortConflict);
        }
        Ok(self.records.remove(id).is_some())
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::{
        BoardKind, GeometryProvenance, ImportCapability, ImportSource, Net, NetRole, ObjectMeta,
        SourceFormat, SourceId, SourceIdentity,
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

    fn record(id: &ObjectId, revision: &str) -> ReferenceAssignment {
        ReferenceAssignment {
            net_id: id.clone(),
            document: "synthetic assignment".into(),
            revision: revision.into(),
        }
    }

    #[test]
    fn exact_ids_and_noop_preserve_roles_and_provenance() {
        let (board, a, b) = fixture("1");
        let original = board.nets.clone();
        let mut selections = ReferenceAssignments::default();
        assert!(selections.assign(&board, record(&a, "A")).unwrap());
        assert!(!selections.contains(&b));
        assert!(!selections.assign(&board, record(&a, "B")).unwrap());
        assert_eq!(selections.iter().next().unwrap().revision, "A");
        assert!(selections.assign(&board, record(&b, "B")).unwrap());
        assert_eq!(selections.iter().count(), 2);
        assert!(selections.remove(&board, &a).unwrap());
        assert!(!selections.remove(&board, &a).unwrap());
        assert!(selections.contains(&b));
        assert_eq!(board.nets, original);
    }

    #[test]
    fn invalid_edits_leave_state_unchanged() {
        let (board, a, b) = fixture("1");
        let (other, foreign, _) = fixture("2");
        let mut selections = ReferenceAssignments::default();
        selections.assign(&board, record(&a, "A")).unwrap();
        let before = selections.clone();
        assert_eq!(
            selections.assign(&board, record(&foreign, "A")),
            Err(ReferenceAssignmentError::UnknownNet)
        );
        assert_eq!(
            selections.assign(&board, record(&b, "")),
            Err(ReferenceAssignmentError::InvalidProvenance)
        );
        assert_eq!(
            selections.remove(&other, &foreign),
            Err(ReferenceAssignmentError::UnknownNet)
        );
        assert_eq!(selections, before);
    }

    #[test]
    fn decoded_duplicates_and_invalid_inventory_are_rejected() {
        let (mut board, a, _) = fixture("1");
        assert_eq!(
            ReferenceAssignments::from_records(&board, [record(&a, "A"), record(&a, "B")]),
            Err(ReferenceAssignmentError::DuplicateAssignment)
        );
        let duplicate = board.nets[0].clone();
        board.nets.push(duplicate);
        assert_eq!(
            ReferenceAssignments::from_records(&board, [record(&a, "A")]),
            Err(ReferenceAssignmentError::DuplicateIdentity)
        );
    }
}
