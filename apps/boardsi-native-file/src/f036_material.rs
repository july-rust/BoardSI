//! F036: snapshot-bound dielectric assumptions; no geometry or source mutation.
use super::{arg_path, arg_text, fail, file_sha256, native_error, receipt};
use boardsi_model::{LayerKind, Property, PropertySource};
use boardsi_native::{load, save_new_with_drill_evidence_guarded, NativeError};
use serde_json::Value;
use std::ffi::OsString;

pub(super) fn run(args: &[OsString]) -> Result<Value, String> {
    let source = arg_path(args, 1)?;
    let target = arg_path(args, 2)?;
    let digest = arg_text(args, 3)?;
    let identity = arg_text(args, 4)?;
    if digest.len() != 64 || !digest.bytes().all(|b| b.is_ascii_hexdigit()) {
        return Err(fail("BSI_F036_IDENTITY"));
    }
    if identity.len() > 8192 {
        return Err(fail("BSI_F036_IDENTITY"));
    }
    let digest = digest.to_ascii_lowercase();
    let id: Value = serde_json::from_str(&identity).map_err(|_| fail("BSI_F036_IDENTITY"))?;
    let dk = arg_text(args, 5)?
        .parse::<f64>()
        .map_err(|_| fail("BSI_F036_DK"))?;
    let df = arg_text(args, 6)?
        .parse::<f64>()
        .map_err(|_| fail("BSI_F036_DF"))?;
    let document = arg_text(args, 7)?;
    let revision = arg_text(args, 8)?;
    if !dk.is_finite() || dk <= 0.0 || !df.is_finite() || df < 0.0 {
        return Err(fail("BSI_F036_INVALID_PROPERTY"));
    }
    if [&document, &revision]
        .iter()
        .any(|v| v.trim().is_empty() || v.len() > 512 || v.chars().any(char::is_control))
    {
        return Err(fail("BSI_F036_SOURCE_REQUIRED"));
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
    let mut matches = board
        .materials
        .iter()
        .enumerate()
        .filter(|(_, m)| super::f012_inspection::id(&board, &m.meta.id) == id);
    let index = matches
        .next()
        .map(|(i, _)| i)
        .ok_or_else(|| fail("BSI_F036_IDENTITY"))?;
    if matches.next().is_some() {
        return Err(fail("BSI_F036_IDENTITY"));
    }
    let material_id = &board.materials[index].meta.id;
    let mut layers = board
        .stackup
        .layers
        .iter()
        .filter(|l| l.material.as_ref() == Some(material_id));
    if !matches!(
        layers.next().map(|l| l.kind),
        Some(LayerKind::Dielectric(_))
    ) || layers.next().is_some()
    {
        return Err(fail("BSI_F036_NOT_SINGLE_DIELECTRIC"));
    }
    let m = &mut board.materials[index];
    if matches!(&m.dk, Property::Confirmed { .. }) || matches!(&m.df, Property::Confirmed { .. }) {
        return Err(fail("BSI_F036_CONFIRMED_PROPERTY"));
    }
    let provenance = PropertySource {
        document,
        revision,
        method: "User-entered dielectric assumption (F036)".into(),
        reference_frequency_hz: None,
        temperature_c: None,
    };
    m.dk = Property::Assumed {
        value: dk,
        source: provenance.clone(),
    };
    m.df = Property::Assumed {
        value: df,
        source: provenance,
    };
    // Writer performs full canonical/SQLite validation and independent staged
    // round-trip; retain the recognized required drill extension.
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
    receipt("save-material", &target, false)
}
