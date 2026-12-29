# [I_007] BoardSI — Lossy Touchstone Export & End-to-End Verification

[Acceptance criteria](i001-lossy-line-baseline.md) · [Run Lossy](i006-qt-lossy.md)

저장된 .bsi에서 Run Lossy를 완료한 뒤 **Export .s2p**를 선택한다. 저장 대화상자가 닫히면 현재 원본, 선택, 구조, 요청 ID와 손실 근거를 다시 검사한다. 전체 주파수와 RLGC 및 S 행렬 검증에 성공한 경우에만 Worker의 복소수 원값을 저장한다.

첫 줄은 `# Hz S RI R <Zref>`이며 각 행은 Hz 다음에 S11, S21, S12, S22의 실수부와 허수부 순이다. 표의 크기·위상과 RLGC는 파일에 포함되지 않는다. 균일 전류 근사 모델이며 표피 효과와 분산은 제외된다.

## Verification

Qt runtime의 [qt-f011-large-native-artwork](../../apps/boardsi-qt-prototype/f011_selftest.h)에서 PH-05, PH-06A의 combined 및 PH-07A 상·하면의 conductor 결과를 검사한다. DC부터 30 GHz까지 구조별 31점의 파일을 독립적인 C++ 스트림으로 읽어 헤더, Zref, 주파수, 행·열 수와 복소수 124개를 비교한다. 복소 절대 오차 한계는 1e-12이다. H007 비대칭 행렬로 상호적인 선로에서 구분하기 어려운 S21과 S12 순서를 검사한다.

요청 불일치, 불완전한 결과, 구조 변경, 실패·취소, .bsi 경로 거부를 검사한다. 기존 파일에 17바이트만 쓰는 시험으로 QSaveFile 취소 후 해시 보존을 확인한다. 원본과 출력 파일의 해시 및 플랫폼별 I007 PASS 로그를 확인한다.

Physical SI NOT_RUN · PH-08 Gate Q FAIL · U/T unchanged.
