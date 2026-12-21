//! F059 uses the persisted F056 capture harness, independent of graph paths.
use super::{board, capture, save, Directory, PORT};
use boardsi_model::{BoardModel, PortConfigurations, PortEndpoint};
use boardsi_native::{PhysicalPortIssue::*, PhysicalPortPreflight as Check, PhysicalPortStatus};
use std::fs;

fn inspect(b: &BoardModel) -> Check {
    let dir = Directory::new();
    let path = dir.0.join("ports.bsi");
    save(&path, b).unwrap();
    let before = fs::read(&path).unwrap();
    let input = capture(&path);
    let result = Check::inspect(&input);
    assert_eq!(result.snapshot_digest(), input.snapshot().digest());
    assert_eq!(result, Check::inspect(&capture(&path)));
    assert_eq!(before, fs::read(&path).unwrap());
    result
}

#[test]
fn single_and_shared_reference_pair() {
    for diff in [false, true] {
        let result = inspect(&board(diff, false));
        assert_eq!(result.status(), PhysicalPortStatus::Pass);
        assert!(result.issues().is_empty());
    }
}

#[test]
fn distinct_nodes_same_location() {
    let mut b = board(false, false);
    b.traces[2].centreline[0].ticks[1] = -50;
    let result = inspect(&b);
    assert_eq!(result.status(), PhysicalPortStatus::Blocked);
    assert_eq!(
        result.issues(),
        &[CoincidentContacts {
            first: (1, false),
            second: (1, true),
        }]
    );
}

#[test]
fn differential_signal_collision() {
    let mut b = board(true, false);
    b.traces[1].centreline[1].ticks[1] = 0;
    let result = inspect(&b);
    assert_eq!(result.status(), PhysicalPortStatus::Blocked);
    assert_eq!(
        result.issues(),
        &[CoincidentContacts {
            first: (3, false),
            second: (4, false),
        }]
    );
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

#[test]
fn same_xy_different_layer_is_inconclusive() {
    let mut b = board(false, false);
    move_reference(&mut b);
    b.traces[2].centreline[0].ticks[1] = -50;
    let result = inspect(&b);
    assert_eq!(result.status(), PhysicalPortStatus::Indeterminate);
    assert_eq!(result.issues(), &[CrossLayer(1), CrossLayer(2)]);
}

#[test]
fn parallel_but_offset_pairs_block_even_with_incomplete_evidence() {
    let mut b = board(true, false);
    let original = inspect(&b);
    let mut config = b.port_configurations.get(PORT).unwrap().clone();
    let (near, far) = config.ports.split_at_mut(2);
    std::mem::swap(&mut near[1].signal_contact, &mut far[1].signal_contact);
    std::mem::swap(
        &mut near[1].reference_contact,
        &mut far[1].reference_contact,
    );
    b.port_configurations = PortConfigurations::from_records(&b, [config]).unwrap();
    let result = inspect(&b);
    assert_ne!(original.snapshot_digest(), result.snapshot_digest());
    assert_eq!(result.status(), PhysicalPortStatus::Blocked);
    assert_eq!(
        result.issues(),
        &[
            OffsetPlanes(PortEndpoint::Near),
            OffsetPlanes(PortEndpoint::Far)
        ]
    );
    move_reference(&mut b);
    let mixed = inspect(&b);
    assert_eq!(mixed.status(), PhysicalPortStatus::Blocked);
    assert_eq!(mixed.issues().len(), 6);
    assert_eq!(&mixed.issues()[4..], result.issues());
}
