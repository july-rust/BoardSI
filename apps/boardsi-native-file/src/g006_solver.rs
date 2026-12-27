//! One read-only lossless coupon solve per child process. The parent can
//! terminate the child and must discard output unless it exits successfully.
use super::{arg_text, f050_snapshot, fail};
use boardsi_native::{
    microstrip,
    stripline::{self, Error, Mesh, Model},
    SolverInputHandoff,
};
use serde_json::{json, Value};
use std::ffi::OsString;

fn diagnostic(error: Error) -> String {
    match error {
        Error::Input(reason) => format!("BSI_G006_INPUT: {reason:?}"),
        Error::UnqualifiedSection => fail("BSI_G006_UNQUALIFIED_SECTION"),
        Error::Cancelled => fail("BSI_G006_CANCELLED"),
        Error::Fem(_) => fail("BSI_G006_FEM"),
        Error::InvalidEvidence => fail("BSI_G006_INVALID_EVIDENCE"),
        Error::MeshConvergence => fail("BSI_G006_MESH_CONVERGENCE"),
    }
}

fn mesh(m: &Mesh) -> Value {
    json!({
        "nx":m.nx, "nz":m.nz, "dx_m":m.dx_m,
        "dielectric_residual":m.dielectric.residual, "vacuum_residual":m.vacuum.residual,
        "c_f_per_m":m.dielectric.c_f_per_m, "c0_f_per_m":m.vacuum.c_f_per_m
    })
}

pub(super) fn run(args: &[OsString]) -> Result<Value, String> {
    let structure = arg_text(args, 6)?;
    let bottom = match structure.as_str() {
        "stripline" => None,
        "microstrip-top" => Some(false),
        "microstrip-bottom" => Some(true),
        _ => return Err(fail("BSI_G006_STRUCTURE")),
    };
    let (verified, mut receipt) = f050_snapshot::capture(&args[..6])?;
    let input =
        SolverInputHandoff::from_verified(verified).map_err(|_| fail("BSI_G006_HANDOFF"))?;
    let solution = match bottom {
        None => stripline::solve(&input, || false),
        Some(side) => microstrip::solve(&input, side, || false),
    }
    .map_err(diagnostic)?;
    let (s, p) = solution
        .for_input(&input)
        .ok_or_else(|| fail("BSI_G006_STALE"))?;
    let model = match p.model {
        Model::Ph05 => "PH-05",
        Model::Ph06A => "PH-06A",
        Model::Ph07A => "PH-07A",
    };
    receipt["action"] = json!("execute-solver");
    receipt["result"] = json!({
        "schema":"BSI_LOSSLESS_COUPON_V1", "structure":structure, "model":model,
        "assumptions":"2D_LOSSLESS_QUASI_TEM_PEC",
        "boundary":if bottom.is_some() {"GROUND_NEUMANN_TOP_SIDES"} else {"TWO_PLANES_NEUMANN_SIDES"},
        "trace":{"source_object":s.trace.source_object,"part":s.trace.part},
        "length_m":s.length_m, "width_m":s.width_m, "thickness_m":s.thickness_m,
        "half_span_m":s.half_span_m, "domain_height_m":s.domain_height_m,
        "lower_gap_m":s.lower.height_m,"upper_gap_m":s.upper.as_ref().map(|g|g.height_m),
        "dk":s.lower.dk, "coarse":mesh(&p.coarse), "fine":mesh(&p.fine),
        "c_f_per_m":p.c_f_per_m, "c0_f_per_m":p.c0_f_per_m,
        "lext_h_per_m":p.lext_h_per_m, "epsilon_effective":p.epsilon_effective,
        "z0_ohm":p.z0_ohm, "delay_s_per_m":p.delay_s_per_m, "delay_s":p.delay_s
    });
    if receipt.to_string().len() >= 59_000 {
        return Err(fail("BSI_G006_OUTPUT_LIMIT"));
    }
    Ok(receipt)
}
