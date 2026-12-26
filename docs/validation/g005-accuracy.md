# [G_005] BoardSI — Numerical Accuracy Verification

2026-12-26 KST · [인수 기준](g001-solver-baseline.md) · [내층](g003-stripline.md) · [외층](g004-microstrip.md)

[공통 시험](../../apps/boardsi-native-file/tests/g002/g005.rs)은 G_003·004에서 저장 후 재개방한 1 mm 선로의 Native 해를 그대로 검사한다. 상면과 하면은 동일 기준을 공유한다. 폭 300 µm, 동박 50 µm, Dk 3.4, 반폭 1.2 mm, 높이 0.8 mm, PEC 무손실 준 TEM이다.

| 독립 FVM n=128 | 아래 간격 µm | C′ pF/m | C₀′ pF/m | Z₀ Ω | τ′ ns/m | 상대 오차 한도 | FEM 격자 변화 한도 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| [PH-05](m2-g2-ph05-independent-reference.md) | 375 | 111.764461981 | 32.8719005825 | 55.0319654 | 6.15061801 | 2% | 1.5% |
| [PH-06A](m2-g2-ph06-independent-reference.md) | 275 | 116.862304258 | 34.3712659584 | 52.6313258 | 6.15061801 | 2% | 1.5% |
| [PH-07A](m2-g2-ph07-independent-reference.md) | 200 | 86.3034973531 | 33.6251585682 | 61.920282471 | 5.343936934 | 3% | 2% |

각 항목에 |실제/기준 − 1|을 적용한다. 격자 변화는 C′와 C₀′ 각각 n=64를 분모로 한다. 두 격자의 유전체·진공 잔차는 10⁻⁸ 이하, 전하법과 에너지법 정전용량의 상대 차이는 10⁻⁶ 이하다. 반환한 두 정전용량이 미세 격자와 정확히 일치해야 한다.

균질 내층의 τ′ 기준은 √3.4 / c이며 G_003의 εeff·지연 0.1% 한도도 유지한다. 추가 회귀 기준으로 L′ = Z₀τ′, 구간 지연 = 0.001 m × τ′, 외층 εeff = C′/C₀′에 표의 상대 오차 한도를 적용한다. 이 유도량은 독립 장 해석 수에 합산하지 않는다.

`cargo test --locked -p boardsi-native-file --test f056_electrical_connectivity g00 -- --nocapture`

같은 명령에 `--release`를 test 직후 추가해 반복한다. Numerical core의 G005 행에 SI 실제값, 기준값, 절대 상대 오차와 한도를 기록한다. PR과 main의 플랫폼별 결과는 해당 PR에 남긴다. 독립 FVM 격자·경계 민감도는 기존 PH 계약과 회귀 시험을 유지한다. PH-06B 및 PH-07 B–D는 Native 지원 범위 밖이다. 실제 PCB, Worker·Qt, PH-08 Gate Q, U/T 판정에는 적용하지 않는다.
