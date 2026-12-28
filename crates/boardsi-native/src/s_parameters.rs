//! Single-frequency, lossless two-port conversion for a qualified G solution.
use crate::{lossless::Solution, SolverInputHandoff};
use boardsi_model::{PortConfigurationType, PortDirection, PortEndpoint, PortSignalRole, Rational};
use boardsi_numerics::{LineResult, Rlgc, UniformLine};

#[derive(Debug, PartialEq)]
pub enum Error {
    StaleInput,
    InvalidPorts,
    InvalidReference,
    InvalidLine,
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

/// Evaluate an explicit frequency in Hz, including the lossless DC limit.
/// The caller supplies the current capture and can reuse one FEM solution.
pub fn at(
    input: &SolverInputHandoff,
    solution: &Solution,
    frequency_hz: f64,
) -> Result<Point, Error> {
    let (section, p) = solution.for_input(input).ok_or(Error::StaleInput)?;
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
    let reference_ohm = reference(near.zref_ohms, far.zref_ohms)?;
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
    Ok(Point {
        snapshot_digest: solution.snapshot_digest(),
        reference_ohm,
        result: line.at(frequency_hz).map_err(Error::Numerical)?,
    })
}

#[cfg(test)]
mod tests {
    use super::*;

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
