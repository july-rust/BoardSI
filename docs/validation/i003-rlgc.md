# [I_003] BoardSI — Frequency-Dependent RLGC Integration

2026-12-29 KST · [I_001 인수 기준](i001-lossy-line-baseline.md) · [I_002 재료 증거](i002-material-dc.md)

## 적용 범위

[Native sweep](../../crates/boardsi-native/src/material_loss/rlgc.rs)은 검증된 G 해와 동일 입력의 명시적 귀환 조건을 사용한다. Approximate uniform-current RLGC v1, 모드, Evidence(스냅샷 digest 포함), 그리드 digest와 재료가 결과의 근거다. 모든 재료 대역을 교차하고 30 GHz에서 제한한다. 선형·로그 표본을 원래 순서와 Hz로 유지하며 실패하면 전체를 반환하지 않는다.

| 항목 | 단위 | 합성 모델 |
| --- | --- | --- |
| R′ | Ω/m | 신호와 등가 귀환의 합, 균일 전류 상수 |
| L′ | H/m | 동일 단면의 외부 인덕턴스 상수 |
| G′ | S/m | 균질 Stripline 복합 모드에서만 2πf C′ Df, 도체 단독은 0 |
| C′ | F/m | 같은 Dk로 계산된 정전용량 상수 |

도체 전도율은 R′에만 반영한다. 공기가 포함된 Microstrip에서 복합 모드는 거부한다. DC를 포함할 때만 DC 물성 근거와 누설 없음이 필수다. DC에서 G′=0이며 L′·C′는 정적 계수다. 표피·근접 효과, 분산, 실측 상관과 손실 S 변환은 이번 범위에서 제외한다.

## 시험 근거

- `cargo test --locked -p boardsi-native i003` — 1 GHz, 100 pF/m, Df 0.01에서 0.006283185307179586 S/m 대조. 양 끝점, 범위 밖과 비유한 값 검사.
- [저장 후 재개방 시험](../../apps/boardsi-native-file/tests/g002/i003.rs) — `cargo test --locked -p boardsi-native-file --test f056_electrical_connectivity i003`. 선형 DC 포함 Stripline 및 로그 AC Microstrip의 전 표본에서 네 항과 Hz를 비교한다. 복합 모드의 R′ 불변, G′ 단일 계상, 만료 증거 및 누설 미상 DC 거부를 확인한다.

I_004에서 손실 S 변환과 독립 정확도 검증을 진행한다. Physical SI NOT_RUN · PH-08 Gate Q FAIL · U/T 유지.
