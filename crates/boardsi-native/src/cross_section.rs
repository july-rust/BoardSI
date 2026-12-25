//! G_002. Exact, isolated, axis-aligned Native coupon extraction.
//! No field solve or electrical return-path certification.
use crate::{SolverInputHandoff, SolverReadinessAssessment, SolverReadinessStatus};
use boardsi_model::*;
use std::cmp::Ordering;

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Rejection {
    Readiness(SolverReadinessStatus),
    Selection,
    InvalidRoute,
    Interference,
    Coverage,
    InvalidStackup,
    InvalidMaterial,
    Grid,
    Arithmetic,
    UnsupportedEvidence,
}
use Rejection::*;
type Checked<T> = Result<T, Rejection>;
impl From<ModelError> for Rejection {
    fn from(_: ModelError) -> Self {
        Arithmetic
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Structure {
    Stripline,
    /// Explicit exposed-air model, with local up pointing out of the PCB.
    Microstrip {
        bottom: bool,
    },
}

#[derive(Debug, PartialEq)]
pub struct Gap {
    pub plane: ObjectId,
    pub area: ObjectId,
    pub dielectric: ObjectId,
    pub material: ObjectId,
    pub band: FrequencyRange,
    /// Synthetic assumption audited by F053, never a measured value.
    pub dk: f64,
    pub height_m: f64,
}

#[derive(Debug, PartialEq)]
pub struct Section {
    pub structure: Structure,
    pub signal: ObjectId,
    pub reference: ObjectId,
    pub trace: ObjectId,
    pub layer: ObjectId,
    pub length_m: f64,
    pub width_m: f64,
    pub thickness_m: f64,
    pub lower: Gap,
    pub upper: Option<Gap>,
    pub half_span_m: f64,
    pub domain_height_m: f64,
}

/// Keep the historical data private until the caller supplies the current capture.
#[derive(Debug)]
pub struct Extraction {
    digest: [u8; 32],
    section: Section,
}
impl Extraction {
    pub fn for_input(&self, current: &SolverInputHandoff) -> Option<&Section> {
        (current.snapshot().digest() == self.digest).then_some(&self.section)
    }
    pub fn snapshot_digest(&self) -> [u8; 32] {
        self.digest
    }
}

fn um(n: i128) -> Checked<Rational> {
    Ok(Rational::new(n, 1_000_000)?)
}
fn sub(a: Rational, b: Rational) -> Checked<Rational> {
    Ok(a.checked_add(b.checked_neg()?)?)
}
fn le(a: Rational, b: Rational) -> Checked<bool> {
    Ok(a.checked_cmp(b)? != Ordering::Greater)
}
fn confirmed<T: Copy>(p: &Property<T>) -> Checked<T> {
    match p {
        Property::Confirmed { value, .. } => Ok(*value),
        _ => Err(UnsupportedEvidence),
    }
}
type XY = [Rational; 2];
fn xy(board: &BoardModel, p: &Point) -> Checked<XY> {
    Ok(board
        .frames
        .iter()
        .find(|f| f.meta.id == p.frame)
        .ok_or(InvalidRoute)?
        .exact_m(p)?)
}

struct Rect {
    lo: XY,
    hi: XY,
}
impl Rect {
    fn read(b: &BoardModel, boundary: &Boundary) -> Checked<Self> {
        if boundary.segments.len() != 4 {
            return Err(Coverage);
        }
        let mut corners = Vec::new();
        for (i, s) in boundary.segments.iter().enumerate() {
            let BoundarySegment::Line { start, end } = s else {
                return Err(Coverage);
            };
            let BoundarySegment::Line { start: next, .. } = &boundary.segments[(i + 1) % 4] else {
                return Err(Coverage);
            };
            let a = xy(b, start)?;
            let z = xy(b, end)?;
            if z != xy(b, next)? || (a[0] == z[0]) == (a[1] == z[1]) || corners.contains(&a) {
                return Err(Coverage);
            }
            corners.push(a);
        }
        let mut lo = corners[0];
        let mut hi = corners[0];
        for p in &corners {
            for i in 0..2 {
                if le(p[i], lo[i])? {
                    lo[i] = p[i]
                }
                if le(hi[i], p[i])? {
                    hi[i] = p[i]
                }
            }
        }
        for [x, y] in corners {
            if ![lo[0], hi[0]].contains(&x) || ![lo[1], hi[1]].contains(&y) {
                return Err(Coverage);
            }
        }
        Ok(Self { lo, hi })
    }
    fn covers(&self, r: &Self) -> Checked<bool> {
        for i in 0..2 {
            if !le(self.lo[i], r.lo[i])? || !le(r.hi[i], self.hi[i])? {
                return Ok(false);
            }
        }
        Ok(true)
    }
    fn outside(&self, i: usize, r: &Self) -> Checked<bool> {
        Ok(!le(r.lo[i], self.hi[i])? || !le(self.lo[i], r.hi[i])?)
    }
}

struct Route<'a> {
    trace: &'a Trace,
    span: Rect,
    transverse: usize,
    half_width: Rational,
    length: Rational,
}
impl<'a> Route<'a> {
    fn read(b: &'a BoardModel, near: &PhysicalPort, far: &PhysicalPort) -> Checked<Self> {
        let node = |id: &ObjectId| {
            b.connectivity
                .nodes
                .iter()
                .find(|n| n.meta.id == *id)
                .ok_or(Selection)
        };
        let a = node(&near.signal_contact)?;
        let z = node(&far.signal_contact)?;
        let t = b
            .traces
            .iter()
            .find(|t| t.meta.id == a.conductor)
            .ok_or(Selection)?;
        let [p, q] = t.centreline.as_slice() else {
            return Err(InvalidRoute);
        };
        if z.conductor != a.conductor
            || t.net.as_ref() != Some(&near.signal_net)
            || !matches!(
                (&a.site, &z.site),
                (ContactSite::TraceVertex(0), ContactSite::TraceVertex(1))
                    | (ContactSite::TraceVertex(1), ContactSite::TraceVertex(0))
            )
        {
            return Err(Selection);
        }
        let mut lo = xy(b, p)?;
        let mut hi = xy(b, q)?;
        let i = usize::from(lo[0] != hi[0]);
        let j = 1 - i;
        if lo[i] != hi[i] || lo[j] == hi[j] {
            return Err(InvalidRoute);
        }
        for port in [near, far] {
            let n = port.terminal_plane;
            if [n.normal_x, n.normal_y][i] != 0 {
                return Err(Selection);
            }
        }
        if !le(lo[j], hi[j])? {
            std::mem::swap(&mut lo, &mut hi)
        }
        let half_width = t.width_m.checked_mul(Rational::new(1, 2)?)?;
        if !half_width.positive() || le(um(1200)?, half_width)? {
            return Err(Grid);
        }
        lo[i] = sub(lo[i], um(1200)?)?;
        hi[i] = hi[i].checked_add(um(1200)?)?;
        Ok(Self {
            trace: t,
            span: Rect { lo, hi },
            transverse: i,
            half_width,
            length: sub(hi[j], lo[j])?,
        })
    }

    fn check_domain(&self, b: &BoardModel, reference: &ObjectId) -> Checked<()> {
        let [outline] = b.outlines.as_slice() else {
            return Err(Coverage);
        };
        if !outline.cutouts.is_empty() || !Rect::read(b, &outline.outer)?.covers(&self.span)? {
            return Err(Coverage);
        }
        if !b.arcs.is_empty() || !b.pads.is_empty() || !b.vias.is_empty() || !b.drills.is_empty() {
            return Err(Interference);
        }
        let i = self.transverse;
        let margin = sub(um(1200)?, self.half_width)?;
        for t in &b.traces {
            if t.meta.id == self.trace.meta.id {
                continue;
            }
            let [a, z] = t.centreline.as_slice() else {
                return Err(Interference);
            };
            let y = xy(b, a)?[i];
            if t.layer != self.trace.layer || t.net.as_ref() != Some(reference) || xy(b, z)?[i] != y
            {
                return Err(Interference);
            }
            let radius = t.width_m.checked_mul(Rational::new(1, 2)?)?;
            if le(self.span.lo[i], y.checked_add(radius)?)? && le(sub(y, radius)?, self.span.hi[i])?
            {
                return Err(Interference);
            }
        }
        for area in &b.areas {
            if !area.cutouts.is_empty() {
                return Err(Coverage);
            }
            if area.layer != self.trace.layer {
                continue;
            }
            let r = Rect::read(b, &area.outer)?;
            // F056 area-continuity witnesses may overlap the trace only
            // within its existing width throughout the port interval.
            if area.net == self.trace.net
                && le(self.span.lo[i].checked_add(margin)?, r.lo[i])?
                && le(r.hi[i], sub(self.span.hi[i], margin)?)?
            {
                continue;
            }
            if area.net.as_ref() == Some(reference) && r.outside(i, &self.span)? {
                continue;
            }
            return Err(Interference);
        }
        Ok(())
    }
}

fn gap(
    b: &BoardModel,
    span: &Rect,
    reference: &ObjectId,
    plane: &Layer,
    d: &Layer,
) -> Checked<Gap> {
    if plane.kind != LayerKind::Copper || !matches!(d.kind, LayerKind::Dielectric(_)) {
        return Err(InvalidStackup);
    }
    let mut areas = b.areas.iter().filter(|a| a.layer == plane.meta.id);
    let a = areas.next().ok_or(Coverage)?;
    if areas.next().is_some()
        || a.net.as_ref() != Some(reference)
        || !Rect::read(b, &a.outer)?.covers(span)?
    {
        return Err(Coverage);
    }
    let m = b
        .materials
        .iter()
        .find(|m| Some(&m.meta.id) == d.material.as_ref())
        .ok_or(InvalidMaterial)?;
    let dk = *m.dk.value().ok_or(InvalidMaterial)?;
    if !dk.is_finite() || dk < 1.0 {
        return Err(InvalidMaterial);
    }
    Ok(Gap {
        plane: plane.meta.id.clone(),
        area: a.meta.id.clone(),
        dielectric: d.meta.id.clone(),
        material: m.meta.id.clone(),
        band: *m.valid_band.value().ok_or(InvalidMaterial)?,
        dk,
        height_m: confirmed(&d.thickness_m)?.to_f64()?,
    })
}

/// PH-05/06 A and PH-07 A. The caller explicitly selects the exterior
/// boundary. No implicit mask, air substitution or material defaults.
pub fn extract(input: &SolverInputHandoff, structure: Structure) -> Checked<Extraction> {
    let status = SolverReadinessAssessment::inspect(input).status();
    if status != SolverReadinessStatus::PreflightsPassed {
        return Err(Readiness(status));
    }
    let b = input.model();
    if b.persistence_read_only || input.drill_evidence().is_some() {
        return Err(UnsupportedEvidence);
    }
    let ports = input.port_configuration().ok_or(Selection)?;
    let [near, far] = ports.ports.as_slice() else {
        return Err(Selection);
    };
    let SignalNets::Single(signal) = &input.signal_definition().ok_or(Selection)?.nets else {
        return Err(Selection);
    };
    if ports.kind != PortConfigurationType::SingleEnded || signal != &near.signal_net {
        return Err(Selection);
    }
    let reference = &near.reference_net;
    let route = Route::read(b, near, far)?;
    route.check_domain(b, reference)?;
    let mut layers: Vec<_> = b.stackup.layers.iter().collect();
    layers.sort_by_key(|l| l.order);
    for l in &layers {
        confirmed(&l.z_m)?;
        confirmed(&l.thickness_m)?;
    }
    for pair in layers.windows(2) {
        if confirmed(&pair[0].z_m)?.checked_add(confirmed(&pair[0].thickness_m)?)?
            != confirmed(&pair[1].z_m)?
        {
            return Err(InvalidStackup);
        }
    }
    // Local order from lower plane towards air or the upper plane.
    if structure != (Structure::Microstrip { bottom: true }) {
        layers.reverse()
    }
    let (ground, d, s, above) = match (structure, layers.as_slice()) {
        (Structure::Stripline, [g, d, s, u, p]) => (*g, *d, *s, Some((*u, *p))),
        (Structure::Microstrip { .. }, [g, d, s]) => (*g, *d, *s, None),
        _ => return Err(InvalidStackup),
    };
    if s.kind != LayerKind::Copper || s.meta.id != route.trace.layer {
        return Err(InvalidStackup);
    }
    let lower = gap(b, &route.span, reference, ground, d)?;
    let mut height = confirmed(&d.thickness_m)?;
    let thickness = confirmed(&s.thickness_m)?;
    height = height.checked_add(thickness)?;
    let upper = if let Some((u, p)) = above {
        let g = gap(b, &route.span, reference, p, u)?;
        // No side-fill interface is recorded inside the copper band.
        if g.material != lower.material {
            return Err(InvalidMaterial);
        }
        height = height.checked_add(confirmed(&u.thickness_m)?)?;
        Some(g)
    } else {
        if le(um(800)?, height)? {
            return Err(Grid);
        }
        height = um(800)?;
        None
    };
    // Alignment at n=64 implies alignment at n=128. Bound the finer mesh.
    let scale = Rational::new(64, 1)?
        .checked_mul(Rational::new(height.denominator(), height.numerator())?)?;
    for v in [
        um(1200)?,
        route.half_width,
        thickness,
        confirmed(&d.thickness_m)?,
    ] {
        let cells = v.checked_mul(scale)?;
        if cells.denominator() != 1
            || !cells.positive()
            || cells.numerator() > (240000 / 129 - 1) / 4
        {
            return Err(Grid);
        }
    }
    Ok(Extraction {
        digest: input.snapshot().digest(),
        section: Section {
            structure,
            signal: signal.clone(),
            reference: reference.clone(),
            trace: route.trace.meta.id.clone(),
            layer: s.meta.id.clone(),
            length_m: route.length.to_f64()?,
            width_m: route.trace.width_m.to_f64()?,
            thickness_m: thickness.to_f64()?,
            lower,
            upper,
            half_span_m: um(1200)?.to_f64()?,
            domain_height_m: height.to_f64()?,
        },
    })
}
