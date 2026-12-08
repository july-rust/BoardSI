//! Real Worker / independent SQLite / complete canonical round-trip.
#[path = "../src/f036_fixture.rs"]
mod f036_fixture;

use boardsi_model::{Property, PropertySource};
use boardsi_native::{canonical_semantics_equal, load, save};
use rusqlite::Connection;
use sha2::{Digest, Sha256};
use std::{
    fs,
    path::Path,
    process::{Command, Output},
    time::{SystemTime, UNIX_EPOCH},
};

fn digest(path: &Path) -> String {
    format!("{:x}", Sha256::digest(fs::read(path).unwrap()))
}
const ID: &str = r#"{"source_index":0,"kind":"Material","source_object":"dielectric","part":""}"#;
fn edit(src: &Path, dst: &Path, sha: &str, values: [&str; 5]) -> Output {
    Command::new(env!("CARGO_BIN_EXE_boardsi-native-file"))
        .arg("save-material")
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
        method: "User-entered dielectric assumption (F036)".into(),
        reference_frequency_hz: None,
        temperature_c: None,
    }
}
fn check(path: &Path, dk: f64, df: f64) {
    let mut expected = f036_fixture::fixture();
    expected.materials[0].dk = Property::Assumed {
        value: dk,
        source: source(),
    };
    expected.materials[0].df = Property::Assumed {
        value: df,
        source: source(),
    };
    let loaded = load(path).unwrap();
    assert!(canonical_semantics_equal(loaded.model(), &expected));
    let sql = Connection::open(path).unwrap();
    for (key, value) in [("Dk", dk), ("Df", df)] {
        let row: (String, Vec<u8>, String, String) = sql
            .query_row(
                "SELECT status,value_blob,document,revision FROM material_properties WHERE property_key=?",
                [key],
                |r| Ok((r.get(0)?, r.get(1)?, r.get(2)?, r.get(3)?)),
            )
            .unwrap();
        assert_eq!(row.0, "Assumed");
        assert_eq!(row.1, value.to_le_bytes());
        assert_eq!(row.2, "synthetic-datasheet");
        assert_eq!(row.3, "A");
    }
}

#[test]
fn f036_worker_new_file_roundtrip_and_rejections() {
    let nanos = SystemTime::now()
        .duration_since(UNIX_EPOCH)
        .unwrap()
        .as_nanos();
    let dir = std::env::temp_dir().join(format!("boardsi-f036-{}-{nanos}", std::process::id()));
    fs::create_dir(&dir).unwrap();
    let original = dir.join("original.bsi");
    let edited = dir.join("edited.bsi");
    let revised = dir.join("revised.bsi");
    let rejected = dir.join("rejected.bsi");
    save(&original, &f036_fixture::fixture()).unwrap();
    let sha = digest(&original);
    let valid = [ID, "4.2", "0.015", "synthetic-datasheet", "A"];
    let output = edit(&original, &edited, &sha, valid);
    assert!(
        output.status.success(),
        "{}",
        String::from_utf8_lossy(&output.stderr)
    );
    check(&edited, 4.2, 0.015);
    let edited_sha = digest(&edited);
    let output = edit(
        &edited,
        &revised,
        &edited_sha,
        [ID, "3.7", "0.0", "synthetic-datasheet", "A"],
    );
    assert!(
        output.status.success(),
        "{}",
        String::from_utf8_lossy(&output.stderr)
    );
    check(&revised, 3.7, 0.0);
    assert_eq!(digest(&edited), edited_sha);
    for values in [
        [ID, "NaN", "0.015", "synthetic-datasheet", "A"],
        [ID, "inf", "0.015", "synthetic-datasheet", "A"],
        [ID, "0", "0.015", "synthetic-datasheet", "A"],
        [ID, "4.2", "-0.1", "synthetic-datasheet", "A"],
        [ID, "4.2", "0.015", "", "A"],
        [ID, "4.2", "0.015", "synthetic-datasheet", ""],
        ["{}", "4.2", "0.015", "synthetic-datasheet", "A"],
    ] {
        assert!(!edit(&original, &rejected, &sha, values).status.success());
        assert!(!rejected.exists());
    }
    assert!(!edit(&original, &rejected, &"0".repeat(64), valid)
        .status
        .success());
    assert!(!rejected.exists());
    assert!(!edit(&original, &original, &sha, valid).status.success());
    assert!(!edit(&original, &edited, &sha, valid).status.success());
    assert_eq!(digest(&edited), edited_sha);
    assert_eq!(digest(&original), sha);
    let mut board = f036_fixture::fixture();
    board.materials[0].dk = Property::Confirmed {
        value: 4.1,
        source: source(),
    };
    let confirmed = dir.join("confirmed.bsi");
    save(&confirmed, &board).unwrap();
    assert!(!edit(&confirmed, &rejected, &digest(&confirmed), valid)
        .status
        .success());
    let mut board = f036_fixture::fixture();
    let mut layer = board.stackup.layers[1].clone();
    layer.meta.id.source_object = "shared-core".into();
    layer.name = "Shared core".into();
    layer.order = 2;
    board.stackup.layers.push(layer);
    let shared = dir.join("shared.bsi");
    save(&shared, &board).unwrap();
    assert!(!edit(&shared, &rejected, &digest(&shared), valid)
        .status
        .success());
    let mut board = f036_fixture::fixture();
    board.stackup.layers[1].material = None;
    let orphan = dir.join("orphan.bsi");
    save(&orphan, &board).unwrap();
    assert!(!edit(&orphan, &rejected, &digest(&orphan), valid)
        .status
        .success());
    assert!(!rejected.exists());
    assert_eq!(digest(&original), sha);
    fs::remove_dir_all(dir).unwrap();
}
