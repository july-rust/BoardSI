//! F038: exact downstream Stackup upper-face Z reconstruction after dielectric thickness edits.
use super::{arg_path, arg_text, fail, file_sha256, native_error, receipt};
use boardsi_model::{BoardModel, LayerKind, Property, PropertySource, Rational};
use boardsi_native::{load, save_new_with_drill_evidence_guarded, NativeError};
use serde_json::{json, Value};
use std::{collections::BTreeSet, ffi::OsString};

fn parse_mm(raw: &str) -> Result<Rational, String> {
    let invalid = || fail("BSI_F038_INVALID_THICKNESS");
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

fn rational_json(value: Rational) -> Value {
    json!({
        "numerator": value.numerator().to_string(),
        "denominator": value.denominator().to_string()
    })
}

fn property_json(property: &Property<Rational>) -> Value {
    let state = match property {
        Property::Missing => "MISSING",
        Property::Assumed { .. } => "ASSUMED",
        Property::Confirmed { .. } => "CONFIRMED",
    };
    match property.value() {
        Some(value) => json!({"state": state, "value": rational_json(*value)}),
        None => json!({"state": state, "value": null}),
    }
}

fn checked_value(property: &Property<Rational>, code: &str) -> Result<Rational, String> {
    let value = property.value().copied().ok_or_else(|| fail(code))?;
    if !value.positive() {
        return Err(fail(code));
    }
    Ok(value)
}

// Reduce the denominators before computing a display-only summary. In
// particular, equal high-precision operands must subtract to exactly zero.
fn summary_add(left: Rational, right: Rational) -> Option<Rational> {
    let mut a = left.denominator();
    let mut b = right.denominator();
    while b != 0 {
        (a, b) = (b, a % b);
    }
    let left_scale = right.denominator() / a;
    let right_scale = left.denominator() / a;
    let n = left
        .numerator()
        .checked_mul(left_scale)?
        .checked_add(right.numerator().checked_mul(right_scale)?)?;
    let d = left.denominator().checked_mul(left_scale)?;
    Rational::new(n, d).ok()
}

fn apply_reflow(
    board: &mut BoardModel,
    selected_id: &Value,
    new_thickness: Rational,
    document: &str,
    revision: &str,
    copper: bool,
) -> Result<(Vec<Value>, Rational, Value), String> {
    if board.validate().has_errors() {
        return Err(fail("BSI_F038_SOURCE_INVALID"));
    }

    let mut orders = BTreeSet::new();
    for layer in &board.stackup.layers {
        if !orders.insert(layer.order) {
            return Err(fail("BSI_F038_DUPLICATE_ORDER"));
        }
    }

    let selected_indices: Vec<_> = board
        .stackup
        .layers
        .iter()
        .enumerate()
        .filter(|(_, layer)| super::f012_inspection::id(board, &layer.meta.id).eq(selected_id))
        .map(|(index, _)| index)
        .collect();
    if selected_indices.len() != 1 {
        return Err(fail("BSI_F038_IDENTITY"));
    }
    let selected_index = selected_indices[0];
    let selected = &board.stackup.layers[selected_index];
    if copper {
        if !matches!(selected.kind, LayerKind::Copper) {
            return Err(fail("BSI_F039_NOT_COPPER"));
        }
    } else if !matches!(selected.kind, LayerKind::Dielectric(_)) {
        return Err(fail("BSI_F038_NOT_DIELECTRIC"));
    }
    if matches!(&selected.thickness_m, Property::Confirmed { .. }) {
        return Err(fail("BSI_F038_CONFIRMED_THICKNESS"));
    }
    if !new_thickness.positive() {
        return Err(fail("BSI_F038_INVALID_THICKNESS"));
    }
    let selected_z = selected
        .z_m
        .value()
        .copied()
        .ok_or_else(|| fail("BSI_F038_SELECTED_Z_MISSING"))?;

    let mut ordered: Vec<usize> = (0..board.stackup.layers.len()).collect();
    ordered.sort_by_key(|index| board.stackup.layers[*index].order);
    let selected_position = ordered
        .iter()
        .position(|index| *index == selected_index)
        .ok_or_else(|| fail("BSI_F038_IDENTITY"))?;

    // Every upstream layer must already form a complete, exact contiguous prefix.
    for pair in ordered[..=selected_position].windows(2) {
        let upper = &board.stackup.layers[pair[0]];
        let lower = &board.stackup.layers[pair[1]];
        let upper_z = upper
            .z_m
            .value()
            .copied()
            .ok_or_else(|| fail("BSI_F038_UPSTREAM_Z_MISSING"))?;
        let upper_thickness = checked_value(&upper.thickness_m, "BSI_F038_UPSTREAM_THICKNESS")?;
        let lower_z = lower
            .z_m
            .value()
            .copied()
            .ok_or_else(|| fail("BSI_F038_UPSTREAM_Z_MISSING"))?;
        if upper_z
            .checked_add(upper_thickness)
            .map_err(|_| fail("BSI_F038_RATIONAL_OVERFLOW"))?
            != lower_z
        {
            return Err(fail("BSI_F038_UPSTREAM_DISCONTINUITY"));
        }
    }

    // A downstream Z can be reconstructed only when every layer thickness is known.
    for index in ordered.iter().skip(selected_position + 1) {
        checked_value(
            &board.stackup.layers[*index].thickness_m,
            "BSI_F038_DOWNSTREAM_THICKNESS",
        )?;
    }

    let summary = {
        let mut old_total = Some(Rational::integer(0));
        let mut total_state = "EXACT";
        for layer in &board.stackup.layers {
            match layer.thickness_m.value() {
                None => {
                    old_total = None;
                    total_state = "MISSING";
                    break;
                }
                Some(value) => {
                    old_total = old_total.and_then(|total| summary_add(total, *value));
                    if old_total.is_none() {
                        total_state = "UNAVAILABLE_OVERFLOW";
                    }
                }
            }
        }
        let (delta, delta_state) = match selected.thickness_m.value() {
            None => (None, "MISSING"),
            Some(value) if *value == new_thickness => (Some(Rational::integer(0)), "EXACT"),
            Some(value) => match value
                .checked_neg()
                .ok()
                .and_then(|negative| summary_add(new_thickness, negative))
            {
                Some(delta) => (Some(delta), "EXACT"),
                None => (None, "UNAVAILABLE_OVERFLOW"),
            },
        };
        // Preserve the existing copper fail-closed arithmetic contract. The
        // new dielectric display summary must not narrow F038 acceptance.
        if copper
            && (total_state == "UNAVAILABLE_OVERFLOW" || delta_state == "UNAVAILABLE_OVERFLOW")
        {
            return Err(fail("BSI_F038_RATIONAL_OVERFLOW"));
        }
        json!({
            "selected_id": selected_id,
            "selected_name": selected.name,
            "old_total_thickness": old_total.map(rational_json),
            "old_total_state": total_state,
            "thickness_delta": delta.map(rational_json),
            "thickness_delta_state": delta_state
        })
    };

    let thickness_source = PropertySource {
        document: document.to_owned(),
        revision: revision.to_owned(),
        method: if copper {
            "User-entered copper thickness assumption (F039)"
        } else {
            "User-entered dielectric thickness assumption (F038)"
        }
        .into(),
        reference_frequency_hz: None,
        temperature_c: None,
    };
    let derived_source = PropertySource {
        document: document.to_owned(),
        revision: revision.to_owned(),
        method: if copper {
            "Derived downstream upper-face Z by exact Rational F039 Stackup reflow"
        } else {
            "Derived downstream upper-face Z by exact Rational F038 Stackup reflow"
        }
        .into(),
        reference_frequency_hz: None,
        temperature_c: None,
    };

    let old_selected_thickness = property_json(&board.stackup.layers[selected_index].thickness_m);
    board.stackup.layers[selected_index].thickness_m = Property::Assumed {
        value: new_thickness,
        source: thickness_source,
    };

    let mut next_z = selected_z
        .checked_add(new_thickness)
        .map_err(|_| fail("BSI_F038_RATIONAL_OVERFLOW"))?;
    let mut downstream_actions = std::collections::BTreeMap::new();

    for index in ordered.iter().skip(selected_position + 1) {
        let layer = &mut board.stackup.layers[*index];
        let old_z = property_json(&layer.z_m);
        let confirmed_z = match &layer.z_m {
            Property::Confirmed { value, .. } => Some(*value),
            Property::Missing | Property::Assumed { .. } => None,
        };
        let action = if let Some(value) = confirmed_z {
            if value != next_z {
                return Err(fail("BSI_F038_CONFIRMED_Z_CONFLICT"));
            }
            "PRESERVED_CONFIRMED"
        } else {
            layer.z_m = Property::Assumed {
                value: next_z,
                source: derived_source.clone(),
            };
            "DERIVED_ASSUMED"
        };
        downstream_actions.insert(*index, (old_z, action.to_owned()));
        let layer_thickness = checked_value(&layer.thickness_m, "BSI_F038_DOWNSTREAM_THICKNESS")?;
        next_z = next_z
            .checked_add(layer_thickness)
            .map_err(|_| fail("BSI_F038_RATIONAL_OVERFLOW"))?;
    }

    let mut total_thickness = Rational::integer(0);
    let mut rows = Vec::with_capacity(ordered.len());
    for (position, index) in ordered.iter().enumerate() {
        let layer = &board.stackup.layers[*index];
        let old_z = match position.cmp(&selected_position) {
            std::cmp::Ordering::Less | std::cmp::Ordering::Equal => property_json(&layer.z_m),
            std::cmp::Ordering::Greater => downstream_actions
                .get(index)
                .map(|(old, _)| old.clone())
                .ok_or_else(|| fail("BSI_F038_INTERNAL"))?,
        };
        let new_z = property_json(&layer.z_m);
        let (old_thickness, action) = match position.cmp(&selected_position) {
            std::cmp::Ordering::Less => (
                property_json(&layer.thickness_m),
                "UNCHANGED_UPSTREAM".to_owned(),
            ),
            std::cmp::Ordering::Equal => (
                old_selected_thickness.clone(),
                "EDITED_THICKNESS".to_owned(),
            ),
            std::cmp::Ordering::Greater => {
                let action = downstream_actions
                    .get(index)
                    .map(|(_, action)| action.clone())
                    .ok_or_else(|| fail("BSI_F038_INTERNAL"))?;
                (property_json(&layer.thickness_m), action)
            }
        };
        let thickness = checked_value(&layer.thickness_m, "BSI_F038_THICKNESS_MISSING")?;
        total_thickness = total_thickness
            .checked_add(thickness)
            .map_err(|_| fail("BSI_F038_RATIONAL_OVERFLOW"))?;
        rows.push(json!({
            "name": layer.name,
            "order": layer.order,
            "kind": format!("{:?}", layer.kind),
            "old_z": old_z,
            "new_z": new_z,
            "old_thickness": old_thickness,
            "new_thickness": property_json(&layer.thickness_m),
            "action": action
        }));
    }

    if board.validate().has_errors() {
        return Err(fail("BSI_F038_RESULT_INVALID"));
    }
    Ok((rows, total_thickness, summary))
}

type ReflowResult = (
    BoardModel,
    Option<boardsi_native::GerberDrillEvidence>,
    Vec<Value>,
    Rational,
    Value,
);

fn load_and_reflow(
    source: &std::path::Path,
    digest: &str,
    identity: &Value,
    thickness: Rational,
    document: &str,
    revision: &str,
    copper: bool,
) -> Result<ReflowResult, String> {
    if file_sha256(source)? != digest {
        return Err(fail("BSI_SOURCE_CHANGED"));
    }
    let loaded = load(source).map_err(native_error)?;
    if file_sha256(source)? != digest {
        return Err(fail("BSI_SOURCE_CHANGED"));
    }
    let (mut board, drill_evidence) = loaded
        .into_editable_with_drill_evidence()
        .map_err(native_error)?;
    let (rows, total, summary) =
        apply_reflow(&mut board, identity, thickness, document, revision, copper)?;
    Ok((board, drill_evidence, rows, total, summary))
}

fn request(
    args: &[OsString],
    source_index: usize,
    digest_index: usize,
    identity_index: usize,
    thickness_index: usize,
    document_index: usize,
    revision_index: usize,
) -> Result<(std::path::PathBuf, String, Value, Rational, String, String), String> {
    let source = arg_path(args, source_index)?;
    let digest = arg_text(args, digest_index)?;
    if digest.len() != 64 || !digest.bytes().all(|b| b.is_ascii_hexdigit()) {
        return Err(fail("BSI_F038_IDENTITY"));
    }
    let digest = digest.to_ascii_lowercase();
    let identity_text = arg_text(args, identity_index)?;
    if identity_text.len() > 8192 {
        return Err(fail("BSI_F038_IDENTITY"));
    }
    let identity: Value =
        serde_json::from_str(&identity_text).map_err(|_| fail("BSI_F038_IDENTITY"))?;
    let thickness = parse_mm(&arg_text(args, thickness_index)?)?;
    let document = arg_text(args, document_index)?;
    let revision = arg_text(args, revision_index)?;
    if [&document, &revision].iter().any(|value| {
        value.trim().is_empty() || value.len() > 512 || value.chars().any(char::is_control)
    }) {
        return Err(fail("BSI_F038_SOURCE_REQUIRED"));
    }
    Ok((source, digest, identity, thickness, document, revision))
}

pub(super) fn preview(args: &[OsString], copper: bool) -> Result<Value, String> {
    if args.len() != 7 {
        return Err(fail("BSI_F038_USAGE"));
    }
    let (source, digest, identity, thickness, document, revision) =
        request(args, 1, 2, 3, 4, 5, 6)?;
    let (_board, _drill, rows, total, summary) = load_and_reflow(
        &source, &digest, &identity, thickness, &document, &revision, copper,
    )?;
    #[cfg(feature = "f0031-qualification")]
    if let Ok(raw_delay) = std::env::var("BOARDSI_F038_PREVIEW_DELAY_MS") {
        let delay = raw_delay
            .parse::<u64>()
            .map_err(|_| fail("BSI_F038_TEST_DELAY_INVALID"))?;
        if delay > 1000 {
            return Err(fail("BSI_F038_TEST_DELAY_INVALID"));
        }
        std::thread::sleep(std::time::Duration::from_millis(delay));
    }
    if file_sha256(&source)? != digest {
        return Err(fail("BSI_SOURCE_CHANGED"));
    }
    let mut result = json!({
        "schema": if copper {
            "BSI_F039_COPPER_REFLOW_PREVIEW_V1"
        } else {
            "BSI_F038_STACKUP_REFLOW_PREVIEW_V1"
        },
        "source_sha256": digest,
        "layers": rows,
        "total_thickness": rational_json(total)
    });
    if copper {
        result["copper_edit"] = summary;
    } else {
        result["dielectric_edit"] = summary;
    }
    Ok(result)
}

pub(super) fn run(args: &[OsString], copper: bool) -> Result<Value, String> {
    if args.len() != 8 {
        return Err(fail("BSI_F038_USAGE"));
    }
    let target = arg_path(args, 2)?;
    let (source, digest, identity, thickness, document, revision) =
        request(args, 1, 3, 4, 5, 6, 7)?;
    let (board, drill_evidence, rows, total, summary) = load_and_reflow(
        &source, &digest, &identity, thickness, &document, &revision, copper,
    )?;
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
    let action = if copper {
        "save-copper-thickness-reflow"
    } else {
        "save-layer-thickness-reflow"
    };
    let mut response = receipt(action, &target, false)?;
    response["stackup_reflow"] = json!({
        "layers": rows,
        "total_thickness": rational_json(total)
    });
    if copper {
        response["copper_edit"] = summary;
    } else {
        response["dielectric_edit"] = summary;
    }
    Ok(response)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn f040_decimal_boundary_and_reflow_overflow() {
        let boundary = format!("0.{}1", "0".repeat(27));
        assert_eq!(boundary.len(), 30);
        assert!(parse_mm(&boundary).is_ok());
        assert!(parse_mm(&(boundary + "0")).is_err());
        let mut board = crate::f039_fixture::fixture();
        let id = crate::f012_inspection::id(&board, &board.stackup.layers[2].meta.id);
        let error = apply_reflow(
            &mut board,
            &id,
            Rational::new(i128::MAX, 1).unwrap(),
            "F040",
            "A",
            true,
        )
        .unwrap_err();
        assert!(error.contains("BSI_F038_RATIONAL_OVERFLOW"));
        let mut board = crate::f039_fixture::fixture();
        board.stackup.layers[1].z_m = Property::Assumed {
            value: Rational::new(36, 1_000_000).unwrap(),
            source: board.stackup.layers[2].z_m.source().unwrap().clone(),
        };
        let error = apply_reflow(
            &mut board,
            &id,
            Rational::new(35, 1_000_000).unwrap(),
            "F040",
            "A",
            true,
        )
        .unwrap_err();
        assert!(error.contains("BSI_F038_SOURCE_INVALID"));
        let mut board = crate::f039_fixture::fixture();
        board.stackup.layers[1].z_m = Property::Missing;
        let error = apply_reflow(
            &mut board,
            &id,
            Rational::new(35, 1_000_000).unwrap(),
            "F040",
            "A",
            true,
        )
        .unwrap_err();
        assert!(error.contains("BSI_F038_UPSTREAM_Z_MISSING"));
    }

    #[test]
    fn f067_dielectric_overflow_is_rejected() {
        let mut board = crate::f039_fixture::fixture();
        let id = crate::f012_inspection::id(&board, &board.stackup.layers[1].meta.id);
        let error = apply_reflow(
            &mut board,
            &id,
            Rational::new(i128::MAX, 1).unwrap(),
            "F067",
            "A",
            false,
        )
        .unwrap_err();
        assert_eq!(error, "BSI_F038_RATIONAL_OVERFLOW");
    }

    #[test]
    fn f038_exact_decimal_mm() {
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
            "", "0", "0.0", "-1", "+1", ".1", "1.", "1.2.3", "NaN", "inf", "1e-3", "1,2", " 1",
            "１２",
        ] {
            assert!(parse_mm(raw).is_err(), "{raw}");
        }
    }
}
