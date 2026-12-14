# S2 — size of the internal-motion terms (work order section 5.3)

Configuration variant: `baseline`.  Model outputs based on the estimates in `config/lcg1.yaml` — not measurements.

Nominal LIQUID_FULL bank step (right, v_ref).  Peak values after the bank command:

| term | peak | unit | share_of_steering_moment_pct |
|---|---|---|---|
| steering moment M g y_cg (roll) | 0.232 | N.m | 100 |
| J_dot * omega (roll) | 0.000294 | N.m | 0.127 |
| J_dot * omega (all axes) | 0.00111 | N.m | 0.477 |
| omega x h_rel, liquid + carriage | 0.000818 | N.m | 0.353 |
| omega x h_rel, propeller | 0.0152 | N.m | 6.56 |
| h_rel_dot, liquid + carriage | 0.17 | N.m | 73.3 |
| h_rel_dot, propeller spin-up (roll) | 0.000933 | N.m | 0.403 |
| Coriolis force 2 omega x S_dot [N] | 0.0272 | N | — |
| relative-acceleration force S_ddot [N] | 1.59 | N | — |
| moment of S_ddot about the CG (r_c x S_ddot) | 0.0449 | N.m | 19.4 |

Response with individual terms switched off (difference to the full model):

| model | overshoot_pct | settle_s | max_bank_difference_deg | max_pitch_piston_difference | max_airspeed_difference_mps |
|---|---|---|---|---|---|
| all terms (reference) | 2.13 | 2.1 | 0 | 0 | 0 |
| without S_dot, S_ddot (reaction forces) | 2.86 | 2.1 | 0.391 | 0.0189 | 0.0223 |
| without J_dot | 2.14 | 2.1 | 0.00713 | 0.0182 | 0.00402 |
| without h_rel_dot | 2.23 | 2.1 | 0.115 | 0.0208 | 0.0113 |
| without propeller angular momentum | 1.7 | 2.1 | 0.129 | 0.123 | 0.187 |
| without any internal term | 1.78 | 2.1 | 0.113 | 0.124 | 0.185 |

Reading: the inertia-rate term and the gyroscopic term of the moving liquid stay below 0.48 % of the steering moment. The relative-acceleration terms (S_ddot, h_rel_dot of the liquid) reach 73 % of it, but only for the few hundredths of a second in which a piston accelerates; switching any of the liquid terms off changes the bank response by at most 0.39 deg. The propeller is different: its spin-up torque reaches 0 % of the steering moment when the throttle moves, and without its angular momentum the pitch piston sits 0.12 of its travel elsewhere in the turn. None of the terms is dropped from the model; the propeller terms are the ones that matter for the controller (turn feed-forward, control.pitch.gyro_ff).

