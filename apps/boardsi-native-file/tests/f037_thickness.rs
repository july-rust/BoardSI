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
