# [G_006] BoardSI — Worker Solver Execution

2026-12-27 KST · Native Worker 호출 및 시험 계약 · [범위](g001-solver-baseline.md) · [독립 기준](g005-accuracy.md) · [구현](../../apps/boardsi-native-file/src/g006_solver.rs)

`boardsi-native-file execute-solver FILE SHA256 PORT_ID PROFILE_ID REVISION STRUCTURE`

STRUCTURE는 stripline(PH-05·PH-06A), microstrip-top 또는 microstrip-bottom(PH-07A)이다. 상·하면은 노출 공기를 명시적으로 선택한다. 다른 모델로 재시도하지 않는다. F050에서 저장 문서와 설정을 한 번 캡처하고 G002의 준비 상태와 단면 검사를 거쳐 동일 입력으로 n=64·128을 한 번씩 계산한다. 주파수별 반복은 없다.

성공 시 BSI_NATIVE_FILE_V1의 캡처 식별자와 result(BSI_LOSSLESS_COUPON_V1)를 함께 반환한다. native_read_only는 열어 본 문서의 속성이다. 이 명령은 원본을 쓰지 않는다. 기존 스냅숏의 solver_readiness와 physical_si는 변경하지 않는다. result에는 구조·경계·국소 치수, 격자와 잔차, C′·C₀′(F/m), 외부 L′(H/m), 유효 비유전율, Z₀(Ω), 단위 길이 지연(s/m), 전체 지연(s)이 들어간다. 적용 가정은 2D 무손실 준 TEM과 PEC이다.

오류 시 비정상 종료와 stderr 진단만 허용한다. JSON 본문은 59,000 바이트 미만이다. 취소는 호출자가 단일 작업 프로세스를 종료하는 방식이다. 호출자는 정상 종료와 완전한 응답을 확인하고 현재 요청의 문서·스냅숏·구조와 대조해야 한다. 취소·오류·입력 변경 시 기존 결과와 늦게 도착한 응답을 폐기한다. Qt 표시와 실제 PCB 검증은 범위 밖이다. PH-08 및 U/T 판정은 유지한다.

## 재현과 근거

`cargo test --locked -p boardsi-native-file --test f056_electrical_connectivity -- --nocapture`

[프로세스 시험](../../apps/boardsi-native-file/tests/g002/g006.rs)은 G003·004의 직접 해석과 같은 저장 파일로 7개 값의 상대 차이 ≤ 10⁻¹², 양쪽 격자 잔차 ≤ 10⁻⁸, 원본 바이트 보존을 요구한다. 준비 차단·불확정·차동·미승인 간격·잘못된 면·미지 구조·SHA 불일치·오래된 프로필에서 stdout이 비어야 한다.

Linux x86_64 Rust 1.75.0 로컬 22건 통과. 28개 값 최대 상대 차이 2.23 × 10⁻¹⁶ 미만. Z₀는 PH-05 54.809271 Ω, PH-06A 52.410964 Ω, PH-07A 양면 61.508485 Ω이다. 이는 전달 오차 시험이며 장 해석 오차는 G_005를 따른다. PR 및 main의 플랫폼 실행 기록은 해당 PR에서 관리한다.
