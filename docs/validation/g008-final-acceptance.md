# [G_008] BoardSI — Final Acceptance & G Stage Closure

**2026-12-28 KST · PASS (scoped) · G 단계 종료** · [단일 체크리스트](../development-checklist.md#stage-g) · [인수 기준](g001-solver-baseline.md)

저장한 Native .bsi에서 단일 종단 직선 2포트의 단면을 추출하고 Rust FEM으로 계산한 뒤 Worker를 통해 Qt에 표시하는 경로를 인수한다. 대상은 균질 내층 2종과 공기에 노출된 외층 1종의 합성 쿠폰이다. 2D 무손실 준 TEM, 직사각형 PEC를 가정한다. 실제 PCB의 Physical SI는 **NOT_RUN**이다. PH-08 Gate Q **FAIL**과 U/T 판정은 유지한다.

## 검증 범위

[기준 main f0749f5](https://github.com/july-rust/BoardSI/commit/f0749f56d177fdca3e2a101921a07ec63ce43003)의 push 워크플로 13개가 모두 성공했다. [G_007 최종 기록](https://github.com/july-rust/BoardSI/pull/764)에는 취소 후 재실행 이력이 있다. G_008에서 아래 로그의 수치를 다시 대조했다. 계산 코드와 시험 입력은 변경하지 않았다.

- [G_002](g002-cross-section.md)의 준비 상태·기준면·형상 검사를 거친다. [G_003](g003-stripline.md)과 [G_004](g004-microstrip.md)의 지원 치수만 사용한다. 길이 1 mm, 폭 300 µm, 동박 50 µm, Dk 3.4, 반폭 1.2 mm, 높이 0.8 mm이다.
- [G_005](g005-accuracy.md)의 독립 FVM과 비교했다. 두 격자(n=64, 128)의 잔차·전하와 에너지 일치·격자 변화 검사도 통과했다. FVM과 비교한 C′, C₀′, Z₀, τ′ 중 최대 상대 오차는 외층 C′의 0.928001% 이내였다.
- [G_006](g006-worker.md)은 같은 저장 파일의 Native 직접 계산과 Worker의 7개 값을 비교하고 실패 시 출력 차단을 검사한다. [G_007](g007-analysis.md)은 [공통 생성기](../../apps/boardsi-native-file/src/g007_fixture.rs)로 별도 저장한 각 파일에서 캡처와 Worker 응답, Qt 표시 및 원본 SHA-256 보존을 확인한다. 두 시험 간 파일 바이트 동일성을 가정하지 않는다. 잘못된 구조, 선택 변경, 취소 시 이전 수치가 남지 않았다.

## 플랫폼별 결과

세 대상의 결과가 아래 표시 정밀도에서 같았다. Linux offscreen은 보조 증거다. 수치 로그는 Rust 1.75.0 debug와 release, Qt 로그는 실제 버튼 시험을 포함한다.

| 대상 | Native 및 Worker | Qt | 표시 대조 | 최대 절대 오차(끝자리 단위) |
| --- | --- | --- | ---: | ---: |
| Windows x64 | [수치](https://github.com/july-rust/BoardSI/actions/runs/52103157145/job/161124291970) | [화면](https://github.com/july-rust/BoardSI/actions/runs/52103157117/job/161108657431) | 28/28 | 0.4735 |
| Windows ARM64 | [수치](https://github.com/july-rust/BoardSI/actions/runs/52103157145/job/161124255046) | [화면](https://github.com/july-rust/BoardSI/actions/runs/52103157117/job/161108657453) | 28/28 | 0.4735 |
| macOS ARM64 | [수치](https://github.com/july-rust/BoardSI/actions/runs/52103157145/job/161124253058) | [화면](https://github.com/july-rust/BoardSI/actions/runs/52103157117/job/161136870580) | 28/28 | 0.4735 |

| 입력과 절연 간격 | FVM Z₀ (Ω) | Qt Z₀ (Ω) | Z₀ 상대 오차 / 한도 | 지연 (ps) | τ′ (ns/m) | εeff | C′ (pF/m) | C₀′ (pF/m) | 외부 L′ (nH/m) |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| PH-05 375/375 µm | 55.0319654 | 54.8092710734 | 0.40466% / 2% | 6.15061801008 | 6.15061801008 | 3.4 | 112.218569772 | 33.0054616975 | 337.110889783 |
| PH-06A 275/475 µm | 52.6313258 | 52.4109637945 | 0.41869% / 2% | 6.15061801008 | 6.15061801008 | 3.4 | 117.353652075 | 34.5157800222 | 322.35981784 |
| PH-07A 상면·하면 각각 200 µm | 61.920282471 | 61.5084851778 | 0.66504% / 3% | 5.357659352 | 5.357659352 | 2.57983303698 | 87.1043944021 | 33.7635781671 | 329.54151084 |

재현 시 G005의 ref와 err를 확인하고 G006의 native와 SI를 모델·항목별로 대조한다. 최대 상대 차이는 2.23 × 10⁻¹⁶ 미만이다(한도 10⁻¹²). 각 값을 표의 단위로 환산한 x와 G007 PASS의 표시값 y에 대해 |x − y| / 10^(floor(log10 |y|) − 11) ≤ 0.5를 적용한다. 유효숫자 12자리에서 생략된 끝의 0도 포함한다. PH-07A 양 방향의 기대값은 같다.

차동·결합선, 임의 PCB 형상, 손실·분산, 주파수별 해석, S-parameter 및 실측 정확도는 인수 범위 밖이다. [G_008 PR](https://github.com/july-rust/BoardSI/pulls?q=is%3Apr+in%3Atitle+G_008)에 보호 병합과 main 확인 결과를 기록한다. 문서 변경으로 생략한 시험은 재실행 실적에 포함하지 않는다.
