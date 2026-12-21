//! F059 uses the persisted F056 capture harness, independent of graph paths.
use super::f057::{invoke, request};
use super::{board, capture, save, Directory, PORT};
use boardsi_model::{BoardModel, PortConfigurations, PortEndpoint};
use boardsi_native::{PhysicalPortIssue::*, PhysicalPortPreflight as Check, PhysicalPortStatus};
use serde_json::{json, Value};
use std::fs;
use std::path::Path;

fn contact((port, reference): (u8, bool)) -> Value {
    let role = ["SIGNAL", "REFERENCE"][usize::from(reference)];
    json!({"port": port, "role": role})
}

fn compare_worker(path: &Path, report: &Check) {
    let args = request(path, "preflight-physical-port");
    let actual = invoke(&args).unwrap();
    assert_eq!(actual, invoke(&args).unwrap());
    let mut expected = invoke(&request(path, "capture-run-snapshot")).unwrap();
    expected["action"] = json!("preflight-physical-port");
    expected["physical_port_status"] = json!(format!("{:?}", report.status()).to_uppercase());
    let mut issues = Vec::new();
    for issue in report.issues() {
        issues.push(match *issue {
            InvalidInput => json!({"code": "INVALID_INPUT"}),
            CoincidentContacts { first, second } => json!({
                "code": "COINCIDENT_CONTACTS",
                "first": contact(first),
                "second": contact(second)
            }),
            CrossLayer(port) => json!({"code": "CROSS_LAYER", "port": port}),
            OffsetPlanes(end) => {
                json!({"code": "OFFSET_PLANES", "endpoint": format!("{end:?}").to_uppercase()})
            }
            UnresolvedPlane(end) => {
                json!({"code": "UNRESOLVED_PLANE", "endpoint": format!("{end:?}").to_uppercase()})
            }
        });
    }
    expected["issues"] = Value::Array(issues);
    assert_eq!(actual, expected);
    assert_eq!(actual["solver_readiness"], "NOT_RUN");
    assert_eq!(actual["physical_si"], "NOT_RUN");
}

fn inspect(b: &BoardModel) -> Check {
    let dir = Directory::new();
    let path = dir.0.join("ports.bsi");
    save(&path, b).unwrap();
    let before = fs::read(&path).unwrap();
    let input = capture(&path);
    let result = Check::inspect(&input);
    assert_eq!(result.snapshot_digest(), input.snapshot().digest());
    assert_eq!(result, Check::inspect(&capture(&path)));
    compare_worker(&path, &result);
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
