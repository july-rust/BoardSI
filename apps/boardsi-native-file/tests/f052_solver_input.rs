//! F052 in-process handoff using the shared F050 persisted fixtures.
use boardsi_import::board_model_digest::BoardModelDigest;
use boardsi_model::{FrequencySweepMode, PortConfigurationType};
use boardsi_native::{load, save, SolverInputHandoff, VerifiedRunConfigurationSnapshot};
use sha2::{Digest, Sha256};
use std::fs;
use std::path::PathBuf;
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
            std::env::temp_dir().join(format!("boardsi-f052-{}-{nonce}-{seq}", std::process::id()));
        fs::create_dir(&path).unwrap();
        Self(path)
    }
}

impl Drop for Directory {
    fn drop(&mut self) {
        let _ = fs::remove_dir_all(&self.0);
    }
}

#[test]
fn f052_exact_identity_and_shared_immutable_lifetime() {
    let dir = Directory::new();
    for (differential, dc) in [(false, false), (false, true), (true, false), (true, true)] {
        let source = dir.0.join(format!("{differential}-{dc}.bsi"));
        let replacement = dir.0.join(format!("replacement-{differential}-{dc}.bsi"));
        save(&source, &board(differential, dc)).unwrap();
        let bytes = fs::read(&source).unwrap();
        let loaded = load(&source).unwrap();
        let verified = VerifiedRunConfigurationSnapshot::capture_saved(&source, PORT).unwrap();
        let expected = verified.snapshot().clone();
        let model_ptr = verified.model() as *const _;
        let points_ptr = expected.frequency_grid_snapshot().grid().points().as_ptr();
        let captured_points = verified
            .snapshot()
            .frequency_grid_snapshot()
            .grid()
            .points()
            .as_ptr();
        let handoff = SolverInputHandoff::from_verified(verified).unwrap();
        assert_eq!(handoff.model() as *const _, model_ptr);
        assert_eq!(
            handoff.frequency_grid_snapshot().grid().points().as_ptr(),
            captured_points
        );
        assert_eq!(handoff.snapshot(), &expected);
        assert_eq!(
            handoff.frequency_grid_snapshot().grid().points(),
            expected.frequency_grid_snapshot().grid().points()
        );
        assert_ne!(points_ptr, captured_points);
        let source_digest: [u8; 32] = Sha256::digest(&bytes).into();
        assert_eq!(handoff.snapshot().native_document_sha256(), source_digest);
        assert_eq!(
            handoff.snapshot().board_model_digest(),
            BoardModelDigest::capture(loaded.model()).digest()
        );
        assert!(boardsi_native::canonical_semantics_equal(
            handoff.model(),
            loaded.model()
        ));
        let port = handoff.port_configuration().unwrap();
        assert_eq!(port.id, PORT);
        assert_eq!(
            port.kind,
            if differential {
                PortConfigurationType::Differential
            } else {
                PortConfigurationType::SingleEnded
            }
        );
        assert_eq!(port.ports.len(), if differential { 4 } else { 2 });
        assert_eq!(
            handoff.signal_definition().unwrap().id,
            port.signal_definition_id
        );
        let grid = handoff.frequency_grid_snapshot().grid();
        assert_eq!(grid.profile_id(), PROFILE);
        assert_eq!(grid.profile_revision(), "A");
        assert_eq!(grid.includes_dc(), dc);
        assert_eq!(
            grid.mode(),
            if differential {
                FrequencySweepMode::Logarithmic
            } else {
                FrequencySweepMode::Linear
            }
        );
        assert!(!handoff.is_read_only());
        assert!(handoff.drill_evidence().is_none());
        assert_eq!(
            handoff.snapshot().state().as_str(),
            "RUN_CONFIGURATION_SNAPSHOT_CAPTURED_NOT_RUN"
        );
        assert_eq!(handoff.snapshot().solver_readiness().as_str(), "NOT_RUN");
        assert_eq!(handoff.snapshot().physical_si().as_str(), "NOT_RUN");
        assert_eq!(fs::read(&source).unwrap(), bytes);
        let shared = handoff.clone();
        assert!(std::ptr::eq(handoff.model(), shared.model()));
        assert!(std::ptr::eq(handoff.snapshot(), shared.snapshot()));
        drop(handoff);
        save(&replacement, &board(differential, !dc)).unwrap();
        fs::copy(&replacement, &source).unwrap();
        let newer = VerifiedRunConfigurationSnapshot::capture_saved(&source, PORT).unwrap();
        assert_ne!(newer.snapshot().digest(), expected.digest());
        fs::remove_file(&source).unwrap();
        assert_eq!(shared.snapshot(), &expected);
        assert_eq!(shared.model() as *const _, model_ptr);
        assert!(boardsi_native::canonical_semantics_equal(
            shared.model(),
            loaded.model()
        ));
        assert!(shared.snapshot().verify());
    }
}

#[test]
fn f052_read_only_and_invalid_capture_boundary() {
    let dir = Directory::new();
    let source = dir.0.join("read-only.bsi");
    save(&source, &board(false, false)).unwrap();
    let db = rusqlite::Connection::open(&source).unwrap();
    db.execute(
        "INSERT INTO extensions(extension_name,extension_version,required,payload) \
         VALUES('f052-unknown-optional',1,0,X'01')",
        [],
    )
    .unwrap();
    drop(db);
    let bytes = fs::read(&source).unwrap();
    let verified = VerifiedRunConfigurationSnapshot::capture_saved(&source, PORT).unwrap();
    let handoff = SolverInputHandoff::from_verified(verified).unwrap();
    assert!(handoff.is_read_only());
    assert!(handoff.drill_evidence().is_none());
    assert_eq!(handoff.snapshot().solver_readiness().as_str(), "NOT_RUN");
    assert!(VerifiedRunConfigurationSnapshot::capture_saved(&source, 0).is_err());
    assert_eq!(fs::read(&source).unwrap(), bytes);
    let missing = dir.0.join("missing.bsi");
    let mut without_sweep = board(false, false);
    without_sweep.frequency_sweep = None;
    save(&missing, &without_sweep).unwrap();
    assert!(VerifiedRunConfigurationSnapshot::capture_saved(&missing, PORT).is_err());
}
