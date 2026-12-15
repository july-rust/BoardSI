//! Only after a complete SQLite and Canonical validation is a board returned.
use crate::gerber_evidence::{GerberDrillEvidence, EXT_NAME, EXT_VERSION};
use crate::recovery::{recover_owned_staging, StageOwner};
use crate::{invalid, NativeError, Result};
use crate::{read, write};
use boardsi_model::BoardModel;
use rusqlite::params;
use rusqlite::{limits::Limit, Connection, OpenFlags};
use sha2::{Digest, Sha256};
use std::fs::{self, File, OpenOptions};
use std::io::Read;
use std::path::Path;
use std::sync::atomic::{AtomicU64, Ordering};
use std::time::{SystemTime, UNIX_EPOCH};

const MAX_FILE: u64 = 512 * 1024 * 1024;
const APP_ID: i64 = 0x42534931;
const DDL: &str = include_str!("../../../schemas/bsi/v1.sql");
pub struct LoadedBoard {
    pub(crate) model: BoardModel,
    /// Unknown optional or source-verified evidence must not be lost by native Save As.
    pub(crate) read_only: bool,
    pub(crate) drill_evidence: Option<GerberDrillEvidence>,
}
impl LoadedBoard {
    pub fn model(&self) -> &BoardModel {
        &self.model
    }
    pub fn drill_evidence(&self) -> Option<&GerberDrillEvidence> {
        self.drill_evidence.as_ref()
    }
    pub fn is_read_only(&self) -> bool {
        self.read_only
    }
    /// The safe Save As entry point for any file loaded through Native Reader.
    pub fn save_as(&self, path: impl AsRef<Path>) -> Result<()> {
        if self.read_only {
            return Err(NativeError::UnsupportedRequired);
        }
        save_with_drill_evidence_guarded(path, &self.model, self.drill_evidence.as_ref(), || Ok(()))
    }
    /// F036: consume the loaded snapshot without cloning or discarding its
    /// known required extension. The caller must preserve the returned evidence.
    pub fn into_editable_with_drill_evidence(
        self,
    ) -> Result<(BoardModel, Option<GerberDrillEvidence>)> {
        if self.read_only {
            return Err(NativeError::UnsupportedRequired);
        }
        Ok((self.model, self.drill_evidence))
    }
    pub fn into_editable(self) -> Result<BoardModel> {
        if self.read_only || self.drill_evidence.is_some() {
            // A plain BoardModel cannot carry the required F_008 evidence.
            return Err(NativeError::UnsupportedRequired);
        }
        Ok(self.model)
    }
}
static UUID_SEQUENCE: AtomicU64 = AtomicU64::new(0);

pub(crate) fn uuid() -> String {
    let now = SystemTime::now()
        .duration_since(UNIX_EPOCH)
        .unwrap_or_default();
    let sequence = UUID_SEQUENCE.fetch_add(1, Ordering::Relaxed);
    uuid_from_parts(now.as_nanos(), std::process::id(), sequence)
}

fn uuid_from_parts(now_nanos: u128, process_id: u32, sequence: u64) -> String {
    let mut hasher = Sha256::new();
    hasher.update(now_nanos.to_le_bytes());
    hasher.update(process_id.to_le_bytes());
    hasher.update(sequence.to_le_bytes());
    let mut bytes: [u8; 16] = hasher.finalize()[..16].try_into().expect("length");
    bytes[6] = (bytes[6] & 0x0f) | 0x40;
    bytes[8] = (bytes[8] & 0x3f) | 0x80;
    format!(
        "{:08x}-{:04x}-{:04x}-{:04x}-{:012x}",
        u32::from_be_bytes(bytes[..4].try_into().expect("length")),
        u16::from_be_bytes(bytes[4..6].try_into().expect("length")),
        u16::from_be_bytes(bytes[6..8].try_into().expect("length")),
        u16::from_be_bytes(bytes[8..10].try_into().expect("length")),
        (u64::from_be_bytes([
            0, 0, bytes[10], bytes[11], bytes[12], bytes[13], bytes[14], bytes[15]
        ]))
    )
}
fn preflight(path: &Path) -> Result<()> {
    let meta = fs::metadata(path)?;
    if !meta.is_file() || meta.len() < 100 || meta.len() > MAX_FILE {
        return Err(invalid("file budget/type"));
    }
    let mut f = File::open(path)?;
    let mut hdr = [0u8; 100];
    f.read_exact(&mut hdr)?;
    check_header(&hdr)?;
    reject_sidecars(path, &["-wal", "-shm"])
}

fn check_header(hdr: &[u8]) -> Result<()> {
    if hdr.len() < 100 {
        return Err(invalid("file header"));
    }
    if &hdr[..16] != b"SQLite format 3\0" {
        return Err(NativeError::NotNative);
    }
    if u32::from_be_bytes(hdr[68..72].try_into().expect("length")) != APP_ID as u32 {
        return Err(NativeError::NotNative);
    }
    // v1 is a completed single-file snapshot (F_002 journal_mode=DELETE).
    // SQLite header bytes 18/19 = 2 declare WAL write/read mode: its content
    // can change without changing main-file SHA. Reject rather than flatten
    // an untracked WAL transaction into a different accepted snapshot.
    if hdr[18] != 1 || hdr[19] != 1 {
        return Err(invalid("WAL/unsupported journal mode"));
    }
    Ok(())
}

// Refuse sidecars, including symlinks, even if their target is absent.
fn reject_sidecars(path: &Path, suffixes: &[&str]) -> Result<()> {
    for &suffix in suffixes {
        let mut name = path.as_os_str().to_os_string();
        name.push(suffix);
        match fs::symlink_metadata(std::path::PathBuf::from(name)) {
            Ok(_) => {
                return Err(invalid(if suffix == "-journal" {
                    "external rollback journal"
                } else {
                    "external WAL sidecar"
                }))
            }
            Err(e) if e.kind() == std::io::ErrorKind::NotFound => {}
            Err(e) => return Err(e.into()),
        }
    }
    Ok(())
}

/// SQLite 3.37+ runtime guardrails: apply before reading any untrusted row/blob.
fn restrict_connection(conn: &Connection) {
    let _ = conn.set_limit(Limit::SQLITE_LIMIT_LENGTH, 64 * 1024 * 1024 + 8192);
    let _ = conn.set_limit(Limit::SQLITE_LIMIT_SQL_LENGTH, 1024 * 1024);
    let _ = conn.set_limit(Limit::SQLITE_LIMIT_COLUMN, 128);
    let _ = conn.set_limit(Limit::SQLITE_LIMIT_ATTACHED, 0);
}
/// The published v1 DDL is immutable: extra tables, columns, indexes or
/// triggers without a physical user_version bump must never be discarded.
fn schema_objects(conn: &Connection) -> Result<Vec<(String, String, Option<String>)>> {
    let mut stmt = conn.prepare(
        "SELECT type,name,sql FROM sqlite_master \
         WHERE substr(name,1,7) != 'sqlite_' ORDER BY type,name",
    )?;
    let mut rows = stmt.query([])?;
    let mut objects = Vec::new();
    while let Some(row) = rows.next()? {
        if objects.len() >= 128 {
            return Err(invalid("SQLite schema object budget"));
        }
        // Git checkout may use CRLF on Windows and LF on Unix. Preserve exact
        // schema tokens and constraints; normalize only the platform EOL bytes.
        let sql: Option<String> = row.get(2)?;
        objects.push((
            row.get(0)?,
            row.get(1)?,
            sql.map(|v| v.replace("\r\n", "\n")),
        ));
    }
    Ok(objects)
}
fn check_v1_schema(conn: &Connection) -> Result<()> {
    let reference = Connection::open_in_memory()?;
    reference.execute_batch(DDL)?;
    if schema_objects(conn)? != schema_objects(&reference)? {
        return Err(invalid("unversioned SQLite v1 schema change"));
    }
    Ok(())
}

fn check_db(conn: &Connection) -> Result<()> {
    let app: i64 = conn.pragma_query_value(None, "application_id", |r| r.get(0))?;
    if app != APP_ID {
        return Err(NativeError::NotNative);
    }
    let version: i64 = conn.pragma_query_value(None, "user_version", |r| r.get(0))?;
    if version > 1 {
        return Err(NativeError::FutureSchema);
    }
    if version != 1 {
        return Err(invalid("schema version"));
    }
    check_v1_schema(conn)?;
    let integrity: String = conn.query_row("PRAGMA integrity_check", [], |r| r.get(0))?;
    if integrity != "ok" {
        return Err(invalid("SQLite integrity"));
    }
    let fk_count: i64 =
        conn.query_row("SELECT COUNT(*) FROM pragma_foreign_key_check", [], |r| {
            r.get(0)
        })?;
    if fk_count != 0 {
        return Err(invalid("SQLite foreign key"));
    }
    Ok(())
}
fn checked_connection(path: &Path) -> Result<Connection> {
    preflight(path)?;
    let conn = Connection::open_with_flags(
        path,
        OpenFlags::SQLITE_OPEN_READ_ONLY | OpenFlags::SQLITE_OPEN_NO_MUTEX,
    )?;
    configure_read_connection(&conn)?;
    check_db(&conn)?;
    Ok(conn)
}

fn configure_read_connection(conn: &Connection) -> Result<()> {
    restrict_connection(conn);
    conn.pragma_update(None, "trusted_schema", "OFF")?;
    conn.pragma_update(None, "foreign_keys", "ON")?;
    conn.busy_timeout(std::time::Duration::from_secs(3))?;
    // Bounded per-connection page cache for read-only validation. The same
    // integrity, foreign-key, schema and canonical checks still run in full.
    conn.pragma_update(None, "cache_size", -16_384)?;
    Ok(())
}
pub fn load(path: impl AsRef<Path>) -> Result<LoadedBoard> {
    let conn = checked_connection(path.as_ref())?;
    read::read_board(&conn)
}

// F048: the exact bytes hashed are the same private image SQLite decodes.
// No file path is reopened by SQLite and no user-file write is performed.
pub(crate) fn load_bound(path: &Path) -> Result<(LoadedBoard, [u8; 32])> {
    load_bound_with(path, || Ok(()))
}

fn load_bound_with(
    path: &Path,
    after_capture: impl FnOnce() -> Result<()>,
) -> Result<(LoadedBoard, [u8; 32])> {
    use rusqlite::{ffi, serialize::OwnedData, DatabaseName};
    use std::ptr::NonNull;

    // Resolve aliases before checking companion files: a journal belongs to
    // the actual database, not necessarily the caller's symlink spelling.
    let resolved = fs::canonicalize(path)?;
    preflight(&resolved)?;
    reject_sidecars(&resolved, &["-journal"])?;
    let mut source = File::open(&resolved)?;
    let metadata = source.metadata()?;
    let len = metadata.len();
    if !metadata.is_file() || !(100..=MAX_FILE).contains(&len) {
        return Err(invalid("file budget/type"));
    }
    let size = len as usize;
    let mut conn = Connection::open_in_memory()?;

    // Allocate once with SQLite's allocator, which OwnedData must use.
    // MAX_FILE is below i32::MAX, so the conversion is lossless.
    let ptr = NonNull::new(unsafe { ffi::sqlite3_malloc(size as i32) }.cast::<u8>())
        .ok_or_else(|| invalid("native image allocation failed"))?;
    // SAFETY: ptr is a live SQLite allocation of exactly size bytes. Initialize
    // before constructing a Rust slice; OwnedData frees it on every early exit.
    let data = unsafe { OwnedData::from_raw_nonnull(ptr, size) };
    let digest: [u8; 32] = {
        let image = unsafe {
            std::ptr::write_bytes(ptr.as_ptr(), 0, size);
            std::slice::from_raw_parts_mut(ptr.as_ptr(), size)
        };
        source.read_exact(image)?;
        if source.read(&mut [0u8; 1])? != 0 || source.metadata()?.len() != len {
            return Err(NativeError::SourceChanged);
        }
        check_header(image)?;
        Sha256::digest(image).into()
    };
    drop(source);

    // This private hook permits deterministic replacement/sidecar tests.
    after_capture()?;
    conn.deserialize(DatabaseName::Main, data, true)?;
    configure_read_connection(&conn)?;
    conn.pragma_update(None, "query_only", "ON")?;
    check_db(&conn)?;
    let loaded = read::read_board(&conn)?;

    // Reject observed source changes, including path replacement, before
    // publication. The SHA/BoardModel binding itself does not rely on this
    // second read: both came from the single private immutable image.
    if fs::canonicalize(path)? != resolved {
        return Err(NativeError::SourceChanged);
    }
    confirm_bound_source(&resolved, len, &digest)?;
    if fs::canonicalize(path)? != resolved {
        return Err(NativeError::SourceChanged);
    }
    Ok((loaded, digest))
}

fn confirm_bound_source(path: &Path, len: u64, digest: &[u8; 32]) -> Result<()> {
    preflight(path)?;
    reject_sidecars(path, &["-journal"])?;
    let mut file = File::open(path)?;
    let metadata = file.metadata()?;
    if !metadata.is_file() || metadata.len() != len {
        return Err(NativeError::SourceChanged);
    }
    let mut hasher = Sha256::new();
    let mut remaining = len;
    let mut chunk = [0u8; 64 * 1024];
    while remaining != 0 {
        let count = remaining.min(chunk.len() as u64) as usize;
        file.read_exact(&mut chunk[..count])?;
        hasher.update(&chunk[..count]);
        remaining -= count as u64;
    }
    if file.read(&mut [0u8; 1])? != 0 || file.metadata()?.len() != len {
        return Err(NativeError::SourceChanged);
    }
    let actual: [u8; 32] = hasher.finalize().into();
    if &actual != digest {
        return Err(NativeError::SourceChanged);
    }
    reject_sidecars(path, &["-wal", "-shm", "-journal"])?;
    Ok(())
}

/// Qualification-only failpoint: compiled out of normal application builds.
/// Parent CI process can inspect a fully validated staging DB, then terminate
/// this child before the sole destination replacement operation.
#[cfg(feature = "f003-qualification")]
fn qualification_before_replace() -> Result<()> {
    let Ok(mode) = std::env::var("BOARDSI_F003_QUAL_MODE") else {
        return Ok(());
    };
    if mode != "pause" && mode != "fail" && mode != "pause-until-resume" {
        return Ok(());
    }
    let marker = std::env::var_os("BOARDSI_F003_QUAL_MARKER")
        .ok_or_else(|| invalid("qualification marker missing"))?;
    fs::write(&marker, b"validated-before-replace")?;
    if mode == "fail" {
        return Err(std::io::Error::new(
            std::io::ErrorKind::Other,
            "F003 qualification injected I/O failure before replace",
        )
        .into());
    }
    if mode == "pause-until-resume" {
        // Test-only deterministic source mutation between staging and
        // pre-publication validation. Never enabled in production builds.
        let resume = Path::new(&marker).with_extension("resume");
        // Bounded CI handshake, not a product latency criterion.
        let deadline = std::time::Instant::now() + std::time::Duration::from_secs(60);
        while std::time::Instant::now() < deadline {
            if resume.is_file() {
                return Ok(());
            }
            std::thread::sleep(std::time::Duration::from_millis(20));
        }
        return Err(invalid("qualification resume timeout"));
    }
    loop {
        std::thread::park_timeout(std::time::Duration::from_millis(100));
    }
}

#[cfg(feature = "f003-qualification")]
fn qualification_during_transaction() -> Result<()> {
    if std::env::var("BOARDSI_F003_QUAL_MODE").ok().as_deref() != Some("pause-transaction") {
        return Ok(());
    }
    let marker = std::env::var_os("BOARDSI_F003_QUAL_MARKER")
        .ok_or_else(|| invalid("qualification marker missing"))?;
    fs::write(marker, b"sqlite-transaction-open")?;
    loop {
        std::thread::park_timeout(std::time::Duration::from_millis(100));
    }
}

fn replace(staging: &Path, dest: &Path) -> Result<()> {
    if dest.exists() {
        #[cfg(windows)]
        {
            use std::os::windows::ffi::OsStrExt;
            #[link(name = "Kernel32")]
            extern "system" {
                fn ReplaceFileW(
                    replaced: *const u16,
                    replacement: *const u16,
                    backup: *const u16,
                    flags: u32,
                    exclude: *const core::ffi::c_void,
                    reserved: *const core::ffi::c_void,
                ) -> i32;
            }
            let dst: Vec<u16> = dest.as_os_str().encode_wide().chain(Some(0)).collect();
            let src: Vec<u16> = staging.as_os_str().encode_wide().chain(Some(0)).collect();
            let ok = unsafe {
                ReplaceFileW(
                    dst.as_ptr(),
                    src.as_ptr(),
                    std::ptr::null(),
                    0,
                    std::ptr::null(),
                    std::ptr::null(),
                )
            };
            if ok == 0 {
                return Err(std::io::Error::last_os_error().into());
            }
        }
        #[cfg(not(windows))]
        fs::rename(staging, dest)?;
    } else {
        fs::rename(staging, dest)?;
    }
    #[cfg(unix)]
    {
        let parent = dest
            .parent()
            .filter(|p| !p.as_os_str().is_empty())
            .unwrap_or_else(|| Path::new("."));
        File::open(parent)?.sync_all()?;
    }
    Ok(())
}
/// Preserve existing native Save semantics with no external source dependency.
pub fn save(path: impl AsRef<Path>, board: &BoardModel) -> Result<()> {
    save_guarded(path, board, || Ok(()))
}

/// F_005: caller-supplied source consistency check happens *after* SQLite
/// staging, durability sync, independent reload and fault-injection pause,
/// immediately before publishing the new file over the last valid design.
/// A failing callback leaves the prior destination untouched.
pub fn save_guarded(
    path: impl AsRef<Path>,
    board: &BoardModel,
    pre_publish: impl FnOnce() -> Result<()>,
) -> Result<()> {
    save_with_drill_evidence_guarded(path, board, None, pre_publish)
}

/// F_008: preserve typed required drill evidence on Native save and Save As.
pub fn save_with_drill_evidence_guarded(
    path: impl AsRef<Path>,
    board: &BoardModel,
    drill_evidence: Option<&GerberDrillEvidence>,
    pre_publish: impl FnOnce() -> Result<()>,
) -> Result<()> {
    save_impl(path.as_ref(), board, drill_evidence, pre_publish, false)
}

/// F036: only a newly created destination is allowed. Atomic hard-link publication
/// fails rather than replacing a path created concurrently. The stage is in the
/// same directory; unsupported filesystems fail closed.
pub fn save_new_with_drill_evidence_guarded(
    path: impl AsRef<Path>,
    board: &BoardModel,
    drill_evidence: Option<&GerberDrillEvidence>,
    pre_publish: impl FnOnce() -> Result<()>,
) -> Result<()> {
    save_impl(path.as_ref(), board, drill_evidence, pre_publish, true)
}
fn save_impl(
    path: &Path,
    board: &BoardModel,
    drill_evidence: Option<&GerberDrillEvidence>,
    pre_publish: impl FnOnce() -> Result<()>,
    new_only: bool,
) -> Result<()> {
    if let Some(evidence) = drill_evidence {
        evidence.check(board)?;
    }
    // A loaded read-only document must never be re-serialized to another path:
    // the Canonical model cannot carry unknown optional payloads or SHA attestations.
    if board.persistence_read_only {
        return Err(NativeError::UnsupportedRequired);
    }
    let dest = path;
    if dest.extension().and_then(|x| x.to_str()) != Some("bsi") {
        return Err(invalid(".bsi extension required"));
    }
    let parent = dest
        .parent()
        .filter(|x| !x.as_os_str().is_empty())
        .unwrap_or_else(|| Path::new("."));
    if !parent.is_dir() {
        return Err(invalid("destination directory"));
    }
    if dest.is_dir() {
        return Err(invalid("destination is directory"));
    }
    if new_only {
        match fs::symlink_metadata(dest) {
            Err(e) if e.kind() == std::io::ErrorKind::NotFound => {}
            Err(e) => return Err(e.into()),
            Ok(_) => return Err(invalid("F036 destination must be new")),
        }
    }
    // Recover only previously abandoned, independently locked staging pairs.
    recover_owned_staging(parent)?;
    // Never destroy an existing file with unpreservable optional extensions,
    // unsupported source verification claims, future schema or corruption.
    if dest.exists() {
        let existing = load(dest)?;
        if existing.read_only
            || (existing.drill_evidence.is_some() && drill_evidence.is_none())
            || (!existing.model.reference_assignments.is_empty()
                && existing.model.reference_assignments != board.reference_assignments)
            || (!existing.model.signal_definitions.is_empty()
                && existing.model.signal_definitions != board.signal_definitions)
        {
            // Never overwrite a file with unpreservable manufacturing evidence
            // or different user reference assignments. Reference edits use new-only Save As.
            return Err(NativeError::UnsupportedRequired);
        }
    }
    // Do not create a truncated destination. Acquire exclusive stage file first.
    let mut stage = None;
    for nonce in 0..16u32 {
        let temp = parent.join(format!(
            ".bsi-staging-{}-{}-{}",
            std::process::id(),
            uuid(),
            nonce
        ));
        match OpenOptions::new().write(true).create_new(true).open(&temp) {
            Ok(_) => {
                stage = Some(temp);
                break;
            }
            Err(e) if e.kind() == std::io::ErrorKind::AlreadyExists => continue,
            Err(e) => return Err(e.into()),
        }
    }
    let stage = stage.ok_or_else(|| invalid("staging name collision"))?;
    let owner = match StageOwner::acquire(&stage) {
        Ok(owner) => owner,
        Err(e) => {
            let _ = fs::remove_file(&stage);
            return Err(e.into());
        }
    };
    let result = (|| -> Result<()> {
        let mut conn = Connection::open(&stage)?;
        restrict_connection(&conn);
        conn.execute_batch(DDL)?;
        conn.pragma_update(None, "max_page_count", 131072i64)?;
        conn.pragma_update(None, "synchronous", "FULL")?;
        let tx = conn.transaction()?;
        write::write_board(&tx, board, &uuid())?;
        if let Some(evidence) = drill_evidence {
            let payload = evidence.encode(board)?;
            tx.execute("INSERT INTO extensions(extension_name,extension_version,required,payload) VALUES(?,?,1,?)",
                params![EXT_NAME, EXT_VERSION, payload])?;
        }
        #[cfg(feature = "f003-qualification")]
        qualification_during_transaction()?;
        tx.commit()?;
        check_db(&conn)?;
        conn.close().map_err(|(_, e)| NativeError::Sql(e))?;
        OpenOptions::new().write(true).open(&stage)?.sync_all()?;
        if fs::metadata(&stage)?.len() > MAX_FILE {
            return Err(invalid("output file exceeds limit"));
        }
        // Fully independent read verifies byte grammar, object graph and semantic invariants.
        let restored = load(&stage)?;
        if restored.read_only
            || restored.drill_evidence.as_ref() != drill_evidence
            || !crate::same_semantics(&restored.model, board)
        {
            return Err(invalid("native round-trip semantics mismatch"));
        }
        #[cfg(feature = "f003-qualification")]
        qualification_before_replace()?;
        pre_publish()?;
        if new_only {
            fs::hard_link(&stage, dest)?;
            #[cfg(unix)]
            File::open(parent)?.sync_all()?;
            Ok(())
        } else {
            replace(&stage, dest)
        }
    })();
    drop(owner); // Removes the unused stage and releases/removes its marker.
    result
}

#[cfg(test)]
mod f048_tests {
    use super::*;
    use boardsi_model::BoardKind;
    use std::collections::HashSet;
    use std::sync::{Arc, Barrier};
    use std::thread;

    #[test]
    fn uuid_distinguishes_calls_with_identical_time_and_pid() {
        let first = uuid_from_parts(42, 7, 0);
        let second = uuid_from_parts(42, 7, 1);
        assert_ne!(first, second);
        assert_eq!(first.len(), 36);
        assert_eq!(&first[14..15], "4");
        assert!(matches!(&first[19..20], "8" | "9" | "a" | "b"));
    }

    #[test]
    fn uuid_is_distinct_across_concurrent_callers() {
        const THREADS: usize = 8;
        const CALLS: usize = 128;
        let barrier = Arc::new(Barrier::new(THREADS));
        let handles: Vec<_> = (0..THREADS)
            .map(|_| {
                let barrier = Arc::clone(&barrier);
                thread::spawn(move || {
                    barrier.wait();
                    (0..CALLS).map(|_| uuid()).collect::<Vec<_>>()
                })
            })
            .collect();
        let mut seen = HashSet::new();
        for handle in handles {
            for value in handle.join().unwrap() {
                assert!(seen.insert(value), "duplicate UUID");
            }
        }
        assert_eq!(seen.len(), THREADS * CALLS);
    }

    #[test]
    fn bound_image_matches_file_and_rejects_deterministic_replacement() {
        let dir = std::env::temp_dir().join(format!("boardsi-f048-{}", uuid()));
        fs::create_dir(&dir).unwrap();
        let path = dir.join("source.bsi");
        let replacement = dir.join("replacement.bsi");
        save(&path, &BoardModel::empty(BoardKind::Pcb)).unwrap();
        save(&replacement, &BoardModel::empty(BoardKind::BgaSubstrate)).unwrap();
        let original = fs::read(&path).unwrap();
        let expected: [u8; 32] = Sha256::digest(&original).into();
        let (loaded, digest) = load_bound(&path).unwrap();
        assert_eq!(digest, expected);
        assert_eq!(loaded.model().kind, BoardKind::Pcb);
        assert_eq!(fs::read(&path).unwrap(), original);

        let result = load_bound_with(&path, || {
            fs::remove_file(&path)?;
            fs::copy(&replacement, &path)?;
            Ok(())
        });
        assert!(matches!(result, Err(NativeError::SourceChanged)));
        assert_eq!(fs::read(&path).unwrap(), fs::read(&replacement).unwrap());
        fs::remove_dir_all(dir).unwrap();
    }

    #[test]
    fn bound_image_rejects_sidecars_and_preserves_source() {
        let dir = std::env::temp_dir().join(format!("boardsi-f048-{}", uuid()));
        fs::create_dir(&dir).unwrap();
        let path = dir.join("source.bsi");
        save(&path, &BoardModel::empty(BoardKind::Pcb)).unwrap();
        let original = fs::read(&path).unwrap();
        for suffix in ["-journal", "-wal", "-shm"] {
            let sidecar = dir.join(format!("source.bsi{suffix}"));
            fs::write(&sidecar, b"sidecar").unwrap();
            assert!(load_bound(&path).is_err());
            fs::remove_file(sidecar).unwrap();
        }
        assert_eq!(fs::read(&path).unwrap(), original);
        let bad = dir.join("bad.bsi");
        fs::write(&bad, vec![0u8; 100]).unwrap();
        assert!(load_bound(&bad).is_err());
        assert!(load_bound(&dir.join("missing.bsi")).is_err());
        fs::remove_dir_all(dir).unwrap();
    }
}
