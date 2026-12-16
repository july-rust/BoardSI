//! F050 real one-shot Worker CLI qualification.
use boardsi_import::frequency_grid_snapshot::FrequencyGridSnapshot;
use boardsi_model::materialize_frequency_grid;
use boardsi_native::{load, save, VerifiedRunConfigurationSnapshot};
use serde_json::Value;
use sha2::{Digest, Sha256};
use std::ffi::OsString;
use std::fs;
use std::path::{Path, PathBuf};
use std::process::Command;
use std::sync::atomic::{AtomicU64, Ordering};
use std::time::{SystemTime, UNIX_EPOCH};

#[allow(dead_code)]
#[path = "../src/f043_fixture.rs"]
mod f043_fixture;

#[path = "../src/f050_fixture.rs"]
mod f050_fixture;
use f050_fixture::{board, PORT, PROFILE};
static SEQUENCE: AtomicU64 = AtomicU64::new(0);

struct Directory(PathBuf);

impl Directory {
    fn new() -> Self {
        let nonce = SystemTime::now()
            .duration_since(UNIX_EPOCH)
            .unwrap()
            .as_nanos();
        let seq = SEQUENCE.fetch_add(1, Ordering::Relaxed);
        let path =
            std::env::temp_dir().join(format!("boardsi-f050-{}-{nonce}-{seq}", std::process::id()));
        fs::create_dir(&path).unwrap();
        Self(path)
    }
}

impl Drop for Directory {
    fn drop(&mut self) {
        let _ = fs::remove_dir_all(&self.0);
    }
}

fn hex(bytes: [u8; 32]) -> String {
    const HEX: &[u8; 16] = b"0123456789abcdef";
    let mut out = String::with_capacity(64);
    for byte in bytes {
        out.push(HEX[(byte >> 4) as usize] as char);
        out.push(HEX[(byte & 0x0f) as usize] as char);
    }
    out
}

fn file_sha256(source: &Path) -> std::io::Result<String> {
    Ok(format!("{:x}", Sha256::digest(fs::read(source)?)))
}

fn run(args: &[OsString]) -> Result<Value, String> {
    let output = Command::new(env!("CARGO_BIN_EXE_boardsi-native-file"))
        .args(args)
        .output()
        .unwrap();
    if !output.status.success() {
        assert!(output.stdout.is_empty());
        return Err(String::from_utf8_lossy(&output.stderr).trim().to_owned());
    }
    assert!(output.stderr.is_empty());
    assert!(output.stdout.len() < 65_536);
    Ok(serde_json::from_slice(&output.stdout).unwrap())
}

fn args(source: &Path, digest: &str) -> Vec<OsString> {
    vec![
        "capture-run-snapshot".into(),
        source.as_os_str().to_owned(),
        digest.into(),
        PORT.to_string().into(),
        PROFILE.to_string().into(),
        "A".into(),
    ]
}

#[test]
fn saved_snapshot_receipt_matches_direct_api() {
    let dir = Directory::new();
    for (differential, dc) in [(false, false), (false, true), (true, false), (true, true)] {
        let source = dir.0.join(format!("{differential}-{dc}.bsi"));
        save(&source, &board(differential, dc)).unwrap();
        let bytes = fs::read(&source).unwrap();
        let digest = file_sha256(&source).unwrap();
        let loaded = load(&source).unwrap();
        let profile = loaded.model().frequency_sweep.as_ref().unwrap();
        let grid = FrequencyGridSnapshot::capture(materialize_frequency_grid(profile).unwrap());
        let direct = VerifiedRunConfigurationSnapshot::capture(&source, PORT, &grid).unwrap();
        let saved = VerifiedRunConfigurationSnapshot::capture_saved(&source, PORT).unwrap();
        assert_eq!(direct, saved);
        assert!(boardsi_native::canonical_semantics_equal(
            saved.model(),
            loaded.model()
        ));
        let request = args(&source, &digest);
        let receipt = run(&request).unwrap();
        assert_eq!(receipt, run(&request).unwrap());
        assert_eq!(receipt["protocol"], "BSI_NATIVE_FILE_V1");
        assert_eq!(receipt["action"], "capture-run-snapshot");
        assert_eq!(receipt["native_document_sha256"], digest);
        assert_eq!(receipt["board_model_digest_schema_version"], 1);
        assert_eq!(receipt["run_configuration_snapshot_schema_version"], 2);
        assert_eq!(receipt["frequency_grid_snapshot_schema_version"], 1);
        assert_eq!(receipt["frequency_profile_revision"], "A");
        assert_eq!(
            receipt["board_model_sha256"],
            hex(direct.snapshot().board_model_digest())
        );
        assert_eq!(
            receipt["run_configuration_snapshot_sha256"],
            direct.snapshot().digest_hex()
        );
        assert_eq!(receipt["port_configuration_id"], PORT.to_string());
        assert_eq!(
            receipt["port_configuration_digest"],
            hex(direct.snapshot().port_configuration_digest())
        );
        assert_eq!(
            receipt["signal_definition_id"],
            direct.snapshot().signal_definition_id().to_string()
        );
        assert_eq!(
            receipt["signal_definition_digest"],
            hex(direct.snapshot().signal_definition_digest())
        );
        assert_eq!(receipt["frequency_profile_id"], PROFILE.to_string());
        assert_eq!(receipt["frequency_grid_snapshot_sha256"], grid.digest_hex());
        assert_eq!(
            receipt["frequency_grid_point_count"],
            grid.grid().total_point_count()
        );
        assert_eq!(receipt["include_dc"], dc);
        assert_eq!(receipt["native_read_only"], loaded.is_read_only());
        assert_eq!(
            receipt["drill_evidence_present"],
            loaded.drill_evidence().is_some()
        );
        assert_eq!(
            receipt["run_configuration_status"],
            "RUN_CONFIGURATION_SNAPSHOT_CAPTURED_NOT_RUN"
        );
        assert_eq!(receipt["solver_readiness"], "NOT_RUN");
        assert_eq!(receipt["physical_si"], "NOT_RUN");
        assert_eq!(receipt.as_object().unwrap().len(), 22);
        assert!(receipt
            .as_object()
            .unwrap()
            .values()
            .all(|v| !v.is_array() && !v.is_object()));
        assert!(receipt.to_string().len() < 60_000);
        assert_eq!(fs::read(&source).unwrap(), bytes);
    }
    assert_eq!(fs::read_dir(&dir.0).unwrap().count(), 4);
}

#[test]
fn stale_and_invalid_requests_fail_closed() {
    let dir = Directory::new();
    let source = dir.0.join("source.bsi");
    save(&source, &board(false, false)).unwrap();
    let digest = file_sha256(&source).unwrap();
    let bytes = fs::read(&source).unwrap();
    let request = args(&source, &digest);
    let wrong_sha = "0".repeat(64);
    for (index, replacement) in [
        (2, "bad"),
        (2, wrong_sha.as_str()),
        (3, "0"),
        (3, "999"),
        (3, "18446744073709551616"),
        (4, "999"),
        (5, "B"),
    ] {
        let mut invalid = request.clone();
        invalid[index] = replacement.into();
        assert!(run(&invalid).is_err());
    }
    assert!(run(&request[..5]).is_err());
    assert_eq!(fs::read(&source).unwrap(), bytes);
    let replacement = dir.0.join("replacement.bsi");
    save(&replacement, &board(false, true)).unwrap();
    fs::copy(&replacement, &source).unwrap();
    assert_eq!(run(&request).unwrap_err(), "BSI_SOURCE_CHANGED");
    let missing = dir.0.join("missing.bsi");
    let mut no_sweep = board(false, false);
    no_sweep.frequency_sweep = None;
    save(&missing, &no_sweep).unwrap();
    let digest = file_sha256(&missing).unwrap();
    assert!(run(&args(&missing, &digest)).is_err());
    let unsupported = dir.0.join("unsupported.bsi");
    fs::copy(&source, &unsupported).unwrap();
    let db = rusqlite::Connection::open(&unsupported).unwrap();
    db.execute(
        "UPDATE extensions SET extension_version=2 WHERE extension_name=?1",
        ["org.boardsi.user.frequency-sweep"],
    )
    .unwrap();
    drop(db);
    let digest = file_sha256(&unsupported).unwrap();
    assert!(run(&args(&unsupported, &digest)).is_err());
    assert_eq!(file_sha256(&unsupported).unwrap(), digest);
    let corrupt = dir.0.join("corrupt.bsi");
    fs::write(&corrupt, b"not SQLite").unwrap();
    let digest = file_sha256(&corrupt).unwrap();
    assert!(run(&args(&corrupt, &digest)).is_err());
    assert_eq!(fs::read(&corrupt).unwrap(), b"not SQLite");
}
