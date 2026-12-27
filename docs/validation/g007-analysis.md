# [G_007] BoardSI — Qt Analysis & Result Display

2026-12-27 KST · [인수 기준](g001-solver-baseline.md) · [Worker 계약](g006-worker.md) · [Qt 결과 검증](../../apps/boardsi-qt-prototype/g007_analysis_qt.h)

저장된 Native .bsi의 Inspector에서 Port Configuration을 선택하고 **Use Port for Snapshot**을 누른다. 저장된 Frequency Sweep을 선택하고 Stripline 또는 공기에 노출된 Microstrip의 상면·하면을 지정한 뒤 **Run Analysis**를 누른다. 한 번의 비동기 Worker 호출로 계산한다. 주파수별 해석이나 실측 PCB 검증은 지원하지 않는다.

결과 창은 Z₀(Ω), 구간 지연(ps), 단위 길이 지연(ns/m), 유효 비유전율, C′와 C₀′(pF/m), 외부 L′(nH/m)를 유효숫자 12자리로 표시한다. 아래로 스크롤하면 치수, 모델 경계, 두 격자와 잔차, trace, 포트·프로필과 문서·스냅숏 SHA-256을 확인할 수 있다. 새 실행·구조 변경·입력 무효화 시 결과를 지운다. 취소·오류·지원하지 않는 형상은 수치를 남기지 않는다. Physical SI는 NOT_RUN이다.

## 검증 방법

Qt runtime의 qt-f011-large-native-artwork에서 [실제 버튼 시험](../../apps/boardsi-qt-prototype/f011_selftest.h)을 실행한다. G002와 공유하는 시험 전용 쿠폰 4개를 각각 저장한다. PH-05, PH-06A, PH-07A 상·하면에서 G006의 Z₀ 기준 54.809271, 52.410964, 61.508485, 61.508485 Ω과 절대 차이 0.000001 Ω 이내를 요구한다. 별도 캡처와 식별자를 대조하고 동일 Worker 응답의 7개 SI 값을 표시 단위로 바꿔 화면 문자열과 비교한다. 원본 SHA-256, 음수 임피던스 거부, 구조 변경, 잘못된 구조 실행, 취소를 검사한다. 결과는 f051_evidence의 g007_analysis 및 G007 PASS 로그에 남긴다.

개발 빌드도 테스트와 동일하게 FEM 패키지만 최적화한다. 제품 계산식과 파일 형식은 유지한다. PR과 main의 플랫폼별 실행 결과는 해당 PR에 별도로 기록한다. G_008 통합 인수, PH-08 Gate Q 및 U/T 판정은 이 변경에 포함하지 않는다.
