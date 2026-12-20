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
    const HEX: &[u8; 16] = b"0123456789abcdef";
    let mut out = String::with_capacity(64);
    for byte in bytes {
        out.push(HEX[(byte >> 4) as usize] as char);
        out.push(HEX[(byte & 0x0f) as usize] as char);
    }
    out
}

pub(super) fn run(args: &[OsString]) -> Result<Value, String> {
    capture(args).map(|(_, receipt)| receipt)
}

pub(super) fn capture(
    args: &[OsString],
) -> Result<(VerifiedRunConfigurationSnapshot, Value), String> {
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
    let verified = VerifiedRunConfigurationSnapshot::capture_saved(source, port).map_err(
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
    if snapshot.frequency_profile_id() != profile
        || snapshot.frequency_profile_revision() != revision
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
    Ok((verified, receipt))
}
