//! Persisted physical-port cases shared by the Rust and real Qt tests.
use super::f050_fixture::{board, PORT};
use boardsi_model::{BoardModel, PortConfigurations};

pub(super) fn physical_board(kind: &str) -> Option<BoardModel> {
    let mut b = match kind {
        "single" => board(false, true),
        "collision" | "cross-layer" => board(false, false),
        "offset" | "mixed" => board(true, false),
        "shared" | "differential" => board(true, true),
        _ => return None,
    };
    match kind {
        "collision" | "cross-layer" => b.traces[2].centreline[0].ticks[1] = -50,
        "offset" | "mixed" => offset_planes(&mut b),
        "differential" => separate_references(&mut b),
        _ => {}
    }
    if matches!(kind, "cross-layer" | "mixed") {
        move_reference(&mut b);
    }
    Some(b)
}

// Give N its own ground trace and two contacts, keeping P and N coplanar.
fn separate_references(b: &mut BoardModel) {
    let mut ground = b.traces[3].clone();
    ground.meta.id.source_object = "trace-gnd-n".into();
    for point in &mut ground.centreline {
        point.ticks[1] = -100;
    }
    let mut config = b.port_configurations.get(PORT).unwrap().clone();
    for (index, name) in [(1, "gnd-n-near"), (3, "gnd-n-far")] {
        let port = &mut config.ports[index];
        let mut node = b
            .connectivity
            .nodes
            .iter()
            .find(|node| node.meta.id == port.reference_contact)
            .unwrap()
            .clone();
        node.meta.id.source_object = name.into();
        node.conductor = ground.meta.id.clone();
        port.reference_contact = node.meta.id.clone();
        b.connectivity.nodes.push(node);
    }
    b.traces.push(ground);
    b.port_configurations = PortConfigurations::from_records(b, [config]).unwrap();
}

fn move_reference(b: &mut BoardModel) {
    let mut bottom = b.stackup.layers[0].clone();
    bottom.order = 1;
    bottom.name = "L2".into();
    bottom.meta.id.source_object = "L2".into();
    b.traces[3].layer = bottom.meta.id.clone();
    for node in &mut b.connectivity.nodes {
        if node.conductor == b.traces[3].meta.id {
            node.layer = bottom.meta.id.clone();
        }
    }
    b.stackup.layers.push(bottom);
}

fn offset_planes(b: &mut BoardModel) {
    let mut config = b.port_configurations.get(PORT).unwrap().clone();
    let (near, far) = config.ports.split_at_mut(2);
    std::mem::swap(&mut near[1].signal_contact, &mut far[1].signal_contact);
    std::mem::swap(
        &mut near[1].reference_contact,
        &mut far[1].reference_contact,
    );
    b.port_configurations = PortConfigurations::from_records(b, [config]).unwrap();
}
