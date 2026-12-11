//! F041: real Worker edits, independent SQLite payload inspection and preservation.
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

const EXTENSION: &str = "org.boardsi.user.reference-net-assignment";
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
            "boardsi-f041-{}-{nonce}-{serial}",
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
    for (name, role) in [("a", NetRole::Ground), ("b", NetRole::Power)] {
        board.nets.push(Net {
            meta: ObjectMeta {
                id: ObjectId::new(&source, ObjectKind::Net, name, ""),
                provenance: GeometryProvenance {
                    source_object_type: "F041 synthetic net".into(),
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
fn edit(src: &Path, dst: &Path, digest: &str, reference: &Value, args: [&str; 3]) -> Output {
    worker()
        .arg("save-reference-net")
        .arg(src)
        .arg(dst)
        .arg(digest)
        .arg(reference.to_string())
        .args(args)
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
            .args([REQUEST, "reference-nets", "0", "128"])
            .output()
            .unwrap(),
    )
}
fn check(path: &Path, expected: &[(&str, &str)]) {
    let loaded = load(path).unwrap();
    let records: Vec<_> = loaded.model().reference_assignments.iter().collect();
    assert_eq!(records.len(), expected.len());
    for (record, (object, revision)) in records.iter().zip(expected) {
        assert_eq!(record.net_id.source_object.as_str(), *object);
        assert_eq!(record.revision.as_str(), *revision);
        assert_eq!(record.document, "synthetic");
    }
    let mut board = fixture();
    board.reference_assignments = loaded.model().reference_assignments.clone();
    assert!(canonical_semantics_equal(loaded.model(), &board));
    let rows = list(path);
    assert_eq!(rows["total"], expected.len());
    assert_eq!(rows["physical_si"], "NOT_RUN");
    for (row, (object, revision)) in rows["rows"].as_array().unwrap().iter().zip(expected) {
        assert_eq!(row["reference"]["id"]["source_object"], *object);
        assert_eq!(row["revision"], *revision);
        assert_eq!(row["physical_contact"], "NOT_VERIFIED");
    }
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
    assert_eq!(&bytes[..8], b"BREF0001");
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
fn sql_oracle(path: &Path, expected: &[(&str, &str)]) {
    let bytes = payload(path);
    assert_eq!(
        u32::from_le_bytes(bytes[8..12].try_into().unwrap()) as usize,
        expected.len()
    );
    let sql = Connection::open(path).unwrap();
    let mut data = &bytes[12..bytes.len() - 32];
    for (object, revision) in expected {
        let row = i64::from_le_bytes(data[..8].try_into().unwrap());
        data = &data[8..];
        let (source_object, role): (String, String) = sql
            .query_row(
                "SELECT o.source_object,n.role FROM objects o JOIN nets n ON n.object_id=o.id WHERE o.id=? AND o.kind='Net'",
                [row],
                |r| Ok((r.get(0)?, r.get(1)?)),
            )
            .unwrap();
        assert_eq!(source_object.as_str(), *object);
        assert_eq!(role, if *object == "a" { "Ground" } else { "Power" });
        let mut identity = field(&mut data);
        for expected in ["Synthetic", "", "1", "F036-test", "Net", *object, ""] {
            assert_eq!(field(&mut identity), expected.as_bytes());
        }
        assert_eq!(&identity[..4], &1u32.to_le_bytes());
        identity = &identity[4..];
        assert_eq!(field(&mut identity), b"synthetic/f036.asc");
        assert_eq!(&identity[..32], &[7; 32]);
        assert_eq!(&identity[32..], &0u32.to_le_bytes());
        assert_eq!(field(&mut data), b"synthetic");
        assert_eq!(field(&mut data), revision.as_bytes());
    }
    assert!(data.is_empty());
}

#[test]
fn f041_assign_remove_noop_source_free_and_independent_sql() {
    let dir = TempDir::new();
    let original = dir.path("original.bsi");
    let first = dir.path("first.bsi");
    let second = dir.path("second.bsi");
    let noop = dir.path("noop.bsi");
    let removed = dir.path("removed.bsi");
    let empty = dir.path("empty.bsi");
    save(&original, &fixture()).unwrap();
    let original_sha = sha(&original);
    check(&original, &[]);
    let a = reference(0, "a");
    let b = reference(1, "b");
    assert_eq!(
        receipt(edit(
            &original,
            &first,
            &original_sha,
            &a,
            ["assign", "synthetic", "A"]
        ))["reference_changed"],
        true
    );
    check(&first, &[("a", "A")]);
    sql_oracle(&first, &[("a", "A")]);
    assert_eq!(
        receipt(edit(
            &first,
            &second,
            &sha(&first),
            &b,
            ["assign", "synthetic", "B"]
        ))["reference_net_count"],
        2
    );
    check(&second, &[("a", "A"), ("b", "B")]);
    sql_oracle(&second, &[("a", "A"), ("b", "B")]);
    assert_eq!(
        receipt(edit(
            &second,
            &noop,
            &sha(&second),
            &a,
            ["assign", "synthetic", "C"]
        ))["reference_changed"],
        false
    );
    check(&noop, &[("a", "A"), ("b", "B")]);
    assert_eq!(
        receipt(edit(&noop, &removed, &sha(&noop), &a, ["remove", "", ""]))["reference_changed"],
        true
    );
    check(&removed, &[("b", "B")]);
    receipt(edit(
        &removed,
        &empty,
        &sha(&removed),
        &b,
        ["remove", "", ""],
    ));
    check(&empty, &[]);
    assert_eq!(sha(&original), original_sha);
    let sql = Connection::open(&empty).unwrap();
    let count: i64 = sql
        .query_row(
            "SELECT COUNT(*) FROM extensions WHERE extension_name=?",
            [EXTENSION],
            |r| r.get(0),
        )
        .unwrap();
    assert_eq!(count, 0);
}

#[test]
fn f041_fail_closed_and_preserve_other_save_paths() {
    let dir = TempDir::new();
    let original = dir.path("original.bsi");
    let assigned = dir.path("assigned.bsi");
    let rejected = dir.path("rejected.bsi");
    let stackup = dir.path("stackup.bsi");
    let broken = dir.path("broken.bsi");
    save(&original, &fixture()).unwrap();
    let original_sha = sha(&original);
    let a = reference(0, "a");
    for invalid in [reference(0, "b"), reference(999, "a"), json!({})] {
        assert!(!edit(
            &original,
            &rejected,
            &original_sha,
            &invalid,
            ["assign", "synthetic", "A"]
        )
        .status
        .success());
        assert!(!rejected.exists());
    }
    assert!(!edit(
        &original,
        &rejected,
        &"0".repeat(64),
        &a,
        ["assign", "synthetic", "A"]
    )
    .status
    .success());
    assert!(
        !edit(&original, &rejected, &original_sha, &a, ["assign", "", "A"])
            .status
            .success()
    );
    assert!(!edit(
        &original,
        &original,
        &original_sha,
        &a,
        ["assign", "synthetic", "A"]
    )
    .status
    .success());
    assert!(!rejected.exists());
    assert_eq!(sha(&original), original_sha);
    receipt(edit(
        &original,
        &assigned,
        &original_sha,
        &a,
        ["assign", "synthetic", "A"],
    ));
    let assigned_sha = sha(&assigned);
    assert!(!edit(
        &original,
        &assigned,
        &original_sha,
        &a,
        ["assign", "synthetic", "A"]
    )
    .status
    .success());
    assert!(save(&assigned, &fixture()).is_err());
    assert_eq!(sha(&assigned), assigned_sha);
    receipt(
        worker()
            .arg("save-layer-thickness")
            .arg(&assigned)
            .arg(&stackup)
            .arg(&assigned_sha)
            .args([
                r#"{"source_index":0,"kind":"Layer","source_object":"core","part":""}"#,
                "0.125",
                "synthetic",
                "A",
            ])
            .output()
            .unwrap(),
    );
    assert_eq!(
        load(&stackup).unwrap().model().reference_assignments,
        load(&assigned).unwrap().model().reference_assignments
    );
    sql_oracle(&stackup, &[("a", "A")]);
    // A forged valid checksum cannot turn an assignment into a different Net.
    fs::copy(&assigned, &broken).unwrap();
    let mut bytes = payload(&broken);
    let sql = Connection::open(&broken).unwrap();
    let wrong_row: i64 = sql
        .query_row(
            "SELECT id FROM objects WHERE kind='Net' AND source_object='b'",
            [],
            |r| r.get(0),
        )
        .unwrap();
    bytes[12..20].copy_from_slice(&wrong_row.to_le_bytes());
    let split = bytes.len() - 32;
    let digest = Sha256::digest(&bytes[..split]);
    bytes[split..].copy_from_slice(&digest);
    sql.execute(
        "UPDATE extensions SET payload=? WHERE extension_name=?",
        rusqlite::params![bytes, EXTENSION],
    )
    .unwrap();
    drop(sql);
    assert!(load(&broken).is_err());
    assert_eq!(sha(&assigned), assigned_sha);
}

fn signed(mut body: Vec<u8>) -> Vec<u8> {
    let digest = Sha256::digest(&body);
    body.extend_from_slice(&digest);
    body
}

#[test]
fn f041_reject_malformed_required_extension_without_publication() {
    let dir = TempDir::new();
    let original = dir.path("original.bsi");
    let first = dir.path("first.bsi");
    let second = dir.path("second.bsi");
    let broken = dir.path("broken.bsi");
    let rejected = dir.path("rejected.bsi");
    save(&original, &fixture()).unwrap();
    let a = reference(0, "a");
    let b = reference(1, "b");
    receipt(edit(
        &original,
        &first,
        &sha(&original),
        &a,
        ["assign", "synthetic", "A"],
    ));
    receipt(edit(
        &first,
        &second,
        &sha(&first),
        &b,
        ["assign", "synthetic", "B"],
    ));
    let original_sha = sha(&original);
    let second_sha = sha(&second);
    let bytes = payload(&second);
    let body = &bytes[..bytes.len() - 32];
    let mut cursor = &body[20..];
    let _ = field(&mut cursor);
    let document_offset = body.len() - cursor.len();
    let _ = field(&mut cursor);
    let _ = field(&mut cursor);
    let split = body.len() - cursor.len();
    let mut cases = Vec::new();
    let mut bad_checksum = bytes.clone();
    bad_checksum[0] ^= 1;
    cases.push(bad_checksum);
    for count in [0u32, 4097, u32::MAX] {
        let mut bad = body.to_vec();
        bad[8..12].copy_from_slice(&count.to_le_bytes());
        cases.push(signed(bad));
    }
    let mut bad_length = body.to_vec();
    bad_length[20..24].copy_from_slice(&u32::MAX.to_le_bytes());
    cases.push(signed(bad_length));
    cases.push(signed(body[..split - 1].to_vec()));
    let mut trailing = body.to_vec();
    trailing.push(0);
    cases.push(signed(trailing));
    let mut duplicate = body[..split].to_vec();
    duplicate.extend_from_slice(&body[12..split]);
    cases.push(signed(duplicate));
    let mut reversed = body[..12].to_vec();
    reversed.extend_from_slice(&body[split..]);
    reversed.extend_from_slice(&body[12..split]);
    cases.push(signed(reversed));
    let mut bad_provenance = body.to_vec();
    bad_provenance[document_offset + 4] = 0;
    cases.push(signed(bad_provenance));
    let mut invalid_utf8 = body.to_vec();
    invalid_utf8[document_offset + 4] = 0xff;
    cases.push(signed(invalid_utf8));
    cases.push(vec![0; 4 * 1024 * 1024 + 1]);
    for (index, candidate) in cases.into_iter().enumerate() {
        fs::copy(&second, &broken).unwrap();
        let sql = Connection::open(&broken).unwrap();
        sql.execute(
            "UPDATE extensions SET payload=? WHERE extension_name=?",
            rusqlite::params![candidate, EXTENSION],
        )
        .unwrap();
        drop(sql);
        assert!(load(&broken).is_err(), "malformed case {index}");
        let broken_sha = sha(&broken);
        assert!(
            !edit(&broken, &rejected, &broken_sha, &a, ["remove", "", ""])
                .status
                .success()
        );
        assert!(
            !edit(&broken, &original, &broken_sha, &a, ["remove", "", ""])
                .status
                .success()
        );
        assert!(!rejected.exists());
        assert_eq!(sha(&broken), broken_sha);
        assert_eq!(sha(&original), original_sha);
        assert_eq!(sha(&second), second_sha);
    }
    for (version, required) in [(2, 1), (1, 0)] {
        fs::copy(&second, &broken).unwrap();
        let sql = Connection::open(&broken).unwrap();
        sql.execute(
            "UPDATE extensions SET extension_version=?,required=? WHERE extension_name=?",
            rusqlite::params![version, required, EXTENSION],
        )
        .unwrap();
        drop(sql);
        assert!(load(&broken).is_err());
        assert!(
            !edit(&broken, &rejected, &sha(&broken), &a, ["remove", "", ""])
                .status
                .success()
        );
        assert!(!rejected.exists());
        assert_eq!(sha(&original), original_sha);
        assert_eq!(sha(&second), second_sha);
    }
}
