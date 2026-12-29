# [I_006] BoardSI — Qt Lossy Analysis & Result Display

[Acceptance criteria](i001-lossy-line-baseline.md) · [Worker contract](i005-worker.md) · [Qt validation](../../apps/boardsi-qt-prototype/i006_lossy_qt.h)

저장한 .bsi의 Inspector에서 Port Configuration을 선택하고 **Use Port for Snapshot**을 누른다. Frequency Sweep과 구조를 선택한 뒤 **Run Lossy…**에서 출처, 물성 온도(°C), 국소 귀환 폭(m), DC 지원 및 누설 근거를 지정한다. Stripline은 두 귀환면의 양단 병렬 연결을 확인해야 한다. Microstrip은 도체 손실만 지원한다.

시험용 Stripline 예시는 23 °C, 하부 0.0002 m, 상부 0.0004 m, 양단 병렬, DC 지원, 누설 none이다. 이 수치를 실제 보드의 기본값으로 사용하지 않는다. 저장된 물성의 온도와 대역을 Worker가 검사한다. 균일 전류 근사이며 표피 효과와 분산을 포함하지 않는다. DC는 직렬 저항만 적용한다.

표의 주파수는 Hz이고 S11, S12, S21, S22는 선형 크기와 위상(°)이다. 크기가 정확히 0이면 위상은 undefined다. R′, L′, G′, C′는 각각 Ω/m, H/m, S/m, F/m이다. 모델, 구조, Zref, 유효 대역 및 점 수는 표 위에 표시한다. 구조나 선택, 원본 변경 및 재실행, 실패, 취소 시 이전 결과를 폐기한다. 손실 결과의 Touchstone 저장은 I_007에서 다룬다.

## Verification

Qt runtime의 qt-f011-large-native-artwork에서 [버튼 시험](../../apps/boardsi-qt-prototype/f011_selftest.h)을 실행한다. 시험 전용 쿠폰의 가정 물성에 23 °C를 명시한다. PH-05, PH-06A 및 PH-07A 상·하면에서 각각 DC~30 GHz 31점의 Hz와 RLGC를 17자리 표시 후 재변환하여 Worker 값과 대조한다. S 크기와 위상은 H_006과 같은 반올림 오차 한계를 사용한다. 잘못된 요청 ID, 필드 누락, 온도 불일치, 취소, 구조 변경과 기존 파일 보존을 검사한다. 로그의 I006 PASS와 플랫폼별 CI 결과를 함께 확인한다.

Physical SI NOT_RUN · PH-08 Gate Q FAIL · U/T unchanged.
