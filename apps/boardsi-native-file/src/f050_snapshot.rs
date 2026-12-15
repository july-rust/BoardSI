//! F050: one-shot, read-only capture receipt, not a solver authorization.
use super::{arg_path, arg_text, fail, native_error};
use boardsi_native::{VerifiedRunConfigurationSnapshot, VerifiedRunSnapshotError};
use serde_json::{json, Value};
use std::ffi::OsString;

fn id(value: &str) -> Result<u64, String> {
    if value.is_empty() || !value.bytes().all(|b| b.is_ascii_digit()) {
        return Err(fail("BSI_F050_REQUEST"));
    }
    value
        .parse::<u64>()
        .ok()
        .filter(|id| *id != 0)
        .ok_or_else(|| fail("BSI_F050_REQUEST"))
}

fn hex(bytes: [u8; 32]) -> String {
    bytes.iter().map(|b| format!("{b:02x}")).collect()
}

pub(super) fn run(args: &[OsString]) -> Result<Value, String> {
    if args.len() != 6 {
        return Err(fail("BSI_FILE_USAGE"));
    }
    let source = arg_path(args, 1)?;
    let expected = arg_text(args, 2)?;
    let port = id(&arg_text(args, 3)?)?;
    let profile = id(&arg_text(args, 4)?)?;
    let revision = arg_text(args, 5)?;
    if expected.len() != 64 || !expected.bytes().all(|b| b.is_ascii_hexdigit()) {
        return Err(fail("BSI_SOURCE_SHA_INVALID"));
    }
    if revision.is_empty() {
        return Err(fail("BSI_F050_REQUEST"));
    }
    let verified = VerifiedRunConfigurationSnapshot::capture_saved(&source, port).map_err(
        |error| match error {
            VerifiedRunSnapshotError::Native(error) => native_error(error),
            VerifiedRunSnapshotError::Configuration(error) => {
                format!("BSI_F050_CONFIGURATION: {error:?}")
            }
        },
    )?;
    let snapshot = verified.snapshot();
    let actual = hex(snapshot.native_document_sha256());
    if !actual.eq_ignore_ascii_case(&expected) {
        return Err(fail("BSI_SOURCE_CHANGED"));
    }
    if snapshot.frequency_profile_id() != profile || snapshot.frequency_profile_revision() != revision
    {
        return Err(fail("BSI_F050_PROFILE_STALE"));
    }
    if !snapshot.verify() {
        return Err(fail("BSI_F050_SNAPSHOT_INTEGRITY"));
    }
    let grid = snapshot.frequency_grid_snapshot();
    let receipt = json!({
        "protocol": "BSI_NATIVE_FILE_V1",
        "action": "capture-run-snapshot",
        "native_document_sha256": actual,
        "board_model_digest_schema_version": snapshot.board_model_digest_schema_version(),
        "board_model_sha256": hex(snapshot.board_model_digest()),
        "run_configuration_snapshot_schema_version": snapshot.schema_version(),
        "run_configuration_snapshot_sha256": snapshot.digest_hex(),
        "port_configuration_id": snapshot.port_configuration_id().to_string(),
        "port_configuration_digest": hex(snapshot.port_configuration_digest()),
        "signal_definition_id": snapshot.signal_definition_id().to_string(),
        "signal_definition_digest": hex(snapshot.signal_definition_digest()),
        "frequency_profile_id": snapshot.frequency_profile_id().to_string(),
        "frequency_profile_revision": snapshot.frequency_profile_revision(),
        "frequency_grid_snapshot_schema_version": grid.schema_version(),
        "frequency_grid_snapshot_sha256": grid.digest_hex(),
        "frequency_grid_point_count": grid.grid().total_point_count(),
        "include_dc": grid.grid().includes_dc(),
        "native_read_only": verified.is_read_only(),
        "drill_evidence_present": verified.drill_evidence().is_some(),
        "run_configuration_status": snapshot.state().as_str(),
        "solver_readiness": snapshot.solver_readiness().as_str(),
        "physical_si": snapshot.physical_si().as_str()
    });
    // Leave headroom for the existing token envelope and newline.
    if receipt.to_string().len() >= 60_000 {
        return Err(fail("BSI_F050_OUTPUT_LIMIT"));
    }
    Ok(receipt)
}

#[cfg(test)]
mod tests {
    use super::*;
    use boardsi_import::frequency_grid_snapshot::FrequencyGridSnapshot;
    use boardsi_model::*;
    use boardsi_native::{load, save};
    use std::fs;
    use std::path::{Path, PathBuf};
    use std::sync::atomic::{AtomicU64, Ordering};
    use std::time::{SystemTime, UNIX_EPOCH};

    const PORT: u64 = 9_007_199_254_740_993;
    const PROFILE: u64 = 9_007_199_254_740_995;
    static SEQUENCE: AtomicU64 = AtomicU64::new(0);

    struct Directory(PathBuf);

    impl Directory {
        fn new() -> Self {
            let nonce = SystemTime::now()
                .duration_since(UNIX_EPOCH)
                .unwrap()
                .as_nanos();
            let seq = SEQUENCE.fetch_add(1, Ordering::Relaxed);
            let path = std::env::temp_dir().join(format!(
                "boardsi-f050-{}-{nonce}-{seq}",
                std::process::id()
            ));
            fs::create_dir(&path).unwrap();
            Self(path)
        }
    }

    impl Drop for Directory {
        fn drop(&mut self) {
            let _ = fs::remove_dir_all(&self.0);
        }
    }

    fn board(differential: bool, dc: bool) -> BoardModel {
        let mut board = super::super::f043_fixture::fixture();
        let net = |name: &str| {
            board
                .nets
                .iter()
                .find(|net| net.name == name)
                .unwrap()
                .meta
                .id
                .clone()
        };
        let node = |name: &str| {
            board
                .connectivity
                .nodes
                .iter()
                .find(|node| node.meta.id.source_object == name)
                .unwrap()
                .meta
                .id
                .clone()
        };
        let entries = if differential {
            vec![
                ("DATA_P", "p-near", "gnd-near", PortSignalRole::Positive, true),
                ("DATA_N", "n-near", "gnd-near", PortSignalRole::Negative, true),
                ("DATA_P", "p-far", "gnd-far", PortSignalRole::Positive, false),
                ("DATA_N", "n-far", "gnd-far", PortSignalRole::Negative, false),
            ]
        } else {
            vec![
                ("DATA_SE", "se-near", "gnd-near", PortSignalRole::Single, true),
                ("DATA_SE", "se-far", "gnd-far", PortSignalRole::Single, false),
            ]
        };
        let ports = entries
            .into_iter()
            .enumerate()
            .map(|(index, (signal, contact, reference, role, near))| PhysicalPort {
                number: (index + 1) as u8,
                endpoint: if near {
                    PortEndpoint::Near
                } else {
                    PortEndpoint::Far
                },
                signal_role: role,
                direction: if near {
                    PortDirection::Source
                } else {
                    PortDirection::Load
                },
                termination: PortTermination::Matched,
                signal_net: net(signal),
                reference_net: net("GND"),
                signal_contact: node(contact),
                reference_contact: node(reference),
                zref_ohms: Rational::integer(50),
                terminal_plane: PortTerminalPlane {
                    normal_x: 1,
                    normal_y: 0,
                },
            })
            .collect();
        let configuration = PortConfiguration {
            id: PORT,
            signal_definition_id: if differential { 1 } else { 2 },
            kind: if differential {
                PortConfigurationType::Differential
            } else {
                PortConfigurationType::SingleEnded
            },
            ports,
            document: "F050 fixture".into(),
            revision: "A".into(),
            status: PortConfigurationStatus::ConfiguredUnvalidated,
        };
        board.port_configurations =
            PortConfigurations::from_records(&board, [configuration]).unwrap();
        board.frequency_sweep = Some(FrequencySweepConfiguration {
            id: PROFILE,
            revision: "A".into(),
            mode: if differential {
                FrequencySweepMode::Logarithmic
            } else {
                FrequencySweepMode::Linear
            },
            start_hz: Rational::integer(1_000_000),
            stop_hz: Rational::integer(30_000_000_000),
            point_count: 31,
            include_dc: dc,
            grid_algorithm_version: FREQUENCY_SWEEP_GRID_ALGORITHM_VERSION,
        });
        board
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
            let digest = super::super::file_sha256(&source).unwrap();
            let loaded = load(&source).unwrap();
            let profile = loaded.model().frequency_sweep.as_ref().unwrap();
            let grid =
                FrequencyGridSnapshot::capture(materialize_frequency_grid(profile).unwrap());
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
            assert_eq!(receipt["native_document_sha256"], digest);
            assert_eq!(receipt["board_model_sha256"], hex(direct.snapshot().board_model_digest()));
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
            assert_eq!(receipt["frequency_grid_point_count"], grid.grid().total_point_count());
            assert_eq!(receipt["include_dc"], dc);
            assert_eq!(receipt["native_read_only"], loaded.is_read_only());
            assert_eq!(receipt["drill_evidence_present"], loaded.drill_evidence().is_some());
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
        let digest = super::super::file_sha256(&source).unwrap();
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
        let digest = super::super::file_sha256(&missing).unwrap();
        assert!(run(&args(&missing, &digest)).is_err());
        let corrupt = dir.0.join("corrupt.bsi");
        fs::write(&corrupt, b"not SQLite").unwrap();
        let digest = super::super::file_sha256(&corrupt).unwrap();
        assert!(run(&args(&corrupt, &digest)).is_err());
        assert_eq!(fs::read(&corrupt).unwrap(), b"not SQLite");
    }
}
