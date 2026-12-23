//! Exercise the production process against the same persisted fixtures as F056.
use super::*;
use serde_json::{json, Value};
use sha2::{Digest, Sha256};
use std::ffi::OsString;
use std::process::Command;

pub(super) fn request(path: &Path, action: &str) -> Vec<OsString> {
    vec![
        action.into(),
        path.as_os_str().to_owned(),
        format!("{:x}", Sha256::digest(fs::read(path).unwrap())).into(),
        PORT.to_string().into(),
        f050_fixture::PROFILE.to_string().into(),
        "A".into(),
    ]
}

pub(super) fn invoke(args: &[OsString]) -> Result<Value, String> {
    let output = Command::new(env!("CARGO_BIN_EXE_boardsi-native-file"))
        .args(args)
        .output()
        .unwrap();
    if !output.status.success() {
        assert!(output.stdout.is_empty());
        return Err(String::from_utf8(output.stderr).unwrap());
    }
    assert!(output.stderr.is_empty());
    assert!(output.stdout.len() < 60_000);
    Ok(serde_json::from_slice(&output.stdout).unwrap())
}

pub(super) fn compare(path: &Path, report: &Check) {
    let mut args = request(path, "preflight-connectivity");
    let value = invoke(&args).unwrap();
    assert_eq!(value, invoke(&args).unwrap());
    assert_eq!(value["action"], "preflight-connectivity");
    assert_eq!(value["protocol"], "BSI_NATIVE_FILE_V1");
    assert_eq!(value["solver_readiness"], "NOT_RUN");
    assert_eq!(value["physical_si"], "NOT_RUN");
    assert_eq!(
        value["run_configuration_snapshot_sha256"],
        capture(path).snapshot().digest_hex()
    );
    let status = format!("{:?}", report.status()).to_uppercase();
    assert_eq!(value["connectivity_status"], status);
    let issues = value["issues"].as_array().unwrap();
    assert_eq!(issues.len(), report.issues().len());
    assert!(issues.len() <= 5);
    for (wire, issue) in issues.iter().zip(report.issues()) {
        let expected = match issue {
            ConnectivityIssue::MissingSignal(role) => {
                json!({"code":"MISSING_SIGNAL", "role":format!("{role:?}").to_uppercase()})
            }
            ConnectivityIssue::MissingReference(n) => {
                json!({"code":"MISSING_REFERENCE", "port":n})
            }
            ConnectivityIssue::DifferentReference(n) => {
                json!({"code":"DIFFERENT_REFERENCE", "port":n})
            }
            ConnectivityIssue::InvalidInput => json!({"code":"INVALID_INPUT"}),
        };
        assert_eq!(wire, &expected);
    }
    args[0] = "capture-run-snapshot".into();
    for (key, expected) in invoke(&args).unwrap().as_object().unwrap() {
        if key != "action" {
            assert_eq!(&value[key], expected, "{key}");
        }
    }
}

#[test]
fn f057_different_reference_and_order() {
    let mut b = board(true, true);
    let mut other = b.nets[3].clone();
    other.meta = meta(&b, ObjectKind::Net, "GND2");
    other.name = "GND2".into();
    let id = other.meta.id.clone();
    b.nets.push(other);
    let mut references = std::mem::take(&mut b.reference_assignments);
    references
        .assign(
            &b,
            ReferenceAssignment {
                net_id: id.clone(),
                document: "F057".into(),
                revision: "A".into(),
            },
        )
        .unwrap();
    b.reference_assignments = references;
    let mut trace = b.traces[3].clone();
    trace.meta = meta(&b, ObjectKind::Trace, "second-reference");
    trace.net = Some(id.clone());
    let mut node = b.connectivity.nodes[6].clone();
    node.meta = meta(&b, ObjectKind::Node, "second-near");
    node.conductor = trace.meta.id.clone();
    let mut config = b.port_configurations.get(PORT).unwrap().clone();
    config.ports[1].reference_net = id;
    config.ports[1].reference_contact = node.meta.id.clone();
    b.traces.push(trace);
    b.connectivity.nodes.push(node);
    b.port_configurations = PortConfigurations::from_records(&b, [config]).unwrap();
    let report = inspect(&b);
    assert_eq!(report.status(), ConnectivityStatus::Indeterminate);
    assert_eq!(
        report.issues(),
        &[
            ConnectivityIssue::MissingSignal(PortSignalRole::Positive),
            ConnectivityIssue::MissingSignal(PortSignalRole::Negative),
            ConnectivityIssue::DifferentReference(2),
            ConnectivityIssue::MissingReference(3),
            ConnectivityIssue::MissingReference(4),
        ]
    );
}

#[test]
fn f057_reject_stale_invalid_and_corrupt() {
    reject_invalid("preflight-connectivity");
}

#[test]
fn f060_reject_stale_invalid_and_corrupt() {
    reject_invalid("preflight-physical-port");
}

#[test]
fn f064_reject_stale_invalid_and_corrupt() {
    reject_invalid("assess-solver-readiness");
}

fn reject_invalid(action: &str) {
    let dir = Directory::new();
    let path = dir.0.join("source.bsi");
    save(&path, &board(false, false)).unwrap();
    for (index, arg, reason) in [
        (2, "bad", "BSI_SOURCE_SHA_INVALID"),
        (3, "0", "BSI_F050_REQUEST"),
        (3, "1", "BSI_F050_CONFIGURATION"),
        (4, "1", "BSI_F050_PROFILE_STALE"),
        (5, "B", "BSI_F050_PROFILE_STALE"),
    ] {
        let mut args = request(&path, action);
        args[index] = arg.into();
        assert!(invoke(&args).unwrap_err().contains(reason));
    }
    let stale = request(&path, action);
    fs::remove_file(&path).unwrap();
    save(&path, &board(true, true)).unwrap();
    assert!(invoke(&stale).unwrap_err().contains("BSI_SOURCE_CHANGED"));
    fs::write(&path, b"corrupt").unwrap();
    assert!(!invoke(&request(&path, action)).unwrap_err().is_empty());
}
