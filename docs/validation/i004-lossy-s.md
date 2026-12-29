# [I_004] BoardSI — Lossy S-Parameter & Accuracy Verification

2026-12-29 KST · [인수 기준](i001-lossy-line-baseline.md) · [RLGC 모델 한계](i003-rlgc.md)

[Native 변환](../../crates/boardsi-native/src/material_loss/scattering.rs)은 입력과 해를 재대조한 I_003 결과, 모델·근거·대역·그리드와 동일 순서의 복소 행렬을 함께 반환한다. DC는 누설 없음과 DC 물성이 확인된 경우만 I_002 직렬식을 적용한다. DC Zc와 γ는 제공하지 않는다. 양의 주파수는 각 점의 RLGC로 UniformLine을 호출한다. 중간 수치 오류는 0부터 센 위치와 원인을 반환하고 앞선 점을 폐기한다.

## 독립 검증

[reference.py](../../crates/boardsi-native/src/material_loss/scattering/reference.py)를 Python과 mpmath로 실행해 stdout을 [i004.csv](../../crates/boardsi-native/src/material_loss/scattering/i004.csv)와 비교한다. 80자리 정밀도, SI 입력, ABCD의 행렬식으로 S12를 별도 계산하고 RI를 유효숫자 30자리까지 보존한다. 제품 코드와 CI는 Python에 의존하지 않는다.

- 50 Ω, 0.1 m의 DC부터 30 GHz까지 7점과 73 Ω, 0.037 m의 30 GHz 1점이다. 도체 단독, 유전체 단독, 무손실, 복합 및 정합을 포함한다. 가변 RLGC는 변환 시험용이다.
- 32개 복소 절대차, 상호성 오차, 수동성 초과량 각각 ≤ 10⁻⁶. 대칭 선로의 짝·홀 모드와 단일 포트 소모 전력을 검사한다. 1 GHz 정합 S21 = −exp(−0.02). 네 번째 점의 C에 NaN을 넣어 전체 실패를 확인한다.
- `cargo test --locked -p boardsi-native i004 -- --nocapture`로 최악 오차·Hz·행·열을 확인한다. `cargo test --locked -p boardsi-native-file --test f056_electrical_connectivity`로 재개방한 Stripline과 Microstrip의 손실 경로 및 기존 H 회귀를 확인한다.

Approximate 합성 모델에 한정한다. 실측 SI NOT_RUN · PH-08 Gate Q FAIL · U/T 유지. Worker는 I_005 범위다.
