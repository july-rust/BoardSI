use boardsi_numerics::{Complex, Rlgc, UniformLine};

#[test]
fn h004_lossless_analytic_vectors() {
    // C' = 100 pF/m, length 1 m. Both ports share the indicated reference.
    for (z0, reference) in [(60.0, 60.0), (75.0, 50.0)] {
        let line = UniformLine {
            rlgc: Rlgc {
                r_ohm_per_m: 0.0,
                l_h_per_m: z0 * z0 * 1e-10,
                g_s_per_m: 0.0,
                c_f_per_m: 1e-10,
            },
            length_m: 1.0,
            reference_ohm: reference,
        };
        let quarter = 0.25 / (z0 * 1e-10);
        for hz in [0.0, 1.0, quarter, 30e9] {
            let (r, t) = if hz == 0.0 {
                (Complex::new(0.0, 0.0), Complex::new(1.0, 0.0))
            } else if z0 == reference {
                let phase = -std::f64::consts::TAU * hz * 6e-9;
                let through = Complex::new(phase.cos(), phase.sin());
                (Complex::new(0.0, 0.0), through)
            } else if hz == quarter {
                let through = Complex::new(0.0, -12.0 / 13.0);
                (Complex::new(5.0 / 13.0, 0.0), through)
            } else {
                continue;
            };
            let s = line.at(hz).unwrap().s;
            for (row, expected) in s.iter().zip([[r, t], [t, r]]) {
                for (actual, target) in row.iter().zip(expected) {
                    assert!((*actual - target).abs() <= 1e-6);
                }
            }
        }
    }
}
