//! Project F056 evidence from a single verified capture into the Worker protocol.
use super::{f050_snapshot, fail};
use boardsi_model::PortSignalRole;
use boardsi_native::{
    ConnectivityIssue, ConnectivityStatus, ElectricalConnectivityPreflight, SolverInputHandoff,
};
use serde_json::{json, Value};
use std::ffi::OsString;

fn diagnostic(issue: &ConnectivityIssue) -> Value {
    match issue {
        ConnectivityIssue::InvalidInput => json!({"code": "INVALID_INPUT"}),
        ConnectivityIssue::MissingSignal(role) => {
            let name = match role {
                PortSignalRole::Single => "SINGLE",
                PortSignalRole::Positive => "POSITIVE",
                PortSignalRole::Negative => "NEGATIVE",
            };
            json!({"code": "MISSING_SIGNAL", "role": name})
        }
        ConnectivityIssue::MissingReference(port) => {
            json!({"code": "MISSING_REFERENCE", "port": port})
        }
        ConnectivityIssue::DifferentReference(port) => {
            json!({"code": "DIFFERENT_REFERENCE", "port": port})
        }
    }
}

fn bounded(receipt: Value) -> Result<Value, String> {
    if receipt.to_string().len() >= 59_000 {
        return Err(fail("BSI_F057_OUTPUT_LIMIT"));
    }
    Ok(receipt)
}

pub(super) fn fields(receipt: &mut Value, report: &ElectricalConnectivityPreflight) {
    let status = match report.status() {
        ConnectivityStatus::Pass => "PASS",
        ConnectivityStatus::Blocked => "BLOCKED",
        ConnectivityStatus::Indeterminate => "INDETERMINATE",
    };
    receipt["connectivity_status"] = json!(status);
    receipt["issues"] = Value::Array(report.issues().iter().map(diagnostic).collect());
}

pub(super) fn run(args: &[OsString]) -> Result<Value, String> {
    let (verified, mut receipt) = f050_snapshot::capture(args)?;
    let input =
        SolverInputHandoff::from_verified(verified).map_err(|_| fail("BSI_F057_HANDOFF"))?;
    let report = ElectricalConnectivityPreflight::inspect(&input);
    receipt["action"] = json!("preflight-connectivity");
    fields(&mut receipt, &report);
    bounded(receipt)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn f057_output_boundary_and_invalid_input() {
        assert!(bounded(json!("x".repeat(58_997))).is_ok());
        let error = bounded(json!("x".repeat(58_998))).unwrap_err();
        assert!(error.contains("BSI_F057_OUTPUT_LIMIT"));
        assert_eq!(
            diagnostic(&ConnectivityIssue::InvalidInput),
            json!({"code": "INVALID_INPUT"})
        );
    }
}
