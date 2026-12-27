//! F056 persisted graph evidence through F052.
use boardsi_model::*;
use boardsi_native::{
    save, ConnectivityIssue, ConnectivityStatus, ElectricalConnectivityPreflight as Check,
    SolverInputHandoff, VerifiedRunConfigurationSnapshot,
};
use std::fs;
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicU64, Ordering};
use std::time::{SystemTime, UNIX_EPOCH};

#[allow(dead_code)]
#[path = "../src/f043_fixture.rs"]
mod f043_fixture;
#[path = "../src/f050_fixture.rs"]
mod f050_fixture;
#[allow(dead_code)]
#[path = "../src/f055_fixture.rs"]
mod f055_fixture;
mod f057;
mod f059;
#[path = "../src/f062_fixture.rs"]
mod f062_fixture;
mod f063;
#[path = "../src/f066_fixture.rs"]
mod f066_fixture;
use f050_fixture::{board, PORT};
use f066_fixture::{bridge, contact, edge, meta};

static SEQUENCE: AtomicU64 = AtomicU64::new(0);

struct Directory(PathBuf);

impl Directory {
    fn new() -> Self {
        let nonce = SystemTime::now()
            .duration_since(UNIX_EPOCH)
            .unwrap()
            .as_nanos();
        let seq = SEQUENCE.fetch_add(1, Ordering::Relaxed);
        let path =
            std::env::temp_dir().join(format!("boardsi-f056-{}-{nonce}-{seq}", std::process::id()));
        fs::create_dir(&path).unwrap();
        Self(path)
    }
}

impl Drop for Directory {
    fn drop(&mut self) {
        let _ = fs::remove_dir_all(&self.0);
    }
}

fn capture(path: &Path) -> SolverInputHandoff {
    SolverInputHandoff::from_verified(
        VerifiedRunConfigurationSnapshot::capture_saved(path, PORT).unwrap(),
    )
    .unwrap()
}

fn barrel(b: &mut BoardModel, index: usize, bottom: &ObjectId) -> usize {
    let node = &b.connectivity.nodes[index];
    let trace = b
        .traces
        .iter()
        .find(|t| t.meta.id == node.conductor)
        .unwrap();
    let top = node.layer.clone();
    let name = format!("via-{index}");
    let span = ViaSpan {
        first_layer: top.clone(),
        last_layer: bottom.clone(),
    };
    let stack = Padstack {
        meta: meta(b, ObjectKind::Padstack, &name),
        entries: [top.clone(), bottom.clone()]
            .into_iter()
            .map(|layer| PadstackLayer {
                layer,
                role: PadRole::Conductive,
                shape: PadShape::Circle {
                    diameter_m: Rational::new(20, 1_000_000).unwrap(),
                },
            })
            .collect(),
    };
    let drill = Drill {
        meta: meta(b, ObjectKind::Drill, &name),
        diameter_m: Rational::new(10, 1_000_000).unwrap(),
        plated: true,
        span: span.clone(),
    };
    let via = Via {
        meta: meta(b, ObjectKind::Via, &name),
        position: trace.centreline[index - 4].clone(),
        padstack: stack.meta.id.clone(),
        drill: drill.meta.id.clone(),
        span,
        kind: ViaKind::Through,
        net: trace.net.clone(),
        connected_layers: vec![top.clone(), bottom.clone()],
    };
    let id = via.meta.id.clone();
    b.padstacks.push(stack);
    b.drills.push(drill);
    b.vias.push(via);
    let start = b.connectivity.nodes.len();
    for layer in [top, bottom.clone()] {
        let label = format!("{name}-{}", layer.source_object);
        b.connectivity.nodes.push(ConnectivityNode {
            meta: meta(b, ObjectKind::Node, &label),
            conductor: id.clone(),
            layer,
            site: ContactSite::ViaCentre,
        });
    }
    contact(b, index, start);
    edge(
        b,
        start,
        start + 1,
        ConnectionEvidence::ViaBarrel { via: id },
    );
    start + 1
}

fn inspect(b: &BoardModel) -> Check {
    let dir = Directory::new();
    let path = dir.0.join("graph.bsi");
    save(&path, b).unwrap();
    let bytes = fs::read(&path).unwrap();
    let input = capture(&path);
    let report = Check::inspect(&input);
    assert_eq!(report.snapshot_digest(), input.snapshot().digest());
    assert_eq!(report, Check::inspect(&input));
    assert_eq!(report, Check::inspect(&capture(&path)));
    f057::compare(&path, &report);
    assert_eq!(bytes, fs::read(&path).unwrap());
    report
}

#[test]
fn f056_ec01_ec04_ec05_ec06_ec16_ec18() {
    let mut b = board(false, false);
    let report = inspect(&b);
    assert_eq!(report.status(), ConnectivityStatus::Indeterminate);
    assert_eq!(
        report.issues(),
        &[
            ConnectivityIssue::MissingSignal(PortSignalRole::Single),
            ConnectivityIssue::MissingReference(2),
        ]
    );
    bridge(&mut b, 4, 5);
    assert_eq!(
        inspect(&b).issues(),
        &[ConnectivityIssue::MissingReference(2)]
    );
    bridge(&mut b, 6, 7);
    assert_eq!(inspect(&b).status(), ConnectivityStatus::Pass);
}

#[test]
fn f056_ec02_ec07_ec08_ec14_ec15() {
    let mut b = board(true, false);
    b.nets[1].name = b.nets[0].name.clone();
    bridge(&mut b, 6, 7);
    bridge(&mut b, 0, 2);
    let mut duplicate = b.connectivity.nodes[0].clone();
    duplicate.meta.id.part = "cycle".into();
    let index = b.connectivity.nodes.len();
    b.connectivity.nodes.push(duplicate);
    contact(&mut b, 0, index);
    contact(&mut b, index, index - 2);
    assert_eq!(
        inspect(&b).issues(),
        &[ConnectivityIssue::MissingSignal(PortSignalRole::Negative)]
    );
    bridge(&mut b, 1, 3);
    assert_eq!(inspect(&b).status(), ConnectivityStatus::Pass);
    b.connectivity.edges.remove(5);
    assert_eq!(
        inspect(&b).issues(),
        &[ConnectivityIssue::MissingSignal(PortSignalRole::Positive)]
    );
}

#[test]
fn f056_ec03_via_barrels_required() {
    let mut b = board(false, false);
    let mut bottom = b.stackup.layers[0].clone();
    bottom.order = 1;
    bottom.name = "L2".into();
    bottom.meta.id.source_object = "L2".into();
    let id = bottom.meta.id.clone();
    b.stackup.layers.push(bottom);
    let a = barrel(&mut b, 4, &id);
    let z = barrel(&mut b, 5, &id);
    bridge(&mut b, a, z);
    bridge(&mut b, 6, 7);
    assert_eq!(inspect(&b).status(), ConnectivityStatus::Pass);
    b.connectivity.edges.remove(1);
    assert_eq!(inspect(&b).status(), ConnectivityStatus::Indeterminate);
    b.drills[1].plated = false;
    assert!(b.validated_view().is_err());
}

#[test]
fn f056_ec09_ec10_ec11_ec12_ec13_rejected_before_handoff() {
    for (a, z) in [(0, 6), (0, 1), (1, 6)] {
        let mut b = board(true, false);
        // Coincident independent endpoint on the conflicting net.
        let mut t = b.traces[0].clone();
        t.meta.id.part = "other".into();
        t.net = b.traces[if z == 6 { 3 } else { 1 }].net.clone();
        t.centreline = b.traces[a].centreline.clone();
        let mut n = b.connectivity.nodes[a].clone();
        n.meta.id.part = "other".into();
        n.conductor = t.meta.id.clone();
        b.traces.push(t);
        b.connectivity.nodes.push(n);
        assert!(b.validated_view().is_ok());
        contact(&mut b, a, 9);
        assert!(b.validated_view().is_err());
    }
    let mut b = board(false, false);
    b.traces[2].net = b.traces[0].net.clone();
    assert!(b.validated_view().is_err());
    let mut b = board(false, false);
    b.connectivity.nodes.remove(4);
    assert!(b.validated_view().is_err());
    let mut b = board(false, false);
    bridge(&mut b, 4, 5);
    b.connectivity.edges[0].a.part = "missing".into();
    assert!(b.validated_view().is_err());
}

#[test]
fn f056_ec17_stale_document() {
    let dir = Directory::new();
    let path = dir.0.join("original.bsi");
    let changed = dir.0.join("changed.bsi");
    let mut b = board(false, false);
    save(&path, &b).unwrap();
    let verified = VerifiedRunConfigurationSnapshot::capture_saved(&path, PORT).unwrap();
    bridge(&mut b, 4, 5);
    save(&changed, &b).unwrap();
    assert!(!verified.verify_against(&changed).unwrap());
    let original = SolverInputHandoff::from_verified(verified).unwrap();
    assert_ne!(
        Check::inspect(&original).snapshot_digest(),
        Check::inspect(&capture(&changed)).snapshot_digest()
    );
}
mod g002;
#[path = "../src/g007_fixture.rs"]
mod g007_fixture;
