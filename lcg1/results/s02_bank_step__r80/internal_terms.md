# S2 — size of the internal-motion terms (work order section 5.3)

Configuration variant: `r80`.  Model outputs based on the estimates in `config/lcg1.yaml` — not measurements.

Nominal LIQUID_FULL bank step (right, v_ref).  Peak values after the bank command:

| term | peak | unit | share_of_steering_moment_pct |
|---|---|---|---|
| steering moment M g y_cg (roll) | 0.31 | N.m | 100 |
| J_dot * omega (roll) | 0.000359 | N.m | 0.116 |
| J_dot * omega (all axes) | 0.00188 | N.m | 0.605 |
| omega x h_rel, liquid + carriage | 0.00139 | N.m | 0.448 |
| omega x h_rel, propeller | 0.0151 | N.m | 4.87 |
| h_rel_dot, liquid + carriage | 0.182 | N.m | 58.8 |
| h_rel_dot, propeller spin-up (roll) | 0.00117 | N.m | 0.377 |
| Coriolis force 2 omega x S_dot [N] | 0.0474 | N | — |
| relative-acceleration force S_ddot [N] | 1.88 | N | — |
| moment of S_ddot about the CG (r_c x S_ddot) | 0.0495 | N.m | 16 |

Response with individual terms switched off (difference to the full model):

| model | overshoot_pct | settle_s | max_bank_difference_deg | max_pitch_piston_difference | max_airspeed_difference_mps |
|---|---|---|---|---|---|
| all terms (reference) | 2.15 | 1.8 | 0 | 0 | 0 |
| without S_dot, S_ddot (reaction forces) | 2.46 | 1.8 | 0.235 | 0.00987 | 0.00818 |
| without J_dot | 2.17 | 1.8 | 0.043 | 0.0127 | 0.0183 |
| without h_rel_dot | 2.15 | 1.8 | 0.197 | 0.0134 | 0.0251 |
| without propeller angular momentum | 1.69 | 1.8 | 0.121 | 0.118 | 0.193 |
| without any internal term | 1.74 | 1.8 | 0.11 | 0.116 | 0.191 |

Reading: the inertia-rate term and the gyroscopic term of the moving liquid stay below 0.61 % of the steering moment. The relative-acceleration terms (S_ddot, h_rel_dot of the liquid) reach 59 % of it, but only for the few hundredths of a second in which a piston accelerates; switching any of the liquid terms off changes the bank response by at most 0.24 deg. The propeller is different: its spin-up torque reaches 0 % of the steering moment when the throttle moves, and without its angular momentum the pitch piston sits 0.12 of its travel elsewhere in the turn. None of the terms is dropped from the model; the propeller terms are the ones that matter for the controller (turn feed-forward, control.pitch.gyro_ff).

