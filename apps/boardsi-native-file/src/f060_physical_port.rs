//! Read-only F059 diagnostics for the same selection as the capture receipt.
use super::{f050_snapshot, fail};
use boardsi_model::PortEndpoint;
use boardsi_native::{
    PhysicalPortIssue, PhysicalPortPreflight, PhysicalPortStatus, SolverInputHandoff,
};
use serde_json::{json, Value};
use std::ffi::OsString;

fn contact((port, reference): (u8, bool)) -> Value {
    let role = if reference { "REFERENCE" } else { "SIGNAL" };
    json!({"port": port, "role": role})
}

fn endpoint(end: PortEndpoint) -> &'static str {
    match end {
        PortEndpoint::Near => "NEAR",
        PortEndpoint::Far => "FAR",
    }
}

fn diagnostic(issue: &PhysicalPortIssue) -> Value {
    match *issue {
        PhysicalPortIssue::InvalidInput => json!({"code": "INVALID_INPUT"}),
        PhysicalPortIssue::CoincidentContacts { first, second } => json!({
            "code": "COINCIDENT_CONTACTS",
            "first": contact(first),
            "second": contact(second)
        }),
        PhysicalPortIssue::CrossLayer(port) => json!({"code": "CROSS_LAYER", "port": port}),
        PhysicalPortIssue::OffsetPlanes(end) => {
            json!({"code": "OFFSET_PLANES", "endpoint": endpoint(end)})
        }
        PhysicalPortIssue::UnresolvedPlane(end) => {
            json!({"code": "UNRESOLVED_PLANE", "endpoint": endpoint(end)})
        }
    }
}

fn bounded(receipt: Value) -> Result<Value, String> {
    if receipt.to_string().len() >= 59_000 {
        return Err(fail("BSI_F060_OUTPUT_LIMIT"));
    }
    Ok(receipt)
}

pub(super) fn fields(receipt: &mut Value, report: &PhysicalPortPreflight) {
    let status = match report.status() {
        PhysicalPortStatus::Pass => "PASS",
        PhysicalPortStatus::Blocked => "BLOCKED",
        PhysicalPortStatus::Indeterminate => "INDETERMINATE",
    };
    receipt["physical_port_status"] = json!(status);
    receipt["issues"] = Value::Array(report.issues().iter().map(diagnostic).collect());
}

pub(super) fn run(args: &[OsString]) -> Result<Value, String> {
    let (verified, mut receipt) = f050_snapshot::capture(args)?;
    let input =
        SolverInputHandoff::from_verified(verified).map_err(|_| fail("BSI_F060_HANDOFF"))?;
    let report = PhysicalPortPreflight::inspect(&input);
    receipt["action"] = json!("preflight-physical-port");
    fields(&mut receipt, &report);
    bounded(receipt)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn f060_limit_and_fallback_diagnostics() {
        assert!(bounded(json!("x".repeat(58_997))).is_ok());
        let error = bounded(json!("x".repeat(58_998))).unwrap_err();
        assert!(error.contains("BSI_F060_OUTPUT_LIMIT"));
        assert_eq!(
            diagnostic(&PhysicalPortIssue::InvalidInput),
            json!({"code": "INVALID_INPUT"})
        );
        let issue = PhysicalPortIssue::UnresolvedPlane(PortEndpoint::Far);
        assert_eq!(
            diagnostic(&issue),
            json!({"code": "UNRESOLVED_PLANE", "endpoint": "FAR"})
        );
    }
}
