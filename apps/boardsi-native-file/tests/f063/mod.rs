use super::{board, bridge, capture, f055_fixture, f062_fixture, save, Directory};
use boardsi_native::{
    ElectricalConnectivityPreflight, PhysicalCheckNotEvaluated::*, PhysicalPortPreflight,
    SolverInputPreflight, SolverReadinessAssessment as Assessment, SolverReadinessStatus::*,
};
use std::fs;

#[test]
fn f063_persisted_assessment() {
    let dir = Directory::new();
    let connected = || {
        let mut model = f055_fixture::complete_board(false, true);
        bridge(&mut model, 4, 5);
        bridge(&mut model, 6, 7);
        model
    };
    let missing_paths = f055_fixture::complete_board(false, true);
    let mut differential = f055_fixture::complete_board(true, false);
    bridge(&mut differential, 0, 2);
    bridge(&mut differential, 1, 3);
    bridge(&mut differential, 6, 7);
    let mut collision = f055_fixture::complete_board(false, true);
    collision.traces[2].centreline[0].ticks[1] = -50;
    let mut missing_material = connected();
    missing_material.stackup.layers[1].material = None;
    let mixed = f062_fixture::physical_board("mixed").unwrap();
    let mut digests = std::collections::HashSet::new();
    for (case, model, expected) in [
        ("single", connected(), PreflightsPassed),
        ("differential", differential, PreflightsPassed),
        ("missing-paths", missing_paths, Indeterminate),
        ("material", missing_material, Blocked),
        ("collision", collision, Blocked),
        ("incomplete", board(false, false), Blocked),
        ("mixed", mixed, Blocked),
    ] {
        let path = dir.0.join(format!("{case}.bsi"));
        save(&path, &model).unwrap();
        let bytes = fs::read(&path).unwrap();
        let input = capture(&path);
        let snapshot = input.snapshot();
        let report = Assessment::inspect(&input);
        assert_eq!(report.status(), expected, "{case}");
        check_worker(&path, expected);
        assert!(digests.insert(report.snapshot_digest()));
        assert_eq!(report.snapshot_digest(), snapshot.digest());
        assert_eq!(report.connectivity().snapshot_digest(), snapshot.digest());
        assert_eq!(report.physical_ports().snapshot_digest(), snapshot.digest());
        assert_eq!(report.input(), &SolverInputPreflight::inspect(&input));
        assert_eq!(
            report.connectivity(),
            &ElectricalConnectivityPreflight::inspect(&input)
        );
        assert_eq!(
            report.physical_ports(),
            &PhysicalPortPreflight::inspect(&input)
        );
        assert_eq!(
            report.physical_not_evaluated().collect::<Vec<_>>(),
            [
                ReferencePlaneContinuity,
                ReturnPath,
                CoupledLineExtraction,
                ViaAndThreeDimensionalModel,
                RlgcExtraction,
                PhysicalSolverModelQualification,
            ]
        );
        assert_eq!(snapshot.solver_readiness().as_str(), "NOT_RUN");
        assert_eq!(snapshot.physical_si().as_str(), "NOT_RUN");
        assert!(snapshot.verify());
        assert_eq!(bytes, fs::read(&path).unwrap());
        fs::remove_file(path).unwrap();
        assert_eq!(report, Assessment::inspect(&input));
    }
}

fn check_worker(path: &std::path::Path, status: boardsi_native::SolverReadinessStatus) {
    use super::f057::{invoke, request};
    use serde_json::json;

    let run = |action: &str| invoke(&request(path, action)).unwrap();
    let action = "assess-solver-readiness";
    let actual = run(action);
    assert_eq!(actual, run(action));
    let capture = run("capture-run-snapshot");
    let mut expected = capture.clone();
    expected["action"] = json!(action);
    expected["assessment_status"] = json!(match status {
        PreflightsPassed => "PREFLIGHTS_PASSED",
        Indeterminate => "INDETERMINATE",
        Blocked => "BLOCKED",
    });
    expected["physical_not_evaluated"] = json!([
        "REFERENCE_PLANE_CONTINUITY",
        "RETURN_PATH",
        "COUPLED_LINE_EXTRACTION",
        "VIA_AND_THREE_DIMENSIONAL_MODEL",
        "RLGC_EXTRACTION",
        "PHYSICAL_SOLVER_MODEL_QUALIFICATION"
    ]);
    for (key, command) in [
        ("input", "preflight-solver-input"),
        ("connectivity", "preflight-connectivity"),
        ("physical_ports", "preflight-physical-port"),
    ] {
        let mut section = run(command);
        for field in capture.as_object().unwrap().keys() {
            section.as_object_mut().unwrap().remove(field);
        }
        expected[key] = section;
    }
    assert_eq!(actual, expected);
}
