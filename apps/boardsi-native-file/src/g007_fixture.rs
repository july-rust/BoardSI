//! Shared G002 and Qt qualification coupons.
use super::{
    f055_fixture::evidence,
    f066_fixture::{meta, readiness_board},
};
use boardsi_model::*;

fn known<T>(value: T) -> Property<T> {
    Property::Confirmed {
        value,
        source: evidence(),
    }
}
pub(crate) fn um(n: i128) -> Rational {
    Rational::new(n, 1_000_000).unwrap()
}
pub(crate) fn rect(b: &BoardModel, x: i64, y: i64) -> Boundary {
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

pub(crate) fn coupon(lower: i128, bottom: bool) -> BoardModel {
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
