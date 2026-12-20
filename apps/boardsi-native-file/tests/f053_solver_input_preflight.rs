//! F053 persisted inputs; no bypass of the verified capture boundary.
use boardsi_import::material_contract::MaterialAuditError;
use boardsi_model::*;
use boardsi_native::{
    save, LayerInputError, PreflightIssue, PreflightStatus, SolverInputHandoff,
    SolverInputPreflight, VerifiedRunConfigurationSnapshot,
};
use std::fs;
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicU64, Ordering};
use std::time::{SystemTime, UNIX_EPOCH};

#[allow(dead_code)]
#[path = "../src/f043_fixture.rs"]
mod f043_fixture;
#[path = "../src/f050_fixture.rs"]
mod f050_fixture;
use f050_fixture::{board, PORT, PROFILE};

static SEQUENCE: AtomicU64 = AtomicU64::new(0);

struct Directory(PathBuf);

impl Directory {
    fn new() -> Self {
        let nonce = SystemTime::now()
            .duration_since(UNIX_EPOCH)
            .unwrap()
            .as_nanos();
        let seq = SEQUENCE.fetch_add(1, Ordering::Relaxed);
        let path =
            std::env::temp_dir().join(format!("boardsi-f053-{}-{nonce}-{seq}", std::process::id()));
        fs::create_dir(&path).unwrap();
        Self(path)
    }
}

impl Drop for Directory {
    fn drop(&mut self) {
        let _ = fs::remove_dir_all(&self.0);
    }
}

fn evidence() -> PropertySource {
    PropertySource {
        document: "F053 synthetic assumption".into(),
        revision: "A".into(),
        method: "test only".into(),
        reference_frequency_hz: Some(1e9),
        temperature_c: None,
    }
}

fn assumed<T>(value: T) -> Property<T> {
    Property::Assumed {
        value,
        source: evidence(),
    }
}

fn complete_board(differential: bool, dc: bool) -> BoardModel {
    let mut b = board(differential, dc);
    let source = b.sources[0].id.clone();
    let meta = |kind, name| ObjectMeta {
        id: ObjectId::new(&source, kind, name, ""),
        provenance: GeometryProvenance {
            source_object_type: "F053 synthetic".into(),
            history: vec![],
        },
    };
    let band = FrequencyRange {
        min_hz: 0.0,
        max_hz: 30e9,
    };
    let copper = Material {
        meta: meta(ObjectKind::Material, "copper"),
        name: "test copper".into(),
        dk: Property::Missing,
        df: Property::Missing,
        conductivity_s_per_m: assumed(5.8e7),
        valid_band: assumed(band),
    };
    let dielectric = Material {
        meta: meta(ObjectKind::Material, "dielectric"),
        name: "test dielectric".into(),
        dk: assumed(4.0),
        df: assumed(0.02),
        conductivity_s_per_m: Property::Missing,
        valid_band: assumed(band),
    };
    b.stackup.layers[0].z_m = assumed(Rational::integer(0));
    b.stackup.layers[0].thickness_m = assumed(Rational::new(35, 1_000_000).unwrap());
    b.stackup.layers[0].material = Some(copper.meta.id.clone());
    b.stackup.layers.push(Layer {
        meta: meta(ObjectKind::Layer, "dielectric-layer"),
        name: "D1".into(),
        order: 1,
        kind: LayerKind::Dielectric(DielectricKind::Core),
        z_m: assumed(Rational::new(35, 1_000_000).unwrap()),
        thickness_m: assumed(Rational::new(100, 1_000_000).unwrap()),
        material: Some(dielectric.meta.id.clone()),
    });
    b.materials.extend([copper, dielectric]);
    b
}

fn capture(path: &Path) -> SolverInputHandoff {
    SolverInputHandoff::from_verified(
        VerifiedRunConfigurationSnapshot::capture_saved(path, PORT).unwrap(),
    )
    .unwrap()
}

fn receipt(path: &Path, b: &BoardModel) -> SolverInputPreflight {
    save(path, b).unwrap();
    SolverInputPreflight::inspect(&capture(path))
}

#[test]
fn f053_scoped_pass_and_immutable_identity() {
    let dir = Directory::new();
    for (differential, dc) in [(false, false), (false, true), (true, false), (true, true)] {
        let path = dir.0.join(format!("{differential}-{dc}.bsi"));
        save(&path, &complete_board(differential, dc)).unwrap();
        let bytes = fs::read(&path).unwrap();
        let input = capture(&path);
        let snapshot = input.snapshot();
        let model = input.model();
        let grid = input.frequency_grid_snapshot().grid().points();
        let result = SolverInputPreflight::inspect(&input);
        assert_eq!(result.status(), PreflightStatus::ChecksPassed);
        assert!(result.issues().is_empty());
        assert_eq!(result.layers().len(), 2);
        assert!(result
            .layers()
            .iter()
            .all(|layer| layer.dimensions.is_ok() && layer.material.is_ok()));
        assert_eq!(result.snapshot_digest(), snapshot.digest());
        assert_eq!(
            result.native_document_digest(),
            snapshot.native_document_sha256()
        );
        assert_eq!(result.board_model_digest(), snapshot.board_model_digest());
        assert_eq!(result.port_id(), PORT);
        assert_eq!(result.profile_id(), PROFILE);
        assert_eq!(result.signal_id(), if differential { 1 } else { 2 });
        assert_eq!(
            input.port_configuration().unwrap().ports.len(),
            if differential { 4 } else { 2 }
        );
        assert_eq!(result.physical_not_evaluated().len(), 8);
        assert_eq!(snapshot.solver_readiness().as_str(), "NOT_RUN");
        assert_eq!(snapshot.physical_si().as_str(), "NOT_RUN");
        assert_eq!(
            snapshot.state().as_str(),
            "RUN_CONFIGURATION_SNAPSHOT_CAPTURED_NOT_RUN"
        );
        assert!(!result.is_read_only());
        assert_eq!(result, SolverInputPreflight::inspect(&input));
        assert!(std::ptr::eq(model, input.model()));
        assert!(std::ptr::eq(
            grid,
            input.frequency_grid_snapshot().grid().points()
        ));
        assert!(snapshot.verify());
        assert_eq!(fs::read(&path).unwrap(), bytes);
        fs::remove_file(&path).unwrap();
        assert_eq!(result, SolverInputPreflight::inspect(&input));
    }
}

#[test]
fn f053_material_and_stackup_blockers() {
    let dir = Directory::new();
    let result = receipt(&dir.0.join("missing.bsi"), &board(false, false));
    assert_eq!(result.status(), PreflightStatus::Blocked);
    assert!(result.issues().contains(&PreflightIssue::MissingDielectric));
    assert_eq!(
        result.layers()[0].dimensions,
        Err(LayerInputError::MissingDimensions)
    );
    assert_eq!(
        result.layers()[0].material,
        Err(LayerInputError::MissingMaterial)
    );

    for (case, expected) in [
        ("conductivity", MaterialAuditError::MissingRequiredData),
        ("dk", MaterialAuditError::MissingRequiredData),
        ("df", MaterialAuditError::MissingRequiredData),
        ("band", MaterialAuditError::MissingRequiredData),
        ("confirmed", MaterialAuditError::UnsupportedLossModel),
        ("lossless", MaterialAuditError::InvalidMaterial),
        ("provenance", MaterialAuditError::MissingRequiredData),
        ("out-of-band", MaterialAuditError::OutsideValidBand),
        ("rounded-bound", MaterialAuditError::OutsideValidBand),
    ] {
        let mut b = complete_board(false, false);
        let mut index = 1;
        match case {
            "conductivity" => {
                index = 0;
                b.materials[0].conductivity_s_per_m = Property::Missing;
            }
            "dk" => b.materials[1].dk = Property::Missing,
            "df" => b.materials[1].df = Property::Missing,
            "band" => b.materials[1].valid_band = Property::Missing,
            "confirmed" => {
                b.materials[1].dk = Property::Confirmed {
                    value: 4.0,
                    source: evidence(),
                };
            }
            "lossless" => b.materials[1].df = assumed(0.0),
            "provenance" => {
                let mut source = evidence();
                source.reference_frequency_hz = None;
                b.materials[1].dk = Property::Assumed { value: 4.0, source };
            }
            "out-of-band" => {
                b.materials[1].valid_band = assumed(FrequencyRange {
                    min_hz: 0.0,
                    max_hz: 29e9,
                });
            }
            "rounded-bound" => {
                b.frequency_sweep.as_mut().unwrap().stop_hz =
                    Rational::new(30_000_000_000_000_001, 1_000_000).unwrap();
            }
            _ => unreachable!(),
        }
        let result = receipt(&dir.0.join(format!("{case}.bsi")), &b);
        assert_eq!(result.status(), PreflightStatus::Blocked, "{case}");
        assert_eq!(
            result.layers()[index].material,
            Err(LayerInputError::Material(expected)),
            "{case}"
        );
    }
    for differential in [false, true] {
        for dc in [false, true] {
            let mut b = complete_board(differential, dc);
            b.materials[1].valid_band = assumed(FrequencyRange {
                min_hz: 1e6,
                max_hz: 30e9,
            });
            let result = receipt(&dir.0.join(format!("dc-{differential}-{dc}.bsi")), &b);
            assert_eq!(
                result.status(),
                if dc {
                    PreflightStatus::Blocked
                } else {
                    PreflightStatus::ChecksPassed
                }
            );
            if dc {
                assert_eq!(
                    result.layers()[1].material,
                    Err(LayerInputError::Material(
                        MaterialAuditError::OutsideValidBand
                    ))
                );
            }
        }
    }
    let mut bad = complete_board(false, false);
    bad.stackup.layers[1].z_m = assumed(Rational::integer(1));
    assert!(save(dir.0.join("invalid-stack.bsi"), &bad).is_err());
}

#[test]
fn f053_read_only_disposition() {
    let dir = Directory::new();
    let path = dir.0.join("read-only.bsi");
    save(&path, &complete_board(false, false)).unwrap();
    let db = rusqlite::Connection::open(&path).unwrap();
    db.execute(
        "INSERT INTO extensions(extension_name,extension_version,required,payload) \
         VALUES('f053-unknown-optional',1,0,X'01')",
        [],
    )
    .unwrap();
    drop(db);
    let bytes = fs::read(&path).unwrap();
    let input = capture(&path);
    let result = SolverInputPreflight::inspect(&input);
    assert!(result.is_read_only());
    assert_eq!(result.status(), PreflightStatus::ChecksPassed);
    assert_eq!(input.snapshot().solver_readiness().as_str(), "NOT_RUN");
    assert_eq!(fs::read(&path).unwrap(), bytes);
}
mod f054;
