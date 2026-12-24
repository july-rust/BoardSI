//! F040: real Worker multi-layer sequential edits and independent Native storage oracle.
#[path = "../src/f036_fixture.rs"]
mod f036_fixture;

use boardsi_model::*;
use boardsi_native::{canonical_semantics_equal, load, save};
use rusqlite::{types::Value, Connection};
use sha2::{Digest, Sha256};
use std::{
    collections::BTreeSet,
    fs,
    io::{BufRead, BufReader, Write},
    path::{Path, PathBuf},
    process::{Command, Output, Stdio},
    time::{SystemTime, UNIX_EPOCH},
};

const DOC: &str = "F040 synthetic qualification";
const REV: &str = "A";

fn provenance(method: &str) -> PropertySource {
    PropertySource {
        document: DOC.into(),
        revision: REV.into(),
        method: method.into(),
        reference_frequency_hz: None,
        temperature_c: None,
    }
}

fn micrometres(n: i128) -> Rational {
    Rational::new(n, 1_000_000).unwrap()
}

fn assumed(n: i128, method: &str) -> Property<Rational> {
    Property::Assumed {
        value: micrometres(n),
        source: provenance(method),
    }
}

fn fixture(copper_count: usize) -> BoardModel {
    let mut board = f036_fixture::fixture();
    let copper = board.stackup.layers[0].clone();
    let dielectric = board.stackup.layers[1].clone();
    let material = board.materials[0].clone();
    board.stackup.layers.clear();
    let mut z = 0;
    for index in 0..(2 * copper_count - 1) {
        let is_copper = index % 2 == 0;
        let mut layer = if is_copper {
            copper.clone()
        } else {
            dielectric.clone()
        };
        let name = if is_copper {
            format!("L{}", index / 2 + 1)
        } else {
            format!("D{}", index / 2 + 1)
        };
        layer.meta.id.source_object = name.clone();
        layer.name = name;
        layer.order = index as u32;
        if !is_copper && index != 1 {
            let mut next = material.clone();
            next.meta.id.source_object = format!("material-{index}");
            layer.material = Some(next.meta.id.clone());
            board.materials.push(next);
        }
        let thickness = if is_copper { 35 } else { 100 };
        layer.z_m = assumed(z, "F040 original Z");
        layer.thickness_m = assumed(thickness, "F040 original thickness");
        z += thickness;
        board.stackup.layers.push(layer);
    }
    let source = board.frames[0].meta.id.source.clone();
    let frame = board.frames[0].meta.id.clone();
    let l1 = board.stackup.layers[0].meta.id.clone();
    let make = |kind, name: &str| ObjectMeta {
        id: ObjectId::new(&source, kind, name, ""),
        provenance: GeometryProvenance {
            source_object_type: "synthetic exact geometry".into(),
            history: vec![],
        },
    };
    let p = |x, y| Point {
        frame: frame.clone(),
        ticks: [x, y],
    };
    let square = |x: i64, y: i64, size: i64| {
        let a = p(x, y);
        let b = p(x + size, y);
        let c = p(x + size, y + size);
        let d = p(x, y + size);
        Boundary {
            segments: vec![
                BoundarySegment::Line {
                    start: a.clone(),
                    end: b.clone(),
                },
                BoundarySegment::Line {
                    start: b,
                    end: c.clone(),
                },
                BoundarySegment::Line {
                    start: c,
                    end: d.clone(),
                },
                BoundarySegment::Line { start: d, end: a },
            ],
        }
    };
    let l2 = board.stackup.layers.last().unwrap().meta.id.clone();
    let width = Rational::new(1, 100_000).unwrap();
    board.arcs.push(boardsi_model::Arc {
        meta: make(ObjectKind::Arc, "ARC1"),
        layer: l1.clone(),
        net: None,
        centre: p(3000, 3000),
        start: p(4000, 3000),
        end: p(3000, 4000),
        clockwise: false,
        width_m: width,
    });
    board.areas.push(CopperArea {
        meta: make(ObjectKind::Area, "AREA1"),
        layer: l1.clone(),
        net: None,
        outer: square(0, 0, 12000),
        cutouts: vec![Cutout {
            meta: make(ObjectKind::Cutout, "AREA-HOLE1"),
            boundary: square(1000, 1000, 1000),
        }],
    });
    board.outlines.push(Outline {
        meta: make(ObjectKind::Outline, "BOARD1"),
        outer: square(-1000, -1000, 16000),
        cutouts: vec![Cutout {
            meta: make(ObjectKind::Cutout, "BOARD-HOLE1"),
            boundary: square(5000, 5000, 1000),
        }],
    });
    let padstack = make(ObjectKind::Padstack, "PS1");
    let ps_id = padstack.id.clone();
    let thermal = PadShape::Thermal {
        round: true,
        centre_size_m: Rational::new(1, 10000).unwrap(),
        outer_size_m: Rational::new(2, 10000).unwrap(),
        spoke_width_m: Rational::new(1, 100000).unwrap(),
        first_spoke_degrees: 45,
        spoke_count: 4,
    };
    board.padstacks.push(Padstack {
        meta: padstack,
        entries: vec![
            PadstackLayer {
                layer: l1.clone(),
                role: PadRole::Conductive,
                shape: PadShape::Circle {
                    diameter_m: Rational::new(1, 10000).unwrap(),
                },
            },
            PadstackLayer {
                layer: l1.clone(),
                role: PadRole::AntiPad,
                shape: PadShape::Rectangle {
                    size_m: [
                        Rational::new(1, 10000).unwrap(),
                        Rational::new(2, 10000).unwrap(),
                    ],
                },
            },
            PadstackLayer {
                layer: l2.clone(),
                role: PadRole::Conductive,
                shape: PadShape::Annulus {
                    outer_diameter_m: Rational::new(2, 10000).unwrap(),
                    inner_diameter_m: Rational::new(1, 10000).unwrap(),
                },
            },
            PadstackLayer {
                layer: l2.clone(),
                role: PadRole::Clearance,
                shape: thermal,
            },
            PadstackLayer {
                layer: l2.clone(),
                role: PadRole::AntiPad,
                shape: PadShape::Custom(square(0, 0, 100)),
            },
        ],
    });
    let pad_meta = make(ObjectKind::Pad, "PAD1");
    let pad_id = pad_meta.id.clone();
    board.pads.push(Pad {
        meta: pad_meta,
        position: p(0, 0),
        orientation: Orientation::Orthogonal {
            turn: QuarterTurn::Zero,
            mirror_x: false,
        },
        padstack: ps_id.clone(),
        net: None,
    });
    let span = ViaSpan {
        first_layer: l1.clone(),
        last_layer: l2.clone(),
    };
    let drill_meta = make(ObjectKind::Drill, "DRILL1");
    let drill_id = drill_meta.id.clone();
    board.drills.push(Drill {
        meta: drill_meta,
        diameter_m: Rational::new(1, 20000).unwrap(),
        plated: true,
        span: span.clone(),
    });
    board.vias.push(Via {
        meta: make(ObjectKind::Via, "VIA1"),
        position: p(8000, 8000),
        padstack: ps_id,
        drill: drill_id,
        span,
        kind: ViaKind::Through,
        net: None,
        connected_layers: vec![l1, l2],
    });
    let comp_meta = make(ObjectKind::Component, "U1");
    let comp_id = comp_meta.id.clone();
    board.components.push(Component {
        meta: comp_meta,
        reference: "U1".into(),
        placement: Placement {
            position: p(0, 0),
            orientation: Orientation::Orthogonal {
                turn: QuarterTurn::Two,
                mirror_x: true,
            },
            bottom_side: false,
        },
    });
    board.pins.push(Pin {
        meta: make(ObjectKind::Pin, "PIN1"),
        component: comp_id,
        number: "1".into(),
        pad: pad_id,
        net: None,
    });
    let net = make(ObjectKind::Net, "NET1");
    let net_id = net.id.clone();
    board.nets.push(Net {
        meta: net,
        name: "F040 signal".into(),
        role: NetRole::Signal,
    });
    board.traces[0].net = Some(net_id.clone());
    board.arcs[0].net = Some(net_id.clone());
    board.areas[0].net = Some(net_id.clone());
    board.pads[0].net = Some(net_id.clone());
    board.vias[0].net = Some(net_id.clone());
    board.pins[0].net = Some(net_id);
    board
}

fn digest(path: &Path) -> String {
    format!("{:x}", Sha256::digest(fs::read(path).unwrap()))
}

fn temp_dir(label: &str) -> PathBuf {
    let nanos = SystemTime::now()
        .duration_since(UNIX_EPOCH)
        .unwrap()
        .as_nanos();
    let dir = std::env::temp_dir().join(format!(
        "boardsi-f040-{label}-{}-{nanos}",
        std::process::id()
    ));
    fs::create_dir(&dir).unwrap();
    dir
}

fn identity(kind: &str, name: &str) -> String {
    serde_json::json!({
        "source_index": 0,
        "kind": kind,
        "source_object": name,
        "part": ""
    })
    .to_string()
}

fn worker(action: &str, src: &Path, dst: &Path, args: &[&str]) -> Output {
    Command::new(env!("CARGO_BIN_EXE_boardsi-native-file"))
        .arg(action)
        .arg(src)
        .arg(dst)
        .arg(digest(src))
        .args(args)
        .env_remove("BOARDSI_ARTWORK_REQUEST")
        .output()
        .unwrap()
}

fn require_success(output: Output) {
    assert!(
        output.status.success(),
        "{}",
        String::from_utf8_lossy(&output.stderr)
    );
}

fn stored_rows(path: &Path, query: &str) -> Vec<Vec<Value>> {
    let sql =
        Connection::open_with_flags(path, rusqlite::OpenFlags::SQLITE_OPEN_READ_ONLY).unwrap();
    let mut statement = sql.prepare(query).unwrap();
    let columns = statement.column_count();
    let rows = statement
        .query_map([], |row| {
            (0..columns)
                .map(|i| row.get::<_, Value>(i))
                .collect::<rusqlite::Result<Vec<_>>>()
        })
        .unwrap();
    rows.collect::<rusqlite::Result<Vec<_>>>().unwrap()
}

fn inspect(path: &Path, category: &str) -> serde_json::Value {
    let output = Command::new(env!("CARGO_BIN_EXE_boardsi-native-file"))
        .arg("inspect")
        .arg(path)
        .arg(digest(path))
        .args(["0123456789abcdef0123456789abcdef", category, "0", "128"])
        .env_remove("BOARDSI_ARTWORK_REQUEST")
        .output()
        .unwrap();
    assert!(
        output.status.success(),
        "{}",
        String::from_utf8_lossy(&output.stderr)
    );
    let receipt: serde_json::Value = serde_json::from_slice(&output.stdout).unwrap();
    receipt["rows"].clone()
}

fn check_inspection(original: &Path, edited: &Path, layer_count: usize) {
    for category in ["nets", "traces", "arcs", "areas", "pads", "vias", "drills"] {
        let rows = inspect(original, category);
        assert!(!rows.as_array().unwrap().is_empty(), "{category}");
        assert_eq!(rows, inspect(edited, category), "{category}");
    }
    let layers = inspect(edited, "layers");
    assert_eq!(layers.as_array().unwrap().len(), layer_count);
    assert_eq!(layers[0]["meta"]["id"]["source_object"], "L1");
}

// Exercise the actual indexed session on the reopened, edited file and
// independently compare full member identities against SQLite relations.
fn check_indexed_session(path: &Path) {
    let sql =
        Connection::open_with_flags(path, rusqlite::OpenFlags::SQLITE_OPEN_READ_ONLY).unwrap();
    let expected: BTreeSet<(String, String, String)> = sql
        .prepare("SELECT o.kind,o.source_object,o.part FROM geometry g JOIN objects o ON o.id=g.object_id JOIN nets n ON n.object_id=g.net_id WHERE n.name='F040 signal' UNION ALL SELECT o.kind,o.source_object,o.part FROM pins p JOIN objects o ON o.id=p.object_id JOIN nets n ON n.object_id=p.net_id WHERE n.name='F040 signal'")
        .unwrap()
        .query_map([], |row| Ok((row.get(0)?, row.get(1)?, row.get(2)?)))
        .unwrap()
        .collect::<Result<_, _>>()
        .unwrap();
    assert_eq!(expected.len(), 6);
    drop(sql);
    let sha = digest(path);
    let document = "11111111111111111111111111111111";
    let session = "22222222222222222222222222222222";
    let generation = "33333333333333333333333333333333";
    let mut child = Command::new(env!("CARGO_BIN_EXE_boardsi-native-file"))
        .arg("inspect-session")
        .arg(path)
        .args([sha.as_str(), document, session, generation])
        .env_remove("BOARDSI_ARTWORK_REQUEST")
        .stdin(Stdio::piped())
        .stdout(Stdio::piped())
        .spawn()
        .unwrap();
    let mut input = child.stdin.take().unwrap();
    let mut output = BufReader::new(child.stdout.take().unwrap());
    let mut receive = || {
        let mut line = String::new();
        assert!(output.read_line(&mut line).unwrap() > 0);
        assert!(line.len() < 60_000);
        serde_json::from_str::<serde_json::Value>(&line).unwrap()
    };
    let ready = receive();
    assert_eq!(ready["action"], "ready");
    assert_eq!(ready["native_loads"], 1);
    assert_eq!(ready["sha256"], sha);
    let mut sequence = 0_u128;
    let mut ask = |category: &str, offset: usize, limit: usize| {
        sequence += 1;
        let request = format!("{sequence:032x}");
        let frame = serde_json::json!({
            "protocol": "BSI_NATIVE_SESSION_V1", "session": session,
            "document": document, "generation": generation, "sha256": sha,
            "request": request, "action": "query", "category": category,
            "offset": offset, "limit": limit
        });
        writeln!(input, "{frame}").unwrap();
        input.flush().unwrap();
        let reply = receive();
        assert_eq!(reply["request"], request);
        assert_eq!(reply["session"], session);
        assert_eq!(reply["physical_contact"], "NOT_VERIFIED");
        reply
    };
    let nets = ask("nets", 0, 128);
    assert_eq!(nets["total"], 3);
    assert_eq!(nets["rows"][0]["name"], "F040 signal");
    let mut actual = BTreeSet::new();
    for index in 0..expected.len() {
        let page = ask("net-members:0", index, 1);
        assert_eq!(page["total"], expected.len());
        let row = &page["rows"][0];
        assert_eq!(row["basis"], "stored_net");
        let id = &row["reference"]["id"];
        let key = (
            id["kind"].as_str().unwrap().to_owned(),
            id["source_object"].as_str().unwrap().to_owned(),
            id["part"].as_str().unwrap().to_owned(),
        );
        assert!(actual.insert(key));
        let detail = ask(
            row["reference"]["category"].as_str().unwrap(),
            row["reference"]["index"].as_u64().unwrap() as usize,
            1,
        );
        assert_eq!(detail["rows"][0]["meta"]["id"], *id);
    }
    assert_eq!(actual, expected);
    drop(input);
    assert!(child.wait().unwrap().success());
    assert_eq!(digest(path), sha);
}

fn check_preserved(original: &Path, edited: &Path) {
    for query in [
        "SELECT * FROM objects ORDER BY 1",
        "SELECT * FROM source_identity ORDER BY 1",
        "SELECT * FROM source_files ORDER BY 1,2",
        "SELECT * FROM source_conditions ORDER BY 1,2",
        "SELECT * FROM conversion_history ORDER BY 1,2",
        "SELECT * FROM geometry ORDER BY 1",
        "SELECT * FROM geometry_refs ORDER BY 1,2",
        "SELECT * FROM nets ORDER BY 1",
        "SELECT * FROM extensions ORDER BY extension_name,extension_version",
        "SELECT * FROM pins ORDER BY 1",
        "SELECT * FROM components ORDER BY 1",
        "SELECT * FROM coordinate_frames ORDER BY 1",
        "SELECT object_id,layer_order,name,layer_kind,material_id FROM layers ORDER BY 2",
    ] {
        assert_eq!(
            stored_rows(original, query),
            stored_rows(edited, query),
            "{query}"
        );
    }
}

fn check_oracle(path: &Path, expected: &BoardModel, thicknesses: &[i128]) {
    assert!(canonical_semantics_equal(
        load(path).unwrap().model(),
        expected
    ));
    let sql =
        Connection::open_with_flags(path, rusqlite::OpenFlags::SQLITE_OPEN_READ_ONLY).unwrap();
    let mut z = 0;
    for (index, thickness) in thicknesses.iter().copied().enumerate() {
        let layer = &expected.stackup.layers[index];
        for (key, expected_value, property) in [
            ("z_m", z, &layer.z_m),
            ("thickness_m", thickness, &layer.thickness_m),
        ] {
            let (status, n, d) = if key == "z_m" {
                ("z_status", "z_num_le", "z_den_le")
            } else {
                ("thickness_status", "thickness_num_le", "thickness_den_le")
            };
            let query = format!("SELECT {status},{n},{d} FROM layers WHERE layer_order=?");
            let row: (String, Vec<u8>, Vec<u8>) = sql
                .query_row(&query, [index as i64], |r| {
                    Ok((r.get(0)?, r.get(1)?, r.get(2)?))
                })
                .unwrap();
            // Independently normalize the integer micrometre oracle.
            let mut a = expected_value;
            let mut b = 1_000_000i128;
            while b != 0 {
                (a, b) = (b, a % b);
            }
            assert_eq!(row.0, "Assumed");
            assert_eq!(row.1, (expected_value / a).to_le_bytes());
            assert_eq!(row.2, (1_000_000 / a).to_le_bytes());
            let source = property.source().unwrap();
            let actual: (String, String, String, Option<f64>, Option<f64>) = sql
                .query_row(
                    "SELECT p.document,p.revision,p.method,p.reference_frequency_hz,p.temperature_c FROM layer_property_sources p JOIN layers l ON l.object_id=p.layer_id WHERE l.layer_order=?1 AND p.property_key=?2",
                    rusqlite::params![index as i64, key],
                    |r| Ok((r.get(0)?, r.get(1)?, r.get(2)?, r.get(3)?, r.get(4)?)),
                )
                .unwrap();
            assert_eq!(
                actual,
                (
                    source.document.clone(),
                    source.revision.clone(),
                    source.method.clone(),
                    source.reference_frequency_hz,
                    source.temperature_c,
                )
            );
        }
        z += thickness;
    }
    let total: i128 = thicknesses.iter().sum();
    assert_eq!(z, total);
}

#[test]
fn f040_multilayer_repeated_worker_roundtrip_with_rich_geometry() {
    let dir = temp_dir("multi");
    for copper_count in [4, 6, 8] {
        let mut expected = fixture(copper_count);
        let reference = ReferenceAssignment {
            net_id: expected.nets[0].meta.id.clone(),
            document: "F041 stackup preservation".into(),
            revision: "R1".into(),
        };
        expected.reference_assignments =
            ReferenceAssignments::from_records(&expected, [reference]).unwrap();
        let template = expected.nets[0].clone();
        for name in ["NET2", "NET3"] {
            let mut net = template.clone();
            net.meta.id.source_object = name.into();
            net.name = name.into();
            expected.nets.push(net);
        }
        expected.signal_definitions = SignalDefinitions::from_records(
            &expected,
            [SignalDefinition {
                id: 1,
                nets: SignalNets::Differential {
                    positive: expected.nets[1].meta.id.clone(),
                    negative: expected.nets[2].meta.id.clone(),
                },
            }],
        )
        .unwrap();
        let original = dir.join(format!("{copper_count}-original.bsi"));
        save(&original, &expected).unwrap();
        let mut current = original.clone();
        let mut history = vec![(original.clone(), digest(&original))];
        let mut thicknesses: Vec<i128> = (0..(2 * copper_count - 1))
            .map(|i| if i % 2 == 0 { 35 } else { 100 })
            .collect();
        let material = dir.join(format!("{copper_count}-material.bsi"));
        require_success(worker(
            "save-material",
            &current,
            &material,
            &[
                &identity("Material", "dielectric"),
                "4.2",
                "0.015",
                DOC,
                REV,
            ],
        ));
        let source = provenance("User-entered dielectric assumption (F036)");
        expected.materials[0].dk = Property::Assumed {
            value: 4.2,
            source: source.clone(),
        };
        expected.materials[0].df = Property::Assumed {
            value: 0.015,
            source,
        };
        check_oracle(&material, &expected, &thicknesses);
        check_preserved(&original, &material);
        current = material;
        history.push((current.clone(), digest(&current)));
        let last = thicknesses.len() - 1;
        for (step, (index, input, um)) in [
            (1, "0.125", 125),
            (2, "0.018", 18),
            (copper_count - 1, "0.110", 110),
            (copper_count, "0.025", 25),
            (last - 1, "0.075", 75),
            (0, "0.070", 70),
            (last, "0.018", 18),
            (2, "0.035", 35),
            (1, "0.100", 100),
            (copper_count - 1, "0.100", 100),
            (copper_count, "0.035", 35),
            (last - 1, "0.100", 100),
            (0, "0.035", 35),
            (last, "0.035", 35),
        ]
        .into_iter()
        .enumerate()
        {
            let copper = index % 2 == 0;
            let (action, selected_method, derived_method) = if copper {
                (
                    "save-copper-thickness-reflow",
                    "User-entered copper thickness assumption (F039)",
                    "Derived downstream upper-face Z by exact Rational F039 Stackup reflow",
                )
            } else {
                (
                    "save-layer-thickness-reflow",
                    "User-entered dielectric thickness assumption (F038)",
                    "Derived downstream upper-face Z by exact Rational F038 Stackup reflow",
                )
            };
            let target = dir.join(format!("{copper_count}-step-{step}.bsi"));
            let id = identity("Layer", &expected.stackup.layers[index].name);
            require_success(worker(action, &current, &target, &[&id, input, DOC, REV]));
            thicknesses[index] = um;
            expected.stackup.layers[index].thickness_m = assumed(um, selected_method);
            let mut z = 0;
            for (i, t) in thicknesses.iter().copied().enumerate() {
                if i > index {
                    expected.stackup.layers[i].z_m = assumed(z, derived_method);
                }
                z += t;
            }
            check_oracle(&target, &expected, &thicknesses);
            check_preserved(&original, &target);
            for (path, sha) in &history {
                assert_eq!(digest(path), *sha);
            }
            current = target;
            history.push((current.clone(), digest(&current)));
        }
        check_inspection(&original, &current, thicknesses.len());
        check_indexed_session(&current);
        let query = "SELECT z_num_le,z_den_le,thickness_num_le,thickness_den_le FROM layers ORDER BY layer_order";
        assert_eq!(stored_rows(&original, query), stored_rows(&current, query));
        let swapped = dir.join(format!("{copper_count}-signal-swap.bsi"));
        require_success(worker(
            "save-signal-definition",
            &current,
            &swapped,
            &[r#"{"operation":"swap","definition_id":"1"}"#],
        ));
        expected.signal_definitions = SignalDefinitions::from_records(
            &expected,
            [SignalDefinition {
                id: 1,
                nets: SignalNets::Differential {
                    positive: expected.nets[2].meta.id.clone(),
                    negative: expected.nets[1].meta.id.clone(),
                },
            }],
        )
        .unwrap();
        check_oracle(&swapped, &expected, &thicknesses);
        for category in [
            "nets",
            "traces",
            "arcs",
            "areas",
            "pads",
            "vias",
            "reference-nets",
        ] {
            assert_eq!(inspect(&current, category), inspect(&swapped, category));
        }
        let geometry = "SELECT * FROM geometry ORDER BY 1";
        assert_eq!(
            stored_rows(&current, geometry),
            stored_rows(&swapped, geometry)
        );
        for (path, sha) in &history {
            assert_eq!(digest(path), *sha);
        }
    }
    fs::remove_dir_all(dir).unwrap();
}

#[test]
fn f040_reflow_rejects_existing_hardlink_and_symlink_aliases() {
    let dir = temp_dir("aliases");
    let original = dir.join("original.bsi");
    save(&original, &fixture(4)).unwrap();
    let sha = digest(&original);
    let hard = dir.join("hard.bsi");
    fs::hard_link(&original, &hard).unwrap();
    for (action, name) in [
        ("save-layer-thickness-reflow", "D1"),
        ("save-copper-thickness-reflow", "L1"),
    ] {
        let id = identity("Layer", name);
        let args = [&id[..], "0.125", DOC, REV];
        assert!(!worker(action, &original, &hard, &args).status.success());
        assert_eq!(digest(&hard), sha);
        assert_eq!(digest(&original), sha);
        #[cfg(windows)]
        {
            let symlink = dir.join(format!("{name}-symlink.bsi"));
            match std::os::windows::fs::symlink_file(&original, &symlink) {
                Ok(()) => {
                    assert!(!worker(action, &original, &symlink, &args).status.success());
                    assert!(fs::symlink_metadata(&symlink)
                        .unwrap()
                        .file_type()
                        .is_symlink());
                    assert_eq!(digest(&symlink), sha);
                    assert_eq!(digest(&original), sha);
                    eprintln!("F040 WINDOWS SYMLINK VERIFIED: {name}");
                }
                Err(error) if matches!(error.raw_os_error(), Some(5 | 1314)) => {
                    eprintln!("F040 WINDOWS SYMLINK NOT VERIFIED: {error}");
                }
                Err(error) => panic!("F040 symlink fixture failed: {error}"),
            }
        }
        #[cfg(unix)]
        {
            let symlink = dir.join(format!("{name}-symlink.bsi"));
            std::os::unix::fs::symlink(&original, &symlink).unwrap();
            assert!(!worker(action, &original, &symlink, &args).status.success());
            assert!(fs::symlink_metadata(&symlink)
                .unwrap()
                .file_type()
                .is_symlink());
            assert_eq!(digest(&symlink), sha);
            assert_eq!(digest(&original), sha);
        }
    }
    fs::remove_dir_all(dir).unwrap();
}

#[test]
fn f067_rejects_wrong_layer_identity_precision_and_provenance() {
    let dir = temp_dir("f067");
    let src = dir.join("source.bsi");
    let dst = dir.join("target.bsi");
    save(&src, &fixture(6)).unwrap();
    let sha = digest(&src);
    let dielectric = "save-layer-thickness-reflow";
    let copper = "save-copper-thickness-reflow";
    for (action, name, wrong, code) in [
        (dielectric, "D3", "L4", "BSI_F038_NOT_DIELECTRIC"),
        (copper, "L4", "D3", "BSI_F039_NOT_COPPER"),
    ] {
        let reject = |layer: &str, mm: &str, doc: &str, rev: &str, error: &str| {
            let id = identity("Layer", layer);
            let result = worker(action, &src, &dst, &[&id, mm, doc, rev]);
            assert!(!result.status.success());
            let stderr = String::from_utf8_lossy(&result.stderr);
            assert!(stderr.contains(error), "{action} {layer}: {stderr}");
            assert!(!dst.exists());
            assert_eq!(digest(&src), sha);
        };
        reject(wrong, "0.025", DOC, REV, code);
        reject("absent", "0.025", DOC, REV, "BSI_F038_IDENTITY");
        let invalid = "9".repeat(31);
        reject(name, &invalid, DOC, REV, "BSI_F038_INVALID_THICKNESS");
        reject(name, "0.025", " ", REV, "BSI_F038_SOURCE_REQUIRED");
        let long = "R".repeat(513);
        reject(name, "0.025", DOC, &long, "BSI_F038_SOURCE_REQUIRED");
    }
    fs::remove_dir_all(dir).unwrap();
}
