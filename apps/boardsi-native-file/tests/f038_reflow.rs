//! F038: actual Worker, independent SQLite rational oracle and lossless preservation.
#[path = "../src/f038_fixture.rs"]
mod f038_fixture;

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

const ID: &str = r#"{"source_index":0,"kind":"Layer","source_object":"core","part":""}"#;
const DOCUMENT: &str = "F038-test-document";
const REVISION: &str = "R2";

fn digest(path: &Path) -> String {
    format!("{:x}", Sha256::digest(fs::read(path).unwrap()))
}

fn source() -> PropertySource {
    PropertySource {
        document: DOCUMENT.into(),
        revision: REVISION.into(),
        method: "User-entered dielectric thickness assumption (F038)".into(),
        reference_frequency_hz: None,
        temperature_c: None,
    }
}

fn derived_source() -> PropertySource {
    PropertySource {
        document: DOCUMENT.into(),
        revision: REVISION.into(),
        method: "Derived downstream upper-face Z by exact Rational F038 Stackup reflow".into(),
        reference_frequency_hz: None,
        temperature_c: None,
    }
}

fn edit(src: &Path, dst: &Path, sha: &str, thickness: &str) -> Output {
    Command::new(env!("CARGO_BIN_EXE_boardsi-native-file"))
        .args([
            "save-layer-thickness-reflow",
            src.to_str().unwrap(),
            dst.to_str().unwrap(),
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

fn preview(src: &Path, sha: &str, thickness: &str) -> Output {
    Command::new(env!("CARGO_BIN_EXE_boardsi-native-file"))
        .args([
            "preview-layer-thickness-reflow",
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
        "boardsi-f038-{label}-{}-{nanos}",
        std::process::id()
    ));
    fs::create_dir(&dir).unwrap();
    dir
}

fn expected_reflow() -> boardsi_model::BoardModel {
    let mut expected = f038_fixture::fixture();
    expected.stackup.layers[1].thickness_m = Property::Assumed {
        value: Rational::new(1, 8000).unwrap(),
        source: source(),
    };
    for (index, numerator, denominator) in [(2, 1, 6250), (3, 39, 200000), (4, 79, 200000)] {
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

    // Independent SQLite oracle: inspect the stored little-endian i128 values,
    // not the Worker JSON receipt or the Canonical model serializer.
    let sql = Connection::open(path).unwrap();
    for (name, z_state, z_n, z_d, thickness_state, thickness_n, thickness_d) in [
        (
            "L1",
            "Confirmed",
            0i128,
            1i128,
            "Confirmed",
            7i128,
            200000i128,
        ),
        ("core", "Confirmed", 7, 200000, "Assumed", 1, 8000),
        ("L2", "Assumed", 1, 6250, "Confirmed", 7, 200000),
        ("prepreg", "Assumed", 39, 200000, "Confirmed", 1, 5000),
        ("L3", "Assumed", 79, 200000, "Confirmed", 7, 200000),
    ] {
        let row: (String, Vec<u8>, Vec<u8>, String, Vec<u8>, Vec<u8>) = sql
            .query_row(
                "SELECT l.z_status,l.z_num_le,l.z_den_le,l.thickness_status,l.thickness_num_le,l.thickness_den_le FROM layers l JOIN objects o ON o.id=l.object_id WHERE o.source_object=?1",
                [name],
                |r| Ok((r.get(0)?, r.get(1)?, r.get(2)?, r.get(3)?, r.get(4)?, r.get(5)?)),
            )
            .unwrap();
        assert_eq!(row.0, z_state, "{name} Z state");
        assert_eq!(row.1, z_n.to_le_bytes(), "{name} Z numerator");
        assert_eq!(row.2, z_d.to_le_bytes(), "{name} Z denominator");
        assert_eq!(row.3, thickness_state, "{name} thickness state");
        assert_eq!(
            row.4,
            thickness_n.to_le_bytes(),
            "{name} thickness numerator"
        );
        assert_eq!(
            row.5,
            thickness_d.to_le_bytes(),
            "{name} thickness denominator"
        );
        if name == "L2" || name == "prepreg" || name == "L3" {
            let provenance: (String, String, String) = sql
                .query_row(
                    "SELECT p.document,p.revision,p.method FROM layer_property_sources p JOIN objects o ON o.id=p.layer_id WHERE o.source_object=?1 AND p.property_key='z_m'",
                    [name],
                    |r| Ok((r.get(0)?, r.get(1)?, r.get(2)?)),
                )
                .unwrap();
            assert_eq!(provenance.0, DOCUMENT);
            assert_eq!(provenance.1, REVISION);
            assert_eq!(provenance.2, derived_source().method);
        }
    }
    let selected_thickness_provenance: (String, String, String) = sql
        .query_row(
            "SELECT p.document,p.revision,p.method FROM layer_property_sources p JOIN objects o ON o.id=p.layer_id WHERE o.source_object='core' AND p.property_key='thickness_m'",
            [],
            |r| Ok((r.get(0)?, r.get(1)?, r.get(2)?)),
        )
        .unwrap();
    assert_eq!(selected_thickness_provenance.0, DOCUMENT);
    assert_eq!(selected_thickness_provenance.1, REVISION);
    assert_eq!(selected_thickness_provenance.2, source().method);

    // Sum the persisted SQLite Rational thicknesses independently.
    let mut total = Rational::integer(0);
    for name in ["L1", "core", "L2", "prepreg", "L3"] {
        let (numerator, denominator): (Vec<u8>, Vec<u8>) = sql
            .query_row(
                "SELECT l.thickness_num_le,l.thickness_den_le FROM layers l JOIN objects o ON o.id=l.object_id WHERE o.source_object=?1",
                [name],
                |r| Ok((r.get(0)?, r.get(1)?)),
            )
            .unwrap();
        let numerator = i128::from_le_bytes(numerator.try_into().unwrap());
        let denominator = i128::from_le_bytes(denominator.try_into().unwrap());
        total = total
            .checked_add(Rational::new(numerator, denominator).unwrap())
            .unwrap();
    }
    assert_eq!(total, Rational::new(43, 100000).unwrap());
}

#[test]
fn f038_preview_and_worker_reflow_exact_stackup_and_preserve_source() {
    let dir = temp_dir("positive");
    let original = dir.join("original.bsi");
    let edited = dir.join("edited.bsi");
    save(&original, &f038_fixture::fixture()).unwrap();
    let original_sha = digest(&original);

    let preview_output = preview(&original, &original_sha, "0.125");
    assert!(
        preview_output.status.success(),
        "{}",
        String::from_utf8_lossy(&preview_output.stderr)
    );
    let preview: Value = serde_json::from_slice(&preview_output.stdout).unwrap();
    assert_eq!(preview["schema"], "BSI_F038_STACKUP_REFLOW_PREVIEW_V1");
    assert_eq!(preview["source_sha256"], original_sha);
    assert_eq!(preview["layers"].as_array().unwrap().len(), 5);
    assert_eq!(preview["total_thickness"]["numerator"], "43");
    assert_eq!(preview["total_thickness"]["denominator"], "100000");
    assert_eq!(preview["layers"][2]["new_z"]["value"]["numerator"], "1");
    assert_eq!(
        preview["layers"][2]["new_z"]["value"]["denominator"],
        "6250"
    );
    assert_eq!(preview["layers"][2]["action"], "DERIVED_ASSUMED");
    assert_eq!(digest(&original), original_sha);
    assert!(!edited.exists());

    let output = edit(&original, &edited, &original_sha, "0.125");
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
fn f038_confirmed_downstream_z_is_preserved_only_when_exactly_equal() {
    let dir = temp_dir("confirmed");
    let original = dir.join("original.bsi");
    let edited = dir.join("edited.bsi");
    let mut board = f038_fixture::fixture();
    board.stackup.layers[2].z_m = Property::Confirmed {
        value: Rational::new(135, 1_000_000).unwrap(),
        source: PropertySource {
            document: "verified-stackup".into(),
            revision: "B".into(),
            method: "Confirmed source Z".into(),
            reference_frequency_hz: None,
            temperature_c: None,
        },
    };
    board.stackup.layers[3].z_m = Property::Confirmed {
        value: Rational::new(170, 1_000_000).unwrap(),
        source: PropertySource {
            document: "verified-stackup".into(),
            revision: "B".into(),
            method: "Confirmed source Z".into(),
            reference_frequency_hz: None,
            temperature_c: None,
        },
    };
    board.stackup.layers[4].z_m = Property::Confirmed {
        value: Rational::new(370, 1_000_000).unwrap(),
        source: PropertySource {
            document: "verified-stackup".into(),
            revision: "B".into(),
            method: "Confirmed source Z".into(),
            reference_frequency_hz: None,
            temperature_c: None,
        },
    };
    save(&original, &board).unwrap();
    let sha = digest(&original);
    let output = edit(&original, &edited, &sha, "0.100");
    assert!(
        output.status.success(),
        "{}",
        String::from_utf8_lossy(&output.stderr)
    );
    let reopened = load(&edited).unwrap();
    for index in 2..5 {
        assert!(matches!(
            &reopened.model().stackup.layers[index].z_m,
            Property::Confirmed { .. }
        ));
    }
    assert_eq!(digest(&original), sha);
    fs::remove_dir_all(dir).unwrap();
}

#[test]
fn f038_worker_rejects_unsafe_or_incomplete_reflow_without_partial_target() {
    let dir = temp_dir("negative");
    let original = dir.join("original.bsi");
    let target = dir.join("target.bsi");
    let mut cases = Vec::new();

    let mut selected_z_missing = f038_fixture::fixture();
    selected_z_missing.stackup.layers[1].z_m = Property::Missing;
    cases.push(("selected-z-missing", selected_z_missing));

    let mut downstream_thickness_missing = f038_fixture::fixture();
    downstream_thickness_missing.stackup.layers[3].thickness_m = Property::Missing;
    cases.push(("downstream-thickness-missing", downstream_thickness_missing));

    let mut confirmed_conflict = f038_fixture::fixture();
    confirmed_conflict.stackup.layers[2].z_m = Property::Confirmed {
        value: Rational::new(135, 1_000_000).unwrap(),
        source: PropertySource {
            document: "verified-stackup".into(),
            revision: "A".into(),
            method: "Confirmed source Z".into(),
            reference_frequency_hz: None,
            temperature_c: None,
        },
    };
    cases.push(("confirmed-z-conflict", confirmed_conflict));

    let mut selected_thickness_confirmed = f038_fixture::fixture();
    selected_thickness_confirmed.stackup.layers[1].thickness_m = Property::Confirmed {
        value: Rational::new(100, 1_000_000).unwrap(),
        source: PropertySource {
            document: "verified-stackup".into(),
            revision: "A".into(),
            method: "Confirmed thickness".into(),
            reference_frequency_hz: None,
            temperature_c: None,
        },
    };
    cases.push(("selected-thickness-confirmed", selected_thickness_confirmed));

    // The source remains a valid contiguous stackup, but the new decimal
    // denominator makes the first reflow addition overflow checked i128.
    let mut overflow = f038_fixture::fixture();
    let base = i128::MAX - 10;
    let overflow_source = PropertySource {
        document: "overflow-fixture".into(),
        revision: "A".into(),
        method: "Synthetic checked-arithmetic boundary".into(),
        reference_frequency_hz: None,
        temperature_c: None,
    };
    overflow.stackup.layers[0].z_m = Property::Confirmed {
        value: Rational::new(base - 1, 1).unwrap(),
        source: overflow_source.clone(),
    };
    overflow.stackup.layers[0].thickness_m = Property::Confirmed {
        value: Rational::integer(1),
        source: overflow_source.clone(),
    };
    overflow.stackup.layers[1].z_m = Property::Confirmed {
        value: Rational::new(base, 1).unwrap(),
        source: overflow_source.clone(),
    };
    overflow.stackup.layers[1].thickness_m = Property::Assumed {
        value: Rational::integer(1),
        source: overflow_source.clone(),
    };
    for (index, offset) in [(2, 1i128), (3, 2), (4, 3)] {
        overflow.stackup.layers[index].z_m = Property::Confirmed {
            value: Rational::new(base + offset, 1).unwrap(),
            source: overflow_source.clone(),
        };
        overflow.stackup.layers[index].thickness_m = Property::Confirmed {
            value: Rational::integer(1),
            source: overflow_source.clone(),
        };
    }
    cases.push(("rational-overflow", overflow));

    for (name, board) in cases {
        let source_path = dir.join(format!("{name}.bsi"));
        save(&source_path, &board).unwrap();
        let sha = digest(&source_path);
        let output = edit(&source_path, &target, &sha, "0.125");
        assert!(!output.status.success(), "{name}");
        assert!(!target.exists(), "{name}");
        assert_eq!(digest(&source_path), sha, "{name}");
    }

    save(&original, &f038_fixture::fixture()).unwrap();
    let sha = digest(&original);
    for invalid in ["0", "-1", "+1", ".1", "1.", "NaN", "1e-3", "0,125"] {
        let output = edit(&original, &target, &sha, invalid);
        assert!(!output.status.success(), "{invalid}");
        assert!(!target.exists(), "{invalid}");
    }
    assert!(!edit(&original, &target, &"0".repeat(64), "0.125")
        .status
        .success());
    assert!(!target.exists());
    assert!(!edit(&original, &original, &sha, "0.125").status.success());
    assert_eq!(digest(&original), sha);

    let existing = dir.join("existing.bsi");
    fs::write(&existing, b"existing target must survive").unwrap();
    let existing_before = fs::read(&existing).unwrap();
    assert!(!edit(&original, &existing, &sha, "0.125").status.success());
    assert_eq!(fs::read(&existing).unwrap(), existing_before);
    fs::remove_dir_all(dir).unwrap();
}

#[cfg(feature = "f004-qualification")]
#[test]
fn f038_staged_source_mutation_and_target_race_are_rejected() {
    use std::{process::Stdio, thread, time::Duration};

    let dir = temp_dir("race");
    for mutate_source in [true, false] {
        let original = dir.join(format!("source-{mutate_source}.bsi"));
        let target = dir.join(format!("target-{mutate_source}.bsi"));
        let marker = dir.join(format!("pre-publish-{mutate_source}.marker"));
        let resume = marker.with_extension("resume");
        save(&original, &f038_fixture::fixture()).unwrap();
        let sha = digest(&original);
        let mut worker = Command::new(env!("CARGO_BIN_EXE_boardsi-native-file"))
            .args([
                "save-layer-thickness-reflow",
                original.to_str().unwrap(),
                target.to_str().unwrap(),
                &sha,
                ID,
                "0.125",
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
        for _ in 0..200 {
            if marker.exists() || worker.try_wait().unwrap().is_some() {
                break;
            }
            thread::sleep(Duration::from_millis(50));
        }
        if !marker.exists() {
            let _ = worker.kill();
            let _ = worker.wait();
            panic!("F038 staged pre-publication marker was not reached");
        }
        if mutate_source {
            let mut board = f038_fixture::fixture();
            board.stackup.layers[1].thickness_m = Property::Assumed {
                value: Rational::new(1, 10000).unwrap(),
                source: source(),
            };
            let replacement = dir.join("replacement.bsi");
            save(&replacement, &board).unwrap();
            fs::copy(&replacement, &original).unwrap();
        } else {
            fs::write(&target, b"F038 competing publisher").unwrap();
        }
        fs::write(resume, b"resume").unwrap();
        let output = worker.wait_with_output().unwrap();
        assert!(!output.status.success());
        if mutate_source {
            assert!(String::from_utf8_lossy(&output.stderr).contains("BSI_SOURCE_CHANGED"));
            assert!(!target.exists());
            assert_ne!(digest(&original), sha);
            assert!(load(&original).is_ok());
        } else {
            assert_eq!(fs::read(&target).unwrap(), b"F038 competing publisher");
            assert_eq!(digest(&original), sha);
        }
    }
    fs::remove_dir_all(dir).unwrap();
}

#[test]
fn f040_high_precision_dielectric_summary_does_not_narrow_f038() {
    let dir = temp_dir("high-precision");
    let original = dir.join("original.bsi");
    let edited = dir.join("edited.bsi");
    let mut board = f038_fixture::fixture();
    let high_precision =
        Rational::new(10_000_000_000_000_001, 100_000_000_000_000_000_000).unwrap();
    board.stackup.layers[1].thickness_m = Property::Assumed {
        value: high_precision,
        source: source(),
    };
    // Independent exact decimal oracle for the downstream upper faces.
    for (index, numerator) in [
        (2, 13_500_000_000_000_001),
        (3, 17_000_000_000_000_001),
        (4, 37_000_000_000_000_001),
    ] {
        board.stackup.layers[index].z_m = Property::Assumed {
            value: Rational::new(numerator, 100_000_000_000_000_000_000).unwrap(),
            source: source(),
        };
    }
    save(&original, &board).unwrap();
    let sha = digest(&original);
    let input = "0.10000000000000001";
    let output = preview(&original, &sha, input);
    assert!(
        output.status.success(),
        "{}",
        String::from_utf8_lossy(&output.stderr)
    );
    let receipt: Value = serde_json::from_slice(&output.stdout).unwrap();
    assert_eq!(receipt["dielectric_edit"]["thickness_delta_state"], "EXACT");
    assert_eq!(
        receipt["dielectric_edit"]["thickness_delta"]["numerator"],
        "0"
    );
    assert_eq!(
        receipt["dielectric_edit"]["thickness_delta"]["denominator"],
        "1"
    );
    let output = edit(&original, &edited, &sha, input);
    assert!(
        output.status.success(),
        "{}",
        String::from_utf8_lossy(&output.stderr)
    );
    assert_eq!(
        load(&edited).unwrap().model().stackup.layers[1]
            .thickness_m
            .value(),
        Some(&high_precision)
    );
    assert_eq!(digest(&original), sha);
    fs::remove_dir_all(dir).unwrap();
}
