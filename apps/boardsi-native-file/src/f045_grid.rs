//! F045 read-only Native frequency-grid materialization receipt.
use super::{arg_path, arg_text, fail, file_sha256};
use boardsi_import::frequency_grid::FrequencyGridSnapshot;
use boardsi_native::load;
use serde_json::{json, Value};
use std::ffi::OsString;

fn rational_text(value: boardsi_model::Rational) -> String {
    if value.denominator() == 1 {
        value.numerator().to_string()
    } else {
        format!("{}/{}", value.numerator(), value.denominator())
    }
}

pub(super) fn run(args: &[OsString]) -> Result<Value, String> {
    if args.len() != 3 {
        return Err(fail("BSI_F045_USAGE"));
    }
    let source = arg_path(args, 1)?;
    let expected = arg_text(args, 2)?;
    if expected.len() != 64 || !expected.bytes().all(|byte| byte.is_ascii_hexdigit()) {
        return Err(fail("BSI_F045_SOURCE_SHA"));
    }
    let expected = expected.to_ascii_lowercase();

    if file_sha256(&source)? != expected {
        return Err(fail("BSI_SOURCE_CHANGED"));
    }
    let loaded = load(&source).map_err(super::native_error)?;
    if file_sha256(&source)? != expected {
        return Err(fail("BSI_SOURCE_CHANGED"));
    }
    let board = loaded.model();
    let profile = board
        .frequency_sweep
        .as_ref()
        .ok_or_else(|| fail("BSI_F045_NO_FREQUENCY_PROFILE"))?;
    let snapshot = FrequencyGridSnapshot::build(profile)
        .map_err(|error| format!("BSI_F045_GRID_INVALID:{error:?}"))?;

    // Recheck after all numerical work. Preview is strictly read-only and
    // must never publish a receipt for a concurrently replaced source file.
    if file_sha256(&source)? != expected {
        return Err(fail("BSI_SOURCE_CHANGED"));
    }

    let separate_dc =
        profile.mode == boardsi_model::FrequencySweepMode::Logarithmic && profile.include_dc;
    let rf_offset = if separate_dc { 1usize } else { 0usize };
    let first_rf_index = rf_offset;
    let middle_rf_index = rf_offset + (profile.point_count as usize - 1) / 2;
    let last_rf_index = rf_offset + profile.point_count as usize - 1;
    let mut indices = Vec::with_capacity(5);
    for index in [
        first_rf_index,
        first_rf_index + 1,
        middle_rf_index,
        last_rf_index.saturating_sub(1),
        last_rf_index,
    ] {
        if !indices.contains(&index) {
            indices.push(index);
        }
    }
    let samples = indices
        .into_iter()
        .map(|index| {
            let frequency_hz = snapshot
                .point_display_hz(index)
                .ok_or_else(|| fail("BSI_F045_SAMPLE_RECEIPT"))?;
            Ok(json!({
                "index": index,
                "frequency_hz": frequency_hz
            }))
        })
        .collect::<Result<Vec<_>, String>>()?;

    let mode = match profile.mode {
        boardsi_model::FrequencySweepMode::Linear => "Linear",
        boardsi_model::FrequencySweepMode::Logarithmic => "Logarithmic",
    };
    let response = json!({
        "protocol": "BSI_NATIVE_FILE_V1",
        "action": "preview-frequency-grid",
        "path": source.to_string_lossy(),
        "sha256": expected,
        "read_only": true,
        "geometry_only": true,
        "physical_si": "NOT_RUN",
        "solver_ready": false,
        "traces": board.traces.len(),
        "arcs": board.arcs.len(),
        "areas": board.areas.len(),
        "pads": board.pads.len(),
        "vias": board.vias.len(),
        "drills": board.drills.len(),
        "layers": board.stackup.layers.len(),
        "nets": board.nets.len(),
        "sources": board.sources.len(),
        "frequency_grid_status": "GRID_MATERIALIZED_NOT_RUN",
        "frequency_grid_profile_id": profile.id.to_string(),
        "frequency_grid_revision": profile.revision,
        "frequency_grid_mode": mode,
        "frequency_grid_rf_count": snapshot.rf_point_count(),
        "frequency_grid_total_count": snapshot.sample_count(),
        "frequency_grid_include_dc": profile.include_dc,
        "frequency_grid_dc_is_separate": separate_dc,
        "frequency_grid_profile_algorithm_version": profile.grid_algorithm_version,
        "frequency_grid_materialization_algorithm_version": boardsi_import::frequency_grid::FREQUENCY_GRID_MATERIALIZATION_ALGORITHM_VERSION,
        "frequency_grid_first_rf_hz": rational_text(profile.start_hz),
        "frequency_grid_last_rf_hz": rational_text(profile.stop_hz),
        "frequency_grid_middle_rf_hz": snapshot.point_display_hz(middle_rf_index)
            .ok_or_else(|| fail("BSI_F045_SAMPLE_RECEIPT"))?,
        "frequency_grid_sha256": snapshot.sha256_hex(),
        "frequency_grid_samples": samples,
        "reference_net_count": board.reference_assignments.iter().count(),
        "signal_definition_count": board.signal_definitions.iter().count()
    });
    Ok(response)
}

#[cfg(test)]
mod tests {
    use super::*;
    use boardsi_model::{FrequencySweepConfiguration, FrequencySweepMode, Rational};
    use std::{
        fs,
        time::{SystemTime, UNIX_EPOCH},
    };

    fn source_path(label: &str) -> std::path::PathBuf {
        let stamp = SystemTime::now()
            .duration_since(UNIX_EPOCH)
            .unwrap()
            .as_nanos();
        std::env::temp_dir().join(format!(
            "boardsi-f045-{label}-{}-{stamp}.bsi",
            std::process::id()
        ))
    }

    fn seeded_source(path: &std::path::Path, mode: FrequencySweepMode, dc: bool) {
        let mut board = crate::f043_fixture::fixture();
        board.frequency_sweep = Some(FrequencySweepConfiguration {
            id: 45,
            revision: "F045-native-test-A".into(),
            mode,
            start_hz: if mode == FrequencySweepMode::Linear {
                Rational::integer(0)
            } else {
                Rational::integer(1_250_000)
            },
            stop_hz: Rational::integer(30_000_000_000),
            point_count: 61,
            include_dc: dc,
            grid_algorithm_version: 1,
        });
        boardsi_native::save(path, &board).unwrap();
    }

    fn preview(path: &std::path::Path) -> Value {
        let digest = super::super::file_sha256(path).unwrap();
        run(&[
            OsString::from("preview-frequency-grid"),
            path.as_os_str().to_owned(),
            OsString::from(digest),
        ])
        .unwrap()
    }

    #[test]
    fn native_preview_is_read_only_and_reports_exact_linear_grid_counts() {
        let path = source_path("linear");
        seeded_source(&path, FrequencySweepMode::Linear, true);
        let before = super::super::file_sha256(&path).unwrap();
        let result = preview(&path);
        assert_eq!(result["frequency_grid_status"], "GRID_MATERIALIZED_NOT_RUN");
        assert_eq!(result["frequency_grid_mode"], "Linear");
        assert_eq!(result["frequency_grid_rf_count"], 61);
        assert_eq!(result["frequency_grid_total_count"], 61);
        assert_eq!(result["frequency_grid_dc_is_separate"], false);
        assert_eq!(result["frequency_grid_sha256"].as_str().unwrap().len(), 64);
        assert_eq!(result["solver_ready"], false);
        assert_eq!(result["physical_si"], "NOT_RUN");
        assert_eq!(result["read_only"], true);
        assert_eq!(super::super::file_sha256(&path).unwrap(), before);
        fs::remove_file(path).unwrap();
    }

    #[test]
    fn native_preview_counts_logarithmic_dc_separately_and_preserves_source() {
        let path = source_path("logarithmic");
        seeded_source(&path, FrequencySweepMode::Logarithmic, true);
        let before = super::super::file_sha256(&path).unwrap();
        let first = preview(&path);
        let second = preview(&path);
        assert_eq!(first["frequency_grid_mode"], "Logarithmic");
        assert_eq!(first["frequency_grid_rf_count"], 61);
        assert_eq!(first["frequency_grid_total_count"], 62);
        assert_eq!(first["frequency_grid_dc_is_separate"], true);
        assert_eq!(
            first["frequency_grid_sha256"],
            second["frequency_grid_sha256"]
        );
        assert_eq!(first["frequency_grid_samples"].as_array().unwrap().len(), 5);
        assert_eq!(super::super::file_sha256(&path).unwrap(), before);
        fs::remove_file(path).unwrap();
    }

    #[test]
    fn native_preview_rejects_a_stale_source_digest() {
        let path = source_path("stale");
        seeded_source(&path, FrequencySweepMode::Linear, true);
        let result = run(&[
            OsString::from("preview-frequency-grid"),
            path.as_os_str().to_owned(),
            OsString::from("0".repeat(64)),
        ]);
        assert_eq!(result.unwrap_err(), "BSI_SOURCE_CHANGED");
        fs::remove_file(path).unwrap();
    }
}
