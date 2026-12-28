//! Lossless two-port conversion for a qualified G solution.
use crate::{lossless::Solution, SolverInputHandoff};
use boardsi_model::{FrequencyGridPoint, FrequencyRange};
use boardsi_model::{PortConfigurationType, PortDirection, PortEndpoint, PortSignalRole, Rational};
use boardsi_numerics::{LineResult, Rlgc, UniformLine};

#[derive(Debug, PartialEq)]
pub enum Error {
    StaleInput,
    InvalidPorts,
    InvalidReference,
    InvalidLine,
    InvalidFrequency(usize),
    Cancelled,
    Numerical(boardsi_numerics::Error),
}

#[derive(Debug)]
pub struct Point {
    pub snapshot_digest: [u8; 32],
    pub reference_ohm: f64,
    /// Rows are outgoing ports and columns incident ports. S21 is s[1][0].
    pub result: LineResult,
}

fn reference(near: Rational, far: Rational) -> Result<f64, Error> {
    // Compare reduced rationals before conversion can hide a mismatch.
    if near != far || !near.positive() {
        return Err(Error::InvalidReference);
    }
    near.to_f64().map_err(|_| Error::InvalidReference)
}

pub(crate) fn port_reference(input: &SolverInputHandoff) -> Result<f64, Error> {
    let config = input.port_configuration().ok_or(Error::InvalidPorts)?;
    let [near, far] = config.ports.as_slice() else {
        return Err(Error::InvalidPorts);
    };
    if config.kind != PortConfigurationType::SingleEnded
        || near.number != 1
        || far.number != 2
        || near.endpoint != PortEndpoint::Near
        || far.endpoint != PortEndpoint::Far
        || near.direction != PortDirection::Source
        || far.direction != PortDirection::Load
        || near.signal_role != PortSignalRole::Single
        || far.signal_role != PortSignalRole::Single
    {
        return Err(Error::InvalidPorts);
    }
    reference(near.zref_ohms, far.zref_ohms)
}

/// Evaluate an explicit frequency in Hz, including the lossless DC limit.
/// The caller supplies the current capture and can reuse one FEM solution.
pub fn at(
    input: &SolverInputHandoff,
    solution: &Solution,
    frequency_hz: f64,
) -> Result<Point, Error> {
    let (line, _) = prepare(input, solution)?;
    Ok(Point {
        snapshot_digest: solution.snapshot_digest(),
        reference_ohm: line.reference_ohm,
        result: line.at(frequency_hz).map_err(Error::Numerical)?,
    })
}

fn prepare(
    input: &SolverInputHandoff,
    solution: &Solution,
) -> Result<(UniformLine, FrequencyRange), Error> {
    let (section, p) = solution.for_input(input).ok_or(Error::StaleInput)?;
    let reference_ohm = port_reference(input)?;
    let length_m = section.length_m;
    for value in [length_m, p.lext_h_per_m, p.c_f_per_m] {
        if !value.is_finite() || value <= 0.0 {
            return Err(Error::InvalidLine);
        }
    }
    let line = UniformLine {
        length_m,
        reference_ohm,
        rlgc: Rlgc {
            r_ohm_per_m: 0.0,
            l_h_per_m: p.lext_h_per_m,
            g_s_per_m: 0.0,
            c_f_per_m: p.c_f_per_m,
        },
    };
    // G_002 requires the same material above and below a stripline.
    Ok((line, section.lower.band))
}

#[derive(Debug)]
pub struct Sweep {
    pub snapshot_digest: [u8; 32],
    pub grid_digest: [u8; 32],
    pub reference_ohm: f64,
    pub points: Vec<LineResult>,
}

/// Evaluate the frozen F_045 grid with one G solution. No partial publication.
pub fn sweep(
    input: &SolverInputHandoff,
    solution: &Solution,
    cancelled: impl FnMut() -> bool,
) -> Result<Sweep, Error> {
    let (line, band) = prepare(input, solution)?;
    let capture = input.frequency_grid_snapshot();
    let grid = capture.grid();
    let solve = |hz| line.at(hz);
    let points = evaluate(grid.points(), grid.includes_dc(), band, cancelled, solve)?;
    Ok(Sweep {
        snapshot_digest: solution.snapshot_digest(),
        grid_digest: capture.digest(),
        reference_ohm: line.reference_ohm,
        points,
    })
}

fn evaluate(
    samples: &[FrequencyGridPoint],
    includes_dc: bool,
    band: FrequencyRange,
    mut cancelled: impl FnMut() -> bool,
    mut solve: impl FnMut(f64) -> Result<LineResult, boardsi_numerics::Error>,
) -> Result<Vec<LineResult>, Error> {
    let mut results = Vec::with_capacity(samples.len());
    let mut previous = -1.0;
    for (index, sample) in samples.iter().enumerate() {
        if cancelled() {
            return Err(Error::Cancelled);
        }
        let hz = sample
            .to_f64_hz()
            .map_err(|_| Error::InvalidFrequency(index))?;
        if !hz.is_finite()
            || hz <= previous
            || (hz == 0.0) != (index == 0 && includes_dc)
            || !(band.min_hz..=band.max_hz).contains(&hz)
        {
            return Err(Error::InvalidFrequency(index));
        }
        results.push(solve(hz).map_err(Error::Numerical)?);
        previous = hz;
    }
    if cancelled() {
        return Err(Error::Cancelled);
    }
    Ok(results)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn h003_atomic_failure_and_invalid_grid() {
        use FrequencyGridPoint::ExactHz;
        let band = FrequencyRange {
            min_hz: 0.0,
            max_hz: 3.0,
        };
        let line = UniformLine {
            length_m: 0.01,
            reference_ohm: 50.0,
            rlgc: Rlgc {
                r_ohm_per_m: 0.0,
                l_h_per_m: 250e-9,
                g_s_per_m: 0.0,
                c_f_per_m: 100e-12,
            },
        };
        let samples = [1, 2, 3].map(|f| ExactHz(Rational::integer(f)));
        let failure = boardsi_numerics::Error::NumericalInstability("middle");
        let mut calls = 0;
        let result = evaluate(
            &samples,
            false,
            band,
            || false,
            |hz| {
                calls += 1;
                if hz == 2.0 {
                    return Err(failure);
                }
                line.at(hz)
            },
        );
        assert_eq!(result.unwrap_err(), Error::Numerical(failure));
        assert_eq!(calls, 2);

        let n = 1_i128 << 60;
        for second in [
            Rational::new(n + 1, n).unwrap(),
            Rational::new(1, 2).unwrap(),
            Rational::integer(4),
            Rational::integer(0),
        ] {
            let pair = [samples[0], ExactHz(second)];
            let result = evaluate(&pair, false, band, || false, |hz| line.at(hz));
            assert_eq!(result.unwrap_err(), Error::InvalidFrequency(1));
        }
    }

    #[test]
    fn h002_exact_common_reference() {
        let z = Rational::new(125, 2).unwrap();
        assert_eq!(reference(z, z), Ok(62.5));
        for bad in [Rational::integer(0), Rational::integer(-1)] {
            assert_eq!(reference(bad, bad), Err(Error::InvalidReference));
        }
        let scale = 1_i128 << 60;
        let almost = Rational::new(125 * scale + 1, 2 * scale).unwrap();
        assert_eq!(z.to_f64().unwrap(), almost.to_f64().unwrap());
        assert_eq!(reference(z, almost), Err(Error::InvalidReference));
    }
}
