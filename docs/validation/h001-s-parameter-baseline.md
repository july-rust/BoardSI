# [H_001] BoardSI — S-Parameter Baseline & Scope Definition

**2026-12-28 KST · 기준 확정** · [검토한 main](https://github.com/july-rust/BoardSI/commit/4bed38aa9d197ed2061b6cd5f9ceae3ee8c55576) · [G 종료](g008-final-acceptance.md) · [개발 체크리스트](../development-checklist.md#stage-h)

H 단계는 저장된 Native .bsi의 단일 종단 균일 선로에서 무손실 준 TEM 2포트 S 행렬을 구하고 Qt에서 확인한 뒤 .s2p로 내보낸다. H_001은 소스 대조와 인수 기준 확정까지다. 아래 시험은 후속 명령의 합격 조건이다.

## 입력과 계산 경계

| 근거 | 재사용 방법과 거부 조건 |
| --- | --- |
| [F 인계](../../crates/boardsi-native/src/solver_input_handoff.rs) · [포트](../../crates/boardsi-model/src/port_configuration.rs) | 같은 검증 스냅샷에서 SingleEnded 1 Near(Source), 2 Far(Load)를 유지한다. 각 포트 전류는 회로 안쪽을 향한다. 두 zref_ohms가 유리수로 동일하고 양의 유한 실수로 변환될 때만 사용한다. 기본 시험값은 50 Ω이다. 결측·불일치를 50 Ω으로 덮어쓰지 않는다. 기준 도체, 파동 기준 Zref, 선로 Z₀를 구별하고 외부 부하로 포트를 축소하지 않는다. |
| [G 단면](../../crates/boardsi-native/src/cross_section.rs) · [공통 해](../../crates/boardsi-native/src/lossless.rs) | PH-05, PH-06A 내층과 PH-07A 상·하면의 G 인수 쿠폰 4건을 사용한다. 기존 준비·단면·격자 검사를 유지한다. Solution::for_input이 현재 입력과 일치할 때만 Section.length_m과 Parameters의 lext_h_per_m, c_f_per_m을 취한다. 진공 C₀′나 반올림된 UI 값을 대입하지 않는다. |
| [Native 의존성](../../crates/boardsi-native/Cargo.toml) · [수치 코어](../../crates/boardsi-numerics/src/lib.rs) | 기준 커밋에서 Native는 boardsi-numerics에 직접 의존하지 않는다. H_002에서 Rlgc에 R′=0 Ω/m, G′=0 S/m, L′=Lext′, C′=유전체 포함 정전용량을 넣고 UniformLine::at으로 계산한다. 양의 길이·L′·C′와 유한성을 검사한다. 기존 수치 오류를 전파하며 별도 제품 계산식을 만들지 않는다. |
| [F 그리드](../../crates/boardsi-import/src/frequency_grid_snapshot.rs) · [Hz 변환](../../crates/boardsi-model/src/frequency_grid.rs) | frequency_grid_snapshot()의 검증된 선형·로그 점을 to_f64_hz로 순서대로 읽는다. DC 포함 설정, 점 수, 양 끝점과 digest를 보존한다. 재생성·보간하지 않는다. 변환 후 중복·역순·비유한값·대역 위반은 거부한다. FEM은 입력당 한 번 수행하고 각 점에서 취소와 계산 오류를 검사한다. at_frequencies의 개별 실패를 걸러 성공으로 처리하지 않는다. |

[수치 계약](../architecture/numerical-contract.md)에 따라 시간은 exp(+jωt), 순방향은 exp(−jβx)다. 복소 f64 Sij는 j번 입사에 대한 i번 출사다. Rust 행렬은 [[S11,S12],[S21,S22]]이며 S21은 s[1][0]이다. 요청한 0 Hz에서만 무손실 극한 S11=S22=0, S21=S12=1을 검증한다. 이는 실제 도체의 DC 저항을 예측하지 않는다.

## 명령별 완료 기준

| 명령 | 독립 목표와 필수 증거 |
| --- | --- |
| H_002 Transmission Line S-Parameter Integration | 네 쿠폰의 단일 주파수 계산과 잘못된 Zref·만료된 입력 거부를 검사한다. |
| H_003 Frequency Sweep Integration | 선형·로그 각각 DC 포함/제외, 점별 단일 계산 일치, 취소·중간 실패 시 전체 결과 폐기를 확인한다. |
| H_004 S-Parameter Accuracy Verification | 아래 독립 기준으로 모든 행렬 원소를 대조하고 최악 주파수·포트·오차를 기록한다. |
| H_005 Worker S-Parameter Execution | 동일 입력의 Native 직접 결과와 Worker의 점 수·순서·Zref·복소값을 대조한다. 취소·오류·이전 요청 응답은 게시하지 않는다. |
| H_006 Qt S-Parameter Display | 네 항의 주파수별 크기와 위상을 확인한다. 단위 변환 후 표시 오차는 마지막 표시 단위의 절반 이내로 한다. 영점의 위상은 미정으로 표시한다. 입력 변경·실패·취소 시 이전 결과와 내보내기를 무효화한다. |
| H_007 Touchstone Export & Verification | 완전한 최신 결과만 저장한다. 독립 파서 왕복과 쓰기 실패 시 기존 파일 보존을 검증한다. |
| H_008 Final Acceptance & H Stage Closure | Windows x64·ARM64와 macOS ARM64에서 저장 쿠폰 → Worker → Qt → 재입력한 파일의 결과를 대조한다. 원본 .bsi 해시 보존, 실패 경로, PR·병합 후 main 증거와 체크리스트를 확인한다. 필수 증거 누락 시 종료하지 않는다. |

## 독립 수치 판정

[사양서 v1.0](../specification/BoardSI_Development_Spec_v1.0.md)의 동일 모델 기준을 적용한다. [G의 단면 오차](g005-accuracy.md)와 S 변환 오차는 별도로 기록한다. 기존 [고정 벡터 생성기](../../tools/validation/generate_reference.py)의 175건은 코어 회귀용이다. H 통합 시험에는 네 쿠폰의 동일한 L′, C′, 길이 ℓ, Zref, Hz를 독립 고정밀 ABCD 계산에 입력하고 입력값과 기준 복소값을 보존한다.

- θ = 2πfℓ√(L′C′), Z₀ = √(L′/C′), A = D = cos θ, B = jZ₀ sin θ, C = j sin θ/Z₀로 둔다. Δ = A + B/Zref + CZref + D에서 S11 = (A + B/Zref − CZref − D)/Δ, S21 = 2/Δ, S22 = S11, S12 = S21이다.
- 별도 해석 벡터로 정합 시 S21 = exp(−jθ), 75 Ω 선로와 50 Ω 기준의 θ = π/2에서 S11 = 5/13, S21 = −j12/13을 확인한다. 비표준 공통 Zref, DC, 저주파, 대역 끝점도 포함한다.
- 각 점에서 최대 복소 절대오차 max|Sij−Sij_ref|, 상호성 |S12−S21|, 수동성 max(0, σmax(S)−1)은 각각 **10⁻⁶ 이하**다. 무손실 조건으로 SᴴS−I의 원소별 최대 절댓값도 10⁻⁶ 이하로 정한다. 누락·비유한값·예상 밖 거부는 실패다.
- [Touchstone 2포트 형식](https://ibis.org/connector/touchstone_spec11.pdf)에 따라 옵션 행은 `# Hz S RI R 50`의 50 자리에 실제 공통 Zref를 쓴다. 각 행은 Hz 뒤에 S11, S21, S12, S22 순으로 실수·허수를 쓴다. 재독출한 점 수·Hz·Zref는 원본과 같고 최대 복소 절대오차는 **10⁻¹² 이하**여야 한다. 상호 선로에서 숨는 열 교환은 네 값이 모두 다른 직렬화 전용 행렬로 검출한다.

차동·결합선로, 도체·유전체 손실, 동박 거칠기, 주파수 분산, Via/Pad, 임의 PCB 형상, Progressive Sweep과 실측 상관 검증은 제외한다. Physical SI는 NOT_RUN, PH-08 Gate Q는 FAIL로 유지하며 U/T 판정을 변경하지 않는다.
