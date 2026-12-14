# S1 trim map

Configuration variant: `r80`.  Elevon reference trim (v_ref = 17.5 m/s, pistons centred, nominal spray fill): **-5.48 deg**.

- LIQUID_FULL trim speed, pitch piston aft / centre / forward: 15.1 / 17.5 / 19.6 m/s (guard 14.8 m/s, stall 11.9 m/s on the trimmed C_Lmax 0.88 basis; liquid-mode band 16.5-18.5 m/s).
- Trim-speed margin to the airspeed guard with the pitch piston full aft: -0.16 m/s at spray fill 0 mL (worst fill and roll piston position; negative = the static trim speed at the aft stop is below the guard speed, so the airspeed loop must not sit on that stop).
- Static margin over all corners: 6.24 .. 10.76 % MAC (allowed 5 .. 12 %) -> PASS.
- Lateral CG authority of the roll loop: +-18.1 mm.

## R-05 with spray-bag position error

| bag error [mm] | SM min [%] | SM max [%] | SM ok | lateral offset [mm] | share of roll authority [%] | lateral ok |
|---|---|---|---|---|---|---|
| 0 | 6.238 | 10.76 | yes | 4.698e-16 | 2.598e-15 | yes |
| 5 | 6.235 | 10.76 | yes | 0.2569 | 1.42 | yes |
| 10 | 6.116 | 10.88 | yes | 0.5139 | 2.841 | yes |
| 20 | 5.878 | 11.12 | yes | 1.028 | 5.682 | yes |

Files: `trim_map.csv` (full grid), `corners.csv` (18 distinct corners), `r05.json`, `trim_map.png`, `trim_elevon_and_roll.png`.
