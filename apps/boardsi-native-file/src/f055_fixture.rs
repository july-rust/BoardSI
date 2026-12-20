//! Shared persisted F053/F055 test inputs, excluded from production.
use super::f050_fixture::board;
use boardsi_model::*;

pub(super) fn evidence() -> PropertySource {
    PropertySource {
        document: "F053 synthetic assumption".into(),
        revision: "A".into(),
        method: "test only".into(),
        reference_frequency_hz: Some(1e9),
        temperature_c: None,
    }
}

pub(super) fn assumed<T>(value: T) -> Property<T> {
    Property::Assumed {
        value,
        source: evidence(),
    }
}

pub(super) fn complete_board(differential: bool, dc: bool) -> BoardModel {
    let mut b = board(differential, dc);
    let source = b.sources[0].id.clone();
    let meta = |kind, name| ObjectMeta {
        id: ObjectId::new(&source, kind, name, ""),
        provenance: GeometryProvenance {
            source_object_type: "F053 synthetic".into(),
            history: vec![],
        },
    };
    let band = FrequencyRange {
        min_hz: 0.0,
        max_hz: 30e9,
    };
    let copper = Material {
        meta: meta(ObjectKind::Material, "copper"),
        name: "test copper".into(),
        dk: Property::Missing,
        df: Property::Missing,
        conductivity_s_per_m: assumed(5.8e7),
        valid_band: assumed(band),
    };
    let dielectric = Material {
        meta: meta(ObjectKind::Material, "dielectric"),
        name: "test dielectric".into(),
        dk: assumed(4.0),
        df: assumed(0.02),
        conductivity_s_per_m: Property::Missing,
        valid_band: assumed(band),
    };
    b.stackup.layers[0].z_m = assumed(Rational::integer(0));
    b.stackup.layers[0].thickness_m = assumed(Rational::new(35, 1_000_000).unwrap());
    b.stackup.layers[0].material = Some(copper.meta.id.clone());
    b.stackup.layers.push(Layer {
        meta: meta(ObjectKind::Layer, "dielectric-layer"),
        name: "D1".into(),
        order: 1,
        kind: LayerKind::Dielectric(DielectricKind::Core),
        z_m: assumed(Rational::new(35, 1_000_000).unwrap()),
        thickness_m: assumed(Rational::new(100, 1_000_000).unwrap()),
        material: Some(dielectric.meta.id.clone()),
    });
    b.materials.extend([copper, dielectric]);
    b
}

pub(super) fn many_blockers() -> BoardModel {
    let mut b = complete_board(false, false);
    b.stackup.layers[1].material = None;
    for order in 2..=130 {
        let mut layer = b.stackup.layers[1].clone();
        layer.order = order;
        layer.name = format!("D{order}");
        layer.meta.id.source_object = layer.name.clone();
        layer.z_m = assumed(Rational::new(35 + 100 * i128::from(order - 1), 1_000_000).unwrap());
        b.stackup.layers.push(layer);
    }
    b
}
