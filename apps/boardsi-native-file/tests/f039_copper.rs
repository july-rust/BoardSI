//! F039: actual Worker, independent SQLite rational oracle and lossless preservation.
#[path = "../src/f039_fixture.rs"]
mod f039_fixture;

use boardsi_model::{Property, PropertySource, Rational};
use boardsi_native::{canonical_semantics_equal, load, save};
use rusqlite::Connection;
use serde_json::Value;
use sha2::{Digest, Sha256};
use std::{
    fs,
    path::Path,
    process::{Command, Output},
    time::{SystemTime, UNIX_EPOCH},
};

const ID: &str = r#"{"source_index":0,"kind":"Layer","source_object":"L2","part":""}"#;
const DOCUMENT: &str = "F039-test-document";
const REVISION: &str = "R2";

fn digest(path: &Path) -> String {
    format!("{:x}", Sha256::digest(fs::read(path).unwrap()))
}

fn source() -> PropertySource {
    PropertySource {
        document: DOCUMENT.into(),
        revision: REVISION.into(),
        method: "User-entered copper thickness assumption (F039)".into(),
        reference_frequency_hz: None,
        temperature_c: None,
    }
}

fn derived_source() -> PropertySource {
    PropertySource {
        document: DOCUMENT.into(),
        revision: REVISION.into(),
        method: "Derived downstream upper-face Z by exact Rational F039 Stackup reflow".into(),
        reference_frequency_hz: None,
        temperature_c: None,
    }
}

fn edit(src: &Path, dst: &Path, sha: &str, thickness: &str) -> Output {
    edit_id(src, dst, sha, ID, thickness)
}

fn edit_id(src: &Path, dst: &Path, sha: &str, id: &str, thickness: &str) -> Output {
    Command::new(env!("CARGO_BIN_EXE_boardsi-native-file"))
        .args([
            "save-copper-thickness-reflow",
            src.to_str().unwrap(),
            dst.to_str().unwrap(),
            sha,
            id,
            thickness,
            DOCUMENT,
            REVISION,
        ])
        .env_remove("BOARDSI_ARTWORK_REQUEST")
        .output()
        .unwrap()
}

fn preview(src: &Path, sha: &str, thickness: &str) -> Output {
    Command::new(env!("CARGO_BIN_EXE_boardsi-native-file"))
        .args([
            "preview-copper-thickness-reflow",
            src.to_str().unwrap(),
            sha,
            ID,
            thickness,
            DOCUMENT,
            REVISION,
        ])
        .env_remove("BOARDSI_ARTWORK_REQUEST")
        .output()
        .unwrap()
}

fn temp_dir(label: &str) -> std::path::PathBuf {
    let nanos = SystemTime::now()
        .duration_since(UNIX_EPOCH)
        .unwrap()
        .as_nanos();
    let dir = std::env::temp_dir().join(format!(
        "boardsi-f039-{label}-{}-{nanos}",
        std::process::id()
    ));
    fs::create_dir(&dir).unwrap();
    dir
}

fn expected_reflow() -> boardsi_model::BoardModel {
    let mut expected = f039_fixture::fixture();
    expected.stackup.layers[2].thickness_m = Property::Assumed {
        value: Rational::new(7, 200000).unwrap(),
        source: source(),
    };
    for (index, numerator, denominator) in [(3, 17, 100000), (4, 37, 100000)] {
        expected.stackup.layers[index].z_m = Property::Assumed {
            value: Rational::new(numerator, denominator).unwrap(),
            source: derived_source(),
        };
    }
    expected
}

fn check_reflow(path: &Path) {
    let expected = expected_reflow();
    let loaded = load(path).unwrap();
    assert!(canonical_semantics_equal(loaded.model(), &expected));
    let sql = Connection::open(path).unwrap();
    for (name, z_state, z_n, z_d, t_state, t_n, t_d) in [
        (
            "L1",
            "Confirmed",
            0i128,
            1i128,
            "Confirmed",
            7i128,
            200000i128,
        ),
        ("core", "Confirmed", 7, 200000, "Assumed", 1, 10000),
        ("L2", "Assumed", 27, 200000, "Assumed", 7, 200000),
        ("prepreg", "Assumed", 17, 100000, "Confirmed", 1, 5000),
        ("L3", "Assumed", 37, 100000, "Confirmed", 7, 200000),
    ] {
        let row: (String, Vec<u8>, Vec<u8>, String, Vec<u8>, Vec<u8>) = sql
            .query_row(
                "SELECT l.z_status,l.z_num_le,l.z_den_le,l.thickness_status,l.thickness_num_le,l.thickness_den_le FROM layers l JOIN objects o ON o.id=l.object_id WHERE o.source_object=?1",
                [name],
                |r| Ok((r.get(0)?, r.get(1)?, r.get(2)?, r.get(3)?, r.get(4)?, r.get(5)?)),
            )
            .unwrap();
        assert_eq!(row.0, z_state, "{name}");
        assert_eq!(row.1, z_n.to_le_bytes(), "{name}");
        assert_eq!(row.2, z_d.to_le_bytes(), "{name}");
        assert_eq!(row.3, t_state, "{name}");
        assert_eq!(row.4, t_n.to_le_bytes(), "{name}");
        assert_eq!(row.5, t_d.to_le_bytes(), "{name}");
    }
    let mut total = Rational::integer(0);
    for name in ["L1", "core", "L2", "prepreg", "L3"] {
        let (n, d): (Vec<u8>, Vec<u8>) = sql
            .query_row(
                "SELECT l.thickness_num_le,l.thickness_den_le FROM layers l JOIN objects o ON o.id=l.object_id WHERE o.source_object=?1",
                [name],
                |r| Ok((r.get(0)?, r.get(1)?)),
            )
            .unwrap();
        total = total
            .checked_add(
                Rational::new(
                    i128::from_le_bytes(n.try_into().unwrap()),
                    i128::from_le_bytes(d.try_into().unwrap()),
                )
                .unwrap(),
            )
            .unwrap();
    }
    assert_eq!(total, Rational::new(81, 200000).unwrap());
}

#[test]
fn f039_preview_and_worker_reflow_exact_stackup_and_preserve_source() {
    let dir = temp_dir("positive");
    let original = dir.join("original.bsi");
    let edited = dir.join("edited.bsi");
    save(&original, &f039_fixture::fixture()).unwrap();
    let original_sha = digest(&original);

    let preview_output = preview(&original, &original_sha, "0.035");
    assert!(
        preview_output.status.success(),
        "{}",
        String::from_utf8_lossy(&preview_output.stderr)
    );
    let preview: Value = serde_json::from_slice(&preview_output.stdout).unwrap();
    assert_eq!(preview["schema"], "BSI_F039_COPPER_REFLOW_PREVIEW_V1");
    assert_eq!(preview["source_sha256"], original_sha);
    assert_eq!(preview["layers"].as_array().unwrap().len(), 5);
    assert_eq!(preview["total_thickness"]["numerator"], "81");
    assert_eq!(preview["total_thickness"]["denominator"], "200000");
    assert_eq!(
        preview["copper_edit"]["old_total_thickness"]["numerator"],
        "97"
    );
    assert_eq!(
        preview["copper_edit"]["old_total_thickness"]["denominator"],
        "250000"
    );
    assert_eq!(preview["copper_edit"]["thickness_delta"]["numerator"], "17");
    assert_eq!(
        preview["copper_edit"]["thickness_delta"]["denominator"],
        "1000000"
    );
    assert_eq!(preview["layers"][3]["new_z"]["value"]["numerator"], "17");
    assert_eq!(
        preview["layers"][3]["new_z"]["value"]["denominator"],
        "100000"
    );
    assert_eq!(preview["layers"][3]["action"], "DERIVED_ASSUMED");
    assert_eq!(digest(&original), original_sha);
    assert!(!edited.exists());

    let output = edit(&original, &edited, &original_sha, "0.035");
    assert!(
        output.status.success(),
        "{}",
        String::from_utf8_lossy(&output.stderr)
    );
    check_reflow(&edited);
    assert_eq!(digest(&original), original_sha);
    assert_ne!(digest(&edited), original_sha);
    fs::remove_dir_all(dir).unwrap();
}

#[test]
fn f039_decrease_missing_and_confirmed_exact_match() {
    let dir = temp_dir("cases");
    for (case, input, expected_z) in [
        ("decrease", "0.010", 145),
        ("missing", "0.035", 170),
        ("equal", "0.018", 153),
    ] {
        let mut board = f039_fixture::fixture();
        if case == "missing" {
            board.stackup.layers[2].thickness_m = Property::Missing;
        }
        if case == "equal" {
            board.stackup.layers[3].z_m = Property::Confirmed {
                value: Rational::new(153, 1_000_000).unwrap(),
                source: source(),
            };
        }
        let original = dir.join(format!("{case}.bsi"));
        let edited = dir.join(format!("{case}-edited.bsi"));
        save(&original, &board).unwrap();
        let sha = digest(&original);
        let result = edit(&original, &edited, &sha, input);
        assert!(result.status.success(), "{case}: {:?}", result);
        let reopened = load(&edited).unwrap();
        assert_eq!(
            reopened.model().stackup.layers[3].z_m.value(),
            Some(&Rational::new(expected_z, 1_000_000).unwrap())
        );
        if case == "equal" {
            assert_eq!(
                reopened.model().stackup.layers[3].z_m,
                board.stackup.layers[3].z_m
            );
        }
        assert_eq!(digest(&original), sha);
    }
    fs::remove_dir_all(dir).unwrap();
}

#[test]
fn f039_reject_unsafe_or_incomplete_edits() {
    let dir = temp_dir("negative");
    let target = dir.join("target.bsi");
    for case in ["confirmed", "conflict", "missing_z", "missing_downstream"] {
        let mut board = f039_fixture::fixture();
        match case {
            "confirmed" => {
                board.stackup.layers[2].thickness_m = Property::Confirmed {
                    value: Rational::new(18, 1_000_000).unwrap(),
                    source: source(),
                };
            }
            "conflict" => {
                board.stackup.layers[3].z_m = Property::Confirmed {
                    value: Rational::new(153, 1_000_000).unwrap(),
                    source: source(),
                };
            }
            "missing_z" => board.stackup.layers[2].z_m = Property::Missing,
            _ => board.stackup.layers[3].thickness_m = Property::Missing,
        }
        let original = dir.join(format!("{case}.bsi"));
        save(&original, &board).unwrap();
        let sha = digest(&original);
        assert!(!edit(&original, &target, &sha, "0.035").status.success());
        assert!(!target.exists());
        assert_eq!(digest(&original), sha);
    }
    let original = dir.join("normal.bsi");
    save(&original, &f039_fixture::fixture()).unwrap();
    let sha = digest(&original);
    for input in ["0", "-1", "NaN", "1e-3", "0,035"] {
        assert!(!edit(&original, &target, &sha, input).status.success());
        assert!(!target.exists());
    }
    let dielectric = ID.replace("L2", "core");
    assert!(!edit_id(&original, &target, &sha, &dielectric, "0.035")
        .status
        .success());
    assert!(!edit_id(&original, &target, &sha, "{}", "0.035")
        .status
        .success());
    assert!(!target.exists());
    assert!(!edit(&original, &target, &"0".repeat(64), "0.035")
        .status
        .success());
    assert!(!edit(&original, &original, &sha, "0.035").status.success());
    fs::write(&target, b"existing").unwrap();
    assert!(!edit(&original, &target, &sha, "0.035").status.success());
    assert_eq!(fs::read(&target).unwrap(), b"existing");
    assert_eq!(digest(&original), sha);
    fs::remove_dir_all(dir).unwrap();
}

#[cfg(feature = "f004-qualification")]
#[test]
fn f039_staged_source_mutation_and_target_race_are_rejected() {
    use std::{
        process::Stdio,
        thread,
        time::{Duration, Instant},
    };

    let dir = temp_dir("race");
    for mutate_source in [true, false] {
        let original = dir.join(format!("source-{mutate_source}.bsi"));
        let target = dir.join(format!("target-{mutate_source}.bsi"));
        let marker = dir.join(format!("pre-publish-{mutate_source}.marker"));
        let resume = marker.with_extension("resume");
        save(&original, &f039_fixture::fixture()).unwrap();
        let sha = digest(&original);
        // Prepare the replacement before entering the paused interval.
        let replacement = dir.join("replacement.bsi");
        if mutate_source {
            let mut board = f039_fixture::fixture();
            board.stackup.layers[2].thickness_m = Property::Assumed {
                value: Rational::new(18, 1_000_000).unwrap(),
                source: source(),
            };
            save(&replacement, &board).unwrap();
            assert!(load(&replacement).is_ok());
        }
        let mut worker = Command::new(env!("CARGO_BIN_EXE_boardsi-native-file"))
            .args([
                "save-copper-thickness-reflow",
                original.to_str().unwrap(),
                target.to_str().unwrap(),
                &sha,
                ID,
                "0.035",
                DOCUMENT,
                REVISION,
            ])
            .env_remove("BOARDSI_ARTWORK_REQUEST")
            .env("BOARDSI_F003_QUAL_MODE", "pause-until-resume")
            .env("BOARDSI_F003_QUAL_MARKER", &marker)
            .stdout(Stdio::piped())
            .stderr(Stdio::piped())
            .spawn()
            .unwrap();
        let deadline = Instant::now() + Duration::from_secs(60);
        while Instant::now() < deadline {
            if marker.is_file() || worker.try_wait().unwrap().is_some() {
                break;
            }
            thread::sleep(Duration::from_millis(50));
        }
        if !marker.is_file() {
            let _ = worker.kill();
            let output = worker.wait_with_output().unwrap();
            panic!(
                "F039 staged pre-publication marker was not reached; status={}; stdout={:?}; stderr={:?}",
                output.status,
                String::from_utf8_lossy(&output.stdout),
                String::from_utf8_lossy(&output.stderr)
            );
        }
        if mutate_source {
            fs::copy(&replacement, &original).unwrap();
        } else {
            fs::write(&target, b"F039 competing publisher").unwrap();
        }
        fs::write(resume, b"resume").unwrap();
        let output = worker.wait_with_output().unwrap();
        assert!(!output.status.success());
        let stderr = String::from_utf8_lossy(&output.stderr);
        assert!(
            !stderr.contains("qualification resume timeout"),
            "F039 did not reach the publication guard: {stderr}"
        );
        if mutate_source {
            assert!(
                stderr.contains("BSI_SOURCE_CHANGED"),
                "expected BSI_SOURCE_CHANGED; stdout={:?}; stderr={stderr}",
                String::from_utf8_lossy(&output.stdout)
            );
            assert!(!target.exists());
            assert_ne!(digest(&original), sha);
            assert!(load(&original).is_ok());
        } else {
            assert_eq!(fs::read(&target).unwrap(), b"F039 competing publisher");
            assert_eq!(digest(&original), sha);
        }
    }
    fs::remove_dir_all(dir).unwrap();
}
