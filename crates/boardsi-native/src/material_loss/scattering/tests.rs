use super::*;
use boardsi_numerics::Rlgc;

fn fixture() -> Vec<[f64; 15]> {
    include_str!("i004.csv")
        .lines()
        .skip(1)
        .map(|line| {
            line.split(',')
                .map(|v| v.parse::<f64>().unwrap())
                .collect::<Vec<_>>()
                .try_into()
                .unwrap()
        })
        .collect()
}

fn sample(v: &[f64; 15]) -> rlgc::Point {
    rlgc::Point {
        frequency_hz: v[0],
        rlgc: Rlgc {
            r_ohm_per_m: v[1],
            l_h_per_m: v[2],
            g_s_per_m: v[3],
            c_f_per_m: v[4],
        },
    }
}

#[test]
fn i004_independent_abcd() {
    let rows = fixture();
    assert_eq!(rows.len(), 8);
    let mut worst = (0.0, 0.0, 0, 0);
    for group in [&rows[..7], &rows[7..]] {
        let points: Vec<_> = group.iter().map(sample).collect();
        let out = convert(&points, group[0][5], group[0][6]).unwrap();
        assert_eq!(out.len(), group.len());
        for (v, result) in group.iter().zip(out) {
            assert_eq!(result.frequency_hz, v[0]);
            assert_eq!(result.model_status, ModelStatus::Approximate);
            let s = result.s;
            for (i, actual) in s.iter().flatten().enumerate() {
                let expected = Complex::new(v[7 + 2 * i], v[8 + 2 * i]);
                let delta = (*actual - expected).abs();
                assert!(delta <= 1e-6, "Hz={} index={i} error={delta}", v[0]);
                if delta > worst.0 {
                    worst = (delta, v[0], i / 2 + 1, i % 2 + 1);
                }
            }
            assert!((s[0][1] - s[1][0]).abs() <= 1e-6);
            assert!(result.reciprocity_residual <= 1e-6);
            assert!(result.passivity_residual <= 1e-6);
            // Even and odd excitations diagonalize this symmetric two-port.
            assert!((s[0][0] + s[1][0]).abs() <= 1.0 + 1e-6);
            assert!((s[0][0] - s[1][0]).abs() <= 1.0 + 1e-6);
            let power = s[0][0].abs().powi(2) + s[1][0].abs().powi(2);
            if v[1] > 0.0 || v[3] > 0.0 {
                assert!(power < 1.0);
            } else {
                assert!((power - 1.0).abs() <= 1e-12);
            }
            if v[0] == 1e9 {
                assert!(s[0][0].abs() < 1e-12);
                assert!((s[1][0].re + (-0.02_f64).exp()).abs() < 1e-12);
            }
        }
    }
    println!("I004 worst (error, Hz, row, column) = {worst:?}");
}

#[test]
fn i004_no_partial_response() {
    let rows = fixture();
    let mut points: Vec<_> = rows[..7].iter().map(sample).collect();
    points[3].rlgc.c_f_per_m = f64::NAN;
    assert!(matches!(
        convert(&points, 0.1, 50.0),
        Err(Error::Numerical(3, _))
    ));
}
