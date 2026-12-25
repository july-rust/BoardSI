# [G_001] BoardSI — Solver Baseline & Scope Definition

**2026-12-25 KST · G 단계 개발·시험 기준** · [검토한 main](https://github.com/july-rust/BoardSI/commit/ad8c44ba809da99cb464075c32396aa47fd0c562) · [F 종료](f068-final-acceptance.md) · [단일 체크리스트](../development-checklist.md#stage-g)

G_001은 소스와 기존 시험 기록의 대조 및 인수 기준 확정까지다. 아래 수치는 후속 구현의 합격선이다. 이번에 FEM을 실행하거나 실측 정확도를 검증하지 않았다. G_008에서 통합 결과와 main을 확인하고 종료한다. 기존 M2의 G0/G1/G2와 이번 작업 번호는 별개다.

## 재사용 결정

[실험용 Rust FEM](../../prototypes/m2-lossless-fem/Cargo.toml)은 [제품 workspace](../../Cargo.toml)와 분리돼 있다. 공통 [P1 삼각형 조립·CSR·CG](../../prototypes/m2-lossless-fem/src/lib.rs)와 아래 형상별 해석기를 재사용한다. 예제 생성자의 고정 치수를 사용자 입력으로 대체하는 어댑터와 검증이 필요하다. 수치 코어를 복제하거나 CLI 출력 문자열을 계산 입력으로 쓰지 않는다.

| 기존 근거 | 확인한 범위와 G 단계 용도 |
| --- | --- |
| [PH-03](m2-validation-audit-hardening.md) | [extract_plate](../../prototypes/m2-lossless-fem/src/plate.rs)의 평행판 해석해 회귀 n=8,16,32. 단위와 유전율 검산용이다. |
| [PH-04](m2-g1-lossless-fem-evidence.md) | extract_ideal의 접지 상자 1종은 부분 검증이다. 상단·측면 PEC이므로 외층 기본 모델로 쓰지 않는다. |
| [PH-05](m2-g2-ph05-fem-evidence.md) | [extract_stripline](../../prototypes/m2-lossless-fem/src/stripline.rs)으로 균질 대칭 내층을 계산한다. |
| [PH-06](m2-g2-ph06-fem-evidence.md) | [extract_asymmetric](../../prototypes/m2-lossless-fem/src/asymmetric_stripline.rs)으로 비대칭 내층의 균질 또는 지원하는 두 영역을 계산한다. |
| [PH-07](m2-g2-ph07-fem-evidence.md) · [감사](e001-ph07-post-audit-closure.md) | [extract_microstrip](../../prototypes/m2-lossless-fem/src/multilayer_microstrip.rs)의 외층 기판·공기와 계약에 맞는 층·마스크만 허용한다. 상단·측면은 유한 거리의 영 법선 미분 경계다. |

[UniformLine::at](../../crates/boardsi-numerics/src/lib.rs)은 주어진 스칼라 RLGC의 전송선로 연산이다. 단면 추출과 독립 기준값 생성에는 쓰지 않는다. G에서 차동·결합선, 손실·분산·거칠기, 불연속부·비아 모델링, S-parameter·Touchstone, 3D 및 실제 보드 대역 정확도는 제외한다. PH-08 Gate Q FAIL과 기존 U/T 판정은 유지한다.

## G_002 입력 계약

1. [SolverInputHandoff](../../crates/boardsi-native/src/solver_input_handoff.rs)의 동일 캡처에서 model, signal_definition, port_configuration, snapshot과 주파수 그리드를 읽는다. 파일을 다시 열지 않는다. [종합 판정](../../crates/boardsi-native/src/solver_readiness.rs)이 Blocked 또는 Indeterminate이면 중단한다. PreflightsPassed는 추가 단면 검사를 시작할 조건이다. [F_066](f066-readiness.md)의 차동 통과 예는 G에서 거부한다.
2. [BoardModel](../../crates/boardsi-model/src/lib.rs)의 ObjectId로 선택한 단일 종단 2포트와 한 직선 구간을 유일하게 연결한다. Trace.centreline에서 길이 ℓ, width_m에서 폭, Layer.z_m과 thickness_m에서 도체 양면 및 절연 간격, material에서 Dk와 유효 대역을 얻는다. 정확한 유리수 좌표로 비교 후 SI 실수로 변환한다. 보드 Z는 아래로 증가하므로 아래 기준면의 신호 쪽 면을 원점으로 잡아 위쪽을 양으로 변환한다. 아랫면 배선은 국소 좌표를 반전한다. 두께를 중심 높이로 오인하지 않는다.
3. 외층은 한 면, 내층은 위아래 두 면에 대해 기준 Net과 CopperArea의 실제 덮임을 확인한다. 구간 전장과 모델의 횡방향 경계까지 연속이어야 한다. Net 이름이나 층 종류만으로 면을 가정하지 않는다. 슬롯·공극·변폭·분기·절곡·다른 도체 간섭, 영역 증거 부족, 모호한 재료 또는 격자 불일치는 사유를 반환하고 수치를 내지 않는다. 공기·마스크·유전체를 임의로 대체하지 않는다.
4. 합성 .bsi를 저장·재개방한 뒤 원 설계의 ID, 구조, 폭, 두께, 양면 간격, 층 순서, 길이와 Dk를 대조한다. PH-05는 0.80 mm 면간 거리와 0.05 mm 동박에서 양쪽 0.375 mm, PH-06은 아래 0.275 mm와 위 0.475 mm, PH-07 A는 기판 0.20 mm가 기대값이다. 앞의 거부 조건을 하나씩 주입하고 오래된 캡처의 결과가 표시되지 않는지 검사한다.

## 계산과 인수

G_003은 Stripline, G_004는 Microstrip을 맡는다. 균일한 직사각형 PEC 단면, 신호 1 V와 기준 0 V, 등방·비자성·비분산·무손실 2D 준 TEM을 적용한다. 동일 형상·경계에서 실제 유전체와 진공을 각각 풀어 C′와 C₀′ [F/m]를 구한다.

- εeff = C′/C₀′, L′ = μ₀ε₀/C₀′ [H/m]이며 외부 인덕턴스만 포함한다.
- Z₀ = √(L′/C′) [Ω], 단위 길이 지연 τ′ = √(L′C′) [s/m], 구간 지연 = ℓτ′ [s]. 주파수 점마다 같은 정전계 문제를 반복하지 않는다.
- 결과에 입력 식별자, 모델·경계, 격자, 잔차, 단위와 가정을 연결한다. 비유한 값, 양수가 아닌 물리량, 미수렴, 취소 또는 자원 한도 초과는 성공으로 표시하지 않는다. 기존 형상별 240,000 노드 한도를 유지한다.

### 독립 검증 기준

같은 형상과 경계의 독립 FVM을 기준으로 각 값의 절대 상대 오차를 따로 판정한다. n=128, 반폭 1.2 mm, PH-07 상단 높이 0.8 mm를 기준으로 한다. 격자 변화는 n=64에서 128로 세분한 C′와 C₀′ 각각에 적용한다.

| 고정 계약 | FEM 대 FVM | FEM / FVM 격자 변화 상한 |
| --- | --- | --- |
| [PH-05](m2-g2-ph05-acceptance-contract.md) | C′, C₀′, Z₀ 각각 ≤2%. C′/C₀′와 τ′는 균질 해석식 대비 각각 ≤0.1% | 1.5% / 1% |
| [PH-06 A·B](m2-g2-ph06-acceptance-contract.md) | C′, C₀′, Z₀, τ′ 각각 ≤2% | 1.5% / 1% |
| [PH-07 A–D](m2-g2-ph07-acceptance-contract.md) | C′, C₀′, Z₀, τ′ 각각 ≤3% | 2% / 1.5% |

원 계약의 잔차·전하 보존·에너지·경계 민감도·대칭 및 거부 시험도 모두 유지한다. 유도량 일치만으로 장 해석을 인수하지 않는다. 기존 쿠폰 오차를 임의 PCB에 적용하지 않는다. 새 형상은 독립 기준과 허용치를 실행 전에 정하고 미검증 구조는 지원 범위에서 제외한다.

통합 인수에는 같은 .bsi의 Rust 결과와 Worker·Qt 표시값 대조(단위 변환 후 표시 최소 자릿수의 반 단위 이내), 실패 시 이전 수치 제거, 원본 해시 보존이 필요하다. Windows x64·ARM64, macOS ARM64별 입력·예상값·실제값·오차·커밋과 CI를 남긴다. Linux offscreen은 보조 증거다. 필수 시험 실패·누락은 인수할 수 없다.
