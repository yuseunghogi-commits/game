# S1 trim map

Configuration variant: `np_measured`.  Elevon reference trim (v_ref = 17.5 m/s, pistons centred, nominal spray fill): **-4.12 deg**.

- Pitch end stops set to 100 % of the stroke each way (`pitch_loop.end_stop`, state `np_measured`; all results below are between these stops).
- LIQUID_FULL trim speed, pitch piston on the aft stop / centre / on the forward stop: 15.0 / 17.5 / 19.7 m/s (guard 14.4 m/s, stall 11.6 m/s on the trimmed C_Lmax 0.89 basis; liquid-mode band 16.5-18.5 m/s).
- Trim-speed margin to the airspeed guard with the pitch piston full aft: -0.02 m/s at spray fill 0 mL (worst fill and roll piston position; negative = the static trim speed at the aft stop is below the guard speed, so the airspeed loop must not sit on that stop).
- Static margin over all corners: 6.12 .. 10.88 % MAC (allowed 5 .. 12 %) -> PASS.
- Lateral CG authority of the roll loop: +-14.1 mm.

## R-05 with spray-bag position error

| bag error [mm] | SM min [%] | SM max [%] | SM ok | lateral offset [mm] | share of roll authority [%] | lateral ok |
|---|---|---|---|---|---|---|
| 0 | 6.122 | 10.88 | yes | 1.483e-15 | 1.05e-14 | yes |
| 5 | 6.122 | 10.88 | yes | 0.3075 | 2.178 | yes |
| 10 | 5.983 | 11.02 | yes | 0.615 | 4.356 | yes |
| 20 | 5.698 | 11.3 | yes | 1.23 | 8.712 | yes |

Files: `trim_map.csv` (full grid), `corners.csv` (18 distinct corners), `r05.json`, `trim_map.png`, `trim_elevon_and_roll.png`.
