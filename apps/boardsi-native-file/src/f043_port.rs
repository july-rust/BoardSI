//! F043 snapshot-bound manual Native Port Configuration edits.
use super::{arg_path, arg_text, fail, file_sha256, native_error, receipt};
use boardsi_model::{
    PhysicalPort, PortConfiguration, PortConfigurationStatus, PortConfigurationType,
    PortConfigurations, PortDirection, PortEndpoint, PortSignalRole, PortTerminalPlane,
    PortTermination, Rational, SignalNets,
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
        let numerator = numerator
            .parse::<i128>()
            .map_err(|_| fail("BSI_F043_ZREF"))?;
        let denominator = denominator
            .parse::<i128>()
            .map_err(|_| fail("BSI_F043_ZREF"))?;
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
        fraction
            .parse::<i128>()
            .map_err(|_| fail("BSI_F043_ZREF"))?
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
        (PortConfigurationType::Differential, SignalNets::Differential { positive, .. }, 1 | 3) => {
            Ok((
                if number == 1 {
                    PortEndpoint::Near
                } else {
                    PortEndpoint::Far
                },
                PortSignalRole::Positive,
                positive.clone(),
            ))
        }
        (PortConfigurationType::Differential, SignalNets::Differential { negative, .. }, 2 | 4) => {
            Ok((
                if number == 2 {
                    PortEndpoint::Near
                } else {
                    PortEndpoint::Far
                },
                PortSignalRole::Negative,
                negative.clone(),
            ))
        }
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
    if object.len() != 8 || value["number"].as_u64() != Some(u64::from(expected_number)) {
        return Err(fail("BSI_F043_PORT"));
    }
    let signal_index = index(&value["signal_contact_index"], "BSI_F043_SIGNAL_CONTACT")?;
    let reference_index = index(
        &value["reference_contact_index"],
        "BSI_F043_REFERENCE_CONTACT",
    )?;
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
    let (endpoint, signal_role, signal_net) = signal_net(kind, signal_nets, expected_number)?;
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
    if digest.len() != 64 || !digest.bytes().all(|b| b.is_ascii_hexdigit()) || raw.len() > 32_000 {
        return Err(fail("BSI_F043_REQUEST"));
    }
    let digest = digest.to_ascii_lowercase();
    let request: Value = serde_json::from_str(&raw).map_err(|_| fail("BSI_F043_REQUEST"))?;
    let object = request
        .as_object()
        .ok_or_else(|| fail("BSI_F043_REQUEST"))?;
    let operation = request["operation"]
        .as_str()
        .ok_or_else(|| fail("BSI_F043_REQUEST"))?;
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
            let signal_definition_id = u64_text(
                &request["signal_definition_id"],
                "BSI_F043_SIGNAL_DEFINITION",
            )?;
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
                physical_ports.push(parse_port(&board, kind, &definition.nets, port, number)?);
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
    result["port_configuration_status"] = json!(if operation == "remove" {
        "REMOVED"
    } else {
        "CONFIGURED_UNVALIDATED"
    });
    result["port_configuration_count"] = json!(count);
    result["physical_si"] = json!("NOT_RUN");
    Ok(result)
}

#[cfg(test)]
mod tests {
    use super::*;
    use boardsi_native::{load, save};
    use rusqlite::Connection;
    use serde_json::json;
    use sha2::{Digest, Sha256};
    use std::{
        fs,
        time::{SystemTime, UNIX_EPOCH},
    };

    fn directory() -> std::path::PathBuf {
        let nonce = SystemTime::now()
            .duration_since(UNIX_EPOCH)
            .unwrap()
            .as_nanos();
        let path =
            std::env::temp_dir().join(format!("boardsi-f043-{}-{nonce}", std::process::id()));
        fs::create_dir_all(&path).unwrap();
        path
    }

    fn contact_index(board: &boardsi_model::BoardModel, source_object: &str) -> usize {
        board
            .connectivity
            .nodes
            .iter()
            .position(|node| node.meta.id.source_object == source_object)
            .unwrap()
    }

    fn request(board: &boardsi_model::BoardModel, operation: &str, zref: &str) -> String {
        let ports = [
            (1, "p-near", "gnd-near", "Source"),
            (2, "n-near", "gnd-near", "Source"),
            (3, "p-far", "gnd-far", "Load"),
            (4, "n-far", "gnd-far", "Load"),
        ]
        .into_iter()
        .map(|(number, signal, reference, direction)| {
            json!({
                "number": number,
                "signal_contact_index": contact_index(board, signal),
                "reference_contact_index": contact_index(board, reference),
                "zref_ohms": zref,
                "normal_x": "1",
                "normal_y": "0",
                "direction": direction,
                "termination": "Unspecified"
            })
        })
        .collect::<Vec<_>>();
        json!({
            "operation": operation,
            "configuration_id": "1",
            "signal_definition_id": "1",
            "type": "Differential",
            "document": "F043 Native qualification",
            "revision": "A",
            "ports": ports
        })
        .to_string()
    }

    fn single_request(board: &boardsi_model::BoardModel) -> String {
        json!({
            "operation": "add",
            "configuration_id": "2",
            "signal_definition_id": "1",
            "type": "SingleEnded",
            "document": "F043 Single-Ended Native qualification",
            "revision": "A",
            "ports": [
                {
                    "number": 1,
                    "signal_contact_index": contact_index(board, "p-near"),
                    "reference_contact_index": contact_index(board, "gnd-near"),
                    "zref_ohms": "50",
                    "normal_x": "1",
                    "normal_y": "0",
                    "direction": "Source",
                    "termination": "Unspecified"
                },
                {
                    "number": 2,
                    "signal_contact_index": contact_index(board, "p-far"),
                    "reference_contact_index": contact_index(board, "gnd-far"),
                    "zref_ohms": "50",
                    "normal_x": "1",
                    "normal_y": "0",
                    "direction": "Load",
                    "termination": "Unspecified"
                }
            ]
        })
        .to_string()
    }

    fn invoke(
        source: &std::path::Path,
        target: &std::path::Path,
        body: &str,
    ) -> Result<Value, String> {
        let digest = super::super::file_sha256(source)?;
        let args = vec![
            OsString::from("save-port-configuration"),
            source.as_os_str().to_owned(),
            target.as_os_str().to_owned(),
            OsString::from(digest),
            OsString::from(body),
        ];
        run(&args)
    }

    #[test]
    fn differential_four_port_worker_round_trip_and_independent_sqlite_oracle() {
        let dir = directory();
        let source = dir.join("source.bsi");
        let added = dir.join("added.bsi");
        let edited = dir.join("edited.bsi");
        let removed = dir.join("removed.bsi");
        save(&source, &super::super::f043_fixture::fixture()).unwrap();
        let source_digest = super::super::file_sha256(&source).unwrap();

        let (diagnostic_board, _) = load(&source)
            .unwrap()
            .into_editable_with_drill_evidence()
            .unwrap();
        for node in &diagnostic_board.connectivity.nodes {
            let resolved = PortConfigurations::contact_net(&diagnostic_board, &node.meta.id);
            assert!(
                resolved.is_ok(),
                "F043 persisted contact {} failed net resolution: {:?}",
                node.meta.id.source_object,
                resolved
            );
        }
        let diagnostic: Value =
            serde_json::from_str(&request(&diagnostic_board, "add", "50")).unwrap();
        let definition = diagnostic_board
            .signal_definitions
            .iter()
            .find(|definition| definition.id == 1)
            .unwrap();
        let diagnostic_ports = diagnostic["ports"]
            .as_array()
            .unwrap()
            .iter()
            .enumerate()
            .map(|(offset, port)| {
                parse_port(
                    &diagnostic_board,
                    PortConfigurationType::Differential,
                    &definition.nets,
                    port,
                    (offset + 1) as u8,
                )
                .unwrap()
            })
            .collect::<Vec<_>>();
        let diagnostic_record = PortConfiguration {
            id: 1,
            signal_definition_id: 1,
            kind: PortConfigurationType::Differential,
            ports: diagnostic_ports,
            document: "F043 Native qualification".into(),
            revision: "A".into(),
            status: PortConfigurationStatus::ConfiguredUnvalidated,
        };
        let mut diagnostic_configurations = PortConfigurations::default();
        let diagnostic_result =
            diagnostic_configurations.insert(&diagnostic_board, diagnostic_record);
        assert!(
            diagnostic_result.is_ok(),
            "F043 model validation error: {diagnostic_result:?}"
        );

        let receipt = invoke(&source, &added, &request(&diagnostic_board, "add", "50")).unwrap();
        assert_eq!(receipt["port_configuration_operation"], "add");
        assert_eq!(receipt["port_configuration_id"], "1");
        assert_eq!(
            receipt["port_configuration_status"],
            "CONFIGURED_UNVALIDATED"
        );
        assert_eq!(receipt["physical_si"], "NOT_RUN");
        assert_eq!(super::super::file_sha256(&source).unwrap(), source_digest);

        let (board, _) = load(&added)
            .unwrap()
            .into_editable_with_drill_evidence()
            .unwrap();
        let record = board.port_configurations.iter().next().unwrap();
        assert_eq!(
            record.kind,
            boardsi_model::PortConfigurationType::Differential
        );
        assert_eq!(record.ports.len(), 4);
        assert_eq!(
            record.ports[0].signal_role,
            boardsi_model::PortSignalRole::Positive
        );
        assert_eq!(
            record.ports[1].signal_role,
            boardsi_model::PortSignalRole::Negative
        );
        assert_eq!(record.ports[2].endpoint, boardsi_model::PortEndpoint::Far);
        assert_eq!(record.ports[0].zref_ohms, Rational::integer(50));

        let db = Connection::open(&added).unwrap();
        let (version, required, payload): (i64, i64, Vec<u8>) = db
            .query_row(
                "SELECT extension_version,required,payload FROM extensions WHERE extension_name=?1",
                ["org.boardsi.user.port-configuration"],
                |row| Ok((row.get(0)?, row.get(1)?, row.get(2)?)),
            )
            .unwrap();
        assert_eq!(version, 1);
        assert_eq!(required, 1);
        assert!(payload.starts_with(b"BPORT001"));
        assert_eq!(u32::from_le_bytes(payload[8..12].try_into().unwrap()), 1);
        let split = payload.len() - 32;
        assert_eq!(
            Sha256::digest(&payload[..split]).as_slice(),
            &payload[split..]
        );
        drop(db);

        let (edit_board, _) = load(&added)
            .unwrap()
            .into_editable_with_drill_evidence()
            .unwrap();
        invoke(&added, &edited, &request(&edit_board, "edit", "75")).unwrap();
        let (board, _) = load(&edited)
            .unwrap()
            .into_editable_with_drill_evidence()
            .unwrap();
        assert_eq!(
            board.port_configurations.iter().next().unwrap().ports[0].zref_ohms,
            Rational::integer(75)
        );
        assert_eq!(board.signal_definitions.iter().count(), 2);
        assert_eq!(board.reference_assignments.iter().count(), 1);

        let remove = json!({"operation":"remove","configuration_id":"1"}).to_string();
        let receipt = invoke(&edited, &removed, &remove).unwrap();
        assert_eq!(receipt["port_configuration_status"], "REMOVED");
        let (board, _) = load(&removed)
            .unwrap()
            .into_editable_with_drill_evidence()
            .unwrap();
        assert!(board.port_configurations.is_empty());
        assert_eq!(board.signal_definitions.iter().count(), 2);
        assert_eq!(board.reference_assignments.iter().count(), 1);
        assert_eq!(super::super::file_sha256(&source).unwrap(), source_digest);
        fs::remove_dir_all(dir).unwrap();
    }

    #[test]
    fn single_ended_two_port_worker_round_trip_and_corrupt_payload_fail_closed() {
        let dir = directory();
        let source = dir.join("single-source.bsi");
        let added = dir.join("single-added.bsi");
        let corrupt = dir.join("single-corrupt.bsi");
        save(&source, &super::super::f043_fixture::single_fixture()).unwrap();
        let source_digest = super::super::file_sha256(&source).unwrap();
        let (source_board, _) = load(&source)
            .unwrap()
            .into_editable_with_drill_evidence()
            .unwrap();
        let single_request = single_request(&source_board);

        let occupied = dir.join("single-existing-destination.bsi");
        fs::write(&occupied, b"preserve-existing-destination").unwrap();
        let occupied_before = fs::read(&occupied).unwrap();
        assert!(invoke(&source, &occupied, &single_request).is_err());
        assert_eq!(fs::read(&occupied).unwrap(), occupied_before);

        let invalid_zref = dir.join("single-invalid-zref.bsi");
        let invalid_request = single_request.replace("\"zref_ohms\":\"50\"", "\"zref_ohms\":\"0\"");
        assert!(invoke(&source, &invalid_zref, &invalid_request).is_err());
        assert!(!invalid_zref.exists());
        assert_eq!(super::super::file_sha256(&source).unwrap(), source_digest);

        let receipt = invoke(&source, &added, &single_request).unwrap();
        assert_eq!(receipt["port_configuration_operation"], "add");
        assert_eq!(receipt["port_configuration_id"], "2");
        assert_eq!(
            receipt["port_configuration_status"],
            "CONFIGURED_UNVALIDATED"
        );
        assert_eq!(receipt["physical_si"], "NOT_RUN");

        let (board, _) = load(&added)
            .unwrap()
            .into_editable_with_drill_evidence()
            .unwrap();
        let record = board.port_configurations.iter().next().unwrap();
        assert_eq!(
            record.kind,
            boardsi_model::PortConfigurationType::SingleEnded
        );
        assert_eq!(record.ports.len(), 2);
        assert_eq!(record.ports[0].endpoint, boardsi_model::PortEndpoint::Near);
        assert_eq!(record.ports[1].endpoint, boardsi_model::PortEndpoint::Far);
        assert_eq!(record.ports[0].zref_ohms, Rational::integer(50));
        assert_eq!(super::super::file_sha256(&source).unwrap(), source_digest);

        fs::copy(&added, &corrupt).unwrap();
        let db = Connection::open(&corrupt).unwrap();
        let mut payload: Vec<u8> = db
            .query_row(
                "SELECT payload FROM extensions WHERE extension_name=?1",
                ["org.boardsi.user.port-configuration"],
                |row| row.get(0),
            )
            .unwrap();
        payload[12] ^= 0x01;
        db.execute(
            "UPDATE extensions SET payload=?1 WHERE extension_name=?2",
            rusqlite::params![payload, "org.boardsi.user.port-configuration"],
        )
        .unwrap();
        drop(db);
        assert!(load(&corrupt).is_err());
        assert_eq!(super::super::file_sha256(&source).unwrap(), source_digest);
        fs::remove_dir_all(dir).unwrap();
    }

    #[test]
    fn invalid_contact_is_rejected_without_creating_or_changing_files() {
        let dir = directory();
        let source = dir.join("source.bsi");
        let target = dir.join("must-not-exist.bsi");
        save(&source, &super::super::f043_fixture::fixture()).unwrap();
        let before = super::super::file_sha256(&source).unwrap();
        let (board, _) = load(&source)
            .unwrap()
            .into_editable_with_drill_evidence()
            .unwrap();
        let mut value: Value = serde_json::from_str(&request(&board, "add", "50")).unwrap();
        value["ports"][0]["signal_contact_index"] = json!(9999);
        assert!(invoke(&source, &target, &value.to_string()).is_err());
        assert!(!target.exists());
        assert_eq!(super::super::file_sha256(&source).unwrap(), before);
        fs::remove_dir_all(dir).unwrap();
    }
}
