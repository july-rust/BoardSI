# [G_003] BoardSI — Stripline Solver Integration

2026-12-25 KST · [기준 main 26e5248](https://github.com/july-rust/BoardSI/commit/26e5248fc893cb4ed344abc6ffc67240c68353ed) · [체크리스트](../development-checklist.md#stage-g) · [인수 기준](g001-solver-baseline.md) · [입력 제한](g002-cross-section.md)

**PASS (scoped)** — Native Rust에서 합성 단일 종단 내층 두 종류를 검증했다. Worker·Qt 표시, 외층, 복수 유전체, 손실, 분산, 차동 및 실제 PCB 정확도는 범위 밖이다. PH-08 Gate Q FAIL과 기존 U/T 판정은 유지한다.

## 호출과 제한

[stripline::solve](../../crates/boardsi-native/src/stripline.rs)는 같은 SolverInputHandoff에서 G_002 검사를 거친다. 유효 대역 내 가정 Dk 3.4, 폭 300 µm, 두께 50 µm, 면간 거리 800 µm, 반폭 1.2 mm로 한정한다. 다른 형상과 물성은 독립 검증 전까지 거부한다. 국소 중심 높이는 아래 간격에 두께의 절반을 더한다. 신호 1 V와 두 기준면 0 V는 PEC, 좌우는 영 법선 미분, 균질 비자성 무손실 준 TEM 모델이다.

별도 workspace의 [기존 FEM](../../prototypes/m2-lossless-fem/src/lib.rs)을 경로 의존성으로 연결했다. 각 격자에서 유전체와 진공을 각각 한 번 풀고 주파수별로 반복하지 않는다. n=128은 49,665 노드로 기존 240,000 한도 이내다. 취소는 추출 전후, 두 격자 사이와 반환 전에 확인한다. 단일 FEM 호출 도중에는 즉시 중단되지 않는다. 실패 시 수치를 반환하지 않는다. 호출자는 현재 캡처를 for_input에 전달해야 한다. digest가 다르면 단면 ID와 결과 모두 조회할 수 없다.

## 재현과 결과

Linux x86_64 · Rust 1.75.0 · [저장 시험](../../apps/boardsi-native-file/tests/g002/g003.rs). 합성 .bsi 재개방 후 바이트 보존을 확인하고 파일을 삭제한 뒤 해석한다. PR과 병합 후 main의 SHA 및 플랫폼 실행 기록은 PR에서 구분한다.

```sh
cargo test --locked -p boardsi-native-file --test f056_electrical_connectivity g003 -- --nocapture
cargo test --locked --release --manifest-path prototypes/m2-lossless-fem/Cargo.toml
```

n=128에서 각 셀은 FEM / 독립 FVM 순이다. [PH-05 기준](m2-g2-ph05-independent-reference.md)과 [PH-06 기준](m2-g2-ph06-independent-reference.md)의 Python 검증을 경계 폭 변화까지 다시 실행했다. 각각 81개와 201개 판정을 통과했다. 후자에는 기존 PH-06B 회귀도 포함되며 Native에서 B를 허용하지 않는다.

| 아래 / 위 간격 (µm) | C′ (pF/m) | C₀′ (pF/m) | Z₀ (Ω) | L′ 외부 (nH/m, FEM) |
| --- | --- | --- | --- | --- |
| 375 / 375 | 112.21857 / 111.76446 | 33.00546 / 32.87190 | 54.80927 / 55.03197 | 337.11089 |
| 275 / 475 | 117.35365 / 116.86230 | 34.51578 / 34.37127 | 52.41096 / 52.63133 | 322.35982 |

두 경우 모두 C′, C₀′, Z₀의 개별 상대 오차는 0.421% 미만이다. n=64에서 128로 세분한 C′와 C₀′의 변화는 각각 FEM 0.32% 미만, FVM 0.33% 미만이다. 상대 잔차 한도는 10⁻⁸, 전하 불균형 및 전하·에너지 차이 한도는 10⁻⁶이다. 유효 비유전율 3.4와 지연 6.150618 ns/m는 균질 해석식과 0.1% 이내에서 일치했다. 길이 1 mm의 지연은 6.150618 ps다. 외부 인덕턴스는 진공 정전용량에서 유도했다.
