//! F053: scoped input checks, never authorization or physical SI qualification.
use crate::SolverInputHandoff;
use boardsi_import::material_contract::{audit_material, CopperSurface, MaterialAuditError};
use boardsi_model::{FrequencyGridPoint, Layer, LayerKind, Material, ObjectId, Rational};
use std::cmp::Ordering;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum PreflightStatus {
    ChecksPassed,
    Blocked,
}

impl PreflightStatus {
    pub const fn as_str(self) -> &'static str {
        match self {
            Self::ChecksPassed => "CHECKS_PASSED",
            Self::Blocked => "BLOCKED",
        }
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum PreflightIssue {
    MissingStackup,
    MissingCopper,
    MissingDielectric,
    FrequencyBoundary,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum LayerInputError {
    MissingDimensions,
    InvalidDimensions,
    MissingMaterial,
    UnsupportedLayer,
    Material(MaterialAuditError),
    FrequencyBoundary,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct LayerPreflight {
    pub layer_id: ObjectId,
    pub dimensions: Result<(), LayerInputError>,
    pub material: Result<(), LayerInputError>,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum PhysicalCheckNotEvaluated {
    ElectricalConnectivity,
    PhysicalPortValidity,
    ReferencePlaneContinuity,
    ReturnPath,
    CoupledLineExtraction,
    ViaAndThreeDimensionalModel,
    RlgcExtraction,
    PhysicalSolverModelQualification,
}

/// Diagnostic receipt only. No API converts it to a solver authorization.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct SolverInputPreflight {
    snapshot_digest: [u8; 32],
    native_document_digest: [u8; 32],
    board_model_digest: [u8; 32],
    port_id: u64,
    signal_id: u64,
    profile_id: u64,
    read_only: bool,
    issues: Vec<PreflightIssue>,
    layers: Vec<LayerPreflight>,
}

impl SolverInputPreflight {
    /// Inspect only the historical verified input, never a live source path.
    ///
    /// ```compile_fail
    /// use boardsi_model::BoardModel;
    /// use boardsi_native::SolverInputPreflight;
    /// fn unverified(board: &BoardModel) {
    ///     let _ = SolverInputPreflight::inspect(board);
    /// }
    /// ```
    pub fn inspect(input: &SolverInputHandoff) -> Self {
        let snapshot = input.snapshot();
        let board = input.model();
        let mut issues = Vec::new();
        let mut layers: Vec<_> = board.stackup.layers.iter().collect();
        layers.sort_by_key(|layer| layer.order);
        if layers.is_empty() {
            issues.push(PreflightIssue::MissingStackup);
        }
        if !layers.iter().any(|layer| layer.kind == LayerKind::Copper) {
            issues.push(PreflightIssue::MissingCopper);
        }
        if !layers
            .iter()
            .any(|layer| matches!(layer.kind, LayerKind::Dielectric(_)))
        {
            issues.push(PreflightIssue::MissingDielectric);
        }
        let points = input.frequency_grid_snapshot().grid().points();
        // F045 guarantees monotonic order, exact endpoints and an exact DC
        // prefix when selected. Do not regenerate or copy the grid.
        let endpoints = match (points.first(), points.last()) {
            (Some(FrequencyGridPoint::ExactHz(lo)), Some(FrequencyGridPoint::ExactHz(hi))) => {
                Some((*lo, *hi))
            }
            _ => None,
        };
        if endpoints.is_none() {
            issues.push(PreflightIssue::FrequencyBoundary);
        }
        let layers = layers
            .into_iter()
            .map(|layer| {
                let dimensions = check_dimensions(layer);
                let material = match layer.kind {
                    LayerKind::Other => Err(LayerInputError::UnsupportedLayer),
                    _ => match layer
                        .material
                        .as_ref()
                        .and_then(|id| board.materials.iter().find(|m| &m.meta.id == id))
                    {
                        Some(material) => match endpoints {
                            Some((lo, hi)) => check_material(layer, material, lo, hi),
                            None => Err(LayerInputError::FrequencyBoundary),
                        },
                        None => Err(LayerInputError::MissingMaterial),
                    },
                };
                LayerPreflight {
                    layer_id: layer.meta.id.clone(),
                    dimensions,
                    material,
                }
            })
            .collect();
        Self {
            snapshot_digest: snapshot.digest(),
            native_document_digest: snapshot.native_document_sha256(),
            board_model_digest: snapshot.board_model_digest(),
            port_id: snapshot.port_configuration_id(),
            signal_id: snapshot.signal_definition_id(),
            profile_id: snapshot.frequency_profile_id(),
            read_only: input.is_read_only(),
            issues,
            layers,
        }
    }

    pub fn status(&self) -> PreflightStatus {
        if self.issues.is_empty()
            && self
                .layers
                .iter()
                .all(|layer| layer.dimensions.is_ok() && layer.material.is_ok())
        {
            PreflightStatus::ChecksPassed
        } else {
            PreflightStatus::Blocked
        }
    }

    pub fn snapshot_digest(&self) -> [u8; 32] {
        self.snapshot_digest
    }

    pub fn native_document_digest(&self) -> [u8; 32] {
        self.native_document_digest
    }

    pub fn board_model_digest(&self) -> [u8; 32] {
        self.board_model_digest
    }

    pub fn port_id(&self) -> u64 {
        self.port_id
    }

    pub fn signal_id(&self) -> u64 {
        self.signal_id
    }

    pub fn profile_id(&self) -> u64 {
        self.profile_id
    }

    pub fn is_read_only(&self) -> bool {
        self.read_only
    }

    pub fn issues(&self) -> &[PreflightIssue] {
        &self.issues
    }

    pub fn layers(&self) -> &[LayerPreflight] {
        &self.layers
    }

    pub fn physical_not_evaluated(&self) -> &'static [PhysicalCheckNotEvaluated] {
        use PhysicalCheckNotEvaluated::*;
        &[
            ElectricalConnectivity,
            PhysicalPortValidity,
            ReferencePlaneContinuity,
            ReturnPath,
            CoupledLineExtraction,
            ViaAndThreeDimensionalModel,
            RlgcExtraction,
            PhysicalSolverModelQualification,
        ]
    }
}

fn check_dimensions(layer: &Layer) -> Result<(), LayerInputError> {
    // F048/F049 Native admission already checks unique layer order, positive
    // supplied thickness and contiguous supplied adjacent faces. Missing
    // dimensions are legal in storage but block this narrower preflight.
    let (Some(z), Some(t)) = (layer.z_m.value(), layer.thickness_m.value()) else {
        return Err(LayerInputError::MissingDimensions);
    };
    if !t.positive() || z.checked_add(*t).is_err() {
        return Err(LayerInputError::InvalidDimensions);
    }
    Ok(())
}

// Convert a finite nonnegative binary64 band bound to an exact rational when
// representable by the existing checked canonical arithmetic. Failure is a
// conservative block, never an approximate acceptance at a rounded boundary.
fn band_rational(value: f64) -> Option<Rational> {
    if !value.is_finite() || value < 0.0 {
        return None;
    }
    if value == 0.0 {
        return Some(Rational::integer(0));
    }
    let bits = value.to_bits();
    let exponent = ((bits >> 52) & 0x7ff) as i32;
    let mantissa = (bits & ((1_u64 << 52) - 1)) | if exponent == 0 { 0 } else { 1_u64 << 52 };
    let trailing = mantissa.trailing_zeros();
    let significand = i128::from(mantissa >> trailing);
    let shift = exponent.max(1) - 1023 - 52 + trailing as i32;
    let power = |n: u32| 1_i128.checked_shl(n).filter(|x| *x > 0);
    if shift >= 0 {
        Rational::new(significand.checked_mul(power(shift as u32)?)?, 1).ok()
    } else {
        Rational::new(significand, power(shift.unsigned_abs())?).ok()
    }
}

fn check_material(
    layer: &Layer,
    material: &Material,
    lo: Rational,
    hi: Rational,
) -> Result<(), LayerInputError> {
    let lo_hz = lo
        .to_f64()
        .map_err(|_| LayerInputError::FrequencyBoundary)?;
    let hi_hz = hi
        .to_f64()
        .map_err(|_| LayerInputError::FrequencyBoundary)?;
    // No fabricated smooth copper, complex permittivity or explicit lossless
    // evidence. C004 is deliberately limited to its existing assumed contract.
    for hz in [lo_hz, hi_hz] {
        audit_material(layer, material, hz, &CopperSurface::Unknown, None, false)
            .map_err(LayerInputError::Material)?;
    }
    let band = material
        .valid_band
        .value()
        .ok_or(LayerInputError::Material(
            MaterialAuditError::MissingRequiredData,
        ))?;
    let min = band_rational(band.min_hz).ok_or(LayerInputError::FrequencyBoundary)?;
    let max = band_rational(band.max_hz).ok_or(LayerInputError::FrequencyBoundary)?;
    let lower = lo
        .checked_cmp(min)
        .map_err(|_| LayerInputError::FrequencyBoundary)?;
    let upper = hi
        .checked_cmp(max)
        .map_err(|_| LayerInputError::FrequencyBoundary)?;
    if lower == Ordering::Less || upper == Ordering::Greater {
        return Err(LayerInputError::Material(
            MaterialAuditError::OutsideValidBand,
        ));
    }
    Ok(())
}
