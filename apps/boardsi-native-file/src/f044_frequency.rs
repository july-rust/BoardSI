//! F044 snapshot-bound Native fixed-frequency sweep configuration edits.
use super::{arg_path, arg_text, fail, file_sha256, native_error, receipt};
use boardsi_model::{
    FrequencySweepConfiguration, FrequencySweepMode, Rational,
    FREQUENCY_SWEEP_GRID_ALGORITHM_VERSION,
};
use boardsi_native::{load, save_new_with_drill_evidence_guarded, NativeError};
use serde_json::{json, Value};
use std::ffi::OsString;

fn positive_digits(raw: &str, code: &str) -> Result<i128, String> {
    if raw.is_empty() || !raw.bytes().all(|b| b.is_ascii_digit()) {
        return Err(fail(code));
    }
    raw.parse::<i128>().map_err(|_| fail(code))
}

fn frequency_hz(value: &str, unit: &str) -> Result<Rational, String> {
    if value.is_empty() || value.len() > 79 || value.starts_with('-') || value.starts_with('+') {
        return Err(fail("BSI_F044_FREQUENCY"));
    }
    let scale = match unit {
        "Hz" => 1_i64,
        "kHz" => 1_000_i64,
        "MHz" => 1_000_000_i64,
        "GHz" => 1_000_000_000_i64,
        _ => return Err(fail("BSI_F044_UNIT")),
    };
    let entered = if let Some((numerator, denominator)) = value.split_once('/') {
        if denominator.is_empty() || numerator.is_empty() {
            return Err(fail("BSI_F044_FREQUENCY"));
        }
        Rational::new(
            positive_digits(numerator, "BSI_F044_FREQUENCY")?,
            positive_digits(denominator, "BSI_F044_FREQUENCY")?,
        )
        .map_err(|_| fail("BSI_F044_FREQUENCY"))?
    } else {
        let (whole, fraction) = value.split_once('.').unwrap_or((value, ""));
        if whole.is_empty() || fraction.len() > 12 || !fraction.bytes().all(|b| b.is_ascii_digit())
        {
            return Err(fail("BSI_F044_FREQUENCY"));
        }
        let whole = positive_digits(whole, "BSI_F044_FREQUENCY")?;
        let denominator = 10_i128
            .checked_pow(fraction.len() as u32)
            .ok_or_else(|| fail("BSI_F044_FREQUENCY"))?;
        let fractional = if fraction.is_empty() {
            0
        } else {
            positive_digits(fraction, "BSI_F044_FREQUENCY")?
        };
        let numerator = whole
            .checked_mul(denominator)
            .and_then(|n| n.checked_add(fractional))
            .ok_or_else(|| fail("BSI_F044_FREQUENCY"))?;
        Rational::new(numerator, denominator).map_err(|_| fail("BSI_F044_FREQUENCY"))?
    };
    entered
        .checked_mul(Rational::integer(scale))
        .map_err(|_| fail("BSI_F044_FREQUENCY"))
}

fn profile_id(value: &Value) -> Result<u64, String> {
    let raw = value.as_str().ok_or_else(|| fail("BSI_F044_PROFILE_ID"))?;
    let parsed = raw
        .parse::<u64>()
        .map_err(|_| fail("BSI_F044_PROFILE_ID"))?;
    if parsed == 0 || parsed.to_string() != raw {
        return Err(fail("BSI_F044_PROFILE_ID"));
    }
    Ok(parsed)
}

fn parse_profile(request: &Value) -> Result<FrequencySweepConfiguration, String> {
    let object = request
        .as_object()
        .ok_or_else(|| fail("BSI_F044_REQUEST"))?;
    if object.len() != 10 {
        return Err(fail("BSI_F044_REQUEST"));
    }
    let mode = match request["mode"].as_str() {
        Some("Linear") => FrequencySweepMode::Linear,
        Some("Logarithmic") => FrequencySweepMode::Logarithmic,
        _ => return Err(fail("BSI_F044_MODE")),
    };
    let point_count = request["point_count"]
        .as_u64()
        .and_then(|n| u32::try_from(n).ok())
        .ok_or_else(|| fail("BSI_F044_POINT_COUNT"))?;
    let include_dc = request["include_dc"]
        .as_bool()
        .ok_or_else(|| fail("BSI_F044_DC"))?;
    let revision = request["revision"]
        .as_str()
        .ok_or_else(|| fail("BSI_F044_REVISION"))?
        .to_owned();
    let profile = FrequencySweepConfiguration {
        id: profile_id(&request["profile_id"])?,
        revision,
        mode,
        start_hz: frequency_hz(
            request["start_value"]
                .as_str()
                .ok_or_else(|| fail("BSI_F044_FREQUENCY"))?,
            request["start_unit"]
                .as_str()
                .ok_or_else(|| fail("BSI_F044_UNIT"))?,
        )?,
        stop_hz: frequency_hz(
            request["stop_value"]
                .as_str()
                .ok_or_else(|| fail("BSI_F044_FREQUENCY"))?,
            request["stop_unit"]
                .as_str()
                .ok_or_else(|| fail("BSI_F044_UNIT"))?,
        )?,
        point_count,
        include_dc,
        grid_algorithm_version: FREQUENCY_SWEEP_GRID_ALGORITHM_VERSION,
    };
    profile
        .validate()
        .map_err(|_| fail("BSI_F044_INVALID_PROFILE"))?;
    Ok(profile)
}

/// Read-only F045 materialization. Source identity and profile identity are
/// checked before and after work; no Native write or derived extension occurs.
pub(super) fn preview(args: &[OsString]) -> Result<Value, String> {
    let source = arg_path(args, 1)?;
    let digest = arg_text(args, 2)?;
    let expected_id = arg_text(args, 3)?;
    let expected_revision = arg_text(args, 4)?;
    if digest.len() != 64
        || !digest.bytes().all(|b| b.is_ascii_hexdigit())
        || expected_id.is_empty()
        || expected_revision.is_empty()
    {
        return Err(fail("BSI_F045_REQUEST"));
    }
    let digest = digest.to_ascii_lowercase();
    if file_sha256(&source)? != digest {
        return Err(fail("BSI_SOURCE_CHANGED"));
    }
    let loaded = load(&source).map_err(native_error)?;
    if file_sha256(&source)? != digest {
        return Err(fail("BSI_SOURCE_CHANGED"));
    }
    let profile = loaded
        .model()
        .frequency_sweep
        .as_ref()
        .ok_or_else(|| fail("BSI_F045_PROFILE_MISSING"))?;
    if profile.id.to_string() != expected_id || profile.revision != expected_revision {
        return Err(fail("BSI_F045_PROFILE_STALE"));
    }
    let grid = boardsi_model::materialize_frequency_grid(profile)
        .map_err(|_| fail("BSI_F045_GRID_INVALID"))?;
    let snapshot = boardsi_import::frequency_grid_snapshot::FrequencyGridSnapshot::capture(grid);
    if !snapshot.verify() {
        return Err(fail("BSI_F045_SNAPSHOT_INTEGRITY"));
    }
    if file_sha256(&source)? != digest {
        return Err(fail("BSI_SOURCE_CHANGED"));
    }
    let grid = snapshot.grid();
    let indexes = [
        0usize,
        grid.total_point_count() / 2,
        grid.total_point_count() - 1,
    ];
    let mut samples = Vec::new();
    for index in indexes {
        if samples
            .iter()
            .any(|row: &Value| row["index"].as_u64() == Some(index as u64))
        {
            continue;
        }
        let point = grid.points()[index];
        let canonical = match point {
            boardsi_model::FrequencyGridPoint::ExactHz(value) => {
                format!("{}/{} Hz", value.numerator(), value.denominator())
            }
            boardsi_model::FrequencyGridPoint::LogarithmicHzQ32(value) => format!("Q32.32:{value}"),
        };
        let hz = point.to_f64_hz().map_err(|_| fail("BSI_F045_PRECISION"))?;
        samples.push(json!({"index":index,"canonical":canonical,"frequency_hz":hz}));
    }
    Ok(json!({
        "protocol":"BSI_NATIVE_FILE_V1",
        "action":"preview-frequency-grid",
        "source_sha256":digest,
        "profile_id":grid.profile_id().to_string(),
        "profile_revision":grid.profile_revision(),
        "mode":format!("{:?}",grid.mode()),
        "configuration_version":grid.configuration_version(),
        "algorithm_version":grid.algorithm_version(),
        "rf_point_count":grid.rf_point_count(),
        "total_point_count":grid.total_point_count(),
        "includes_dc":grid.includes_dc(),
        "snapshot_schema_version":snapshot.schema_version(),
        "snapshot_sha256":snapshot.digest_hex(),
        "samples":samples,
        "grid_status":"GRID_MATERIALIZED_NOT_RUN",
        "solver_readiness":"NOT_RUN",
        "physical_si":"NOT_RUN"
    }))
}

pub(super) fn run(args: &[OsString]) -> Result<Value, String> {
    let source = arg_path(args, 1)?;
    let target = arg_path(args, 2)?;
    let digest = arg_text(args, 3)?;
    let raw = arg_text(args, 4)?;
    if digest.len() != 64 || !digest.bytes().all(|b| b.is_ascii_hexdigit()) || raw.len() > 32_000 {
        return Err(fail("BSI_F044_REQUEST"));
    }
    let digest = digest.to_ascii_lowercase();
    let request: Value = serde_json::from_str(&raw).map_err(|_| fail("BSI_F044_REQUEST"))?;
    let object = request
        .as_object()
        .ok_or_else(|| fail("BSI_F044_REQUEST"))?;
    let operation = request["operation"]
        .as_str()
        .ok_or_else(|| fail("BSI_F044_OPERATION"))?;
    let id = profile_id(&request["profile_id"])?;
    if file_sha256(&source)? != digest {
        return Err(fail("BSI_SOURCE_CHANGED"));
    }
    let loaded = load(&source).map_err(native_error)?;
    if file_sha256(&source)? != digest {
        return Err(fail("BSI_SOURCE_CHANGED"));
    }
    let (mut board, drill_evidence) = loaded
        .into_editable_with_drill_evidence()
        .map_err(native_error)?;
    let status = match operation {
        "clear" => {
            if object.len() != 2 {
                return Err(fail("BSI_F044_REQUEST"));
            }
            if board
                .frequency_sweep
                .as_ref()
                .is_some_and(|old| old.id != id)
            {
                return Err(fail("BSI_F044_PROFILE_ID_MISMATCH"));
            }
            board.frequency_sweep = None;
            "CLEARED"
        }
        "set" => {
            let profile = parse_profile(&request)?;
            if board
                .frequency_sweep
                .as_ref()
                .is_some_and(|old| old.id != id)
            {
                return Err(fail("BSI_F044_PROFILE_ID_MISMATCH"));
            }
            board.frequency_sweep = Some(profile);
            "CONFIGURED_NOT_RUN"
        }
        _ => return Err(fail("BSI_F044_OPERATION")),
    };
    let profile = board.frequency_sweep.as_ref();
    let count = if profile.is_some() { 1usize } else { 0usize };
    save_new_with_drill_evidence_guarded(&target, &board, drill_evidence.as_ref(), || {
        if file_sha256(&source).ok().as_deref() != Some(digest.as_str()) {
            return Err(NativeError::SourceChanged);
        }
        load(&source)?;
        if file_sha256(&source).ok().as_deref() != Some(digest.as_str()) {
            return Err(NativeError::SourceChanged);
        }
        Ok(())
    })
    .map_err(native_error)?;
    let mut result = receipt("save-frequency-sweep", &target, false)?;
    result["frequency_sweep_operation"] = json!(operation);
    result["frequency_sweep_profile_id"] = json!(id.to_string());
    result["frequency_sweep_status"] = json!(status);
    result["frequency_sweep_count"] = json!(count);
    if let Some(profile) = profile {
        result["frequency_sweep_mode"] = json!(format!("{:?}", profile.mode));
        result["frequency_sweep_point_count"] = json!(profile.point_count);
        result["frequency_sweep_include_dc"] = json!(profile.include_dc);
        result["frequency_sweep_algorithm_version"] = json!(profile.grid_algorithm_version);
    }
    result["physical_si"] = json!("NOT_RUN");
    Ok(result)
}

#[cfg(test)]
mod tests {
    use super::*;
    use boardsi_native::{load, save};
    use serde_json::json;
    use std::{
        fs,
        time::{SystemTime, UNIX_EPOCH},
    };

    fn directory() -> std::path::PathBuf {
        let nonce = SystemTime::now()
            .duration_since(UNIX_EPOCH)
            .unwrap()
            .as_nanos();
        let path =
            std::env::temp_dir().join(format!("boardsi-f044-{}-{nonce}", std::process::id()));
        fs::create_dir_all(&path).unwrap();
        path
    }
    fn request(
        mode: &str,
        start: &str,
        start_unit: &str,
        stop: &str,
        stop_unit: &str,
        points: u64,
        dc: bool,
    ) -> String {
        json!({
            "operation":"set","profile_id":"1","revision":"A","mode":mode,
            "start_value":start,"start_unit":start_unit,
            "stop_value":stop,"stop_unit":stop_unit,
            "point_count":points,"include_dc":dc
        })
        .to_string()
    }
    fn invoke(
        source: &std::path::Path,
        target: &std::path::Path,
        body: &str,
    ) -> Result<Value, String> {
        let digest = super::super::file_sha256(source)?;
        let args = vec![
            OsString::from("save-frequency-sweep"),
            source.as_os_str().to_owned(),
            target.as_os_str().to_owned(),
            OsString::from(digest),
            OsString::from(body),
        ];
        super::run(&args)
    }

    #[test]
    fn frequency_unit_conversion_is_exact_and_bounded() {
        assert_eq!(
            frequency_hz("1.25", "GHz").unwrap(),
            Rational::integer(1_250_000_000)
        );
        assert_eq!(
            frequency_hz("1/3", "MHz").unwrap(),
            Rational::new(1_000_000, 3).unwrap()
        );
        assert_eq!(frequency_hz("0", "Hz").unwrap(), Rational::integer(0));
        assert!(frequency_hz("-1", "GHz").is_err());
        assert!(frequency_hz("1", "THz").is_err());
        assert!(frequency_hz("1.1234567890123", "GHz").is_err());
    }

    #[test]
    fn linear_and_log_profiles_save_as_and_round_trip_without_losing_previous_extensions() {
        let dir = directory();
        let source = dir.join("source.bsi");
        let linear = dir.join("linear.bsi");
        let log = dir.join("log.bsi");
        let mut board = super::super::f043_fixture::fixture();
        let refs_before = board.reference_assignments.clone();
        let signals_before = board.signal_definitions.clone();
        let single_net = match &board
            .signal_definitions
            .iter()
            .find(|d| d.id == 2)
            .unwrap()
            .nets
        {
            boardsi_model::SignalNets::Single(net) => net.clone(),
            _ => panic!("F043 fixture single signal definition"),
        };
        let reference_net = board
            .reference_assignments
            .iter()
            .next()
            .unwrap()
            .net_id
            .clone();
        let contact = |name: &str| {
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
        let plane = boardsi_model::PortTerminalPlane {
            normal_x: 1,
            normal_y: 0,
        };
        let port = |number, endpoint, direction, signal_contact, reference_contact| {
            boardsi_model::PhysicalPort {
                number,
                endpoint,
                signal_role: boardsi_model::PortSignalRole::Single,
                direction,
                termination: boardsi_model::PortTermination::Matched,
                signal_net: single_net.clone(),
                reference_net: reference_net.clone(),
                signal_contact,
                reference_contact,
                zref_ohms: Rational::integer(50),
                terminal_plane: plane,
            }
        };
        let configuration = boardsi_model::PortConfiguration {
            id: 1,
            signal_definition_id: 2,
            kind: boardsi_model::PortConfigurationType::SingleEnded,
            ports: vec![
                port(
                    1,
                    boardsi_model::PortEndpoint::Near,
                    boardsi_model::PortDirection::Source,
                    contact("se-near"),
                    contact("gnd-near"),
                ),
                port(
                    2,
                    boardsi_model::PortEndpoint::Far,
                    boardsi_model::PortDirection::Load,
                    contact("se-far"),
                    contact("gnd-far"),
                ),
            ],
            document: "F043 preserved by F044".into(),
            revision: "A".into(),
            status: boardsi_model::PortConfigurationStatus::ConfiguredUnvalidated,
        };
        let ports_before =
            boardsi_model::PortConfigurations::from_records(&board, [configuration]).unwrap();
        board.port_configurations = ports_before.clone();
        save(&source, &board).unwrap();
        let source_digest = super::super::file_sha256(&source).unwrap();
        let linear_request = request("Linear", "0", "Hz", "30", "GHz", 31, true);
        let receipt = invoke(&source, &linear, &linear_request).unwrap();
        assert_eq!(receipt["frequency_sweep_status"], "CONFIGURED_NOT_RUN");

        // Independent SQLite and payload oracle: do not rely on the Native reader for these assertions.
        let sqlite = rusqlite::Connection::open(&linear).unwrap();
        let (version, required, payload): (i64, i64, Vec<u8>) = sqlite
            .query_row(
                "SELECT extension_version, required, payload FROM extensions WHERE extension_name=?1",
                ["org.boardsi.user.frequency-sweep"],
                |row| Ok((row.get(0)?, row.get(1)?, row.get(2)?)),
            )
            .unwrap();
        assert_eq!(version, 1);
        assert_eq!(required, 1);
        assert_eq!(&payload[..8], b"BFREQ001");
        assert_eq!(payload.len(), 125);
        assert_eq!(u64::from_le_bytes(payload[8..16].try_into().unwrap()), 1);
        assert_eq!(payload[16], 1); // Linear
        assert_eq!(payload[17], 1); // Include DC
        assert_eq!(u16::from_le_bytes(payload[18..20].try_into().unwrap()), 1);
        assert_eq!(u32::from_le_bytes(payload[20..24].try_into().unwrap()), 31);
        assert_eq!(u32::from_le_bytes(payload[24..28].try_into().unwrap()), 1);
        assert_eq!(&payload[28..29], b"A");
        assert_eq!(i128::from_le_bytes(payload[29..45].try_into().unwrap()), 0);
        assert_eq!(i128::from_le_bytes(payload[45..61].try_into().unwrap()), 1);
        assert_eq!(
            i128::from_le_bytes(payload[61..77].try_into().unwrap()),
            30_000_000_000
        );
        assert_eq!(i128::from_le_bytes(payload[77..93].try_into().unwrap()), 1);
        use sha2::{Digest, Sha256};
        let checksum = Sha256::digest(&payload[..payload.len() - 32]);
        assert_eq!(checksum.as_slice(), &payload[payload.len() - 32..]);
        drop(sqlite);

        let unsupported = dir.join("unsupported-required-version.bsi");
        fs::copy(&linear, &unsupported).unwrap();
        let sqlite = rusqlite::Connection::open(&unsupported).unwrap();
        sqlite
            .execute(
                "UPDATE extensions SET extension_version=2 WHERE extension_name=?1",
                ["org.boardsi.user.frequency-sweep"],
            )
            .unwrap();
        drop(sqlite);
        assert!(matches!(
            load(&unsupported),
            Err(NativeError::UnsupportedRequired)
        ));
        assert_eq!(receipt["frequency_sweep_count"], 1);
        let loaded = load(&linear).unwrap();
        let profile = loaded.model().frequency_sweep.as_ref().unwrap();
        assert_eq!(profile.start_hz, Rational::integer(0));
        assert_eq!(profile.stop_hz, Rational::integer(30_000_000_000));
        assert_eq!(profile.point_count, 31);
        assert!(profile.include_dc);
        assert_eq!(loaded.model().reference_assignments, refs_before);
        assert_eq!(loaded.model().signal_definitions, signals_before);
        assert_eq!(loaded.model().port_configurations, ports_before);
        assert_eq!(super::super::file_sha256(&source).unwrap(), source_digest);

        // F048: real persisted F043/F044 fixture; independently hash the exact
        // file and the model from the existing reader, not the new wrapper.
        use boardsi_import::board_model_digest::BoardModelDigest;
        use boardsi_import::frequency_grid_snapshot::FrequencyGridSnapshot;
        use boardsi_native::VerifiedRunConfigurationSnapshot;
        let grid = FrequencyGridSnapshot::capture(
            boardsi_model::materialize_frequency_grid(profile).unwrap(),
        );
        let bytes = fs::read(&linear).unwrap();
        let expected: [u8; 32] = Sha256::digest(&bytes).into();
        let verified = VerifiedRunConfigurationSnapshot::capture(&linear, 1, &grid).unwrap();
        assert!(verified.snapshot().verify());
        assert_eq!(verified.snapshot().native_document_sha256(), expected);
        assert_eq!(
            verified.snapshot().board_model_digest(),
            BoardModelDigest::capture(loaded.model()).digest()
        );
        assert!(boardsi_native::canonical_semantics_equal(
            verified.model(),
            loaded.model()
        ));
        assert_eq!(verified.is_read_only(), loaded.is_read_only());
        assert_eq!(
            verified.drill_evidence().is_some(),
            loaded.drill_evidence().is_some()
        );
        assert_eq!(
            BoardModelDigest::capture(verified.model()).digest(),
            verified.snapshot().board_model_digest()
        );
        let cloned_verified = verified.clone();
        assert!(std::ptr::eq(verified.model(), cloned_verified.model()));
        assert_eq!(
            verified,
            VerifiedRunConfigurationSnapshot::capture(&linear, 1, &grid).unwrap()
        );
        assert!(verified.verify_against(&linear).unwrap());
        assert!(VerifiedRunConfigurationSnapshot::capture(&linear, 999, &grid).is_err());
        assert!(VerifiedRunConfigurationSnapshot::capture(&unsupported, 1, &grid).is_err());
        assert!(VerifiedRunConfigurationSnapshot::capture(&source, 1, &grid).is_err());
        let changed = dir.join("f048-changed.bsi");
        let mut changed_model = load(&linear).unwrap().into_editable().unwrap();
        changed_model
            .traces
            .iter_mut()
            .find(|trace| trace.net.is_none())
            .unwrap()
            .width_m = Rational::new(1, 50_000).unwrap();
        save(&changed, &changed_model).unwrap();
        let changed_snapshot =
            VerifiedRunConfigurationSnapshot::capture(&changed, 1, &grid).unwrap();
        assert_ne!(
            verified.snapshot().native_document_sha256(),
            changed_snapshot.snapshot().native_document_sha256()
        );
        assert_ne!(
            verified.snapshot().board_model_digest(),
            changed_snapshot.snapshot().board_model_digest()
        );
        assert!(!verified.verify_against(&changed).unwrap());

        // F049: the verified wrapper retains the original decoded model even
        // after the Native path is replaced by a different valid document.
        let replaceable = dir.join("f049-replaceable.bsi");
        fs::copy(&linear, &replaceable).unwrap();
        let retained =
            VerifiedRunConfigurationSnapshot::capture(&replaceable, 1, &grid).unwrap();
        let retained_document_digest = retained.snapshot().native_document_sha256();
        let retained_model_digest = BoardModelDigest::capture(retained.model()).digest();
        assert_eq!(
            retained_model_digest,
            retained.snapshot().board_model_digest()
        );
        fs::copy(&changed, &replaceable).unwrap();
        assert!(!retained.verify_against(&replaceable).unwrap());
        assert_eq!(
            retained.snapshot().native_document_sha256(),
            retained_document_digest
        );
        assert_eq!(
            BoardModelDigest::capture(retained.model()).digest(),
            retained_model_digest
        );
        assert_ne!(
            BoardModelDigest::capture(load(&replaceable).unwrap().model()).digest(),
            retained_model_digest
        );

        let wrong_profile = {
            let mut p = profile.clone();
            p.revision = "different".into();
            p
        };
        let wrong_grid = FrequencyGridSnapshot::capture(
            boardsi_model::materialize_frequency_grid(&wrong_profile).unwrap(),
        );
        assert!(VerifiedRunConfigurationSnapshot::capture(&linear, 1, &wrong_grid).is_err());
        assert_eq!(fs::read(&linear).unwrap(), bytes);
        let log_request = request("Logarithmic", "1.25", "MHz", "30", "GHz", 61, true);
        invoke(&linear, &log, &log_request).unwrap();
        let reopened = load(&log).unwrap();
        let profile = reopened.model().frequency_sweep.as_ref().unwrap();
        assert_eq!(profile.mode, FrequencySweepMode::Logarithmic);
        assert_eq!(profile.start_hz, Rational::integer(1_250_000));
        assert_eq!(profile.stop_hz, Rational::integer(30_000_000_000));
        assert_eq!(profile.point_count, 61);
        assert!(profile.include_dc);
    }

    #[test]
    fn invalid_profile_stale_source_and_occupied_destination_fail_closed() {
        let dir = directory();
        let source = dir.join("source.bsi");
        let target = dir.join("target.bsi");
        save(&source, &super::super::f043_fixture::fixture()).unwrap();
        let digest = super::super::file_sha256(&source).unwrap();
        let invalid = request("Logarithmic", "0", "Hz", "30", "GHz", 31, true);
        assert!(invoke(&source, &target, &invalid).is_err());
        assert!(!target.exists());
        fs::write(&target, b"keep-existing").unwrap();
        let valid = request("Linear", "0", "Hz", "30", "GHz", 31, true);
        assert!(invoke(&source, &target, &valid).is_err());
        assert_eq!(fs::read(&target).unwrap(), b"keep-existing");
        fs::remove_file(&target).unwrap();
        let args = vec![
            OsString::from("save-frequency-sweep"),
            source.as_os_str().to_owned(),
            target.as_os_str().to_owned(),
            OsString::from("0".repeat(64)),
            OsString::from(valid),
        ];
        assert_eq!(super::run(&args).unwrap_err(), "BSI_SOURCE_CHANGED");
        assert!(!target.exists());
        assert_eq!(super::super::file_sha256(&source).unwrap(), digest);
    }

    #[test]
    fn preview_materializes_immutable_grid_without_modifying_native_source() {
        let dir = directory();
        let source = dir.join("preview.bsi");
        let mut board = super::super::f043_fixture::fixture();
        board.frequency_sweep = Some(FrequencySweepConfiguration {
            id: 7,
            revision: "preview-A".into(),
            mode: FrequencySweepMode::Logarithmic,
            start_hz: Rational::integer(1_000_000),
            stop_hz: Rational::integer(30_000_000_000),
            point_count: 61,
            include_dc: true,
            grid_algorithm_version: FREQUENCY_SWEEP_GRID_ALGORITHM_VERSION,
        });
        save(&source, &board).unwrap();
        let before = super::super::file_sha256(&source).unwrap();
        let args = vec![
            OsString::from("preview-frequency-grid"),
            source.as_os_str().to_owned(),
            OsString::from(before.clone()),
            OsString::from("7"),
            OsString::from("preview-A"),
        ];
        let receipt = super::preview(&args).unwrap();
        assert_eq!(receipt["action"], "preview-frequency-grid");
        assert_eq!(receipt["grid_status"], "GRID_MATERIALIZED_NOT_RUN");
        assert_eq!(receipt["solver_readiness"], "NOT_RUN");
        assert_eq!(receipt["physical_si"], "NOT_RUN");
        assert_eq!(receipt["rf_point_count"], 61);
        assert_eq!(receipt["total_point_count"], 62);
        assert_eq!(receipt["includes_dc"], true);
        assert_eq!(receipt["snapshot_schema_version"], 1);
        assert_eq!(receipt["snapshot_sha256"].as_str().unwrap().len(), 64);
        assert_eq!(receipt["samples"].as_array().unwrap().len(), 3);
        assert_eq!(super::super::file_sha256(&source).unwrap(), before);

        let stale = vec![
            OsString::from("preview-frequency-grid"),
            source.as_os_str().to_owned(),
            OsString::from(before),
            OsString::from("7"),
            OsString::from("preview-B"),
        ];
        assert_eq!(
            super::preview(&stale).unwrap_err(),
            "BSI_F045_PROFILE_STALE"
        );
        assert_eq!(
            super::super::file_sha256(&source).unwrap(),
            receipt["source_sha256"].as_str().unwrap()
        );
    }

    #[test]
    fn linear_preview_materializes_exact_rational_grid_and_preserves_source() {
        let dir = directory();
        let source = dir.join("linear-preview.bsi");
        let mut board = super::super::f043_fixture::fixture();
        board.frequency_sweep = Some(FrequencySweepConfiguration {
            id: 8,
            revision: "linear-preview-A".into(),
            mode: FrequencySweepMode::Linear,
            start_hz: Rational::integer(0),
            stop_hz: Rational::integer(10),
            point_count: 6,
            include_dc: true,
            grid_algorithm_version: FREQUENCY_SWEEP_GRID_ALGORITHM_VERSION,
        });
        save(&source, &board).unwrap();
        let before = super::super::file_sha256(&source).unwrap();
        let args = vec![
            OsString::from("preview-frequency-grid"),
            source.as_os_str().to_owned(),
            OsString::from(before.clone()),
            OsString::from("8"),
            OsString::from("linear-preview-A"),
        ];
        let receipt = super::preview(&args).unwrap();
        assert_eq!(receipt["mode"], "Linear");
        assert_eq!(receipt["rf_point_count"], 6);
        assert_eq!(receipt["total_point_count"], 6);
        assert_eq!(receipt["includes_dc"], true);
        assert_eq!(receipt["grid_status"], "GRID_MATERIALIZED_NOT_RUN");
        let samples = receipt["samples"].as_array().unwrap();
        assert_eq!(samples.len(), 3);
        assert_eq!(samples[0]["canonical"], "0/1 Hz");
        assert_eq!(samples[1]["canonical"], "6/1 Hz");
        assert_eq!(samples[2]["canonical"], "10/1 Hz");
        assert_eq!(super::super::file_sha256(&source).unwrap(), before);
    }

    #[test]
    fn clear_requires_matching_profile_identity_and_preserves_source() {
        let dir = directory();
        let source = dir.join("source.bsi");
        let set = dir.join("set.bsi");
        let cleared = dir.join("cleared.bsi");
        save(&source, &super::super::f043_fixture::fixture()).unwrap();
        invoke(
            &source,
            &set,
            &request("Linear", "0", "Hz", "10", "GHz", 11, true),
        )
        .unwrap();
        let digest = super::super::file_sha256(&set).unwrap();
        let bad = json!({"operation":"clear","profile_id":"2"}).to_string();
        assert!(invoke(&set, &cleared, &bad).is_err());
        assert!(!cleared.exists());
        let good = json!({"operation":"clear","profile_id":"1"}).to_string();
        let result = invoke(&set, &cleared, &good).unwrap();
        assert_eq!(result["frequency_sweep_status"], "CLEARED");
        assert!(load(&cleared).unwrap().model().frequency_sweep.is_none());
        assert_eq!(super::super::file_sha256(&set).unwrap(), digest);
    }
}
