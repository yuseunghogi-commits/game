# S0 sizing re-check

Configuration variant: `r80` — aero backend: `asb`.
Work-order values are first-pass estimates; recomputed values are model outputs, not measurements.

## Section 3 table

| parameter | unit | work_order | recomputed | note |
|---|---|---|---|---|
| Span | m | 1.2 | 1.2 |  |
| Mean chord | m | 0.21 | 0.21 |  |
| Wing area | m2 | 0.252 | 0.252 |  |
| Mean aerodynamic chord | m | — | 0.2157 | tapered, swept planform (work order used the mean chord) |
| Aspect ratio | - | — | 5.714 |  |
| Take-off mass, reference fill (100 mL spray) | g | 1872 | 1946 | work-order column: 150 mL; its budget omits the liquid filling the lines |
| Take-off mass, full tank (100 mL spray) | g | 1922 | 1946 | work-order column: 200 mL |
| Mass with empty spray tank | g | 1722 | 1846 |  |
| Identified mass risks (not included above) | g | — | 25 | motor_prop +10 g; roll_loop.unit +15 g |
| Wing loading, reference fill | g/dm2 | 74 | 77.22 |  |
| C_Lmax | - | 1 | 0.879 | elevon-trimmed (elevon -10.9 deg at stall); clean wing 0.97 |
| Stall speed, reference fill | m/s | 10.9 | 11.85 | trimmed C_Lmax basis |
| Stall speed, full tank | m/s | — | 11.85 | trimmed C_Lmax basis |
| Guard speed 1.25 V_stall, full tank | m/s | — | 14.82 | liquid-mode band 16.5-18.5 m/s (v_ref 17.5); R-03 tolerance +-1.5 m/s |
| Roll cell arm | m | 0.42 | 0.42 |  |
| Max liquid roll moment (cells only, 1 g) | N.m | 0.41 | 0.3295 | = rho V_c g arm |
| Max liquid roll moment incl. parasitic shift | N.m | — | 0.3452 | syringe liquid and carriage add +4.8 % |
| Elevon roll derivative C_l_delta_a | 1/rad | 0.2 | 0.2669 | VLM (asb) x effectiveness 0.8 |
| Roll damping C_lp | - | -0.45 | -0.4397 | VLM |
| Elevon roll moment @16 m/s | N.m | 2.48 | 3.313 |  |
| Elevon roll moment @18 m/s | N.m | 3.14 | 4.171 |  |
| Steady liquid roll rate @16 m/s | deg/s | 29.5 | 25.29 |  |
| pb/2V @16 m/s | - | 0.019 | 0.01656 |  |
| Time for 30 deg bank at steady rate | s | 1 | 1.186 |  |
| Liquid / elevon roll moment @16 m/s | % | 16.53 | 10.42 |  |
| D-09 ratio elevon/liquid at 1.2 V_stall (1 g) | - | — | 7.637 | at 14.2 m/s; 5.3 at n = 1.44; requirement >= 3 |
| Roll syringe stroke | mm | 124 | 99.47 |  |
| Roll line length (each) | m | 0.55 | 0.4871 |  |
| Liquid filling the roll lines | g | 0 | 27.54 | missing from the work-order budget |
| Carriage force, 1.0 s constant-speed stroke | N | 25 | 41.59 |  |
| Carriage force, 0.7 s constant-speed stroke | N | 33 | 74.16 |  |
| Mechanical power, 0.7 s stroke | W | — | 10.54 | servo class std_35kg peak output 6.4 W |
| Roll servo lever arm | mm | 72 | 57.43 |  |
| Roll servo torque, 1.0 s stroke | N.m | 1.8 | 2.389 |  |
| Full-travel time, servo class std_35kg | s | 0.7 | 0.9242 | servo at full effort through the lever; generic class data (TODO-VERIFY) |
| Suction-side minimum absolute pressure | kPa | — | 40.24 | vapour pressure 2.3 kPa -> no cavitation; check tube collapse |
| Pitch-loop CG travel | +-mm | 5.6 | 4.622 |  |
| Pitch-loop CG travel | +-% MAC | 2.7 | 2.143 |  |
| Static margin, pistons centred | % MAC | 9 | 8.499 | neutral point +2.9 mm from ARP (wing -0.5 mm, pod estimate +3.4 mm) |
| Static margin window (pitch travel only) | % MAC | 6.3 .. 11.7 | 6.4 .. 10.6 |  |
| Pitch full-travel time, servo class mini_9kg | s | — | 0.8014 | with the 0.8 s software slew limit; 0.59 s at full effort |
| Pitch loop suction-side minimum absolute pressure | kPa | — | 49.73 | line limit 40 kPa; without the slew limit 25 kPa (tube collapse / degassing risk) |
| Spray duration, full tank (100 mL) | s | 40 | 20 | work-order column: 200 mL |
| Spray track, full tank @17.5 m/s | m | 640 | 350 | work-order column: 200 mL at 16 m/s |
| Deposition @17.5 m/s | mL/m | 0.31 | 0.2857 | work-order column: at 16 m/s |
| Static thrust (generic motor/prop model) | N | — | 13.02 | 21 A, 310 W; TODO-VERIFY with real data |
| Static thrust / weight at the mass cap | - | 0.6 | 0.681 | requirement >= 0.6 |
| Cruise current @17.5 m/s | A | — | 5.318 | L/D 8.0; about 18 min on 80 % of the pack |
| Effective C_m0 at zero elevon (about the neutral point) | - | 0.02 | -0.005718 | airfoil section moment + washout; section data are NeuralFoil estimates (TODO-VERIFY) |
| Trim speed range with C_m0 = 0.02 (work-order check) | m/s | 19 .. 26 | 19.4 .. 26.4 | reproduces the work-order observation |
| Elevon trim for 17.5 m/s, pitch piston centred | deg | — | -5.479 | trailing edge up negative; frozen at this value in LIQUID_FULL (D-08) |
| LIQUID_FULL trim speed, pitch piston full aft / centre / full forward | m/s | — | 15.1 / 17.5 / 19.6 | elevons frozen; the pitch loop moves trim speed by changing static margin |
| Pitch piston position where trim speed = guard speed | - | — | n/a | n/a: the trim speed stays above the guard speed over the whole pitch travel (no margin at full aft) |
| Max trim C_L in LIQUID_FULL (piston full aft) | - | — | 0.5404 | below C_Lmax 0.88: the wing cannot be stalled statically with frozen elevons |

## Mass budget (100 mL spray), g

| item | work_order_g | recomputed_g | note |
|---|---|---|---|
| airframe | 602 | 602 |  |
| tip_fins | 0 | 16.24 | not in the work-order budget |
| landing_gear | 0 | 79.749 | not in the work-order budget |
| motor_prop | 75 | 95 |  |
| esc | 35 | 35 |  |
| battery | 220 | 220 |  |
| fc | 30 | 30 |  |
| avionics | 55 | 61 |  |
| elevon_servos | 28 | 28 |  |
| roll_unit_dry | 176 | 157.9 |  |
| pitch_unit_dry | 61 | 61 |  |
| cells_tubing | 45 | 57.287 |  |
| roll_liquid | 200 | 170 |  |
| pitch_liquid | 60 | 55 |  |
| line_fill_liquid | 0 | 42.876 | not in the work-order budget |
| spray_hardware | 90 | 90 |  |
| spray_water | 150 | 100 |  |
| wiring_misc | 45 | 45 |  |
| TOTAL | 1872 | 1946.1 |  |

## Checks

- R-08 mass, full tank: 1946 g vs cap 1950 g -> PASS (margin +4 g; identified risks 25 g -> FAIL with risks)
- D-09 authority ratio at 1.2 V_stall: 7.64 (1 g), 5.30 (n = 1.44) vs >= 3 -> PASS
- Thrust/weight at the cap: 0.68 vs >= 0.6 -> PASS
- R-05 (see S1): nominal corners PASS

## Configuration rules from the Gate-1 decisions

- Margin to the cap with the landing gear and a full tank: +3.9 g vs the required 50 g -> the 50 g margin rule is NOT met (decision 3; a configuration can be within the cap and still not meet this rule).
- Spray capacity by the margin rule: 100 mL (NOT feasible at the minimum tank; margin with the minimum 100 mL tank +3.9 g); configured tank 100 mL.
- Landing gear layout: mass 79.7 g, drag C_D0 0.0101, propeller clearance 63 mm static / 12.7 mm at the bumper attitude (11.0 deg), tip-back margin 3.2 deg, nose load 10.2-12.8 %, overturn angle 61.2 deg -> static layout rules PASS (ground roll: S14).
- LIQUID_FULL entry check (decision 6): tolerance 0.59 deg = min(static-margin reserve 0.63 deg, share of pitch-loop authority 0.59 deg); 1 mm of CG error = 0.26 deg of elevon trim; YAML value 0.59 deg.
- Directional stability about the CG at C_L 0.40: C_n_beta +0.0529 /rad (wing +0.0010, fins +0.0618, pod -0.0176) vs target 0.050 (decision 4; sizing sweep: S15).

## Balance

- CG target x = 21.2 mm (static margin 8.5 %), current x = 21.2 mm (static margin 8.50 %).
- battery station required: x = 276.3 mm (YAML: 276.3 mm).
