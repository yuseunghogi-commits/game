# LCG-1 — 액체로 무게중심을 옮겨 조종하는 고정익 무인기

LCG-1(가칭)은 기체 안의 셀 사이로 액체를 옮겨 무게중심(CG)을 이동시켜 조종하는 소형 전동 무꼬리 날개(flying wing) 무인기입니다.
엘레본은 비상용으로 남겨 두고, 비행 중 물을 살포할 수 있습니다.

**현재 상태: Phase 1 (사이징 재검토) 완료, Gate 1 승인 대기.**
먼저 [`docs/gate1_보고서.md`](docs/gate1_보고서.md)를 읽어 주세요.

> 이 폴더의 모든 수치는 추정값에 근거한 모델 계산 결과입니다. 실측값이 아닙니다.

## 폴더 구조

```
config/lcg1.yaml         모든 치수·질량·한계의 단일 출처 (시뮬레이션·Lua·CAD·문서가 모두 이 파일을 읽음)
config/variants/         설계 변형안 (기준안 위에 덮어쓰는 작은 파일). gate1_recommended.yaml = Gate 1 권고안
sim/                     파이썬 시뮬레이션 패키지 (scenarios/ 시나리오, tests/ 시험)
tools/                   보조 스크립트 (문서 생성 등)
results/                 시나리오가 만든 CSV·그림·요약 (results/summary.md)
docs/                    한국어 문서
fc/                      ArduPlane Lua 스크립트 (Phase 3에서 작성)
cad/                     CadQuery CAD (Phase 4에서 작성)
```

이 저장소에는 다른 프로젝트가 함께 있어서 LCG-1은 `lcg1/` 폴더 안에 있습니다. 아래 명령은 모두 `lcg1/` 안에서 실행합니다.

## 설치

파이썬 3.11 이상이 필요합니다.

```bash
python -m venv .venv
```

```bash
source .venv/bin/activate
```

```bash
pip install -r requirements.txt
```

AeroSandbox(와류격자법 공력 해석)가 설치되지 않는 환경에서는 `requirements.txt`에서 그 줄을 지워도 됩니다.
그러면 내장 와류격자법(`sim/vlm_builtin.py`)으로 자동 전환됩니다.

## 시뮬레이션 실행

```bash
python -m sim.run list
```

```bash
python -m sim.run s0
```

```bash
python -m sim.run s1
```

```bash
python -m sim.run s13
```

| 시나리오 | 내용 | 결과 폴더 |
|---|---|---|
| `s0` | 작업지시서 §3 수치 재계산, 질량 예산, R-08·D-09 판정 | `results/s00_sizing/` |
| `s1` | 피스톤 위치·살포 잔량에 따른 트림 맵, R-05 판정 | `results/s01_trim_map/` |
| `s13` | 트레이드 스터디 (스팬, 이동 부피, 셀 위치, 이동 시간, Variant B) 와 권고안 | `results/s13_trade_study/` |

`s13`은 약 2분 걸립니다. S2–S12는 Phase 2에서 추가됩니다.

권고안으로 실행하려면 `--variant`를 붙입니다.

```bash
python -m sim.run s0 --variant gate1_recommended
```

```bash
python -m sim.run s1 --variant gate1_recommended
```

## 시험

```bash
python -m pytest
```

`xfailed`로 표시되는 항목은 아직 만들지 않은 뒤 Phase의 시나리오에 연결된 요구조건입니다 (`docs/verification_matrix.md`).

## 설계 값을 바꾸고 싶을 때

1. `config/lcg1.yaml`만 고칩니다. 코드 안에는 설계 숫자를 복사해 두지 않았습니다.
2. 질량이나 위치를 바꿨다면 `CALC`로 표시된 값(배터리 위치, 살포 백 위치, 트림 C_Lmax, 피스톤 면 간격)을 다시 계산합니다.

```bash
python tools/balance_writeback.py
```

```bash
python tools/balance_writeback.py --apply
```

3. 시나리오와 시험을 다시 실행합니다.

## Gate 1 문서 다시 만들기

```bash
python tools/adopt_recommended.py
```

```bash
python tools/make_gate1_report.py
```

첫 번째 명령은 S13이 고른 권고안을 `config/variants/gate1_recommended.yaml`로 복사하고,
두 번째 명령은 `docs/gate1_보고서.md`와 `docs/verification_matrix.md`를 결과 파일에서 다시 만듭니다.

## CAD 다시 만들기 / 스크립트 올리기

- CAD (`cad/`): Phase 4에서 작성합니다.
- 비행 컨트롤러 스크립트 (`fc/`): Phase 3에서 작성합니다.

## 문서

- [`docs/gate1_보고서.md`](docs/gate1_보고서.md) — Phase 1 결과와 권고안, 확인이 필요한 질문
- [`docs/verification_matrix.md`](docs/verification_matrix.md) — 요구조건별 검증 방법과 현재 상태
- [`docs/open_items.md`](docs/open_items.md) — 확인하지 못한 자료, 추정값, 미결 사항
- 설계서, 부품표, 배선도, 무게예산, 시험계획, 체크리스트, 운용제한은 Phase 5에서 작성합니다.
