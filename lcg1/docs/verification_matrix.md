# LCG-1 검증 매트릭스 (verification matrix)

> `tools/make_gate1_report.py`가 `config/lcg1.yaml`의 `requirements`와 `results/`에서 자동 생성합니다.
> 상태는 Phase 1(Gate 1) 시점입니다. 수치는 모델 계산값이며 실측값이 아닙니다.

각 요구조건을 어떤 시나리오(시뮬레이션) 또는 점검이 판정하는지, 그리고 현재 결과를 정리합니다. `sim/tests/test_scenarios.py`가 '모든 R-xx에 그것을 판정하는 시나리오가 있는가'를 자동으로 검사하며, 아직 만들지 않은 시나리오는 '예정(xfail)'으로 표시됩니다.

| ID | 요구조건 | 판정 시나리오 | 방법 | 상태 (Gate 1) |
|---|---|---|---|---|
| R-01 | 액체만으로 롤: 25° 뱅크 명령을 오버슈트 20 % 이하, 6 s 이내 정착 (16–18 m/s, 무풍) | `s02_bank_step` | 시뮬레이션 | 미검증 — Phase 2에서 구현 예정 |
| R-02 | 액체만으로 정상 선회: 약한 난류(Dryden, σ_w ≈ 0.5 m/s)에서 360° 동안 25° ± 5° 유지 | `s03_turn_360` | 시뮬레이션 | 미검증 — Phase 2에서 구현 예정 |
| R-03 | R-02 동안 피치 루프 + 스로틀로 속도 ± 1.5 m/s, 고도 ± 10 m 유지 | `s03_turn_360` | 시뮬레이션 | 미검증 — Phase 2에서 구현 예정 |
| R-04 | 직선 비행과 25° 선회 중 탱크 0 → 가득 살포: 고도 편차 10 m 이하, 가드 작동 없음 | `s06_spray_straight`, `s07_spray_turn` | 시뮬레이션 | 미검증 — Phase 2에서 구현 예정 |
| R-05 | 모든 피스톤 위치·살포 잔량 조합에서 정적여유 5–12 % MAC, 횡방향 CG 오프셋은 액추에이터 권한 이내 | `s01_trim_map` | 시뮬레이션 | 기준안 합격 (6.26–11.74 %), 권고안 합격 (6.00–11.01 %) |
| R-06 | 단일 고장(피스톤 고착, 셀 누수 5 mL/s, 공기 5 mL, 펌프 고착, 스크립트 정지, RC 두절)을 엘레본으로 회복, 고도 손실 정량화 | `s08_piston_jam`, `s09_cell_leak`, `s10_air_bubble`, `s11_guard_recovery` | 시뮬레이션 | 미검증 — Phase 2에서 구현 예정 |
| R-07 | 가드 조건 발생 후 0.3 s 이내 엘레본으로 자동 복귀, 피스톤은 최대 속도로 중립 복귀 | `s11_guard_recovery` | 시뮬레이션 | 미검증 — Phase 2에서 구현 예정 |
| R-08 | 질량 1 950 g 이하, D-09 권한비 충족 | `s00_sizing` | 시뮬레이션 | 질량: 기준안 **불합격** (2029 g), 권고안 합격 (1865 g). D-09: 기준안 6.3, 권고안 9.6 (≥ 3) → 합격 |
| R-09 | 60° 자세까지 어떤 물길도 FC·ESC·배터리 커넥터에 떨어지지 않음 (CAD 점검) | `cad_drip_check` | CAD 점검 | 미검증 — Phase 4에서 구현 예정 |

## [FIXED] 안전 결정의 검증

| ID | 내용 | 검증 위치 | 상태 (Gate 1) |
|---|---|---|---|
| D-02 | 탱크 가득 이륙 질량 ≤ 1950 g | `s00_sizing` (R-08), `s13_trade_study`의 제약조건 | 기준안 **불합격**, 권고안 합격 |
| D-04 | 피치 권한을 기계적 엔드스톱으로 제한 (정적여유가 안전 범위를 벗어나지 않음) | `s01_trim_map` (R-05, 살포 백 위치 오차 포함), Phase 4 CAD의 엔드스톱 치수 | 권고안: 백 오차 20 mm까지 합격 |
| D-08 | 액체 모드에서 엘레본 출력은 짧은 타임아웃 오버라이드로만 고정 | Phase 3 Lua 상태기계 시험, Phase 2 `s11_guard_recovery` | 미검증 — Phase 2/3 예정 |
| D-09 | 엘레본 롤 권한 ≥ 3 × 최대 액체 롤 모멘트 (1.2·V_stall) | `s00_sizing`, Phase 2 `s08_piston_jam` | 기준안 6.3, 권고안 9.6 → 합격 |

## 시험으로 확인하는 해석 관계 (작업지시서 §5.7)

| 관계 | 시험 |
|---|---|
| M = ρ·V_c·g·arm | `sim/tests/test_mass_model.py::test_roll_moment_equals_rho_vc_g_arm` |
| 정상 롤 각속도 = M / L_p | `sim/tests/test_roll_reduced.py::test_steady_roll_rate_is_moment_over_roll_damping` |
| 각 루프의 부피 보존 | `sim/tests/test_mass_model.py::test_volume_is_conserved_in_each_loop` |
| 질량은 살포한 부피만큼만 감소 | `sim/tests/test_mass_model.py::test_mass_decreases_only_by_sprayed_volume` |
| 모든 R-xx에 판정 시나리오가 있음 | `sim/tests/test_scenarios.py::test_requirement_has_a_scenario_asserting_it` |
| S2 회귀 시험 | Phase 2 예정 |
