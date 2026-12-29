use super::{capture, coupon, readiness_board, save, Directory};
use boardsi_native::{
    stripline::{Model, Parameters},
    SolverInputHandoff,
};
use serde_json::Value;
use sha2::{Digest, Sha256};
use std::{fs, path::Path, process::Command};

pub(super) fn request(
    action: &str,
    path: &Path,
    input: &SolverInputHandoff,
    sha: &str,
    revision: &str,
    structure: &str,
) -> Command {
    let s = input.snapshot();
    let mut cmd = Command::new(env!("CARGO_BIN_EXE_boardsi-native-file"));
    cmd.env_remove("BOARDSI_ARTWORK_REQUEST")
        .arg(action)
        .arg(path)
        .arg(sha)
        .arg(s.port_configuration_id().to_string())
        .arg(s.frequency_profile_id().to_string())
        .arg(revision)
        .arg(structure);
    cmd
}

pub(super) fn execute(path: &Path, input: &SolverInputHandoff, structure: &str) -> Value {
    let s = input.snapshot();
    let sha = format!("{:x}", Sha256::digest(fs::read(path).unwrap()));
    let revision = s.frequency_profile_revision();
    let out = request("execute-solver", path, input, &sha, revision, structure)
        .output()
        .unwrap();
    assert!(
        out.status.success(),
        "{}",
        String::from_utf8_lossy(&out.stderr)
    );
    assert!(out.stdout.len() <= 59000);
    let v: Value = serde_json::from_slice(&out.stdout).unwrap();
    assert_eq!(v["action"], "execute-solver");
    assert_eq!(v["native_document_sha256"], sha);
    assert_eq!(v["run_configuration_snapshot_sha256"], s.digest_hex());
    assert_eq!(
        v["frequency_grid_snapshot_sha256"],
        s.frequency_grid_snapshot().digest_hex()
    );
    assert_eq!(v["native_read_only"], input.is_read_only());
    assert_eq!(v["physical_si"], "NOT_RUN");
    assert_eq!(v["result"]["structure"], structure);
    let mut cmd = request(
        "execute-s-parameters",
        path,
        input,
        &sha,
        revision,
        structure,
    );
    let output = cmd.arg(s.digest_hex()).arg("a005").output().unwrap();
    assert!(
        output.status.success(),
        "{}",
        String::from_utf8_lossy(&output.stderr)
    );
    assert!(output.stdout.len() <= 59000);
    let mut response: Value = serde_json::from_slice(&output.stdout).unwrap();
    assert_eq!(response["action"], "execute-s-parameters");
    assert_eq!(response["request_id"], "a005");
    for (key, expected) in v.as_object().unwrap() {
        if key != "action" {
            assert_eq!(&response[key.as_str()], expected, "{key}");
        }
    }
    let mut result = v["result"].clone();
    result["s_parameters"] = response["s_parameters"].take();
    result
}

pub(super) fn compare(r: &Value, p: &Parameters) {
    assert_eq!(
        r["model"],
        match p.model {
            Model::Ph05 => "PH-05",
            Model::Ph06A => "PH-06A",
            Model::Ph07A => "PH-07A",
        }
    );
    for (key, want) in [
        ("c_f_per_m", p.c_f_per_m),
        ("c0_f_per_m", p.c0_f_per_m),
        ("lext_h_per_m", p.lext_h_per_m),
        ("epsilon_effective", p.epsilon_effective),
        ("z0_ohm", p.z0_ohm),
        ("delay_s_per_m", p.delay_s_per_m),
        ("delay_s", p.delay_s),
    ] {
        let got = r[key].as_f64().unwrap();
        let delta = (got / want - 1.).abs();
        println!(
            "G006 {} {key} SI {got:e} native {want:e} relative {delta:e}",
            r["model"]
        );
        assert!(delta <= 1e-12);
    }
    for (key, m) in [("coarse", &p.coarse), ("fine", &p.fine)] {
        assert_eq!(r[key]["nx"], m.nx);
        assert_eq!(r[key]["nz"], m.nz);
        for k in ["dielectric_residual", "vacuum_residual"] {
            assert!((0.0..=1e-8).contains(&r[key][k].as_f64().unwrap()));
        }
    }
}

#[test]
fn g006_failures_publish_nothing() {
    let dir = Directory::new();
    for (name, b, structure, reason) in [
        (
            "material",
            readiness_board("material").unwrap(),
            "stripline",
            "Readiness(Blocked)",
        ),
        (
            "unknown",
            readiness_board("missing-paths").unwrap(),
            "stripline",
            "Readiness(Indeterminate)",
        ),
        (
            "diff",
            readiness_board("differential").unwrap(),
            "stripline",
            "Selection",
        ),
        (
            "gap",
            coupon(325, false),
            "stripline",
            "BSI_G006_UNQUALIFIED_SECTION",
        ),
        (
            "side",
            coupon(200, false),
            "microstrip-bottom",
            "BSI_G006_INPUT",
        ),
        ("bad", coupon(375, false), "auto", "BSI_G006_STRUCTURE"),
        (
            "stale",
            coupon(375, false),
            "stripline",
            "BSI_SOURCE_CHANGED",
        ),
        (
            "profile",
            coupon(375, false),
            "stripline",
            "BSI_F050_PROFILE_STALE",
        ),
    ] {
        let path = dir.0.join(format!("{name}.bsi"));
        save(&path, &b).unwrap();
        let input = capture(&path);
        let bytes = fs::read(&path).unwrap();
        let sha = if name == "stale" {
            "0".repeat(64)
        } else {
            format!("{:x}", Sha256::digest(&bytes))
        };
        let rev = if name == "profile" {
            "stale"
        } else {
            input.snapshot().frequency_profile_revision()
        };
        let out = request("execute-solver", &path, &input, &sha, rev, structure)
            .output()
            .unwrap();
        let err = String::from_utf8_lossy(&out.stderr);
        assert!(
            !out.status.success() && out.stdout.is_empty() && err.contains(reason),
            "{name} {err}"
        );
        assert_eq!(bytes, fs::read(path).unwrap());
    }
}

#[test]
fn g006_h005_stale_invalid_and_cancelled() {
    use std::process::Stdio;

    let dir = Directory::new();
    let path = dir.0.join("h005.bsi");
    save(&path, &coupon(375, false)).unwrap();
    let input = capture(&path);
    let bytes = fs::read(&path).unwrap();
    let sha = format!("{:x}", Sha256::digest(&bytes));
    let s = input.snapshot();
    let command = || {
        request(
            "execute-s-parameters",
            &path,
            &input,
            &sha,
            s.frequency_profile_revision(),
            "stripline",
        )
    };
    for (digest, id, reason) in [
        ("0".repeat(64), "a005", "BSI_H005_STALE"),
        (s.digest_hex(), "!", "BSI_H005_REQUEST"),
    ] {
        let out = command().arg(digest).arg(id).output().unwrap();
        assert!(!out.status.success() && out.stdout.is_empty());
        assert!(String::from_utf8_lossy(&out.stderr).contains(reason));
    }
    let mut child = command()
        .arg(s.digest_hex())
        .arg("a006")
        .stdout(Stdio::piped())
        .spawn()
        .unwrap();
    child.kill().unwrap();
    let out = child.wait_with_output().unwrap();
    assert!(!out.status.success() && out.stdout.is_empty());
    assert_eq!(bytes, fs::read(path).unwrap());
}
