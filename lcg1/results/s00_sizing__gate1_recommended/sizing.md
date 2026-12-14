# S0 sizing re-check

Configuration variant: `gate1_recommended` — aero backend: `asb`.
Work-order values are first-pass estimates; recomputed values are model outputs, not measurements.

## Section 3 table

| parameter | unit | work_order | recomputed | note |
|---|---|---|---|---|
| Span | m | 1.2 | 1.2 |  |
| Mean chord | m | 0.21 | 0.21 |  |
| Wing area | m2 | 0.252 | 0.252 |  |
| Mean aerodynamic chord | m | — | 0.2157 | tapered, swept planform (work order used the mean chord) |
| Aspect ratio | - | — | 5.714 |  |
| Take-off mass, 150 mL spray | g | 1872 | 1815 | work-order budget omits the liquid filling the lines; tube mass recomputed from geometry |
| Take-off mass, 200 mL spray | g | 1922 | 1865 |  |
| Mass with empty spray tank | g | 1722 | 1665 |  |
| Identified mass risks (not included above) | g | — | 55 | motor_prop +25 g; roll_loop.unit +30 g |
| Wing loading, 150 mL | g/dm2 | 74 | 72.02 |  |
| C_Lmax | - | 1 | 0.8916 | elevon-trimmed (elevon -9.6 deg at stall); clean wing 0.97 |
| Stall speed, 150 mL | m/s | 10.9 | 11.38 |  |
| Stall speed, 200 mL | m/s | — | 11.54 |  |
| Guard speed 1.25 V_stall, 200 mL | m/s | — | 14.42 | compare with the 16-18 m/s cruise band and the +-1.5 m/s tolerance of R-03 |
| Roll cell arm | m | 0.42 | 0.42 |  |
| Max liquid roll moment (cells only, 1 g) | N.m | 0.41 | 0.2471 | = rho V_c g arm |
| Max liquid roll moment incl. parasitic shift | N.m | — | 0.2589 | syringe liquid and carriage add +4.8 % |
| Elevon roll derivative C_l_delta_a | 1/rad | 0.2 | 0.2659 | VLM (asb) x effectiveness 0.8 |
| Roll damping C_lp | - | -0.45 | -0.4382 | VLM |
| Elevon roll moment @16 m/s | N.m | 2.48 | 3.301 |  |
| Elevon roll moment @18 m/s | N.m | 3.14 | 4.157 |  |
| Steady liquid roll rate @16 m/s | deg/s | 29.5 | 19.04 |  |
| pb/2V @16 m/s | - | 0.019 | 0.01246 |  |
| Time for 30 deg bank at steady rate | s | 1 | 1.576 |  |
| Liquid / elevon roll moment @16 m/s | % | 16.53 | 7.844 |  |
| D-09 ratio elevon/liquid at 1.2 V_stall (1 g) | - | — | 9.628 | at 13.8 m/s; 6.7 at n = 1.44; requirement >= 3 |
| Roll syringe stroke | mm | 124 | 74.6 |  |
| Roll line length (each) | m | 0.55 | 0.5534 |  |
| Liquid filling the roll lines | g | 0 | 55.64 | missing from the work-order budget |
| Carriage force, 1.0 s constant-speed stroke | N | 25 | 13.98 |  |
| Carriage force, 0.7 s constant-speed stroke | N | 33 | 19.69 |  |
| Mechanical power, 0.7 s stroke | W | — | 2.099 | servo class mini_9kg peak output 1.9 W |
| Roll servo lever arm | mm | 72 | 43.07 |  |
| Roll servo torque, 1.0 s stroke | N.m | 1.8 | 0.602 |  |
| Full-travel time, servo class mini_9kg | s | 0.7 | 0.8546 | servo at full effort through the lever; generic class data (TODO-VERIFY) |
| Suction-side minimum absolute pressure | kPa | — | 81.11 | vapour pressure 2.3 kPa -> no cavitation; check tube collapse |
| Pitch-loop CG travel | +-mm | 5.6 | 4.956 |  |
| Pitch-loop CG travel | +-% MAC | 2.7 | 2.298 |  |
| Static margin, pistons centred | % MAC | 9 | 8.503 | neutral point +2.9 mm from ARP (wing -0.5 mm, pod estimate +3.4 mm) |
| Static margin window (pitch travel only) | % MAC | 6.3 .. 11.7 | 6.2 .. 10.8 |  |
| Pitch full-travel time, servo class mini_9kg | s | — | 0.8014 | with the 0.8 s software slew limit; 0.59 s at full effort |
| Pitch loop suction-side minimum absolute pressure | kPa | — | 49.73 | line limit 40 kPa; without the slew limit 25 kPa (tube collapse / degassing risk) |
| Spray duration, 200 mL | s | 40 | 40 |  |
| Spray track, 200 mL @16 m/s | m | 640 | 640 |  |
| Deposition @16 m/s | mL/m | 0.31 | 0.3125 |  |
| Static thrust (generic motor/prop model) | N | — | 13.02 | 21 A, 310 W; TODO-VERIFY with real data |
| Static thrust / weight at the mass cap | - | 0.6 | 0.681 | requirement >= 0.6 |
| Cruise current @17 m/s | A | — | 4.021 | L/D 10.4; about 24 min on 80 % of the pack |
| Effective C_m0 at zero elevon (about the neutral point) | - | 0.02 | 0.002413 | airfoil section moment + washout; section data are NeuralFoil estimates (TODO-VERIFY) |
| Trim speed range with C_m0 = 0.02 (work-order check) | m/s | 19 .. 26 | 19.4 .. 26.4 | reproduces the work-order observation |
| Elevon trim for 17 m/s, pitch piston centred | deg | — | -4.138 | trailing edge up negative; frozen at this value in LIQUID_FULL (D-08) |
| LIQUID_FULL trim speed, pitch piston full aft / centre / full forward | m/s | — | 14.4 / 17.0 / 19.2 | elevons frozen; the pitch loop moves trim speed by changing static margin |
| Pitch piston position where trim speed = guard speed | - | — | n/a | n/a: the trim speed stays above the guard speed over the whole pitch travel (no margin at full aft) |
| Max trim C_L in LIQUID_FULL (piston full aft) | - | — | 0.5523 | below C_Lmax 0.89: the wing cannot be stalled statically with frozen elevons |

## Mass budget (150 mL spray), g

| item | work_order_g | recomputed_g | note |
|---|---|---|---|
| airframe | 602 | 602 |  |
| motor_prop | 75 | 75 |  |
| esc | 35 | 35 |  |
| battery | 220 | 220 |  |
| fc | 30 | 30 |  |
| avionics | 55 | 55 |  |
| elevon_servos | 28 | 28 |  |
| roll_unit_dry | 176 | 101.8 |  |
| pitch_unit_dry | 61 | 61 |  |
| cells_tubing | 45 | 66.064 |  |
| roll_liquid | 200 | 130 | plus 55.6 g filling the lines (next row) |
| roll_liquid_lines | 0 | 55.636 | not in the work-order budget |
| pitch_liquid | 60 | 55 | plus 15.3 g filling the lines (next row) |
| pitch_liquid_lines | 0 | 15.315 | not in the work-order budget |
| spray_hardware | 90 | 90 |  |
| spray_water | 150 | 150 |  |
| wiring_misc | 45 | 45 |  |
| TOTAL | 1872 | 1814.8 |  |

## Checks

- R-08 mass, full tank: 1865 g vs cap 1950 g -> PASS (margin +85 g; identified risks 55 g -> PASS with risks)
- D-09 authority ratio at 1.2 V_stall: 9.63 (1 g), 6.69 (n = 1.44) vs >= 3 -> PASS
- Thrust/weight at the cap: 0.68 vs >= 0.6 -> PASS
- R-05 (see S1): nominal corners PASS

## Balance

- CG target x = 21.2 mm (static margin 8.5 %), current x = 21.2 mm (static margin 8.50 %).
- battery station required: x = 254.3 mm (YAML: 254.4 mm).
