//! F037: real Worker, independent SQLite rational oracle and canonical preservation.
#[path = "../src/f036_fixture.rs"]
mod f036_fixture;

use boardsi_model::{LayerKind, Property, PropertySource, Rational};
use boardsi_native::{canonical_semantics_equal, load, save};
use rusqlite::Connection;
use sha2::{Digest, Sha256};
use std::{
    fs,
    path::Path,
    process::{Command, Output},
    time::{SystemTime, UNIX_EPOCH},
};

const ID: &str = r#"{"source_index":0,"kind":"Layer","source_object":"core","part":""}"#;
fn digest(path: &Path) -> String {
    format!("{:x}", Sha256::digest(fs::read(path).unwrap()))
}
fn edit(src: &Path, dst: &Path, sha: &str, values: [&str; 4]) -> Output {
    Command::new(env!("CARGO_BIN_EXE_boardsi-native-file"))
        .arg("save-layer-thickness")
        .arg(src)
        .arg(dst)
        .arg(sha)
        .args(values)
        .env_remove("BOARDSI_ARTWORK_REQUEST")
        .output()
        .unwrap()
}
fn source() -> PropertySource {
    PropertySource {
        document: "synthetic-datasheet".into(),
        revision: "A".into(),
        method: "User-entered dielectric thickness assumption (F037)".into(),
        reference_frequency_hz: None,
        temperature_c: None,
    }
}
fn check(path: &Path, n: i128, d: i128) {
    let mut expected = f036_fixture::fixture();
    expected.stackup.layers[1].thickness_m = Property::Assumed {
        value: Rational::new(n, d).unwrap(),
        source: source(),
    };
    let loaded = load(path).unwrap();
    assert!(canonical_semantics_equal(loaded.model(), &expected));
    let sql = Connection::open(path).unwrap();
    let row: (String, Vec<u8>, Vec<u8>, String, String, String) = sql
        .query_row(
            "SELECT l.thickness_status,l.thickness_num_le,l.thickness_den_le,p.document,p.revision,p.method FROM layers l JOIN objects o ON o.id=l.object_id JOIN layer_property_sources p ON p.layer_id=l.object_id WHERE o.source_object='core' AND p.property_key='thickness_m'",
            [],
            |r| Ok((r.get(0)?, r.get(1)?, r.get(2)?, r.get(3)?, r.get(4)?, r.get(5)?)),
        )
        .unwrap();
    assert_eq!(row.0, "Assumed");
    assert_eq!(row.1, n.to_le_bytes());
    assert_eq!(row.2, d.to_le_bytes());
    assert_eq!(row.3, "synthetic-datasheet");
    assert_eq!(row.4, "A");
    assert_eq!(row.5, source().method);
}

#[test]
fn f037_worker_exact_thickness_and_rejections() {
    let nanos = SystemTime::now()
        .duration_since(UNIX_EPOCH)
        .unwrap()
        .as_nanos();
    let dir = std::env::temp_dir().join(format!("boardsi-f037-{}-{nanos}", std::process::id()));
    fs::create_dir(&dir).unwrap();
    let original = dir.join("original.bsi");
    let edited = dir.join("edited.bsi");
    let revised = dir.join("revised.bsi");
    let rejected = dir.join("rejected.bsi");
    save(&original, &f036_fixture::fixture()).unwrap();
    let sha = digest(&original);
    let valid = [ID, "0.125", "synthetic-datasheet", "A"];
    let output = edit(&original, &edited, &sha, valid);
    assert!(
        output.status.success(),
        "{}",
        String::from_utf8_lossy(&output.stderr)
    );
    check(&edited, 1, 8000);
    let edited_sha = digest(&edited);
    let output = edit(
        &edited,
        &revised,
        &edited_sha,
        [ID, "0.200", "synthetic-datasheet", "A"],
    );
    assert!(
        output.status.success(),
        "{}",
        String::from_utf8_lossy(&output.stderr)
    );
    check(&revised, 1, 5000);
    for values in [
        [ID, "0", "synthetic-datasheet", "A"],
        [ID, "-1", "synthetic-datasheet", "A"],
        [ID, "NaN", "synthetic-datasheet", "A"],
        [ID, "inf", "synthetic-datasheet", "A"],
        [ID, "1e-3", "synthetic-datasheet", "A"],
        [ID, "0,125", "synthetic-datasheet", "A"],
        [ID, "0.125", "", "A"],
        [ID, "0.125", "synthetic-datasheet", ""],
        ["{}", "0.125", "synthetic-datasheet", "A"],
    ] {
        assert!(!edit(&original, &rejected, &sha, values).status.success());
        assert!(!rejected.exists());
    }
    assert!(!edit(&original, &rejected, &"0".repeat(64), valid)
        .status
        .success());
    assert!(!edit(&original, &original, &sha, valid).status.success());
    assert!(!edit(&original, &edited, &sha, valid).status.success());
    assert_eq!(digest(&original), sha);
    assert_eq!(digest(&edited), edited_sha);
    let mut board = f036_fixture::fixture();
    board.stackup.layers[1].thickness_m = Property::Confirmed {
        value: Rational::new(1, 10000).unwrap(),
        source: source(),
    };
    let confirmed = dir.join("confirmed.bsi");
    save(&confirmed, &board).unwrap();
    assert!(!edit(&confirmed, &rejected, &digest(&confirmed), valid)
        .status
        .success());
    let mut board = f036_fixture::fixture();
    board.stackup.layers[1].kind = LayerKind::Mask;
    let mask = dir.join("mask.bsi");
    save(&mask, &board).unwrap();
    assert!(!edit(&mask, &rejected, &digest(&mask), valid)
        .status
        .success());
    let copper = [
        r#"{"source_index":0,"kind":"Layer","source_object":"L1","part":""}"#,
        "0.125",
        "synthetic-datasheet",
        "A",
    ];
    assert!(!edit(&original, &rejected, &sha, copper).status.success());
    let mut board = f036_fixture::fixture();
    let mut downstream = board.stackup.layers[1].clone();
    downstream.meta.id.source_object = "lower-core".into();
    downstream.name = "Lower core".into();
    downstream.order = 2;
    downstream.z_m = Property::Assumed {
        value: Rational::new(1, 1000).unwrap(),
        source: source(),
    };
    board.stackup.layers.push(downstream);
    let lower = dir.join("lower.bsi");
    save(&lower, &board).unwrap();
    assert!(!edit(&lower, &rejected, &digest(&lower), valid)
        .status
        .success());
    assert!(!rejected.exists());
    assert_eq!(digest(&original), sha);
    fs::remove_dir_all(dir).unwrap();
}

#[test]
fn f037_aliases_and_unknown_extensions_are_rejected() {
    let nanos = SystemTime::now()
        .duration_since(UNIX_EPOCH)
        .unwrap()
        .as_nanos();
    let dir =
        std::env::temp_dir().join(format!("boardsi-f037-alias-{}-{nanos}", std::process::id()));
    fs::create_dir(&dir).unwrap();
    let original = dir.join("original.bsi");
    let alias = dir.join("alias.bsi");
    let rejected = dir.join("rejected.bsi");
    save(&original, &f036_fixture::fixture()).unwrap();
    let sha = digest(&original);
    let valid = [ID, "0.125", "synthetic-datasheet", "A"];
    fs::hard_link(&original, &alias).unwrap();
    assert!(!edit(&original, &alias, &sha, valid).status.success());
    assert_eq!(digest(&alias), sha);
    assert_eq!(digest(&original), sha);
    #[cfg(unix)]
    {
        let link = dir.join("link.bsi");
        std::os::unix::fs::symlink(&original, &link).unwrap();
        assert!(!edit(&original, &link, &sha, valid).status.success());
        assert_eq!(digest(&link), sha);
        let dangling = dir.join("dangling.bsi");
        let absent = dir.join("absent.bsi");
        std::os::unix::fs::symlink(&absent, &dangling).unwrap();
        assert!(!edit(&original, &dangling, &sha, valid).status.success());
        assert!(!absent.exists());
        assert!(fs::symlink_metadata(&dangling)
            .unwrap()
            .file_type()
            .is_symlink());
    }
    for required in [0, 1] {
        let unsupported = dir.join(format!("unknown-{required}.bsi"));
        fs::copy(&original, &unsupported).unwrap();
        let sql = Connection::open(&unsupported).unwrap();
        sql.execute(
            "INSERT INTO extensions(extension_name,extension_version,required,payload) VALUES('org.boardsi.synthetic.unknown',1,?,X'0102')",
            [required],
        )
        .unwrap();
        drop(sql);
        let before = digest(&unsupported);
        assert!(!edit(&unsupported, &rejected, &before, valid)
            .status
            .success());
        assert!(!rejected.exists());
        assert_eq!(digest(&unsupported), before);
    }
    fs::remove_dir_all(dir).unwrap();
}

#[test]
fn f037_required_gerber_drill_evidence_is_not_editable() {
    let nanos = SystemTime::now()
        .duration_since(UNIX_EPOCH)
        .unwrap()
        .as_nanos();
    let dir =
        std::env::temp_dir().join(format!("boardsi-f037-drill-{}-{nanos}", std::process::id()));
    fs::create_dir(&dir).unwrap();
    let gerber = dir.join("top.gbr");
    let drill = dir.join("drill.drl");
    let original = dir.join("original.bsi");
    let rejected = dir.join("rejected.bsi");
    fs::write(&gerber, "%FSLAX36Y36*%\n%MOMM*%\n%TF.FileFunction,Copper,L1,Top*%\n%ADD10C,0.600*%\n%LPD*%\nD10*\nX012345678Y002000000D03*\nM02*\n").unwrap();
    fs::write(
        &drill,
        "M48\nMETRIC\nT01C0.300\n%\nT01\nX12.345678Y2.000000\nM30\n",
    )
    .unwrap();
    let seed = Command::new(env!("CARGO_BIN_EXE_boardsi-native-file"))
        .arg("save-gerber-drill")
        .arg(&gerber)
        .arg(&drill)
        .arg(&original)
        .arg(digest(&gerber))
        .arg(digest(&drill))
        .env_remove("BOARDSI_ARTWORK_REQUEST")
        .output()
        .unwrap();
    assert!(
        seed.status.success(),
        "{}",
        String::from_utf8_lossy(&seed.stderr)
    );
    let sha = digest(&original);
    let loaded = load(&original).unwrap();
    let board = loaded.model();
    assert_eq!(board.stackup.layers.len(), 1);
    let layer = &board.stackup.layers[0];
    assert_eq!(layer.kind, LayerKind::Copper);
    let evidence = loaded.drill_evidence().unwrap().clone();
    let id = serde_json::json!({
        "source_index": board.sources.iter().position(|s| s.id == layer.meta.id.source),
        "kind":"Layer", "source_object":layer.meta.id.source_object, "part":layer.meta.id.part
    })
    .to_string();
    drop(loaded);
    fs::remove_file(&gerber).unwrap();
    fs::remove_file(&drill).unwrap();
    let output = edit(
        &original,
        &rejected,
        &sha,
        [&id, "0.125", "synthetic-datasheet", "A"],
    );
    assert!(!output.status.success());
    assert!(String::from_utf8_lossy(&output.stderr).contains("BSI_F037_NOT_DIELECTRIC"));
    assert!(!rejected.exists());
    assert_eq!(digest(&original), sha);
    let reopened = load(&original).unwrap();
    assert_eq!(reopened.drill_evidence(), Some(&evidence));
    drop(reopened);
    fs::remove_dir_all(dir).unwrap();
}

#[cfg(feature = "f004-qualification")]
#[test]
fn f037_staged_source_mutation_and_target_race_are_rejected() {
    use std::{process::Stdio, thread, time::Duration};
    let nanos = SystemTime::now()
        .duration_since(UNIX_EPOCH)
        .unwrap()
        .as_nanos();
    let dir =
        std::env::temp_dir().join(format!("boardsi-f037-race-{}-{nanos}", std::process::id()));
    fs::create_dir(&dir).unwrap();
    for mutate_source in [true, false] {
        let original = dir.join(format!("source-{mutate_source}.bsi"));
        let target = dir.join(format!("target-{mutate_source}.bsi"));
        let marker = dir.join(format!("pre-publish-{mutate_source}.marker"));
        let resume = marker.with_extension("resume");
        save(&original, &f036_fixture::fixture()).unwrap();
        let sha = digest(&original);
        let mut worker = Command::new(env!("CARGO_BIN_EXE_boardsi-native-file"))
            .arg("save-layer-thickness")
            .arg(&original)
            .arg(&target)
            .arg(&sha)
            .args([ID, "0.125", "synthetic-datasheet", "A"])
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
            panic!("F037 staged pre-publication marker was not reached");
        }
        if mutate_source {
            // Alter a valid independent source snapshot during the pause.
            let mut board = f036_fixture::fixture();
            board.stackup.layers[1].thickness_m = Property::Assumed {
                value: Rational::new(1, 10000).unwrap(),
                source: source(),
            };
            let replacement = dir.join("replacement.bsi");
            save(&replacement, &board).unwrap();
            fs::copy(&replacement, &original).unwrap();
        } else {
            // Competing publisher creates the target after stage validation.
            fs::write(&target, b"F037 competing publisher").unwrap();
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
            assert_eq!(fs::read(&target).unwrap(), b"F037 competing publisher");
            assert_eq!(digest(&original), sha);
        }
    }
    fs::remove_dir_all(dir).unwrap();
}
