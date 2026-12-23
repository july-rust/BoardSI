//! Read-only preflight of exactly one F050 capture. No solver authorization.
use super::{f050_snapshot, fail};
use boardsi_import::material_contract::MaterialAuditError;
use boardsi_native::{
    LayerInputError, PhysicalCheckNotEvaluated, PreflightIssue, SolverInputHandoff,
    SolverInputPreflight,
};
use serde_json::{json, Value};
use std::ffi::OsString;

fn issue_code(issue: &PreflightIssue) -> &'static str {
    use PreflightIssue::*;
    match issue {
        MissingStackup => "MISSING_STACKUP",
        MissingCopper => "MISSING_COPPER",
        MissingDielectric => "MISSING_DIELECTRIC",
        FrequencyBoundary => "FREQUENCY_BOUNDARY",
    }
}

fn layer_code(error: LayerInputError) -> &'static str {
    use LayerInputError::*;
    match error {
        MissingDimensions => "MISSING_DIMENSIONS",
        InvalidDimensions => "INVALID_DIMENSIONS",
        MissingMaterial => "MISSING_MATERIAL",
        UnsupportedLayer => "UNSUPPORTED_LAYER",
        FrequencyBoundary => "FREQUENCY_BOUNDARY",
        Material(reason) => match reason {
            MaterialAuditError::MissingRequiredData => "MISSING_REQUIRED_DATA",
            MaterialAuditError::InvalidMaterial => "INVALID_MATERIAL",
            MaterialAuditError::OutsideValidBand => "OUTSIDE_VALID_BAND",
            MaterialAuditError::UnsupportedLossModel => "UNSUPPORTED_LOSS_MODEL",
        },
    }
}

pub(super) fn physical_code(check: &PhysicalCheckNotEvaluated) -> &'static str {
    use PhysicalCheckNotEvaluated::*;
    match check {
        ElectricalConnectivity => "ELECTRICAL_CONNECTIVITY",
        PhysicalPortValidity => "PHYSICAL_PORT_VALIDITY",
        ReferencePlaneContinuity => "REFERENCE_PLANE_CONTINUITY",
        ReturnPath => "RETURN_PATH",
        CoupledLineExtraction => "COUPLED_LINE_EXTRACTION",
        ViaAndThreeDimensionalModel => "VIA_AND_THREE_DIMENSIONAL_MODEL",
        RlgcExtraction => "RLGC_EXTRACTION",
        PhysicalSolverModelQualification => "PHYSICAL_SOLVER_MODEL_QUALIFICATION",
    }
}

pub(super) fn fields(receipt: &mut Value, report: &SolverInputPreflight) {
    receipt["preflight_status"] = json!(report.status().as_str());
    receipt["issues"] = json!(report.issues().iter().map(issue_code).collect::<Vec<_>>());
    receipt["physical_not_evaluated"] = json!(report
        .physical_not_evaluated()
        .iter()
        .map(physical_code)
        .collect::<Vec<_>>());
    receipt["layer_count"] = json!(report.layers().len());
    // A zero-based position in the snapshot's sorted stackup avoids emitting
    // variable-size source identifiers. Count all layers even beyond the cap.
    let mut diagnostics = Vec::new();
    let mut blocked = 0usize;
    for (index, layer) in report.layers().iter().enumerate() {
        if layer.dimensions.is_ok() && layer.material.is_ok() {
            continue;
        }
        blocked += 1;
        if diagnostics.len() < 128 {
            diagnostics.push(json!({
                "layer_index": index,
                "dimensions": layer.dimensions.err().map(layer_code),
                "material": layer.material.err().map(layer_code)
            }));
        }
    }
    let omitted = blocked - diagnostics.len();
    receipt["blocked_layer_count"] = json!(blocked);
    receipt["diagnostics_truncated"] = json!(omitted != 0);
    receipt["omitted_layer_count"] = json!(omitted);
    receipt["layer_diagnostics"] = Value::Array(diagnostics);
}

pub(super) fn run(args: &[OsString]) -> Result<Value, String> {
    let (verified, mut receipt) = f050_snapshot::capture(args)?;
    let input =
        SolverInputHandoff::from_verified(verified).map_err(|_| fail("BSI_F054_HANDOFF"))?;
    let report = SolverInputPreflight::inspect(&input);
    receipt["action"] = json!("preflight-solver-input");
    fields(&mut receipt, &report);
    if receipt.to_string().len() >= 59_000 {
        return Err(fail("BSI_F054_OUTPUT_LIMIT"));
    }
    Ok(receipt)
}
