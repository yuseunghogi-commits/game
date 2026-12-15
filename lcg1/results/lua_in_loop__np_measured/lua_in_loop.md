# Lua-in-the-loop: fc/lcg1.lua in the 6-DOF simulation

Configuration variant: `np_measured`.  Model outputs based on the estimates in `config/lcg1.yaml` — not measurements.

The Lua script flies the simulation through the mock firmware (see the module text of `fc/tests/lua_in_loop.py`). The FBWA stand-in is the simulation's elevon controller, not ArduPlane: hand-back sizes show the mechanism only.

## Bank capture (R-01 limits: overshoot <= 20 %, settle <= 6 s) — Lua within limits: True

| controller | state | airspeed_mps | overshoot_pct | settle_s | rise90_s | airspeed_dev_mps | altitude_dev_m | stayed_in_state | guard |
|---|---|---|---|---|---|---|---|---|---|
| python | LIQUID_ROLL | 16.5 | 2.32 | 2.1 | 2 | 0.0768 | 0.208 | yes | 0 |
| lua | LIQUID_ROLL | 16.5 | 2.46 | 2.05 | 2 | 0.0763 | 0.209 | yes | 0 |
| python | LIQUID_ROLL | 17.5 | 2.08 | 2.15 | 2.05 | 0.0644 | 0.187 | yes | 0 |
| lua | LIQUID_ROLL | 17.5 | 2.64 | 2.1 | 2.05 | 0.0647 | 0.191 | yes | 0 |
| python | LIQUID_ROLL | 18.5 | 1.89 | 2.2 | 2.1 | 0.0552 | 0.169 | yes | 0 |
| lua | LIQUID_ROLL | 18.5 | 1.78 | 2.2 | 2.1 | 0.0538 | 0.171 | yes | 0 |
| python | LIQUID_FULL | 16.5 | 2.35 | 2.1 | 2 | 0.132 | 0.179 | yes | 0 |
| lua | LIQUID_FULL | 16.5 | 2.34 | 2.1 | 2 | 0.119 | 0.166 | yes | 0 |
| python | LIQUID_FULL | 17.5 | 2.12 | 2.15 | 2.05 | 0.148 | 0.197 | yes | 0 |
| lua | LIQUID_FULL | 17.5 | 2.02 | 2.15 | 2.05 | 0.133 | 0.179 | yes | 0 |
| python | LIQUID_FULL | 18.5 | 1.96 | 2.2 | 2.1 | 0.163 | 0.219 | yes | 0 |
| lua | LIQUID_FULL | 18.5 | 2.03 | 2.2 | 2.1 | 0.169 | 0.202 | yes | 0 |

## 360 deg turn in LIQUID_FULL — Lua completes it in a liquid state: True

| controller | turbulence | completed_360 | bank_err_settled_deg | airspeed_err_max_mps | altitude_err_max_m | liquid_throughout | guard |
|---|---|---|---|---|---|---|---|
| python | no | yes | 0.489 | 0.134 | 0.197 | yes | 0 |
| lua | no | yes | 0.479 | 0.12 | 0.179 | yes | 0 |
| python | yes | yes | 1.73 | 0.708 | 2.62 | yes | 0 |
| lua | yes | yes | 1.75 | 0.694 | 2.46 | yes | 0 |

## Hand-back of the elevons to FBWA

The turn continues after the hand-back, so some pitch and bank movement is the turn itself; compare the three controllers.

| controller | hand_back | liquid_s | in_liquid_full_until_then | elevator_step_deg | aileron_step_deg | pitch_excursion_deg | bank_excursion_deg | altitude_loss_m | altitude_gain_m | load_factor_min | load_factor_max | airspeed_min_mps | airspeed_max_mps |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| python | switch | 60 | yes | 0.772 | 0.166 | 0.282 | 0.201 | 0.116 | 0.0216 | 1.07 | 1.11 | 17.5 | 17.5 |
| lua | switch | 60 | yes | 0.749 | 0.285 | 0.286 | 0.103 | 0.123 | 0.0299 | 1.07 | 1.11 | 17.4 | 17.5 |
| lua_free | switch | 60 | yes | 4.15 | 2.77 | 3.27 | 6.17 | 0.00643 | 0.846 | 0.941 | 1.43 | 17.2 | 17.7 |
| python | guard | 60 | yes | 0.78 | 0.16 | 0.279 | 0.203 | 0.117 | 0.0217 | 1.05 | 1.11 | 17.5 | 17.5 |
| lua | guard | 60 | yes | 0.75 | 0.276 | 0.289 | 0.101 | 0.123 | 0.03 | 1.05 | 1.11 | 17.4 | 17.5 |
| lua_free | guard | 60 | yes | 4.47 | 2.78 | 3.26 | 6.18 | 0.00793 | 0.846 | 0.931 | 1.43 | 17.2 | 17.7 |
| python | switch | 180 | yes | 0.766 | 0.182 | 0.3 | 0.169 | 0.127 | 0.000511 | 1.07 | 1.11 | 17.5 | 17.5 |
| lua | switch | 180 | yes | 0.761 | 0.303 | 0.316 | 0.135 | 0.117 | 0.0477 | 1.07 | 1.11 | 17.4 | 17.5 |
| lua_free | switch | 180 | yes | 4.47 | 2.74 | 3.55 | 6.15 | 0.00676 | 0.925 | 0.944 | 1.46 | 17.1 | 17.7 |

Largest elevator step in the first 0.5 s: integrators held 0.76 deg, left running 4.47 deg.  Largest altitude loss: held 0.1 m, left running 0.0 m.

Files: `bank_capture.csv`, `turn.csv`, `hand_back.csv`, `hand_back.png`.

