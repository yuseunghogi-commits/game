# State-machine test report: fc/lcg1.lua

PC tests of fc/lcg1.lua: Lua 5.3 (lupa) with mock ArduPilot bindings, and the script inside the 6-DOF simulation. Not run on a flight controller or in SITL.

**206 of 206 tests passed** (0 failed, 0 skipped).

## Test modules

| module | covers | tests | passed | failed | time [s] |
|---|---|---|---|---|---|
| `fc/tests/test_fc_state_machine.py` | state machine: states, switch, entry conditions (6.3) | 45 | 45 | 0 | 4.5 |
| `fc/tests/test_fc_guards.py` | guards, latch, re-arm, hand-back, script error, D-08 expiry (6.3) | 59 | 59 | 0 | 6.0 |
| `fc/tests/test_fc_trim_and_hold.py` | LIQUID_FULL trim check and firmware integrator hold (Gate-1 item 6, API_NOTES 14a) | 20 | 20 | 0 | 3.1 |
| `fc/tests/test_fc_outputs.py` | piston, pump, elevon and throttle outputs; control-law signs; watchdog (6.4) | 25 | 25 | 0 | 2.8 |
| `fc/tests/test_fc_spray.py` | spray modes, zone and drift check, remaining volume, dump before landing (6.5, Gate-2 items 7-8) | 32 | 32 | 0 | 3.6 |
| `fc/tests/test_fc_params.py` | generated parameter files, firmware names, board profiles, script load (6.2, 6.7) | 19 | 19 | 0 | 4.0 |
| `fc/tests/test_fc_lua_in_loop.py` | the Lua script flying the 6-DOF simulation; log overlay tool (5.5, 6.8) | 6 | 6 | 0 | 36.7 |

## Entry conditions (state stays ELEVON, block code and message checked)

| condition | block code | message contains | result |
|---|---|---|---|
| LCG_ENABLE off | 1 | disabled | passed |
| elevon output not found | 2 | outputs not found | passed |
| no airspeed sensor | 3 | no airspeed sensor | passed |
| airspeed sensor not used | 3 | no airspeed sensor | passed |
| servo auto trim on | 4 | SERVO_AUTO_TRIM | passed |
| elevon mixer differs | 5 | mixer | passed |
| RC failsafe | 7 | failsafe | passed |
| battery failsafe | 7 | failsafe | passed |
| emergency stop | 7 | failsafe | passed |
| flight mode RTL | 8 | flight mode | passed |
| flight mode MANUAL | 8 | flight mode | passed |
| disarmed | 9 | not flying | passed |
| not flying | 9 | not flying | passed |
| flying for less than LCG_FLY_S | 9 | not flying | passed |
| below LCG_ALT_MIN | 10 | height | passed |
| banked 16 deg | 11 | bank | passed |
| banked -16 deg | 11 | bank | passed |
| too slow | 12 | airspeed | passed |
| too fast | 12 | airspeed | passed |
| no airspeed reading | 16 | sensor data | passed |
| no velocity | 16 | sensor data | passed |
| AHRS unhealthy | 16 | sensor data | passed |
| position sensor silent | 14 | piston sensor | passed |
| roll piston off centre | 13 | pistons not centred | passed |
| pitch piston off centre | 13 | pistons not centred | passed |

## Guards (latch to ELEVON from each liquid state, message and time checked)

| condition | guard code | message contains | within [s] | from LIQUID_ROLL | from LIQUID_FULL |
|---|---|---|---|---|---|
| bank +46 | 1 | bank | 0.02 | passed | passed |
| bank -46 | 1 | bank | 0.02 | passed | passed |
| pitch +26 | 2 | pitch | 0.02 | passed | passed |
| pitch -21 | 2 | pitch | 0.02 | passed | passed |
| airspeed 13 m/s | 3 | airspeed low | 0.7 | passed | passed |
| airspeed 30 m/s | 4 | airspeed high | 0.7 | passed | passed |
| height 49 m | 5 | height | 0.02 | passed | passed |
| RC failsafe | 6 | failsafe | 0.02 | passed | passed |
| battery failsafe | 6 | failsafe | 0.02 | passed | passed |
| emergency stop | 6 | failsafe | 0.02 | passed | passed |
| disarmed | 6 | failsafe | 0.02 | passed | passed |
| ground station lost | 6 | failsafe | 0.02 | passed | passed |
| flight mode change | 8 | flight mode | 0.02 | passed | passed |
| no airspeed reading | 12 | sensor data | 0.02 | passed | passed |
| no velocity | 12 | sensor data | 0.02 | passed | passed |
| AHRS unhealthy | 12 | sensor data | 0.02 | passed | passed |

Guards 7 (piston mismatch), 9 (script error), 10 and 11 (roll / pitch saturation with dwell) have their own tests in `test_fc_guards.py` (listed below).

## All tests

### `test_fc_state_machine.py`

| test | cases | passed |
|---|---|---|
| test_script_loads_and_reports | 1 | 1 |
| test_elevon_state_only_centres_the_pistons | 1 | 1 |
| test_on_the_ground_the_switch_does_nothing | 1 | 1 |
| test_switch_to_liquid_roll | 1 | 1 |
| test_switch_straight_to_full_passes_through_liquid_roll | 1 | 1 |
| test_switch_down_one_step_at_a_time | 1 | 1 |
| test_switch_from_full_to_elevon | 1 | 1 |
| test_entry_condition | 25 | 25 |
| test_entry_allowed_just_inside_the_limits | 5 | 5 |
| test_entry_follows_when_the_condition_clears | 1 | 1 |
| test_block_message_is_not_repeated_every_cycle | 1 | 1 |
| test_second_allowed_flight_mode | 1 | 1 |
| test_liquid_full_needs_the_pitch_piston_centred | 1 | 1 |
| test_without_position_sensors_the_commands_count_as_positions | 1 | 1 |
| test_missing_firmware_integrator_parameters_block_entry | 1 | 1 |
| test_both_board_parameter_files_fly_the_script | 2 | 2 |

### `test_fc_guards.py`

| test | cases | passed |
|---|---|---|
| test_guard_latches_to_elevon | 32 | 32 |
| test_no_guard_just_inside_the_limits | 6 | 6 |
| test_ground_station_never_seen_or_failsafe_off_is_no_guard | 1 | 1 |
| test_guards_do_nothing_in_elevon | 1 | 1 |
| test_rearm_only_by_cycling_the_switch | 1 | 1 |
| test_what_happens_on_a_guard | 1 | 1 |
| test_elevons_revert_within_r07_time | 1 | 1 |
| test_spray_stays_off_after_a_guard_until_the_switches_are_safe | 1 | 1 |
| test_roll_saturation_guard_needs_the_dwell_time | 1 | 1 |
| test_roll_saturation_dwell_restarts_after_an_interruption | 1 | 1 |
| test_roll_saturation_without_bank_error_is_no_guard | 1 | 1 |
| test_roll_saturation_guard_off_with_zero_dwell | 1 | 1 |
| test_pitch_saturation_guard_needs_the_dwell_time | 1 | 1 |
| test_pitch_saturation_guard_only_in_liquid_full | 1 | 1 |
| test_pitch_saturation_guard_off_with_zero_dwell | 1 | 1 |
| test_piston_that_does_not_follow_trips_the_mismatch_guard | 1 | 1 |
| test_piston_moving_at_the_slowest_credible_speed_is_no_mismatch | 1 | 1 |
| test_silent_position_sensor_trips_the_mismatch_guard | 1 | 1 |
| test_position_sensor_on_a_bus_that_does_not_exist_blocks_entry | 1 | 1 |
| test_analog_position_sensors | 1 | 1 |
| test_script_error_latches_to_elevon_and_the_script_survives | 1 | 1 |
| test_script_error_in_elevon_blocks_entry_until_the_switch_is_cycled | 1 | 1 |
| test_dead_script_d08_override_expires_by_itself | 1 | 1 |

### `test_fc_trim_and_hold.py`

| test | cases | passed |
|---|---|---|
| test_trim_as_predicted_is_accepted | 1 | 1 |
| test_trim_check_tolerance | 4 | 4 |
| test_trim_check_can_be_switched_off | 1 | 1 |
| test_trim_prediction_follows_speed_and_tank_volume | 1 | 1 |
| test_a_gust_does_not_open_the_gate | 1 | 1 |
| test_refusal_clears_when_the_trim_is_right | 1 | 1 |
| test_reflex_parameter_is_the_surface_angle_at_servo_trim | 1 | 1 |
| test_trim_carried_by_the_firmware_integrator_is_refused | 1 | 1 |
| test_firmware_trim_tolerance | 2 | 2 |
| test_integrator_limits_follow_the_state | 1 | 1 |
| test_integrator_limits_are_restored_on_a_guard | 1 | 1 |
| test_integrator_limits_are_restored_on_a_script_error | 1 | 1 |
| test_a_tuned_integrator_limit_is_put_back_as_found | 1 | 1 |
| test_integrator_limit_found_at_zero_is_repaired_at_start | 1 | 1 |
| test_hold_switched_off_leaves_the_firmware_alone | 1 | 1 |
| test_dead_script_leaves_the_limit_at_zero_until_the_next_start | 1 | 1 |

### `test_fc_outputs.py`

| test | cases | passed |
|---|---|---|
| test_roll_piston_pwm_follows_the_crank_geometry | 6 | 6 |
| test_test_positions_respect_the_end_stops | 1 | 1 |
| test_pitch_piston_slew_limit | 1 | 1 |
| test_roll_piston_slew_limit_when_set | 1 | 1 |
| test_pitch_piston_never_passes_the_end_stop_setting | 1 | 1 |
| test_software_stop_is_the_smaller_of_limit_and_stop | 1 | 1 |
| test_roll_piston_limit | 1 | 1 |
| test_reversed_piston_servo | 1 | 1 |
| test_liquid_roll_leaves_pitch_to_the_firmware | 1 | 1 |
| test_lateral_trim_is_captured | 1 | 1 |
| test_liquid_full_freezes_the_elevons_at_the_captured_trim | 1 | 1 |
| test_sas_is_off_by_default_and_limited_when_on | 1 | 1 |
| test_throttle_in_liquid_full_is_bounded_and_slew_limited | 1 | 1 |
| test_outputs_stay_inside_servo_limits | 1 | 1 |
| test_roll_law_signs | 1 | 1 |
| test_bank_target_is_limited | 1 | 1 |
| test_pitch_law_signs | 1 | 1 |
| test_throttle_law_signs | 1 | 1 |
| test_script_function_outputs_keep_the_last_value_when_the_script_stops | 1 | 1 |
| test_watchdog_functions_centre_the_pistons_and_stop_the_pump | 1 | 1 |

### `test_fc_spray.py`

| test | cases | passed |
|---|---|---|
| test_spray_low_runs_the_pump_at_the_nominal_flow | 1 | 1 |
| test_each_condition_alone_stops_the_pump | 13 | 13 |
| test_spray_demo_only_in_a_liquid_state_inside_its_window | 1 | 1 |
| test_spray_demo_wind_limit | 1 | 1 |
| test_spray_low_has_no_wind_limit_but_checks_the_drift | 1 | 1 |
| test_zone_edge_uses_radius_minus_margin | 1 | 1 |
| test_pump_stops_before_the_aircraft_leaves_the_zone | 1 | 1 |
| test_predicted_drift_counts_against_the_zone | 1 | 1 |
| test_zone_centre_precision_of_a_32_bit_parameter | 1 | 1 |
| test_remaining_volume_is_the_integral_of_the_commanded_flow | 1 | 1 |
| test_pump_stops_at_the_estimated_empty_point | 1 | 1 |
| test_arming_starts_a_new_flight_with_a_full_tank | 1 | 1 |
| test_flow_proportional_to_ground_speed_when_selected | 1 | 1 |
| test_dump_runs_at_full_rate_past_the_estimated_empty_point | 1 | 1 |
| test_dump_stops | 4 | 4 |
| test_dump_is_an_elevon_state_function | 1 | 1 |
| test_spray_messages | 1 | 1 |

### `test_fc_params.py`

| test | cases | passed |
|---|---|---|
| test_generated_files_are_up_to_date | 1 | 1 |
| test_parameter_tables_respect_the_firmware_limits | 1 | 1 |
| test_every_parameter_the_script_reads_exists_and_every_parameter_is_read | 1 | 1 |
| test_defaults_come_from_the_yaml | 1 | 1 |
| test_guard_speed_is_1_25_times_the_stall_speed | 1 | 1 |
| test_every_firmware_parameter_is_in_the_api_notes | 1 | 1 |
| test_every_binding_the_script_calls_is_in_the_api_notes | 1 | 1 |
| test_script_uses_only_what_the_firmware_sandbox_offers | 1 | 1 |
| test_board_meets_the_required_spec | 2 | 2 |
| test_board_files_differ_only_where_the_boards_differ | 1 | 1 |
| test_i2c_addresses_do_not_clash | 1 | 1 |
| test_airspeed_sensor_is_mandatory_in_the_parameter_files | 1 | 1 |
| test_bungee_launch_parameters_follow_the_s14_result | 1 | 1 |
| test_stored_parameter_values_survive_a_restart | 1 | 1 |
| test_parameter_change_is_picked_up_within_a_second | 1 | 1 |
| test_output_moved_to_another_servo_number_is_found | 1 | 1 |
| test_instructions_per_cycle_are_far_below_the_limit | 1 | 1 |
| test_memory_use_is_below_the_script_heap | 1 | 1 |

### `test_fc_lua_in_loop.py`

| test | cases | passed |
|---|---|---|
| test_lua_script_meets_r01_in_the_simulation | 1 | 1 |
| test_lua_script_and_simulation_controller_agree | 1 | 1 |
| test_liquid_roll_capture_with_the_lua_script | 1 | 1 |
| test_guard_in_the_loop_returns_the_elevons_within_r07 | 1 | 1 |
| test_flight_log_overlay_on_the_matching_scenario | 1 | 1 |
| test_overlay_tool_reports_missing_columns | 1 | 1 |

