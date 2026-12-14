# S1 trim map

Configuration variant: `wo_baseline`.  Elevon reference trim (v_ref = 17.0 m/s, pistons centred, nominal spray fill): **-4.88 deg**.

- Pitch end stops set to 35 % of the stroke each way (`pitch_loop.end_stop`, state `as_built`; all results below are between these stops).
- LIQUID_FULL trim speed, pitch piston on the aft stop / centre / on the forward stop: 16.1 / 17.0 / 17.8 m/s (guard 15.0 m/s, stall 12.0 m/s on the trimmed C_Lmax 0.89 basis; liquid-mode band 16.0-18.0 m/s).
- Trim-speed margin to the airspeed guard with the pitch piston full aft: +0.43 m/s at spray fill 0 mL (worst fill and roll piston position; negative = the static trim speed at the aft stop is below the guard speed, so the airspeed loop must not sit on that stop).
- Static margin over all corners: 8.04 .. 9.96 % MAC (allowed 5 .. 12 %) -> PASS.
- Lateral CG authority of the roll loop: +-21.7 mm.

## R-05 with spray-bag position error

| bag error [mm] | SM min [%] | SM max [%] | SM ok | lateral offset [mm] | share of roll authority [%] | lateral ok |
|---|---|---|---|---|---|---|
| 0 | 8.042 | 9.958 | yes | 1.423e-15 | 6.56e-15 | yes |
| 5 | 7.909 | 10.09 | yes | 0.4928 | 2.273 | yes |
| 10 | 7.68 | 10.32 | yes | 0.9857 | 4.545 | yes |
| 20 | 7.223 | 10.78 | yes | 1.971 | 9.091 | yes |

Files: `trim_map.csv` (full grid), `corners.csv` (27 distinct corners), `r05.json`, `trim_map.png`, `trim_elevon_and_roll.png`.
