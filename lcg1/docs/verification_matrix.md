# LCG-1 검증 매트릭스 (verification matrix)

> `tools/make_gate2_report.py`가 자동으로 만듭니다 (Gate 2 시점). 수치는 모델 계산 결과이며 실측값이 아닙니다.

| 요구조건 | 내용 | 판정 시나리오 | S12 합격률 | 관련 테스트 (`sim/tests/`) | Gate 2 판정 |
|---|---|---|---|---|---|
| R-01 | 액체만으로 25° 뱅크 포착 | `s02_bank_step` | 100.0 % | `test_s2_bank_step_regression`, `test_bank_step_batch_meets_r01_on_nominal_airframes` | 합격 |
| R-02 | 난류 속 25° 선회 360° 유지 | `s03_turn` | 100.0 % | `test_requirement_has_a_scenario_asserting_it` | 합격 |
| R-03 | 선회 중 속도·고도 유지 | `s03_turn` | 99.8 % | `test_requirement_has_a_scenario_asserting_it` | 합격 |
| R-04 | 살포 중 고도 유지 (직선·선회) | `s06_spray_pass`, `s07_spray_turn` | 100.0 % | `test_mass_changes_only_by_the_sprayed_volume`, `test_control.py` 살포 로직 | 합격 |
| R-05 | 정적여유 범위와 횡방향 CG | `s01_trim_map` | 74.0 % (제작 그대로) / 100.0 % (중립점 실측 후) | `test_s1_static_margin_window`, `test_r05_enumerates_all_corners`, `test_static_r05_*` | 합격 (공칭) |
| R-06 | 단일 고장 후 엘레본으로 회복 | `s08_piston_jam`, `s09_cell_leak`, `s10_air_bubble`, `s11_guard_recovery` | 100.0 % | `test_control.py` 가드 시험, `test_hydraulics.py` 누수·공기 | 합격 |
| R-07 | 가드 조건 후 0.3 s 안에 복귀 | `s11_guard_recovery` | 100.0 % | `test_override_expires_after_a_guard_trip`, `test_override_expires_by_itself_when_the_script_dies` | 합격 |
| R-08 | 질량 상한과 D-09 권한비 | `s00_sizing` | 100.0 % | `test_s0_baseline_meets_the_cap_with_gear_and_margin`, `test_full_tank_mass_against_the_cap` | 합격 |
| R-09 | 60°까지 누수 없음 (CAD) | `cad_drip_check` | — | (Phase 4) | 미검증 (Phase 4 CAD) |

## [FIXED] 안전 결정

| 결정 | 내용 | 확인 방법 | 결과 |
|---|---|---|---|
| D-02 | 탱크 가득 이륙 질량 ≤ 1950 g | S0, `test_fixed_safety_limits_are_not_changed_by_any_variant` | 1897 g → 합격 |
| D-04 | 피치 권한을 기계적 엔드스톱으로 제한, 정적여유가 범위를 벗어나지 않음 | S1 (모서리 전체), S12 R-05 | 공칭 합격; 제작 불확실성은 중립점 실측 절차로 관리 |
| D-08 | 엘레본 오버라이드는 매 주기 갱신, 스스로 만료 | S11, `test_override_*` | 만료 0.10 s, 인계 최대 0.08 s → 합격 |
| D-09 | 엘레본 롤 권한 ≥ 3 × 최대 액체 롤 모멘트 (1.2·V_stall) | S0 | 9.9배 → 합격 |

## 시나리오 목록

| 시나리오 (구성) | 요약 (영문 원자료, `results/summary.md`) |
|---|---|
| `s00_sizing` (baseline) | take-off mass 1897 g with the full 120 mL tank vs cap 1950 g (margin +53 g) -> R-08 mass PASS; 50 g margin rule met; D-09 ratio 9.9 -> PASS; stall 11.7 m/s (full tank, trimmed C_Lmax 0.88); T/W 0.68. |
| `s00_sizing` (r80) | take-off mass 1946 g with the full 100 mL tank vs cap 1950 g (margin +4 g) -> R-08 mass PASS; 50 g margin rule NOT met; D-09 ratio 7.6 -> PASS; stall 11.9 m/s (full tank, trimmed C_Lmax 0.88); T/W 0.68. |
| `s00_sizing` (wo_baseline) | take-off mass 2029 g with the full 200 mL tank vs cap 1950 g (margin -79 g) -> R-08 mass FAIL; D-09 ratio 6.3 -> PASS; stall 12.0 m/s (full tank, trimmed C_Lmax 0.89); T/W 0.68. |
| `s01_trim_map` (baseline) | elevon trim -5.3 deg for 17.5 m/s; LIQUID_FULL trim speed 15.1-19.6 m/s over pitch travel (guard 14.6); static margin 6.2-10.8 % over 18 corners -> R-05 PASS; passes with bag error up to 20.0 mm. |
| `s01_trim_map` (r80) | elevon trim -5.5 deg for 17.5 m/s; LIQUID_FULL trim speed 15.1-19.6 m/s over pitch travel (guard 14.8); static margin 6.2-10.8 % over 18 corners -> R-05 PASS; passes with bag error up to 20.0 mm. |
| `s01_trim_map` (wo_baseline) | elevon trim -4.9 deg for 17.0 m/s; LIQUID_FULL trim speed 14.4-19.3 m/s over pitch travel (guard 15.0); static margin 6.3-11.7 % over 27 corners -> R-05 PASS; passes with bag error up to 10.0 mm. |
| `s02_bank_step` (baseline) | 25 deg bank step, 16.5-18.5 m/s: liquid worst-case overshoot 2.3 %, settle 2.20 s (limits 20 %, 6 s) -> R-01 PASS; elevon settle 1.20 s. |
| `s02_bank_step` (r80) | 25 deg bank step, 16.5-18.5 m/s: liquid worst-case overshoot 2.3 %, settle 1.85 s (limits 20 %, 6 s) -> R-01 PASS; elevon settle 1.20 s. |
| `s03_turn` (baseline) | 360 deg turn at 25 deg, sigma_w 0.5 m/s, 40 runs: bank error max 3.3 deg (3 s after capture), airspeed error max 1.14 m/s, altitude error max 5.7 m -> R-02 PASS (100.0 %), R-03 PASS (100.0 %); guard trips 0. |
| `s03_turn` (r80) | 360 deg turn at 25 deg, sigma_w 0.5 m/s, 40 runs: bank error max 3.1 deg (3 s after capture), airspeed error max 1.18 m/s, altitude error max 5.7 m -> R-02 PASS (100.0 %), R-03 PASS (100.0 %); guard trips 0. |
| `s04_figure_eight` (baseline) | figure-eight in LIQUID_FULL, 8 gust series: steady-turn bank error max 2.6 deg, airspeed error max 0.91 m/s, altitude error max 4.7 m, bank reversal 3.7 s (elevon 1.4 s), guard trips 0 -> PASS. |
| `s05_gust` (baseline) | straight flight, sigma_w 0.5 / 1.0 m/s: bank r.m.s. liquid 0.72 / 1.92 deg vs elevon 0.21 / 0.42 deg; 3 m/s side gust: bank peak liquid 3.8 deg vs elevon 0.9 deg; liquid survives side gusts up to 8 m/s; guard trips in turbulence 0. |
| `s05_gust` (r80) | straight flight, sigma_w 0.5 / 1.0 m/s: bank r.m.s. liquid 0.70 / 1.70 deg vs elevon 0.21 / 0.43 deg; 3 m/s side gust: bank peak liquid 3.2 deg vs elevon 0.9 deg; liquid survives side gusts up to 8 m/s; guard trips in turbulence 0. |
| `s06_spray_pass` (baseline) | whole tank (120 mL, 433 m track, 0.28 mL/m) in LIQUID_FULL: altitude deviation <= 3.43 m with the bag within +-10 mm, 0.64 m at +-20 mm, no guard trip -> R-04 (straight) PASS; from 50 m a 200 um droplet drifts 141 m in a 2 m/s cross wind. |
| `s07_spray_turn` (baseline) | whole tank sprayed in 25 deg turns (both directions, 41 cases within the bag tolerance): altitude deviation <= 3.94 m, bank error <= 2.58 deg, no guard trip -> R-04 (turn) PASS; bag 20 mm off: 0.88 m. |
| `s08_piston_jam` (baseline) | 20 jam cases: with pot detected in <= 1.28 s (bank <= 29 deg); without pot bank up to 47 deg, altitude loss up to 21.6 m, recovery <= 7.2 s -> R-06 (jam) PASS. |
| `s09_cell_leak` (baseline) | leak 5 mL/s: roll authority gone after 11-14 s; work-order guards only: altitude loss up to 24.5 m (R-06 PASS); with the proposed roll-saturation guard: up to 7.5 m -> R-06 (leak) PASS. |
| `s10_air_bubble` (baseline) | 5 mL air in a loop: bank step overshoot <= 2.3 %, settling <= 2.15 s (no air: 2.10 s); turns in turbulence R-02 84/84, R-03 84/84; no guard trips -> R-06 (air) PASS. |
| `s11_guard_recovery` (baseline) | 14 guard / crash cases: hand-back 0.08 s max (limit 0.3 s), pistons re-centred in <= 0.40 s -> R-07 PASS; bank guard near the floor: 0.5 m lost; RC loss / script crash / pump stuck on -> R-06 PASS. |
| `s12_monte_carlo` (baseline) | 500 airframes at v_ref 17.5 m/s: R-01 100.0 %, R-02 100.0 %, R-03 99.8 %, R-04 100.0 %, R-05 74.0 %, R-05 100.0 %, R-06 100.0 %, R-07 100.0 %, R-08 100.0 %; LIQUID_FULL refused in 3.6 %; with the bag 20 mm off: R-02 100.0 %, R-03 99.8 %, R-04 100.0 %, R-05 70.8 %. |
| `s12_monte_carlo` (r80) | 500 airframes at v_ref 17.5 m/s: R-01 100.0 %, R-02 100.0 %, R-03 99.8 %, R-04 100.0 %, R-05 77.4 %, R-05 100.0 %, R-06 99.8 %, R-07 100.0 %, R-08 58.6 %; LIQUID_FULL refused in 2.2 %; with the bag 20 mm off: R-02 100.0 %, R-03 99.8 %, R-04 100.0 %, R-05 75.4 %. |
| `s13_trade_study` (wo_baseline) | Gate-1 record: 1002 rows, 145 feasible under the cap with a full 200 mL tank and 55 g risk margin; recommended span 1.2 m, V_c 60 mL, arm 70 %, line 8 mm, travel 1.0 s -> 1875 g, stall 11.6 m/s, roll rate 18 deg/s. Work-order baseline: 2038 g (over the cap by 88 g). |
| `s14_ground_roll` (baseline) | take-off full tank: 25 m paved / 39 m grass, lift-off at 1.31 x stall (elevons lift the nose only 0.5 s after full aft stick); landing roll without brakes 127 m paved / 58 m grass; propeller clearance >= 20 mm -> design rules PASS. |
| `s15_fin_sizing` (baseline) | fin height sweep 0-280 mm: without fins C_n_beta -0.016, side-gust bank peak 49 deg; chosen 170 mm -> C_n_beta 0.053/rad, side-gust bank peak 7.0 deg, piston saturation at 2x turbulence 7.2 %. |
| `s16_adverse_yaw` (baseline) | C_n/C_l of differential elevon at CL 0.39, stability axes: lifting line -0.053, built-in lattice -0.037, AeroSandbox -0.038 (adverse; proverse at low CL because of the washout); unswept check: built-in within 0.018 of lifting line, AeroSandbox off by 0.073; body-axis model value +0.0211/rad; LIQUID_FULL bank step unaffected by the sign (settle spread 0.00 s). |
