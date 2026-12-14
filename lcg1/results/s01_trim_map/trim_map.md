# S1 trim map

Configuration variant: `baseline`.  Elevon reference trim (v_ref = 17.5 m/s, pistons centred, nominal spray fill): **-5.34 deg**.

- LIQUID_FULL trim speed, pitch piston aft / centre / forward: 15.1 / 17.5 / 19.6 m/s (guard 14.6 m/s, stall 11.7 m/s on the trimmed C_Lmax 0.88 basis; liquid-mode band 16.5-18.5 m/s).
- Trim-speed margin to the airspeed guard with the pitch piston full aft: -0.16 m/s at spray fill 0 mL (worst fill and roll piston position; negative = the static trim speed at the aft stop is below the guard speed, so the airspeed loop must not sit on that stop).
- Static margin over all corners: 6.15 .. 10.85 % MAC (allowed 5 .. 12 %) -> PASS.
- Lateral CG authority of the roll loop: +-13.9 mm.

## R-05 with spray-bag position error

| bag error [mm] | SM min [%] | SM max [%] | SM ok | lateral offset [mm] | share of roll authority [%] | lateral ok |
|---|---|---|---|---|---|---|
| 0 | 6.152 | 10.85 | yes | 1.464e-15 | 1.052e-14 | yes |
| 5 | 6.152 | 10.85 | yes | 0.3163 | 2.273 | yes |
| 10 | 6.007 | 10.99 | yes | 0.6326 | 4.545 | yes |
| 20 | 5.714 | 11.29 | yes | 1.265 | 9.091 | yes |

Files: `trim_map.csv` (full grid), `corners.csv` (18 distinct corners), `r05.json`, `trim_map.png`, `trim_elevon_and_roll.png`.
