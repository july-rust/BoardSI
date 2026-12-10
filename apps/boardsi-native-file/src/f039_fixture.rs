//! Public synthetic Copper thickness qualification, not physical SI evidence.
use boardsi_model::{BoardModel, Property, PropertySource, Rational};

#[path = "f038_fixture.rs"]
mod f038_fixture;

pub fn fixture() -> BoardModel {
    let mut board = f038_fixture::fixture();
    let assumed = |n| Property::Assumed {
        value: Rational::new(n, 1_000_000).unwrap(),
        source: PropertySource {
            document: "synthetic-stackup-source".into(),
            revision: "A".into(),
            method: "Synthetic source fixture".into(),
            reference_frequency_hz: None,
            temperature_c: None,
        },
    };
    board.stackup.layers[2].thickness_m = assumed(18);
    board.stackup.layers[3].z_m = assumed(153);
    board.stackup.layers[4].z_m = assumed(353);
    // Exercise XY geometry on the selected copper layer during round-trip.
    board.traces[0].layer = board.stackup.layers[2].meta.id.clone();
    board
}
