//! F041 required extension: exact user-selected Net identities, not physical reference proof.
//! SQLite row keys are cross-checked against a versioned, length-prefixed full identity.
use crate::{invalid, shared, Result};
use boardsi_model::{BoardModel, ObjectId, ObjectMeta, ReferenceAssignment, ReferenceAssignments};
use sha2::{Digest, Sha256};
use std::collections::BTreeMap;

pub(crate) const NAME: &str = "org.boardsi.user.reference-net-assignment";
pub(crate) const VERSION: i64 = 1;
const MAGIC: &[u8; 8] = b"BREF0001";
pub(crate) const MAX_BYTES: usize = 4 * 1024 * 1024;
const MAX_RECORDS: usize = 4096;

fn append(out: &mut Vec<u8>, bytes: &[u8]) -> Result<()> {
    if bytes.len() > MAX_BYTES.saturating_sub(out.len()) {
        return Err(invalid("F041 payload budget"));
    }
    out.extend_from_slice(bytes);
    Ok(())
}

fn number(out: &mut Vec<u8>, value: usize) -> Result<()> {
    let value = u32::try_from(value).map_err(|_| invalid("F041 length"))?;
    append(out, &value.to_le_bytes())
}

fn field(out: &mut Vec<u8>, bytes: &[u8]) -> Result<()> {
    number(out, bytes.len())?;
    append(out, bytes)
}

pub(crate) fn identity(id: &ObjectId) -> Result<Vec<u8>> {
    let mut out = Vec::new();
    let (format, other) = shared::source_name(&id.source.format);
    for value in [
        format,
        other.unwrap_or(""),
        &id.source.format_version,
        &id.source.importer_version,
        shared::kind_name(id.kind),
        &id.source_object,
        &id.part,
    ] {
        field(&mut out, value.as_bytes())?;
    }
    number(&mut out, id.source.files.len())?;
    for file in &id.source.files {
        field(&mut out, file.logical_path.as_bytes())?;
        append(&mut out, &file.sha256)?;
    }
    number(&mut out, id.source.conditions.len())?;
    for (key, value) in &id.source.conditions {
        field(&mut out, key.as_bytes())?;
        field(&mut out, value.as_bytes())?;
    }
    Ok(out)
}

pub(crate) fn encode(board: &BoardModel, ids: &BTreeMap<ObjectId, i64>) -> Result<Vec<u8>> {
    let count = board.reference_assignments.iter().count();
    if count == 0 || count > MAX_RECORDS {
        return Err(invalid("F041 assignment count"));
    }
    let mut out = MAGIC.to_vec();
    number(&mut out, count)?;
    for record in board.reference_assignments.iter() {
        let row = shared::id_of(ids, &record.net_id)?;
        append(&mut out, &row.to_le_bytes())?;
        field(&mut out, &identity(&record.net_id)?)?;
        field(&mut out, record.document.as_bytes())?;
        field(&mut out, record.revision.as_bytes())?;
    }
    let digest = Sha256::digest(&out);
    append(&mut out, &digest)?;
    Ok(out)
}

fn take<'a>(rest: &mut &'a [u8], len: usize) -> Result<&'a [u8]> {
    if len > rest.len() {
        return Err(invalid("F041 truncated payload"));
    }
    let (head, tail) = rest.split_at(len);
    *rest = tail;
    Ok(head)
}

fn read_number(rest: &mut &[u8]) -> Result<usize> {
    Ok(u32::from_le_bytes(
        take(rest, 4)?
            .try_into()
            .map_err(|_| invalid("F041 length"))?,
    ) as usize)
}

fn read_field<'a>(rest: &mut &'a [u8]) -> Result<&'a [u8]> {
    let len = read_number(rest)?;
    take(rest, len)
}

fn text(rest: &mut &[u8]) -> Result<String> {
    let bytes = read_field(rest)?;
    if bytes.len() > 512 {
        return Err(invalid("F041 provenance length"));
    }
    String::from_utf8(bytes.to_vec()).map_err(|_| invalid("F041 provenance UTF-8"))
}

pub(crate) fn decode(
    payload: &[u8],
    board: &BoardModel,
    objects: &BTreeMap<i64, ObjectMeta>,
) -> Result<ReferenceAssignments> {
    if payload.len() < MAGIC.len() + 4 + 32 || payload.len() > MAX_BYTES {
        return Err(invalid("F041 payload size"));
    }
    let (mut rest, checksum) = payload.split_at(payload.len() - 32);
    if Sha256::digest(rest).as_slice() != checksum || take(&mut rest, 8)? != MAGIC {
        return Err(invalid("F041 checksum or version"));
    }
    let count = read_number(&mut rest)?;
    if count == 0 || count > MAX_RECORDS {
        return Err(invalid("F041 assignment count"));
    }
    let mut records = Vec::with_capacity(count);
    for _ in 0..count {
        let row = i64::from_le_bytes(
            take(&mut rest, 8)?
                .try_into()
                .map_err(|_| invalid("F041 row key"))?,
        );
        let id = shared::lookup(objects, row)?;
        if read_field(&mut rest)? != identity(&id)?.as_slice() {
            return Err(invalid("F041 full identity mismatch"));
        }
        if records
            .last()
            .is_some_and(|previous: &ReferenceAssignment| previous.net_id >= id)
        {
            return Err(invalid("F041 noncanonical assignment order"));
        }
        records.push(ReferenceAssignment {
            net_id: id,
            document: text(&mut rest)?,
            revision: text(&mut rest)?,
        });
    }
    if !rest.is_empty() {
        return Err(invalid("F041 trailing payload"));
    }
    ReferenceAssignments::from_records(board, records)
        .map_err(|_| invalid("F041 invalid assignment"))
}
