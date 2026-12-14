# S13 trade study (Gate-1 record)

Configuration variant: `wo_baseline` — the work-order section-3 configuration (bungee launch, no landing gear, no tip fins). Model outputs based on the estimates in `config/lcg1.yaml` — not measurements.

1002 rows: 200 geometries (span x V_c x cell arm x line bore) x 5 actuator travel times, plus Variant B (with and without position feedback) for the work-order geometry.

- Mass, inertia and roll moment come from the same mass model as every other scenario (YAML overrides).
- The servo for each travel time is sized with the hydraulic stroke simulation; its mass is interpolated over the generic servo classes of the YAML.
- Stall speeds use the elevon-trimmed C_Lmax 0.89 of this variant; roll rates are at its reference speed 17.0 m/s.
- Bank capture and turbulence hold come from the reduced-order roll model (`sim/roll_reduced.py`): a screening tool. R-01/R-02 are verified with the 6-DOF model (S2, S3, S12).
- Feasible = D-09 ratio ok, suction pressure above the line limit, R-01/R-02 indicators ok, and mass with a full tank <= 1950 g with the identified mass risks (55 g) held as margin.
- Turbulence bank error over all positional configurations: 1.1 to 5.1 deg (limit 5 deg). It depends on the coarse gain grid more than on the design, so it is used as a check, not as a ranking objective.

## Work-order baseline and Variant B (work-order geometry)

| actuator | span_m | vc_ml | arm_frac | line_id_mm | travel_time_s | mass_200_g | margin_200_g | v_stall_200 | roll_moment_Nm | roll_rate_dps | d09_ratio | servo_torque_Nm | servo_mass_g | p_suction_min_kPa | settle_time_s | overshoot_pct | gust_max_dev_deg | feasible_200 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| positional | 1.2 | 100 | 0.7 | 8 | 0.7 | 2038 | -142.8 | 12.06 | 0.4315 | 29.77 | 6.099 | 4.279 | 73.79 | 34.7 | 1.2 | 2.351 | 1.763 | no |
| variant_b_ideal_feedback | 1.2 | 100 | 0.7 | 8 | 2.4 | 2004 | -109 | 11.96 | 0.4315 | 29.77 | 6.099 | 0.49 | 40 | 99.47 | 1.685 | 2.057 | 2.977 | no |
| variant_b | 1.2 | 100 | 0.7 | 8 | 2.4 | 2004 | -109 | 11.96 | 0.4315 | 29.77 | 6.099 | 0.49 | 40 | 99.47 | n/a | 11.22 | 161.7 | no |

Gate-1 finding on Variant B (360-degree continuous servo, D-05): without position feedback the piston position is only an integral of the commanded speed, and a direction-dependent speed error of 15 % (estimate) accumulates until the controller no longer knows where the piston is. With ideal feedback the slow travel alone still costs settling time. The variant is not developed further (Gate-1 decision 8).

## Feasible set (full 200 mL tank)

145 feasible positional-servo configurations, 28 on the Pareto front (minimum settling time, mass, stall speed). See `pareto.png`.

## Recommended configuration

Rule (ground rule 8, smallest change): among feasible configurations keep, in this order, the baseline span, the baseline cell arm, the displaced volume closest to the baseline, the baseline line bore and the travel time closest to the baseline target; remaining ties go to the larger mass margin.

| span_m | vc_ml | arm_frac | line_id_mm | travel_time_s | mass_200_g | margin_200_g | v_stall_200 | roll_moment_Nm | roll_rate_dps | d09_ratio | servo_torque_Nm | servo_mass_g | p_suction_min_kPa | settle_time_s | overshoot_pct | gust_max_dev_deg | feasible_200 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 1.2 | 60 | 0.7 | 8 | 1 | 1875 | 20.19 | 11.57 | 0.2589 | 17.87 | 9.558 | 0.7582 | 28 | 84.75 | 1.88 | 5.631 | 2.415 | yes |

Lightest generic servo class that completes this stroke in time: `mini_9kg` (28 g, simulated travel 0.85 s, minimum suction-side pressure 81 kPa abs).

### R-05 stage for the recommended configuration (pitch loop, D-04)

Static-margin range over all piston/spray corners, without and with spray-bag position errors; trim speeds are for LIQUID_FULL with the elevons frozen at the trim for 17.0 m/s.

| pitch_vc_ml | sm_nominal_pct | sm_min_pct_0mm | sm_max_pct_0mm | pass_0mm | sm_min_pct_5mm | sm_max_pct_5mm | pass_5mm | sm_min_pct_10mm | sm_max_pct_10mm | pass_10mm | sm_min_pct_20mm | sm_max_pct_20mm | pass_20mm | pass_all | trim_speed_aft_mps | trim_speed_fwd_mps | elevon_trim_deg | selected |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 30 | 9 | 6.012 | 11.99 | yes | 6.012 | 11.99 | yes | 5.837 | 12.17 | no | 5.343 | 12.66 | no | no | 14.1 | 19.46 | -4.441 | no |
| 30 | 8.5 | 5.509 | 11.49 | yes | 5.509 | 11.49 | yes | 5.334 | 11.66 | yes | 4.839 | 12.16 | no | no | 13.9 | 19.6 | -4.165 | no |
| 30 | 8 | 5.012 | 10.99 | yes | 5.012 | 10.99 | yes | 4.835 | 11.16 | no | 4.341 | 11.66 | no | no | 13.67 | 19.76 | -3.892 | no |
| 25 | 9 | 6.492 | 11.5 | yes | 6.492 | 11.5 | yes | 6.265 | 11.73 | yes | 5.768 | 12.23 | no | no | 14.61 | 19.09 | -4.409 | no |
| 25 | 8.5 | 5.992 | 11 | yes | 5.992 | 11 | yes | 5.764 | 11.23 | yes | 5.267 | 11.73 | yes | yes | 14.45 | 19.21 | -4.136 | yes |
| 25 | 8 | 5.492 | 10.5 | yes | 5.492 | 10.5 | yes | 5.263 | 10.73 | yes | 4.766 | 11.23 | no | no | 14.27 | 19.34 | -3.863 | no |
| 20 | 9 | 6.984 | 11.02 | yes | 6.952 | 11.05 | yes | 6.702 | 11.3 | yes | 6.202 | 11.8 | yes | yes | 15.11 | 18.7 | -4.38 | no |
| 20 | 8.5 | 6.481 | 10.52 | yes | 6.449 | 10.55 | yes | 6.199 | 10.8 | yes | 5.699 | 11.3 | yes | yes | 14.98 | 18.8 | -4.107 | no |
| 20 | 8 | 5.984 | 10.02 | yes | 5.95 | 10.05 | yes | 5.701 | 10.3 | yes | 5.201 | 10.8 | yes | yes | 14.84 | 18.9 | -3.837 | no |

Selected (smallest change that passes with every bag error case): pitch V_c 25 mL, nominal static margin 8.5 % MAC.

## Study recommendation and the configuration approved at Gate 1

| item | work order (`wo_baseline`) | S13 recommendation | approved at Gate 1 (`config/lcg1.yaml`) |
|---|---|---|---|
| span [m] | 1.2 | 1.2 | 1.2 |
| roll-loop displaced volume [mL] | 100 | 60 | 60 |
| cell arm [fraction of semi-span] | 0.7 | 0.7 | 0.7 |
| roll line bore [mm] | 8 | 8 | 6 |
| roll servo class | std_35kg | mini_9kg | std_20kg |
| pitch-loop displaced volume [mL] | 30 | 25 | 25 |
| nominal static margin [% MAC] | 9 | 8.5 | 8.5 |
| spray tank [mL] | 200 | 200 | 120 |
| landing gear | no | no | yes |
| tip fin height [mm] | 0 | 0 | 170 |
| take-off mass, full tank [g] | 2029 | 1865 | 1897 |
| margin to the cap [g] | -79.05 | 85.19 | 53.05 |
| identified mass risks, not included [g] | 55 | 55 | 25 |
| stall speed, full tank [m/s] | 12.04 | 11.54 | 11.7 |
| reference speed [m/s] | 17 | 17 | 17.5 |
| liquid roll moment at 1 g [N.m] | 0.4315 | 0.2589 | 0.2589 |
| steady liquid roll rate at the reference speed [deg/s] | 29.77 | 17.87 | 17.36 |
| D-09 elevon / liquid roll moment | 6.301 | 9.652 | 9.926 |
| static margin min, bag at its tolerance [% MAC] | 6.078 | 5.764 | 6.007 |
| static margin max, bag at its tolerance [% MAC] | 11.93 | 11.23 | 10.99 |

The approved configuration took the roll and pitch volumes and the static margin from this study. It differs from the study's recommendation where the Gate-1 decisions changed the aircraft afterwards: wheeled landing gear and tip fins were added (decisions 3 and 4), the spray tank was sized by the 50 g margin rule, and the line bore and servo class now come from the selection rule in `tools/build_config.py`. Those effects are analysed by S0, S14 and S15, not by this study.

## One variable at a time

Each table changes one variable and keeps the other four at the named point (positional servo). All combinations are in `trade_study.csv`.

### Span [m] — around the work-order point (vc_ml = 100, arm_frac = 0.7, travel_time_s = 0.7, line_id_mm = 8)

| span_m | mass_200_g | margin_200_g | v_stall_200 | roll_moment_Nm | roll_rate_dps | d09_ratio | servo_torque_Nm | servo_mass_g | p_suction_min_kPa | settle_time_s | overshoot_pct | gust_max_dev_deg | feasible_200 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 1 | 1934 | -39.13 | 12.87 | 0.3628 | 47.42 | 5.369 | 4.07 | 72.59 | 38.5 | 0.865 | 4.973 | 1.848 | no |
| 1.1 | 1985 | -89.96 | 12.43 | 0.3972 | 37.13 | 5.736 | 4.177 | 73.2 | 36.52 | 1.02 | 3.346 | 1.803 | no |
| 1.2 | 2038 | -142.8 | 12.06 | 0.4315 | 29.77 | 6.099 | 4.279 | 73.79 | 34.7 | 1.2 | 2.351 | 1.763 | no |
| 1.3 | 2093 | -197.7 | 11.74 | 0.4658 | 24.36 | 6.459 | 4.381 | 74.37 | 32.9 | 1.4 | 7.671 | 2.785 | no |
| 1.4 | 2149 | -254.4 | 11.47 | 0.5001 | 20.26 | 6.813 | 4.481 | 74.95 | 31.16 | 1.63 | 6.361 | 2.25 | no |

### Span [m] — around the recommended point (vc_ml = 60, arm_frac = 0.7, travel_time_s = 1, line_id_mm = 8)

| span_m | mass_200_g | margin_200_g | v_stall_200 | roll_moment_Nm | roll_rate_dps | d09_ratio | servo_torque_Nm | servo_mass_g | p_suction_min_kPa | settle_time_s | overshoot_pct | gust_max_dev_deg | feasible_200 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 1 | 1772 | 122.7 | 12.32 | 0.2177 | 28.46 | 8.384 | 0.7372 | 28 | 85.35 | 1.305 | 7.986 | 2.048 | yes |
| 1.1 | 1823 | 72.48 | 11.91 | 0.2383 | 22.28 | 8.973 | 0.7482 | 28 | 85.04 | 1.57 | 6.189 | 2.152 | yes |
| 1.2 | 1875 | 20.19 | 11.57 | 0.2589 | 17.87 | 9.558 | 0.7582 | 28 | 84.75 | 1.88 | 5.631 | 2.415 | yes |
| 1.3 | 1929 | -34.08 | 11.27 | 0.2795 | 14.62 | 10.14 | 0.7696 | 28 | 84.42 | 2.225 | 1.067 | 2.868 | no |
| 1.4 | 1985 | -90.25 | 11.02 | 0.3001 | 12.16 | 10.71 | 0.7829 | 28 | 84 | 2.605 | 3.674 | 2.429 | no |

### Roll-loop displaced volume V_c [mL] — around the work-order point (span_m = 1.2, arm_frac = 0.7, travel_time_s = 0.7, line_id_mm = 8)

| vc_ml | mass_200_g | margin_200_g | v_stall_200 | roll_moment_Nm | roll_rate_dps | d09_ratio | servo_torque_Nm | servo_mass_g | p_suction_min_kPa | settle_time_s | overshoot_pct | gust_max_dev_deg | feasible_200 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 60 | 1899 | -3.783 | 11.64 | 0.2589 | 17.87 | 9.558 | 1.31 | 51.97 | 69.5 | 1.815 | 1.059 | 1.998 | no |
| 80 | 1969 | -74.12 | 11.86 | 0.3452 | 23.82 | 7.398 | 2.5 | 63.22 | 53.74 | 1.425 | 7.591 | 2.341 | no |
| 100 | 2038 | -142.8 | 12.06 | 0.4315 | 29.77 | 6.099 | 4.279 | 73.79 | 34.7 | 1.2 | 2.351 | 1.763 | no |
| 120 | 2110 | -214.5 | 12.27 | 0.5178 | 35.73 | 5.231 | 6.767 | 88.04 | 12.23 | 1.05 | 3.162 | 1.745 | no |
| 150 | 2226 | -330.8 | 12.61 | 0.6472 | 44.65 | 4.361 | 12.2 | 119.2 | -30.58 | 0.9 | 4.604 | 1.733 | no |

### Roll-loop displaced volume V_c [mL] — around the recommended point (span_m = 1.2, arm_frac = 0.7, travel_time_s = 1, line_id_mm = 8)

| vc_ml | mass_200_g | margin_200_g | v_stall_200 | roll_moment_Nm | roll_rate_dps | d09_ratio | servo_torque_Nm | servo_mass_g | p_suction_min_kPa | settle_time_s | overshoot_pct | gust_max_dev_deg | feasible_200 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 60 | 1875 | 20.19 | 11.57 | 0.2589 | 17.87 | 9.558 | 0.7582 | 28 | 84.75 | 1.88 | 5.631 | 2.415 | yes |
| 80 | 1958 | -63.45 | 11.82 | 0.3452 | 23.82 | 7.398 | 1.322 | 52.55 | 78.21 | 1.49 | 6.413 | 2.018 | no |
| 100 | 2025 | -129.7 | 12.02 | 0.4315 | 29.77 | 6.099 | 2.148 | 60.66 | 69.8 | 1.26 | 7.848 | 2.365 | no |
| 120 | 2089 | -194.4 | 12.21 | 0.5178 | 35.73 | 5.231 | 3.261 | 67.96 | 60.41 | 1.14 | 3.428 | 2.895 | no |
| 150 | 2188 | -293.1 | 12.5 | 0.6472 | 44.65 | 4.361 | 5.637 | 81.57 | 43.16 | 0.995 | 4.568 | 2.891 | no |

### Cell arm [fraction of semi-span] — around the work-order point (span_m = 1.2, vc_ml = 100, travel_time_s = 0.7, line_id_mm = 8)

| arm_frac | mass_200_g | margin_200_g | v_stall_200 | roll_moment_Nm | roll_rate_dps | d09_ratio | servo_torque_Nm | servo_mass_g | p_suction_min_kPa | settle_time_s | overshoot_pct | gust_max_dev_deg | feasible_200 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 0.5 | 2016 | -120.9 | 12 | 0.3138 | 21.65 | 8.302 | 3.915 | 71.71 | 41.6 | 1.53 | 6.243 | 2.554 | no |
| 0.6 | 2027 | -131.9 | 12.03 | 0.3727 | 25.71 | 7.026 | 4.1 | 72.76 | 37.94 | 1.335 | 7.907 | 2.258 | no |
| 0.7 | 2038 | -142.8 | 12.06 | 0.4315 | 29.77 | 6.099 | 4.279 | 73.79 | 34.7 | 1.2 | 2.351 | 1.763 | no |
| 0.8 | 2049 | -153.8 | 12.09 | 0.4903 | 33.83 | 5.394 | 4.454 | 74.79 | 31.63 | 1.095 | 3.579 | 1.74 | no |

### Cell arm [fraction of semi-span] — around the recommended point (span_m = 1.2, vc_ml = 60, travel_time_s = 1, line_id_mm = 8)

| arm_frac | mass_200_g | margin_200_g | v_stall_200 | roll_moment_Nm | roll_rate_dps | d09_ratio | servo_torque_Nm | servo_mass_g | p_suction_min_kPa | settle_time_s | overshoot_pct | gust_max_dev_deg | feasible_200 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 0.5 | 1855 | 40.05 | 11.51 | 0.1883 | 12.99 | 13 | 0.7217 | 28 | 85.81 | 2.45 | 3.713 | 2.594 | yes |
| 0.6 | 1865 | 30.12 | 11.54 | 0.2236 | 15.43 | 11.01 | 0.7407 | 28 | 85.25 | 2.12 | 4.608 | 2.48 | yes |
| 0.7 | 1875 | 20.19 | 11.57 | 0.2589 | 17.87 | 9.558 | 0.7582 | 28 | 84.75 | 1.88 | 5.631 | 2.415 | yes |
| 0.8 | 1885 | 10.26 | 11.6 | 0.2942 | 20.3 | 8.457 | 0.7785 | 28 | 84.13 | 1.7 | 6.824 | 2.381 | yes |

### Actuator end-to-end travel time [s] — around the work-order point (span_m = 1.2, vc_ml = 100, arm_frac = 0.7, line_id_mm = 8)

| travel_time_s | mass_200_g | margin_200_g | v_stall_200 | roll_moment_Nm | roll_rate_dps | d09_ratio | servo_torque_Nm | servo_mass_g | p_suction_min_kPa | settle_time_s | overshoot_pct | gust_max_dev_deg | feasible_200 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 0.4 | n/a | n/a | n/a | 0.4315 | 29.77 | 6.099 | n/a | n/a | n/a | 1.125 | 3.742 | 1.68 | no |
| 0.7 | 2038 | -142.8 | 12.06 | 0.4315 | 29.77 | 6.099 | 4.279 | 73.79 | 34.7 | 1.2 | 2.351 | 1.763 | no |
| 1 | 2025 | -129.7 | 12.02 | 0.4315 | 29.77 | 6.099 | 2.148 | 60.66 | 69.8 | 1.26 | 7.848 | 2.365 | no |
| 1.5 | 2011 | -116.3 | 11.98 | 0.4315 | 29.77 | 6.099 | 1.214 | 47.27 | 85.5 | 1.485 | 0.01648 | 3.589 | no |
| 2.5 | 1992 | -97.05 | 11.93 | 0.4315 | 29.77 | 6.099 | 0.78 | 28 | 92.92 | 1.69 | 4.557 | 2.985 | no |

### Actuator end-to-end travel time [s] — around the recommended point (span_m = 1.2, vc_ml = 60, arm_frac = 0.7, line_id_mm = 8)

| travel_time_s | mass_200_g | margin_200_g | v_stall_200 | roll_moment_Nm | roll_rate_dps | d09_ratio | servo_torque_Nm | servo_mass_g | p_suction_min_kPa | settle_time_s | overshoot_pct | gust_max_dev_deg | feasible_200 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 0.4 | 1929 | -33.63 | 11.73 | 0.2589 | 17.87 | 9.558 | 5.682 | 81.82 | -54.32 | 1.75 | 0 | 1.768 | no |
| 0.7 | 1899 | -3.783 | 11.64 | 0.2589 | 17.87 | 9.558 | 1.31 | 51.97 | 69.5 | 1.815 | 1.059 | 1.998 | no |
| 1 | 1875 | 20.19 | 11.57 | 0.2589 | 17.87 | 9.558 | 0.7582 | 28 | 84.75 | 1.88 | 5.631 | 2.415 | yes |
| 1.5 | 1875 | 20.19 | 11.57 | 0.2589 | 17.87 | 9.558 | 0.5158 | 28 | 91.54 | 1.985 | 7.117 | 2.902 | yes |
| 2.5 | 1875 | 20.19 | 11.57 | 0.2589 | 17.87 | 9.558 | 0.4082 | 28 | 94.58 | 2.23 | 7.388 | 3.885 | yes |

### Roll line bore [mm] — around the work-order point (span_m = 1.2, vc_ml = 100, arm_frac = 0.7, travel_time_s = 0.7)

| line_id_mm | mass_200_g | margin_200_g | v_stall_200 | roll_moment_Nm | roll_rate_dps | d09_ratio | servo_torque_Nm | servo_mass_g | p_suction_min_kPa | settle_time_s | overshoot_pct | gust_max_dev_deg | feasible_200 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 6 | 2053 | -157.9 | 12.11 | 0.4315 | 29.77 | 6.004 | 12.25 | 119.4 | -102.9 | 1.19 | 7.986 | 3.545 | no |
| 8 | 2038 | -142.8 | 12.06 | 0.4315 | 29.77 | 6.099 | 4.279 | 73.79 | 34.7 | 1.2 | 2.351 | 1.763 | no |

### Roll line bore [mm] — around the recommended point (span_m = 1.2, vc_ml = 60, arm_frac = 0.7, travel_time_s = 1)

| line_id_mm | mass_200_g | margin_200_g | v_stall_200 | roll_moment_Nm | roll_rate_dps | d09_ratio | servo_torque_Nm | servo_mass_g | p_suction_min_kPa | settle_time_s | overshoot_pct | gust_max_dev_deg | feasible_200 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 6 | 1872 | 22.52 | 11.56 | 0.2589 | 17.87 | 9.4 | 1.546 | 56.27 | 62.43 | 1.875 | 5.501 | 2.41 | yes |
| 8 | 1875 | 20.19 | 11.57 | 0.2589 | 17.87 | 9.558 | 0.7582 | 28 | 84.75 | 1.88 | 5.631 | 2.415 | yes |

## Smallest-change feasible configuration for each span — full 200 mL tank

| span_m | vc_ml | arm_frac | line_id_mm | travel_time_s | mass_200_g | margin_200_g | v_stall_200 | roll_moment_Nm | roll_rate_dps | d09_ratio | servo_torque_Nm | servo_mass_g | p_suction_min_kPa | settle_time_s | overshoot_pct | gust_max_dev_deg | feasible_200 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 1 | 100 | 0.7 | 8 | 2.5 | 1890 | 5.465 | 12.72 | 0.3628 | 47.42 | 5.369 | 0.7646 | 28 | 93.22 | 1.635 | 0 | 2.913 | yes |
| 1.1 | 80 | 0.7 | 8 | 1.5 | 1882 | 13.39 | 12.11 | 0.3177 | 29.71 | 6.952 | 0.801 | 28 | 89.14 | 1.49 | 0.01766 | 3.625 | yes |
| 1.2 | 60 | 0.7 | 8 | 1 | 1875 | 20.19 | 11.57 | 0.2589 | 17.87 | 9.558 | 0.7582 | 28 | 84.75 | 1.88 | 5.631 | 2.415 | yes |
| 1.3 | 60 | 0.6 | 6 | 1.5 | 1890 | 5.309 | 11.16 | 0.2412 | 12.62 | 11.5 | 0.8242 | 28.14 | 82.68 | 2.62 | 4.683 | 2.937 | yes |

## Smallest-change feasible configuration for each span — full 150 mL tank

| span_m | vc_ml | arm_frac | line_id_mm | travel_time_s | mass_150_g | margin_150_g | v_stall_150 | roll_moment_Nm | roll_rate_dps | d09_ratio | servo_torque_Nm | servo_mass_g | p_suction_min_kPa | settle_time_s | overshoot_pct | gust_max_dev_deg | feasible_150 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 1 | 100 | 0.7 | 8 | 1 | 1872 | 23.46 | 12.66 | 0.3628 | 47.42 | 5.369 | 2.059 | 60.01 | 71.38 | 0.96 | 2.394 | 2.099 | yes |
| 1.1 | 100 | 0.7 | 8 | 2.5 | 1890 | 5.244 | 12.13 | 0.3972 | 37.13 | 5.736 | 0.7712 | 28 | 93.09 | 1.61 | 0 | 3.16 | yes |
| 1.2 | 80 | 0.7 | 8 | 1.5 | 1884 | 11.1 | 11.6 | 0.3452 | 23.82 | 7.398 | 0.8127 | 28 | 88.87 | 1.61 | 7.512 | 2.496 | yes |
| 1.3 | 60 | 0.7 | 8 | 1 | 1879 | 15.92 | 11.13 | 0.2795 | 14.62 | 10.14 | 0.7696 | 28 | 84.42 | 2.225 | 1.067 | 2.868 | yes |
| 1.4 | 60 | 0.6 | 6 | 1.5 | 1894 | 1.053 | 10.77 | 0.2589 | 10.49 | 12.15 | 0.8393 | 28.88 | 82.23 | 3.065 | 3.901 | 3.413 | yes |

Files: `trade_study.csv` (all rows), `one_factor.csv`, `pareto.csv`, `r05_stage.csv`, `gate1_comparison.csv`, `recommended.json`, `pareto.png`, `travel_time.png`.
