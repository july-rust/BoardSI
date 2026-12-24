//! Shared F063/F066 fixtures for saved-file qualification only.
use super::{f050_fixture::board, f055_fixture::complete_board, f062_fixture::physical_board};
use boardsi_model::*;

pub(super) fn readiness_board(case: &str) -> Option<BoardModel> {
    let mut model = match case {
        "single" | "missing-paths" | "material" | "collision" => complete_board(false, true),
        "differential" => complete_board(true, false),
        "incomplete" => return Some(board(false, false)),
        "mixed" => return physical_board("mixed"),
        _ => return None,
    };
    match case {
        "single" | "material" => {
            bridge(&mut model, 4, 5);
            bridge(&mut model, 6, 7);
            if case == "material" {
                model.stackup.layers[1].material = None;
            }
        }
        "differential" => {
            bridge(&mut model, 0, 2);
            bridge(&mut model, 1, 3);
            bridge(&mut model, 6, 7);
        }
        "collision" => model.traces[2].centreline[0].ticks[1] = -50,
        _ => {}
    }
    Some(model)
}

pub(super) fn meta(b: &BoardModel, kind: ObjectKind, name: &str) -> ObjectMeta {
    let mut meta = b.traces[0].meta.clone();
    meta.id = ObjectId::new(&b.sources[0].id, kind, name, "");
    meta
}

pub(super) fn edge(b: &mut BoardModel, a: usize, z: usize, evidence: ConnectionEvidence) {
    let name = format!("edge-{}", b.connectivity.edges.len());
    b.connectivity.edges.push(ConnectivityEdge {
        meta: meta(b, ObjectKind::Edge, &name),
        a: b.connectivity.nodes[a].meta.id.clone(),
        b: b.connectivity.nodes[z].meta.id.clone(),
        evidence,
    });
}

pub(super) fn contact(b: &mut BoardModel, a: usize, z: usize) {
    let evidence = "F056 synthetic endpoint".to_owned();
    edge(b, a, z, ConnectionEvidence::SameLayerContact { evidence });
}

// Join two F043 endpoints only through explicit, strictly interior witnesses.
pub(super) fn bridge(b: &mut BoardModel, a: usize, z: usize) {
    let left = b.connectivity.nodes[a].clone();
    let right = b.connectivity.nodes[z].clone();
    let data = |node: &ConnectivityNode| match node.site {
        ContactSite::TraceVertex(i) => {
            let t = b
                .traces
                .iter()
                .find(|t| t.meta.id == node.conductor)
                .unwrap();
            (t.centreline[i].clone(), t.net.clone())
        }
        ContactSite::ViaCentre => {
            let v = b.vias.iter().find(|v| v.meta.id == node.conductor).unwrap();
            (v.position.clone(), v.net.clone())
        }
        _ => unreachable!(),
    };
    let (p, net) = data(&left);
    let (q, _) = data(&right);
    let y = p.ticks[1];
    let corners = [[-10, y - 10], [1010, y - 10], [1010, y + 10], [-10, y + 10]];
    let point = |ticks| Point {
        frame: p.frame.clone(),
        ticks,
    };
    let segments = (0..4)
        .map(|i| BoundarySegment::Line {
            start: point(corners[i]),
            end: point(corners[(i + 1) % 4]),
        })
        .collect();
    let area = meta(b, ObjectKind::Area, &format!("area-{a}"));
    let id = area.id.clone();
    b.areas.push(CopperArea {
        meta: area,
        layer: left.layer.clone(),
        net,
        outer: Boundary { segments },
        cutouts: vec![],
    });
    let start = b.connectivity.nodes.len();
    for (index, point) in [(a, p), (z, q)] {
        b.connectivity.nodes.push(ConnectivityNode {
            meta: meta(b, ObjectKind::Node, &format!("inside-{index}")),
            conductor: id.clone(),
            layer: left.layer.clone(),
            site: ContactSite::AreaInterior(point),
        });
    }
    contact(b, a, start);
    contact(b, z, start + 1);
    let proof = ConnectionEvidence::AreaContinuity { area: id };
    edge(b, start, start + 1, proof);
}
