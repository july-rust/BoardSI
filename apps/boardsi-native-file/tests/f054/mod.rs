//! Exercise the production process against the same persisted fixtures as F053.
use super::*;
use serde_json::{json, Value};
use sha2::{Digest, Sha256};
use std::ffi::OsString;
use std::process::Command;

fn request(path: &Path) -> Vec<OsString> {
    vec![
        "preflight-solver-input".into(),
        path.as_os_str().to_owned(),
        format!("{:x}", Sha256::digest(fs::read(path).unwrap())).into(),
        PORT.to_string().into(),
        PROFILE.to_string().into(),
        "A".into(),
    ]
}

fn invoke(args: &[OsString]) -> Result<Value, String> {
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

fn checked(path: &Path) -> Value {
    let bytes = fs::read(path).unwrap();
    let input = capture(path);
    let report = SolverInputPreflight::inspect(&input);
    let mut args = request(path);
    let value = invoke(&args).unwrap();
    assert_eq!(value, invoke(&args).unwrap());
    assert_eq!(value["action"], "preflight-solver-input");
    assert_eq!(value["protocol"], "BSI_NATIVE_FILE_V1");
    assert_eq!(value["preflight_status"], report.status().as_str());
    assert_eq!(value["native_read_only"], report.is_read_only());
    assert_eq!(value["layer_count"], report.layers().len());
    assert_eq!(value["physical_not_evaluated"].as_array().unwrap().len(), 8);
    assert_eq!(value["solver_readiness"], "NOT_RUN");
    assert_eq!(value["physical_si"], "NOT_RUN");
    assert_eq!(
        value["run_configuration_snapshot_sha256"],
        input.snapshot().digest_hex()
    );
    assert_eq!(value["native_document_sha256"], args[2].to_str().unwrap());
    args[0] = "capture-run-snapshot".into();
    for (key, expected) in invoke(&args).unwrap().as_object().unwrap() {
        if key != "action" {
            assert_eq!(&value[key], expected, "{key}");
        }
    }
    assert_eq!(fs::read(path).unwrap(), bytes);
    value
}

#[test]
fn passing_and_read_only_inputs() {
    let dir = Directory::new();
    for (diff, dc) in [(false, false), (false, true), (true, false), (true, true)] {
        let path = dir.0.join(format!("{diff}-{dc}.bsi"));
        save(&path, &complete_board(diff, dc)).unwrap();
        if diff && dc {
            rusqlite::Connection::open(&path).unwrap().execute(
                "INSERT INTO extensions(extension_name,extension_version,required,payload) VALUES('f054-optional',1,0,X'01')",[]
            ).unwrap();
        }
        let v = checked(&path);
        assert_eq!(v["native_read_only"], diff && dc);
        assert_eq!(v["preflight_status"], "CHECKS_PASSED");
        assert_eq!(v["layer_diagnostics"], json!([]));
        assert_eq!(v["issues"], json!([]));
        assert_eq!(v["blocked_layer_count"], 0);
    }
}

#[test]
fn blockers_are_successful_diagnostics() {
    let dir = Directory::new();
    let path = dir.0.join("missing.bsi");
    save(&path, &board(false, false)).unwrap();
    let v = checked(&path);
    assert_eq!(v["issues"], json!(["MISSING_DIELECTRIC"]));
    assert_eq!(
        v["layer_diagnostics"][0]["dimensions"],
        "MISSING_DIMENSIONS"
    );
    assert_eq!(v["layer_diagnostics"][0]["material"], "MISSING_MATERIAL");
    let mut b = complete_board(true, true);
    b.materials[1].valid_band = assumed(FrequencyRange {
        min_hz: 1e6,
        max_hz: 30e9,
    });
    let path = dir.0.join("band.bsi");
    save(&path, &b).unwrap();
    let v = checked(&path);
    assert_eq!(v["preflight_status"], "BLOCKED");
    assert_eq!(v["layer_diagnostics"][0]["layer_index"], 1);
    assert_eq!(v["layer_diagnostics"][0]["material"], "OUTSIDE_VALID_BAND");
    assert_eq!(v["diagnostics_truncated"], false);
}

#[test]
fn bounded_diagnostics_preserve_totals() {
    let dir = Directory::new();
    let path = dir.0.join("many.bsi");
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
    save(&path, &b).unwrap();
    let v = checked(&path);
    assert_eq!(v["preflight_status"], "BLOCKED");
    assert_eq!(v["blocked_layer_count"], 130);
    assert_eq!(v["layer_diagnostics"].as_array().unwrap().len(), 128);
    assert_eq!(v["diagnostics_truncated"], true);
    assert_eq!(v["omitted_layer_count"], 2);
}

#[test]
fn reject_stale_invalid_and_corrupt() {
    let dir = Directory::new();
    let path = dir.0.join("source.bsi");
    save(&path, &complete_board(false, false)).unwrap();
    for (index, arg, reason) in [
        (2, "bad", "BSI_SOURCE_SHA_INVALID"),
        (3, "0", "BSI_F050_REQUEST"),
        (3, "1", "BSI_F050_CONFIGURATION"),
        (4, "1", "BSI_F050_PROFILE_STALE"),
        (5, "B", "BSI_F050_PROFILE_STALE"),
    ] {
        let mut args = request(&path);
        args[index] = arg.into();
        assert!(invoke(&args).unwrap_err().contains(reason));
    }
    let stale = request(&path);
    fs::remove_file(&path).unwrap();
    save(&path, &complete_board(true, true)).unwrap();
    assert!(invoke(&stale).unwrap_err().contains("BSI_SOURCE_CHANGED"));
    fs::write(&path, b"corrupt").unwrap();
    assert!(!invoke(&request(&path)).unwrap_err().is_empty());
}
