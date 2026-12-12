//! F043 required Native extension for exact manual physical port mappings.
use crate::{invalid, reference_evidence::identity, shared, Result};
use boardsi_model::{
    BoardModel, PhysicalPort, PortConfiguration, PortConfigurationStatus, PortConfigurationType,
    PortConfigurations, PortDirection, PortEndpoint, PortSignalRole, PortTerminalPlane,
    PortTermination, Rational, MAX_PORT_CONFIGURATIONS,
};
use sha2::{Digest, Sha256};
use std::collections::BTreeMap;

pub(crate) const NAME: &str = "org.boardsi.user.port-configuration";
pub(crate) const VERSION: i64 = 1;
pub(crate) const MAX_BYTES: usize = 4 * 1024 * 1024;
pub(crate) const MAX_TOTAL_USER_EXTENSION_BYTES: usize = 16 * 1024 * 1024;
const MAGIC: &[u8; 8] = b"BPORT001";

/// Add one Native user-extension payload while enforcing the shared F041/F042/F043/F044 budget.
pub(crate) fn checked_total_user_extension_bytes(current: usize, addition: usize) -> Result<usize> {
    let total = current
        .checked_add(addition)
        .ok_or_else(|| invalid("user extension aggregate size"))?;
    if total > MAX_TOTAL_USER_EXTENSION_BYTES {
        return Err(invalid("user extension aggregate size"));
    }
    Ok(total)
}

fn append(out: &mut Vec<u8>, bytes: &[u8]) -> Result<()> {
    if bytes.len() > MAX_BYTES.saturating_sub(out.len()) {
        return Err(invalid("F043 payload budget"));
    }
    out.extend_from_slice(bytes);
    Ok(())
}

fn number(out: &mut Vec<u8>, value: usize) -> Result<()> {
    let value = u32::try_from(value).map_err(|_| invalid("F043 length"))?;
    append(out, &value.to_le_bytes())
}

fn field(out: &mut Vec<u8>, bytes: &[u8]) -> Result<()> {
    number(out, bytes.len())?;
    append(out, bytes)
}

fn object(
    out: &mut Vec<u8>,
    id: &boardsi_model::ObjectId,
    ids: &BTreeMap<boardsi_model::ObjectId, i64>,
) -> Result<()> {
    let row = shared::id_of(ids, id)?;
    append(out, &row.to_le_bytes())?;
    field(out, &identity(id)?)
}

fn rational(out: &mut Vec<u8>, value: Rational) -> Result<()> {
    append(out, &value.numerator().to_le_bytes())?;
    append(out, &value.denominator().to_le_bytes())
}

pub(crate) fn encode(
    board: &BoardModel,
    ids: &BTreeMap<boardsi_model::ObjectId, i64>,
) -> Result<Vec<u8>> {
    let count = board.port_configurations.iter().count();
    if count == 0 || count > MAX_PORT_CONFIGURATIONS {
        return Err(invalid("F043 configuration count"));
    }
    let mut out = MAGIC.to_vec();
    number(&mut out, count)?;
    for record in board.port_configurations.iter() {
        append(&mut out, &record.id.to_le_bytes())?;
        append(&mut out, &record.signal_definition_id.to_le_bytes())?;
        append(
            &mut out,
            &[match record.kind {
                PortConfigurationType::SingleEnded => 1,
                PortConfigurationType::Differential => 2,
            }],
        )?;
        append(&mut out, &[1])?; // CONFIGURED_UNVALIDATED only in F043.
        field(&mut out, record.document.as_bytes())?;
        field(&mut out, record.revision.as_bytes())?;
        number(&mut out, record.ports.len())?;
        for port in &record.ports {
            append(&mut out, &[port.number])?;
            let endpoint = match port.endpoint {
                PortEndpoint::Near => 1,
                PortEndpoint::Far => 2,
            };
            let role = match port.signal_role {
                PortSignalRole::Single => 1,
                PortSignalRole::Positive => 2,
                PortSignalRole::Negative => 3,
            };
            let direction = match port.direction {
                PortDirection::Source => 1,
                PortDirection::Load => 2,
            };
            let termination = match port.termination {
                PortTermination::Unspecified => 0,
                PortTermination::Open => 1,
                PortTermination::Matched => 2,
            };
            append(&mut out, &[endpoint, role, direction, termination])?;
            object(&mut out, &port.signal_net, ids)?;
            object(&mut out, &port.reference_net, ids)?;
            object(&mut out, &port.signal_contact, ids)?;
            object(&mut out, &port.reference_contact, ids)?;
            rational(&mut out, port.zref_ohms)?;
            append(&mut out, &port.terminal_plane.normal_x.to_le_bytes())?;
            append(&mut out, &port.terminal_plane.normal_y.to_le_bytes())?;
        }
    }
    let digest = Sha256::digest(&out);
    append(&mut out, &digest)?;
    Ok(out)
}

fn take<'a>(rest: &mut &'a [u8], len: usize) -> Result<&'a [u8]> {
    if len > rest.len() {
        return Err(invalid("F043 truncated payload"));
    }
    let (head, tail) = rest.split_at(len);
    *rest = tail;
    Ok(head)
}

fn read_number(rest: &mut &[u8]) -> Result<usize> {
    Ok(u32::from_le_bytes(
        take(rest, 4)?
            .try_into()
            .map_err(|_| invalid("F043 length"))?,
    ) as usize)
}

fn read_field<'a>(rest: &mut &'a [u8], max: usize) -> Result<&'a [u8]> {
    let len = read_number(rest)?;
    if len > max {
        return Err(invalid("F043 field limit"));
    }
    take(rest, len)
}

fn text(rest: &mut &[u8]) -> Result<String> {
    let bytes = read_field(rest, 512)?;
    String::from_utf8(bytes.to_vec()).map_err(|_| invalid("F043 provenance UTF-8"))
}

fn read_object(
    rest: &mut &[u8],
    objects: &BTreeMap<i64, boardsi_model::ObjectMeta>,
) -> Result<boardsi_model::ObjectId> {
    let row = i64::from_le_bytes(
        take(rest, 8)?
            .try_into()
            .map_err(|_| invalid("F043 object row"))?,
    );
    let id = shared::lookup(objects, row)?;
    if read_field(rest, MAX_BYTES)? != identity(&id)?.as_slice() {
        return Err(invalid("F043 full object identity mismatch"));
    }
    Ok(id)
}

fn read_rational(rest: &mut &[u8]) -> Result<Rational> {
    let numerator = i128::from_le_bytes(
        take(rest, 16)?
            .try_into()
            .map_err(|_| invalid("F043 rational numerator"))?,
    );
    let denominator = i128::from_le_bytes(
        take(rest, 16)?
            .try_into()
            .map_err(|_| invalid("F043 rational denominator"))?,
    );
    Rational::new(numerator, denominator).map_err(|_| invalid("F043 invalid rational"))
}

pub(crate) fn decode(
    payload: &[u8],
    board: &BoardModel,
    objects: &BTreeMap<i64, boardsi_model::ObjectMeta>,
) -> Result<PortConfigurations> {
    if payload.len() < MAGIC.len() + 4 + 32 || payload.len() > MAX_BYTES {
        return Err(invalid("F043 payload size"));
    }
    let (mut rest, checksum) = payload.split_at(payload.len() - 32);
    if Sha256::digest(rest).as_slice() != checksum || take(&mut rest, 8)? != MAGIC {
        return Err(invalid("F043 checksum or version"));
    }
    let count = read_number(&mut rest)?;
    if count == 0 || count > MAX_PORT_CONFIGURATIONS {
        return Err(invalid("F043 configuration count"));
    }
    let mut records = Vec::with_capacity(count);
    for _ in 0..count {
        let id = u64::from_le_bytes(
            take(&mut rest, 8)?
                .try_into()
                .map_err(|_| invalid("F043 configuration ID"))?,
        );
        let signal_definition_id = u64::from_le_bytes(
            take(&mut rest, 8)?
                .try_into()
                .map_err(|_| invalid("F043 signal definition ID"))?,
        );
        if id == 0
            || signal_definition_id == 0
            || records
                .last()
                .is_some_and(|previous: &PortConfiguration| previous.id >= id)
        {
            return Err(invalid("F043 noncanonical configuration ID"));
        }
        let kind = match take(&mut rest, 1)?[0] {
            1 => PortConfigurationType::SingleEnded,
            2 => PortConfigurationType::Differential,
            _ => return Err(invalid("F043 configuration type")),
        };
        let status = match take(&mut rest, 1)?[0] {
            1 => PortConfigurationStatus::ConfiguredUnvalidated,
            _ => return Err(invalid("F043 configuration status")),
        };
        let document = text(&mut rest)?;
        let revision = text(&mut rest)?;
        let port_count = read_number(&mut rest)?;
        let expected_count = match kind {
            PortConfigurationType::SingleEnded => 2,
            PortConfigurationType::Differential => 4,
        };
        if port_count != expected_count {
            return Err(invalid("F043 physical port count"));
        }
        let mut ports = Vec::with_capacity(port_count);
        for _ in 0..port_count {
            let number = take(&mut rest, 1)?[0];
            let endpoint = match take(&mut rest, 1)?[0] {
                1 => PortEndpoint::Near,
                2 => PortEndpoint::Far,
                _ => return Err(invalid("F043 endpoint")),
            };
            let signal_role = match take(&mut rest, 1)?[0] {
                1 => PortSignalRole::Single,
                2 => PortSignalRole::Positive,
                3 => PortSignalRole::Negative,
                _ => return Err(invalid("F043 signal role")),
            };
            let direction = match take(&mut rest, 1)?[0] {
                1 => PortDirection::Source,
                2 => PortDirection::Load,
                _ => return Err(invalid("F043 direction")),
            };
            let termination = match take(&mut rest, 1)?[0] {
                0 => PortTermination::Unspecified,
                1 => PortTermination::Open,
                2 => PortTermination::Matched,
                _ => return Err(invalid("F043 termination")),
            };
            let signal_net = read_object(&mut rest, objects)?;
            let reference_net = read_object(&mut rest, objects)?;
            let signal_contact = read_object(&mut rest, objects)?;
            let reference_contact = read_object(&mut rest, objects)?;
            let zref_ohms = read_rational(&mut rest)?;
            let normal_x = i64::from_le_bytes(
                take(&mut rest, 8)?
                    .try_into()
                    .map_err(|_| invalid("F043 plane normal X"))?,
            );
            let normal_y = i64::from_le_bytes(
                take(&mut rest, 8)?
                    .try_into()
                    .map_err(|_| invalid("F043 plane normal Y"))?,
            );
            ports.push(PhysicalPort {
                number,
                endpoint,
                signal_role,
                direction,
                termination,
                signal_net,
                reference_net,
                signal_contact,
                reference_contact,
                zref_ohms,
                terminal_plane: PortTerminalPlane { normal_x, normal_y },
            });
        }
        records.push(PortConfiguration {
            id,
            signal_definition_id,
            kind,
            ports,
            document,
            revision,
            status,
        });
    }
    if !rest.is_empty() {
        return Err(invalid("F043 trailing payload"));
    }
    PortConfigurations::from_records(board, records)
        .map_err(|_| invalid("F043 invalid port configuration"))
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn aggregate_user_extension_budget_accepts_exact_limit_and_rejects_overflow() {
        assert_eq!(
            checked_total_user_extension_bytes(0, MAX_TOTAL_USER_EXTENSION_BYTES).unwrap(),
            MAX_TOTAL_USER_EXTENSION_BYTES
        );
        assert_eq!(
            checked_total_user_extension_bytes(MAX_TOTAL_USER_EXTENSION_BYTES - 1, 1).unwrap(),
            MAX_TOTAL_USER_EXTENSION_BYTES
        );
        assert!(checked_total_user_extension_bytes(MAX_TOTAL_USER_EXTENSION_BYTES, 1).is_err());
        assert!(checked_total_user_extension_bytes(usize::MAX, 1).is_err());
    }
}
