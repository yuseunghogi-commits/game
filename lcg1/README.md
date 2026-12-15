# LCG-1 — 액체로 무게중심을 옮겨 조종하는 고정익 무인기

LCG-1(가칭)은 기체 안의 셀 사이로 액체를 옮겨 무게중심(CG)을 이동시켜 조종하는 소형 전동 무꼬리 날개(flying wing) 무인기입니다.
엘레본은 비상용으로 남겨 두고, 비행 중 물을 살포할 수 있습니다. 번지(고무줄)로 발사하고 동체로 착륙합니다.

**현재 상태: Phase 2b(착륙장치 없는 재사이징)와 Phase 3(비행 컨트롤러 스크립트) 완료, Gate 3 승인 대기.**
먼저 [`docs/gate3_보고서.md`](docs/gate3_보고서.md)를 읽어 주세요.

> 이 폴더의 모든 수치는 추정값에 근거한 모델 계산 결과입니다. 실측값이 아닙니다.
> 비행 컨트롤러 스크립트는 PC에서만 시험했습니다. 실제 보드나 SITL(펌웨어 시뮬레이터)에서 실행한 적이 없습니다.

## 폴더 구조

```
config/lcg1.yaml         모든 치수·질량·한계의 단일 출처 (시뮬레이션·Lua·CAD·문서가 모두 이 파일을 읽음)
config/variants/         구성 변형 (기준안 위에 덮어쓰는 작은 파일)
                           np_measured.yaml 중립점을 측정한 뒤 피치 엔드스톱을 넓힌 상태 (도구가 생성, 손으로 고치지 않음)
                           r80.yaml         비교안: 롤 루프 80 mL (도구가 생성, 손으로 고치지 않음)
                           wo_baseline.yaml 작업지시서 §3 구성 (Gate 1 기록)
sim/                     파이썬 시뮬레이션 패키지
  scenarios/               시나리오 S0–S19
  tests/                   시험 (pytest)
fc/                      비행 컨트롤러(ArduPlane) 쪽 파일
  lcg1.lua                 Lua 스크립트 (기본값 블록은 도구가 생성)
  lcg1_<보드>.param        펌웨어 파라미터 파일, 보드마다 하나 (도구가 생성)
  lcg1_params.md           파라미터 설명, 보드 요구 사양표, 올리는 순서 (도구가 생성)
  API_NOTES.md             고정한 펌웨어 버전, 확인한 API와 출처, 확인하지 못한 항목
  boards/                  보드 프로파일 (후보 보드마다 하나)
  tests/                   PC 시험 (모의 ArduPilot 위에서 실제 Lua 스크립트를 실행)
tools/                   보조 스크립트 (CALC 값 갱신, 게인 탐색, 파라미터 생성, 보고서 생성, 로그 비교)
results/                 시나리오와 시험이 만든 CSV·그림·요약 (results/summary.md)
docs/                    한국어 문서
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

- AeroSandbox(와류격자법 공력 해석)가 설치되지 않는 환경에서는 `requirements.txt`에서 그 줄을 지워도 됩니다.
  그러면 내장 와류격자법(`sim/vlm_builtin.py`)으로 자동 전환됩니다.
- `lupa`는 PC에서 Lua 스크립트를 실행하는 해석기입니다. 없으면 `fc/tests`의 시험은 건너뜁니다.

## 구성 변형

| 이름 | 내용 | 쓰는 곳 |
|---|---|---|
| (지정 안 함) `baseline` | 채택안 R60. 피치 엔드스톱은 초기 설정(행정의 일부만 허용) | 첫 비행 상태 |
| `np_measured` | 같은 기체에서 중립점을 측정한 뒤 엔드스톱을 끝까지 넓힌 상태 | 요구조건 표의 '넓힌 뒤' 열 |
| `r80` | 롤 루프 80 mL 비교안 | 질량 예산 비교 (`s0`) |
| `wo_baseline` | 작업지시서 §3 구성 | Gate 1 기록 (`s0`, `s1`, `s13`) |

## 시뮬레이션 실행

```bash
python -m sim.run list
```

```bash
python -m sim.run s2
```

```bash
python -m sim.run s2 --variant np_measured
```

결과는 `results/<시나리오>/` (변형은 `results/<시나리오>__<변형>/`)에 CSV·PNG·요약 문서로 저장되고, 한 줄 요약이 `results/summary.md`에 쌓입니다.
명령은 마지막 줄에 `PASS` 또는 `see report`(요구조건이나 설계 규칙을 만족하지 못함 — 결과 폴더의 요약 문서를 볼 것)를 출력합니다.

| 시나리오 | 내용 | 판정하는 요구조건 |
|---|---|---|
| `s0` | 작업지시서 §3 수치 재계산, 질량 예산, 번지 발사·동체 착륙 부품 배치와 간격 점검 | R-08, D-09 |
| `s1` | 피스톤 위치·살포 잔량에 따른 트림 맵 | R-05 |
| `s2` | 25° 뱅크 스텝, 액체 조종과 엘레본 비교 | R-01 |
| `s3` | 난류 속 360° 선회 | R-02, R-03 |
| `s4` | 8자 비행 | — |
| `s5` | 돌풍 억제 (난류, 단일 돌풍) | — |
| `s6` | 살포: 액체 모드 시연 패스, 저고도 ELEVON 패스, 착륙 전 비우기, 물방울 표류 | R-04 |
| `s7` | 선회 중 살포 | R-04 |
| `s8` | 피스톤 고착·폭주 | R-06 |
| `s9` | 셀 누수 | R-06 |
| `s10` | 루프 안의 공기 | R-06 |
| `s11` | 가드 작동과 복귀, 조종 신호 두절, 스크립트 정지, 펌프 고착 | R-06, R-07 |
| `s12` | 몬테카를로: 기준 속도 선정, 요구조건별 합격률, 고장 묶음 | (합격률) |
| `s13` | 트레이드 스터디 — Gate 1 기록. `--variant wo_baseline`으로 실행 | — |
| `s14` | 번지 발사(레일, 손)와 동체 착륙, 탱크 가득/빈 탱크 | 발사·착륙 설계 규칙 |
| `s15` | 윙팁 핀 높이 스윕 | — |
| `s16` | 엘레본 역요 부호 점검 (수계산, 양력선, 두 격자법) | — |
| `s17` | R-05를 설계로 보장: 피치 엔드스톱 설정, 배터리 트레이, 중립점 측정 정확도 | R-05 |
| `s18` | 포화 가드의 지속 시간: 오작동률과 누수 때 고도 손실, 바람·난류 한계 | — |
| `s19` | 25° 선회에 필요한 피치 엔드스톱 설정 | — |

걸리는 시간(4코어에서 잰 어림값): `s12` 11–15분, `s6` 약 7분, `s13`·`s14`·`s15`·`s10` 각 4–5분, `s17`·`s18`·`s19` 각 3분 안팎(`s17`은 20만 대 표본 때문에 더 걸릴 수 있음), 나머지는 각각 2분 이내입니다.
`python -m sim.run all`은 Gate 1 기록(`s13`)까지 기준안으로 실행하므로 쓰지 않는 것이 좋습니다. 아래 'Gate 3 결과 다시 만들기'의 순서를 따르세요.

## 비행 컨트롤러 스크립트 (`fc/`)

`fc/lcg1.lua`의 기본값 블록, 보드별 `.param` 파일, `fc/lcg1_params.md`는 YAML과 보드 프로파일(`fc/boards/*.yaml`)에서 만들어집니다. 손으로 고치지 않습니다.

```bash
python tools/gen_fc_params.py
```

```bash
python tools/gen_fc_params.py --check
```

두 번째 명령은 파일을 쓰지 않고, 디스크의 파일이 YAML과 어긋나면 종료 코드 1을 냅니다.

PC 시험은 두 가지입니다. 둘 다 실제 `lcg1.lua`를 Lua 5.3 해석기에서 실행합니다.

- 상태 기계·가드·출력·살포 시험: 모의 ArduPilot 바인딩(`fc/tests/mock_ardupilot.lua`) 위에서 실행합니다.
- Lua-in-the-loop: 같은 스크립트가 6자유도 시뮬레이션을 직접 조종합니다.

```bash
python -m pytest fc/tests
```

```bash
python fc/tests/lua_in_loop.py
```

```bash
python tools/fc_test_report.py
```

마지막 명령이 상태 기계 시험 보고서(`results/fc_tests/state_machine_tests.md`)를 만듭니다.

보드에 올리는 순서는 `fc/lcg1_params.md` 1절에 있습니다. 올리기 전에 `fc/API_NOTES.md`의 '확인하지 못한 항목'과 `docs/open_items.md`를 먼저 보세요.

실제 비행 로그를 시뮬레이션과 겹쳐 보려면(이 도구는 실제 로그로 실행해 본 적이 없습니다):

```bash
python tools/plot_log.py <비행 로그> --sim results/s02_bank_step/timeseries_liquid_full_nominal.csv
```

## 시험

```bash
python -m pytest
```

전체 시험은 4코어 기준 약 8분 걸립니다. 시험은 결과를 임시 폴더에 쓰므로 `results/`를 건드리지 않습니다.
`xfailed`로 표시되는 항목은 아직 만들지 않은 뒤 Phase에 연결된 요구조건(R-09, Phase 4 CAD)입니다 (`docs/verification_matrix.md`).
문서 시험(`sim/tests/test_docs.py`)은 Gate 3 보고서와 검증 매트릭스가 `results/`의 저장된 결과와 일치하는지 확인합니다.
시나리오를 다시 실행했다면 보고서도 다시 만들어야 이 시험이 통과합니다.

S2 회귀 시험의 기준값(`sim/tests/regression/s02_bank_step.json`)을 의도적으로 바꿀 때는 다음처럼 갱신합니다.

```bash
LCG1_UPDATE_REGRESSION=1 python -m pytest sim/tests/test_scenarios.py
```

## 설계 값을 바꾸고 싶을 때

1. `config/lcg1.yaml`만 고칩니다. 코드 안에는 설계 숫자를 복사해 두지 않았습니다.
2. `CALC`로 표시된 값(롤 배관 내경과 서보 등급, 살포 탱크 용량, 배터리 위치, 살포 백 위치, 번지 고리 위치, 추력선 높이, 윙팁 핀 분할, 꼬리 범퍼 깊이, 트림 C_Lmax, 트림 점검 허용오차 등)을 다시 계산합니다.
   첫 번째 명령은 바뀔 값을 보여 주기만 하고, 두 번째 명령이 YAML과 `config/variants/`의 생성 파일을 고칩니다.

```bash
python tools/build_config.py
```

```bash
python tools/build_config.py --apply
```

3. 시나리오를 다시 실행하고, `fc/` 파일과 보고서를 다시 만든 뒤 시험을 실행합니다(아래 절).

액체 모드 기준 속도(`flight.v_ref`)는 `s12`가 고릅니다. `s12`를 실행한 뒤 `python tools/build_config.py --apply`를 실행하면 고른 값이 YAML에 들어가고,
값이 바뀌었다면 모든 시나리오를 다시 실행해야 합니다.

제어 게인을 다시 찾으려면 `python tools/tune_gains.py --help`를 보세요. 찾은 게인은 자동으로 적용되지 않으며, YAML의 `control.*`에 직접 옮겨 적습니다.
Lua 스크립트의 게인은 따로 적지 않습니다. `tools/gen_fc_params.py`가 같은 YAML 값에서 만듭니다.

## Gate 3 결과 다시 만들기

1. YAML의 계산값(CALC)이 최신인지 확인합니다. 바뀔 값이 없다고 나와야 합니다.

```bash
python tools/build_config.py
```

2. 기준안(초기 엔드스톱)의 시나리오를 실행합니다. `s3`, `s4`, `s7`, `s10`, `s11`, `s12`는 `see report`를 출력하는 것이 정상입니다.
   초기 엔드스톱에서는 피치 행정이 모자라 난류 속 25° 선회가 요구조건을 만족하지 못하기 때문입니다(보고서 3장과 8.4절).

```bash
for s in s0 s1 s2 s3 s4 s5 s6 s7 s8 s9 s10 s11 s12 s14 s15 s16 s17 s18 s19; do python -m sim.run $s; done
```

3. 엔드스톱을 넓힌 상태의 시나리오를 실행합니다.

```bash
for s in s0 s1 s2 s3 s4 s5 s6 s7 s8 s9 s10 s11 s12 s18; do python -m sim.run $s --variant np_measured; done
```

4. 비교안 R80의 질량 예산을 실행합니다. 질량 상한(R-08)은 만족하므로 `PASS`를 출력하지만, 요약 문서에는 75 g 여유 규칙을 만족하지 못한다고 나옵니다(채택하지 않은 이유).

```bash
python -m sim.run s0 --variant r80
```

5. Gate 1 기록을 실행합니다. 작업지시서 구성은 질량 상한을 넘으므로 `s0`이 `see report`를 출력하는 것이 정상입니다.

```bash
for s in s0 s1 s13; do python -m sim.run $s --variant wo_baseline; done
```

6. `fc/`의 생성 파일을 다시 만들고, Lua 스크립트 비행 결과와 상태 기계 시험 보고서를 만듭니다.

```bash
python tools/gen_fc_params.py
```

```bash
python fc/tests/lua_in_loop.py
```

```bash
python tools/fc_test_report.py
```

7. 보고서와 검증 매트릭스를 결과 파일에서 다시 만들고, 전체 시험을 실행합니다.

```bash
python tools/make_gate3_report.py
```

```bash
python -m pytest
```

난수 시드가 YAML에 고정되어 있어 같은 환경에서는 같은 결과가 나옵니다.

## CAD

`cad/`는 Phase 4에서 작성합니다. Phase 4가 받는 요구사항 목록은 Gate 3 보고서 21장에 있습니다.

## 문서

- [`docs/gate3_보고서.md`](docs/gate3_보고서.md) — Phase 2b와 Phase 3 결과: 요구조건 표, 질량 예산, 번지 발사와 동체 착륙, 포화 가드, 엔드스톱 설정, 살포, 상태 기계 시험 보고서, 확인하지 못한 API 항목, 작업지시서와 달라진 점, 실물 측정 목록, 결정이 필요한 사항
- [`docs/verification_matrix.md`](docs/verification_matrix.md) — 요구조건별 검증 시나리오·시험과 현재 판정
- [`docs/open_items.md`](docs/open_items.md) — 확인하지 못한 자료, 추정값, 미결 사항, 질문
- [`fc/API_NOTES.md`](fc/API_NOTES.md), [`fc/lcg1_params.md`](fc/lcg1_params.md) — 펌웨어 API 확인 기록, 파라미터와 보드 설정 (영문)
- [`docs/gate2_보고서.md`](docs/gate2_보고서.md), [`docs/gate1_보고서.md`](docs/gate1_보고서.md) — 이전 gate의 기록 (동결. 이후 바뀐 내용은 Gate 3 보고서에 있음)
- 설계서, 부품표, 배선도, 무게예산, 시험계획, 체크리스트, 운용제한은 Phase 5에서 작성합니다.
