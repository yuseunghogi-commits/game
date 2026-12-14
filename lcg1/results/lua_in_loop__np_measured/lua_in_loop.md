# Lua-in-the-loop: fc/lcg1.lua in the 6-DOF simulation

Configuration variant: `np_measured`.  Model outputs based on the estimates in `config/lcg1.yaml` — not measurements.

The Lua script flies the simulation through the mock firmware (see the module text of `fc/tests/lua_in_loop.py`). The FBWA stand-in is the simulation's elevon controller, not ArduPlane: hand-back sizes show the mechanism only.

## Bank capture (R-01 limits: overshoot <= 20 %, settle <= 6 s) — Lua within limits: True

| controller | state | airspeed_mps | overshoot_pct | settle_s | rise90_s | airspeed_dev_mps | altitude_dev_m | stayed_in_state | guard |
|---|---|---|---|---|---|---|---|---|---|
| python | LIQUID_ROLL | 16 | 2.3 | 2.1 | 2 | 0.077 | 0.21 | yes | 0 |
| lua | LIQUID_ROLL | 16 | 2.5 | 2.1 | 2 | 0.076 | 0.21 | yes | 0 |
| python | LIQUID_ROLL | 18 | 2.1 | 2.2 | 2.1 | 0.064 | 0.19 | yes | 0 |
| lua | LIQUID_ROLL | 18 | 2.6 | 2.1 | 2.1 | 0.065 | 0.19 | yes | 0 |
| python | LIQUID_ROLL | 18 | 1.9 | 2.2 | 2.1 | 0.055 | 0.17 | yes | 0 |
| lua | LIQUID_ROLL | 18 | 1.8 | 2.2 | 2.1 | 0.054 | 0.17 | yes | 0 |
| python | LIQUID_FULL | 16 | 2.4 | 2.1 | 2 | 0.13 | 0.18 | yes | 0 |
| lua | LIQUID_FULL | 16 | 2.3 | 2.1 | 2 | 0.12 | 0.17 | yes | 0 |
| python | LIQUID_FULL | 18 | 2.1 | 2.2 | 2.1 | 0.15 | 0.2 | yes | 0 |
| lua | LIQUID_FULL | 18 | 2 | 2.2 | 2.1 | 0.13 | 0.18 | yes | 0 |
| python | LIQUID_FULL | 18 | 2 | 2.2 | 2.1 | 0.16 | 0.22 | yes | 0 |
| lua | LIQUID_FULL | 18 | 2 | 2.2 | 2.1 | 0.17 | 0.2 | yes | 0 |

## 360 deg turn in LIQUID_FULL — Lua completes it in a liquid state: True

| controller | turbulence | completed_360 | bank_err_settled_deg | airspeed_err_max_mps | altitude_err_max_m | liquid_throughout | guard |
|---|---|---|---|---|---|---|---|
| python | no | yes | 0.49 | 0.13 | 0.2 | yes | 0 |
| lua | no | yes | 0.48 | 0.12 | 0.18 | yes | 0 |
| python | yes | yes | 1.7 | 0.71 | 2.6 | yes | 0 |
| lua | yes | yes | 1.7 | 0.69 | 2.5 | yes | 0 |

## Hand-back of the elevons to FBWA

The turn continues after the hand-back, so some pitch and bank movement is the turn itself; compare the three controllers.

| controller | hand_back | liquid_s | in_liquid_full_until_then | elevator_step_deg | aileron_step_deg | pitch_excursion_deg | bank_excursion_deg | altitude_loss_m | altitude_gain_m | load_factor_min | load_factor_max | airspeed_min_mps | airspeed_max_mps |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| python | switch | 60 | yes | 0.77 | 0.17 | 0.28 | 0.2 | 0.12 | 0.022 | 1.1 | 1.1 | 17 | 18 |
| lua | switch | 60 | yes | 0.75 | 0.29 | 0.29 | 0.1 | 0.12 | 0.03 | 1.1 | 1.1 | 17 | 18 |
| lua_free | switch | 60 | yes | 4.1 | 2.8 | 3.3 | 6.2 | 0.0064 | 0.85 | 0.94 | 1.4 | 17 | 18 |
| python | guard | 60 | yes | 0.78 | 0.16 | 0.28 | 0.2 | 0.12 | 0.022 | 1.1 | 1.1 | 17 | 18 |
| lua | guard | 60 | yes | 0.75 | 0.28 | 0.29 | 0.1 | 0.12 | 0.03 | 1.1 | 1.1 | 17 | 18 |
| lua_free | guard | 60 | yes | 4.5 | 2.8 | 3.3 | 6.2 | 0.0079 | 0.85 | 0.93 | 1.4 | 17 | 18 |
| python | switch | 1.8e+02 | yes | 0.77 | 0.18 | 0.3 | 0.17 | 0.13 | 0.00051 | 1.1 | 1.1 | 17 | 18 |
| lua | switch | 1.8e+02 | yes | 0.76 | 0.3 | 0.32 | 0.13 | 0.12 | 0.048 | 1.1 | 1.1 | 17 | 18 |
| lua_free | switch | 1.8e+02 | yes | 4.5 | 2.7 | 3.5 | 6.1 | 0.0068 | 0.93 | 0.94 | 1.5 | 17 | 18 |

Largest elevator step in the first 0.5 s: integrators held 0.76 deg, left running 4.47 deg.  Largest altitude loss: held 0.1 m, left running 0.0 m.

Files: `bank_capture.csv`, `turn.csv`, `hand_back.csv`, `hand_back.png`.

