use boardsi_model::{BoardModel, FrequencySweepMode, Rational};
use boardsi_native::{
    s_parameters::{at, sweep, Error},
    stripline::Solution,
    SolverInputHandoff,
};

pub(super) fn configure(board: &mut BoardModel, log: bool, dc: bool) {
    let profile = board.frequency_sweep.as_mut().unwrap();
    profile.mode = if log {
        FrequencySweepMode::Logarithmic
    } else {
        FrequencySweepMode::Linear
    };
    profile.include_dc = dc;
    profile.start_hz = Rational::integer(if dc && !log { 0 } else { 1_000_000 });
}

pub(super) fn verify(input: &SolverInputHandoff, solution: &Solution, worker: &serde_json::Value) {
    let capture = input.frequency_grid_snapshot();
    let grid = capture.grid();
    let profile = input.model().frequency_sweep.as_ref().unwrap();
    let extra = profile.mode == FrequencySweepMode::Logarithmic && profile.include_dc;
    let result = sweep(input, solution, || false).unwrap();
    assert_eq!(result.snapshot_digest, input.snapshot().digest());
    assert_eq!(result.grid_digest, capture.digest());
    assert_eq!(result.reference_ohm, 50.0);
    assert_eq!(worker["schema"], "BSI_LOSSLESS_TWO_PORT_V1");
    assert_eq!(worker["reference_ohm"], result.reference_ohm);
    let received = worker["points"].as_array().unwrap();
    assert_eq!(received.len(), result.points.len());
    let mut worst = 0.0_f64;
    for (sample, expected) in received.iter().zip(&result.points) {
        let hz = sample["frequency_hz"].as_f64().unwrap();
        assert!((hz - expected.frequency_hz).abs() <= expected.frequency_hz * 1e-15);
        let matrix = sample["s"].as_array().unwrap();
        assert_eq!(matrix.len(), 2);
        for (row, target) in matrix.iter().zip(expected.s) {
            let row = row.as_array().unwrap();
            assert_eq!(row.len(), 2);
            for (pair, z) in row.iter().zip(target) {
                assert_eq!(pair.as_array().unwrap().len(), 2);
                let re = pair[0].as_f64().unwrap() - z.re;
                let im = pair[1].as_f64().unwrap() - z.im;
                let error = re.hypot(im);
                assert!(error <= 1e-12);
                worst = worst.max(error);
            }
        }
    }
    println!("H005 points={} max_complex_error={worst:e}", received.len());
    let points = result.points;
    assert_eq!(points.len(), grid.total_point_count());
    assert_eq!(points.len(), 31 + usize::from(extra));
    assert_eq!(points[0].frequency_hz == 0.0, profile.include_dc);
    let start = profile.start_hz.to_f64().unwrap();
    assert_eq!(points[usize::from(extra)].frequency_hz, start);
    assert_eq!(points.last().unwrap().frequency_hz, 30e9);
    for (sample, point) in grid.points().iter().zip(&points) {
        let hz = sample.to_f64_hz().unwrap();
        assert_eq!(point.frequency_hz, hz);
        assert_eq!(point.s, at(input, solution, hz).unwrap().result.s);
    }
    // H_004 uses the same solved section and exact sweep, without a second FEM run.
    let (section, p) = solution.for_input(input).unwrap();
    let name = match (profile.mode == FrequencySweepMode::Logarithmic, extra) {
        (true, true) => "PH07-bottom",
        (true, false) => "PH07-top",
        (false, _) if profile.include_dc => "PH05",
        _ => "PH06A",
    };
    let line = [
        p.lext_h_per_m,
        p.c_f_per_m,
        section.length_m,
        result.reference_ohm,
    ];
    let mut samples = Vec::new();
    for point in &points {
        let mut matrix = Vec::new();
        for z in point.s.iter().flatten() {
            assert!(z.is_finite());
            matrix.push([z.re, z.im]);
        }
        samples.push((point.frequency_hz, matrix));
    }
    check_accuracy(serde_json::json!([name, line, samples]));
    for stop in [1, 16, points.len() + 1] {
        let mut polls = 0;
        let aborted = sweep(input, solution, || {
            polls += 1;
            polls == stop
        });
        assert_eq!(aborted.unwrap_err(), Error::Cancelled);
        assert_eq!(polls, stop);
    }
    println!(
        "H003 {:?} DC={} points={}",
        grid.mode(),
        grid.includes_dc(),
        points.len()
    );
}

fn check_accuracy(data: serde_json::Value) {
    use std::process::{Command, Stdio};

    let python = if cfg!(windows) { "python" } else { "python3" };
    let mut child = Command::new(python)
        .args(["-I", "-c", include_str!("h004.py")])
        .stdin(Stdio::piped())
        .spawn()
        .expect("H004 requires Python 3");
    serde_json::to_writer(child.stdin.take().unwrap(), &data).unwrap();
    assert!(child.wait().unwrap().success());
}
