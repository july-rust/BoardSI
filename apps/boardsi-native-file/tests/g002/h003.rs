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

pub(super) fn verify(input: &SolverInputHandoff, solution: &Solution) {
    let capture = input.frequency_grid_snapshot();
    let grid = capture.grid();
    let profile = input.model().frequency_sweep.as_ref().unwrap();
    let extra = profile.mode == FrequencySweepMode::Logarithmic && profile.include_dc;
    let result = sweep(input, solution, || false).unwrap();
    assert_eq!(result.snapshot_digest, input.snapshot().digest());
    assert_eq!(result.grid_digest, capture.digest());
    assert_eq!(result.reference_ohm, 50.0);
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
