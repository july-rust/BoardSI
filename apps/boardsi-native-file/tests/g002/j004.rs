use boardsi_native::{
    cross_section::Structure,
    material_loss::{rlgc::Mode, scattering, Evidence},
    stripline::Solution,
    SolverInputHandoff,
};
use std::process::{Command, Stdio};

pub(super) fn verify(
    input: &SolverInputHandoff,
    solution: &Solution,
    evidence: Evidence,
    response: &scattering::Response,
) {
    let (section, p) = solution.for_input(input).unwrap();
    let params = &response.parameters;
    let grid = input.frequency_grid_snapshot();
    let dual = section.structure == Structure::Stripline;
    let combined = params.mode == Mode::ConductorAndDielectric;
    let name = format!("{:?} {:?} {:?}", p.model, section.structure, params.mode);
    let uniform = scattering::sweep(input, solution, evidence, params.mode).unwrap();
    assert_ne!(params.model, uniform.parameters.model);
    assert_eq!(params.grid_digest, grid.digest());
    assert_eq!(response.results.len(), grid.grid().total_point_count());
    assert_eq!(uniform.results.len(), response.results.len());
    let mut samples = Vec::new();
    for ((point, old), sample) in response
        .results
        .iter()
        .zip(&uniform.results)
        .zip(grid.grid().points())
    {
        let hz = sample.to_f64_hz().unwrap();
        assert_eq!(point.frequency_hz, hz);
        assert_eq!(old.frequency_hz, hz);
        assert!(point.passivity_residual <= 1e-6);
        assert!(point.reciprocity_residual <= 1e-6);
        if hz == 0.0 {
            assert_eq!(point.s, old.s);
            assert!(point.zc_ohm.is_none() && point.gamma_per_m.is_none());
        } else {
            assert!(point.gamma_per_m.unwrap().re > 0.0);
            assert_ne!(point.s, old.s);
        }
        let matrix = point.s.map(|row| {
            row.map(|z| {
                assert!(z.is_finite());
                [z.re, z.im]
            })
        });
        samples.push((hz, matrix));
    }
    // Supply only the static FEM inputs, saved frequencies and actual S.
    let data = serde_json::json!([name, dual, combined, p.lext_h_per_m, p.c_f_per_m, samples]);
    let python = if cfg!(windows) { "python" } else { "python3" };
    let mut child = Command::new(python)
        .args(["-I", "-c", include_str!("j004.py")])
        .stdin(Stdio::piped())
        .spawn()
        .expect("J004 requires Python 3");
    serde_json::to_writer(child.stdin.take().unwrap(), &data).unwrap();
    assert!(child.wait().unwrap().success());
}
