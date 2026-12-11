//! F042: real Worker edits, independent SQLite payload inspection and preservation.
#[path = "../src/f036_fixture.rs"]
mod f036_fixture;

use boardsi_model::{
    BoardModel, GeometryProvenance, Net, NetRole, ObjectId, ObjectKind, ObjectMeta,
};
use boardsi_native::{canonical_semantics_equal, load, save};
use rusqlite::Connection;
use serde_json::{json, Value};
use sha2::{Digest, Sha256};
use std::{
    fs,
    path::{Path, PathBuf},
    process::{Command, Output},
    sync::atomic::{AtomicU64, Ordering},
    time::{SystemTime, UNIX_EPOCH},
};

const EXTENSION: &str = "org.boardsi.user.signal-definition";
const REQUEST: &str = "0123456789abcdef0123456789abcdef";

struct TempDir(PathBuf);
impl TempDir {
    fn new() -> Self {
        let nonce = SystemTime::now()
            .duration_since(UNIX_EPOCH)
            .unwrap()
            .as_nanos();
        static NEXT: AtomicU64 = AtomicU64::new(0);
        let serial = NEXT.fetch_add(1, Ordering::Relaxed);
        let path = std::env::temp_dir().join(format!(
            "boardsi-f042-{}-{nonce}-{serial}",
            std::process::id()
        ));
        fs::create_dir(&path).unwrap();
        Self(path)
    }
    fn path(&self, name: &str) -> PathBuf {
        self.0.join(name)
    }
}
impl Drop for TempDir {
    fn drop(&mut self) {
        let _ = fs::remove_dir_all(&self.0);
    }
}

fn fixture() -> BoardModel {
    let mut board = f036_fixture::fixture();
    let source = board.sources[0].id.clone();
    for (name, role) in [
        ("a", NetRole::Ground),
        ("b", NetRole::Power),
        ("c", NetRole::Unknown),
    ] {
        board.nets.push(Net {
            meta: ObjectMeta {
                id: ObjectId::new(&source, ObjectKind::Net, name, ""),
                provenance: GeometryProvenance {
                    source_object_type: "F042 synthetic net".into(),
                    history: vec![],
                },
            },
            name: "DUPLICATE".into(),
            role,
        });
    }
    board.traces[0].net = Some(board.nets[0].meta.id.clone());
    board
}

fn sha(path: &Path) -> String {
    format!("{:x}", Sha256::digest(fs::read(path).unwrap()))
}
fn worker() -> Command {
    let mut cmd = Command::new(env!("CARGO_BIN_EXE_boardsi-native-file"));
    cmd.env_remove("BOARDSI_ARTWORK_REQUEST");
    cmd
}
fn edit(src: &Path, dst: &Path, digest: &str, request: &Value) -> Output {
    worker()
        .arg("save-signal-definition")
        .arg(src)
        .arg(dst)
        .arg(digest)
        .arg(request.to_string())
        .output()
        .unwrap()
}
fn receipt(output: Output) -> Value {
    assert!(
        output.status.success(),
        "stdout={} stderr={}",
        String::from_utf8_lossy(&output.stdout),
        String::from_utf8_lossy(&output.stderr)
    );
    serde_json::from_slice(&output.stdout).unwrap()
}
fn reference(index: usize, object: &str) -> Value {
    json!({"category":"nets","index":index,
           "id":{"source_index":0,"kind":"Net","source_object":object,"part":""}})
}
fn list(path: &Path) -> Value {
    receipt(
        worker()
            .arg("inspect")
            .arg(path)
            .arg(sha(path))
            .args([REQUEST, "signal-definitions", "0", "128"])
            .output()
            .unwrap(),
    )
}
fn payload(path: &Path) -> Vec<u8> {
    let sql = Connection::open(path).unwrap();
    let (version, required, bytes): (i64, i64, Vec<u8>) = sql
        .query_row(
            "SELECT extension_version,required,payload FROM extensions WHERE extension_name=?",
            [EXTENSION],
            |r| Ok((r.get(0)?, r.get(1)?, r.get(2)?)),
        )
        .unwrap();
    assert_eq!((version, required), (1, 1));
    assert_eq!(&bytes[..8], b"BSIGDEF1");
    let split = bytes.len() - 32;
    assert_eq!(&bytes[split..], Sha256::digest(&bytes[..split]).as_slice());
    bytes
}
fn field<'a>(data: &mut &'a [u8]) -> &'a [u8] {
    let len = u32::from_le_bytes(data[..4].try_into().unwrap()) as usize;
    let result = &data[4..4 + len];
    *data = &data[4 + len..];
    result
}
fn sql_oracle(path: &Path, expected: &[(u64, &[&str])]) {
    let bytes = payload(path);
    assert_eq!(
        u32::from_le_bytes(bytes[8..12].try_into().unwrap()) as usize,
        expected.len()
    );
    let sql = Connection::open(path).unwrap();
    let mut data = &bytes[12..bytes.len() - 32];
    for (id, nets) in expected {
        assert_eq!(u64::from_le_bytes(data[..8].try_into().unwrap()), *id);
        assert_eq!(usize::from(data[8]), nets.len());
        data = &data[9..];
        for object in *nets {
            let row = i64::from_le_bytes(data[..8].try_into().unwrap());
            data = &data[8..];
            let stored: String = sql
                .query_row(
                    "SELECT source_object FROM objects WHERE id=? AND kind='Net'",
                    [row],
                    |r| r.get(0),
                )
                .unwrap();
            assert_eq!(stored, *object);
            let mut identity = field(&mut data);
            for expected in ["Synthetic", "", "1", "F036-test", "Net", *object, ""] {
                assert_eq!(field(&mut identity), expected.as_bytes());
            }
            assert_eq!(&identity[..4], &1u32.to_le_bytes());
            identity = &identity[4..];
            assert_eq!(field(&mut identity), b"synthetic/f036.asc");
            assert_eq!(&identity[..32], &[7; 32]);
            assert_eq!(&identity[32..], &0u32.to_le_bytes());
        }
    }
    assert!(data.is_empty());
}
fn check(path: &Path, expected: &[(u64, &[&str])]) {
    let loaded = load(path).unwrap();
    let records: Vec<_> = loaded.model().signal_definitions.iter().collect();
    assert_eq!(records.len(), expected.len());
    for (record, (id, nets)) in records.iter().zip(expected) {
        assert_eq!(record.id, *id);
        let names: Vec<_> = record
            .nets
            .iter()
            .map(|net| net.source_object.as_str())
            .collect();
        assert_eq!(names.as_slice(), *nets);
    }
    let rows = list(path);
    assert_eq!(rows["total"], expected.len());
    for (row, (id, nets)) in rows["rows"].as_array().unwrap().iter().zip(expected) {
        assert_eq!(row["definition_id"], id.to_string());
        assert_eq!(row["physical_si"], "NOT_RUN");
        assert_eq!(row["port_configuration"], "NOT_CONFIGURED");
        for (net, name) in row["nets"].as_array().unwrap().iter().zip(*nets) {
            assert_eq!(net["reference"]["id"]["source_object"], *name);
        }
    }
    let mut board = fixture();
    board.signal_definitions = loaded.model().signal_definitions.clone();
    board.reference_assignments = loaded.model().reference_assignments.clone();
    assert!(canonical_semantics_equal(loaded.model(), &board));
    if expected.is_empty() {
        let sql = Connection::open(path).unwrap();
        let count: i64 = sql
            .query_row(
                "SELECT COUNT(*) FROM extensions WHERE extension_name=?",
                [EXTENSION],
                |r| r.get(0),
            )
            .unwrap();
        assert_eq!(count, 0);
    } else {
        sql_oracle(path, expected);
    }
}
fn single(operation: &str, id: &str, index: usize, object: &str) -> Value {
    json!({"operation":operation,"definition_id":id,"type":"Single",
           "positive":reference(index, object)})
}
fn pair(operation: &str, id: &str) -> Value {
    json!({"operation":operation,"definition_id":id,"type":"Differential",
           "positive":reference(1,"b"),"negative":reference(2,"c")})
}

#[test]
fn f042_worker_roundtrip_swap_remove_and_sql_oracle() {
    let dir = TempDir::new();
    let original = dir.path("original.bsi");
    save(&original, &fixture()).unwrap();
    let original_sha = sha(&original);
    check(&original, &[]);
    let first = dir.path("first.bsi");
    receipt(edit(
        &original,
        &first,
        &original_sha,
        &single("add", "1", 0, "a"),
    ));
    check(&first, &[(1, &["a"])]);
    let second = dir.path("second.bsi");
    receipt(edit(&first, &second, &sha(&first), &pair("add", "2")));
    check(&second, &[(1, &["a"]), (2, &["b", "c"])]);
    let third = dir.path("third.bsi");
    receipt(edit(
        &second,
        &third,
        &sha(&second),
        &json!({"operation":"swap","definition_id":"2"}),
    ));
    check(&third, &[(1, &["a"]), (2, &["c", "b"])]);
    let fourth = dir.path("fourth.bsi");
    receipt(edit(
        &third,
        &fourth,
        &sha(&third),
        &single("edit", "2", 1, "b"),
    ));
    check(&fourth, &[(1, &["a"]), (2, &["b"])]);
    let fifth = dir.path("fifth.bsi");
    receipt(edit(
        &fourth,
        &fifth,
        &sha(&fourth),
        &json!({"operation":"remove","definition_id":"1"}),
    ));
    let empty = dir.path("empty.bsi");
    receipt(edit(
        &fifth,
        &empty,
        &sha(&fifth),
        &json!({"operation":"remove","definition_id":"2"}),
    ));
    check(&empty, &[]);
    assert_eq!(sha(&original), original_sha);
}

#[test]
fn f042_fail_closed_reference_conflict_and_safe_save() {
    let dir = TempDir::new();
    let original = dir.path("original.bsi");
    let selected = dir.path("selected.bsi");
    let rejected = dir.path("rejected.bsi");
    save(&original, &fixture()).unwrap();
    let original_sha = sha(&original);
    receipt(edit(
        &original,
        &selected,
        &original_sha,
        &single("add", "1", 0, "a"),
    ));
    let selected_sha = sha(&selected);
    for request in [
        single("add", "2", 0, "a"),
        single("add", "2", 0, "b"),
        single("add", "0", 1, "b"),
        single("edit", "9", 1, "b"),
        json!({"operation":"add","definition_id":"2","type":"Differential","positive":reference(1,"b"),"negative":reference(1,"b")}),
        json!({"operation":"add","definition_id":"2","type":"Differential","positive":reference(1,"b")}),
    ] {
        assert!(!edit(&selected, &rejected, &selected_sha, &request)
            .status
            .success());
        assert!(!rejected.exists());
    }
    assert!(
        !edit(&selected, &rejected, &"0".repeat(64), &pair("add", "2"))
            .status
            .success()
    );
    assert!(
        !edit(&selected, &original, &selected_sha, &pair("add", "2"))
            .status
            .success()
    );
    assert!(
        !edit(&selected, &selected, &selected_sha, &pair("add", "2"))
            .status
            .success()
    );
    assert!(save(&selected, &fixture()).is_err());
    let output = worker()
        .arg("save-reference-net")
        .arg(&selected)
        .arg(&rejected)
        .arg(&selected_sha)
        .arg(reference(0, "a").to_string())
        .args(["assign", "synthetic", "A"])
        .output()
        .unwrap();
    assert!(!output.status.success());
    assert!(!rejected.exists());
    let assigned = dir.path("assigned.bsi");
    receipt(
        worker()
            .arg("save-reference-net")
            .arg(&selected)
            .arg(&assigned)
            .arg(&selected_sha)
            .arg(reference(1, "b").to_string())
            .args(["assign", "synthetic", "A"])
            .output()
            .unwrap(),
    );
    check(&assigned, &[(1, &["a"])]);
    assert!(
        !edit(&assigned, &rejected, &sha(&assigned), &pair("add", "2"))
            .status
            .success()
    );
    assert_eq!(sha(&selected), selected_sha);
    assert_eq!(sha(&original), original_sha);
}

#[test]
fn f042_corrupt_required_payload_is_rejected() {
    let dir = TempDir::new();
    let original = dir.path("original.bsi");
    let selected = dir.path("selected.bsi");
    let broken = dir.path("broken.bsi");
    let rejected = dir.path("rejected.bsi");
    save(&original, &fixture()).unwrap();
    receipt(edit(
        &original,
        &selected,
        &sha(&original),
        &pair("add", "1"),
    ));
    let original_sha = sha(&original);
    let selected_sha = sha(&selected);
    let bytes = payload(&selected);
    let split = bytes.len() - 32;
    let body = &bytes[..split];
    let signed = |mut data: Vec<u8>| {
        let digest = Sha256::digest(&data);
        data.extend_from_slice(&digest);
        data
    };
    let mut cases = Vec::new();
    let mut bad_checksum = bytes.clone();
    bad_checksum[12] ^= 0xff;
    cases.push(("checksum", bad_checksum));
    for (offset, label) in [(0, "magic"), (8, "count"), (20, "type"), (29, "length")] {
        let mut candidate = body.to_vec();
        candidate[offset] ^= 0xff;
        cases.push((label, signed(candidate)));
    }
    let mut zero_id = body.to_vec();
    zero_id[12..20].fill(0);
    cases.push(("zero ID", signed(zero_id)));
    cases.push(("truncated", signed(body[..body.len() - 1].to_vec())));
    let mut trailing = body.to_vec();
    trailing.push(0);
    cases.push(("trailing", signed(trailing)));
    let mut forged_row = body.to_vec();
    let sql = Connection::open(&selected).unwrap();
    let wrong_row: i64 = sql
        .query_row(
            "SELECT id FROM objects WHERE kind='Net' AND source_object='a'",
            [],
            |r| r.get(0),
        )
        .unwrap();
    drop(sql);
    forged_row[21..29].copy_from_slice(&wrong_row.to_le_bytes());
    cases.push(("row identity mismatch", signed(forged_row)));
    cases.push(("over budget", vec![0; 4 * 1024 * 1024 + 1]));
    for (label, candidate) in cases {
        fs::copy(&selected, &broken).unwrap();
        let sql = Connection::open(&broken).unwrap();
        sql.execute(
            "UPDATE extensions SET payload=? WHERE extension_name=?",
            rusqlite::params![candidate, EXTENSION],
        )
        .unwrap();
        drop(sql);
        assert!(load(&broken).is_err(), "{label}");
        let broken_sha = sha(&broken);
        let remove = json!({"operation":"remove","definition_id":"1"});
        assert!(!edit(&broken, &rejected, &broken_sha, &remove)
            .status
            .success());
        assert!(!rejected.exists(), "{label}");
        assert_eq!(sha(&broken), broken_sha);
        assert_eq!(sha(&selected), selected_sha);
        assert_eq!(sha(&original), original_sha);
    }
    for (version, required) in [(2, 1), (1, 0)] {
        fs::copy(&selected, &broken).unwrap();
        let sql = Connection::open(&broken).unwrap();
        sql.execute(
            "UPDATE extensions SET extension_version=?,required=? WHERE extension_name=?",
            rusqlite::params![version, required, EXTENSION],
        )
        .unwrap();
        drop(sql);
        assert!(load(&broken).is_err());
        let broken_sha = sha(&broken);
        let remove = json!({"operation":"remove","definition_id":"1"});
        assert!(!edit(&broken, &rejected, &broken_sha, &remove)
            .status
            .success());
        assert!(!rejected.exists());
        assert_eq!(sha(&broken), broken_sha);
    }
    // SHA-256 is corruption detection, not authentication: changing a valid
    // nonzero ID and recomputing the checksum creates another valid definition.
    let mut valid = body.to_vec();
    valid[12..20].copy_from_slice(&254u64.to_le_bytes());
    fs::copy(&selected, &broken).unwrap();
    let sql = Connection::open(&broken).unwrap();
    sql.execute(
        "UPDATE extensions SET payload=? WHERE extension_name=?",
        rusqlite::params![signed(valid), EXTENSION],
    )
    .unwrap();
    drop(sql);
    check(&broken, &[(254, &["b", "c"])]);
    assert_eq!(sha(&selected), selected_sha);
    assert_eq!(sha(&original), original_sha);
}
