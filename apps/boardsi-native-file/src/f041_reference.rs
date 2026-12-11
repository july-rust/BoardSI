//! F041: exact snapshot-bound reference assignment; never changes imported NetRole.
use super::{arg_path, arg_text, fail, file_sha256, native_error, receipt};
use boardsi_model::ReferenceAssignment;
use boardsi_native::{load, save_new_with_drill_evidence_guarded, NativeError};
use serde_json::{json, Value};
use std::ffi::OsString;

pub(super) fn run(args: &[OsString]) -> Result<Value, String> {
    let source = arg_path(args, 1)?;
    let target = arg_path(args, 2)?;
    let digest = arg_text(args, 3)?;
    let raw = arg_text(args, 4)?;
    let mode = arg_text(args, 5)?;
    let document = arg_text(args, 6)?;
    let revision = arg_text(args, 7)?;
    if digest.len() != 64
        || !digest.bytes().all(|b| b.is_ascii_hexdigit())
        || raw.len() > 16_000
        || !matches!(mode.as_str(), "assign" | "remove")
    {
        return Err(fail("BSI_F041_REQUEST"));
    }
    let digest = digest.to_ascii_lowercase();
    let reference: Value = serde_json::from_str(&raw).map_err(|_| fail("BSI_F041_IDENTITY"))?;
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
    let index = reference["index"]
        .as_u64()
        .and_then(|v| usize::try_from(v).ok())
        .ok_or_else(|| fail("BSI_F041_IDENTITY"))?;
    let net = board
        .nets
        .get(index)
        .ok_or_else(|| fail("BSI_F041_IDENTITY"))?;
    if reference != super::f012_inspection::artwork_ref(&board, "nets", index, &net.meta.id) {
        return Err(fail("BSI_F041_IDENTITY"));
    }
    let id = net.meta.id.clone();
    let mut assignments = std::mem::take(&mut board.reference_assignments);
    let changed = if mode == "assign" {
        assignments.assign(
            &board,
            ReferenceAssignment {
                net_id: id,
                document,
                revision,
            },
        )
    } else {
        if !document.is_empty() || !revision.is_empty() {
            return Err(fail("BSI_F041_REMOVE_ARGUMENTS"));
        }
        assignments.remove(&board, &id)
    }
    .map_err(|_| fail("BSI_F041_ASSIGNMENT"))?;
    board.reference_assignments = assignments;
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
    let mut result = receipt("save-reference-net", &target, false)?;
    result["reference_changed"] = json!(changed);
    result["reference_operation"] = json!(mode);
    // Native has no persisted solver results; a reference edit never authorizes
    // a solve or proves physical continuity. Consumers must inspect a new snapshot.
    result["reference_physical_validation"] = json!("NOT_RUN");
    Ok(result)
}
