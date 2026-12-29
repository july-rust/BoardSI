# [I_005] BoardSI — Worker Lossy Analysis Integration

2026-12-29 KST · [Scope](i001-lossy-line-baseline.md) · [Native](i004-lossy-s.md) · [Worker](../../apps/boardsi-native-file/src/i005.rs)

`boardsi-native-file execute-lossy FILE SHA256 PORT_ID PROFILE_ID REVISION STRUCTURE SNAPSHOT_SHA256 REQUEST_ID MODE SOURCE TEMP_C DC_SUPPORTED LEAKAGE LOWER_M UPPER_M PARALLEL`

[H_005](h005-worker.md)의 파일부터 요청 ID까지 같은 규약을 사용한다. 호출마다 새 ID를 발급하고 스냅샷에 대응하는 근거만 전달한다. 별도 artwork 토큰을 사용하지 않는다. MODE 이후의 합성 시험 예시는 다음과 같다.

- Stripline · `combined "I003 synthetic coupon revision A" 23 true none 0.0002 0.0004 true`
- Microstrip · `conductor "I003 synthetic coupon revision A" 23 false none 0.0002 - false`

SOURCE는 1~512 UTF-8 바이트의 출처다. DC_SUPPORTED와 PARALLEL은 true 또는 false, LEAKAGE는 none, finite, unknown 중 하나다. 두 폭은 국소 단면 기준 유효 귀환 폭(m)이며 상부가 없으면 -로 쓴다. 양단 병렬 여부를 임의로 정하지 않는다. 저장 물성과 대역 검사는 Native에 위임한다. DC 근거 부족과 혼합 유전체의 combined 요청은 전체 실패다.

F_050 캡처에 request_id, structure, section_model, lossy를 추가한다. BSI_LOSSY_TWO_PORT_V1의 model, mode, evidence, band_hz, length_m, reference_ohm과 전체 points를 함께 사용한다. 각 점은 frequency_hz, r_ohm_per_m, l_h_per_m, g_s_per_m, c_f_per_m 및 복소 RI 행렬 s=[[S11,S12],[S21,S22]]다. DC에는 직렬 저항만 적용한다. 균일 전류 근사이며 표피 효과와 분산을 포함하지 않는다.

호출자는 취소 시 ID를 무효화하고 프로세스를 종료한다. 정상 종료하고 LF 포함 59,000 바이트 미만인 완전한 응답만 검사한다. 현재 요청 ID, 파일·스냅샷·그리드 해시, 구조, 모델·근거, 기준 임피던스, 점수와 Hz 순서가 모두 일치해야 한다. Qt 수락과 표시는 I_006에서 구현한다.

[저장 쿠폰 시험](../../apps/boardsi-native-file/tests/g002/i005.rs)은 I_003 시험에서 호출한다. 선형 DC 포함과 로그 AC의 모든 점을 대조한다. Hz 상대차 ≤ 10⁻¹⁵, RLGC 상대차 ≤ 10⁻¹², 0은 정확히 일치, 복소 절대차 ≤ 10⁻¹²를 요구한다. 오류·취소 시 stdout과 원본 보존, 응답 식별, 58,999 및 59,000 바이트 경계를 검사한다.

`cargo test --locked -p boardsi-native-file -- --nocapture`

Physical SI NOT_RUN · PH-08 Gate Q FAIL · U/T 유지.
