//! Shared F050/F051 qualification fixture; no production CLI exposure.
use super::f043_fixture;
use boardsi_model::*;

pub(super) const PORT: u64 = 9_007_199_254_740_993;
pub(super) const PROFILE: u64 = 9_007_199_254_740_995;

pub(super) fn board(differential: bool, dc: bool) -> BoardModel {
    let mut board = f043_fixture::fixture();
    let net = |name: &str| {
        board
            .nets
            .iter()
            .find(|net| net.name == name)
            .unwrap()
            .meta
            .id
            .clone()
    };
    let node = |name: &str| {
        board
            .connectivity
            .nodes
            .iter()
            .find(|node| node.meta.id.source_object == name)
            .unwrap()
            .meta
            .id
            .clone()
    };
    let entries = if differential {
        vec![
            (
                "DATA_P",
                "p-near",
                "gnd-near",
                PortSignalRole::Positive,
                true,
            ),
            (
                "DATA_N",
                "n-near",
                "gnd-near",
                PortSignalRole::Negative,
                true,
            ),
            (
                "DATA_P",
                "p-far",
                "gnd-far",
                PortSignalRole::Positive,
                false,
            ),
            (
                "DATA_N",
                "n-far",
                "gnd-far",
                PortSignalRole::Negative,
                false,
            ),
        ]
    } else {
        vec![
            (
                "DATA_SE",
                "se-near",
                "gnd-near",
                PortSignalRole::Single,
                true,
            ),
            (
                "DATA_SE",
                "se-far",
                "gnd-far",
                PortSignalRole::Single,
                false,
            ),
        ]
    };
    let ports = entries
        .into_iter()
        .enumerate()
        .map(
            |(index, (signal, contact, reference, role, near))| PhysicalPort {
                number: (index + 1) as u8,
                endpoint: if near {
                    PortEndpoint::Near
                } else {
                    PortEndpoint::Far
                },
                signal_role: role,
                direction: if near {
                    PortDirection::Source
                } else {
                    PortDirection::Load
                },
                termination: PortTermination::Matched,
                signal_net: net(signal),
                reference_net: net("GND"),
                signal_contact: node(contact),
                reference_contact: node(reference),
                zref_ohms: Rational::integer(50),
                terminal_plane: PortTerminalPlane {
                    normal_x: 1,
                    normal_y: 0,
                },
            },
        )
        .collect();
    let configuration = PortConfiguration {
        id: PORT,
        signal_definition_id: if differential { 1 } else { 2 },
        kind: if differential {
            PortConfigurationType::Differential
        } else {
            PortConfigurationType::SingleEnded
        },
        ports,
        document: "F050 fixture".into(),
        revision: "A".into(),
        status: PortConfigurationStatus::ConfiguredUnvalidated,
    };
    board.port_configurations = PortConfigurations::from_records(&board, [configuration]).unwrap();
    board.frequency_sweep = Some(FrequencySweepConfiguration {
        id: PROFILE,
        revision: "A".into(),
        mode: if differential {
            FrequencySweepMode::Logarithmic
        } else {
            FrequencySweepMode::Linear
        },
        start_hz: Rational::integer(if !differential && dc { 0 } else { 1_000_000 }),
        stop_hz: Rational::integer(30_000_000_000),
        point_count: 31,
        include_dc: dc,
        grid_algorithm_version: FREQUENCY_SWEEP_GRID_ALGORITHM_VERSION,
    });
    board
}
