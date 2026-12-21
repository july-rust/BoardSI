//! F043 explicit, manually configured Native physical port mappings.
//! Configuration is not physical validation and never authorizes a solver run.
use crate::{
    BoardModel, ConnectivityNode, ContactSite, ObjectId, ObjectKind, Rational, SignalNets,
};
use std::collections::{BTreeMap, BTreeSet};

pub const MAX_PORT_CONFIGURATIONS: usize = 4096;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum PortConfigurationType {
    SingleEnded,
    Differential,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum PortEndpoint {
    Near,
    Far,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum PortSignalRole {
    Single,
    Positive,
    Negative,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum PortDirection {
    Source,
    Load,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum PortTermination {
    Unspecified,
    Open,
    Matched,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum PortConfigurationStatus {
    ConfiguredUnvalidated,
}

/// The normal is an exact integer direction in board XY axes. The terminal
/// plane is vertical through the Signal/Reference contact pair; it is not a
/// solver-supported Edge, Gap or Lumped Port claim.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct PortTerminalPlane {
    pub normal_x: i64,
    pub normal_y: i64,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct PhysicalPort {
    pub number: u8,
    pub endpoint: PortEndpoint,
    pub signal_role: PortSignalRole,
    pub direction: PortDirection,
    pub termination: PortTermination,
    pub signal_net: ObjectId,
    pub reference_net: ObjectId,
    /// Exact ConnectivityNode identities; their conductor/layer/site remain
    /// owned by the canonical ConnectivityGraph.
    pub signal_contact: ObjectId,
    pub reference_contact: ObjectId,
    /// Positive single-ended reference impedance, in ohms.
    pub zref_ohms: Rational,
    pub terminal_plane: PortTerminalPlane,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct PortConfiguration {
    /// Nonzero ID scoped to one Native document lineage.
    pub id: u64,
    pub signal_definition_id: u64,
    pub kind: PortConfigurationType,
    /// Canonical physical order: SE 1 Near, 2 Far; Diff 1 Near P,
    /// 2 Near N, 3 Far P, 4 Far N.
    pub ports: Vec<PhysicalPort>,
    pub document: String,
    pub revision: String,
    pub status: PortConfigurationStatus,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum PortConfigurationError {
    InvalidId,
    DuplicateId,
    UnknownConfiguration,
    UnknownSignalDefinition,
    InvalidSignalType,
    InvalidPortOrder,
    InvalidPortCount,
    InvalidContact,
    InvalidSignalNet,
    InvalidReferenceNet,
    MissingReferenceAssignment,
    DuplicateSignalContact,
    ContactCollision,
    InvalidImpedance,
    InvalidTerminalPlane,
    InvalidProvenance,
    Capacity,
    DependencyConflict,
}

#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct PortConfigurations {
    records: BTreeMap<u64, PortConfiguration>,
}

impl PortConfigurations {
    pub fn is_empty(&self) -> bool {
        self.records.is_empty()
    }

    pub fn iter(&self) -> impl Iterator<Item = &PortConfiguration> {
        self.records.values()
    }

    pub fn get(&self, id: u64) -> Option<&PortConfiguration> {
        self.records.get(&id)
    }

    pub fn references_signal_definition(&self, id: u64) -> bool {
        self.iter().any(|record| record.signal_definition_id == id)
    }

    pub fn references_reference_net(&self, id: &ObjectId) -> bool {
        self.iter()
            .flat_map(|record| record.ports.iter())
            .any(|port| &port.reference_net == id)
    }

    /// Board-frame metres and layer identity for an admitted contact.
    pub fn contact_location<'a>(
        board: &'a BoardModel,
        contact: &ObjectId,
    ) -> Result<([Rational; 2], &'a ObjectId), PortConfigurationError> {
        let node = contact_node(board, contact)?;
        let (_, point) = contact_net_and_point(board, node)?;
        Ok((exact_xy(board, point)?, &node.layer))
    }

    /// Resolve the exact Net owned by a stored contact node without inferring by name.
    pub fn contact_net(
        board: &BoardModel,
        contact: &ObjectId,
    ) -> Result<ObjectId, PortConfigurationError> {
        let node = contact_node(board, contact)?;
        let (net, _) = contact_net_and_point(board, node)?;
        Ok(net.clone())
    }

    pub fn from_records(
        board: &BoardModel,
        records: impl IntoIterator<Item = PortConfiguration>,
    ) -> Result<Self, PortConfigurationError> {
        let mut result = Self::default();
        for record in records {
            if record.id == 0 || record.signal_definition_id == 0 {
                return Err(PortConfigurationError::InvalidId);
            }
            if result.records.contains_key(&record.id) {
                return Err(PortConfigurationError::DuplicateId);
            }
            if result.records.len() >= MAX_PORT_CONFIGURATIONS {
                return Err(PortConfigurationError::Capacity);
            }
            result.records.insert(record.id, record);
        }
        result.validate(board)?;
        Ok(result)
    }

    pub fn validate(&self, board: &BoardModel) -> Result<(), PortConfigurationError> {
        if self.records.len() > MAX_PORT_CONFIGURATIONS {
            return Err(PortConfigurationError::Capacity);
        }
        if self.is_empty() {
            return Ok(());
        }
        for record in self.iter() {
            validate_record(board, record)?;
        }
        Ok(())
    }

    pub fn insert(
        &mut self,
        board: &BoardModel,
        record: PortConfiguration,
    ) -> Result<(), PortConfigurationError> {
        *self = Self::from_records(board, self.iter().cloned().chain([record]))?;
        Ok(())
    }

    pub fn replace(
        &mut self,
        board: &BoardModel,
        record: PortConfiguration,
    ) -> Result<(), PortConfigurationError> {
        if !self.records.contains_key(&record.id) {
            return Err(PortConfigurationError::UnknownConfiguration);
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

    pub fn remove(&mut self, board: &BoardModel, id: u64) -> Result<bool, PortConfigurationError> {
        if !self.records.contains_key(&id) {
            return Err(PortConfigurationError::UnknownConfiguration);
        }
        let replacement =
            Self::from_records(board, self.iter().filter(|record| record.id != id).cloned())?;
        *self = replacement;
        Ok(true)
    }
}

fn contact_node<'a>(
    board: &'a BoardModel,
    id: &ObjectId,
) -> Result<&'a ConnectivityNode, PortConfigurationError> {
    if id.kind != ObjectKind::Node || id.source_object.is_empty() {
        return Err(PortConfigurationError::InvalidContact);
    }
    board
        .connectivity
        .nodes
        .iter()
        .find(|node| node.meta.id == *id)
        .ok_or(PortConfigurationError::InvalidContact)
}

fn contact_net_and_point<'a>(
    board: &'a BoardModel,
    node: &'a ConnectivityNode,
) -> Result<(&'a ObjectId, &'a crate::Point), PortConfigurationError> {
    let result = match &node.site {
        ContactSite::TraceVertex(index) => {
            let trace = board
                .traces
                .iter()
                .find(|trace| trace.meta.id == node.conductor && trace.layer == node.layer)
                .ok_or(PortConfigurationError::InvalidContact)?;
            (
                trace.net.as_ref(),
                trace
                    .centreline
                    .get(*index)
                    .ok_or(PortConfigurationError::InvalidContact)?,
            )
        }
        ContactSite::TraceInterior(point) => {
            let trace = board
                .traces
                .iter()
                .find(|trace| trace.meta.id == node.conductor && trace.layer == node.layer)
                .ok_or(PortConfigurationError::InvalidContact)?;
            if trace.centreline.len() != 2
                || trace.centreline.iter().any(|p| p.frame != point.frame)
            {
                return Err(PortConfigurationError::InvalidContact);
            }
            (trace.net.as_ref(), point)
        }
        ContactSite::ArcStart | ContactSite::ArcEnd => {
            let arc = board
                .arcs
                .iter()
                .find(|arc| arc.meta.id == node.conductor && arc.layer == node.layer)
                .ok_or(PortConfigurationError::InvalidContact)?;
            (
                arc.net.as_ref(),
                if matches!(node.site, ContactSite::ArcStart) {
                    &arc.start
                } else {
                    &arc.end
                },
            )
        }
        ContactSite::PadCentre => {
            let pad = board
                .pads
                .iter()
                .find(|pad| pad.meta.id == node.conductor)
                .ok_or(PortConfigurationError::InvalidContact)?;
            let conductive = board
                .padstacks
                .iter()
                .find(|stack| stack.meta.id == pad.padstack)
                .is_some_and(|stack| {
                    stack.entries.iter().any(|entry| {
                        entry.layer == node.layer && entry.role == crate::PadRole::Conductive
                    })
                });
            if !conductive {
                return Err(PortConfigurationError::InvalidContact);
            }
            (pad.net.as_ref(), &pad.position)
        }
        ContactSite::ViaCentre => {
            let via = board
                .vias
                .iter()
                .find(|via| via.meta.id == node.conductor)
                .ok_or(PortConfigurationError::InvalidContact)?;
            let conductive = board
                .padstacks
                .iter()
                .find(|stack| stack.meta.id == via.padstack)
                .is_some_and(|stack| {
                    stack.entries.iter().any(|entry| {
                        entry.layer == node.layer && entry.role == crate::PadRole::Conductive
                    })
                });
            if !via.connected_layers.contains(&node.layer) || !conductive {
                return Err(PortConfigurationError::InvalidContact);
            }
            (via.net.as_ref(), &via.position)
        }
        ContactSite::AreaWitness { point, .. } | ContactSite::AreaInterior(point) => {
            let area = board
                .areas
                .iter()
                .find(|area| area.meta.id == node.conductor && area.layer == node.layer)
                .ok_or(PortConfigurationError::InvalidContact)?;
            (area.net.as_ref(), point)
        }
    };
    Ok((
        result.0.ok_or(PortConfigurationError::InvalidContact)?,
        result.1,
    ))
}

fn exact_xy(
    board: &BoardModel,
    point: &crate::Point,
) -> Result<[Rational; 2], PortConfigurationError> {
    let frame = board
        .frames
        .iter()
        .find(|frame| frame.meta.id == point.frame)
        .ok_or(PortConfigurationError::InvalidTerminalPlane)?;
    frame
        .exact_m(point)
        .map_err(|_| PortConfigurationError::InvalidTerminalPlane)
}

fn validate_plane(
    board: &BoardModel,
    port: &PhysicalPort,
    signal_node: &ConnectivityNode,
    reference_node: &ConnectivityNode,
) -> Result<(), PortConfigurationError> {
    let normal = port.terminal_plane;
    if normal.normal_x == 0 && normal.normal_y == 0 {
        return Err(PortConfigurationError::InvalidTerminalPlane);
    }
    let (_, signal_point) = contact_net_and_point(board, signal_node)?;
    let (_, reference_point) = contact_net_and_point(board, reference_node)?;
    let signal_xy = exact_xy(board, signal_point)?;
    let reference_xy = exact_xy(board, reference_point)?;
    if !normal.same_plane(signal_xy, reference_xy)? {
        return Err(PortConfigurationError::InvalidTerminalPlane);
    }
    Ok(())
}

impl PortTerminalPlane {
    /// Test equal offsets along a nonzero normal without floating-point rounding.
    pub fn same_plane(
        self,
        a: [Rational; 2],
        b: [Rational; 2],
    ) -> Result<bool, PortConfigurationError> {
        if self.normal_x == 0 && self.normal_y == 0 {
            return Err(PortConfigurationError::InvalidTerminalPlane);
        }
        let delta = |x: Rational, y: Rational| {
            x.checked_neg()
                .and_then(|v| y.checked_add(v))
                .map_err(|_| PortConfigurationError::InvalidTerminalPlane)
        };
        let dx = delta(a[0], b[0])?;
        let dy = delta(a[1], b[1])?;
        let nx = Rational::integer(self.normal_x);
        let ny = Rational::integer(self.normal_y);
        let dot = nx
            .checked_mul(dx)
            .and_then(|x| ny.checked_mul(dy).and_then(|y| x.checked_add(y)))
            .map_err(|_| PortConfigurationError::InvalidTerminalPlane)?;
        Ok(dot.numerator() == 0)
    }
}

fn validate_record(
    board: &BoardModel,
    record: &PortConfiguration,
) -> Result<(), PortConfigurationError> {
    if record.id == 0 || record.signal_definition_id == 0 {
        return Err(PortConfigurationError::InvalidId);
    }
    if record.status != PortConfigurationStatus::ConfiguredUnvalidated {
        return Err(PortConfigurationError::InvalidProvenance);
    }
    if [&record.document, &record.revision].iter().any(|value| {
        value.trim().is_empty() || value.len() > 512 || value.chars().any(char::is_control)
    }) {
        return Err(PortConfigurationError::InvalidProvenance);
    }
    let signal = board
        .signal_definitions
        .iter()
        .find(|definition| definition.id == record.signal_definition_id)
        .ok_or(PortConfigurationError::UnknownSignalDefinition)?;
    let expected = match (&record.kind, &signal.nets) {
        (PortConfigurationType::SingleEnded, SignalNets::Single(net)) => vec![
            (1, PortEndpoint::Near, PortSignalRole::Single, net),
            (2, PortEndpoint::Far, PortSignalRole::Single, net),
        ],
        (PortConfigurationType::Differential, SignalNets::Differential { positive, negative }) => {
            vec![
                (1, PortEndpoint::Near, PortSignalRole::Positive, positive),
                (2, PortEndpoint::Near, PortSignalRole::Negative, negative),
                (3, PortEndpoint::Far, PortSignalRole::Positive, positive),
                (4, PortEndpoint::Far, PortSignalRole::Negative, negative),
            ]
        }
        _ => return Err(PortConfigurationError::InvalidSignalType),
    };
    if record.ports.len() != expected.len() {
        return Err(PortConfigurationError::InvalidPortCount);
    }
    let mut signal_contacts = BTreeSet::new();
    for (port, (number, endpoint, role, signal_net)) in record.ports.iter().zip(expected) {
        if port.number != number || port.endpoint != endpoint || port.signal_role != role {
            return Err(PortConfigurationError::InvalidPortOrder);
        }
        if !port.zref_ohms.positive() {
            return Err(PortConfigurationError::InvalidImpedance);
        }
        if port.signal_net != *signal_net || port.signal_net == port.reference_net {
            return Err(PortConfigurationError::InvalidSignalNet);
        }
        if !board.reference_assignments.contains(&port.reference_net) {
            return Err(PortConfigurationError::MissingReferenceAssignment);
        }
        if !signal_contacts.insert(&port.signal_contact) {
            return Err(PortConfigurationError::DuplicateSignalContact);
        }
        if port.signal_contact == port.reference_contact {
            return Err(PortConfigurationError::ContactCollision);
        }
        let signal_node = contact_node(board, &port.signal_contact)?;
        let reference_node = contact_node(board, &port.reference_contact)?;
        let (actual_signal_net, _) = contact_net_and_point(board, signal_node)?;
        let (actual_reference_net, _) = contact_net_and_point(board, reference_node)?;
        if actual_signal_net != &port.signal_net {
            return Err(PortConfigurationError::InvalidSignalNet);
        }
        if actual_reference_net != &port.reference_net {
            return Err(PortConfigurationError::InvalidReferenceNet);
        }
        validate_plane(board, port, signal_node, reference_node)?;
    }
    if record.kind == PortConfigurationType::Differential
        && (record.ports[0].terminal_plane != record.ports[1].terminal_plane
            || record.ports[2].terminal_plane != record.ports[3].terminal_plane
            || record.ports[0].direction != record.ports[1].direction
            || record.ports[2].direction != record.ports[3].direction)
    {
        return Err(PortConfigurationError::InvalidPortOrder);
    }
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::{
        BoardKind, CoordinateFrame, ImportCapability, ImportSource, Layer, LayerKind, Net, NetRole,
        ObjectMeta, Property, QuarterTurn, ReferenceAssignment, SignalDefinition, SourceFile,
        SourceFormat, SourceId, SourceIdentity, Trace,
    };
    use std::sync::Arc;

    fn fixture() -> BoardModel {
        let source: SourceId = Arc::new(SourceIdentity {
            format: SourceFormat::Synthetic,
            format_version: "1".into(),
            files: vec![SourceFile {
                logical_path: "synthetic/f043.asc".into(),
                sha256: [43; 32],
            }],
            importer_version: "F043-test".into(),
            conditions: vec![],
        });
        let meta = |kind, name: &str| ObjectMeta {
            id: ObjectId::new(&source, kind, name, ""),
            provenance: crate::GeometryProvenance {
                source_object_type: "F043 synthetic fixture".into(),
                history: vec![],
            },
        };
        let mut board = BoardModel::empty(BoardKind::Pcb);
        board.sources.push(ImportSource {
            id: source.clone(),
            producer: "F043 synthetic".into(),
            producer_version: "1".into(),
            capability: ImportCapability::default(),
        });
        let frame = meta(ObjectKind::Frame, "frame");
        board.frames.push(CoordinateFrame {
            meta: frame.clone(),
            unit_label: "um".into(),
            metres_per_tick: Rational::new(1, 1_000_000).unwrap(),
            origin_m: [Rational::integer(0), Rational::integer(0)],
            orientation: crate::Orientation::Orthogonal {
                turn: QuarterTurn::Zero,
                mirror_x: false,
            },
            source_layer_order_reversed: false,
        });
        let layer = meta(ObjectKind::Layer, "L1");
        board.stackup.layers.push(Layer {
            meta: layer.clone(),
            name: "L1".into(),
            order: 0,
            kind: LayerKind::Copper,
            z_m: Property::Missing,
            thickness_m: Property::Missing,
            material: None,
        });
        let signal = meta(ObjectKind::Net, "signal");
        let reference = meta(ObjectKind::Net, "reference");
        for (m, name, role) in [
            (signal.clone(), "DATA", NetRole::Signal),
            (reference.clone(), "GND", NetRole::Ground),
        ] {
            board.nets.push(Net {
                meta: m,
                name: name.into(),
                role,
            });
        }
        for (name, net, y) in [
            ("signal", signal.id.clone(), 0),
            ("reference", reference.id.clone(), 10),
        ] {
            board.traces.push(Trace {
                meta: meta(ObjectKind::Trace, name),
                layer: layer.id.clone(),
                net: Some(net),
                centreline: vec![
                    crate::Point {
                        frame: frame.id.clone(),
                        ticks: [0, y],
                    },
                    crate::Point {
                        frame: frame.id.clone(),
                        ticks: [100, y],
                    },
                ],
                width_m: Rational::new(1, 100_000).unwrap(),
            });
        }
        for (name, conductor, site) in [
            ("signal-near", "signal", ContactSite::TraceVertex(0)),
            ("signal-far", "signal", ContactSite::TraceVertex(1)),
            ("reference-near", "reference", ContactSite::TraceVertex(0)),
            ("reference-far", "reference", ContactSite::TraceVertex(1)),
        ] {
            board.connectivity.nodes.push(ConnectivityNode {
                meta: meta(ObjectKind::Node, name),
                conductor: ObjectId::new(&source, ObjectKind::Trace, conductor, ""),
                layer: layer.id.clone(),
                site,
            });
        }
        board.signal_definitions = crate::SignalDefinitions::from_records(
            &board,
            [SignalDefinition {
                id: 1,
                nets: SignalNets::Single(signal.id.clone()),
            }],
        )
        .unwrap();
        let mut references = std::mem::take(&mut board.reference_assignments);
        references
            .assign(
                &board,
                ReferenceAssignment {
                    net_id: reference.id.clone(),
                    document: "F043 test".into(),
                    revision: "A".into(),
                },
            )
            .unwrap();
        board.reference_assignments = references;
        board
    }

    fn single_record(board: &BoardModel) -> PortConfiguration {
        let signal = board
            .nets
            .iter()
            .find(|n| n.name == "DATA")
            .unwrap()
            .meta
            .id
            .clone();
        let reference = board
            .nets
            .iter()
            .find(|n| n.name == "GND")
            .unwrap()
            .meta
            .id
            .clone();
        let node = |name: &str| {
            board
                .connectivity
                .nodes
                .iter()
                .find(|n| n.meta.id.source_object == name)
                .unwrap()
                .meta
                .id
                .clone()
        };
        let plane = PortTerminalPlane {
            normal_x: 1,
            normal_y: 0,
        };
        PortConfiguration {
            id: 1,
            signal_definition_id: 1,
            kind: PortConfigurationType::SingleEnded,
            ports: vec![
                PhysicalPort {
                    number: 1,
                    endpoint: PortEndpoint::Near,
                    signal_role: PortSignalRole::Single,
                    direction: PortDirection::Source,
                    termination: PortTermination::Unspecified,
                    signal_net: signal.clone(),
                    reference_net: reference.clone(),
                    signal_contact: node("signal-near"),
                    reference_contact: node("reference-near"),
                    zref_ohms: Rational::integer(50),
                    terminal_plane: plane,
                },
                PhysicalPort {
                    number: 2,
                    endpoint: PortEndpoint::Far,
                    signal_role: PortSignalRole::Single,
                    direction: PortDirection::Load,
                    termination: PortTermination::Unspecified,
                    signal_net: signal,
                    reference_net: reference,
                    signal_contact: node("signal-far"),
                    reference_contact: node("reference-far"),
                    zref_ohms: Rational::integer(50),
                    terminal_plane: plane,
                },
            ],
            document: "manual".into(),
            revision: "A".into(),
            status: PortConfigurationStatus::ConfiguredUnvalidated,
        }
    }

    #[test]
    fn single_ended_exact_contact_and_plane_mapping() {
        let board = fixture();
        let config = single_record(&board);
        let configs = PortConfigurations::from_records(&board, [config]).unwrap();
        assert_eq!(configs.iter().count(), 1);
        assert_eq!(
            configs.iter().next().unwrap().status,
            PortConfigurationStatus::ConfiguredUnvalidated
        );
    }

    #[test]
    fn invalid_plane_and_signal_reference_identity_fail_closed() {
        let board = fixture();
        let mut invalid = single_record(&board);
        invalid.ports[0].terminal_plane = PortTerminalPlane {
            normal_x: 0,
            normal_y: 0,
        };
        assert_eq!(
            PortConfigurations::from_records(&board, [invalid]),
            Err(PortConfigurationError::InvalidTerminalPlane)
        );
        let mut mismatch = single_record(&board);
        mismatch.ports[0].reference_net = mismatch.ports[0].signal_net.clone();
        assert_eq!(
            PortConfigurations::from_records(&board, [mismatch]),
            Err(PortConfigurationError::InvalidSignalNet)
        );
    }

    #[test]
    fn signal_definition_and_reference_net_dependencies_are_visible() {
        let board = fixture();
        let config = single_record(&board);
        let configs = PortConfigurations::from_records(&board, [config]).unwrap();
        let signal = board
            .nets
            .iter()
            .find(|n| n.name == "DATA")
            .unwrap()
            .meta
            .id
            .clone();
        let reference = board
            .nets
            .iter()
            .find(|n| n.name == "GND")
            .unwrap()
            .meta
            .id
            .clone();
        assert!(configs.references_signal_definition(1));
        assert!(configs.references_reference_net(&reference));
        assert!(!configs.references_reference_net(&signal));
    }
    #[test]
    fn reference_contact_impedance_and_terminal_plane_invariants_fail_closed() {
        let board = fixture();
        let record = single_record(&board);

        let mut missing_reference = fixture();
        missing_reference.reference_assignments = Default::default();
        assert_eq!(
            PortConfigurations::from_records(&missing_reference, [record.clone()]),
            Err(PortConfigurationError::MissingReferenceAssignment)
        );

        let mut duplicate_contact = record.clone();
        duplicate_contact.ports[1].signal_contact =
            duplicate_contact.ports[0].signal_contact.clone();
        assert_eq!(
            PortConfigurations::from_records(&board, [duplicate_contact]),
            Err(PortConfigurationError::DuplicateSignalContact)
        );

        let mut contact_collision = record.clone();
        contact_collision.ports[0].reference_contact =
            contact_collision.ports[0].signal_contact.clone();
        assert_eq!(
            PortConfigurations::from_records(&board, [contact_collision]),
            Err(PortConfigurationError::ContactCollision)
        );

        let mut zero_impedance = record.clone();
        zero_impedance.ports[0].zref_ohms = Rational::integer(0);
        assert_eq!(
            PortConfigurations::from_records(&board, [zero_impedance]),
            Err(PortConfigurationError::InvalidImpedance)
        );

        let mut negative_impedance = record.clone();
        negative_impedance.ports[0].zref_ohms = Rational::integer(-50);
        assert_eq!(
            PortConfigurations::from_records(&board, [negative_impedance]),
            Err(PortConfigurationError::InvalidImpedance)
        );

        let mut non_perpendicular_plane = record;
        non_perpendicular_plane.ports[0].terminal_plane = PortTerminalPlane {
            normal_x: 0,
            normal_y: 1,
        };
        assert_eq!(
            PortConfigurations::from_records(&board, [non_perpendicular_plane]),
            Err(PortConfigurationError::InvalidTerminalPlane)
        );
    }

    #[test]
    fn duplicate_configuration_ids_and_capacity_fail_closed() {
        let board = fixture();
        let record = single_record(&board);
        assert_eq!(
            PortConfigurations::from_records(&board, [record.clone(), record.clone()]),
            Err(PortConfigurationError::DuplicateId)
        );

        let records = (1..=MAX_PORT_CONFIGURATIONS + 1)
            .map(|id| {
                let mut record = record.clone();
                record.id = id as u64;
                record
            })
            .collect::<Vec<_>>();
        assert_eq!(
            PortConfigurations::from_records(&board, records),
            Err(PortConfigurationError::Capacity)
        );
    }

    #[test]
    fn referenced_signal_and_reference_records_cannot_be_removed_or_replaced() {
        let mut board = fixture();
        let record = single_record(&board);
        board.port_configurations = PortConfigurations::from_records(&board, [record]).unwrap();
        let reference = board
            .nets
            .iter()
            .find(|net| net.name == "GND")
            .unwrap()
            .meta
            .id
            .clone();

        let mut assignments = std::mem::take(&mut board.reference_assignments);
        assert_eq!(
            assignments.remove(&board, &reference),
            Err(crate::ReferenceAssignmentError::PortConflict)
        );
        assert_eq!(assignments.iter().count(), 1);

        let mut definitions = std::mem::take(&mut board.signal_definitions);
        assert_eq!(
            definitions.remove(&board, 1),
            Err(crate::SignalDefinitionError::PortConflict)
        );
        assert_eq!(
            definitions.replace(
                &board,
                crate::SignalDefinition {
                    id: 1,
                    nets: SignalNets::Single(reference),
                }
            ),
            Err(crate::SignalDefinitionError::PortConflict)
        );
        assert_eq!(definitions.iter().count(), 1);
    }
}
