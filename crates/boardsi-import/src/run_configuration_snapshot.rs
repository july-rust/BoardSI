//! F_046 immutable run-configuration identity.
//!
//! This binds one persisted Native document identity, one validated F043 port
//! configuration and its F042 signal definition, the exact F045 frequency grid,
//! and the complete canonical BoardModel content digest. It is not a solver-ready run.
use crate::board_model_digest::{BoardModelDigest, BOARD_MODEL_DIGEST_SCHEMA_VERSION};
use crate::digest::sha256;
use crate::frequency_grid_snapshot::{
    FrequencyGridSnapshot, FREQUENCY_GRID_SNAPSHOT_SCHEMA_VERSION,
};
use boardsi_model::{
    materialize_frequency_grid, BoardKind, BoardModel, ModelError, ObjectId, ObjectKind,
    PortConfiguration, PortConfigurationError, PortConfigurationStatus, PortConfigurationType,
    PortDirection, PortEndpoint, PortSignalRole, PortTermination, ReferenceAssignmentError,
    SignalDefinition, SignalDefinitionError, SignalNets, SourceFormat,
};

pub const RUN_CONFIGURATION_SNAPSHOT_SCHEMA_VERSION: u16 = 2;
const DOMAIN: &[u8] = b"BoardSI/RunConfigurationSnapshot/v2\0";
const PORT_DOMAIN: &[u8] = b"BoardSI/PortConfiguration/v1\0";
const SIGNAL_DOMAIN: &[u8] = b"BoardSI/SignalDefinition/v1\0";

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum RunConfigurationSnapshotError {
    MissingPortConfiguration,
    InvalidReferenceAssignments(ReferenceAssignmentError),
    InvalidSignalDefinitions(SignalDefinitionError),
    InvalidPortConfigurations(PortConfigurationError),
    MissingSignalDefinition,
    MissingFrequencySweep,
    InvalidFrequencySweep(ModelError),
    InvalidFrequencyGridSnapshot,
    FrequencyGridDoesNotMatchSweep,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum RunConfigurationSnapshotState {
    CapturedNotRun,
}

impl RunConfigurationSnapshotState {
    pub const fn as_str(self) -> &'static str {
        "RUN_CONFIGURATION_SNAPSHOT_CAPTURED_NOT_RUN"
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum SolverReadinessState {
    NotRun,
}

impl SolverReadinessState {
    pub const fn as_str(self) -> &'static str {
        "NOT_RUN"
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum PhysicalSiState {
    NotRun,
}

impl PhysicalSiState {
    pub const fn as_str(self) -> &'static str {
        "NOT_RUN"
    }
}

/// Immutable-by-interface identity of one exact configuration selection.
///
/// The native_document_sha256 must be computed by the Native-file caller from
/// the exact saved .bsi bytes that produced board. This module cannot independently
/// prove that the supplied in-memory BoardModel was decoded from those bytes.
/// The digest is a content identity, not an authentication signature.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct RunConfigurationSnapshot {
    schema_version: u16,
    native_document_sha256: [u8; 32],
    board_kind: BoardKind,
    board_model_digest: BoardModelDigest,
    port_configuration_id: u64,
    port_configuration_document: String,
    port_configuration_revision: String,
    port_configuration_digest: [u8; 32],
    signal_definition_id: u64,
    signal_definition_digest: [u8; 32],
    frequency_profile_id: u64,
    frequency_profile_revision: String,
    frequency_grid_snapshot_schema_version: u16,
    frequency_grid_snapshot: FrequencyGridSnapshot,
    digest: [u8; 32],
}

impl RunConfigurationSnapshot {
    /// Capture only a validated configuration selection. No solver or physical
    /// SI readiness is inferred. The supplied grid must exactly materialize the
    /// current F044 profile, not merely share its profile ID or revision.
    pub fn capture(
        board: &BoardModel,
        native_document_sha256: [u8; 32],
        port_configuration_id: u64,
        frequency_grid_snapshot: &FrequencyGridSnapshot,
    ) -> Result<Self, RunConfigurationSnapshotError> {
        board
            .reference_assignments
            .validate(board)
            .map_err(RunConfigurationSnapshotError::InvalidReferenceAssignments)?;
        board
            .signal_definitions
            .validate(board)
            .map_err(RunConfigurationSnapshotError::InvalidSignalDefinitions)?;
        board
            .port_configurations
            .validate(board)
            .map_err(RunConfigurationSnapshotError::InvalidPortConfigurations)?;

        let port = board
            .port_configurations
            .get(port_configuration_id)
            .ok_or(RunConfigurationSnapshotError::MissingPortConfiguration)?;
        let signal = board
            .signal_definitions
            .iter()
            .find(|definition| definition.id == port.signal_definition_id)
            .ok_or(RunConfigurationSnapshotError::MissingSignalDefinition)?;

        if !frequency_grid_snapshot.verify()
            || frequency_grid_snapshot.schema_version() != FREQUENCY_GRID_SNAPSHOT_SCHEMA_VERSION
        {
            return Err(RunConfigurationSnapshotError::InvalidFrequencyGridSnapshot);
        }

        let sweep = board
            .frequency_sweep
            .as_ref()
            .ok_or(RunConfigurationSnapshotError::MissingFrequencySweep)?;
        let materialized = materialize_frequency_grid(sweep)
            .map_err(RunConfigurationSnapshotError::InvalidFrequencySweep)?;
        if &materialized != frequency_grid_snapshot.grid() {
            return Err(RunConfigurationSnapshotError::FrequencyGridDoesNotMatchSweep);
        }

        let board_model_digest = BoardModelDigest::capture(board);
        let port_configuration_digest = digest_port_configuration(port);
        let signal_definition_digest = digest_signal_definition(signal);
        let grid = frequency_grid_snapshot.grid();
        let frequency_profile_id = grid.profile_id();
        let frequency_profile_revision = grid.profile_revision().to_owned();
        let frequency_grid_snapshot_schema_version = frequency_grid_snapshot.schema_version();

        let digest = digest_run_configuration(
            RUN_CONFIGURATION_SNAPSHOT_SCHEMA_VERSION,
            &native_document_sha256,
            board.kind,
            &board_model_digest.digest(),
            port.id,
            &port.document,
            &port.revision,
            &port_configuration_digest,
            signal.id,
            &signal_definition_digest,
            frequency_profile_id,
            &frequency_profile_revision,
            frequency_grid_snapshot_schema_version,
            &frequency_grid_snapshot.digest(),
        );

        Ok(Self {
            schema_version: RUN_CONFIGURATION_SNAPSHOT_SCHEMA_VERSION,
            native_document_sha256,
            board_kind: board.kind,
            board_model_digest,
            port_configuration_id: port.id,
            port_configuration_document: port.document.clone(),
            port_configuration_revision: port.revision.clone(),
            port_configuration_digest,
            signal_definition_id: signal.id,
            signal_definition_digest,
            frequency_profile_id,
            frequency_profile_revision,
            frequency_grid_snapshot_schema_version,
            frequency_grid_snapshot: frequency_grid_snapshot.clone(),
            digest,
        })
    }

    pub fn schema_version(&self) -> u16 {
        self.schema_version
    }

    pub fn native_document_sha256(&self) -> [u8; 32] {
        self.native_document_sha256
    }

    pub fn board_kind(&self) -> BoardKind {
        self.board_kind
    }

    /// Full canonical digest of all current BoardModel content.
    pub fn board_model_digest(&self) -> [u8; 32] {
        self.board_model_digest.digest()
    }

    pub fn board_model_digest_schema_version(&self) -> u16 {
        self.board_model_digest.schema_version()
    }

    pub fn port_configuration_id(&self) -> u64 {
        self.port_configuration_id
    }

    pub fn port_configuration_document(&self) -> &str {
        &self.port_configuration_document
    }

    pub fn port_configuration_revision(&self) -> &str {
        &self.port_configuration_revision
    }

    pub fn port_configuration_digest(&self) -> [u8; 32] {
        self.port_configuration_digest
    }

    pub fn signal_definition_id(&self) -> u64 {
        self.signal_definition_id
    }

    /// F042 has no SignalDefinition revision field. This digest binds its actual
    /// Single or Differential net identities without inventing a revision.
    pub fn signal_definition_digest(&self) -> [u8; 32] {
        self.signal_definition_digest
    }

    pub fn frequency_profile_id(&self) -> u64 {
        self.frequency_profile_id
    }

    pub fn frequency_profile_revision(&self) -> &str {
        &self.frequency_profile_revision
    }

    pub fn frequency_grid_snapshot_schema_version(&self) -> u16 {
        self.frequency_grid_snapshot_schema_version
    }

    pub fn frequency_grid_snapshot(&self) -> &FrequencyGridSnapshot {
        &self.frequency_grid_snapshot
    }

    pub fn digest(&self) -> [u8; 32] {
        self.digest
    }

    pub fn digest_hex(&self) -> String {
        hex(&self.digest)
    }

    pub fn state(&self) -> RunConfigurationSnapshotState {
        RunConfigurationSnapshotState::CapturedNotRun
    }

    pub fn solver_readiness(&self) -> SolverReadinessState {
        SolverReadinessState::NotRun
    }

    pub fn physical_si(&self) -> PhysicalSiState {
        PhysicalSiState::NotRun
    }

    /// Recheck the captured grid and the snapshot's own canonical digest.
    pub fn verify(&self) -> bool {
        self.schema_version == RUN_CONFIGURATION_SNAPSHOT_SCHEMA_VERSION
            && self.board_model_digest.schema_version() == BOARD_MODEL_DIGEST_SCHEMA_VERSION
            && self.frequency_grid_snapshot.verify()
            && self.frequency_grid_snapshot.schema_version()
                == self.frequency_grid_snapshot_schema_version
            && self.frequency_grid_snapshot.grid().profile_id() == self.frequency_profile_id
            && self.frequency_grid_snapshot.grid().profile_revision()
                == self.frequency_profile_revision
            && digest_run_configuration(
                self.schema_version,
                &self.native_document_sha256,
                self.board_kind,
                &self.board_model_digest.digest(),
                self.port_configuration_id,
                &self.port_configuration_document,
                &self.port_configuration_revision,
                &self.port_configuration_digest,
                self.signal_definition_id,
                &self.signal_definition_digest,
                self.frequency_profile_id,
                &self.frequency_profile_revision,
                self.frequency_grid_snapshot_schema_version,
                &self.frequency_grid_snapshot.digest(),
            ) == self.digest
    }

    /// Compare the captured identity with the current in-memory configuration
    /// and a freshly computed Native document digest. Returns false for a valid
    /// but stale snapshot; invalid current configuration is returned as an error.
    pub fn verify_against(
        &self,
        board: &BoardModel,
        native_document_sha256: [u8; 32],
        port_configuration_id: u64,
    ) -> Result<bool, RunConfigurationSnapshotError> {
        if !self.verify() {
            return Ok(false);
        }
        match Self::capture(
            board,
            native_document_sha256,
            port_configuration_id,
            &self.frequency_grid_snapshot,
        ) {
            Ok(current) => Ok(&current == self),
            Err(
                RunConfigurationSnapshotError::MissingPortConfiguration
                | RunConfigurationSnapshotError::FrequencyGridDoesNotMatchSweep,
            ) => Ok(false),
            Err(error) => Err(error),
        }
    }
}

struct CanonicalBytes(Vec<u8>);

impl CanonicalBytes {
    fn new(domain: &[u8]) -> Self {
        Self(domain.to_vec())
    }

    fn u8(&mut self, value: u8) {
        self.0.push(value);
    }

    fn u16(&mut self, value: u16) {
        self.0.extend_from_slice(&value.to_le_bytes());
    }

    fn u64(&mut self, value: u64) {
        self.0.extend_from_slice(&value.to_le_bytes());
    }

    fn i64(&mut self, value: i64) {
        self.0.extend_from_slice(&value.to_le_bytes());
    }

    fn i128(&mut self, value: i128) {
        self.0.extend_from_slice(&value.to_le_bytes());
    }

    fn raw(&mut self, value: &[u8]) {
        self.0.extend_from_slice(value);
    }

    fn string(&mut self, value: &str) {
        self.u64(value.len() as u64);
        self.raw(value.as_bytes());
    }
}

fn encode_object_id(out: &mut CanonicalBytes, id: &ObjectId) {
    let source = id.source.as_ref();
    match &source.format {
        SourceFormat::PadsAsc => out.u8(0),
        SourceFormat::Odb => out.u8(1),
        SourceFormat::Ipc2581 => out.u8(2),
        SourceFormat::KiCad => out.u8(3),
        SourceFormat::Gerber => out.u8(4),
        SourceFormat::Synthetic => out.u8(5),
        SourceFormat::Other(value) => {
            out.u8(6);
            out.string(value);
        }
    }
    out.string(&source.format_version);
    out.u64(source.files.len() as u64);
    for file in &source.files {
        out.string(&file.logical_path);
        out.raw(&file.sha256);
    }
    out.string(&source.importer_version);
    out.u64(source.conditions.len() as u64);
    for (key, value) in &source.conditions {
        out.string(key);
        out.string(value);
    }

    out.u8(match id.kind {
        ObjectKind::Frame => 0,
        ObjectKind::Layer => 1,
        ObjectKind::Material => 2,
        ObjectKind::Net => 3,
        ObjectKind::Component => 4,
        ObjectKind::Pin => 5,
        ObjectKind::Trace => 6,
        ObjectKind::Arc => 7,
        ObjectKind::Area => 8,
        ObjectKind::Cutout => 9,
        ObjectKind::Padstack => 10,
        ObjectKind::Pad => 11,
        ObjectKind::Via => 12,
        ObjectKind::Drill => 13,
        ObjectKind::Outline => 14,
        ObjectKind::Node => 15,
        ObjectKind::Edge => 16,
    });
    out.string(&id.source_object);
    out.string(&id.part);
}

fn digest_port_configuration(port: &PortConfiguration) -> [u8; 32] {
    let mut out = CanonicalBytes::new(PORT_DOMAIN);
    out.u64(port.id);
    out.u64(port.signal_definition_id);
    out.u8(match port.kind {
        PortConfigurationType::SingleEnded => 0,
        PortConfigurationType::Differential => 1,
    });
    out.string(&port.document);
    out.string(&port.revision);
    out.u8(match port.status {
        PortConfigurationStatus::ConfiguredUnvalidated => 0,
    });
    out.u64(port.ports.len() as u64);
    for item in &port.ports {
        out.u8(item.number);
        out.u8(match item.endpoint {
            PortEndpoint::Near => 0,
            PortEndpoint::Far => 1,
        });
        out.u8(match item.signal_role {
            PortSignalRole::Single => 0,
            PortSignalRole::Positive => 1,
            PortSignalRole::Negative => 2,
        });
        out.u8(match item.direction {
            PortDirection::Source => 0,
            PortDirection::Load => 1,
        });
        out.u8(match item.termination {
            PortTermination::Unspecified => 0,
            PortTermination::Open => 1,
            PortTermination::Matched => 2,
        });
        encode_object_id(&mut out, &item.signal_net);
        encode_object_id(&mut out, &item.reference_net);
        encode_object_id(&mut out, &item.signal_contact);
        encode_object_id(&mut out, &item.reference_contact);
        out.i128(item.zref_ohms.numerator());
        out.i128(item.zref_ohms.denominator());
        out.i64(item.terminal_plane.normal_x);
        out.i64(item.terminal_plane.normal_y);
    }
    sha256(&out.0)
}

fn digest_signal_definition(signal: &SignalDefinition) -> [u8; 32] {
    let mut out = CanonicalBytes::new(SIGNAL_DOMAIN);
    out.u64(signal.id);
    match &signal.nets {
        SignalNets::Single(net) => {
            out.u8(0);
            encode_object_id(&mut out, net);
        }
        SignalNets::Differential { positive, negative } => {
            out.u8(1);
            encode_object_id(&mut out, positive);
            encode_object_id(&mut out, negative);
        }
    }
    sha256(&out.0)
}

#[allow(clippy::too_many_arguments)]
fn digest_run_configuration(
    schema_version: u16,
    native_document_sha256: &[u8; 32],
    board_kind: BoardKind,
    board_model_digest: &[u8; 32],
    port_configuration_id: u64,
    port_configuration_document: &str,
    port_configuration_revision: &str,
    port_configuration_digest: &[u8; 32],
    signal_definition_id: u64,
    signal_definition_digest: &[u8; 32],
    frequency_profile_id: u64,
    frequency_profile_revision: &str,
    frequency_grid_snapshot_schema_version: u16,
    frequency_grid_digest: &[u8; 32],
) -> [u8; 32] {
    let mut out = CanonicalBytes::new(DOMAIN);
    out.u16(schema_version);
    out.raw(native_document_sha256);
    out.u8(match board_kind {
        BoardKind::Pcb => 0,
        BoardKind::BgaSubstrate => 1,
    });
    out.raw(board_model_digest);
    out.u64(port_configuration_id);
    out.string(port_configuration_document);
    out.string(port_configuration_revision);
    out.raw(port_configuration_digest);
    out.u64(signal_definition_id);
    out.raw(signal_definition_digest);
    out.u64(frequency_profile_id);
    out.string(frequency_profile_revision);
    out.u16(frequency_grid_snapshot_schema_version);
    out.raw(frequency_grid_digest);
    sha256(&out.0)
}

fn hex(bytes: &[u8]) -> String {
    const HEX: &[u8; 16] = b"0123456789abcdef";
    let mut output = String::with_capacity(bytes.len() * 2);
    for byte in bytes {
        output.push(HEX[(byte >> 4) as usize] as char);
        output.push(HEX[(byte & 0x0f) as usize] as char);
    }
    output
}

#[cfg(test)]
mod tests {
    use super::*;
    use boardsi_model::{
        materialize_frequency_grid, Arc as BoardArc, Boundary, Component, ConnectionEvidence,
        ConnectivityEdge, ConnectivityNode, ContactSite, CoordinateFrame, CopperArea, Drill,
        FrequencySweepConfiguration, FrequencySweepMode, GeometryProvenance, ImportCapability,
        ImportSource, Layer, LayerKind, Material, Net, NetRole, ObjectMeta, Orientation, Outline,
        Pad, PadRole, PadShape, Padstack, PadstackLayer, PhysicalPort, Pin, Placement, Point,
        PortConfigurations, Property, QuarterTurn, Rational, ReferenceAssignment,
        ReferenceAssignments, SignalDefinitions, SourceFile, SourceId, SourceIdentity, Trace, Via,
        ViaKind, ViaSpan, FREQUENCY_SWEEP_GRID_ALGORITHM_VERSION,
    };
    use std::sync::Arc;

    fn meta(source: &SourceId, kind: ObjectKind, name: &str) -> ObjectMeta {
        ObjectMeta {
            id: ObjectId::new(source, kind, name, ""),
            provenance: GeometryProvenance {
                source_object_type: "F046 synthetic fixture".into(),
                history: Vec::new(),
            },
        }
    }

    fn node_id(board: &BoardModel, name: &str) -> ObjectId {
        board
            .connectivity
            .nodes
            .iter()
            .find(|node| node.meta.id.source_object == name)
            .expect("fixture node")
            .meta
            .id
            .clone()
    }

    fn physical_port(
        number: u8,
        endpoint: PortEndpoint,
        signal_role: PortSignalRole,
        direction: PortDirection,
        nets: (ObjectId, ObjectId),
        contacts: (ObjectId, ObjectId),
    ) -> PhysicalPort {
        let (signal_net, reference_net) = nets;
        let (signal_contact, reference_contact) = contacts;
        PhysicalPort {
            number,
            endpoint,
            signal_role,
            direction,
            termination: PortTermination::Unspecified,
            signal_net,
            reference_net,
            signal_contact,
            reference_contact,
            zref_ohms: Rational::integer(50),
            terminal_plane: boardsi_model::PortTerminalPlane {
                normal_x: 1,
                normal_y: 0,
            },
        }
    }

    fn fixture(
        kind: PortConfigurationType,
        mode: FrequencySweepMode,
        port_revision: &str,
        signal_suffix: &str,
        stop_hz: i64,
    ) -> (BoardModel, FrequencyGridSnapshot) {
        let source: SourceId = Arc::new(SourceIdentity {
            format: SourceFormat::Synthetic,
            format_version: "F046".into(),
            files: vec![SourceFile {
                logical_path: "synthetic/f046-board.bsi".into(),
                sha256: [0x46; 32],
            }],
            importer_version: "F046-test".into(),
            conditions: Vec::new(),
        });
        let mut board = BoardModel::empty(BoardKind::Pcb);
        board.sources.push(ImportSource {
            id: source.clone(),
            producer: "F046 synthetic".into(),
            producer_version: "1".into(),
            capability: ImportCapability::default(),
        });

        let frame = meta(&source, ObjectKind::Frame, "frame");
        board.frames.push(CoordinateFrame {
            meta: frame.clone(),
            unit_label: "um".into(),
            metres_per_tick: Rational::new(1, 1_000_000).unwrap(),
            origin_m: [Rational::integer(0), Rational::integer(0)],
            orientation: Orientation::Orthogonal {
                turn: QuarterTurn::Zero,
                mirror_x: false,
            },
            source_layer_order_reversed: false,
        });
        let layer = meta(&source, ObjectKind::Layer, "L1");
        board.stackup.layers.push(Layer {
            meta: layer.clone(),
            name: "L1".into(),
            order: 0,
            kind: LayerKind::Copper,
            z_m: Property::Missing,
            thickness_m: Property::Missing,
            material: None,
        });

        let mut signal_specs: Vec<(String, i64)> = match kind {
            PortConfigurationType::SingleEnded => vec![(format!("DATA-{signal_suffix}"), 0)],
            PortConfigurationType::Differential => vec![
                (format!("DATA_P-{signal_suffix}"), 0),
                (format!("DATA_N-{signal_suffix}"), 20),
            ],
        };
        signal_specs.push(("GND".into(), 10));

        let mut net_ids = Vec::new();
        for (name, y) in &signal_specs {
            let is_reference = name == "GND";
            let net_meta = meta(&source, ObjectKind::Net, name);
            net_ids.push((name.clone(), net_meta.id.clone()));
            board.nets.push(Net {
                meta: net_meta,
                name: name.clone(),
                role: if is_reference {
                    NetRole::Ground
                } else {
                    NetRole::Signal
                },
            });
            let trace_meta = meta(&source, ObjectKind::Trace, &format!("trace-{name}"));
            let trace_id = trace_meta.id.clone();
            board.traces.push(Trace {
                meta: trace_meta,
                layer: layer.id.clone(),
                net: Some(net_ids.last().unwrap().1.clone()),
                centreline: vec![
                    Point {
                        frame: frame.id.clone(),
                        ticks: [0, *y],
                    },
                    Point {
                        frame: frame.id.clone(),
                        ticks: [100, *y],
                    },
                ],
                width_m: Rational::new(1, 100_000).unwrap(),
            });
            for (side, index) in [("near", 0usize), ("far", 1usize)] {
                let node_name = format!("{name}-{side}");
                board.connectivity.nodes.push(ConnectivityNode {
                    meta: meta(&source, ObjectKind::Node, &node_name),
                    conductor: trace_id.clone(),
                    layer: layer.id.clone(),
                    site: ContactSite::TraceVertex(index),
                });
            }
        }

        let net = |name: &str| {
            net_ids
                .iter()
                .find(|(candidate, _)| candidate == name)
                .expect("fixture net")
                .1
                .clone()
        };
        let gnd = net("GND");
        let gnd_near = node_id(&board, "GND-near");
        let gnd_far = node_id(&board, "GND-far");

        let signal_definition = match kind {
            PortConfigurationType::SingleEnded => SignalDefinition {
                id: 1,
                nets: SignalNets::Single(net(&format!("DATA-{signal_suffix}"))),
            },
            PortConfigurationType::Differential => SignalDefinition {
                id: 1,
                nets: SignalNets::Differential {
                    positive: net(&format!("DATA_P-{signal_suffix}")),
                    negative: net(&format!("DATA_N-{signal_suffix}")),
                },
            },
        };

        board.reference_assignments = ReferenceAssignments::from_records(
            &board,
            [ReferenceAssignment {
                net_id: gnd.clone(),
                document: "F046 fixture".into(),
                revision: "A".into(),
            }],
        )
        .unwrap();
        board.signal_definitions =
            SignalDefinitions::from_records(&board, [signal_definition]).unwrap();

        let ports = match kind {
            PortConfigurationType::SingleEnded => {
                let name = format!("DATA-{signal_suffix}");
                let signal = net(&name);
                vec![
                    physical_port(
                        1,
                        PortEndpoint::Near,
                        PortSignalRole::Single,
                        PortDirection::Source,
                        (signal.clone(), gnd.clone()),
                        (node_id(&board, &format!("{name}-near")), gnd_near.clone()),
                    ),
                    physical_port(
                        2,
                        PortEndpoint::Far,
                        PortSignalRole::Single,
                        PortDirection::Load,
                        (signal, gnd.clone()),
                        (node_id(&board, &format!("{name}-far")), gnd_far.clone()),
                    ),
                ]
            }
            PortConfigurationType::Differential => {
                let positive_name = format!("DATA_P-{signal_suffix}");
                let negative_name = format!("DATA_N-{signal_suffix}");
                let positive = net(&positive_name);
                let negative = net(&negative_name);
                vec![
                    physical_port(
                        1,
                        PortEndpoint::Near,
                        PortSignalRole::Positive,
                        PortDirection::Source,
                        (positive.clone(), gnd.clone()),
                        (
                            node_id(&board, &format!("{positive_name}-near")),
                            gnd_near.clone(),
                        ),
                    ),
                    physical_port(
                        2,
                        PortEndpoint::Near,
                        PortSignalRole::Negative,
                        PortDirection::Source,
                        (negative.clone(), gnd.clone()),
                        (node_id(&board, &format!("{negative_name}-near")), gnd_near),
                    ),
                    physical_port(
                        3,
                        PortEndpoint::Far,
                        PortSignalRole::Positive,
                        PortDirection::Load,
                        (positive, gnd.clone()),
                        (
                            node_id(&board, &format!("{positive_name}-far")),
                            gnd_far.clone(),
                        ),
                    ),
                    physical_port(
                        4,
                        PortEndpoint::Far,
                        PortSignalRole::Negative,
                        PortDirection::Load,
                        (negative, gnd),
                        (node_id(&board, &format!("{negative_name}-far")), gnd_far),
                    ),
                ]
            }
        };
        board.port_configurations = boardsi_model::PortConfigurations::from_records(
            &board,
            [PortConfiguration {
                id: 11,
                signal_definition_id: 1,
                kind,
                ports,
                document: "F046-native-document".into(),
                revision: port_revision.into(),
                status: PortConfigurationStatus::ConfiguredUnvalidated,
            }],
        )
        .unwrap();

        let sweep = FrequencySweepConfiguration {
            id: 21,
            revision: "sweep-A".into(),
            mode,
            start_hz: if mode == FrequencySweepMode::Linear {
                Rational::integer(0)
            } else {
                Rational::integer(1_000_000)
            },
            stop_hz: Rational::integer(stop_hz),
            point_count: 17,
            include_dc: true,
            grid_algorithm_version: FREQUENCY_SWEEP_GRID_ALGORITHM_VERSION,
        };
        board.frequency_sweep = Some(sweep.clone());
        let grid = materialize_frequency_grid(&sweep).unwrap();
        (board, FrequencyGridSnapshot::capture(grid))
    }

    #[test]
    fn captures_single_ended_linear_snapshot_without_promoting_readiness() {
        let (board, grid) = fixture(
            PortConfigurationType::SingleEnded,
            FrequencySweepMode::Linear,
            "A",
            "A",
            30_000_000_000,
        );
        let snapshot = RunConfigurationSnapshot::capture(&board, [0x11; 32], 11, &grid).unwrap();
        assert!(snapshot.verify());
        assert_eq!(
            snapshot.state(),
            RunConfigurationSnapshotState::CapturedNotRun
        );
        assert_eq!(
            snapshot.state().as_str(),
            "RUN_CONFIGURATION_SNAPSHOT_CAPTURED_NOT_RUN"
        );
        assert_eq!(snapshot.solver_readiness(), SolverReadinessState::NotRun);
        assert_eq!(snapshot.solver_readiness().as_str(), "NOT_RUN");
        assert_eq!(snapshot.physical_si(), PhysicalSiState::NotRun);
        assert_eq!(snapshot.physical_si().as_str(), "NOT_RUN");
        assert_eq!(snapshot.port_configuration_revision(), "A");
        assert_eq!(snapshot.frequency_profile_id(), 21);
        assert_eq!(snapshot.frequency_profile_revision(), "sweep-A");
    }

    #[test]
    fn captures_differential_logarithmic_snapshot() {
        let (board, grid) = fixture(
            PortConfigurationType::Differential,
            FrequencySweepMode::Logarithmic,
            "A",
            "A",
            30_000_000_000,
        );
        let snapshot = RunConfigurationSnapshot::capture(&board, [0x11; 32], 11, &grid).unwrap();
        assert!(snapshot.verify());
        assert_eq!(snapshot.signal_definition_id(), 1);
        assert_eq!(snapshot.frequency_grid_snapshot_schema_version(), 1);
    }

    #[test]
    fn native_document_digest_changes_snapshot_identity() {
        let (board, grid) = fixture(
            PortConfigurationType::SingleEnded,
            FrequencySweepMode::Linear,
            "A",
            "A",
            30_000_000_000,
        );
        let first = RunConfigurationSnapshot::capture(&board, [0x11; 32], 11, &grid).unwrap();
        let second = RunConfigurationSnapshot::capture(&board, [0x12; 32], 11, &grid).unwrap();
        assert_ne!(first.digest(), second.digest());
    }

    #[test]
    fn port_revision_changes_snapshot_identity() {
        let (board_a, grid_a) = fixture(
            PortConfigurationType::SingleEnded,
            FrequencySweepMode::Linear,
            "A",
            "A",
            30_000_000_000,
        );
        let (board_b, grid_b) = fixture(
            PortConfigurationType::SingleEnded,
            FrequencySweepMode::Linear,
            "B",
            "A",
            30_000_000_000,
        );
        let a = RunConfigurationSnapshot::capture(&board_a, [0x11; 32], 11, &grid_a).unwrap();
        let b = RunConfigurationSnapshot::capture(&board_b, [0x11; 32], 11, &grid_b).unwrap();
        assert_ne!(a.port_configuration_digest(), b.port_configuration_digest());
        assert_ne!(a.digest(), b.digest());
    }

    #[test]
    fn signal_definition_semantics_change_snapshot_identity() {
        let (board_a, grid_a) = fixture(
            PortConfigurationType::Differential,
            FrequencySweepMode::Logarithmic,
            "A",
            "A",
            30_000_000_000,
        );
        let (board_b, grid_b) = fixture(
            PortConfigurationType::Differential,
            FrequencySweepMode::Logarithmic,
            "A",
            "B",
            30_000_000_000,
        );
        let a = RunConfigurationSnapshot::capture(&board_a, [0x11; 32], 11, &grid_a).unwrap();
        let b = RunConfigurationSnapshot::capture(&board_b, [0x11; 32], 11, &grid_b).unwrap();
        assert_ne!(a.signal_definition_digest(), b.signal_definition_digest());
        assert_ne!(a.digest(), b.digest());
    }

    #[test]
    fn changed_frequency_profile_changes_digest_and_stale_grid_is_rejected() {
        let (mut board, grid) = fixture(
            PortConfigurationType::SingleEnded,
            FrequencySweepMode::Logarithmic,
            "A",
            "A",
            30_000_000_000,
        );
        let before = RunConfigurationSnapshot::capture(&board, [0x11; 32], 11, &grid).unwrap();
        board.frequency_sweep.as_mut().unwrap().stop_hz = Rational::integer(29_000_000_000);
        let error = RunConfigurationSnapshot::capture(&board, [0x11; 32], 11, &grid).unwrap_err();
        assert_eq!(
            error,
            RunConfigurationSnapshotError::FrequencyGridDoesNotMatchSweep
        );
        assert!(before.verify());
    }

    #[test]
    fn unknown_port_configuration_fails_closed() {
        let (board, grid) = fixture(
            PortConfigurationType::SingleEnded,
            FrequencySweepMode::Linear,
            "A",
            "A",
            30_000_000_000,
        );
        let error = RunConfigurationSnapshot::capture(&board, [0x11; 32], 99, &grid).unwrap_err();
        assert_eq!(
            error,
            RunConfigurationSnapshotError::MissingPortConfiguration
        );
    }

    #[test]
    fn verify_against_detects_stale_port_revision_and_document_identity() {
        let (board_a, grid_a) = fixture(
            PortConfigurationType::SingleEnded,
            FrequencySweepMode::Linear,
            "A",
            "A",
            30_000_000_000,
        );
        let snapshot =
            RunConfigurationSnapshot::capture(&board_a, [0x11; 32], 11, &grid_a).unwrap();
        let (board_b, _) = fixture(
            PortConfigurationType::SingleEnded,
            FrequencySweepMode::Linear,
            "B",
            "A",
            30_000_000_000,
        );
        assert!(!snapshot.verify_against(&board_b, [0x11; 32], 11).unwrap());
        assert!(!snapshot.verify_against(&board_a, [0x12; 32], 11).unwrap());
        assert!(snapshot.verify_against(&board_a, [0x11; 32], 11).unwrap());
    }

    #[test]
    fn port_impedance_changes_semantic_snapshot_identity() {
        let (mut board, grid) = fixture(
            PortConfigurationType::SingleEnded,
            FrequencySweepMode::Linear,
            "A",
            "A",
            30_000_000_000,
        );
        let before = RunConfigurationSnapshot::capture(&board, [0x11; 32], 11, &grid).unwrap();
        let mut port = board.port_configurations.get(11).unwrap().clone();
        port.ports[0].zref_ohms = Rational::integer(75);
        board.port_configurations =
            boardsi_model::PortConfigurations::from_records(&board, [port]).unwrap();
        let after = RunConfigurationSnapshot::capture(&board, [0x11; 32], 11, &grid).unwrap();
        assert_ne!(
            before.port_configuration_digest(),
            after.port_configuration_digest()
        );
        assert_ne!(before.digest(), after.digest());
    }

    #[test]
    fn verify_against_returns_false_for_valid_changed_frequency_sweep() {
        let (mut board, grid) = fixture(
            PortConfigurationType::SingleEnded,
            FrequencySweepMode::Logarithmic,
            "A",
            "A",
            30_000_000_000,
        );
        let snapshot = RunConfigurationSnapshot::capture(&board, [0x11; 32], 11, &grid).unwrap();
        board.frequency_sweep.as_mut().unwrap().stop_hz = Rational::integer(29_000_000_000);
        assert!(!snapshot.verify_against(&board, [0x11; 32], 11).unwrap());
    }

    #[test]
    fn verify_against_returns_false_when_selected_port_is_removed() {
        let (mut board, grid) = fixture(
            PortConfigurationType::SingleEnded,
            FrequencySweepMode::Linear,
            "A",
            "A",
            30_000_000_000,
        );
        let snapshot = RunConfigurationSnapshot::capture(&board, [0x11; 32], 11, &grid).unwrap();
        let mut configurations = std::mem::take(&mut board.port_configurations);
        configurations.remove(&board, 11).unwrap();
        board.port_configurations = configurations;
        assert!(!snapshot.verify_against(&board, [0x11; 32], 11).unwrap());
    }

    #[test]
    fn run_snapshot_digest_has_stable_independent_golden_vector() {
        let digest = digest_run_configuration(
            2,
            &[0x11; 32],
            BoardKind::Pcb,
            &[0x55; 32],
            2,
            "doc",
            "rev",
            &[0x22; 32],
            3,
            &[0x33; 32],
            4,
            "sweep",
            1,
            &[0x44; 32],
        );
        assert_eq!(
            hex(&digest),
            "888dd65e52ca6ab419b46ca4614ede6d8820e7779d30d17103d9bab88e3820a0"
        );
    }
    #[test]
    fn verify_against_rejects_unselected_board_geometry_change() {
        let (mut board, grid) = fixture(
            PortConfigurationType::SingleEnded,
            FrequencySweepMode::Linear,
            "A",
            "A",
            30_000_000_000,
        );
        let snapshot = RunConfigurationSnapshot::capture(&board, [0x11; 32], 11, &grid).unwrap();
        let captured_board_digest = snapshot.board_model_digest();
        assert_eq!(
            snapshot.board_model_digest_schema_version(),
            BOARD_MODEL_DIGEST_SCHEMA_VERSION
        );
        assert!(snapshot.verify());

        // The selected port and frequency grid are unchanged. An unrelated trace
        // geometry edit must nevertheless invalidate the full BoardModel identity.
        board.traces[0].width_m = Rational::new(2, 100_000).unwrap();
        assert!(snapshot.verify());
        assert!(!snapshot.verify_against(&board, [0x11; 32], 11).unwrap());
        assert_ne!(
            captured_board_digest,
            BoardModelDigest::capture(&board).digest()
        );
    }

    #[test]
    fn all_22_board_model_top_level_fields_change_the_digest() {
        fn fresh() -> BoardModel {
            fixture(
                PortConfigurationType::SingleEnded,
                FrequencySweepMode::Linear,
                "A",
                "A",
                30_000_000_000,
            )
            .0
        }
        fn assert_changed(mut board: BoardModel, edit: impl FnOnce(&mut BoardModel)) {
            let before = BoardModelDigest::capture(&board);
            edit(&mut board);
            assert_ne!(before, BoardModelDigest::capture(&board));
        }

        // 1. kind
        assert_changed(fresh(), |board| board.kind = BoardKind::BgaSubstrate);
        // 2. sources
        assert_changed(fresh(), |board| {
            board.sources[0].producer.push_str("-changed")
        });
        // 3. frames
        assert_changed(fresh(), |board| {
            board.frames[0].unit_label.push_str("-changed")
        });
        // 4. stackup
        assert_changed(fresh(), |board| {
            board.stackup.layers[0].name.push_str("-changed")
        });
        // 5. materials
        assert_changed(fresh(), |board| {
            let source = board.sources[0].id.clone();
            board.materials.push(Material {
                meta: meta(&source, ObjectKind::Material, "MAT1"),
                name: "FR4".into(),
                dk: Property::Missing,
                df: Property::Missing,
                conductivity_s_per_m: Property::Missing,
                valid_band: Property::Missing,
            });
        });
        // 6. nets
        assert_changed(fresh(), |board| board.nets[0].name.push_str("-changed"));
        // 7. reference assignments
        assert_changed(fresh(), |board| {
            let mut record = board.reference_assignments.iter().next().unwrap().clone();
            record.revision.push_str("-changed");
            let updated = ReferenceAssignments::from_records(board, [record]).unwrap();
            board.reference_assignments = updated;
        });
        // 8. signal definitions
        assert_changed(fresh(), |board| {
            let mut record = board.signal_definitions.iter().next().unwrap().clone();
            record.id += 1;
            let updated = SignalDefinitions::from_records(board, [record]).unwrap();
            board.signal_definitions = updated;
        });
        // 9. port configurations
        assert_changed(fresh(), |board| {
            let mut record = board.port_configurations.get(11).unwrap().clone();
            record.revision.push_str("-changed");
            let updated = PortConfigurations::from_records(board, [record]).unwrap();
            board.port_configurations = updated;
        });
        // 10. frequency sweep
        assert_changed(fresh(), |board| {
            board
                .frequency_sweep
                .as_mut()
                .unwrap()
                .revision
                .push_str("-changed");
        });

        // Shared IDs/coordinates for the remaining geometry and graph fixtures.
        let source = |board: &BoardModel| board.sources[0].id.clone();
        let frame = |board: &BoardModel| board.frames[0].meta.id.clone();
        let layer = |board: &BoardModel| board.stackup.layers[0].meta.id.clone();
        let signal_net = |board: &BoardModel| {
            board
                .nets
                .iter()
                .find(|net| net.name != "GND")
                .unwrap()
                .meta
                .id
                .clone()
        };
        let point = |frame_id: ObjectId, x, y| Point {
            frame: frame_id,
            ticks: [x, y],
        };

        // 11. components
        assert_changed(fresh(), |board| {
            let src = source(board);
            let frm = frame(board);
            board.components.push(Component {
                meta: meta(&src, ObjectKind::Component, "U1"),
                reference: "U1".into(),
                placement: Placement {
                    position: point(frm, 10, 20),
                    orientation: Orientation::Orthogonal {
                        turn: QuarterTurn::Zero,
                        mirror_x: false,
                    },
                    bottom_side: false,
                },
            });
        });
        // 12. pins
        assert_changed(fresh(), |board| {
            let src = source(board);
            let net = signal_net(board);
            board.pins.push(Pin {
                meta: meta(&src, ObjectKind::Pin, "U1.1"),
                component: ObjectId::new(&src, ObjectKind::Component, "U1", ""),
                number: "1".into(),
                pad: ObjectId::new(&src, ObjectKind::Pad, "U1.1", ""),
                net: Some(net),
            });
        });
        // 13. traces
        assert_changed(fresh(), |board| {
            board.traces[0].width_m = Rational::new(2, 100_000).unwrap();
        });
        // 14. arcs
        assert_changed(fresh(), |board| {
            let src = source(board);
            let frm = frame(board);
            let lyr = layer(board);
            let net = signal_net(board);
            board.arcs.push(BoardArc {
                meta: meta(&src, ObjectKind::Arc, "ARC1"),
                layer: lyr,
                net: Some(net),
                centre: point(frm.clone(), 50, 50),
                start: point(frm.clone(), 0, 50),
                end: point(frm, 50, 100),
                clockwise: false,
                width_m: Rational::new(1, 100_000).unwrap(),
            });
        });
        // 15. copper areas
        assert_changed(fresh(), |board| {
            let src = source(board);
            let lyr = layer(board);
            let net = signal_net(board);
            board.areas.push(CopperArea {
                meta: meta(&src, ObjectKind::Area, "GND-AREA"),
                layer: lyr,
                net: Some(net),
                outer: Boundary {
                    segments: Vec::new(),
                },
                cutouts: Vec::new(),
            });
        });
        // 16. padstacks
        assert_changed(fresh(), |board| {
            let src = source(board);
            let lyr = layer(board);
            board.padstacks.push(Padstack {
                meta: meta(&src, ObjectKind::Padstack, "PS1"),
                entries: vec![PadstackLayer {
                    layer: lyr,
                    role: PadRole::Conductive,
                    shape: PadShape::Circle {
                        diameter_m: Rational::new(1, 100_000).unwrap(),
                    },
                }],
            });
        });
        // 17. pads
        assert_changed(fresh(), |board| {
            let src = source(board);
            let frm = frame(board);
            let padstack = ObjectId::new(&src, ObjectKind::Padstack, "PS1", "");
            let net = signal_net(board);
            board.pads.push(Pad {
                meta: meta(&src, ObjectKind::Pad, "PAD1"),
                position: point(frm, 20, 30),
                orientation: Orientation::Orthogonal {
                    turn: QuarterTurn::Zero,
                    mirror_x: false,
                },
                padstack,
                net: Some(net),
            });
        });
        // 18. drills
        assert_changed(fresh(), |board| {
            let src = source(board);
            let lyr = layer(board);
            board.drills.push(Drill {
                meta: meta(&src, ObjectKind::Drill, "DRILL1"),
                diameter_m: Rational::new(2, 100_000).unwrap(),
                plated: true,
                span: ViaSpan {
                    first_layer: lyr.clone(),
                    last_layer: lyr,
                },
            });
        });
        // 19. vias
        assert_changed(fresh(), |board| {
            let src = source(board);
            let frm = frame(board);
            let lyr = layer(board);
            let drill = ObjectId::new(&src, ObjectKind::Drill, "DRILL1", "");
            let padstack = ObjectId::new(&src, ObjectKind::Padstack, "PS1", "");
            let net = signal_net(board);
            board.vias.push(Via {
                meta: meta(&src, ObjectKind::Via, "VIA1"),
                position: point(frm, 40, 40),
                padstack,
                drill,
                span: ViaSpan {
                    first_layer: lyr.clone(),
                    last_layer: lyr.clone(),
                },
                kind: ViaKind::Through,
                net: Some(net),
                connected_layers: vec![lyr],
            });
        });
        // 20. outlines
        assert_changed(fresh(), |board| {
            let src = source(board);
            board.outlines.push(Outline {
                meta: meta(&src, ObjectKind::Outline, "OUTLINE1"),
                outer: Boundary {
                    segments: Vec::new(),
                },
                cutouts: Vec::new(),
            });
        });
        // 21. connectivity (node and edge content)
        assert_changed(fresh(), |board| {
            let frm = frame(board);
            board.connectivity.nodes[0].site = ContactSite::TraceInterior(point(frm, 25, 0));
        });
        assert_changed(fresh(), |board| {
            let src = source(board);
            let a = board.connectivity.nodes[0].meta.id.clone();
            let b = board.connectivity.nodes[1].meta.id.clone();
            board.connectivity.edges.push(ConnectivityEdge {
                meta: meta(&src, ObjectKind::Edge, "EDGE1"),
                a,
                b,
                evidence: ConnectionEvidence::SameLayerContact {
                    evidence: "synthetic edge".into(),
                },
            });
        });
        // 22. persistence_read_only
        assert_changed(fresh(), |board| board.persistence_read_only = true);
    }

}
