# LCG-1 — 액체로 무게중심을 옮겨 조종하는 고정익 무인기

LCG-1(가칭)은 기체 안의 셀 사이로 액체를 옮겨 무게중심(CG)을 이동시켜 조종하는 소형 전동 무꼬리 날개(flying wing) 무인기입니다.
엘레본은 비상용으로 남겨 두고, 비행 중 물을 살포할 수 있습니다.

**현재 상태: Phase 2 (전체 시뮬레이션) 완료, Gate 2 승인 대기.**
먼저 [`docs/gate2_보고서.md`](docs/gate2_보고서.md)를 읽어 주세요.

> 이 폴더의 모든 수치는 추정값에 근거한 모델 계산 결과입니다. 실측값이 아닙니다.

## 폴더 구조

```
config/lcg1.yaml         모든 치수·질량·한계의 단일 출처 (시뮬레이션·Lua·CAD·문서가 모두 이 파일을 읽음)
config/variants/         구성 변형 (기준안 위에 덮어쓰는 작은 파일)
                           r80.yaml         비교안: 롤 루프 80 mL (도구가 생성, 손으로 고치지 않음)
                           wo_baseline.yaml 작업지시서 §3 구성 (Gate 1 기록)
sim/                     파이썬 시뮬레이션 패키지
  scenarios/               시나리오 S0–S16
  tests/                   시험 (pytest)
tools/                   보조 스크립트 (CALC 값 갱신, 게인 탐색, 보고서 생성)
results/                 시나리오가 만든 CSV·그림·요약 (results/summary.md)
docs/                    한국어 문서
fc/                      ArduPlane Lua 스크립트 (Phase 3에서 작성)
cad/                     CadQuery CAD (Phase 4에서 작성)
```

`lcg1/` 폴더는 그 자체로 완결되어 있습니다. 바깥 저장소의 다른 파일을 쓰지 않으므로 폴더째 다른 저장소로 옮길 수 있습니다.
아래 명령은 모두 `lcg1/` 안에서 실행합니다.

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
python -m sim.run s2
```

```bash
python -m sim.run s2 --variant r80
```

결과는 `results/<시나리오>/` (변형은 `results/<시나리오>__<변형>/`)에 CSV·PNG·요약 문서로 저장되고, 한 줄 요약이 `results/summary.md`에 쌓입니다.
명령은 마지막 줄에 `PASS` 또는 `see report`(요구조건이나 설계 규칙을 만족하지 못함 — 결과 폴더의 요약 문서를 볼 것)를 출력합니다.

| 시나리오 | 내용 | 판정하는 요구조건 |
|---|---|---|
| `s0` | 작업지시서 §3 수치 재계산, 질량 예산, 착륙장치 배치 점검 | R-08, D-09 |
| `s1` | 피스톤 위치·살포 잔량에 따른 트림 맵 | R-05 |
| `s2` | 25° 뱅크 스텝, 액체 조종과 엘레본 비교 | R-01 |
| `s3` | 난류 속 360° 선회 | R-02, R-03 |
| `s4` | 8자 비행 | — |
| `s5` | 돌풍 억제 (난류, 옆바람 돌풍) | — |
| `s6` | 직선 살포 패스, 저고도 ELEVON 패스, 물방울 표류 | R-04 |
| `s7` | 선회 중 살포 | R-04 |
| `s8` | 피스톤 고착·폭주 | R-06 |
| `s9` | 셀 누수 | R-06 |
| `s10` | 루프 안의 공기 | R-06 |
| `s11` | 가드 작동과 복귀, 조종 신호 두절, 스크립트 정지, 펌프 고착 | R-06, R-07 |
| `s12` | 몬테카를로: 기준 속도 선정, 요구조건별 합격률 | (합격률) |
| `s13` | 트레이드 스터디 — Gate 1 기록. `--variant wo_baseline`으로 실행 | — |
| `s14` | 이륙 활주·기수 들기·착륙 활주 (탱크 가득/빈 탱크) | 착륙장치 설계 규칙 |
| `s15` | 윙팁 핀 높이 스윕 | — |
| `s16` | 엘레본 역요 부호 점검 (수계산, 양력선, 두 격자법) | — |

걸리는 시간(4코어 기준 어림값): `s12`는 약 10분, `s13`은 약 2분, 나머지는 각각 3분 이내입니다.

## 시험

```bash
python -m pytest -q
```

전체 시험은 1–2분 걸립니다. 시험은 결과를 임시 폴더에 쓰므로 `results/`를 건드리지 않습니다.
`xfailed`로 표시되는 항목은 아직 만들지 않은 뒤 Phase에 연결된 요구조건(R-09, Phase 4 CAD)입니다 (`docs/verification_matrix.md`).

S2 회귀 시험의 기준값(`sim/tests/regression/s02_bank_step.json`)을 의도적으로 바꿀 때는 다음처럼 갱신합니다.

```bash
LCG1_UPDATE_REGRESSION=1 python -m pytest -q sim/tests/test_scenarios.py
```

## 설계 값을 바꾸고 싶을 때

1. `config/lcg1.yaml`만 고칩니다. 코드 안에는 설계 숫자를 복사해 두지 않았습니다.
2. `CALC`로 표시된 값(배터리 위치, 살포 백 위치, 살포 탱크 용량, 롤 배관 내경과 서보 등급, 주 바퀴 위치, 트림 C_Lmax, 트림 점검 허용오차 등)을 다시 계산합니다.
   첫 번째 명령은 바뀔 값을 보여 주기만 하고, 두 번째 명령이 YAML과 `config/variants/r80.yaml`을 고칩니다.

```bash
python tools/build_config.py
```

```bash
python tools/build_config.py --apply
```

3. 시나리오와 시험을 다시 실행합니다.

액체 모드 기준 속도(`flight.v_ref`)는 `s12`가 고릅니다. `s12`를 실행한 뒤 `python tools/build_config.py --apply`를 실행하면 고른 값이 YAML에 들어가고,
값이 바뀌었다면 모든 시나리오를 다시 실행해야 합니다.

제어 게인을 다시 찾으려면 `python tools/tune_gains.py --help`를 보세요. 찾은 게인은 자동으로 적용되지 않으며, YAML의 `control.*`에 직접 옮겨 적습니다.

## Gate 2 결과 다시 만들기

1. 기준안의 모든 시나리오를 실행합니다 (`s13`은 Gate 1 기록이라 따로 실행).

```bash
for s in s0 s1 s2 s3 s4 s5 s6 s7 s8 s9 s10 s11 s12 s14 s15 s16; do python -m sim.run $s; done
```

2. 비교안 R80의 시나리오를 실행합니다. R80은 50 g 질량 여유 규칙을 만족하지 못하므로 `s0`이 `see report`를 출력하는 것이 정상입니다.

```bash
for s in s0 s1 s2 s3 s5 s12; do python -m sim.run $s --variant r80; done
```

3. Gate 1 기록을 실행합니다. 작업지시서 구성은 질량 상한을 넘으므로 `s0`이 `see report`를 출력하는 것이 정상입니다.

```bash
for s in s0 s1 s13; do python -m sim.run $s --variant wo_baseline; done
```

4. 보고서와 검증 매트릭스를 결과 파일에서 다시 만듭니다.

```bash
python tools/make_gate2_report.py
```

난수 시드가 YAML에 고정되어 있어 같은 환경에서는 같은 결과가 나옵니다.

## CAD 다시 만들기 / 스크립트 올리기

- CAD (`cad/`): Phase 4에서 작성합니다.
- 비행 컨트롤러 스크립트 (`fc/`): Phase 3에서 작성합니다.

## 문서

- [`docs/gate2_보고서.md`](docs/gate2_보고서.md) — Phase 2 결과: 요구조건 합격/불합격 표, 몬테카를로 합격률, R60/R80 비교, 질량 예산, 작업지시서와 달라진 점, 실물 측정 목록, 결정이 필요한 사항
- [`docs/verification_matrix.md`](docs/verification_matrix.md) — 요구조건별 검증 시나리오·시험과 현재 판정
- [`docs/open_items.md`](docs/open_items.md) — 확인하지 못한 자료, 추정값, 미결 사항
- [`docs/gate1_보고서.md`](docs/gate1_보고서.md) — Phase 1 기록 (동결. 이후 바뀐 내용은 Gate 2 보고서에 있음)
- 설계서, 부품표, 배선도, 무게예산, 시험계획, 체크리스트, 운용제한은 Phase 5에서 작성합니다.
