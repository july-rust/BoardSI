//! F064 reports the scoped assessment without changing the snapshot state.
use super::{f050_snapshot, f054_preflight, f057_connectivity, f060_physical_port, fail};
use boardsi_native::{SolverInputHandoff, SolverReadinessAssessment, SolverReadinessStatus};
use serde_json::{json, Value};
use std::ffi::OsString;

fn bounded(receipt: Value) -> Result<Value, String> {
    if receipt.to_string().len() >= 59_000 {
        return Err(fail("BSI_F064_OUTPUT_LIMIT"));
    }
    Ok(receipt)
}

pub(super) fn run(args: &[OsString]) -> Result<Value, String> {
    let (verified, mut receipt) = f050_snapshot::capture(args)?;
    let input =
        SolverInputHandoff::from_verified(verified).map_err(|_| fail("BSI_F064_HANDOFF"))?;
    let report = SolverReadinessAssessment::inspect(&input);
    let status = match report.status() {
        SolverReadinessStatus::PreflightsPassed => "PREFLIGHTS_PASSED",
        SolverReadinessStatus::Indeterminate => "INDETERMINATE",
        SolverReadinessStatus::Blocked => "BLOCKED",
    };
    receipt["action"] = json!("assess-solver-readiness");
    receipt["assessment_status"] = json!(status);
    receipt["physical_not_evaluated"] = Value::Array(
        report
            .physical_not_evaluated()
            .map(|check| json!(f054_preflight::physical_code(&check)))
            .collect(),
    );
    f054_preflight::fields(&mut receipt["input"], report.input());
    f057_connectivity::fields(&mut receipt["connectivity"], report.connectivity());
    f060_physical_port::fields(&mut receipt["physical_ports"], report.physical_ports());
    bounded(receipt)
}

#[test]
fn f064_output_limit() {
    assert!(bounded(json!("x".repeat(58_997))).is_ok());
    let error = bounded(json!("x".repeat(58_998))).unwrap_err();
    assert!(error.contains("BSI_F064_OUTPUT_LIMIT"));
}
