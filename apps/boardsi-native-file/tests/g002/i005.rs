use super::g006;
use boardsi_native::{material_loss::scattering::Response, SolverInputHandoff};
use serde_json::Value;
use sha2::{Digest, Sha256};
use std::{fs, path::Path, process::Stdio};

pub(super) fn verify(path: &Path, input: &SolverInputHandoff, native: &Response<'_>, dual: bool) {
    let bytes = fs::read(path).unwrap();
    let sha = format!("{:x}", Sha256::digest(&bytes));
    let snapshot = input.snapshot();
    let digest = snapshot.digest_hex();
    let structure = if dual { "stripline" } else { "microstrip-top" };
    let mode = if dual { "combined" } else { "conductor" };
    let p = &native.parameters;
    let command = |hash: &str, id: &str, model: &str, leakage: &str| {
        let mut cmd = g006::request(
            "execute-lossy",
            path,
            input,
            &sha,
            snapshot.frequency_profile_revision(),
            structure,
        );
        cmd.args([hash, id, model, &p.evidence.source, "23"])
            .arg(dual.to_string())
            .args([leakage, "0.0002", if dual { "0.0004" } else { "-" }])
            .arg(dual.to_string());
        cmd
    };
    let output = command(&digest, "b005", mode, "none").output().unwrap();
    assert!(
        output.status.success(),
        "{}",
        String::from_utf8_lossy(&output.stderr)
    );
    assert!(output.stdout.len() < 59_000);
    let v: Value = serde_json::from_slice(&output.stdout).unwrap();
    assert_eq!(v["action"], "execute-lossy");
    assert_eq!(v["structure"], structure);
    assert_eq!(v["native_document_sha256"], sha);
    assert_eq!(v["run_configuration_snapshot_sha256"], digest);
    let grid = input.frequency_grid_snapshot().digest_hex();
    assert_eq!(v["frequency_grid_snapshot_sha256"], grid);
    assert_eq!(v["physical_si"], "NOT_RUN");
    let r = &v["lossy"];
    assert_eq!(r["schema"], "BSI_LOSSY_TWO_PORT_V1");
    assert_eq!(r["model"], p.model);
    assert_eq!(r["reference_ohm"], p.reference_ohm);
    assert_eq!(r["evidence"]["source"], p.evidence.source);
    assert_eq!(r["evidence"]["parallel_at_both_ends"], dual);
    let current = |id: &str, m: &str, g: &str| {
        v["request_id"] == id && r["mode"] == m && v["frequency_grid_snapshot_sha256"] == g
    };
    assert!(current("b005", mode, &grid));
    assert!(!current("b006", mode, &grid));
    assert!(!current("b005", "lossless", &grid));
    assert!(!current("b005", mode, "stale"));
    let worst = compare(r, native);
    println!(
        "I005 {mode} points={} max_complex_error={worst:e}",
        native.results.len()
    );
    let (leak, reason) = if dual {
        ("unknown", "UnsupportedDc")
    } else {
        ("none", "MixedDielectric")
    };
    for (hash, id, m, l, error) in [
        ("stale", "b007", mode, "none", "BSI_I005_STALE"),
        (&digest, "!", mode, "none", "BSI_I005_REQUEST"),
        (&digest, "b008", "auto", "none", "BSI_I005_REQUEST"),
        (&digest, "b009", "combined", leak, reason),
    ] {
        let out = command(hash, id, m, l).output().unwrap();
        assert!(!out.status.success() && out.stdout.is_empty());
        assert!(String::from_utf8_lossy(&out.stderr).contains(error));
    }
    let mut child = command(&digest, "b00a", mode, "none")
        .stdout(Stdio::piped())
        .spawn()
        .unwrap();
    child.kill().unwrap();
    let out = child.wait_with_output().unwrap();
    assert!(!out.status.success() && out.stdout.is_empty());
    assert_eq!(bytes, fs::read(path).unwrap());
}

pub(super) fn compare(r: &Value, native: &Response<'_>) -> f64 {
    let p = &native.parameters;
    let points = r["points"].as_array().unwrap();
    assert_eq!(points.len(), native.results.len());
    let mut worst = 0.0_f64;
    for ((point, expected), sample) in points.iter().zip(&native.results).zip(&p.points) {
        let hz = point["frequency_hz"].as_f64().unwrap();
        assert!((hz - expected.frequency_hz).abs() <= expected.frequency_hz * 1e-15);
        let v = sample.rlgc;
        for (key, value) in [
            ("r_ohm_per_m", v.r_ohm_per_m),
            ("l_h_per_m", v.l_h_per_m),
            ("g_s_per_m", v.g_s_per_m),
            ("c_f_per_m", v.c_f_per_m),
        ] {
            assert!((point[key].as_f64().unwrap() - value).abs() <= value * 1e-12);
        }
        assert_eq!(point["s"].as_array().unwrap().len(), 2);
        for (i, row) in expected.s.iter().enumerate() {
            assert_eq!(point["s"][i].as_array().unwrap().len(), 2);
            for (j, z) in row.iter().enumerate() {
                let pair = &point["s"][i][j];
                assert_eq!(pair.as_array().unwrap().len(), 2);
                let re = pair[0].as_f64().unwrap() - z.re;
                let im = pair[1].as_f64().unwrap() - z.im;
                let error = re.hypot(im);
                assert!(error <= 1e-12);
                worst = worst.max(error);
            }
        }
    }
    worst
}
