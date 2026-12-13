//! F_047 deterministic content identity for the complete Canonical BoardModel.
//! This is a runtime identity boundary, not source authentication or physical SI proof.
use crate::digest::Sha256;
use boardsi_model::{
    Arc, BoardKind, BoardModel, Boundary, BoundarySegment, CapabilityState, Component,
    ConnectionEvidence, ConnectivityEdge, ConnectivityNode, ContactSite, ConversionQuality,
    CoordinateFrame, CopperArea, Cutout, DielectricKind, Drill, FrequencyRange,
    FrequencySweepConfiguration, FrequencySweepMode, GeometryProvenance, ImportCapability,
    ImportSource, Layer, LayerKind, Material, Net, NetRole, ObjectId, ObjectKind, ObjectMeta,
    Orientation, Outline, Pad, PadRole, PadShape, Padstack, PadstackLayer, PhysicalPort, Pin,
    Placement, PortConfiguration, PortConfigurationStatus, PortConfigurationType, PortDirection,
    PortEndpoint, PortSignalRole, PortTermination, Property, PropertySource, QuarterTurn, Rational,
    ReferenceAssignment, SignalDefinition, SignalNets, SourceFile, SourceFormat, SourceIdentity,
    Trace, Via, ViaKind, ViaSpan,
};

pub const BOARD_MODEL_DIGEST_SCHEMA_VERSION: u16 = 1;
const DOMAIN: &[u8] = b"BoardSI/BoardModelDigest/v1\0";

/// Immutable digest of all current BoardModel fields and their nested content.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct BoardModelDigest {
    schema_version: u16,
    digest: [u8; 32],
}

impl BoardModelDigest {
    /// Calculate the canonical digest directly from the current model.
    pub fn capture(board: &BoardModel) -> Self {
        let mut encoder = CanonicalEncoder::new(DOMAIN);
        encoder.board_model(board);
        Self {
            schema_version: BOARD_MODEL_DIGEST_SCHEMA_VERSION,
            digest: encoder.finish(),
        }
    }

    pub fn schema_version(&self) -> u16 {
        self.schema_version
    }

    pub fn digest(&self) -> [u8; 32] {
        self.digest
    }

    pub fn digest_hex(&self) -> String {
        hex(&self.digest)
    }

    /// Recalculate the complete model identity. No caller-supplied model digest is trusted.
    pub fn verify(&self, board: &BoardModel) -> bool {
        self.schema_version == BOARD_MODEL_DIGEST_SCHEMA_VERSION
            && Self::capture(board).digest == self.digest
    }
}

struct CanonicalEncoder {
    hasher: Sha256,
}

impl CanonicalEncoder {
    fn new(domain: &[u8]) -> Self {
        let mut hasher = Sha256::new();
        hasher.update(domain);
        Self { hasher }
    }

    fn finish(self) -> [u8; 32] {
        self.hasher.finalize()
    }

    fn raw(&mut self, value: &[u8]) {
        self.hasher.update(value);
    }

    fn count(&mut self, value: usize) {
        self.u64(value as u64);
    }

    fn u8(&mut self, value: u8) {
        self.raw(&[value]);
    }

    fn bool(&mut self, value: bool) {
        self.u8(u8::from(value));
    }

    fn u16(&mut self, value: u16) {
        self.raw(&value.to_le_bytes());
    }

    fn u32(&mut self, value: u32) {
        self.raw(&value.to_le_bytes());
    }

    fn u64(&mut self, value: u64) {
        self.raw(&value.to_le_bytes());
    }

    fn i64(&mut self, value: i64) {
        self.raw(&value.to_le_bytes());
    }

    fn i128(&mut self, value: i128) {
        self.raw(&value.to_le_bytes());
    }

    fn f64(&mut self, value: f64) {
        self.u64(value.to_bits());
    }

    fn string(&mut self, value: &str) {
        self.count(value.len());
        self.raw(value.as_bytes());
    }

    fn option<T>(&mut self, value: Option<&T>, encode: impl FnOnce(&mut Self, &T)) {
        match value {
            Some(value) => {
                self.u8(1);
                encode(self, value);
            }
            None => self.u8(0),
        }
    }

    fn rational(&mut self, value: Rational) {
        self.i128(value.numerator());
        self.i128(value.denominator());
    }

    fn board_kind(&mut self, value: BoardKind) {
        self.u8(match value {
            BoardKind::Pcb => 0,
            BoardKind::BgaSubstrate => 1,
        });
    }

    fn source_format(&mut self, value: &SourceFormat) {
        match value {
            SourceFormat::PadsAsc => self.u8(0),
            SourceFormat::Odb => self.u8(1),
            SourceFormat::Ipc2581 => self.u8(2),
            SourceFormat::KiCad => self.u8(3),
            SourceFormat::Gerber => self.u8(4),
            SourceFormat::Synthetic => self.u8(5),
            SourceFormat::Other(value) => {
                self.u8(6);
                self.string(value);
            }
        }
    }

    fn source_file(&mut self, value: &SourceFile) {
        self.string(&value.logical_path);
        self.raw(&value.sha256);
    }

    fn source_identity(&mut self, value: &SourceIdentity) {
        self.source_format(&value.format);
        self.string(&value.format_version);
        self.count(value.files.len());
        for file in &value.files {
            self.source_file(file);
        }
        self.string(&value.importer_version);
        self.count(value.conditions.len());
        for (key, item) in &value.conditions {
            self.string(key);
            self.string(item);
        }
    }

    fn object_kind(&mut self, value: ObjectKind) {
        self.u8(match value {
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
    }

    fn object_id(&mut self, value: &ObjectId) {
        self.source_identity(value.source.as_ref());
        self.object_kind(value.kind);
        self.string(&value.source_object);
        self.string(&value.part);
    }

    fn capability_state(&mut self, value: CapabilityState) {
        self.u8(match value {
            CapabilityState::Complete => 0,
            CapabilityState::Partial => 1,
            CapabilityState::Missing => 2,
            CapabilityState::Conflicting => 3,
        });
    }

    fn import_capability(&mut self, value: &ImportCapability) {
        self.capability_state(value.geometry);
        self.capability_state(value.net);
        self.capability_state(value.pin_pad);
        self.capability_state(value.stackup);
        self.capability_state(value.reference);
        self.capability_state(value.model);
        self.count(value.object_coverage.len());
        for item in &value.object_coverage {
            self.string(item);
        }
    }

    fn import_source(&mut self, value: &ImportSource) {
        self.source_identity(value.id.as_ref());
        self.string(&value.producer);
        self.string(&value.producer_version);
        self.import_capability(&value.capability);
    }

    fn conversion_quality(&mut self, value: ConversionQuality) {
        self.u8(match value {
            ConversionQuality::Exact => 0,
            ConversionQuality::Approximate => 1,
            ConversionQuality::Lossy => 2,
            ConversionQuality::Pending => 3,
        });
    }

    fn provenance(&mut self, value: &GeometryProvenance) {
        self.string(&value.source_object_type);
        self.count(value.history.len());
        for step in &value.history {
            self.string(&step.operation);
            self.conversion_quality(step.quality);
            self.option(step.max_error_m.as_ref(), |out, item| out.rational(*item));
            self.string(&step.note);
        }
    }

    fn meta(&mut self, value: &ObjectMeta) {
        self.object_id(&value.id);
        self.provenance(&value.provenance);
    }

    fn quarter_turn(&mut self, value: QuarterTurn) {
        self.u8(match value {
            QuarterTurn::Zero => 0,
            QuarterTurn::One => 1,
            QuarterTurn::Two => 2,
            QuarterTurn::Three => 3,
        });
    }

    fn orientation(&mut self, value: &Orientation) {
        match value {
            Orientation::Orthogonal { turn, mirror_x } => {
                self.u8(0);
                self.quarter_turn(*turn);
                self.bool(*mirror_x);
            }
            Orientation::PendingRotation { radians, mirror_x } => {
                self.u8(1);
                self.f64(*radians);
                self.bool(*mirror_x);
            }
        }
    }

    fn point(&mut self, value: &boardsi_model::Point) {
        self.object_id(&value.frame);
        self.i64(value.ticks[0]);
        self.i64(value.ticks[1]);
    }

    fn coordinate_frame(&mut self, value: &CoordinateFrame) {
        self.meta(&value.meta);
        self.string(&value.unit_label);
        self.rational(value.metres_per_tick);
        self.rational(value.origin_m[0]);
        self.rational(value.origin_m[1]);
        self.orientation(&value.orientation);
        self.bool(value.source_layer_order_reversed);
    }

    fn property_source(&mut self, value: &PropertySource) {
        self.string(&value.document);
        self.string(&value.revision);
        self.string(&value.method);
        self.option(value.reference_frequency_hz.as_ref(), |out, item| {
            out.f64(*item)
        });
        self.option(value.temperature_c.as_ref(), |out, item| out.f64(*item));
    }

    fn property<T>(&mut self, value: &Property<T>, encode: impl FnOnce(&mut Self, &T)) {
        match value {
            Property::Missing => self.u8(0),
            Property::Assumed { value, source } => {
                self.u8(1);
                encode(self, value);
                self.property_source(source);
            }
            Property::Confirmed { value, source } => {
                self.u8(2);
                encode(self, value);
                self.property_source(source);
            }
        }
    }

    fn frequency_range(&mut self, value: &FrequencyRange) {
        self.f64(value.min_hz);
        self.f64(value.max_hz);
    }

    fn material(&mut self, value: &Material) {
        self.meta(&value.meta);
        self.string(&value.name);
        self.property(&value.dk, |out, item| out.f64(*item));
        self.property(&value.df, |out, item| out.f64(*item));
        self.property(&value.conductivity_s_per_m, |out, item| out.f64(*item));
        self.property(&value.valid_band, |out, item| out.frequency_range(item));
    }

    fn dielectric_kind(&mut self, value: DielectricKind) {
        self.u8(match value {
            DielectricKind::Core => 0,
            DielectricKind::Prepreg => 1,
            DielectricKind::Other => 2,
        });
    }

    fn layer_kind(&mut self, value: LayerKind) {
        match value {
            LayerKind::Copper => self.u8(0),
            LayerKind::Dielectric(kind) => {
                self.u8(1);
                self.dielectric_kind(kind);
            }
            LayerKind::Mask => self.u8(2),
            LayerKind::Other => self.u8(3),
        }
    }

    fn layer(&mut self, value: &Layer) {
        self.meta(&value.meta);
        self.string(&value.name);
        self.u32(value.order);
        self.layer_kind(value.kind);
        self.property(&value.z_m, |out, item| out.rational(*item));
        self.property(&value.thickness_m, |out, item| out.rational(*item));
        self.option(value.material.as_ref(), |out, item| out.object_id(item));
    }

    fn net_role(&mut self, value: NetRole) {
        self.u8(match value {
            NetRole::Signal => 0,
            NetRole::Ground => 1,
            NetRole::Power => 2,
            NetRole::Floating => 3,
            NetRole::Unknown => 4,
        });
    }

    fn net(&mut self, value: &Net) {
        self.meta(&value.meta);
        self.string(&value.name);
        self.net_role(value.role);
    }

    fn placement(&mut self, value: &Placement) {
        self.point(&value.position);
        self.orientation(&value.orientation);
        self.bool(value.bottom_side);
    }

    fn component(&mut self, value: &Component) {
        self.meta(&value.meta);
        self.string(&value.reference);
        self.placement(&value.placement);
    }

    fn pin(&mut self, value: &Pin) {
        self.meta(&value.meta);
        self.object_id(&value.component);
        self.string(&value.number);
        self.object_id(&value.pad);
        self.option(value.net.as_ref(), |out, item| out.object_id(item));
    }

    fn trace(&mut self, value: &Trace) {
        self.meta(&value.meta);
        self.object_id(&value.layer);
        self.option(value.net.as_ref(), |out, item| out.object_id(item));
        self.count(value.centreline.len());
        for point in &value.centreline {
            self.point(point);
        }
        self.rational(value.width_m);
    }

    fn arc(&mut self, value: &Arc) {
        self.meta(&value.meta);
        self.object_id(&value.layer);
        self.option(value.net.as_ref(), |out, item| out.object_id(item));
        self.point(&value.centre);
        self.point(&value.start);
        self.point(&value.end);
        self.bool(value.clockwise);
        self.rational(value.width_m);
    }

    fn boundary_segment(&mut self, value: &BoundarySegment) {
        match value {
            BoundarySegment::Line { start, end } => {
                self.u8(0);
                self.point(start);
                self.point(end);
            }
            BoundarySegment::Arc {
                centre,
                start,
                end,
                clockwise,
            } => {
                self.u8(1);
                self.point(centre);
                self.point(start);
                self.point(end);
                self.bool(*clockwise);
            }
        }
    }

    fn boundary(&mut self, value: &Boundary) {
        self.count(value.segments.len());
        for segment in &value.segments {
            self.boundary_segment(segment);
        }
    }

    fn cutout(&mut self, value: &Cutout) {
        self.meta(&value.meta);
        self.boundary(&value.boundary);
    }

    fn copper_area(&mut self, value: &CopperArea) {
        self.meta(&value.meta);
        self.object_id(&value.layer);
        self.option(value.net.as_ref(), |out, item| out.object_id(item));
        self.boundary(&value.outer);
        self.count(value.cutouts.len());
        for cutout in &value.cutouts {
            self.cutout(cutout);
        }
    }

    fn pad_shape(&mut self, value: &PadShape) {
        match value {
            PadShape::Circle { diameter_m } => {
                self.u8(0);
                self.rational(*diameter_m);
            }
            PadShape::Rectangle { size_m } => {
                self.u8(1);
                self.rational(size_m[0]);
                self.rational(size_m[1]);
            }
            PadShape::Annulus {
                outer_diameter_m,
                inner_diameter_m,
            } => {
                self.u8(2);
                self.rational(*outer_diameter_m);
                self.rational(*inner_diameter_m);
            }
            PadShape::Thermal {
                round,
                centre_size_m,
                outer_size_m,
                spoke_width_m,
                first_spoke_degrees,
                spoke_count,
            } => {
                self.u8(3);
                self.bool(*round);
                self.rational(*centre_size_m);
                self.rational(*outer_size_m);
                self.rational(*spoke_width_m);
                self.u16(*first_spoke_degrees);
                self.u32(*spoke_count);
            }
            PadShape::Custom(boundary) => {
                self.u8(4);
                self.boundary(boundary);
            }
        }
    }

    fn pad_role(&mut self, value: PadRole) {
        self.u8(match value {
            PadRole::Conductive => 0,
            PadRole::AntiPad => 1,
            PadRole::Clearance => 2,
        });
    }

    fn padstack_layer(&mut self, value: &PadstackLayer) {
        self.object_id(&value.layer);
        self.pad_role(value.role);
        self.pad_shape(&value.shape);
    }

    fn padstack(&mut self, value: &Padstack) {
        self.meta(&value.meta);
        self.count(value.entries.len());
        for entry in &value.entries {
            self.padstack_layer(entry);
        }
    }

    fn pad(&mut self, value: &Pad) {
        self.meta(&value.meta);
        self.point(&value.position);
        self.orientation(&value.orientation);
        self.object_id(&value.padstack);
        self.option(value.net.as_ref(), |out, item| out.object_id(item));
    }

    fn via_span(&mut self, value: &ViaSpan) {
        self.object_id(&value.first_layer);
        self.object_id(&value.last_layer);
    }

    fn drill(&mut self, value: &Drill) {
        self.meta(&value.meta);
        self.rational(value.diameter_m);
        self.bool(value.plated);
        self.via_span(&value.span);
    }

    fn via_kind(&mut self, value: ViaKind) {
        self.u8(match value {
            ViaKind::Through => 0,
            ViaKind::Blind => 1,
            ViaKind::Buried => 2,
            ViaKind::Microvia => 3,
        });
    }

    fn via(&mut self, value: &Via) {
        self.meta(&value.meta);
        self.point(&value.position);
        self.object_id(&value.padstack);
        self.object_id(&value.drill);
        self.via_span(&value.span);
        self.via_kind(value.kind);
        self.option(value.net.as_ref(), |out, item| out.object_id(item));
        self.count(value.connected_layers.len());
        for layer in &value.connected_layers {
            self.object_id(layer);
        }
    }

    fn outline(&mut self, value: &Outline) {
        self.meta(&value.meta);
        self.boundary(&value.outer);
        self.count(value.cutouts.len());
        for cutout in &value.cutouts {
            self.cutout(cutout);
        }
    }

    fn contact_site(&mut self, value: &ContactSite) {
        match value {
            ContactSite::TraceVertex(index) => {
                self.u8(0);
                self.u64(*index as u64);
            }
            ContactSite::TraceInterior(point) => {
                self.u8(1);
                self.point(point);
            }
            ContactSite::ArcStart => self.u8(2),
            ContactSite::ArcEnd => self.u8(3),
            ContactSite::PadCentre => self.u8(4),
            ContactSite::ViaCentre => self.u8(5),
            ContactSite::AreaWitness { point, evidence } => {
                self.u8(6);
                self.point(point);
                self.string(evidence);
            }
            ContactSite::AreaInterior(point) => {
                self.u8(7);
                self.point(point);
            }
        }
    }

    fn connectivity_node(&mut self, value: &ConnectivityNode) {
        self.meta(&value.meta);
        self.object_id(&value.conductor);
        self.object_id(&value.layer);
        self.contact_site(&value.site);
    }

    fn connection_evidence(&mut self, value: &ConnectionEvidence) {
        match value {
            ConnectionEvidence::SameLayerContact { evidence } => {
                self.u8(0);
                self.string(evidence);
            }
            ConnectionEvidence::ViaBarrel { via } => {
                self.u8(1);
                self.object_id(via);
            }
            ConnectionEvidence::AreaContinuity { area } => {
                self.u8(2);
                self.object_id(area);
            }
        }
    }

    fn connectivity_edge(&mut self, value: &ConnectivityEdge) {
        self.meta(&value.meta);
        self.object_id(&value.a);
        self.object_id(&value.b);
        self.connection_evidence(&value.evidence);
    }

    fn reference_assignment(&mut self, value: &ReferenceAssignment) {
        self.object_id(&value.net_id);
        self.string(&value.document);
        self.string(&value.revision);
    }

    fn signal_nets(&mut self, value: &SignalNets) {
        match value {
            SignalNets::Single(net) => {
                self.u8(0);
                self.object_id(net);
            }
            SignalNets::Differential { positive, negative } => {
                self.u8(1);
                self.object_id(positive);
                self.object_id(negative);
            }
        }
    }

    fn signal_definition(&mut self, value: &SignalDefinition) {
        self.u64(value.id);
        self.signal_nets(&value.nets);
    }

    fn port_configuration_type(&mut self, value: PortConfigurationType) {
        self.u8(match value {
            PortConfigurationType::SingleEnded => 0,
            PortConfigurationType::Differential => 1,
        });
    }

    fn port_configuration_status(&mut self, value: PortConfigurationStatus) {
        self.u8(match value {
            PortConfigurationStatus::ConfiguredUnvalidated => 0,
        });
    }

    fn port_endpoint(&mut self, value: PortEndpoint) {
        self.u8(match value {
            PortEndpoint::Near => 0,
            PortEndpoint::Far => 1,
        });
    }

    fn port_signal_role(&mut self, value: PortSignalRole) {
        self.u8(match value {
            PortSignalRole::Single => 0,
            PortSignalRole::Positive => 1,
            PortSignalRole::Negative => 2,
        });
    }

    fn port_direction(&mut self, value: PortDirection) {
        self.u8(match value {
            PortDirection::Source => 0,
            PortDirection::Load => 1,
        });
    }

    fn port_termination(&mut self, value: PortTermination) {
        self.u8(match value {
            PortTermination::Unspecified => 0,
            PortTermination::Open => 1,
            PortTermination::Matched => 2,
        });
    }

    fn physical_port(&mut self, value: &PhysicalPort) {
        self.u8(value.number);
        self.port_endpoint(value.endpoint);
        self.port_signal_role(value.signal_role);
        self.port_direction(value.direction);
        self.port_termination(value.termination);
        self.object_id(&value.signal_net);
        self.object_id(&value.reference_net);
        self.object_id(&value.signal_contact);
        self.object_id(&value.reference_contact);
        self.rational(value.zref_ohms);
        self.i64(value.terminal_plane.normal_x);
        self.i64(value.terminal_plane.normal_y);
    }

    fn port_configuration(&mut self, value: &PortConfiguration) {
        self.u64(value.id);
        self.u64(value.signal_definition_id);
        self.port_configuration_type(value.kind);
        self.count(value.ports.len());
        for port in &value.ports {
            self.physical_port(port);
        }
        self.string(&value.document);
        self.string(&value.revision);
        self.port_configuration_status(value.status);
    }

    fn frequency_sweep_mode(&mut self, value: FrequencySweepMode) {
        self.u8(match value {
            FrequencySweepMode::Linear => 0,
            FrequencySweepMode::Logarithmic => 1,
        });
    }

    fn frequency_sweep(&mut self, value: &FrequencySweepConfiguration) {
        self.u64(value.id);
        self.string(&value.revision);
        self.frequency_sweep_mode(value.mode);
        self.rational(value.start_hz);
        self.rational(value.stop_hz);
        self.u32(value.point_count);
        self.bool(value.include_dc);
        self.u16(value.grid_algorithm_version);
    }

    fn board_model(&mut self, board: &BoardModel) {
        // 1. kind
        self.board_kind(board.kind);

        // 2. sources: Native semantic equality treats source order as irrelevant.
        let mut sources: Vec<_> = board.sources.iter().collect();
        sources.sort_by(|a, b| a.id.cmp(&b.id));
        self.count(sources.len());
        for source in sources {
            self.import_source(source);
        }

        // Identity-keyed model collections are sorted by full ObjectId, matching
        // Native same_semantics(). Their nested, semantically ordered fields stay ordered.
        macro_rules! sorted_objects {
            ($items:expr, $encode:ident) => {{
                let mut items: Vec<_> = $items.iter().collect();
                items.sort_by(|a, b| a.meta.id.cmp(&b.meta.id));
                self.count(items.len());
                for item in items {
                    self.$encode(item);
                }
            }};
        }

        // 3. frames
        sorted_objects!(&board.frames, coordinate_frame);
        // 4. stackup and its identity-keyed layers
        sorted_objects!(&board.stackup.layers, layer);
        // 5. materials
        sorted_objects!(&board.materials, material);
        // 6. nets
        sorted_objects!(&board.nets, net);

        // 7. reference assignments (BTreeMap iteration is canonical)
        let references: Vec<_> = board.reference_assignments.iter().collect();
        self.count(references.len());
        for item in references {
            self.reference_assignment(item);
        }

        // 8. signal definitions (BTreeMap iteration is canonical)
        let signals: Vec<_> = board.signal_definitions.iter().collect();
        self.count(signals.len());
        for item in signals {
            self.signal_definition(item);
        }

        // 9. port configurations (BTreeMap iteration is canonical)
        let ports: Vec<_> = board.port_configurations.iter().collect();
        self.count(ports.len());
        for item in ports {
            self.port_configuration(item);
        }

        // 10. frequency sweep
        self.option(board.frequency_sweep.as_ref(), |out, item| {
            out.frequency_sweep(item)
        });

        // 11-20. identity-keyed physical object collections
        sorted_objects!(&board.components, component);
        sorted_objects!(&board.pins, pin);
        sorted_objects!(&board.traces, trace);
        sorted_objects!(&board.arcs, arc);
        sorted_objects!(&board.areas, copper_area);
        sorted_objects!(&board.padstacks, padstack);
        sorted_objects!(&board.pads, pad);
        sorted_objects!(&board.drills, drill);
        sorted_objects!(&board.vias, via);
        sorted_objects!(&board.outlines, outline);

        // 21. connectivity graph; node and edge order is non-semantic in Native equality.
        let mut nodes: Vec<_> = board.connectivity.nodes.iter().collect();
        nodes.sort_by(|a, b| a.meta.id.cmp(&b.meta.id));
        self.count(nodes.len());
        for node in nodes {
            self.connectivity_node(node);
        }
        let mut edges: Vec<_> = board.connectivity.edges.iter().collect();
        edges.sort_by(|a, b| a.meta.id.cmp(&b.meta.id));
        self.count(edges.len());
        for edge in edges {
            self.connectivity_edge(edge);
        }

        // 22. Native persistence safety policy.
        self.bool(board.persistence_read_only);
    }
}

fn hex(bytes: &[u8; 32]) -> String {
    const DIGITS: &[u8; 16] = b"0123456789abcdef";
    let mut output = String::with_capacity(64);
    for byte in bytes {
        output.push(DIGITS[(byte >> 4) as usize] as char);
        output.push(DIGITS[(byte & 0x0f) as usize] as char);
    }
    output
}

#[cfg(test)]
mod tests {
    use super::*;
    use boardsi_model::{
        GeometryProvenance, ImportCapability, Net, ObjectKind, SourceId, SourceIdentity,
    };
    use std::sync::Arc;

    fn source(version: &str) -> SourceId {
        Arc::new(SourceIdentity {
            format: SourceFormat::Synthetic,
            format_version: version.into(),
            files: Vec::new(),
            importer_version: "F047-test".into(),
            conditions: Vec::new(),
        })
    }

    fn net(source: &SourceId, name: &str) -> Net {
        Net {
            meta: ObjectMeta {
                id: ObjectId::new(source, ObjectKind::Net, name, ""),
                provenance: GeometryProvenance {
                    source_object_type: "synthetic-net".into(),
                    history: Vec::new(),
                },
            },
            name: name.into(),
            role: NetRole::Unknown,
        }
    }

    fn encoded(encode: impl FnOnce(&mut CanonicalEncoder)) -> [u8; 32] {
        let mut output = CanonicalEncoder::new(b"BoardSI/F047EnumTest/v1\0");
        encode(&mut output);
        output.finish()
    }

    fn assert_distinct(values: Vec<[u8; 32]>) {
        let expected = values.len();
        let mut unique = values;
        unique.sort_unstable();
        unique.dedup();
        assert_eq!(unique.len(), expected);
    }

    #[test]
    fn all_supported_enum_variants_have_explicit_distinct_tags() {
        assert_distinct(vec![
            encoded(|out| out.source_format(&SourceFormat::PadsAsc)),
            encoded(|out| out.source_format(&SourceFormat::Odb)),
            encoded(|out| out.source_format(&SourceFormat::Ipc2581)),
            encoded(|out| out.source_format(&SourceFormat::KiCad)),
            encoded(|out| out.source_format(&SourceFormat::Gerber)),
            encoded(|out| out.source_format(&SourceFormat::Synthetic)),
            encoded(|out| out.source_format(&SourceFormat::Other("custom".into()))),
        ]);
        assert_distinct(vec![
            encoded(|out| out.object_kind(ObjectKind::Frame)),
            encoded(|out| out.object_kind(ObjectKind::Layer)),
            encoded(|out| out.object_kind(ObjectKind::Material)),
            encoded(|out| out.object_kind(ObjectKind::Net)),
            encoded(|out| out.object_kind(ObjectKind::Component)),
            encoded(|out| out.object_kind(ObjectKind::Pin)),
            encoded(|out| out.object_kind(ObjectKind::Trace)),
            encoded(|out| out.object_kind(ObjectKind::Arc)),
            encoded(|out| out.object_kind(ObjectKind::Area)),
            encoded(|out| out.object_kind(ObjectKind::Cutout)),
            encoded(|out| out.object_kind(ObjectKind::Padstack)),
            encoded(|out| out.object_kind(ObjectKind::Pad)),
            encoded(|out| out.object_kind(ObjectKind::Via)),
            encoded(|out| out.object_kind(ObjectKind::Drill)),
            encoded(|out| out.object_kind(ObjectKind::Outline)),
            encoded(|out| out.object_kind(ObjectKind::Node)),
            encoded(|out| out.object_kind(ObjectKind::Edge)),
        ]);
        assert_distinct(vec![
            encoded(|out| out.capability_state(CapabilityState::Complete)),
            encoded(|out| out.capability_state(CapabilityState::Partial)),
            encoded(|out| out.capability_state(CapabilityState::Missing)),
            encoded(|out| out.capability_state(CapabilityState::Conflicting)),
        ]);
        assert_distinct(vec![
            encoded(|out| out.conversion_quality(ConversionQuality::Exact)),
            encoded(|out| out.conversion_quality(ConversionQuality::Approximate)),
            encoded(|out| out.conversion_quality(ConversionQuality::Lossy)),
            encoded(|out| out.conversion_quality(ConversionQuality::Pending)),
        ]);
        assert_distinct(vec![
            encoded(|out| out.quarter_turn(QuarterTurn::Zero)),
            encoded(|out| out.quarter_turn(QuarterTurn::One)),
            encoded(|out| out.quarter_turn(QuarterTurn::Two)),
            encoded(|out| out.quarter_turn(QuarterTurn::Three)),
        ]);
        assert_distinct(vec![
            encoded(|out| {
                out.orientation(&Orientation::Orthogonal {
                    turn: QuarterTurn::Zero,
                    mirror_x: false,
                })
            }),
            encoded(|out| {
                out.orientation(&Orientation::PendingRotation {
                    radians: 0.5,
                    mirror_x: false,
                })
            }),
        ]);
        assert_distinct(vec![
            encoded(|out| out.board_kind(BoardKind::Pcb)),
            encoded(|out| out.board_kind(BoardKind::BgaSubstrate)),
        ]);
        assert_distinct(vec![
            encoded(|out| out.dielectric_kind(DielectricKind::Core)),
            encoded(|out| out.dielectric_kind(DielectricKind::Prepreg)),
            encoded(|out| out.dielectric_kind(DielectricKind::Other)),
        ]);
        assert_distinct(vec![
            encoded(|out| out.layer_kind(LayerKind::Copper)),
            encoded(|out| out.layer_kind(LayerKind::Dielectric(DielectricKind::Core))),
            encoded(|out| out.layer_kind(LayerKind::Mask)),
            encoded(|out| out.layer_kind(LayerKind::Other)),
        ]);
        assert_distinct(vec![
            encoded(|out| out.net_role(NetRole::Signal)),
            encoded(|out| out.net_role(NetRole::Ground)),
            encoded(|out| out.net_role(NetRole::Power)),
            encoded(|out| out.net_role(NetRole::Floating)),
            encoded(|out| out.net_role(NetRole::Unknown)),
        ]);

        let source = source("enum");
        let frame = ObjectId::new(&source, ObjectKind::Frame, "frame", "");
        let point = boardsi_model::Point {
            frame: frame.clone(),
            ticks: [1, 2],
        };
        let other_point = boardsi_model::Point {
            frame,
            ticks: [3, 4],
        };
        let id = ObjectId::new(&source, ObjectKind::Via, "via", "");
        assert_distinct(vec![
            encoded(|out| {
                out.boundary_segment(&BoundarySegment::Line {
                    start: point.clone(),
                    end: other_point.clone(),
                })
            }),
            encoded(|out| {
                out.boundary_segment(&BoundarySegment::Arc {
                    centre: point.clone(),
                    start: point.clone(),
                    end: other_point.clone(),
                    clockwise: false,
                })
            }),
        ]);
        assert_distinct(vec![
            encoded(|out| {
                out.pad_shape(&PadShape::Circle {
                    diameter_m: Rational::integer(1),
                })
            }),
            encoded(|out| {
                out.pad_shape(&PadShape::Rectangle {
                    size_m: [Rational::integer(1), Rational::integer(2)],
                })
            }),
            encoded(|out| {
                out.pad_shape(&PadShape::Annulus {
                    outer_diameter_m: Rational::integer(2),
                    inner_diameter_m: Rational::integer(1),
                })
            }),
            encoded(|out| {
                out.pad_shape(&PadShape::Thermal {
                    round: true,
                    centre_size_m: Rational::integer(1),
                    outer_size_m: Rational::integer(2),
                    spoke_width_m: Rational::integer(1),
                    first_spoke_degrees: 45,
                    spoke_count: 4,
                })
            }),
            encoded(|out| {
                out.pad_shape(&PadShape::Custom(Boundary {
                    segments: Vec::new(),
                }))
            }),
        ]);
        assert_distinct(vec![
            encoded(|out| out.pad_role(PadRole::Conductive)),
            encoded(|out| out.pad_role(PadRole::AntiPad)),
            encoded(|out| out.pad_role(PadRole::Clearance)),
        ]);
        assert_distinct(vec![
            encoded(|out| out.via_kind(ViaKind::Through)),
            encoded(|out| out.via_kind(ViaKind::Blind)),
            encoded(|out| out.via_kind(ViaKind::Buried)),
            encoded(|out| out.via_kind(ViaKind::Microvia)),
        ]);
        assert_distinct(vec![
            encoded(|out| out.contact_site(&ContactSite::TraceVertex(1))),
            encoded(|out| out.contact_site(&ContactSite::TraceInterior(point.clone()))),
            encoded(|out| out.contact_site(&ContactSite::ArcStart)),
            encoded(|out| out.contact_site(&ContactSite::ArcEnd)),
            encoded(|out| out.contact_site(&ContactSite::PadCentre)),
            encoded(|out| out.contact_site(&ContactSite::ViaCentre)),
            encoded(|out| {
                out.contact_site(&ContactSite::AreaWitness {
                    point: point.clone(),
                    evidence: "witness".into(),
                })
            }),
            encoded(|out| out.contact_site(&ContactSite::AreaInterior(point))),
        ]);
        assert_distinct(vec![
            encoded(|out| {
                out.connection_evidence(&ConnectionEvidence::SameLayerContact {
                    evidence: "contact".into(),
                })
            }),
            encoded(|out| {
                out.connection_evidence(&ConnectionEvidence::ViaBarrel { via: id.clone() })
            }),
            encoded(|out| {
                out.connection_evidence(&ConnectionEvidence::AreaContinuity { area: id })
            }),
        ]);
        assert_distinct(vec![
            encoded(|out| out.port_configuration_type(PortConfigurationType::SingleEnded)),
            encoded(|out| out.port_configuration_type(PortConfigurationType::Differential)),
        ]);
        assert_distinct(vec![
            encoded(|out| out.port_endpoint(PortEndpoint::Near)),
            encoded(|out| out.port_endpoint(PortEndpoint::Far)),
        ]);
        assert_distinct(vec![
            encoded(|out| out.port_signal_role(PortSignalRole::Single)),
            encoded(|out| out.port_signal_role(PortSignalRole::Positive)),
            encoded(|out| out.port_signal_role(PortSignalRole::Negative)),
        ]);
        assert_distinct(vec![
            encoded(|out| out.port_direction(PortDirection::Source)),
            encoded(|out| out.port_direction(PortDirection::Load)),
        ]);
        assert_distinct(vec![
            encoded(|out| out.port_termination(PortTermination::Unspecified)),
            encoded(|out| out.port_termination(PortTermination::Open)),
            encoded(|out| out.port_termination(PortTermination::Matched)),
        ]);
        assert_distinct(vec![
            encoded(|out| out.frequency_sweep_mode(FrequencySweepMode::Linear)),
            encoded(|out| out.frequency_sweep_mode(FrequencySweepMode::Logarithmic)),
        ]);
    }

    #[test]
    fn property_states_and_binary64_bits_are_bound_exactly() {
        let source = PropertySource {
            document: "fixture".into(),
            revision: "A".into(),
            method: "measured".into(),
            reference_frequency_hz: Some(1.0e9),
            temperature_c: Some(25.0),
        };
        let missing = encoded(|out| {
            out.property(&Property::<f64>::Missing, |encoder, value| {
                encoder.f64(*value)
            });
        });
        let assumed = encoded(|out| {
            out.property(
                &Property::Assumed {
                    value: 4.2,
                    source: source.clone(),
                },
                |encoder, value| encoder.f64(*value),
            );
        });
        let confirmed = encoded(|out| {
            out.property(
                &Property::Confirmed {
                    value: 4.2,
                    source: source.clone(),
                },
                |encoder, value| encoder.f64(*value),
            );
        });
        assert_ne!(missing, assumed);
        assert_ne!(assumed, confirmed);
        assert_ne!(missing, confirmed);
        assert_ne!(encoded(|out| out.f64(0.0)), encoded(|out| out.f64(-0.0)));
        assert_ne!(
            encoded(|out| out.f64(f64::from_bits(0x7ff8_0000_0000_0001))),
            encoded(|out| out.f64(f64::from_bits(0x7ff8_0000_0000_0002))),
        );
    }

    #[test]
    fn empty_model_digest_is_stable_and_board_kind_sensitive() {
        let first = BoardModelDigest::capture(&BoardModel::empty(BoardKind::Pcb));
        let second = BoardModelDigest::capture(&BoardModel::empty(BoardKind::Pcb));
        let substrate = BoardModelDigest::capture(&BoardModel::empty(BoardKind::BgaSubstrate));
        assert_eq!(first, second);
        assert_ne!(first, substrate);
        assert_eq!(first.schema_version(), BOARD_MODEL_DIGEST_SCHEMA_VERSION);
        assert_eq!(first.digest_hex().len(), 64);
    }

    #[test]
    fn board_model_digest_has_stable_independent_golden_vector() {
        let source = source("A");
        let mut board = BoardModel::empty(BoardKind::Pcb);
        board.sources.push(ImportSource {
            id: source.clone(),
            producer: "test".into(),
            producer_version: "1".into(),
            capability: ImportCapability::default(),
        });
        board.nets.push(net(&source, "DATA"));
        assert_eq!(
            BoardModelDigest::capture(&board).digest_hex(),
            "c0c6bacf9e0fb77db21bc8136fa594568308ddf43d92650382c9422546d2193a"
        );
    }

    #[test]
    fn source_and_object_collection_order_is_canonical() {
        let source_a = source("A");
        let source_b = source("B");
        let mut first = BoardModel::empty(BoardKind::Pcb);
        first.sources.push(ImportSource {
            id: source_a.clone(),
            producer: "test-A".into(),
            producer_version: "1".into(),
            capability: ImportCapability::default(),
        });
        first.sources.push(ImportSource {
            id: source_b.clone(),
            producer: "test-B".into(),
            producer_version: "1".into(),
            capability: ImportCapability::default(),
        });
        first.nets.push(net(&source_a, "A"));
        first.nets.push(net(&source_b, "B"));

        let mut second = BoardModel::empty(BoardKind::Pcb);
        second.sources.push(ImportSource {
            id: source_b.clone(),
            producer: "test-B".into(),
            producer_version: "1".into(),
            capability: ImportCapability::default(),
        });
        second.sources.push(ImportSource {
            id: source_a.clone(),
            producer: "test-A".into(),
            producer_version: "1".into(),
            capability: ImportCapability::default(),
        });
        second.nets.push(net(&source_b, "B"));
        second.nets.push(net(&source_a, "A"));

        assert_eq!(
            BoardModelDigest::capture(&first),
            BoardModelDigest::capture(&second)
        );
    }

    #[test]
    fn source_provenance_net_semantics_and_persistence_policy_are_bound() {
        let source_a = source("A");
        let source_b = source("B");
        let mut first = BoardModel::empty(BoardKind::Pcb);
        first.sources.push(ImportSource {
            id: source_a.clone(),
            producer: "test".into(),
            producer_version: "1".into(),
            capability: ImportCapability::default(),
        });
        first.nets.push(net(&source_a, "DATA"));
        let original = BoardModelDigest::capture(&first);

        let mut changed_source = BoardModel::empty(BoardKind::Pcb);
        changed_source.sources.push(ImportSource {
            id: source_b,
            producer: "test".into(),
            producer_version: "1".into(),
            capability: ImportCapability::default(),
        });
        changed_source.nets.push(net(&source_a, "DATA"));
        assert_ne!(original, BoardModelDigest::capture(&changed_source));

        let mut changed_net = BoardModel::empty(BoardKind::Pcb);
        changed_net.sources.push(ImportSource {
            id: source_a.clone(),
            producer: "test".into(),
            producer_version: "1".into(),
            capability: ImportCapability::default(),
        });
        changed_net.nets.push(net(&source_a, "DATA_CHANGED"));
        assert_ne!(original, BoardModelDigest::capture(&changed_net));

        first.persistence_read_only = true;
        assert_ne!(original, BoardModelDigest::capture(&first));
        let captured = BoardModelDigest::capture(&first);
        assert!(captured.verify(&first));
        assert!(!captured.verify(&BoardModel::empty(BoardKind::Pcb)));
    }
}
