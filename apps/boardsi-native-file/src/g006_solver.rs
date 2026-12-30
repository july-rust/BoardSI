//! One read-only coupon solve per child process. The parent can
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
    let lossy = if args[0] == "execute-lossy" || args[0] == "execute-conductor-loss" {
        let snapshot = verified.snapshot();
        let count = snapshot
            .frequency_grid_snapshot()
            .grid()
            .total_point_count();
        Some(super::i005::parse(args, snapshot.digest(), count)?)
    } else {
        None
    };
    let request = if args.len() == 9 {
        let expected = arg_text(args, 7)?;
        if expected != verified.snapshot().digest_hex() {
            return Err(fail("BSI_H005_STALE"));
        }
        // Even the shortest JSON point exceeds 50 bytes. Bound allocation before FEM.
        let grid = verified.snapshot().frequency_grid_snapshot().grid();
        if grid.total_point_count() > 1180 {
            return Err(fail("BSI_H005_OUTPUT_LIMIT"));
        }
        let id = arg_text(args, 8)?;
        if id.is_empty() || id.len() > 64 || !id.bytes().all(|b| b.is_ascii_hexdigit()) {
            return Err(fail("BSI_H005_REQUEST"));
        }
        Some(id)
    } else {
        None
    };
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
    if let Some(request) = lossy {
        receipt["structure"] = json!(structure);
        receipt["section_model"] = json!(model);
        return super::i005::execute(receipt, &input, &solution, request);
    }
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
    if let Some(id) = request {
        let sweep = boardsi_native::s_parameters::sweep(&input, &solution, || false)
            .map_err(|error| format!("BSI_H005_SWEEP: {error:?}"))?;
        let mut points = Vec::with_capacity(sweep.points.len());
        for point in sweep.points {
            let s = point.s.map(|row| row.map(|z| [z.re, z.im]));
            points.push(json!({"frequency_hz":point.frequency_hz, "s":s}));
        }
        receipt["action"] = json!("execute-s-parameters");
        receipt["request_id"] = json!(id);
        receipt["s_parameters"] = json!({
            "schema":"BSI_LOSSLESS_TWO_PORT_V1",
            "reference_ohm":sweep.reference_ohm, "points":points
        });
        if receipt.to_string().len() >= 59_000 {
            return Err(fail("BSI_H005_OUTPUT_LIMIT"));
        }
        return Ok(receipt);
    }
    if receipt.to_string().len() >= 59_000 {
        return Err(fail("BSI_G006_OUTPUT_LIMIT"));
    }
    Ok(receipt)
}
