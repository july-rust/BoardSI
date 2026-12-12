//! F043 snapshot-bound manual Native Port Configuration edits.
use super::{arg_path, arg_text, fail, file_sha256, native_error, receipt};
use boardsi_model::{
    PortConfiguration, PortConfigurationStatus, PortConfigurationType, PortConfigurations,
    PortDirection, PortEndpoint, PortSignalRole, PortTerminalPlane, PortTermination, PhysicalPort,
    Rational, SignalNets,
};
use boardsi_native::{load, save_new_with_drill_evidence_guarded, NativeError};
use serde_json::{json, Value};
use std::ffi::OsString;

fn decimal(value: &str) -> Result<Rational, String> {
    if value.is_empty() || value.len() > 64 || value.starts_with('-') || value.starts_with('+') {
        return Err(fail("BSI_F043_ZREF"));
    }
    if let Some((numerator, denominator)) = value.split_once('/') {
        if denominator.is_empty()
            || numerator.is_empty()
            || !numerator.bytes().all(|b| b.is_ascii_digit())
            || !denominator.bytes().all(|b| b.is_ascii_digit())
        {
            return Err(fail("BSI_F043_ZREF"));
        }
        let numerator = numerator.parse::<i128>().map_err(|_| fail("BSI_F043_ZREF"))?;
        let denominator = denominator.parse::<i128>().map_err(|_| fail("BSI_F043_ZREF"))?;
        return Rational::new(numerator, denominator).map_err(|_| fail("BSI_F043_ZREF"));
    }
    let (whole, fraction) = value.split_once('.').unwrap_or((value, ""));
    if whole.is_empty()
        || !whole.bytes().all(|b| b.is_ascii_digit())
        || !fraction.bytes().all(|b| b.is_ascii_digit())
        || fraction.len() > 9
    {
        return Err(fail("BSI_F043_ZREF"));
    }
    let scale = 10_i128
        .checked_pow(fraction.len() as u32)
        .ok_or_else(|| fail("BSI_F043_ZREF"))?;
    let whole = whole.parse::<i128>().map_err(|_| fail("BSI_F043_ZREF"))?;
    let fractional = if fraction.is_empty() {
        0
    } else {
        fraction.parse::<i128>().map_err(|_| fail("BSI_F043_ZREF"))?
    };
    let numerator = whole
        .checked_mul(scale)
        .and_then(|v| v.checked_add(fractional))
        .ok_or_else(|| fail("BSI_F043_ZREF"))?;
    Rational::new(numerator, scale).map_err(|_| fail("BSI_F043_ZREF"))
}

fn u64_text(value: &Value, code: &str) -> Result<u64, String> {
    let raw = value.as_str().ok_or_else(|| fail(code))?;
    let parsed = raw.parse::<u64>().map_err(|_| fail(code))?;
    if parsed == 0 || parsed.to_string() != raw {
        return Err(fail(code));
    }
    Ok(parsed)
}

fn i64_text(value: &Value, code: &str) -> Result<i64, String> {
    let raw = value.as_str().ok_or_else(|| fail(code))?;
    let parsed = raw.parse::<i64>().map_err(|_| fail(code))?;
    if parsed.to_string() != raw {
        return Err(fail(code));
    }
    Ok(parsed)
}

fn index(value: &Value, code: &str) -> Result<usize, String> {
    value
        .as_u64()
        .and_then(|n| usize::try_from(n).ok())
        .ok_or_else(|| fail(code))
}

fn signal_net(
    kind: PortConfigurationType,
    nets: &SignalNets,
    number: u8,
) -> Result<(PortEndpoint, PortSignalRole, boardsi_model::ObjectId), String> {
    match (kind, nets, number) {
        (PortConfigurationType::SingleEnded, SignalNets::Single(net), 1) => {
            Ok((PortEndpoint::Near, PortSignalRole::Single, net.clone()))
        }
        (PortConfigurationType::SingleEnded, SignalNets::Single(net), 2) => {
            Ok((PortEndpoint::Far, PortSignalRole::Single, net.clone()))
        }
        (
            PortConfigurationType::Differential,
            SignalNets::Differential { positive, .. },
            1 | 3,
        ) => Ok((
            if number == 1 { PortEndpoint::Near } else { PortEndpoint::Far },
            PortSignalRole::Positive,
            positive.clone(),
        )),
        (
            PortConfigurationType::Differential,
            SignalNets::Differential { negative, .. },
            2 | 4,
        ) => Ok((
            if number == 2 { PortEndpoint::Near } else { PortEndpoint::Far },
            PortSignalRole::Negative,
            negative.clone(),
        )),
        _ => Err(fail("BSI_F043_SIGNAL_MAPPING")),
    }
}

fn parse_port(
    board: &boardsi_model::BoardModel,
    kind: PortConfigurationType,
    signal_nets: &SignalNets,
    value: &Value,
    expected_number: u8,
) -> Result<PhysicalPort, String> {
    let object = value.as_object().ok_or_else(|| fail("BSI_F043_PORT"))?;
    if object.len() != 8
        || value["number"].as_u64() != Some(u64::from(expected_number))
    {
        return Err(fail("BSI_F043_PORT"));
    }
    let signal_index = index(&value["signal_contact_index"], "BSI_F043_SIGNAL_CONTACT")?;
    let reference_index = index(&value["reference_contact_index"], "BSI_F043_REFERENCE_CONTACT")?;
    let signal_contact = board
        .connectivity
        .nodes
        .get(signal_index)
        .ok_or_else(|| fail("BSI_F043_SIGNAL_CONTACT"))?
        .meta
        .id
        .clone();
    let reference_contact = board
        .connectivity
        .nodes
        .get(reference_index)
        .ok_or_else(|| fail("BSI_F043_REFERENCE_CONTACT"))?
        .meta
        .id
        .clone();
    let (endpoint, signal_role, signal_net) =
        signal_net(kind, signal_nets, expected_number)?;
    let reference_net = PortConfigurations::contact_net(board, &reference_contact)
        .map_err(|_| fail("BSI_F043_REFERENCE_CONTACT"))?;
    let zref_ohms = decimal(
        value["zref_ohms"]
            .as_str()
            .ok_or_else(|| fail("BSI_F043_ZREF"))?,
    )?;
    let normal_x = i64_text(&value["normal_x"], "BSI_F043_PLANE")?;
    let normal_y = i64_text(&value["normal_y"], "BSI_F043_PLANE")?;
    let direction = match value["direction"].as_str() {
        Some("Source") => PortDirection::Source,
        Some("Load") => PortDirection::Load,
        _ => return Err(fail("BSI_F043_DIRECTION")),
    };
    let termination = match value["termination"].as_str() {
        Some("Unspecified") => PortTermination::Unspecified,
        Some("Open") => PortTermination::Open,
        Some("Matched") => PortTermination::Matched,
        _ => return Err(fail("BSI_F043_TERMINATION")),
    };
    Ok(PhysicalPort {
        number: expected_number,
        endpoint,
        signal_role,
        direction,
        termination,
        signal_net,
        reference_net,
        signal_contact,
        reference_contact,
        zref_ohms,
        terminal_plane: PortTerminalPlane { normal_x, normal_y },
    })
}

pub(super) fn run(args: &[OsString]) -> Result<Value, String> {
    let source = arg_path(args, 1)?;
    let target = arg_path(args, 2)?;
    let digest = arg_text(args, 3)?;
    let raw = arg_text(args, 4)?;
    if digest.len() != 64
        || !digest.bytes().all(|b| b.is_ascii_hexdigit())
        || raw.len() > 32_000
    {
        return Err(fail("BSI_F043_REQUEST"));
    }
    let digest = digest.to_ascii_lowercase();
    let request: Value = serde_json::from_str(&raw).map_err(|_| fail("BSI_F043_REQUEST"))?;
    let object = request.as_object().ok_or_else(|| fail("BSI_F043_REQUEST"))?;
    let operation = request["operation"].as_str().ok_or_else(|| fail("BSI_F043_REQUEST"))?;
    let configuration_id = u64_text(&request["configuration_id"], "BSI_F043_ID")?;
    if file_sha256(&source)? != digest {
        return Err(fail("BSI_SOURCE_CHANGED"));
    }
    let loaded = load(&source).map_err(native_error)?;
    if file_sha256(&source)? != digest {
        return Err(fail("BSI_SOURCE_CHANGED"));
    }
    let loaded = loaded
        .into_editable_with_drill_evidence()
        .map_err(native_error)?;
    let (mut board, drill_evidence) = loaded;
    let mut configurations = std::mem::take(&mut board.port_configurations);
    match operation {
        "remove" => {
            if object.len() != 2 {
                return Err(fail("BSI_F043_REMOVE_ARGUMENTS"));
            }
            configurations
                .remove(&board, configuration_id)
                .map_err(|_| fail("BSI_F043_REMOVE"))?;
        }
        "add" | "edit" => {
            if object.len() != 7 {
                return Err(fail("BSI_F043_REQUEST"));
            }
            let signal_definition_id =
                u64_text(&request["signal_definition_id"], "BSI_F043_SIGNAL_DEFINITION")?;
            let kind = match request["type"].as_str() {
                Some("SingleEnded") => PortConfigurationType::SingleEnded,
                Some("Differential") => PortConfigurationType::Differential,
                _ => return Err(fail("BSI_F043_TYPE")),
            };
            let definition = board
                .signal_definitions
                .iter()
                .find(|definition| definition.id == signal_definition_id)
                .ok_or_else(|| fail("BSI_F043_SIGNAL_DEFINITION"))?;
            let document = request["document"]
                .as_str()
                .ok_or_else(|| fail("BSI_F043_PROVENANCE"))?
                .to_owned();
            let revision = request["revision"]
                .as_str()
                .ok_or_else(|| fail("BSI_F043_PROVENANCE"))?
                .to_owned();
            let ports = request["ports"]
                .as_array()
                .ok_or_else(|| fail("BSI_F043_PORTS"))?;
            let expected_count = match kind {
                PortConfigurationType::SingleEnded => 2,
                PortConfigurationType::Differential => 4,
            };
            if ports.len() != expected_count {
                return Err(fail("BSI_F043_PORTS"));
            }
            let mut physical_ports = Vec::with_capacity(expected_count);
            for (offset, port) in ports.iter().enumerate() {
                let number = u8::try_from(offset + 1).map_err(|_| fail("BSI_F043_PORTS"))?;
                physical_ports.push(parse_port(
                    &board,
                    kind,
                    &definition.nets,
                    port,
                    number,
                )?);
            }
            let record = PortConfiguration {
                id: configuration_id,
                signal_definition_id,
                kind,
                ports: physical_ports,
                document,
                revision,
                status: PortConfigurationStatus::ConfiguredUnvalidated,
            };
            if operation == "add" {
                configurations
                    .insert(&board, record)
                    .map_err(|_| fail("BSI_F043_CONFIGURATION"))?;
            } else {
                configurations
                    .replace(&board, record)
                    .map_err(|_| fail("BSI_F043_CONFIGURATION"))?;
            }
        }
        _ => return Err(fail("BSI_F043_OPERATION")),
    }
    board.port_configurations = configurations;
    let count = board.port_configurations.iter().count();
    save_new_with_drill_evidence_guarded(&target, &board, drill_evidence.as_ref(), || {
        if file_sha256(&source).ok().as_deref() != Some(digest.as_str()) {
            return Err(NativeError::SourceChanged);
        }
        load(&source)?;
        if file_sha256(&source).ok().as_deref() != Some(digest.as_str()) {
            return Err(NativeError::SourceChanged);
        }
        Ok(())
    })
    .map_err(native_error)?;
    let mut result = receipt("save-port-configuration", &target, false)?;
    result["port_configuration_operation"] = json!(operation);
    result["port_configuration_id"] = json!(configuration_id.to_string());
    result["port_configuration_status"] = json!(
        if operation == "remove" {
            "REMOVED"
        } else {
            "CONFIGURED_UNVALIDATED"
        }
    );
    result["port_configuration_count"] = json!(count);
    result["physical_si"] = json!("NOT_RUN");
    Ok(result)
}
