//! F044 required Native extension for fixed frequency sweep configuration.
use crate::{invalid, Result};
use boardsi_model::{FrequencySweepConfiguration, FrequencySweepMode, Rational};
use sha2::{Digest, Sha256};

pub(crate) const NAME: &str = "org.boardsi.user.frequency-sweep";
pub(crate) const VERSION: i64 = 1;
pub(crate) const MAX_BYTES: usize = 4 * 1024 * 1024;
const MAGIC: &[u8; 8] = b"BFREQ001";

fn append(out: &mut Vec<u8>, bytes: &[u8]) -> Result<()> {
    if bytes.len() > MAX_BYTES.saturating_sub(out.len()) {
        return Err(invalid("F044 payload budget"));
    }
    out.extend_from_slice(bytes);
    Ok(())
}
fn field(out: &mut Vec<u8>, bytes: &[u8]) -> Result<()> {
    let len = u32::try_from(bytes.len()).map_err(|_| invalid("F044 length"))?;
    append(out, &len.to_le_bytes())?;
    append(out, bytes)
}
fn rational(out: &mut Vec<u8>, value: Rational) -> Result<()> {
    append(out, &value.numerator().to_le_bytes())?;
    append(out, &value.denominator().to_le_bytes())
}
fn take<'a>(rest: &mut &'a [u8], len: usize) -> Result<&'a [u8]> {
    if len > rest.len() {
        return Err(invalid("F044 truncated payload"));
    }
    let (head, tail) = rest.split_at(len);
    *rest = tail;
    Ok(head)
}
fn read_rational(rest: &mut &[u8]) -> Result<Rational> {
    let numerator = i128::from_le_bytes(
        take(rest, 16)?
            .try_into()
            .map_err(|_| invalid("F044 numerator"))?,
    );
    let denominator = i128::from_le_bytes(
        take(rest, 16)?
            .try_into()
            .map_err(|_| invalid("F044 denominator"))?,
    );
    let value = Rational::new(numerator, denominator).map_err(|_| invalid("F044 rational"))?;
    if value.numerator() != numerator || value.denominator() != denominator {
        return Err(invalid("F044 noncanonical rational"));
    }
    Ok(value)
}
fn read_field<'a>(rest: &mut &'a [u8], max: usize) -> Result<&'a [u8]> {
    let len = u32::from_le_bytes(
        take(rest, 4)?
            .try_into()
            .map_err(|_| invalid("F044 length"))?,
    ) as usize;
    if len > max {
        return Err(invalid("F044 field limit"));
    }
    take(rest, len)
}

pub(crate) fn encode(profile: &FrequencySweepConfiguration) -> Result<Vec<u8>> {
    profile
        .validate()
        .map_err(|_| invalid("F044 invalid frequency profile"))?;
    let mut out = MAGIC.to_vec();
    append(&mut out, &profile.id.to_le_bytes())?;
    append(
        &mut out,
        &[match profile.mode {
            FrequencySweepMode::Linear => 1,
            FrequencySweepMode::Logarithmic => 2,
        }],
    )?;
    append(&mut out, &[u8::from(profile.include_dc)])?;
    append(&mut out, &profile.grid_algorithm_version.to_le_bytes())?;
    append(&mut out, &profile.point_count.to_le_bytes())?;
    field(&mut out, profile.revision.as_bytes())?;
    rational(&mut out, profile.start_hz)?;
    rational(&mut out, profile.stop_hz)?;
    let digest = Sha256::digest(&out);
    append(&mut out, &digest)?;
    Ok(out)
}

pub(crate) fn decode(payload: &[u8]) -> Result<FrequencySweepConfiguration> {
    if payload.len() < 8 + 8 + 1 + 1 + 2 + 4 + 4 + 32 + 32 + 32 || payload.len() > MAX_BYTES {
        return Err(invalid("F044 payload size"));
    }
    let (mut rest, checksum) = payload.split_at(payload.len() - 32);
    if Sha256::digest(rest).as_slice() != checksum || take(&mut rest, 8)? != MAGIC {
        return Err(invalid("F044 checksum or version"));
    }
    let id = u64::from_le_bytes(
        take(&mut rest, 8)?
            .try_into()
            .map_err(|_| invalid("F044 profile ID"))?,
    );
    let mode = match take(&mut rest, 1)?[0] {
        1 => FrequencySweepMode::Linear,
        2 => FrequencySweepMode::Logarithmic,
        _ => return Err(invalid("F044 mode")),
    };
    let include_dc = match take(&mut rest, 1)?[0] {
        0 => false,
        1 => true,
        _ => return Err(invalid("F044 DC flag")),
    };
    let grid_algorithm_version = u16::from_le_bytes(
        take(&mut rest, 2)?
            .try_into()
            .map_err(|_| invalid("F044 algorithm version"))?,
    );
    let point_count = u32::from_le_bytes(
        take(&mut rest, 4)?
            .try_into()
            .map_err(|_| invalid("F044 point count"))?,
    );
    let revision = std::str::from_utf8(read_field(&mut rest, 512)?)
        .map_err(|_| invalid("F044 revision UTF-8"))?
        .to_owned();
    let start_hz = read_rational(&mut rest)?;
    let stop_hz = read_rational(&mut rest)?;
    if !rest.is_empty() {
        return Err(invalid("F044 trailing payload"));
    }
    let profile = FrequencySweepConfiguration {
        id,
        revision,
        mode,
        start_hz,
        stop_hz,
        point_count,
        include_dc,
        grid_algorithm_version,
    };
    profile
        .validate()
        .map_err(|_| invalid("F044 invalid profile"))?;
    Ok(profile)
}

#[cfg(test)]
mod tests {
    use super::*;
    fn profile(
        mode: FrequencySweepMode,
        start: Rational,
        stop: Rational,
        points: u32,
        dc: bool,
    ) -> FrequencySweepConfiguration {
        FrequencySweepConfiguration {
            id: 1,
            revision: "A".into(),
            mode,
            start_hz: start,
            stop_hz: stop,
            point_count: points,
            include_dc: dc,
            grid_algorithm_version: 1,
        }
    }
    #[test]
    fn linear_and_logarithmic_profiles_round_trip_exact_rationals() {
        for value in [
            profile(
                FrequencySweepMode::Linear,
                Rational::integer(0),
                Rational::integer(30_000_000_000),
                31,
                true,
            ),
            profile(
                FrequencySweepMode::Logarithmic,
                Rational::new(1_000_001, 3).unwrap(),
                Rational::integer(30_000_000_000),
                61,
                true,
            ),
        ] {
            let payload = encode(&value).unwrap();
            assert!(payload.starts_with(MAGIC));
            assert_eq!(decode(&payload).unwrap(), value);
        }
    }
    #[test]
    fn malformed_checksum_truncation_trailing_bytes_and_unknown_mode_are_rejected() {
        let value = profile(
            FrequencySweepMode::Linear,
            Rational::integer(0),
            Rational::integer(10),
            3,
            true,
        );
        let payload = encode(&value).unwrap();
        let mut corrupt = payload.clone();
        corrupt[10] ^= 1;
        assert!(decode(&corrupt).is_err());
        assert!(decode(&payload[..payload.len() - 1]).is_err());
        let mut trailing = payload.clone();
        trailing.push(0);
        let trailing_digest = Sha256::digest(&trailing[..trailing.len() - 32]);
        let trailing_len = trailing.len();
        trailing[trailing_len - 32..].copy_from_slice(&trailing_digest);
        assert!(decode(&trailing).is_err());
        let mut noncanonical = payload.clone();
        noncanonical[45..61].copy_from_slice(&2_i128.to_le_bytes());
        let noncanonical_digest = Sha256::digest(&noncanonical[..noncanonical.len() - 32]);
        let noncanonical_len = noncanonical.len();
        noncanonical[noncanonical_len - 32..].copy_from_slice(&noncanonical_digest);
        assert!(decode(&noncanonical).is_err());
        let mut unknown = payload.clone();
        unknown[16] = 9;
        let digest = Sha256::digest(&unknown[..unknown.len() - 32]);
        let n = unknown.len();
        unknown[n - 32..].copy_from_slice(&digest);
        assert!(decode(&unknown).is_err());
    }
}
