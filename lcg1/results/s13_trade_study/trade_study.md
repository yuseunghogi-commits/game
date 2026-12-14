# S13 trade study

1400 configurations: span x V_c x cell arm x line bore x actuator travel time, plus Variant B (with and without position feedback) for every geometry.

- Mass, inertia and roll moment come from the same mass model as every other scenario (YAML overrides).
- The servo for each travel time is sized with the hydraulic stroke simulation; its mass is interpolated over the generic servo classes of the YAML.
- Bank capture and turbulence hold come from the reduced-order roll model (`sim/roll_reduced.py`): a screening tool. R-01/R-02 are verified with the 6-DOF model in Phase 2.
- Feasible = D-09 ratio ok, suction pressure above the line limit, R-01/R-02 indicators ok, and mass with a full tank <= 1950 g with the identified mass risks (55 g) held as margin.
- Turbulence bank error over all positional configurations: 1.1 to 5.4 deg (limit 5 deg). It depends on the coarse gain grid more than on the design, so it is used as a check, not as a ranking objective.

## Work-order baseline and Variant B (baseline geometry)

| actuator | span_m | vc_ml | arm_frac | line_id_mm | travel_time_s | mass_200_g | margin_200_g | v_stall_200 | roll_moment_Nm | roll_rate_dps | d09_ratio | servo_torque_Nm | servo_mass_g | p_suction_min_kPa | settle_time_s | overshoot_pct | gust_max_dev_deg | feasible_200 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| positional | 1.2 | 100 | 0.7 | 8 | 0.7 | 2038 | -142.8 | 12.06 | 0.4315 | 29.86 | 6.084 | 4.279 | 73.79 | 34.7 | 1.195 | 2.36 | 1.762 | no |
| variant_b_ideal_feedback | 1.2 | 100 | 0.7 | 8 | 2.4 | 2004 | -109 | 11.96 | 0.4315 | 29.86 | 6.084 | 0.49 | 40 | 99.47 | 1.685 | 1.995 | 2.975 | no |
| variant_b | 1.2 | 100 | 0.7 | 8 | 2.4 | 2004 | -109 | 11.96 | 0.4315 | 29.86 | 6.084 | 0.49 | 40 | 99.47 | n/a | 11.2 | 161.8 | no |

Variant B without feedback drifts: the piston position is only an integral of the commanded speed, and a direction-dependent speed error of 15 % (estimate) accumulates until the controller no longer knows where the piston is.

## Feasible set (full 200 mL tank)

145 feasible positional-servo configurations, 28 on the Pareto front (minimum settling time, mass, stall speed). See `pareto.png`.

## Recommended configuration

Rule (ground rule 8, smallest change): among feasible configurations keep, in this order, the baseline span, the baseline cell arm, the displaced volume closest to the baseline, the baseline line bore and the travel time closest to the baseline target; remaining ties go to the larger mass margin.

| span_m | vc_ml | arm_frac | line_id_mm | travel_time_s | mass_200_g | margin_200_g | v_stall_200 | roll_moment_Nm | roll_rate_dps | d09_ratio | servo_torque_Nm | servo_mass_g | p_suction_min_kPa | settle_time_s | overshoot_pct | gust_max_dev_deg | feasible_200 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 1.2 | 60 | 0.7 | 8 | 1 | 1875 | 20.22 | 11.57 | 0.2589 | 17.92 | 9.535 | 0.7582 | 28 | 84.75 | 1.875 | 5.621 | 2.414 | yes |

Lightest generic servo class that completes this stroke in time: `mini_9kg` (28 g, simulated travel 0.85 s, minimum suction-side pressure 81 kPa abs).

### R-05 stage for the recommended configuration (pitch loop, D-04)

Static-margin range over all piston/spray corners, without and with spray-bag position errors; trim speeds are for LIQUID_FULL with the elevons frozen at the trim for 17 m/s.

| pitch_vc_ml | sm_nominal_pct | sm_min_pct_0mm | sm_max_pct_0mm | pass_0mm | sm_min_pct_5mm | sm_max_pct_5mm | pass_5mm | sm_min_pct_10mm | sm_max_pct_10mm | pass_10mm | sm_min_pct_20mm | sm_max_pct_20mm | pass_20mm | pass_all | trim_speed_aft_mps | trim_speed_fwd_mps | elevon_trim_deg | selected |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 30 | 9 | 6.012 | 11.99 | yes | 6.012 | 11.99 | yes | 5.838 | 12.16 | no | 5.343 | 12.66 | no | no | 14.09 | 19.46 | -4.44 | no |
| 30 | 8.5 | 5.515 | 11.49 | yes | 5.515 | 11.49 | yes | 5.339 | 11.67 | yes | 4.845 | 12.16 | no | no | 13.9 | 19.6 | -4.167 | no |
| 30 | 8 | 5.012 | 10.99 | yes | 5.012 | 10.99 | yes | 4.835 | 11.16 | no | 4.341 | 11.66 | no | no | 13.67 | 19.76 | -3.891 | no |
| 25 | 9 | 6.492 | 11.5 | yes | 6.492 | 11.5 | yes | 6.265 | 11.73 | yes | 5.768 | 12.23 | no | no | 14.61 | 19.09 | -4.408 | no |
| 25 | 8.5 | 5.998 | 11.01 | yes | 5.998 | 11.01 | yes | 5.769 | 11.24 | yes | 5.272 | 11.73 | yes | yes | 14.45 | 19.2 | -4.138 | yes |
| 25 | 8 | 5.498 | 10.51 | yes | 5.498 | 10.51 | yes | 5.269 | 10.73 | yes | 4.771 | 11.23 | no | no | 14.27 | 19.34 | -3.865 | no |
| 20 | 9 | 6.984 | 11.02 | yes | 6.952 | 11.05 | yes | 6.703 | 11.3 | yes | 6.203 | 11.8 | yes | yes | 15.11 | 18.7 | -4.379 | no |
| 20 | 8.5 | 6.487 | 10.52 | yes | 6.454 | 10.55 | yes | 6.204 | 10.8 | yes | 5.705 | 11.3 | yes | yes | 14.98 | 18.79 | -4.109 | no |
| 20 | 8 | 5.984 | 10.02 | yes | 5.951 | 10.05 | yes | 5.701 | 10.3 | yes | 5.201 | 10.8 | yes | yes | 14.84 | 18.9 | -3.836 | no |

Selected (smallest change that passes with every bag error case): pitch V_c 25 mL, nominal static margin 8.5 % MAC.

The table rows above are grid values; the final numbers of the recommended configuration are in `results/s00_sizing__gate1_recommended/` and `results/s01_trim_map__gate1_recommended/`.

## Smallest-change feasible configuration for each span — full 200 mL tank

| span_m | vc_ml | arm_frac | line_id_mm | travel_time_s | mass_200_g | margin_200_g | v_stall_200 | roll_moment_Nm | roll_rate_dps | d09_ratio | servo_torque_Nm | servo_mass_g | p_suction_min_kPa | settle_time_s | overshoot_pct | gust_max_dev_deg | feasible_200 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 1 | 100 | 0.7 | 8 | 2.5 | 1890 | 5.495 | 12.72 | 0.3628 | 47.56 | 5.357 | 0.7646 | 28 | 93.22 | 1.65 | 0 | 2.914 | yes |
| 1.1 | 80 | 0.7 | 8 | 1.5 | 1882 | 13.42 | 12.11 | 0.3177 | 29.79 | 6.935 | 0.801 | 28 | 89.14 | 1.485 | 0.01948 | 3.624 | yes |
| 1.2 | 60 | 0.7 | 8 | 1 | 1875 | 20.22 | 11.57 | 0.2589 | 17.92 | 9.535 | 0.7582 | 28 | 84.75 | 1.875 | 5.621 | 2.414 | yes |
| 1.3 | 60 | 0.6 | 6 | 1.5 | 1890 | 5.339 | 11.16 | 0.2412 | 12.65 | 11.47 | 0.8242 | 28.14 | 82.68 | 2.615 | 4.695 | 2.928 | yes |

## Smallest-change feasible configuration for each span — full 150 mL tank

| span_m | vc_ml | arm_frac | line_id_mm | travel_time_s | mass_150_g | margin_150_g | v_stall_150 | roll_moment_Nm | roll_rate_dps | d09_ratio | servo_torque_Nm | servo_mass_g | p_suction_min_kPa | settle_time_s | overshoot_pct | gust_max_dev_deg | feasible_150 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 1 | 100 | 0.7 | 8 | 1 | 1872 | 23.49 | 12.66 | 0.3628 | 47.56 | 5.357 | 2.059 | 60.01 | 71.38 | 0.955 | 2.542 | 2.1 | yes |
| 1.1 | 100 | 0.7 | 8 | 2.5 | 1890 | 5.274 | 12.13 | 0.3972 | 37.24 | 5.722 | 0.7712 | 28 | 93.09 | 1.6 | 0 | 3.155 | yes |
| 1.2 | 80 | 0.7 | 8 | 1.5 | 1884 | 11.13 | 11.6 | 0.3452 | 23.89 | 7.38 | 0.8127 | 28 | 88.87 | 1.605 | 7.358 | 2.491 | yes |
| 1.3 | 60 | 0.7 | 8 | 1 | 1879 | 15.95 | 11.13 | 0.2795 | 14.66 | 10.11 | 0.7696 | 28 | 84.42 | 2.215 | 4.517 | 2.404 | yes |
| 1.4 | 60 | 0.6 | 6 | 1.5 | 1894 | 1.083 | 10.77 | 0.2589 | 10.52 | 12.12 | 0.8393 | 28.88 | 82.23 | 3.055 | 6.616 | 4.964 | yes |

Files: `trade_study.csv` (all rows), `pareto.csv`, `recommended.json`, `recommended_overlay.yaml`, `pareto.png`, `travel_time.png`.
