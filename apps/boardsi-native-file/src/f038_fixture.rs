//! Deterministic five-layer public synthetic F038 stackup; not CAD or physical SI evidence.
use boardsi_model::*;

#[path = "f036_fixture.rs"]
mod f036_fixture;

fn source() -> PropertySource {
    PropertySource {
        document: "synthetic-stackup-source".into(),
        revision: "A".into(),
        method: "Synthetic source fixture".into(),
        reference_frequency_hz: None,
        temperature_c: None,
    }
}

fn confirmed(value: Rational) -> Property<Rational> {
    Property::Confirmed {\n        value,\n        source: source(),\n    }
}

fn assumed(value: Rational) -> Property<Rational> {
    Property::Assumed {\n        value,\n        source: source(),\n    }
}

fn layer_meta(board: &BoardModel, name: &str) -> ObjectMeta {
    let source_id = &board.sources[0].id;
    ObjectMeta {
        id: ObjectId::new(source_id, ObjectKind::Layer, name, ""),
        provenance: GeometryProvenance {
            source_object_type: "F038 synthetic stackup layer".into(),
            history: vec![],
        },
    }
}

pub fn fixture() -> BoardModel {
    let mut board = f036_fixture::fixture();
    let material = board.materials[0].meta.id.clone();

    board.stackup.layers[0].z_m = confirmed(Rational::integer(0));
    board.stackup.layers[0].thickness_m = confirmed(Rational::new(35, 1_000_000).unwrap());

    board.stackup.layers[1].z_m = confirmed(Rational::new(35, 1_000_000).unwrap());
    board.stackup.layers[1].thickness_m = assumed(Rational::new(100, 1_000_000).unwrap());

    let l2_meta = layer_meta(&board, "L2");
    board.stackup.layers.push(Layer {
        meta: l2_meta,
        name: "L2".into(),
        order: 2,
        kind: LayerKind::Copper,
        z_m: assumed(Rational::new(135, 1_000_000).unwrap()),
        thickness_m: confirmed(Rational::new(35, 1_000_000).unwrap()),
        material: None,
    });
    let prepreg_meta = layer_meta(&board, "prepreg");
    board.stackup.layers.push(Layer {
        meta: prepreg_meta,
        name: "D2".into(),
        order: 3,
        kind: LayerKind::Dielectric(DielectricKind::Prepreg),
        z_m: assumed(Rational::new(170, 1_000_000).unwrap()),
        thickness_m: confirmed(Rational::new(200, 1_000_000).unwrap()),
        material: Some(material.clone()),
    });
    let l3_meta = layer_meta(&board, "L3");
    board.stackup.layers.push(Layer {
        meta: l3_meta,
        name: "L3".into(),
        order: 4,
        kind: LayerKind::Copper,
        z_m: assumed(Rational::new(370, 1_000_000).unwrap()),
        thickness_m: confirmed(Rational::new(35, 1_000_000).unwrap()),
        material: None,
    });
    board
}
