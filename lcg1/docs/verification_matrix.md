# LCG-1 검증 매트릭스 (verification matrix)

> `tools/make_gate3_report.py`가 자동으로 만듭니다 (Gate 3 시점). 수치는 모델 계산 결과이며 실측값이 아닙니다.
> 두 판정 열: 초기 엔드스톱(35 %, `baseline`)과 중립점 측정 뒤(100 %, `np_measured`).

| 요구조건 | 내용 | 판정 시나리오 | S12 합격률 (초기 / 넓힌 뒤) | 관련 테스트 | 판정: 초기 (35 %) | 판정: 넓힌 뒤 (100 %) |
|---|---|---|---|---|---|---|
| R-01 | 액체만으로 25° 뱅크 포착 | `s02_bank_step` | 100.0 % / 100.0 % | `test_s2_bank_step_regression`, `test_bank_step_batch_meets_r01_on_nominal_airframes`, `test_lua_script_meets_r01_in_the_simulation` | 합격 | 합격 |
| R-02 | 난류 속 25° 선회 360° 유지 | `s03_turn` | 79.8 % / 99.8 % | `test_requirement_has_a_scenario_asserting_it`, `test_fc_lua_in_loop.py` | **불합격** | 합격 |
| R-03 | 선회 중 속도·고도 유지 | `s03_turn` | 79.5 % / 99.8 % | `test_requirement_has_a_scenario_asserting_it`, `test_pitch_piston_command_never_passes_the_end_stop` | **불합격** | 합격 |
| R-04 | 살포 중 고도 유지 (직선·선회) | `s06_spray_pass`, `s07_spray_turn` | 90.8 % / 100.0 % | `test_mass_changes_only_by_the_sprayed_volume`, `test_control.py` 살포 시험, `test_fc_spray.py` | **불합격** | 합격 |
| R-05 | 정적여유 범위와 횡방향 CG | `s01_trim_map`, `s17_r05_end_stops` | 100.0 % / 100.0 % | `test_s1_static_margin_window`, `test_r05_enumerates_all_corners`, `test_end_stop_settings_follow_the_tolerances`, `test_s17_end_stops_battery_tray_and_np_measurement` | 합격 | 합격 |
| R-06 | 단일 고장 후 엘레본으로 회복 | `s08_piston_jam`, `s09_cell_leak`, `s10_air_bubble`, `s11_guard_recovery` | 100.0 % / 100.0 % | `test_control.py` 가드 시험, `test_hydraulics.py` 누수·공기, `test_fc_guards.py` | **불합격** | 합격 |
| R-07 | 가드 조건 후 0.3 s 안에 복귀 | `s11_guard_recovery` | 100.0 % / 100.0 % | `test_override_expires_after_a_guard_trip`, `test_elevons_revert_within_r07_time` | **불합격** | 합격 |
| R-08 | 질량 상한과 D-09 권한비 | `s00_sizing` | 100.0 % / 100.0 % | `test_s0_baseline_meets_the_cap_with_launch_hardware_and_margin`, `test_full_tank_mass_against_the_cap` | 합격 | 합격 |
| R-09 | 60°까지 누수 없음 (CAD) | `cad_drip_check` | — | (Phase 4) | 미검증 (Phase 4 CAD) | 미검증 (Phase 4 CAD) |

## [FIXED] 안전 결정

| 결정 | 내용 | 확인 방법 | 결과 |
|---|---|---|---|
| D-02 | 탱크 가득 이륙 질량 ≤ 1950 g | S0, `test_fixed_safety_limits_are_not_changed_by_any_variant` | 1870 g → 합격 |
| D-04 | 피치 권한을 기계적 엔드스톱으로 제한, 정적여유가 범위를 벗어나지 않음 | S1, S17 (최악 모서리 + 몬테카를로) | 엔드스톱 35 %: 최악 모서리 5.10–11.90 % → 합격 |
| D-08 | 엘레본 오버라이드는 매 주기 갱신, 스스로 만료 | S11, `test_override_*`, `test_fc_guards.py` | 만료 0.10 s, 인계 최대 0.08 s → 합격 (펌웨어 적분기 전제는 미검증) |
| D-09 | 엘레본 롤 권한 ≥ 3 × 최대 액체 롤 모멘트 (1.2·V_stall) | S0 | 9.7배 → 합격 |

## 비행 컨트롤러 스크립트 시험 (Phase 3)

| 시험 묶음 | 다루는 것 | 시험 수 | 통과 |
|---|---|---|---|
| `fc/tests/test_fc_state_machine.py` | 상태 기계: 상태, 스위치, 진입 조건 (§6.3) | 45 | 45 |
| `fc/tests/test_fc_guards.py` | 가드, 래치, 재무장, 인계, 스크립트 오류, D-08 만료 (§6.3) | 59 | 59 |
| `fc/tests/test_fc_trim_and_hold.py` | LIQUID_FULL 트림 점검, 펌웨어 적분기 고정 (Gate 1 결정 6, 14장) | 20 | 20 |
| `fc/tests/test_fc_outputs.py` | 피스톤·펌프·엘레본·스로틀 출력, 제어 법칙 부호, 감시 (§6.4) | 25 | 25 |
| `fc/tests/test_fc_spray.py` | 살포 모드, 구역·표류 점검, 잔량, 착륙 전 배출 (§6.5, Gate 2 항목 7–8) | 32 | 32 |
| `fc/tests/test_fc_params.py` | 생성된 파라미터 파일, 펌웨어 이름 대조, 보드 프로파일, 스크립트 로드 (§6.2, §6.7) | 19 | 19 |
| `fc/tests/test_fc_lua_in_loop.py` | Lua 스크립트로 6자유도 시뮬레이션 비행, 로그 비교 도구 (§5.5, §6.8) | 6 | 6 |
| **합계** | PC 시험 (실기·SITL 미실행) | 206 | 206 |

## 시나리오 목록

| 시나리오 (구성) | 요약 (영문 원자료, `results/summary.md`) |
|---|---|
| `s00_sizing` (baseline) | take-off mass 1870 g with the full 115 mL tank vs cap 1950 g (margin +80 g) -> R-08 mass PASS; 75 g margin rule met; D-09 ratio 9.7 -> PASS; stall 11.6 m/s (full tank, trimmed C_Lmax 0.89); T/W 0.68. |
| `s00_sizing` (np_measured) | take-off mass 1870 g with the full 115 mL tank vs cap 1950 g (margin +80 g) -> R-08 mass PASS; 75 g margin rule met; D-09 ratio 9.7 -> PASS; stall 11.6 m/s (full tank, trimmed C_Lmax 0.89); T/W 0.68. |
| `s00_sizing` (r80) | take-off mass 1924 g with the full 100 mL tank vs cap 1950 g (margin +26 g) -> R-08 mass PASS; 75 g margin rule NOT met; D-09 ratio 7.5 -> PASS; stall 11.7 m/s (full tank, trimmed C_Lmax 0.89); T/W 0.68. |
| `s00_sizing` (wo_baseline) | take-off mass 2029 g with the full 200 mL tank vs cap 1950 g (margin -79 g) -> R-08 mass FAIL; D-09 ratio 6.3 -> PASS; stall 12.0 m/s (full tank, trimmed C_Lmax 0.89); T/W 0.68. |
| `s01_trim_map` (baseline) | elevon trim -4.1 deg for 17.5 m/s; LIQUID_FULL trim speed 16.7-18.3 m/s between the pitch end stops (35 % of the stroke; guard 14.4); static margin 7.7-9.3 % over 18 corners -> R-05 PASS; passes with bag error up to 20.0 mm. |
| `s01_trim_map` (np_measured) | elevon trim -4.1 deg for 17.5 m/s; LIQUID_FULL trim speed 15.0-19.7 m/s between the pitch end stops (100 % of the stroke; guard 14.4); static margin 6.1-10.9 % over 18 corners -> R-05 PASS; passes with bag error up to 20.0 mm. |
| `s01_trim_map` (wo_baseline) | elevon trim -4.9 deg for 17.0 m/s; LIQUID_FULL trim speed 16.1-17.8 m/s between the pitch end stops (35 % of the stroke; guard 15.0); static margin 8.0-10.0 % over 27 corners -> R-05 PASS; passes with bag error up to 20.0 mm. |
| `s02_bank_step` (baseline) | 25 deg bank step, 16.5-18.5 m/s: liquid worst-case overshoot 2.3 %, settle 2.20 s (limits 20 %, 6 s) -> R-01 PASS; elevon settle 1.20 s. |
| `s02_bank_step` (np_measured) | 25 deg bank step, 16.5-18.5 m/s: liquid worst-case overshoot 2.4 %, settle 2.20 s (limits 20 %, 6 s) -> R-01 PASS; elevon settle 1.20 s. |
| `s03_turn` (baseline) | 360 deg turn at 25 deg, sigma_w 0.5 m/s, 40 runs: bank error max 3.6 deg (3 s after capture), airspeed error max 1.68 m/s, altitude error max 8.4 m -> R-02 FAIL (77.5 %), R-03 FAIL (77.5 %); guard trips 9. |
| `s03_turn` (np_measured) | 360 deg turn at 25 deg, sigma_w 0.5 m/s, 40 runs: bank error max 3.5 deg (3 s after capture), airspeed error max 1.16 m/s, altitude error max 5.8 m -> R-02 PASS (100.0 %), R-03 PASS (100.0 %); guard trips 0. |
| `s04_figure_eight` (baseline) | figure-eight in LIQUID_FULL, 8 gust series: steady-turn bank error max 2.6 deg, airspeed error max 1.69 m/s, altitude error max 9.4 m, bank reversal 3.8 s (elevon 1.4 s), guard trips 6 -> FAIL. |
| `s04_figure_eight` (np_measured) | figure-eight in LIQUID_FULL, 8 gust series: steady-turn bank error max 2.8 deg, airspeed error max 0.96 m/s, altitude error max 4.8 m, bank reversal 3.8 s (elevon 1.4 s), guard trips 0 -> PASS. |
| `s05_gust` (baseline) | straight flight, sigma_w 0.5 / 1.0 m/s: bank r.m.s. liquid 0.75 / 2.05 deg vs elevon 0.22 / 0.44 deg; 3 m/s side gust: bank peak liquid 6.0 deg vs elevon 1.1 deg; liquid survives side gusts up to 8 m/s; guard trips in turbulence 0. |
| `s05_gust` (np_measured) | straight flight, sigma_w 0.5 / 1.0 m/s: bank r.m.s. liquid 0.75 / 2.06 deg vs elevon 0.22 / 0.44 deg; 3 m/s side gust: bank peak liquid 6.0 deg vs elevon 1.1 deg; liquid survives side gusts up to 8 m/s; guard trips in turbulence 0. |
| `s06_spray_pass` (baseline) | whole tank (115 mL, 415 m track, 0.28 mL/m) in LIQUID_FULL at 62 m: altitude deviation <= 3.45 m with the bag within +-10 mm, 0.63 m at +-20 mm -> R-04 (straight) PASS; drift from 62 m in 2 m/s: 175 m (200 um) to 32 m (1000 um); clear radius 300 m; dump before landing empties the tank in 21 s. |
| `s06_spray_pass` (np_measured) | whole tank (115 mL, 415 m track, 0.28 mL/m) in LIQUID_FULL at 62 m: altitude deviation <= 3.44 m with the bag within +-10 mm, 0.63 m at +-20 mm -> R-04 (straight) PASS; drift from 62 m in 2 m/s: 175 m (200 um) to 32 m (1000 um); clear radius 300 m; dump before landing empties the tank in 21 s. |
| `s07_spray_turn` (baseline) | whole tank sprayed in 25 deg turns (both directions, 41 cases within the bag tolerance): altitude deviation <= 7.94 m, bank error <= 2.65 deg, no guard trip -> R-04 (turn) FAIL; bag 20 mm off: 5.77 m. |
| `s07_spray_turn` (np_measured) | whole tank sprayed in 25 deg turns (both directions, 41 cases within the bag tolerance): altitude deviation <= 4.03 m, bank error <= 2.73 deg, no guard trip -> R-04 (turn) PASS; bag 20 mm off: 0.84 m. |
| `s08_piston_jam` (baseline) | 20 jam cases: with pot detected in <= 1.30 s (bank <= 29 deg); without pot bank up to 47 deg, altitude loss up to 5.6 m, recovery <= 4.1 s -> R-06 (jam) PASS. |
| `s08_piston_jam` (np_measured) | 20 jam cases: with pot detected in <= 1.30 s (bank <= 29 deg); without pot bank up to 47 deg, altitude loss up to 12.0 m, recovery <= 2.7 s -> R-06 (jam) PASS. |
| `s09_cell_leak` (baseline) | leak 5 mL/s: roll authority gone after 10-12 s; work-order guards only: altitude loss up to 22.8 m (R-06 FAIL); with the saturation guards (dwell 1.5 / 2 s): up to 4.3 m -> R-06 (leak) PASS. |
| `s09_cell_leak` (np_measured) | leak 5 mL/s: roll authority gone after 10-12 s; work-order guards only: altitude loss up to 23.7 m (R-06 PASS); with the saturation guards (dwell 1.5 / 2 s): up to 5.3 m -> R-06 (leak) PASS. |
| `s10_air_bubble` (baseline) | 5 mL air in a loop: bank step overshoot <= 1.9 %, settling <= 2.15 s (no air: 2.15 s); turns in turbulence R-02 63/84, R-03 63/84; no guard trips -> R-06 (air) FAIL. |
| `s10_air_bubble` (np_measured) | 5 mL air in a loop: bank step overshoot <= 2.3 %, settling <= 2.15 s (no air: 2.15 s); turns in turbulence R-02 84/84, R-03 84/84; no guard trips -> R-06 (air) PASS. |
| `s11_guard_recovery` (baseline) | 9 guard / crash cases: hand-back 0.08 s max (limit 0.3 s), pistons re-centred in <= 0.38 s -> R-07 FAIL; bank guard near the floor: 0.5 m lost; 4 of 10 guard cases not reached (a guard had already put the aircraft back on its elevons before the event: agl); 1 guard case(s) did not reach the guard limit; RC loss / script crash / pump stuck on -> R-06 PASS. |
| `s11_guard_recovery` (np_measured) | 14 guard / crash cases: hand-back 0.08 s max (limit 0.3 s), pistons re-centred in <= 0.40 s -> R-07 PASS; bank guard near the floor: 0.5 m lost; RC loss / script crash / pump stuck on -> R-06 PASS. |
| `s12_monte_carlo` (baseline) | 500 airframes at v_ref 17.5 m/s: R-01 100.0 %, R-02 79.8 %, R-03 79.5 %, R-04 90.8 %, R-05 100.0 %, R-06 100.0 %, R-07 100.0 %, R-08 100.0 %; LIQUID_FULL refused in 22.8 %; with the bag 20 mm off: R-02 80.2 %, R-03 79.9 %, R-04 90.1 %, R-05 99.8 %. |
| `s12_monte_carlo` (np_measured) | 500 airframes at v_ref 17.5 m/s: R-01 100.0 %, R-02 99.8 %, R-03 99.8 %, R-04 100.0 %, R-05 100.0 %, R-06 100.0 %, R-07 100.0 %, R-08 100.0 %; LIQUID_FULL refused in 0.0 %; with the bag 20 mm off: R-02 99.8 %, R-03 99.8 %, R-04 100.0 %, R-05 99.6 %. |
| `s13_trade_study` (wo_baseline) | Gate-1 record: 1002 rows, 146 feasible under the cap with a full 200 mL tank and 55 g risk margin; recommended span 1.2 m, V_c 60 mL, arm 70 %, line 8 mm, travel 1.0 s -> 1875 g, stall 11.6 m/s, roll rate 18 deg/s. Work-order baseline: 2038 g (over the cap by 88 g). |
| `s14_launch_landing` (baseline) | bungee 80 N x 10 m: release at 1.68 x stall (full tank, rule >= 1.2), tension margin 1.33 (rule >= 1.25), hook load 80 N; guide-rail (ramp) release not marginal as modelled, hand-held release MARGINAL; belly landing on dry grass: touchdown 14.1 m/s, slide 17 m (wet 31 m). |
| `s15_fin_sizing` (baseline) | fin height sweep 0-280 mm: without fins C_n_beta -0.016, side-gust bank peak 152 deg; chosen 170 mm -> C_n_beta 0.053/rad, side-gust bank peak 10.5 deg, piston saturation at 2x turbulence 9.2 %. |
| `s16_adverse_yaw` (baseline) | C_n/C_l of differential elevon at CL 0.39, stability axes: lifting line -0.052, built-in lattice -0.036, AeroSandbox -0.035 (adverse; proverse at low CL because of the washout); unswept check: built-in within 0.018 of lifting line, AeroSandbox off by 0.073; body-axis model value +0.0193/rad; LIQUID_FULL bank step unaffected by the sign (settle spread 0.00 s). |
| `s17_r05_end_stops` (baseline) | pitch end stops: 35 % of the stroke as built (R-05 100 % of 2000 airframes), 100 % once the CG-to-NP distance is known within 2 mm; battery tray +-30 mm = +-3.5 mm of CG; NP measurement reaches the widened stops in 1 of 9 error/repeat combinations; trim-check tolerance 0.35 deg (set by the measurement error). |
| `s18_guard_dwell` (baseline) | saturation-guard dwell selected: roll 1.5 s, pitch none (no candidate meets the rule) (YAML 1.5 / 2 s); leak altitude loss with them 4.3 m (roll), 3.9 m (pitch); turbulence limit for liquid mode: no level meets the rule with these end stops. |
| `s18_guard_dwell` (np_measured) | saturation-guard dwell selected: roll 1.5 s, pitch 2.0 s (YAML 1.5 / 2 s); leak altitude loss with them 5.3 m (roll), 4.9 m (pitch); turbulence limit for liquid mode sigma_w 1.0 m/s. |
| `s19_turn_vs_stops` (baseline) | 25 deg turn in turbulence against the pitch end-stop setting: R-02/R-03 met from 50 % of the stroke; at the initial setting (35 %) 77.5 % / 77.5 % of the runs pass, 9 guard trips. |
