//! Explicit loss evidence for one verified capture. Never accept caller RLGC.
use super::arg_text;
use boardsi_native::{
    material_loss::{rlgc::Mode, scattering, Evidence, Leakage},
    stripline::Solution,
    SolverInputHandoff,
};
use serde_json::{json, Value};
use std::ffi::OsString;

pub(super) struct Request {
    id: String,
    permeability: Option<f64>,
    mode: Mode,
    evidence: Evidence,
}

pub(super) fn parse(args: &[OsString], digest: [u8; 32], count: usize) -> Result<Request, String> {
    let slab = args[0] == "execute-conductor-loss";
    let code = if slab { "BSI_J005" } else { "BSI_I005" };
    let invalid = || format!("{code}_REQUEST");
    let expected = digest.map(|b| format!("{b:02x}")).concat();
    if arg_text(args, 7)? != expected {
        return Err(format!("{code}_STALE"));
    }
    // Field names alone take more than 100 bytes per point.
    if count >= 590 {
        return Err(format!("{code}_OUTPUT_LIMIT"));
    }
    let id = arg_text(args, 8)?;
    if id.is_empty() || id.len() > 64 || !id.bytes().all(|b| b.is_ascii_hexdigit()) {
        return Err(invalid());
    }
    let mode = match arg_text(args, 9)?.as_str() {
        "conductor" => Mode::ConductorOnly,
        "combined" => Mode::ConductorAndDielectric,
        _ => return Err(invalid()),
    };
    let source = arg_text(args, 10)?;
    if source.trim().is_empty() || source.len() > 512 {
        return Err(invalid());
    }
    let number = |i| {
        arg_text(args, i)?
            .parse::<f64>()
            .ok()
            .filter(|v| v.is_finite())
            .ok_or_else(invalid)
    };
    let flag = |i| arg_text(args, i)?.parse::<bool>().map_err(|_| invalid());
    let evidence = Evidence {
        snapshot_digest: digest,
        source,
        temperature_c: number(11)?,
        dc_properties_supported: flag(12)?,
        leakage: match arg_text(args, 13)?.as_str() {
            "none" => Leakage::None,
            "unknown" => Leakage::Unknown,
            "finite" => Leakage::Finite,
            _ => return Err(invalid()),
        },
        lower_width_m: number(14)?,
        upper_width_m: if arg_text(args, 15)? == "-" {
            None
        } else {
            Some(number(15)?)
        },
        parallel_at_both_ends: flag(16)?,
    };
    let permeability = if slab {
        let mu = number(17)?;
        if mu <= 0.0 {
            return Err(invalid());
        }
        Some(mu)
    } else {
        None
    };
    Ok(Request {
        id,
        mode,
        evidence,
        permeability,
    })
}

pub(super) fn execute(
    mut receipt: Value,
    input: &SolverInputHandoff,
    solution: &Solution,
    request: Request,
) -> Result<Value, String> {
    let (code, action, schema, result) = match request.permeability {
        Some(mu) => (
            "BSI_J005",
            "execute-conductor-loss",
            "BSI_CONDUCTOR_LOSS_TWO_PORT_V1",
            scattering::skin_sweep(input, solution, request.evidence, request.mode, mu),
        ),
        None => (
            "BSI_I005",
            "execute-lossy",
            "BSI_LOSSY_TWO_PORT_V1",
            scattering::sweep(input, solution, request.evidence, request.mode),
        ),
    };
    let response = result.map_err(|error| format!("{code}_SWEEP: {error:?}"))?;
    let sweep = response.parameters;
    let grid = input.frequency_grid_snapshot();
    if sweep.permeability_h_per_m != request.permeability
        || sweep.mode != request.mode
        || sweep.grid_digest != grid.digest()
        || sweep.points.len() != grid.grid().total_point_count()
        || response.results.len() != sweep.points.len()
    {
        return Err(format!("{code}_STALE"));
    }
    let mut points = Vec::with_capacity(sweep.points.len());
    for (point, result) in sweep.points.iter().zip(response.results) {
        if point.frequency_hz != result.frequency_hz {
            return Err(format!("{code}_STALE"));
        }
        let v = point.rlgc;
        let s = result.s.map(|row| row.map(|z| [z.re, z.im]));
        points.push(json!({
            "frequency_hz":point.frequency_hz, "s":s,
            "r_ohm_per_m":v.r_ohm_per_m, "l_h_per_m":v.l_h_per_m,
            "g_s_per_m":v.g_s_per_m, "c_f_per_m":v.c_f_per_m
        }));
    }
    let e = sweep.evidence;
    receipt["action"] = json!(action);
    receipt["request_id"] = json!(request.id);
    receipt["lossy"] = json!({
        "schema":schema, "model":sweep.model,
        "mode": (match sweep.mode {
            Mode::ConductorOnly => "conductor",
            Mode::ConductorAndDielectric => "combined",
        }),
        "evidence":{
            "source":e.source, "temperature_c":e.temperature_c,
            "dc_properties_supported":e.dc_properties_supported,
            "leakage": (match e.leakage {
                Leakage::Unknown => "unknown",
                Leakage::None => "none",
                Leakage::Finite => "finite",
            }),
            "lower_width_m":e.lower_width_m, "upper_width_m":e.upper_width_m,
            "parallel_at_both_ends":e.parallel_at_both_ends
        },
        "band_hz":[sweep.band.min_hz,sweep.band.max_hz],
        "length_m":sweep.length_m, "reference_ohm":sweep.reference_ohm, "points":points
    });
    if let Some(mu) = sweep.permeability_h_per_m {
        receipt["lossy"]["permeability_h_per_m"] = json!(mu);
    }
    bounded(receipt, code)
}

fn bounded(receipt: Value, code: &str) -> Result<Value, String> {
    if receipt.to_string().len() + 1 >= 59_000 {
        return Err(format!("{code}_OUTPUT_LIMIT"));
    }
    Ok(receipt)
}

#[test]
fn i005_j005_wire_limit_includes_line_feed() {
    // JSON quotes plus stdout LF.
    for code in ["BSI_I005", "BSI_J005"] {
        assert!(bounded(json!("x".repeat(58_996)), code).is_ok());
        assert_eq!(
            bounded(json!("x".repeat(58_997)), code).unwrap_err(),
            format!("{code}_OUTPUT_LIMIT")
        );
    }
}
