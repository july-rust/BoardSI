//! Deterministic synthetic F043 fixture with explicit contact-node identities.
use boardsi_model::*;
use std::sync::Arc;

pub(super) fn fixture() -> BoardModel {
    let source = Arc::new(SourceIdentity {
        format: SourceFormat::Synthetic,
        format_version: "1".into(),
        files: vec![SourceFile {
            logical_path: "synthetic/f043-port-fixture.asc".into(),
            sha256: [43; 32],
        }],
        importer_version: "F043-test".into(),
        conditions: vec![],
    });
    let meta = |kind, name: &str| ObjectMeta {
        id: ObjectId::new(&source, kind, name, ""),
        provenance: GeometryProvenance {
            source_object_type: "F043 synthetic qualification fixture".into(),
            history: vec![],
        },
    };
    let mut board = BoardModel::empty(BoardKind::Pcb);
    board.sources.push(ImportSource {
        id: source.clone(),
        producer: "BoardSI F043 synthetic fixture".into(),
        producer_version: "1".into(),
        capability: ImportCapability::default(),
    });
    let frame = meta(ObjectKind::Frame, "frame");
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
    let copper = meta(ObjectKind::Layer, "L1");
    board.stackup.layers.push(Layer {
        meta: copper.clone(),
        name: "L1".into(),
        order: 0,
        kind: LayerKind::Copper,
        z_m: Property::Missing,
        thickness_m: Property::Missing,
        material: None,
    });
    let positive = meta(ObjectKind::Net, "DATA_P");
    let negative = meta(ObjectKind::Net, "DATA_N");
    let single = meta(ObjectKind::Net, "DATA_SE");
    let reference = meta(ObjectKind::Net, "GND");
    for (value, name, role) in [
        (positive.clone(), "DATA_P", NetRole::Signal),
        (negative.clone(), "DATA_N", NetRole::Signal),
        (single.clone(), "DATA_SE", NetRole::Signal),
        (reference.clone(), "GND", NetRole::Ground),
    ] {
        board.nets.push(Net {
            meta: value,
            name: name.into(),
            role,
        });
    }
    for (name, net, y) in [
        ("trace-p", positive.id.clone(), 0),
        ("trace-n", negative.id.clone(), 50),
        ("trace-se", single.id.clone(), 100),
        ("trace-gnd", reference.id.clone(), -50),
    ] {
        board.traces.push(Trace {
            meta: meta(ObjectKind::Trace, name),
            layer: copper.id.clone(),
            net: Some(net),
            centreline: vec![
                Point {
                    frame: frame.id.clone(),
                    ticks: [0, y],
                },
                Point {
                    frame: frame.id.clone(),
                    ticks: [1000, y],
                },
            ],
            width_m: Rational::new(1, 100_000).unwrap(),
        });
    }
    board.traces.push(Trace {
        meta: meta(ObjectKind::Trace, "trace-unassigned"),
        layer: copper.id.clone(),
        net: None,
        centreline: vec![
            Point {
                frame: frame.id.clone(),
                ticks: [0, 150],
            },
            Point {
                frame: frame.id.clone(),
                ticks: [1000, 150],
            },
        ],
        width_m: Rational::new(1, 100_000).unwrap(),
    });
    for (name, conductor, site) in [
        ("p-near", "trace-p", ContactSite::TraceVertex(0)),
        ("n-near", "trace-n", ContactSite::TraceVertex(0)),
        ("p-far", "trace-p", ContactSite::TraceVertex(1)),
        ("n-far", "trace-n", ContactSite::TraceVertex(1)),
        ("se-near", "trace-se", ContactSite::TraceVertex(0)),
        ("se-far", "trace-se", ContactSite::TraceVertex(1)),
        ("gnd-near", "trace-gnd", ContactSite::TraceVertex(0)),
        ("gnd-far", "trace-gnd", ContactSite::TraceVertex(1)),
        (
            "floating-contact",
            "trace-unassigned",
            ContactSite::TraceVertex(0),
        ),
    ] {
        board.connectivity.nodes.push(ConnectivityNode {
            meta: meta(ObjectKind::Node, name),
            conductor: ObjectId::new(&source, ObjectKind::Trace, conductor, ""),
            layer: copper.id.clone(),
            site,
        });
    }
    board.signal_definitions = SignalDefinitions::from_records(
        &board,
        [
            SignalDefinition {
                id: 1,
                nets: SignalNets::Differential {
                    positive: positive.id.clone(),
                    negative: negative.id.clone(),
                },
            },
            SignalDefinition {
                id: 2,
                nets: SignalNets::Single(single.id.clone()),
            },
        ],
    )
    .unwrap();
    let mut references = std::mem::take(&mut board.reference_assignments);
    references
        .assign(
            &board,
            ReferenceAssignment {
                net_id: reference.id,
                document: "F043 synthetic reference".into(),
                revision: "A".into(),
            },
        )
        .unwrap();
    board.reference_assignments = references;
    board
}

#[cfg(test)]
pub(super) fn single_fixture() -> BoardModel {
    let mut board = fixture();
    let signal = board
        .nets
        .iter()
        .find(|net| net.name == "DATA_P")
        .expect("fixture positive net")
        .meta
        .id
        .clone();
    let definitions = SignalDefinitions::from_records(
        &board,
        [SignalDefinition {
            id: 1,
            nets: SignalNets::Single(signal),
        }],
    )
    .expect("single-ended fixture definition");
    board.signal_definitions = definitions;
    board
}
