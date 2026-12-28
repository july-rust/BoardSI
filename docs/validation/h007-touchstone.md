# [H_007] BoardSI — Touchstone Export & Verification

[H_001 인수 기준](h001-s-parameter-baseline.md) · [H_006 실행](h006-display.md)

저장된 쿠폰에서 Run S-Parameters가 성공하면 Export .s2p를 누르고 저장 위치를 선택한다. 취소하면 쓰지 않는다. 저장 직전에 요청 ID, 문서 감시 상태, 선택과 구조, 캡처 및 전체 응답을 재검사한다. 구조나 선택이 바뀌면 재실행한다.

[출력 코드](../../apps/boardsi-qt-prototype/h007_touchstone_qt.h)는 Worker 원본을 사용한다. 옵션은 `# Hz S RI R <공통 기준 임피던스>`이며 각 줄은 Hz, S11, S21, S12, S22 순의 실수·허수 쌍이다. 각 수는 십진 유효숫자 최대 17자리다. 확장자와 대상 종류를 검사하고 QSaveFile로 임시 파일에 쓴 뒤 전체 기록 시에만 교체한다. 직접 쓰기 대체 경로는 사용하지 않는다.

Qt runtime의 G007/H006 쿠폰 4종에서 각각 31점을 저장한다. 독립 C++ 스트림 파서로 옵션, 행과 열 수, Hz 및 Zref의 일치, 복소 절대오차 최댓값 ≤ 10⁻¹²를 검사한다. 72.125 Ω 비대칭 행렬로 포트 순서를 구분한다. 요청 불일치, 잘못된 확장자, 구조 변경, 실패와 취소 시 무효화, 부분 쓰기 후 기존 SHA-256 및 원본 .bsi 보존을 확인한다. 실행 결과는 PR 기록을 참조한다.

무손실 단일 종단 2포트 전용이다. Physical SI NOT_RUN, PH-08 Gate Q FAIL을 유지한다. H_008에서 플랫폼별 최종 인수를 수행한다.
