//! F_013 read-only Native session, bounded NDJSON and full ObjectId lookup.
use boardsi_model::{BoardModel, ObjectId, ObjectKind};
use serde_json::{json, Value};
use std::{
    collections::BTreeMap,
    ffi::OsString,
    fs,
    io::{self, BufRead, Read, Write},
    path::Path,
    time::SystemTime,
};

// F034: Windows x64 qualification only; raw counter ticks share the OS clock.
#[cfg(all(
    feature = "f0031-qualification",
    target_os = "windows",
    target_arch = "x86_64"
))]
mod f034 {
    #[link(name = "kernel32")]
    extern "system" {
        fn QueryPerformanceCounter(value: *mut i64) -> i32;
        fn QueryPerformanceFrequency(value: *mut i64) -> i32;
    }
    pub(super) fn counter() -> i64 {
        let mut n = 0;
        // The API writes one LARGE_INTEGER; zero signals failure in the receipt.
        if unsafe { QueryPerformanceCounter(&mut n) } == 0 {
            0
        } else {
            n
        }
    }
    pub(super) fn frequency() -> i64 {
        let mut n = 0;
        if unsafe { QueryPerformanceFrequency(&mut n) } == 0 {
            0
        } else {
            n
        }
    }
}

const MAX_REQUEST: usize = 20_000;
const MAX_RESPONSE: usize = 60_000;
const MAX_INDEX: usize = 1_000_000;
const MAX_MEMBERSHIPS: usize = 2_000_000;
// F_014: keep search input and response envelope independently bounded.
const MAX_NET_QUERY: usize = 512;
const NET_SEARCH_ROW_BUDGET: usize = 52_000;

fn net_search_range<'a, 'b>(
    names: &'a [(&'b str, usize)],
    query: &str,
    exact: bool,
) -> &'a [(&'b str, usize)] {
    if exact {
        let start = names.partition_point(|(name, _)| *name < query);
        let end = names.partition_point(|(name, _)| *name <= query);
        &names[start..end]
    } else {
        names
    }
}

fn net_name_matches(name: &str, query: &str, exact: bool) -> bool {
    if exact {
        name == query
    } else {
        name.contains(query)
    }
}
type Membership<'a> = (&'static str, usize, &'a ObjectId, &'static str);
const PROTOCOL: &str = "BSI_NATIVE_SESSION_V1";

fn token(value: &str, size: usize) -> bool {
    value.len() == size && value.bytes().all(|b| b.is_ascii_hexdigit())
}

// The model remains owned by LoadedBoard. Index keys borrow canonical IDs;
// no geometry or provenance is copied into the index.
struct ObjectIndex<'a> {
    board: &'a BoardModel,
    entries: super::f012_inspection::ObjectPositions<'a>,
    net_names: Vec<(&'a str, usize)>,
    nets: BTreeMap<&'a ObjectId, Vec<Membership<'a>>>,
    layers: BTreeMap<&'a ObjectId, Vec<Membership<'a>>>,
}
impl<'a> ObjectIndex<'a> {
    fn build(board: &'a BoardModel) -> Result<Self, String> {
        let mut entries = BTreeMap::new();
        macro_rules! add {
            ($category:literal, $items:expr) => {
                for (i, object) in $items.iter().enumerate() {
                    if entries.len() >= MAX_INDEX
                        || entries.insert(&object.meta.id, ($category, i)).is_some()
                    {
                        return Err("BSI_F013_INDEX_LIMIT_OR_DUPLICATE".into());
                    }
                }
            };
        }
        add!("frames", board.frames);
        add!("layers", board.stackup.layers);
        add!("materials", board.materials);
        add!("nets", board.nets);
        add!("components", board.components);
        add!("pins", board.pins);
        add!("traces", board.traces);
        add!("arcs", board.arcs);
        add!("areas", board.areas);
        add!("padstacks", board.padstacks);
        add!("pads", board.pads);
        add!("vias", board.vias);
        add!("drills", board.drills);
        add!("outlines", board.outlines);
        add!("connectivity-nodes", board.connectivity.nodes);
        let mut nets = BTreeMap::new();
        let mut layers = BTreeMap::new();
        let mut memberships = 0usize;
        // Each entry records a stored reference, not inferred connectivity.
        let mut add_member = |map: &mut BTreeMap<&'a ObjectId, Vec<Membership<'a>>>,
                              parent: &'a ObjectId,
                              member: Membership<'a>|
         -> Result<(), String> {
            if memberships >= MAX_MEMBERSHIPS {
                return Err("BSI_F013_MEMBERSHIP_LIMIT".into());
            }
            memberships += 1;
            map.entry(parent).or_default().push(member);
            Ok(())
        };
        macro_rules! net_members {
            ($category:literal, $items:expr) => {
                for (i, object) in $items.iter().enumerate() {
                    if let Some(net) = &object.net {
                        add_member(
                            &mut nets,
                            net,
                            ($category, i, &object.meta.id, "stored_net"),
                        )?;
                    }
                }
            };
        }
        macro_rules! layer_members {
            ($category:literal, $items:expr) => {
                for (i, object) in $items.iter().enumerate() {
                    add_member(
                        &mut layers,
                        &object.layer,
                        ($category, i, &object.meta.id, "stored_layer"),
                    )?;
                }
            };
        }
        net_members!("traces", board.traces);
        net_members!("arcs", board.arcs);
        net_members!("areas", board.areas);
        net_members!("pads", board.pads);
        net_members!("vias", board.vias);
        net_members!("pins", board.pins);
        layer_members!("traces", board.traces);
        layer_members!("arcs", board.arcs);
        layer_members!("areas", board.areas);
        for (i, object) in board.vias.iter().enumerate() {
            for layer in &object.connected_layers {
                add_member(
                    &mut layers,
                    layer,
                    ("vias", i, &object.meta.id, "stored_connected_layer"),
                )?;
            }
        }
        // Padstack layer entries are not claims about copper contact.
        for (i, object) in board.padstacks.iter().enumerate() {
            for entry in &object.entries {
                add_member(
                    &mut layers,
                    &entry.layer,
                    ("padstacks", i, &object.meta.id, "stored_padstack_entry"),
                )?;
            }
        }
        for (i, object) in board.pads.iter().enumerate() {
            let (_, stack_index) = entries
                .get(&object.padstack)
                .ok_or("BSI_F013_PADSTACK_REFERENCE")?;
            let stack = board
                .padstacks
                .get(*stack_index)
                .ok_or("BSI_F013_PADSTACK_REFERENCE")?;
            if stack.meta.id != object.padstack {
                return Err("BSI_F013_PADSTACK_REFERENCE".into());
            }
            for entry in &stack.entries {
                add_member(
                    &mut layers,
                    &entry.layer,
                    ("pads", i, &object.meta.id, "stored_padstack_entry"),
                )?;
            }
        }
        // Borrow the stored names; ordering is deterministic even for duplicates.
        let mut net_names: Vec<_> = board
            .nets
            .iter()
            .enumerate()
            .map(|(i, net)| (net.name.as_str(), i))
            .collect();
        net_names.sort_unstable();
        Ok(Self {
            board,
            entries,
            net_names,
            nets,
            layers,
        })
    }

    fn net_search_page(
        &self,
        query: &str,
        mode: &str,
        offset: usize,
        limit: usize,
    ) -> Result<(usize, Vec<Value>), String> {
        if query.is_empty() || query.len() > MAX_NET_QUERY || !(1..=128).contains(&limit) {
            return Err("BSI_F014_SEARCH_LIMIT".into());
        }
        let exact = match mode {
            "exact" => true,
            "partial" => false,
            _ => return Err("BSI_F014_SEARCH_MODE".into()),
        };
        let mut rows = Vec::new();
        let mut used = 0usize;
        let mut total = 0usize;
        let mut page_full = false;
        for &(name, position) in net_search_range(&self.net_names, query, exact) {
            if !net_name_matches(name, query, exact) {
                continue;
            }
            if total >= offset && rows.len() < limit && !page_full {
                let net = &self.board.nets[position];
                let row = json!({
                    "name": name,
                    "reference": super::f012_inspection::artwork_ref(
                        self.board, "nets", position, &net.meta.id
                    ),
                    "basis": "stored_net_name",
                    "reference_assigned": self.board.reference_assignments.contains(&net.meta.id),
                    "physical_contact": "NOT_VERIFIED"
                });
                let size = row.to_string().len() + 1;
                if size > 32_000 {
                    return Err("BSI_F014_SEARCH_ROW_LIMIT".into());
                }
                if used + size > NET_SEARCH_ROW_BUDGET {
                    // Do not skip an oversized next row and accidentally lose it.
                    page_full = true;
                } else {
                    used += size;
                    rows.push(row);
                }
            }
            total += 1;
        }
        if offset > total || (offset < total && rows.is_empty()) {
            return Err("BSI_F014_SEARCH_OFFSET".into());
        }
        Ok((total, rows))
    }

    fn member_page(
        &self,
        category: &str,
        offset: usize,
        limit: usize,
    ) -> Result<Option<(usize, Vec<Value>)>, String> {
        let Some((section, raw)) = category.split_once(':') else {
            return Ok(None);
        };
        if !matches!(section, "net-members" | "layer-members") {
            return Ok(None);
        }
        let parent = raw.parse::<usize>().map_err(|_| "BSI_F013_PARENT")?;
        let (map, identity) = if section == "net-members" {
            (
                &self.nets,
                &self
                    .board
                    .nets
                    .get(parent)
                    .ok_or("BSI_F013_PARENT")?
                    .meta
                    .id,
            )
        } else {
            (
                &self.layers,
                &self
                    .board
                    .stackup
                    .layers
                    .get(parent)
                    .ok_or("BSI_F013_PARENT")?
                    .meta
                    .id,
            )
        };
        let members = map.get(identity).map_or(&[][..], Vec::as_slice);
        if offset > members.len() || !(1..=128).contains(&limit) {
            return Err("BSI_F013_MEMBER_PAGE".into());
        }
        let mut used = 0;
        let mut rows = Vec::new();
        for (category, index, id, basis) in members.iter().skip(offset).take(limit) {
            let reference = super::f012_inspection::artwork_ref(self.board, category, *index, id);
            let row =
                json!({"reference":reference,"basis":basis,"physical_contact":"NOT_VERIFIED"});
            let size = row.to_string().len() + 1;
            if size > 32_000 {
                return Err("BSI_F013_ROW_LIMIT".into());
            }
            if used + size > MAX_RESPONSE - 2048 {
                break;
            }
            used += size;
            rows.push(row);
        }
        Ok(Some((members.len(), rows)))
    }

    // Compact transport only for F015. Every row preserves the canonical
    // source index, kind (via category), object index, source object and part.
    // No stored membership is skipped and no previous result is cached.
    fn highlight_pages(
        &self,
        parent: usize,
        offset: usize,
        limit: usize,
        budget: usize,
    ) -> Result<(usize, Vec<Value>), String> {
        let net = self.board.nets.get(parent).ok_or("BSI_F015_PARENT")?;
        let members = self.nets.get(&net.meta.id).map_or(&[][..], Vec::as_slice);
        if offset > members.len() || !(1..=128).contains(&limit) {
            return Err("BSI_F015_PAGE".into());
        }
        let mut pages = Vec::new();
        let mut position = offset;
        let mut used = 0usize;
        for _ in 0..8 {
            let start = position;
            let mut rows = Vec::new();
            for &(category, index, id, basis) in members.iter().skip(position).take(limit) {
                let source_index = self
                    .board
                    .sources
                    .iter()
                    .position(|source| source.id == id.source)
                    .ok_or("BSI_F015_SOURCE")?;
                if basis != "stored_net" {
                    return Err("BSI_F015_BASIS".into());
                }
                let row = json!([category, index, source_index, id.source_object, id.part]);
                let size = row.to_string().len() + 1;
                if size > 32_000 {
                    return Err("BSI_F015_ROW_LIMIT".into());
                }
                if used + size > budget {
                    break;
                }
                used += size;
                rows.push(row);
                position += 1;
            }
            if rows.is_empty() && start < members.len() {
                if pages.is_empty() {
                    return Err("BSI_F015_FRAME_LIMIT".into());
                }
                break;
            }
            pages.push(json!({"offset":start,"total":members.len(),
                "next":if position < members.len() { Some(position) } else { None },
                "rows":rows}));
            if position == members.len() {
                break;
            }
        }
        Ok((members.len(), pages))
    }

    fn lookup(&self, raw: &Value) -> Result<Value, String> {
        let source = raw["source_index"]
            .as_u64()
            .and_then(|v| usize::try_from(v).ok())
            .and_then(|v| self.board.sources.get(v))
            .ok_or("BSI_F013_ID_SOURCE")?;
        let kind = match raw["kind"].as_str() {
            Some("Frame") => ObjectKind::Frame,
            Some("Layer") => ObjectKind::Layer,
            Some("Material") => ObjectKind::Material,
            Some("Net") => ObjectKind::Net,
            Some("Component") => ObjectKind::Component,
            Some("Pin") => ObjectKind::Pin,
            Some("Trace") => ObjectKind::Trace,
            Some("Arc") => ObjectKind::Arc,
            Some("Area") => ObjectKind::Area,
            Some("Padstack") => ObjectKind::Padstack,
            Some("Pad") => ObjectKind::Pad,
            Some("Via") => ObjectKind::Via,
            Some("Drill") => ObjectKind::Drill,
            Some("Outline") => ObjectKind::Outline,
            Some("Node") => ObjectKind::Node,
            _ => return Err("BSI_F013_ID_KIND".into()),
        };
        let id = ObjectId::new(
            &source.id,
            kind,
            raw["source_object"].as_str().ok_or("BSI_F013_ID")?,
            raw["part"].as_str().ok_or("BSI_F013_ID")?,
        );
        let (category, offset) = self.entries.get(&id).ok_or("BSI_F013_ID_MISSING")?;
        Ok(json!({"category":category,"index":offset,"id":raw}))
    }
}

// A session serves the originally digest-validated immutable model, never
// newly read disk data. Detect replacement and changes to that backing file.
#[cfg(windows)]
#[derive(PartialEq, Eq)]
struct WindowsIdentity {
    volume: u64,
    file: [u8; 16],
    change_time: i64,
}

#[cfg(windows)]
fn windows_identity(file: &fs::File) -> Result<WindowsIdentity, String> {
    use std::{ffi::c_void, os::windows::io::AsRawHandle};
    #[repr(C)]
    struct BasicInfo {
        creation: i64,
        access: i64,
        write: i64,
        change: i64,
        attributes: u32,
    }
    #[repr(C)]
    struct IdInfo {
        volume: u64,
        file: [u8; 16],
    }
    #[link(name = "kernel32")]
    extern "system" {
        fn GetFileInformationByHandleEx(
            handle: *mut c_void,
            class: i32,
            information: *mut c_void,
            size: u32,
        ) -> i32;
    }
    let mut basic = BasicInfo {
        creation: 0,
        access: 0,
        write: 0,
        change: 0,
        attributes: 0,
    };
    let mut id = IdInfo {
        volume: 0,
        file: [0; 16],
    };
    // SAFETY: the handle is owned and valid for the call; both initialized
    // repr(C) buffers have the documented FILE_BASIC_INFO / FILE_ID_INFO
    // layout and exact length. FileBasicInfo=0, FileIdInfo=18.
    let basic_ok = unsafe {
        GetFileInformationByHandleEx(
            file.as_raw_handle(),
            0,
            (&mut basic as *mut BasicInfo).cast(),
            std::mem::size_of::<BasicInfo>() as u32,
        )
    };
    let id_ok = unsafe {
        GetFileInformationByHandleEx(
            file.as_raw_handle(),
            18,
            (&mut id as *mut IdInfo).cast(),
            std::mem::size_of::<IdInfo>() as u32,
        )
    };
    if basic_ok == 0 || id_ok == 0 {
        return Err("BSI_F013_FILE_ID_UNAVAILABLE".into());
    }
    Ok(WindowsIdentity {
        volume: id.volume,
        file: id.file,
        change_time: basic.change,
    })
}

#[derive(PartialEq, Eq)]
struct FileStamp {
    len: u64,
    modified: SystemTime,
    #[cfg(unix)]
    identity: (u64, u64, i64, i64),
    #[cfg(windows)]
    identity: WindowsIdentity,
}
fn stamp(path: &Path) -> Result<FileStamp, String> {
    // Do not silently accept a newly introduced untracked SQLite sidecar.
    for suffix in ["-wal", "-shm"] {
        let mut sidecar = path.as_os_str().to_os_string();
        sidecar.push(suffix);
        match fs::symlink_metadata(std::path::PathBuf::from(sidecar)) {
            Err(e) if e.kind() == io::ErrorKind::NotFound => {}
            _ => return Err("BSI_SOURCE_CHANGED".into()),
        }
    }
    let file = fs::File::open(path).map_err(|_| "BSI_SOURCE_MISSING")?;
    let meta = file.metadata().map_err(|_| "BSI_SOURCE_MISSING")?;
    if !meta.is_file() {
        return Err("BSI_SOURCE_CHANGED".into());
    }
    #[cfg(unix)]
    use std::os::unix::fs::MetadataExt;
    Ok(FileStamp {
        len: meta.len(),
        modified: meta.modified().map_err(|_| "BSI_SOURCE_CHANGED")?,
        #[cfg(unix)]
        identity: (meta.dev(), meta.ino(), meta.ctime(), meta.ctime_nsec()),
        #[cfg(windows)]
        identity: windows_identity(&file)?,
    })
}

fn send(writer: &mut impl Write, value: &Value) -> Result<(), String> {
    send_observed(writer, value, |_, _| {})
}

fn send_observed(
    writer: &mut impl Write,
    value: &Value,
    mut mark: impl FnMut(usize, usize),
) -> Result<(), String> {
    let bytes = value.to_string();
    let size = bytes.len() + 1;
    if size >= MAX_RESPONSE {
        return Err("BSI_F013_RESPONSE_LIMIT".into());
    }
    mark(5, size);
    writeln!(writer, "{bytes}").map_err(|_| "BSI_F013_WRITE")?;
    mark(6, size);
    writer.flush().map_err(|_| "BSI_F013_WRITE")?;
    mark(7, size);
    Ok(())
}

fn read_frame(
    reader: &mut impl BufRead,
    before_decode: impl FnOnce(),
) -> Result<Option<Value>, String> {
    let mut line = Vec::new();
    let count = reader
        .take((MAX_REQUEST + 1) as u64)
        .read_until(b'\n', &mut line)
        .map_err(|_| "BSI_F013_READ")?;
    if count == 0 {
        return Ok(None);
    }
    if count > MAX_REQUEST || line.last() != Some(&b'\n') {
        return Err("BSI_F013_FRAME_LIMIT".into());
    }
    before_decode();
    serde_json::from_slice(&line)
        .map(Some)
        .map_err(|_| "BSI_F013_FRAME_JSON".into())
}

pub(super) fn run(args: &[OsString]) -> Result<(), String> {
    let open = args.first().and_then(|v| v.to_str()) == Some("open-session");
    if args.len() != if open { 5 } else { 6 } {
        return Err("BSI_F013_USAGE".into());
    }
    let path = Path::new(&args[1]);
    let first = if open { 2 } else { 3 };
    let expected = if open {
        None
    } else {
        Some(args[2].to_str().ok_or("BSI_F013_DIGEST")?)
    };
    let document = args[first].to_str().ok_or("BSI_F013_DOCUMENT")?;
    let session = args[first + 1].to_str().ok_or("BSI_F013_SESSION")?;
    let generation = args[first + 2].to_str().ok_or("BSI_F013_GENERATION")?;
    if expected.is_some_and(|v| !token(v, 64))
        || !token(document, 32)
        || !token(session, 32)
        || !token(generation, 32)
    {
        return Err("BSI_F013_IDENTITY".into());
    }
    #[cfg(feature = "f0031-qualification")]
    {
        let pause_open = open
            && std::env::var("BOARDSI_F0031_QUAL_MODE").ok().as_deref()
                == Some("pause-before-open");
        let pause_inspect = !open
            && std::env::var("BOARDSI_F012_QUAL_MODE").ok().as_deref()
                == Some("pause-before-inspect");
        if pause_open || pause_inspect {
            let marker = std::env::var_os(if pause_open {
                "BOARDSI_F0031_QUAL_MARKER"
            } else {
                "BOARDSI_F012_QUAL_MARKER"
            })
            .ok_or("BSI_QUAL_MARKER_MISSING")?;
            fs::write(
                marker,
                if pause_open {
                    &b"real-native-file-worker-paused"[..]
                } else {
                    &b"real-native-inspection-worker-paused"[..]
                },
            )
            .map_err(|_| "BSI_QUAL_MARKER_WRITE")?;
            loop {
                std::thread::park();
            }
        }
    }
    if open {
        boardsi_native::recover_owned_staging(super::parent(path))
            .map_err(|e| format!("BSI_RECOVERY_IO: {e}"))?;
    }
    // A held read handle denies ordinary Windows writers and replacement.
    #[cfg(windows)]
    let _read_guard = {
        use std::os::windows::fs::OpenOptionsExt;
        fs::OpenOptions::new()
            .read(true)
            .share_mode(1) // FILE_SHARE_READ only
            .open(path)
            .map_err(|_| "BSI_F013_FILE_GUARD")?
    };
    let initial = stamp(path)?;
    let clock = std::time::Instant::now();
    let digest = super::file_sha256(path)?;
    let first_hash_ms = clock.elapsed().as_millis();
    if expected.is_some_and(|v| v != digest) {
        return Err("BSI_SOURCE_CHANGED".into());
    }
    let load_start = std::time::Instant::now();
    let loaded = boardsi_native::load(path).map_err(super::native_error)?;
    let load_ms = load_start.elapsed().as_millis();
    let index_start = std::time::Instant::now();
    let index = ObjectIndex::build(loaded.model())?;
    let index_ms = index_start.elapsed().as_millis();
    if super::file_sha256(path)? != digest || stamp(path)? != initial {
        return Err("BSI_SOURCE_CHANGED".into());
    }
    let integrity_ms = clock.elapsed().as_millis() - load_ms - index_ms;
    let mut input = io::stdin().lock();
    let mut output = io::stdout().lock();
    let artwork_start = std::time::Instant::now();
    if open {
        let artwork_token =
            super::f011_artwork_stream::request()?.ok_or("BSI_F013_ARTWORK_TOKEN")?;
        let receipt = super::receipt_loaded("open", path, &digest, &loaded, false)?;
        super::f011_artwork_stream::write_receipt(receipt, &artwork_token, &mut output)?;
        if stamp(path)? != initial {
            return Err("BSI_SOURCE_CHANGED".into());
        }
    }
    send(
        &mut output,
        &json!({"protocol":PROTOCOL,"action":"ready","session":session,
            "document":document,"generation":generation,"sha256":digest,
            "indexed_objects":index.entries.len(),"native_loads":1,
            "first_hash_ms":first_hash_ms,"load_ms":load_ms,"index_ms":index_ms,
            "integrity_ms":integrity_ms,"artwork_ms":artwork_start.elapsed().as_millis()}),
    )?;
    // F033: only an explicitly armed qualification session can emit one
    // sidecar. The clock starts after the complete newline frame is received,
    // so blocked stdin time is excluded. No protocol fields are added.
    #[cfg(feature = "f0031-qualification")]
    let mut trace_path = std::env::var_os("BOARDSI_F033_TRACE_PATH");
    #[cfg(all(
        feature = "f0031-qualification",
        target_os = "windows",
        target_arch = "x86_64"
    ))]
    let qpc_frequency = if trace_path.is_some() {
        f034::frequency()
    } else {
        0
    };
    loop {
        #[cfg(all(
            feature = "f0031-qualification",
            target_os = "windows",
            target_arch = "x86_64"
        ))]
        let mut qpc = [0_i64; 5];
        #[cfg(feature = "f0031-qualification")]
        let mut trace_clock = None;
        let Some(frame) = read_frame(&mut input, || {
            #[cfg(feature = "f0031-qualification")]
            if trace_path.is_some() {
                #[cfg(all(target_os = "windows", target_arch = "x86_64"))]
                {
                    qpc[0] = f034::counter(); // complete newline frame received
                }
                trace_clock = Some(std::time::Instant::now());
                #[cfg(all(target_os = "windows", target_arch = "x86_64"))]
                {
                    qpc[1] = f034::counter(); // immediately before JSON decode
                }
            }
        })?
        else {
            break;
        };
        #[cfg(feature = "f0031-qualification")]
        let mut marks = [0_u128; 8];
        #[cfg(feature = "f0031-qualification")]
        if let Some(clock) = trace_clock.as_ref() {
            marks[1] = clock.elapsed().as_micros();
            if frame["action"] != "query"
                || frame["category"] != "net-members:0"
                || frame["offset"] != 5000
                || !frame["selection"].is_null()
                || frame.get("net_reference").is_some()
                || frame.get("highlight_batch").is_some()
            {
                trace_clock = None;
            }
        }
        if frame["protocol"] != PROTOCOL
            || frame["session"] != session
            || frame["document"] != document
            || frame["generation"] != generation
            || frame["sha256"] != digest
        {
            return Err("BSI_F013_IDENTITY".into());
        }
        if stamp(path)? != initial {
            return Err("BSI_SOURCE_CHANGED".into());
        }
        let request = frame["request"].as_str().ok_or("BSI_F013_REQUEST")?;
        if !token(request, 32) {
            return Err("BSI_F013_REQUEST".into());
        }
        let direct = match frame["action"].as_str() {
            Some("query") => None,
            Some("lookup") => Some(index.lookup(&frame["id"])?),
            _ => return Err("BSI_F013_ACTION".into()),
        };
        let category = direct
            .as_ref()
            .map_or(&frame["category"], |v| &v["category"])
            .as_str()
            .ok_or("BSI_F013_CATEGORY")?;
        let offset = direct
            .as_ref()
            .map_or(&frame["offset"], |v| &v["index"])
            .as_u64()
            .and_then(|v| usize::try_from(v).ok())
            .ok_or("BSI_F013_OFFSET")?;
        let limit = if direct.is_some() {
            1
        } else {
            frame["limit"]
                .as_u64()
                .and_then(|v| usize::try_from(v).ok())
                .ok_or("BSI_F013_LIMIT")?
        };
        let selection = direct
            .as_ref()
            .or_else(|| frame.get("selection").filter(|v| !v.is_null()))
            .map(Value::to_string);
        let net_reference = frame.get("net_reference");
        let highlight_batch = match frame.get("highlight_batch") {
            None => false,
            Some(Value::Bool(true)) if net_reference.is_some() => true,
            _ => return Err("BSI_F015_BATCH_REQUEST".into()),
        };
        if let Some(reference) = net_reference {
            let parent = reference["index"]
                .as_u64()
                .and_then(|v| usize::try_from(v).ok())
                .ok_or("BSI_F015_NET_REFERENCE")?;
            let net = index
                .board
                .nets
                .get(parent)
                .ok_or("BSI_F015_NET_REFERENCE")?;
            if *reference
                != super::f012_inspection::artwork_ref(index.board, "nets", parent, &net.meta.id)
                || category != format!("net-members:{parent}")
                || selection.is_some()
                || direct.is_some()
            {
                return Err("BSI_F015_NET_REFERENCE".into());
            }
        }
        #[cfg(feature = "f0031-qualification")]
        if let Some(clock) = trace_clock.as_ref() {
            marks[2] = clock.elapsed().as_micros();
        }
        let mut result = if highlight_batch {
            let reference = net_reference.ok_or("BSI_F015_NET_REFERENCE")?;
            let parent = reference["index"]
                .as_u64()
                .and_then(|v| usize::try_from(v).ok())
                .ok_or("BSI_F015_PARENT")?;
            // Reserve the actual echoed reference and 4096 bytes for all
            // page/envelope fields. send() independently enforces the cap.
            let budget = MAX_RESPONSE
                .checked_sub(reference.to_string().len() + 4096)
                .ok_or("BSI_F015_FRAME_LIMIT")?;
            let (total, pages) = index.highlight_pages(parent, offset, limit, budget)?;
            let mut pages = pages.into_iter();
            let first = pages.next().ok_or("BSI_F015_PAGE")?;
            json!({"protocol":"BSI_NATIVE_INSPECT_V1","request":request,
                "sha256":digest,"category":category,"offset":offset,"total":total,
                "next":first["next"],"selection":null,"rows":first["rows"],
                "encoding":"BSI_F015_COMPACT_V1","following":pages.collect::<Vec<_>>(),
                "physical_si":"NOT_RUN","physical_contact":"NOT_VERIFIED"})
        } else if category == "net-search" {
            if selection.is_some() || direct.is_some() {
                return Err("BSI_F014_SEARCH_SELECTION".into());
            }
            let query = frame["search_text"]
                .as_str()
                .ok_or("BSI_F014_SEARCH_TEXT")?;
            let mode = frame["search_mode"]
                .as_str()
                .ok_or("BSI_F014_SEARCH_MODE")?;
            let (total, rows) = index.net_search_page(query, mode, offset, limit)?;
            let end = offset + rows.len();
            json!({"protocol":"BSI_NATIVE_INSPECT_V1","request":request,
                "sha256":digest,"category":category,"offset":offset,"total":total,
                "next":if end < total { Some(end) } else { None },
                "selection":null,"rows":rows,"search_text":query,"search_mode":mode,
                "physical_si":"NOT_RUN","physical_contact":"NOT_VERIFIED"})
        } else if let Some((total, rows)) = index.member_page(category, offset, limit)? {
            #[cfg(feature = "f0031-qualification")]
            if let Some(clock) = trace_clock.as_ref() {
                marks[3] = clock.elapsed().as_micros();
            }
            if selection.is_some() {
                return Err("BSI_F013_SELECTION_INVALID".into());
            }
            let end = offset + rows.len();
            json!({"protocol":"BSI_NATIVE_INSPECT_V1","request":request,
                "sha256":digest,"category":category,"offset":offset,"total":total,
                "next":if end < total { Some(end) } else { None },
                "selection":null,"rows":rows,"physical_si":"NOT_RUN","physical_contact":"NOT_VERIFIED"})
        } else {
            super::f012_inspection::query_loaded(
                (&loaded, Some(&index.entries)),
                &digest,
                request,
                category,
                offset,
                limit,
                selection.as_deref(),
            )?
        };
        if let Some(reference) = net_reference {
            result["net_reference"] = reference.clone();
        }
        result["session"] = json!(session);
        result["document"] = json!(document);
        result["generation"] = json!(generation);
        if stamp(path)? != initial {
            return Err("BSI_SOURCE_CHANGED".into());
        }
        #[cfg(feature = "f0031-qualification")]
        if let Some(clock) = trace_clock.as_ref() {
            marks[4] = clock.elapsed().as_micros();
            let mut response_bytes = 0;
            send_observed(&mut output, &result, |stage, size| {
                marks[stage] = clock.elapsed().as_micros();
                response_bytes = size;
                #[cfg(all(target_os = "windows", target_arch = "x86_64"))]
                {
                    qpc[stage - 3] = f034::counter();
                }
            })?;
            // Record after flush: sidecar I/O is not part of the timed response.
            // create_new prevents stale or duplicate receipt replacement.
            if let Some(path) = trace_path.take() {
                let elapsed = marks[7];
                let durations: Vec<_> = marks.windows(2).map(|w| w[1] - w[0]).collect();
                let receipt = json!({
                    "schema": "boardsi-f033-worker-v1",
                    "source_sha": std::env::var("BOARDSI_SOURCE_HEAD_SHA").unwrap_or_default(),
                    "worker_pid": std::process::id().to_string(),
                    "request": request,
                    "response_request": result["request"],
                    "category": category,
                    "response_category": result["category"],
                    "offset": offset,
                    "response_offset": result["offset"],
                    "sha256": digest,
                    "response_sha256": result["sha256"],
                    "rows": result["rows"].as_array().map(Vec::len),
                    "response_bytes": response_bytes,
                    "marks_us": marks,
                    "durations_us": durations,
                    "elapsed_us": elapsed
                });
                #[cfg(all(target_os = "windows", target_arch = "x86_64"))]
                let receipt = {
                    use sha2::{Digest, Sha256};
                    let mut receipt = receipt;
                    let response_digest =
                        format!("{:x}", Sha256::digest(format!("{result}\n").as_bytes()));
                    let names = [
                        "receive_complete",
                        "decode_begin",
                        "write_begin",
                        "write_end",
                        "flush_end",
                    ];
                    let ticks: Vec<_> = names
                        .iter()
                        .zip(qpc.iter())
                        .map(|(name, tick)| json!({"event": name, "tick": tick.to_string()}))
                        .collect();
                    receipt["f034"] = json!({
                        "schema": "boardsi-f034-worker-qpc-v1",
                        "clock": "windows-qpc", "frequency": qpc_frequency.to_string(),
                        "marks": ticks, "response_digest": response_digest,
                        "gui_pid": std::env::var("BOARDSI_F034_GUI_PID").unwrap_or_default(),
                        "run": std::env::var("GITHUB_RUN_ID").unwrap_or_default(),
                        "attempt": std::env::var("GITHUB_RUN_ATTEMPT").unwrap_or_default(),
                        "job": std::env::var("GITHUB_JOB").unwrap_or_default(),
                        "runner": std::env::var("RUNNER_NAME").unwrap_or_default()
                    });
                    receipt
                };
                let encoded = receipt.to_string();
                if encoded.len() >= 4096
                    || fs::OpenOptions::new()
                        .write(true)
                        .create_new(true)
                        .open(path)
                        .and_then(|mut file| file.write_all(encoded.as_bytes()))
                        .is_err()
                {
                    eprintln!("F033 diagnostic receipt write failed");
                }
            }
            continue;
        }
        send(&mut output, &result)?;
    }
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn net_name_range_and_matching_preserve_duplicates_and_exact_spelling() {
        let mut names = vec![
            ("MIPI_D0_P", 2),
            ("mipi", 3),
            ("MIPI_D0_P", 1),
            ("MIPI_CLK", 4),
            ("信号 / A", 5),
            (" MIPI ", 6),
        ];
        names.sort_unstable();
        assert_eq!(
            net_search_range(&names, "MIPI_D0_P", true),
            &[("MIPI_D0_P", 1), ("MIPI_D0_P", 2)]
        );
        assert!(net_search_range(&names, "missing", true).is_empty());
        let matched: Vec<_> = net_search_range(&names, "MIPI", false)
            .iter()
            .copied()
            .filter(|(name, _)| net_name_matches(name, "MIPI", false))
            .collect();
        assert_eq!(
            matched,
            vec![
                (" MIPI ", 6),
                ("MIPI_CLK", 4),
                ("MIPI_D0_P", 1),
                ("MIPI_D0_P", 2)
            ]
        );
        assert!(net_name_matches("信号 / A", "信号", false));
        assert!(!net_name_matches("mipi", "MIPI", false));
        assert!(!net_name_matches(" MIPI ", "MIPI", true));
    }

    #[test]
    fn bounded_frames_reject_truncated_oversized_and_malformed_input() {
        let mut empty = io::Cursor::new(Vec::<u8>::new());
        assert!(read_frame(&mut empty, || {}).unwrap().is_none());
        for bytes in [
            b"{}".to_vec(),
            b"{not-json}\n".to_vec(),
            vec![b'x'; MAX_REQUEST + 1],
        ] {
            assert!(read_frame(&mut io::Cursor::new(bytes), || {}).is_err());
        }
        let mut two = io::Cursor::new(b"{}\n{}\n");
        assert_eq!(read_frame(&mut two, || {}).unwrap(), Some(json!({})));
        assert_eq!(read_frame(&mut two, || {}).unwrap(), Some(json!({})));
        assert!(read_frame(&mut two, || {}).unwrap().is_none());
    }
}

#[cfg(test)]
mod f043_node_lookup_tests {
    use super::ObjectIndex;

    #[test]
    fn connectivity_node_identity_resolves_to_its_native_inspection_position() {
        let board = super::super::f043_fixture::fixture();
        let index = ObjectIndex::build(&board).unwrap();
        let node = &board.connectivity.nodes[0];
        let identity = super::super::f012_inspection::id(&board, &node.meta.id);
        let resolved = index.lookup(&identity).unwrap();
        assert_eq!(resolved["category"], "connectivity-nodes");
        assert_eq!(resolved["index"], 0);
        assert_eq!(resolved["id"], identity);
    }
}
