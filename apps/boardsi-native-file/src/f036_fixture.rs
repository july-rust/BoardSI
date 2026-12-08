//! Deterministic public synthetic F036 qualification input, not CAD evidence.
use boardsi_model::*;
use std::sync::Arc;

pub fn fixture() -> BoardModel {
    let source = Arc::new(SourceIdentity {
        format: SourceFormat::Synthetic,
        format_version: "1".into(),
        files: vec![SourceFile {
            logical_path: "synthetic/f036.asc".into(),
            sha256: [7; 32],
        }],
        importer_version: "F036-test".into(),
        conditions: vec![],
    });
    let mut board = BoardModel::empty(BoardKind::Pcb);
    board.sources.push(ImportSource {
        id: source.clone(),
        producer: "synthetic".into(),
        producer_version: "1".into(),
        capability: ImportCapability::default(),
    });
    let meta = |kind, name: &str| ObjectMeta {
        id: ObjectId::new(&source, kind, name, ""),
        provenance: GeometryProvenance {
            source_object_type: "F036 synthetic fixture".into(),
            history: vec![],
        },
    };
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
    let material = meta(ObjectKind::Material, "dielectric");
    board.stackup.layers.push(Layer {
        meta: copper.clone(),
        name: "L1".into(),
        order: 0,
        kind: LayerKind::Copper,
        z_m: Property::Missing,
        thickness_m: Property::Missing,
        material: None,
    });
    board.stackup.layers.push(Layer {
        meta: meta(ObjectKind::Layer, "core"),
        name: "Core".into(),
        order: 1,
        kind: LayerKind::Dielectric(DielectricKind::Core),
        z_m: Property::Missing,
        thickness_m: Property::Missing,
        material: Some(material.id.clone()),
    });
    board.materials.push(Material {
        meta: material,
        name: "F036 core".into(),
        dk: Property::Missing,
        df: Property::Missing,
        conductivity_s_per_m: Property::Missing,
        valid_band: Property::Missing,
    });
    board.traces.push(Trace {
        meta: meta(ObjectKind::Trace, "trace"),
        layer: copper.id,
        net: None,
        centreline: vec![
            Point {
                frame: frame.id.clone(),
                ticks: [0, 0],
            },
            Point {
                frame: frame.id,
                ticks: [250, 0],
            },
        ],
        width_m: Rational::new(1, 100_000).unwrap(),
    });
    board
}
