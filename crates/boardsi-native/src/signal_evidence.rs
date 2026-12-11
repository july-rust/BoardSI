//! F042 required extension: explicit signals and ordered P/N, never physical ports.
use crate::{invalid, reference_evidence::identity, shared, Result};
use boardsi_model::{
    BoardModel, ObjectId, ObjectMeta, SignalDefinition, SignalDefinitions, SignalNets,
    MAX_SIGNAL_DEFINITIONS,
};
use sha2::{Digest, Sha256};
use std::collections::BTreeMap;

pub(crate) const NAME: &str = "org.boardsi.user.signal-definition";
pub(crate) const VERSION: i64 = 1;
pub(crate) const MAX_BYTES: usize = 4 * 1024 * 1024;
const MAGIC: &[u8; 8] = b"BSIGDEF1";

fn append(out: &mut Vec<u8>, bytes: &[u8]) -> Result<()> {
    if bytes.len() > MAX_BYTES.saturating_sub(out.len()) {
        return Err(invalid("F042 payload budget"));
    }
    out.extend_from_slice(bytes);
    Ok(())
}

fn number(out: &mut Vec<u8>, value: usize) -> Result<()> {
    let value = u32::try_from(value).map_err(|_| invalid("F042 length"))?;
    append(out, &value.to_le_bytes())
}

pub(crate) fn encode(board: &BoardModel, ids: &BTreeMap<ObjectId, i64>) -> Result<Vec<u8>> {
    let count = board.signal_definitions.iter().count();
    if count == 0 || count > MAX_SIGNAL_DEFINITIONS {
        return Err(invalid("F042 definition count"));
    }
    let mut out = MAGIC.to_vec();
    number(&mut out, count)?;
    for record in board.signal_definitions.iter() {
        append(&mut out, &record.id.to_le_bytes())?;
        let kind = match &record.nets {
            SignalNets::Single(_) => 1,
            SignalNets::Differential { .. } => 2,
        };
        append(&mut out, &[kind])?;
        for id in record.nets.iter() {
            append(&mut out, &shared::id_of(ids, id)?.to_le_bytes())?;
            let full = identity(id)?;
            number(&mut out, full.len())?;
            append(&mut out, &full)?;
        }
    }
    let digest = Sha256::digest(&out);
    append(&mut out, &digest)?;
    Ok(out)
}

fn take<'a>(rest: &mut &'a [u8], len: usize) -> Result<&'a [u8]> {
    if len > rest.len() {
        return Err(invalid("F042 truncated payload"));
    }
    let (head, tail) = rest.split_at(len);
    *rest = tail;
    Ok(head)
}

fn read_number(rest: &mut &[u8]) -> Result<usize> {
    Ok(u32::from_le_bytes(
        take(rest, 4)?
            .try_into()
            .map_err(|_| invalid("F042 length"))?,
    ) as usize)
}

fn read_net(rest: &mut &[u8], objects: &BTreeMap<i64, ObjectMeta>) -> Result<ObjectId> {
    let row = i64::from_le_bytes(
        take(rest, 8)?
            .try_into()
            .map_err(|_| invalid("F042 row key"))?,
    );
    let id = shared::lookup(objects, row)?;
    let length = read_number(rest)?;
    if take(rest, length)? != identity(&id)?.as_slice() {
        return Err(invalid("F042 full identity mismatch"));
    }
    Ok(id)
}

pub(crate) fn decode(
    payload: &[u8],
    board: &BoardModel,
    objects: &BTreeMap<i64, ObjectMeta>,
) -> Result<SignalDefinitions> {
    if payload.len() < MAGIC.len() + 4 + 32 || payload.len() > MAX_BYTES {
        return Err(invalid("F042 payload size"));
    }
    let (mut rest, checksum) = payload.split_at(payload.len() - 32);
    if Sha256::digest(rest).as_slice() != checksum || take(&mut rest, 8)? != MAGIC {
        return Err(invalid("F042 checksum or version"));
    }
    let count = read_number(&mut rest)?;
    if count == 0 || count > MAX_SIGNAL_DEFINITIONS {
        return Err(invalid("F042 definition count"));
    }
    let mut records = Vec::with_capacity(count);
    for _ in 0..count {
        let id = u64::from_le_bytes(
            take(&mut rest, 8)?
                .try_into()
                .map_err(|_| invalid("F042 definition ID"))?,
        );
        if id == 0
            || records
                .last()
                .is_some_and(|previous: &SignalDefinition| previous.id >= id)
        {
            return Err(invalid("F042 noncanonical definition ID"));
        }
        let nets = match take(&mut rest, 1)?[0] {
            1 => SignalNets::Single(read_net(&mut rest, objects)?),
            2 => SignalNets::Differential {
                positive: read_net(&mut rest, objects)?,
                negative: read_net(&mut rest, objects)?,
            },
            _ => return Err(invalid("F042 signal type")),
        };
        records.push(SignalDefinition { id, nets });
    }
    if !rest.is_empty() {
        return Err(invalid("F042 trailing payload"));
    }
    SignalDefinitions::from_records(board, records).map_err(|_| invalid("F042 invalid definition"))
}
