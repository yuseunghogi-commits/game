# S2 — size of the internal-motion terms (work order section 5.3)

Configuration variant: `baseline`.  Model outputs based on the estimates in `config/lcg1.yaml` — not measurements.

Nominal LIQUID_FULL bank step (right, v_ref).  Peak values after the bank command:

| term | peak | unit | share_of_steering_moment_pct |
|---|---|---|---|
| steering moment M g y_cg (roll) | 0.235 | N.m | 100 |
| J_dot * omega (roll) | 0.00075 | N.m | 0.32 |
| J_dot * omega (all axes) | 0.00108 | N.m | 0.46 |
| omega x h_rel, liquid + carriage | 0.000909 | N.m | 0.387 |
| omega x h_rel, propeller | 0.0151 | N.m | 6.43 |
| h_rel_dot, liquid + carriage | 0.341 | N.m | 145 |
| h_rel_dot, propeller spin-up (roll) | 0.00302 | N.m | 1.29 |
| Coriolis force 2 omega x S_dot [N] | 0.0306 | N | — |
| relative-acceleration force S_ddot [N] | 1.63 | N | — |
| moment of S_ddot about the CG (r_c x S_ddot) | 0.0406 | N.m | 17.3 |

Response with individual terms switched off (difference to the full model):

| model | overshoot_pct | settle_s | max_bank_difference_deg | max_pitch_piston_difference | max_airspeed_difference_mps |
|---|---|---|---|---|---|
| all terms (reference) | 1.85 | 2.15 | 0 | 0 | 0 |
| without S_dot, S_ddot (reaction forces) | 2.39 | 2.1 | 0.288 | 0.00693 | 0.0299 |
| without J_dot | 1.85 | 2.15 | 0.0382 | 0.0181 | 0.00483 |
| without h_rel_dot | 1.77 | 2.15 | 0.171 | 0.0102 | 0.00549 |
| without propeller angular momentum | 1.46 | 2.15 | 0.149 | 0.0511 | 0.409 |
| without any internal term | 1.54 | 2.15 | 0.135 | 0.0461 | 0.407 |

Reading: the inertia-rate term and the gyroscopic term of the moving liquid stay below 0.46 % of the steering moment. The relative-acceleration terms (S_ddot, h_rel_dot of the liquid) reach 145 % of it, but only for the few hundredths of a second in which a piston accelerates; switching any of the liquid terms off changes the bank response by at most 0.29 deg. The propeller is different: its spin-up torque reaches 1 % of the steering moment when the throttle moves, and without its angular momentum the pitch piston sits 0.05 of its travel elsewhere in the turn. None of the terms is dropped from the model; the propeller terms are the ones that matter for the controller (turn feed-forward, control.pitch.gyro_ff).

