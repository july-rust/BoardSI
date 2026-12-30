use super::{g006, i005};
use boardsi_native::{
    cross_section::Structure,
    material_loss::{rlgc::Mode, scattering::Response},
    stripline::Model,
    SolverInputHandoff,
};
use serde_json::{json, Value};
use sha2::{Digest, Sha256};
use std::{fs, path::Path, process::Stdio};

pub(super) fn verify(
    path: &Path,
    input: &SolverInputHandoff,
    kind: Structure,
    section: Model,
    native: &Response<'_>,
) {
    let bytes = fs::read(path).unwrap();
    let sha = format!("{:x}", Sha256::digest(&bytes));
    let snapshot = input.snapshot();
    let digest = snapshot.digest_hex();
    let grid = input.frequency_grid_snapshot().digest_hex();
    let structure = match kind {
        Structure::Stripline => "stripline",
        Structure::Microstrip { bottom: false } => "microstrip-top",
        Structure::Microstrip { bottom: true } => "microstrip-bottom",
    };
    let model = match section {
        Model::Ph05 => "PH-05",
        Model::Ph06A => "PH-06A",
        Model::Ph07A => "PH-07A",
    };
    let p = &native.parameters;
    let mode = match p.mode {
        Mode::ConductorOnly => "conductor",
        Mode::ConductorAndDielectric => "combined",
    };
    let e = &p.evidence;
    let mu = p.permeability_h_per_m.unwrap();
    let leakage = if e.dc_properties_supported {
        "none"
    } else {
        "unknown"
    };
    let command = |hash: &str, id: &str, m: &str| {
        let mut cmd = g006::request(
            "execute-conductor-loss",
            path,
            input,
            &sha,
            snapshot.frequency_profile_revision(),
            structure,
        );
        cmd.args([hash, id, m, &e.source, "23"])
            .arg(e.dc_properties_supported.to_string())
            .args([
                leakage,
                "0.0002",
                if e.upper_width_m.is_some() {
                    "0.0004"
                } else {
                    "-"
                },
            ])
            .arg(e.parallel_at_both_ends.to_string());
        cmd
    };
    let out = command(&digest, "c005", mode)
        .arg(mu.to_string())
        .output()
        .unwrap();
    assert!(
        out.status.success(),
        "{}",
        String::from_utf8_lossy(&out.stderr)
    );
    assert!(out.stdout.len() < 59000 && out.stdout.ends_with(b"\n"));
    let v: Value = serde_json::from_slice(&out.stdout).unwrap();
    let r = &v["lossy"];
    assert_eq!(v["action"], "execute-conductor-loss");
    assert_eq!(v["physical_si"], "NOT_RUN");
    assert_eq!(v["native_document_sha256"], sha);
    assert_eq!(v["structure"], structure);
    assert_eq!(v["section_model"], model);
    assert_eq!(r["schema"], "BSI_CONDUCTOR_LOSS_TWO_PORT_V1");
    assert_eq!(r["model"], "Approximate symmetric two-face slab RLGC v1");
    assert_eq!(r["reference_ohm"], p.reference_ohm);
    assert_eq!(r["length_m"], p.length_m);
    assert_eq!(r["band_hz"], json!([p.band.min_hz, p.band.max_hz]));
    assert_eq!(
        r["evidence"],
        json!({
            "source":e.source, "temperature_c":23.0,
            "dc_properties_supported":e.dc_properties_supported, "leakage":leakage,
            "lower_width_m":e.lower_width_m, "upper_width_m":e.upper_width_m,
            "parallel_at_both_ends":e.parallel_at_both_ends
        })
    );
    let current = |response: &Value| {
        response["request_id"] == "c005"
            && response["run_configuration_snapshot_sha256"] == digest
            && response["frequency_grid_snapshot_sha256"] == grid
            && response["lossy"]["mode"] == mode
            && response["lossy"]["model"] == p.model
            && response["lossy"]["permeability_h_per_m"] == mu
            && response["lossy"]["evidence"] == r["evidence"]
    };
    assert!(current(&v));
    for (key, old) in [
        ("/request_id", json!("c004")),
        ("/run_configuration_snapshot_sha256", json!("0".repeat(64))),
        ("/frequency_grid_snapshot_sha256", json!("1".repeat(64))),
        (
            "/lossy/mode",
            json!(if mode == "combined" {
                "conductor"
            } else {
                "combined"
            }),
        ),
        ("/lossy/model", json!("Approximate uniform-current RLGC v1")),
        ("/lossy/permeability_h_per_m", json!(mu * 2.0)),
        ("/lossy/evidence/source", json!("previous coupon")),
    ] {
        let mut stale = v.clone();
        *stale.pointer_mut(key).unwrap() = old;
        assert!(!current(&stale));
    }
    let worst = i005::compare(r, native);
    println!(
        "J005 {model} {structure} {mode} points={} bytes={} max_complex_error={worst:e}",
        native.results.len(),
        out.stdout.len()
    );
    if model == "PH-05" && mode == "conductor" {
        for (hash, id, permeability, reason) in [
            ("stale", "c006", "1e-6", "BSI_J005_STALE"),
            (&digest, "!", "1e-6", "BSI_J005_REQUEST"),
            (&digest, "c007", "0", "BSI_J005_REQUEST"),
            (&digest, "c008", "NaN", "BSI_J005_REQUEST"),
        ] {
            let fail = command(hash, id, mode).arg(permeability).output().unwrap();
            assert!(!fail.status.success() && fail.stdout.is_empty());
            assert!(String::from_utf8_lossy(&fail.stderr).contains(reason));
        }
        let framed = command(&digest, "c00a", mode)
            .arg(mu.to_string())
            .env("BOARDSI_ARTWORK_REQUEST", "a".repeat(32))
            .output()
            .unwrap();
        assert!(!framed.status.success() && framed.stdout.is_empty());
        assert!(String::from_utf8_lossy(&framed.stderr).contains("BSI_J005_REQUEST"));
        let mut child = command(&digest, "c009", mode)
            .arg(mu.to_string())
            .stdout(Stdio::piped())
            .spawn()
            .unwrap();
        child.kill().unwrap();
        let cancelled = child.wait_with_output().unwrap();
        assert!(!cancelled.status.success() && cancelled.stdout.is_empty());
    }
    if structure == "microstrip-top" {
        let mixed = command(&digest, "c00b", "combined")
            .arg(mu.to_string())
            .output()
            .unwrap();
        assert!(!mixed.status.success() && mixed.stdout.is_empty());
        assert!(String::from_utf8_lossy(&mixed.stderr).contains("MixedDielectric"));
    }
    assert_eq!(fs::read(path).unwrap(), bytes);
}
