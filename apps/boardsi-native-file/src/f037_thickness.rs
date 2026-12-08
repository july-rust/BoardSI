//! F037: snapshot-bound dielectric thickness assumption; exact decimal millimetres.
use super::{arg_path, arg_text, fail, file_sha256, native_error, receipt};
use boardsi_model::{LayerKind, Property, PropertySource, Rational};
use boardsi_native::{load, save_new_with_drill_evidence_guarded, NativeError};
use serde_json::Value;
use std::ffi::OsString;

fn parse_mm(raw: &str) -> Result<Rational, String> {
    let invalid = || fail("BSI_F037_INVALID_THICKNESS");
    // At most 30 ASCII characters, with no locale, sign or exponent.
    if raw.is_empty() || raw.len() > 30 {
        return Err(invalid());
    }
    let (whole, fraction) = match raw.split_once('.') {
        Some((whole, fraction)) if !fraction.is_empty() => (whole, fraction),
        Some(_) => return Err(invalid()),
        None => (raw, ""),
    };
    if whole.is_empty()
        || !whole
            .bytes()
            .chain(fraction.bytes())
            .all(|b| b.is_ascii_digit())
    {
        return Err(invalid());
    }
    let mut numerator = 0i128;
    for digit in whole.bytes().chain(fraction.bytes()) {
        numerator = numerator
            .checked_mul(10)
            .and_then(|n| n.checked_add(i128::from(digit - b'0')))
            .ok_or_else(invalid)?;
    }
    if numerator == 0 {
        return Err(invalid());
    }
    let denominator = 10i128
        .checked_pow(fraction.len() as u32 + 3)
        .ok_or_else(invalid)?;
    Rational::new(numerator, denominator).map_err(|_| invalid())
}

pub(super) fn run(args: &[OsString]) -> Result<Value, String> {
    let source = arg_path(args, 1)?;
    let target = arg_path(args, 2)?;
    let digest = arg_text(args, 3)?;
    let identity = arg_text(args, 4)?;
    if digest.len() != 64 || !digest.bytes().all(|b| b.is_ascii_hexdigit()) {
        return Err(fail("BSI_F037_IDENTITY"));
    }
    if identity.len() > 8192 {
        return Err(fail("BSI_F037_IDENTITY"));
    }
    let digest = digest.to_ascii_lowercase();
    let id: Value = serde_json::from_str(&identity).map_err(|_| fail("BSI_F037_IDENTITY"))?;
    let thickness = parse_mm(&arg_text(args, 5)?)?;
    let document = arg_text(args, 6)?;
    let revision = arg_text(args, 7)?;
    if [&document, &revision]
        .iter()
        .any(|v| v.trim().is_empty() || v.len() > 512 || v.chars().any(char::is_control))
    {
        return Err(fail("BSI_F037_SOURCE_REQUIRED"));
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
        .stackup
        .layers
        .iter()
        .enumerate()
        .filter(|(_, layer)| super::f012_inspection::id(&board, &layer.meta.id) == id);
    let index = matches
        .next()
        .map(|(i, _)| i)
        .ok_or_else(|| fail("BSI_F037_IDENTITY"))?;
    if matches.next().is_some() {
        return Err(fail("BSI_F037_IDENTITY"));
    }
    let layer = &board.stackup.layers[index];
    if !matches!(layer.kind, LayerKind::Dielectric(_)) {
        return Err(fail("BSI_F037_NOT_DIELECTRIC"));
    }
    if matches!(&layer.thickness_m, Property::Confirmed { .. }) {
        return Err(fail("BSI_F037_CONFIRMED_PROPERTY"));
    }
    if board
        .stackup
        .layers
        .iter()
        .any(|other| other.order > layer.order && !matches!(&other.z_m, Property::Missing))
    {
        return Err(fail("BSI_F037_DOWNSTREAM_Z"));
    }
    board.stackup.layers[index].thickness_m = Property::Assumed {
        value: thickness,
        source: PropertySource {
            document,
            revision,
            method: "User-entered dielectric thickness assumption (F037)".into(),
            reference_frequency_hz: None,
            temperature_c: None,
        },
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
    receipt("save-layer-thickness", &target, false)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn f037_exact_decimal_mm() {
        for (raw, n, d) in [
            ("0.125", 1, 8000),
            ("0.1250", 1, 8000),
            ("0.000000001", 1, 1_000_000_000_000),
            ("1", 1, 1000),
            ("12.345", 2469, 200000),
        ] {
            assert_eq!(parse_mm(raw).unwrap(), Rational::new(n, d).unwrap());
        }
        for raw in [
            "",
            "0",
            "0.0",
            "-1",
            "+1",
            ".1",
            "1.",
            "1.2.3",
            "NaN",
            "inf",
            "1e-3",
            "1,2",
            " 1",
            "１２",
            "9999999999999999999999999999999",
        ] {
            assert!(parse_mm(raw).is_err(), "{raw}");
        }
    }
}
