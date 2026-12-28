# [H_008] BoardSI — Final Acceptance & H Stage Closure

**2026-12-28 KST · BLOCKED · macOS 수치 검증 대기** · [인수 기준](h001-s-parameter-baseline.md) · [개발 체크리스트](../development-checklist.md#stage-h)

저장된 Native .bsi의 단일 종단 균일 선로에서 무손실 준 TEM 2포트 S 행렬을 계산하고 Worker를 거쳐 Qt에 표시한 뒤 .s2p로 저장하고 독립 파서로 다시 읽는 경로를 검증했다. 대상은 PH-05, PH-06A 내층과 PH-07A 상면·하면 합성 쿠폰 4건이다. **실제 PCB의 Physical SI는 NOT_RUN, PH-08 Gate Q는 FAIL이다.** U/T 판정은 유지한다.

## 플랫폼과 실행 근거

[제품 기준 88c3566](https://github.com/july-rust/BoardSI/commit/88c3566554593a541acb75ee2629f9b869bdb5a7)의 Windows push 실행과 같은 커밋의 macOS 전용 수동 실행(run_macos=true)을 대조했다. 각 링크는 실제 작업 기록이다.

| 대상 | Numerical core · debug 및 release | F043 Native Worker | Qt runtime · H_006 및 H_007 | 결과 |
| --- | --- | --- | --- | --- |
| Windows x64 | [수치](https://github.com/july-rust/BoardSI/actions/runs/52286906817/job/161711311399) | [Worker](https://github.com/july-rust/BoardSI/actions/runs/52244574399/job/161561559262) | [Qt](https://github.com/july-rust/BoardSI/actions/runs/52286906803/job/161700741385) | PASS |
| Windows ARM64 | [수치](https://github.com/july-rust/BoardSI/actions/runs/52286906817/job/161711390017) | [Worker](https://github.com/july-rust/BoardSI/actions/runs/52244574399/job/161561559688) | [Qt](https://github.com/july-rust/BoardSI/actions/runs/52286906803/job/161700741404) | PASS |
| macOS ARM64 | [수치](https://github.com/july-rust/BoardSI/actions/runs/52295847502/job/161784042162) | [Worker](https://github.com/july-rust/BoardSI/actions/runs/52295847429/job/161730347236) | [Qt](https://github.com/july-rust/BoardSI/actions/runs/52295847534/job/161730450938) | 수치 검증 대기 |

Windows F043 전용 실행은 [H_005의 224f530](https://github.com/july-rust/BoardSI/commit/224f530852955cf021ed76987144d319b7cf2f95)에서 재사용했다. 이후 차이는 Qt와 문서에만 있다. Worker 소스, 시험, Cargo 의존성과 워크플로가 같고 88c3566의 Numerical core에서도 Worker 시험을 실행했다. macOS Numerical core는 6회 러너가 배정되지 않은 채 취소됐다(각 약 15분, runner_id 0, 실행 단계 없음). 아직 debug·release 전체 결과를 확인할 수 없어 H 단계를 열어 둔다.

## 수치와 전달 정확도

[단일점](h002-transmission-line.md)과 [스윕](h003-frequency-sweep.md)은 같은 G 단면 해를 사용한다. [독립 ABCD](h004-accuracy.md)와 [Worker 대조](h005-worker.md)는 공통 50 Ω, 상한 30 GHz로 선형 DC 포함·제외와 로그 DC 제외·포함을 각각 31·31·31·32점 검사한다. 125점에서 4개씩 복소 성분 500개를 비교했다. 아래 관측값은 성공한 작업 로그의 최댓값을 유효숫자 7자리로 올림한 값이다.

| 항목 | 관측 상한 | 허용 상한 | 최대 위치 또는 판정 기준 |
| --- | ---: | ---: | --- |
| Native와 독립 ABCD의 복소 절대차 | 3.813183 × 10⁻¹⁶ | 10⁻⁶ | PH-06A, 24.0002 GHz, S12 |
| 상호성 잔차 | 0 | 10⁻⁶ | S12와 S21의 절대차 |
| 수동성 위반량 | 2.346536 × 10⁻¹⁶ | 10⁻⁶ | PH-05, 26 GHz, 최대 특잇값의 1 초과분 |
| 무손실 잔차 | 6.191074 × 10⁻¹⁶ | 10⁻⁶ | PH-06A, 약 8.000733 GHz, SᴴS−I의 최대 원소 크기 |
| Native와 Worker의 복소 절대차 | 1.144392 × 10⁻¹⁶ | 10⁻¹² | 동일 파일의 [직접 비교](../../apps/boardsi-native-file/tests/g002/h003.rs) |

추가로 Windows Numerical core와 macOS F043 로그의 H004 input과 H004 RI에서 기준값 자체를 교차 검산했다. Hz와 입력을 binary64로 복원하고 mpmath 1.3.0에서 십진 80자리로 계산했다. ρ = (Z₀−Zref)/(Z₀+Zref), p = exp(−j2πfℓ√(L′C′))일 때 반사는 ρ(1−p²)/(1−ρ²p²), 전달은 p(1−ρ²)/(1−ρ²p²)이다. 기록된 ABCD 기준값과의 최대 절대차는 6.59 × 10⁻²⁶ 이내였다. 이 검산은 같은 모델의 기준식만 확인한다. [G 단면 오차](g005-accuracy.md)는 별도다.

## 저장 파일에서 화면과 출력 파일까지

[Qt 버튼 시험](../../apps/boardsi-qt-prototype/f011_selftest.h)은 별도로 저장한 네 쿠폰을 각각 DC부터 30 GHz까지 1 GHz 간격으로 실행했다. 플랫폼당 124점으로 위 125점과 구성이 다르다. Qt runtime의 F_011 단계는 각 대상에서 offscreen으로 실행했다.

- [Qt 표](h006-display.md)에서 Worker 응답과 주파수 및 크기·위상 496쌍을 대조했다. 크기는 유효숫자 10자리, 위상은 소수점 6자리(°)의 마지막 단위 절반에 계산 여유를 적용했다. 영점 위상은 undefined다.
- [Touchstone](h007-touchstone.md)은 원본 복소값을 Hz S RI로 저장했다. [독립 재독출](../../apps/boardsi-qt-prototype/h007_touchstone_qt.h)에서 점 수, Hz, Zref가 일치하고 복소 성분 496개의 최대 절대차는 0이었다(한도 10⁻¹²). 별도 72.125 Ω 비대칭 행렬로 S11, S21, S12, S22 순서를 확인했다.
- 각 원본 .bsi의 SHA-256이 전후 일치했다. 잘못된 요청 ID·그리드 해시·누락된 점·확장자를 거부했다. 구조 변경과 실행 실패·취소 후에는 표와 저장용 응답이 비워지고 내보내기가 비활성화됐다. 부분 쓰기를 주입했을 때 기존 .s2p의 SHA-256이 보존됐다.

## 이력과 적용 한계

[H_001](https://github.com/july-rust/BoardSI/pull/766) · [H_002](https://github.com/july-rust/BoardSI/pull/769) · [H_003](https://github.com/july-rust/BoardSI/pull/770) · [H_004](https://github.com/july-rust/BoardSI/pull/771) · [H_005](https://github.com/july-rust/BoardSI/pull/772) · [H_006](https://github.com/july-rust/BoardSI/pull/773) · [H_007](https://github.com/july-rust/BoardSI/pull/774)의 최종 PR과 병합 후 main 워크플로 결과를 대조했다. H_007은 재시도 후 PR 14/14, main 12/12 성공이다. 생략된 작업은 플랫폼 실적으로 집계하지 않았다.

차동·결합선, 도체·유전체 손실, 거칠기, 분산, Via/Pad, 임의 PCB 형상, Progressive Sweep, 실측 상관은 범위 밖이다. Worker 응답은 59,000 바이트 미만으로 제한된다. H_008은 문서만 변경하며 보호 병합과 후속 main 검증 결과는 [H_008 PR](https://github.com/july-rust/BoardSI/pulls?q=is%3Apr+in%3Atitle+H_008)에 기록한다.
