# [H_002] BoardSI — Transmission Line S-Parameter Integration

2026-12-28 KST · [기준](h001-s-parameter-baseline.md) · [체크리스트](../development-checklist.md#stage-h)

[Native 단일점 API](../../crates/boardsi-native/src/s_parameters.rs)에서 현재 인계 입력과 G 해의 digest를 대조한다. 단일 종단 1 Near/Source와 2 Far/Load의 공통 기준 임피던스는 양의 유리수로 비교한 뒤 Ω 단위로 변환한다. 기본값 대체는 없다. 길이(m), 외부 L′(H/m), 유전체 포함 C′(F/m)는 양의 유한값이어야 한다. R′과 G′은 0이다. [UniformLine::at](../../crates/boardsi-numerics/src/lib.rs)에 Hz를 전달하고 오류를 보존한다. 결과는 입력 digest, 공통 Zref와 복소 2×2 행렬을 포함하며 S21은 s[1][0]이다.

## 재현과 판정

- Rust 1.75에서 `cargo test --locked -p boardsi-native h002`로 62.5 Ω 허용, 0·음수 및 f64로 구별되지 않는 불일치 거부를 확인한다.
- `cargo test --locked -p boardsi-native-file --test f056_electrical_connectivity g002:: -- --nocapture`로 [공통 시험](../../apps/boardsi-native-file/tests/g002/h002.rs)을 실행한다. G_003의 PH-05·PH-06A와 G_004의 PH-07A 상·하면 해를 재사용한다. 1 GHz, 50 Ω에서 G의 지연과 Z₀로 계산한 ABCD 기준과 각 복소 원소 차이가 10⁻¹² 미만이어야 한다. DC 직결 극한, 음수·비유한 주파수 거부, 이전 쿠폰 해 거부도 확인한다.
- 실행 증거는 해당 PR 및 main의 F003 Native BSI Rust와 F043 Native Port Worker Qualification 로그에서 확인한다. 네 쿠폰 시험은 Windows x64와 ARM64에서 실행한다. macOS 인수는 H_008에서 수행한다.

주파수 그리드 순회, 독립 고정밀 검증, Worker·Qt 연동 및 파일 출력은 H_003 이후 범위다. Physical SI는 NOT_RUN이며 PH-08 Gate Q FAIL과 U/T 판정은 유지한다.
