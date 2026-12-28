# [H_006] BoardSI — Qt S-Parameter Display

[인수 기준](h001-s-parameter-baseline.md) · [Worker 계약](h005-worker.md) · [표 검증](../../apps/boardsi-qt-prototype/h006_display_qt.h)

저장한 .bsi의 Inspector에서 Port Configuration을 선택하고 **Use Port for Snapshot**을 누른다. Frequency Sweep을 선택한 뒤 Stripline 또는 Microstrip 상·하면을 지정하고 **Run S-Parameters**를 누른다. 기존 Run Analysis는 G 단면 해석 전용이다.

표는 Hz와 S11, S12, S21, S22 순으로 선형 크기(무차원, 유효숫자 10자리)와 위상(°, 소수점 6자리)을 표시한다. S21은 1번 입사에 대한 2번 출사다. 정확한 영점은 undefined로 표시한다. 예를 들어 DC에서 반사는 0, 위상 미정이고 전달은 1, 0°다. Zref(Ω)는 두 포트의 공통 기준이다.

비동기 캡처 후 요청별 ID와 스냅샷으로 한 번 해석한다. 캡처 필드 전체, 구조, Zref, 점 수, DC, 양 끝점, 순서와 행렬을 검증한다. 내부 주파수는 Worker가 계산한 값을 사용한다. 59,000 바이트 이상 응답은 Worker에서 거부한다. 재실행, 선택·문서·구조 변경, 실패, 취소 시 표와 원본 응답을 함께 폐기한다. 파일 출력은 H_007에 속한다. 무손실 단일 종단 쿠폰만 지원하며 Physical SI NOT_RUN 및 PH-08 Gate Q FAIL을 유지한다.

## 검증

Qt runtime의 qt-f011-large-native-artwork에서 [버튼 시험](../../apps/boardsi-qt-prototype/f011_selftest.h)을 실행한다. PH-05, PH-06A, PH-07A 상·하면의 DC~30 GHz 선형 31점씩을 Worker 복소값과 대조한다. 크기와 위상의 마지막 표시 단위 절반에 부동소수점 비교 여유를 적용한다. 비대칭 행렬로 열 순서와 영점, 별도 캡처로 요청·그리드 불일치와 누락 거부, 구조 변경과 실패·취소, 원본 SHA-256 보존을 확인한다. 플랫폼별 결과는 PR 기록을 참조한다.
