use super::{
    capture, f055_fixture::evidence, f066_fixture::readiness_board, meta, save, Directory,
};
use boardsi_model::*;
use boardsi_native::{
    cross_section::{extract, Rejection::*, Structure::*},
    SolverReadinessStatus::*,
};

fn known<T>(value: T) -> Property<T> {
    Property::Confirmed {
        value,
        source: evidence(),
    }
}
fn um(n: i128) -> Rational {
    Rational::new(n, 1_000_000).unwrap()
}
fn rect(b: &BoardModel, x: i64, y: i64) -> Boundary {
    let corners = [[-100, -2500], [x, -2500], [x, y], [-100, y]];
    let point = |i: usize| Point {
        frame: b.frames[0].meta.id.clone(),
        ticks: corners[i % 4],
    };
    Boundary {
        segments: (0..4)
            .map(|i| BoundarySegment::Line {
                start: point(i),
                end: point(i + 1),
            })
            .collect(),
    }
}

fn coupon(lower: i128, bottom: bool) -> BoardModel {
    let mut b = readiness_board("single").unwrap();
    b.traces = b.traces[2..4].to_vec();
    b.connectivity.nodes = b.connectivity.nodes[4..]
        .iter()
        .filter(|n| n.meta.id.source_object != "floating-contact")
        .cloned()
        .collect();
    b.traces[0].width_m = um(300);
    for p in &mut b.traces[1].centreline {
        p.ticks[1] -= 2000
    }
    for s in &mut b.areas[1].outer.segments {
        if let BoundarySegment::Line { start, end } = s {
            start.ticks[1] -= 2000;
            end.ticks[1] -= 2000;
        }
    }
    for n in &mut b.connectivity.nodes {
        if n.conductor == b.areas[1].meta.id {
            if let ContactSite::AreaInterior(p) = &mut n.site {
                p.ticks[1] -= 2000
            }
        }
    }
    b.materials[1].dk = super::f055_fixture::assumed(3.4);
    b.materials[1].valid_band = super::f055_fixture::assumed(FrequencyRange {
        min_hz: 0.,
        max_hz: 30e9,
    });
    let templates = std::mem::take(&mut b.stackup.layers);
    let mut stack = vec![("L1", 50), ("sub", lower), ("lower", 35)];
    if lower != 200 {
        stack.splice(0..0, [("upper", 35), ("super", 750 - lower)]);
    }
    if bottom {
        stack.reverse()
    }
    let mut z = 0;
    for (i, (name, h)) in stack.into_iter().enumerate() {
        let mut l = templates[i % 2].clone();
        l.meta = meta(&b, ObjectKind::Layer, name);
        l.name = name.into();
        l.order = i as u32;
        l.z_m = known(um(z));
        l.thickness_m = known(um(h));
        z += h;
        if name == "upper" || name == "lower" {
            b.areas.push(CopperArea {
                meta: meta(&b, ObjectKind::Area, name),
                layer: l.meta.id.clone(),
                net: b.traces[1].net.clone(),
                outer: rect(&b, 1100, 1500),
                cutouts: vec![],
            });
        }
        b.stackup.layers.push(l);
    }
    b.outlines.push(Outline {
        meta: meta(&b, ObjectKind::Outline, "board"),
        outer: rect(&b, 1200, 1600),
        cutouts: vec![],
    });
    b
}

#[test]
fn g002_saved_sections() {
    let dir = Directory::new();
    let mut previous: Option<boardsi_native::cross_section::Extraction> = None;
    for (n, bottom, kind, upper) in [
        (375, false, Stripline, Some(0.000375)),
        (275, false, Stripline, Some(0.000475)),
        (200, false, Microstrip { bottom: false }, None),
        (200, true, Microstrip { bottom: true }, None),
    ] {
        let b = coupon(n, bottom);
        let path = dir.0.join(format!("{n}-{bottom}.bsi"));
        save(&path, &b).unwrap();
        let bytes = std::fs::read(&path).unwrap();
        let input = capture(&path);
        assert_eq!(bytes, std::fs::read(&path).unwrap());
        std::fs::remove_file(path).unwrap();
        if let Some(old) = previous {
            assert!(old.for_input(&input).is_none())
        }
        let result = extract(&input, kind).unwrap();
        assert_eq!(result.snapshot_digest(), input.snapshot().digest());
        let s = result.for_input(&input).unwrap();
        assert_eq!(s.structure, kind);
        assert_eq!(s.trace, b.traces[0].meta.id);
        assert_eq!(s.layer, b.traces[0].layer);
        assert_eq!(Some(&s.signal), b.traces[0].net.as_ref());
        assert_eq!(Some(&s.reference), b.traces[1].net.as_ref());
        assert_eq!(
            (s.width_m, s.thickness_m, s.length_m),
            (0.0003, 0.00005, 0.001)
        );
        assert_eq!((s.half_span_m, s.domain_height_m), (0.0012, 0.0008));
        assert_eq!(s.lower.height_m, n as f64 / 1e6);
        assert_eq!(s.lower.plane.source_object, "lower");
        assert_eq!(s.lower.dielectric.source_object, "sub");
        assert_eq!(s.upper.as_ref().map(|g| g.height_m), upper);
        if let Some(g) = &s.upper {
            assert_eq!(g.plane.source_object, "upper");
            assert_eq!(g.dielectric.source_object, "super");
        }
        for g in std::iter::once(&s.lower).chain(&s.upper) {
            assert_eq!(g.dk, 3.4);
            assert_eq!(g.material, b.materials[1].meta.id);
            assert_eq!(g.band.max_hz, 30e9);
        }
        previous = Some(result);
    }
}

#[test]
fn g002_rejections() {
    let dir = Directory::new();
    let check = |name: &str, b: BoardModel, reason| {
        let path = dir.0.join(format!("{name}.bsi"));
        save(&path, &b).unwrap();
        assert_eq!(
            extract(&capture(&path), Stripline).unwrap_err(),
            reason,
            "{name}"
        );
    };
    for (case, reason) in [
        ("material", Readiness(Blocked)),
        ("missing-paths", Readiness(Indeterminate)),
        ("differential", Selection),
    ] {
        check(case, readiness_board(case).unwrap(), reason)
    }
    let make = || coupon(275, false);
    let mut b = make();
    let mut other = b.materials[1].clone();
    other.meta = meta(&b, ObjectKind::Material, "other");
    other.name = "other".into();
    other.dk = super::f055_fixture::assumed(4.0);
    b.stackup.layers[1].material = Some(other.meta.id.clone());
    b.materials.push(other);
    check("mixed", b, InvalidMaterial);
    let mut b = make();
    b.materials[1].valid_band = super::f055_fixture::assumed(FrequencyRange {
        min_hz: 0.,
        max_hz: 1e9,
    });
    check("band", b, Readiness(Blocked));
    let mut b = make();
    b.traces[1].width_m = um(2000);
    check("interference", b, Interference);
    let mut b = make();
    b.outlines.clear();
    check("outline", b, Coverage);
    let mut b = make();
    b.areas.pop();
    check("missing", b, Coverage);
    let mut b = make();
    b.areas[2].outer = rect(&b, 999, 1600);
    check("short", b, Coverage);
    let mut b = make();
    b.areas[3].outer = rect(&b, 1100, 1299);
    check("narrow", b, Coverage);
    let mut b = make();
    b.areas[2].net = b.traces[0].net.clone();
    check("net", b, Coverage);
    let mut b = make();
    let hole = Cutout {
        meta: meta(&b, ObjectKind::Cutout, "slot"),
        boundary: b.areas[0].outer.clone(),
    };
    b.areas[2].cutouts.push(hole);
    check("void", b, Coverage);
    let mut b = make();
    b.traces[0].width_m = um(301);
    check("grid", b, Grid);
    let mut b = make();
    b.stackup.layers[1].thickness_m = super::f055_fixture::assumed(um(475));
    check("assumed", b, UnsupportedEvidence);
    let mut b = make();
    let mut branch = b.traces[0].clone();
    branch.meta = meta(&b, ObjectKind::Trace, "branch");
    branch.centreline[1].ticks = [0, 500];
    b.traces.push(branch);
    check("branch", b, Interference);
    let mut b = make();
    b.areas[0].outer = rect(&b, 1100, 500);
    check("width", b, Interference);
    let mut b = make();
    let mut p = b.traces[0].centreline[0].clone();
    p.ticks = [500, 110];
    b.traces[0].centreline.insert(1, p);
    b.connectivity.nodes[1].site = ContactSite::TraceVertex(2);
    check("bend", b, InvalidRoute);
}
mod g003;
mod g004;
mod g005;
mod g006;
