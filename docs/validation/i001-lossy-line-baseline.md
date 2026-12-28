# [I_001] BoardSI — Lossy Transmission Line Baseline & Scope Definition

**2026-12-29 KST · 기준 확정** · [검토한 main](https://github.com/july-rust/BoardSI/commit/db78a75751c93a808032d689391cc7eb2c141526) · [체크리스트](../development-checklist.md#stage-i) · [사양서 v1.0](../specification/BoardSI_Development_Spec_v1.0.md)

I 단계는 저장된 .bsi의 단일 종단 균일 선로에 명시한 손실 모델을 적용해 주파수별 RLGC와 2포트 S를 검증한다. I_001은 소스 감사와 시험 기준 확정까지다. 아래 손실 계산과 플랫폼 시험은 후속 명령의 목표다. **Physical SI NOT_RUN · PH-08 Gate Q FAIL · U/T 판정 유지.**

## H 종료 시점의 확인 결과

| 경로 | 재사용할 근거와 남은 제약 |
| --- | --- |
| [H_008](h008-final-acceptance.md) · [스윕 시험](../../apps/boardsi-native-file/tests/g002/h003.rs) | PH-05·PH-06A 내층과 PH-07A 상·하면 합성 쿠폰을 보존한다. 무손실 125점·500개 복소값의 독립 기준 대비 오차 상한은 3.813183 × 10⁻¹⁶이다. Qt 시험은 별도 124점이다. 두 집합은 무손실 회귀용이다. |
| [재료](../../crates/boardsi-import/src/material_contract.rs) · [단면](../../crates/boardsi-native/src/cross_section.rs) | 재료 계약에는 Df와 도전율 검사가 있다. Gap의 Dk·대역·평면 ID만으로 도체 저항과 유전체 손실은 결정되지 않는다. 같은 입력에서 도체별 재료와 귀환 단면을 추적해야 한다. |
| [Native](../../crates/boardsi-native/src/s_parameters.rs) · [코어](../../crates/boardsi-numerics/src/lib.rs) | prepare는 R′=G′=0, L′=Lext′, C′=유전체 포함 정전용량으로 선로 하나를 만든다. UniformLine::at은 주어진 스칼라 RLGC를 변환한다. 길이 양수인 손실 DC는 Unsupported다. 주파수마다 RLGC를 준비하고 DC는 별도 극한으로 처리해야 한다. |

## 손실 모델과 지원 경계

[수치 계약](../architecture/numerical-contract.md)과 [물리 모델 제안](../architecture/m2-rlgc-physical-model-adr.md)을 따른다. 결과는 Approximate로 표시한다. 무손실 모드와 손실 모드를 구별하고 입력 스냅샷, 재료 출처·온도 조건·유효 대역, 모델 버전과 가정을 결과 식별에 포함한다.

- 양의 길이 ℓ, Near 1·Far 2, 두 포트에 동일한 유한 양의 실수 Zref를 요구한다. 선형·로그 그리드의 점수·순서·Hz·digest를 보존한다. 합성 시험의 AC 범위는 **0 < f ≤ 30 GHz** 중 모든 관련 물성과 모델의 유효 대역 교집합이다. 끝점 포함 여부를 검사하고 범위 밖 한 점도 외삽하거나 삭제하지 않는다. 30 GHz는 시험 상한이다.
- 균일 직사각형 도체 하나의 R′dc = ρ/(wt) = 1/(σwt) [Ω/m]다. 폭·두께 [m], σ [S/m]는 유한 양수여야 한다. 신호와 귀환 저항을 더한다. 복수 귀환은 양단 병렬 접속과 각 유효 단면이 명시된 경우에만 병렬 합성한다. 평면 폭이나 전류 분배를 추정하지 않는다.
- DC는 DC 물성 및 누설 없음이 명시된 경우에만 직렬 저항 Rs = ℓR′dc,loop [Ω]로 계산한다. S11=S22=Rs/(2Zref+Rs), S21=S12=2Zref/(2Zref+Rs)다. 누설 미상·유한 누설·DC 근거 부족 시 DC 포함 요청 전체를 거부한다. 무손실 DC 우회나 임의의 작은 양의 주파수 대입을 금지한다.
- AC의 최소 합성 모델은 균일 전류 가정의 R′=R′dc,loop, L′=Lext′ [H/m], C′ [F/m]는 같은 Dk의 G 해를 쓴다. 상수 항은 상수로 명시한다. 독립 근거가 있는 주파수별 RLGC 벡터는 변환 시험에 별도 사용한다. Dk가 달라지는 점에 고정 C′를 재사용하지 않는다.
- 균질 Stripline에서만 G′=2πf C′ Df [S/m]를 사용한다. Dk>0, Df=tan δ≥0이며 0은 명시된 무손실에 한한다. 전도 손실을 중복 합산하지 않는다. 공기 노출 Microstrip은 유전체별 전계 에너지 기여가 검증되기 전까지 전체 C′에 기판 Df를 적용하지 않는다. 명시적 도체 손실 단독 시험과 유전체 손실 요청 거부를 구분한다.
- 비유한 값, 음의 R′·G′, 비양의 L′·C′, 물성 누락·상충, 만료 입력은 원인을 남기고 중단한다. 표피·근접 효과의 전류 분포 해석, 내부 인덕턴스 추출, 거칠기·광대역 분산 모델, 차동·결합선, Via/Pad, 임의 PCB, 실측 상관은 제외한다.

## 독립 기준 데이터와 판정

제품 계산기를 호출하지 않는 고정밀 기준식으로 입력·복소 RI·최악 주파수와 포트를 보존한다. 다음 값은 합성 시험 전용이다.

| 시험 | 입력 | 기대값 |
| --- | --- | --- |
| DC 직렬 | σ=5 × 10⁷ S/m, w=100 µm, t=20 µm인 신호와 동일한 귀환 1개, ℓ=0.1 m, Zref=50 Ω | 도체당 10 Ω/m, Rs=2 Ω, S11=1/51, S21=50/51 |
| 균질 유전체 | 1 GHz, C′=100 pF/m, Df=0.01 | G′=0.002π S/m |
| AC 정합 | R′=10 Ω/m, L′=250 nH/m, G′=0.004 S/m, C′=100 pF/m, ℓ=0.1 m, 1 GHz, Zref=50 Ω | Zc=50 Ω, S11=S22=0, S21=S12=−exp(−0.02) |

AC에서 z=R′+jωL′, y=G′+jωC′, γ=√(zy)는 감쇠가 음수가 되지 않고 무손실에서 위상이 양수가 되는 가지를 쓴다. Zc=z/γ, A=D=cosh(γℓ), B=Zc sinh(γℓ), C=sinh(γℓ)/Zc로 두고 [H의 ABCD 변환](h001-s-parameter-baseline.md)을 적용한다. 도체만·유전체만·복합·무손실, 비정합과 비표준 Zref, 저주파와 대역 경계, 주파수마다 값이 달라지는 벡터를 포함한다.

모든 점에서 max|Sij−Sij_ref|, |S12−S21|, max(0, σmax(S)−1)은 각각 **10⁻⁶ 이하**다. 손실선에는 무손실 유니터리 조건을 요구하지 않는다. 정합 감쇠와 양의 소모 전력을 따로 검증해 손실 누락을 검출한다. Native↔Worker와 .s2p 왕복의 최대 복소 절대차는 각각 **10⁻¹² 이하**이며 점수·순서·Hz·Zref가 일치해야 한다.

## 명령별 인수 기준

| 명령 | 필수 증거 |
| --- | --- |
| I_002 Material Loss & DC Resistance Integration | σ·ρ·Dk·Df의 출처와 단위, 신호·귀환 저항, 직렬 DC 기준해, 누락·미지원 DC 거부 |
| I_003 Frequency-Dependent RLGC Integration | 주파수별 네 항과 단위, 균질 G′ 기준값, 대역 안팎·공기 혼합·이중 계상 방지 |
| I_004 Lossy S-Parameter & Accuracy Verification | 독립 ABCD 전 성분 대조, 수동성·상호성·감쇠, H 무손실 회귀, 중간 실패 시 전체 폐기 |
| I_005 Worker Lossy Analysis Integration | 직접 계산 대조, 요청·모델·그리드 식별, 취소·오래된 응답·59,000 바이트 이상 응답 차단 |
| I_006 Qt Lossy Analysis & Result Display | 모델과 한계, RLGC 단위 및 S 크기·위상 대조, 영점 위상 미정, 변경·실패 시 표시와 저장 무효화 |
| I_007 Lossy Touchstone Export & End-to-End Verification | 최신 완전한 결과만 Hz S RI 순서 S11·S21·S12·S22로 저장, 독립 재독출, 원본 .bsi 및 쓰기 실패 시 기존 파일 해시 보존 |
| I_008 Final Acceptance & I Stage Closure | Windows x64·ARM64와 macOS ARM64의 수치·Worker·Qt·파일 경로 증거, PR 및 main 결과와 체크리스트 대조 후 종료 |

[플랫폼 정책](../../AGENTS.md)에 따라 일반 문서 작업에는 macOS를 배정하지 않는다. 종료 검증에서는 동일 입력의 기존 증거를 재사용하고 생략한 작업은 통과로 집계하지 않는다.
