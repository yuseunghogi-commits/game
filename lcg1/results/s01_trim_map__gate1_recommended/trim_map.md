# S1 trim map

Configuration variant: `gate1_recommended`.  Elevon reference trim (v_ref = 17 m/s, pistons centred, nominal spray fill): **-4.14 deg**.

- LIQUID_FULL trim speed, pitch piston aft / centre / forward: 14.4 / 17.0 / 19.2 m/s (guard 14.4 m/s, stall 11.5 m/s).
- Static margin over all corners: 6.00 .. 11.01 % MAC (allowed 5 .. 12 %) -> PASS.
- Lateral CG authority of the roll loop: +-14.2 mm.

## R-05 with spray-bag position error

| bag error [mm] | SM min [%] | SM max [%] | SM ok | lateral offset [mm] | share of roll authority [%] | lateral ok |
|---|---|---|---|---|---|---|
| 0 | 5.997 | 11.01 | yes | 5.21e-16 | 3.68e-15 | yes |
| 5 | 5.997 | 11.01 | yes | 0.5362 | 3.788 | yes |
| 10 | 5.768 | 11.24 | yes | 1.072 | 7.576 | yes |
| 20 | 5.271 | 11.73 | yes | 2.145 | 15.15 | yes |

Files: `trim_map.csv` (full grid), `corners.csv` (27 corners), `r05.json`, `trim_map.png`, `trim_elevon_and_roll.png`.
