# [H_005] BoardSI — Worker S-Parameter Execution

2026-12-28 KST · [H 인수 기준](h001-s-parameter-baseline.md) · [Worker](../../apps/boardsi-native-file/src/g006_solver.rs) · [직접 대조](../../apps/boardsi-native-file/tests/g002/h003.rs)

`boardsi-native-file execute-s-parameters FILE SHA256 PORT_ID PROFILE_ID REVISION STRUCTURE SNAPSHOT_SHA256 REQUEST_ID`

[G_006](g006-worker.md)의 인자 뒤에 F_050 캡처의 소문자 run_configuration_snapshot_sha256 및 매 호출마다 새로 부여하는 1~64자리 16진 문자열을 붙인다. 문서·프로필·스냅샷 확인 후 한 번의 G 단면 해를 [H_003](h003-frequency-sweep.md)에 전달한다. 기존 execute-solver 응답은 그대로 유지한다.

BSI_NATIVE_FILE_V1 응답은 캡처 필드와 result 외에 request_id와 s_parameters를 포함한다. schema는 BSI_LOSSLESS_TWO_PORT_V1, reference_ohm은 공통 기준 Ω, points는 저장 그리드 순서의 frequency_hz와 s 배열이다. s는 [[S11,S12],[S21,S22]]이며 각 항은 [실수,허수]이다. 전체 JSON이 59,000 바이트 이상이면 오류로 끝내며 분할하거나 점을 생략하지 않는다.

프로세스 하나가 요청 하나를 처리한다. 취소 시 호출자는 요청 ID를 무효화하고 자식 프로세스를 종료한다. 정상 종료한 완전한 응답만 수락하며 현재 ID·문서·스냅샷·그리드·구조·점 수가 하나라도 다르면 폐기한다. Qt의 수락 및 표시 구현은 H_006에서 다룬다. Physical SI NOT_RUN, PH-08 Gate Q FAIL 및 U/T 판정 유지.

## 재현

`cargo test --locked -p boardsi-native-file --test f056_electrical_connectivity g00 -- --nocapture`

[프로세스 시험](../../apps/boardsi-native-file/tests/g002/g006.rs)은 저장 쿠폰 4종의 기존 결과·캡처 필드 보존과 요청 ID 반환, 만료된 스냅샷·잘못된 ID·프로세스 취소 시 stdout 부재를 검사한다. 선형·로그 및 DC 포함·제외 125점에서 Zref 일치, Hz 상대차 ≤ 10⁻¹⁵(DC는 정확히 0), 복소 성분 500개 각각의 절대차 ≤ 10⁻¹²를 요구한다. [H_004](h004-accuracy.md)의 독립 기준과 구별되는 전달 시험이다.
