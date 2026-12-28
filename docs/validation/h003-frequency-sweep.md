# [H_003] BoardSI — Frequency Sweep Integration

2026-12-28 KST · [범위](h001-s-parameter-baseline.md) · [단일점](h002-transmission-line.md)

[Native sweep](../../crates/boardsi-native/src/s_parameters.rs)은 현재 입력과 일치하는 G 해 하나로 선로와 공통 기준 임피던스를 한 번 구성한다. F_045의 불변 점을 그대로 Hz로 변환한다. 선형 DC는 설정 점 수에 포함되고 로그 DC는 RF 점 앞에 추가된다. 출력은 입력 및 그리드 digest, 기준 Ω, 입력 순서의 LineResult 배열이다. S21은 s[1][0]이다.

변환 실패, 비유한 값, 중복·역순, DC 설정 위반, 유전체 대역 이탈은 0부터 시작하는 점 인덱스로 거부한다. G 단면의 내층 상하 재료는 동일하다. 각 점 직전 및 결과 반환 직전에 취소를 확인한다. 취소 또는 수치 오류가 발생하면 누적 벡터를 폐기한다.

| 저장 쿠폰 | 모드 | DC | 전체 점 수 |
| --- | --- | --- | --- |
| PH-05 | 선형 | 포함 | 31 |
| PH-06A | 선형 | 제외 | 31 |
| PH-07A 상면 | 로그 | 제외 | 31 |
| PH-07A 하면 | 로그 | 포함 | 32 |

[저장 파일 시험](../../apps/boardsi-native-file/tests/g002/h003.rs)은 G_003·004의 해를 재사용한다. 30 GHz까지 125점의 주파수와 네 복소 성분을 단일점 결과와 비교하고 시작·중간·반환 직전 취소를 확인한다. Native 단위 시험은 두 번째 점 오류 주입 후 호출 중단, 반올림 중복, 역순, 대역 및 DC 위반을 검사한다.

- F003 · `cargo test -p boardsi-native --locked h003`
- F043 · `cargo test -p boardsi-native-file --locked --test f056_electrical_connectivity g00 -- --nocapture`

독립 고정밀 검증은 H_004, Worker와 Qt 연결 및 파일 출력은 H_005~007에서 다룬다. Physical SI NOT_RUN, PH-08 Gate Q FAIL 및 U/T 판정 유지.
