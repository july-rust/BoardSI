# [G_004] BoardSI — Microstrip Solver Integration

2026-12-26 KST · [기준](g001-solver-baseline.md) · [단면](g002-cross-section.md) · [계약](m2-g2-ph07-acceptance-contract.md) · [독립 FVM](m2-g2-ph07-independent-reference.md)

[Native 호출](../../crates/boardsi-native/src/microstrip.rs)에서 bottom=false는 상면, true는 하면이다. G_002가 기준면에서 공기 방향으로 단면을 정렬한다. 방향이 다르면 실패한다. 폭 300 µm, 동박 50 µm, 단일 기판 200 µm, 가정 Dk 3.4, 공기 1, 마스크 없음만 허용한다. 기준면 0 V, 신호 1 V, 좌우 ±1.2 mm와 상단 0.8 mm는 영 법선 미분 경계다. 무손실·비분산·비자성 PEC 준 TEM 합성 모델에 한한다.

[공통 처리](../../crates/boardsi-native/src/lossless.rs)는 격자별 유전체와 진공 해를 검증하고 캡처별 결과를 반환한다. C′와 C₀′의 n=64→128 변화 한도는 각각 외층 2%, 내층 1.5%다. 외층은 1 < C′/C₀′ < Dk를 요구한다. L′는 진공 정전용량에서 유도한다. 취소는 추출 전후, 격자 사이, 반환 직전에 검사한다. 단일 FEM 계산 도중 즉시 취소는 지원하지 않는다. 조회 시 for_input에 현재 캡처를 전달한다.

[저장 시험](../../apps/boardsi-native-file/tests/g002/g004.rs)은 1 mm 선로를 재개방하고 바이트 보존 확인 후 파일을 삭제한다. 양 방향 각각 독립 FVM n=128의 86.3034973531 pF/m, 33.6251585682 pF/m, 61.920282471 Ω, 5.343936934 ns/m와 대조한다. 각 상대 오차 한도는 3%다. 반대 방향, 내층, 폭 325 µm, 취소, 이전 캡처도 검사한다.

`cargo test --locked -p boardsi-native-file --test f056_electrical_connectivity g00 -- --nocapture`

플랫폼별 실측과 PR 및 main 판정은 해당 PR의 수치 시험 로그를 참조한다. Worker·Qt, 다층·마스크, 실제 PCB, PH-08 Gate Q 및 U/T 판정은 변경하지 않는다.
