//! F042: snapshot-bound signal edits, preserving source and existing destinations.
use super::{arg_path, arg_text, fail, file_sha256, native_error, receipt};
use boardsi_model::{BoardModel, ObjectId, SignalDefinition, SignalNets};
use boardsi_native::{load, save_new_with_drill_evidence_guarded, NativeError};
use serde_json::{json, Value};
use std::ffi::OsString;

fn resolve(board: &BoardModel, reference: &Value) -> Result<ObjectId, String> {
    let index = reference["index"]
        .as_u64()
        .and_then(|value| usize::try_from(value).ok())
        .ok_or_else(|| fail("BSI_F042_IDENTITY"))?;
    let net = board
        .nets
        .get(index)
        .ok_or_else(|| fail("BSI_F042_IDENTITY"))?;
    if *reference != super::f012_inspection::artwork_ref(board, "nets", index, &net.meta.id) {
        return Err(fail("BSI_F042_IDENTITY"));
    }
    Ok(net.meta.id.clone())
}

pub(super) fn run(args: &[OsString]) -> Result<Value, String> {
    let source = arg_path(args, 1)?;
    let target = arg_path(args, 2)?;
    let digest = arg_text(args, 3)?;
    let raw = arg_text(args, 4)?;
    if digest.len() != 64 || !digest.bytes().all(|b| b.is_ascii_hexdigit()) || raw.len() > 16_000 {
        return Err(fail("BSI_F042_REQUEST"));
    }
    let digest = digest.to_ascii_lowercase();
    let request: Value = serde_json::from_str(&raw).map_err(|_| fail("BSI_F042_REQUEST"))?;
    let fields = request
        .as_object()
        .ok_or_else(|| fail("BSI_F042_REQUEST"))?;
    let mode = request["operation"]
        .as_str()
        .ok_or_else(|| fail("BSI_F042_REQUEST"))?;
    let raw_id = request["definition_id"]
        .as_str()
        .ok_or_else(|| fail("BSI_F042_REQUEST"))?;
    let id: u64 = raw_id.parse().map_err(|_| fail("BSI_F042_ID"))?;
    if id == 0 || id.to_string() != raw_id {
        return Err(fail("BSI_F042_ID"));
    }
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
    let mut definitions = std::mem::take(&mut board.signal_definitions);
    match mode {
        "add" | "edit" => {
            let nets = match request["type"].as_str() {
                Some("Single") if fields.len() == 4 => {
                    SignalNets::Single(resolve(&board, &request["positive"])?)
                }
                Some("Differential") if fields.len() == 5 => SignalNets::Differential {
                    positive: resolve(&board, &request["positive"])?,
                    negative: resolve(&board, &request["negative"])?,
                },
                _ => return Err(fail("BSI_F042_REQUEST")),
            };
            let record = SignalDefinition { id, nets };
            if mode == "add" {
                definitions.insert(&board, record)
            } else {
                definitions.replace(&board, record)
            }
        }
        "remove" if fields.len() == 2 => definitions.remove(&board, id),
        "swap" if fields.len() == 2 => {
            let record = definitions
                .iter()
                .find(|record| record.id == id)
                .ok_or_else(|| fail("BSI_F042_ID"))?;
            let SignalNets::Differential { positive, negative } = &record.nets else {
                return Err(fail("BSI_F042_TYPE"));
            };
            let replacement = SignalDefinition {
                id,
                nets: SignalNets::Differential {
                    positive: negative.clone(),
                    negative: positive.clone(),
                },
            };
            definitions.replace(&board, replacement)
        }
        _ => return Err(fail("BSI_F042_REQUEST")),
    }
    .map_err(|_| fail("BSI_F042_DEFINITION"))?;
    board.signal_definitions = definitions;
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
    let mut result = receipt("save-signal-definition", &target, false)?;
    result["signal_operation"] = json!(mode);
    result["signal_definition_id"] = json!(raw_id);
    result["port_configuration"] = json!("NOT_CONFIGURED");
    Ok(result)
}
