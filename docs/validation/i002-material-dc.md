# [I_002] BoardSI — Material Loss & DC Resistance Integration

2026-12-29 KST · [I_001 기준](i001-lossy-line-baseline.md) · [Native 구현과 단위 시험](../../crates/boardsi-native/src/material_loss.rs) · [저장 쿠폰 통합 시험](../../apps/boardsi-native-file/tests/g002/i002.rs)

## 입력과 한계

`material_loss::dc`는 검증된 현재 handoff와 같은 스냅샷의 G_002 단면을 사용한다. 결과는 Approximate uniform-current DC v1이다. 결과 식별에는 입력 digest, 모델과 Evidence 전체를 함께 사용한다. .bsi에 없는 유효 폭, 양단 접속, DC 적용 가능 여부와 누설 조건은 출처를 명시한 합성 시험 가정이다. 실물 접속이나 측정값을 인증하지 않는다.

각 도체의 층 ID로 재료 및 두께 [m]를 찾는다. σ [S/m]와 무차원 Dk·Df는 원본 Material의 문서, 개정, 방법, 기준 주파수, 온도 [°C], 대역 [Hz]과 함께 보존한다. ρ [Ω·m]는 같은 σ의 역수다. 기존 C_004와 F_053의 가정 물성 검사 및 양의 Df 제약을 유지한다. 모든 관련 대역이 0 Hz를 포함하고 σ·Dk·Df의 온도가 명시된 조건과 일치해야 한다. Df로 DC 누설을 추정하지 않는다.

R′ = ρ/(wt) [Ω/m]. 신호 폭은 배선에서 읽는다. 귀환 폭은 단면이 보장하는 범위 안에서만 입력받는다. 두 평면은 양단 병렬 접속과 양쪽 폭이 명시된 경우에만 합성한다. 직렬 Rs [Ω]는 길이와 신호·귀환 합산 저항의 곱이다. H의 포트 검사를 공유하며 무손실 경로와 저장 형식을 유지한다.

## 재현 및 판정

- `cargo test --locked -p boardsi-native i002` — 50 MS/m, 100 µm × 20 µm, 동일 귀환, 0.1 m, 50 Ω에서 10 Ω/m씩, 2 Ω, 반사 1/51, 전달 50/51과 양방향 대칭 확인. 비양수와 비유한 값 거부.
- `cargo test --locked -p boardsi-native-file --test f056_electrical_connectivity i002` — 저장 후 다시 연 Microstrip과 Stripline에서 23 °C, 58 MS/m, 1 mm 기준 신호 100/87 Ω/m, 귀환 500/203 또는 500/609 Ω/m 대조. 누설 미상·유한, DC 미지원, 만료 증거, 온도 및 귀환 조건 불일치를 거부한다.
- 주파수별 RLGC는 I_003 범위다. Worker·Qt·Touchstone 경로는 변경하지 않는다. Physical SI NOT_RUN · PH-08 Gate Q FAIL · U/T 유지.
