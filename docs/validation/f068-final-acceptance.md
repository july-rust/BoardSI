# [F_068] BoardSI Native .bsi — Final Acceptance & F Stage Closure

**2026-12-25 KST · Native `.bsi` v1 정의 범위 인수 · F 단계 종료**

F 단계의 목표는 CAD 원본 없이도 지원 데이터를 다시 열고 보존할 수 있는 BoardSI 고유 파일 형식이다. 파일 계약과 구현은 F_001–004에서 확립했고, F_010에서 지원하는 다섯 입력 계열의 제한된 Artwork 재생을 검증했다. 이후 편집·검사·해석 준비 기능까지 아래 범위로 인수한다. 후속 개발 단계는 지정하지 않는다.

## 인수 근거

[기준 main](https://github.com/july-rust/BoardSI/commit/13947d11ad34c81de8c1f857803883485d17dcb4)의 [단일 체크리스트](https://github.com/july-rust/BoardSI/blob/13947d11ad34c81de8c1f857803883485d17dcb4/docs/development-checklist.md#stage-f)에서 F_001–067 각 번호와 별도 F_003_1을 확인했다. 번호별 병합 PR과 대조했다. 이는 모든 과거 명령을 다시 실행했다는 의미가 아니다.

| 범위 | 확인한 동작과 인수 한계 | 대표 근거 |
| --- | --- | --- |
| F_001–004 및 F_003_1 | SQLite v1 단일 파일, BSIG 9종, 정밀 왕복, 버전·확장 호환, Qt 열기·저장·다른 이름으로 저장, 취소·복구. 강제 종료·잠금·디스크 부족을 시험했다. 실제 정전은 미시험이다. | [계약](../architecture/f001-bsi-format-contract.md) · [Reader/Writer](f003-native-writer-reader-qualification.md) · [호환성](https://github.com/july-rust/BoardSI/pull/658) |
| F_005–010 | PADS, ODB++, KiCad, IPC-2581C, Gerber/Excellon의 지원 부분만 변환·재생한다. 미지원 입력의 완전 변환을 보증하지 않는다. | [통합 재생](https://github.com/july-rust/BoardSI/pull/674) |
| F_011–035 | Qt 제한 렌더링, 저장 정보·Net 조회, 검색·강조·페이지 이동, 오래된 응답 및 취소 처리. 10만 primitive 구조 열기 시험은 전체 렌더링 증거가 아니다. | [Qt](https://github.com/july-rust/BoardSI/pull/676) · [취소](https://github.com/july-rust/BoardSI/pull/707) · [성능 정책](f035-provisional-200ms-policy.md) |
| F_036–040 및 F_067 | 재료·두께 변경, Z 재계산, 원본 보호, 저장 후 재검사. 4·6·8 동박층별 두께 저장 14회, 중간층 및 거부 경로 포함. | [보완 시험](f067-stackup.md) · [최종 판정](https://github.com/july-rust/BoardSI/pull/756#issuecomment-8034211956) |
| F_041–045 | 기준 Net, 단일·차동 신호와 포트, 주파수 설정 저장 및 결정적 주파수 그리드 생성. 설정만으로 전기적 연속성을 보증하지 않는다. | [포트](https://github.com/july-rust/BoardSI/pull/722) · [그리드](https://github.com/july-rust/BoardSI/pull/728) |
| F_046–052 | 검증한 문서와 BoardModel·실행 설정 스냅샷을 결합하고 Worker와 Qt를 통해 해석 입력을 전달한다. | [보정 후 인수](https://github.com/july-rust/BoardSI/pull/735#issuecomment-7700399802) · [입력 전달](https://github.com/july-rust/BoardSI/pull/740) |
| F_053–066 | 입력·명시적 연결 경로·포트 사전 검사와 종합 판정. 합성 파일 7종에서 단일·차동은 PREFLIGHTS_PASSED, 경로 증거 부족은 INDETERMINATE, 나머지 4종은 BLOCKED. 원본 해시 유지. | [종합 시험](f066-readiness.md) · [최종 판정](https://github.com/july-rust/BoardSI/pull/755#issuecomment-8027574532) |

## 과거 판정과 잔여 위험

- F_034의 Windows x64 108 ms, 105 ms 실패는 유지한다. F_035에서 승인한 F013 잠정 합격선은 200 ms 이하이며 100 ms는 목표·경고 기준이다. 지연 원인은 미확정이다.
- F_038·039 병합 당시 PARTIAL은 유지한다. F_040과 F_067이 기록된 누락 항목을 보완했다. 유실된 과거 지시 원문 전체와의 일치 여부는 알 수 없다.
- F_067 main의 macOS 취소와 Windows ARM64 A_021 PADS 실패는 재시도 후 통과했다. A_021 최초 실패 원인은 미확정이다. Windows x64·ARM64, macOS ARM64와 잠정 Linux offscreen의 시험 지위를 구분한다.
- 실제 PCB의 전기적 접속·리턴 경로, 물리 SI 해석 실행 및 정확도, PH-08, 설치 배포, U/T 정식 인수는 이 결정의 범위 밖이다. [기존 차단 항목](../development-checklist.md#blocked)은 유지한다.

## 종료 검증

기준 main의 push 워크플로 13/13 성공을 확인했다. [스키마](https://github.com/july-rust/BoardSI/actions/runs/51579654675), [내구성](https://github.com/july-rust/BoardSI/actions/runs/51579654652), [호환성](https://github.com/july-rust/BoardSI/actions/runs/51579654639), [Qt](https://github.com/july-rust/BoardSI/actions/runs/51579654661)를 포함한다.

F_068은 문서 전용이다. 이 결정은 보호 병합과 병합 후 main 검증을 거쳐 확정한다. [F_068 PR](https://github.com/july-rust/BoardSI/pulls?q=is%3Apr+in%3Atitle+F_068)에 리뷰·병합 SHA·main 결과를 기록한다. 문서 변경으로 생략된 작업은 실행 성공에 포함하지 않는다.
