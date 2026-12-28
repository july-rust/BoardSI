# [H_004] BoardSI — S-Parameter Accuracy Verification

2026-12-28 KST · [인수 기준](h001-s-parameter-baseline.md) · [스윕](h003-frequency-sweep.md) · [단면 검증](g005-accuracy.md)

[저장 쿠폰 시험](../../apps/boardsi-native-file/tests/g002/h003.rs)은 G의 실제 L′, C′, 길이와 H_003의 50 Ω, Hz, 복소 행렬을 사용한다. PH05·PH06A·PH07-top·PH07-bottom은 각각 31·31·31·32점이다. DC 포함 선형, DC 제외 선형, DC 제외 로그, DC 포함 로그 순이며 모두 30 GHz까지다. 추가 FEM 계산은 없다.

[독립 계산](../../apps/boardsi-native-file/tests/g002/h004.py)은 binary64 입력을 Decimal로 정확히 읽고 유효숫자 70자리로 ABCD를 계산한다. 0 ≤ θ ≤ π에서 sin과 cos를 각각 99차와 98차까지 전개한다. S11, S12, S21, S22 순서로 500개를 대조한다. 각 점에서 최대 복소 절대오차, 상호성 잔차, 최대 특잇값의 1 초과분, SᴴS−I의 최대 원소 크기가 각각 10⁻⁶ 이하여야 한다. 특잇값은 SᴴS의 최대 고유값으로 구한다.

Numerical core의 debug·release 로그에서 `H004 input`은 H/m, F/m, m, Ω 순이며 `H004 RI`는 Hz와 기준값 네 쌍이다. `H004 MAX`는 쿠폰별 각 최댓값과 Hz, 복소 오차의 포트를 기록한다. 동률이면 첫 항을 쓴다. [해석 벡터](../../crates/boardsi-numerics/tests/h004.rs)는 60 Ω 정합의 DC·1 Hz·λ/4·30 GHz와 75 Ω 선로의 50 Ω 기준 DC·λ/4를 확인한다.

Python 3 표준 라이브러리 필요. 아래 명령을 debug와 release로 실행한다.

```sh
cargo test --locked -p boardsi-numerics --test h004
cargo test --locked -p boardsi-native-file --test f056_electrical_connectivity g00 -- --nocapture
```

동일 무손실 모델의 변환 오차만 판정한다. G 단면 오차와 실측 오차는 별개다. Physical SI NOT_RUN, PH-08 Gate Q FAIL, U/T 유지. Worker 연결은 H_005 범위다.
