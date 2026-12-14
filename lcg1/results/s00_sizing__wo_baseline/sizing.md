# S0 sizing re-check

Configuration variant: `wo_baseline` — aero backend: `asb`.
Work-order values are first-pass estimates; recomputed values are model outputs, not measurements.

## Section 3 table

| parameter | unit | work_order | recomputed | note |
|---|---|---|---|---|
| Span | m | 1.2 | 1.2 |  |
| Mean chord | m | 0.21 | 0.21 |  |
| Wing area | m2 | 0.252 | 0.252 |  |
| Mean aerodynamic chord | m | — | 0.2157 | tapered, swept planform (work order used the mean chord) |
| Aspect ratio | - | — | 5.714 |  |
| Take-off mass, reference fill (150 mL spray) | g | 1872 | 1979 | work-order column: 150 mL; its budget omits the liquid filling the lines |
| Take-off mass, full tank (200 mL spray) | g | 1922 | 2029 | work-order column: 200 mL |
| Mass with empty spray tank | g | 1722 | 1829 |  |
| Identified mass risks (not included above) | g | — | 55 | motor_prop +25 g; roll_loop.unit +30 g |
| Wing loading, reference fill | g/dm2 | 74 | 78.53 |  |
| C_Lmax | - | 1 | 0.8858 | elevon-trimmed (elevon -10.2 deg at stall); clean wing 0.97 |
| Stall speed, reference fill | m/s | 10.9 | 11.89 | trimmed C_Lmax basis |
| Stall speed, full tank | m/s | — | 12.04 | trimmed C_Lmax basis |
| Guard speed 1.25 V_stall, full tank | m/s | — | 15.04 | liquid-mode band 16.0-18.0 m/s (v_ref 17.0); R-03 tolerance +-1.5 m/s |
| Roll cell arm | m | 0.42 | 0.42 |  |
| Max liquid roll moment (cells only, 1 g) | N.m | 0.41 | 0.4119 | = rho V_c g arm |
| Max liquid roll moment incl. parasitic shift | N.m | — | 0.4315 | syringe liquid and carriage add +4.8 % |
| Elevon roll derivative C_l_delta_a | 1/rad | 0.2 | 0.267 | VLM (asb) x effectiveness 0.8 |
| Roll damping C_lp | - | -0.45 | -0.4397 | VLM |
| Elevon roll moment @16 m/s | N.m | 2.48 | 3.315 |  |
| Elevon roll moment @18 m/s | N.m | 3.14 | 4.172 |  |
| Steady liquid roll rate @16 m/s | deg/s | 29.5 | 31.62 |  |
| pb/2V @16 m/s | - | 0.019 | 0.02069 |  |
| Time for 30 deg bank at steady rate | s | 1 | 0.9488 |  |
| Liquid / elevon roll moment @16 m/s | % | 16.53 | 13.02 |  |
| D-09 ratio elevon/liquid at 1.2 V_stall (1 g) | - | — | 6.301 | at 14.4 m/s; 4.4 at n = 1.44; requirement >= 3 |
| Roll syringe stroke | mm | 124 | 124.3 |  |
| Roll line length (each) | m | 0.55 | 0.5534 |  |
| Liquid filling the roll lines | g | 0 | 55.64 | missing from the work-order budget |
| Carriage force, 1.0 s constant-speed stroke | N | 25 | 23.66 |  |
| Carriage force, 0.7 s constant-speed stroke | N | 33 | 38.89 |  |
| Mechanical power, 0.7 s stroke | W | — | 6.908 | servo class std_35kg peak output 6.4 W |
| Roll servo lever arm | mm | 72 | 71.79 |  |
| Roll servo torque, 1.0 s stroke | N.m | 1.8 | 1.699 |  |
| Full-travel time, servo class std_35kg | s | 0.7 | 0.776 | servo at full effort through the lever; generic class data (TODO-VERIFY) |
| Suction-side minimum absolute pressure | kPa | — | 47.73 | vapour pressure 2.3 kPa -> no cavitation; check tube collapse |
| Pitch-loop CG travel | +-mm | 5.6 | 5.454 |  |
| Pitch-loop CG travel | +-% MAC | 2.7 | 2.528 |  |
| Static margin, pistons centred | % MAC | 9 | 9.001 | neutral point +2.9 mm from ARP (wing -0.5 mm, pod estimate +3.4 mm) |
| Static margin window (pitch travel only) | % MAC | 6.3 .. 11.7 | 6.5 .. 11.5 |  |
| Pitch full-travel time, servo class mini_9kg | s | — | 0.803 | with the 0.8 s software slew limit; 0.73 s at full effort |
| Pitch loop suction-side minimum absolute pressure | kPa | — | 52.08 | line limit 40 kPa; without the slew limit 40 kPa (tube collapse / degassing risk) |
| Spray duration, full tank (200 mL) | s | 40 | 40 | work-order column: 200 mL |
| Spray track, full tank @17.0 m/s | m | 640 | 680 | work-order column: 200 mL at 16 m/s |
| Deposition @17.0 m/s | mL/m | 0.31 | 0.2941 | work-order column: at 16 m/s |
| Static thrust (generic motor/prop model) | N | — | 13.02 | 21 A, 310 W; TODO-VERIFY with real data |
| Static thrust / weight at the mass cap | - | 0.6 | 0.681 | requirement >= 0.6 |
| Cruise current @17.0 m/s | A | — | 4.156 | L/D 10.8; about 23 min on 80 % of the pack |
| Effective C_m0 at zero elevon (about the neutral point) | - | 0.02 | 0.002413 | airfoil section moment + washout; section data are NeuralFoil estimates (TODO-VERIFY) |
| Trim speed range with C_m0 = 0.02 (work-order check) | m/s | 19 .. 26 | 19.4 .. 26.4 | reproduces the work-order observation |
| Elevon trim for 17.0 m/s, pitch piston centred | deg | — | -4.881 | trailing edge up negative; frozen at this value in LIQUID_FULL (D-08) |
| LIQUID_FULL trim speed, pitch piston full aft / centre / full forward | m/s | — | 14.4 / 17.0 / 19.3 | elevons frozen; the pitch loop moves trim speed by changing static margin |
| Pitch piston position where trim speed = guard speed | - | — | -0.7555 | aft travel beyond this is unusable in LIQUID_FULL (guard trips first) |
| Max trim C_L in LIQUID_FULL (piston full aft) | - | — | 0.6105 | below C_Lmax 0.89: the wing cannot be stalled statically with frozen elevons |

## Mass budget (150 mL spray), g

| item | work_order_g | recomputed_g | note |
|---|---|---|---|
| airframe | 602 | 602 |  |
| tip_fins | 0 | 0 | not in the work-order budget |
| launch_landing | 0 | 0 | not in the work-order budget |
| motor_prop | 75 | 75 |  |
| esc | 35 | 35 |  |
| battery | 220 | 220 |  |
| fc | 30 | 30 |  |
| avionics | 55 | 55 |  |
| position_sensors | 0 | 0 | not in the work-order budget |
| elevon_servos | 28 | 28 |  |
| roll_unit_dry | 176 | 176 |  |
| pitch_unit_dry | 61 | 61 |  |
| cells_tubing | 45 | 66.069 |  |
| roll_liquid | 200 | 210 |  |
| pitch_liquid | 60 | 65 |  |
| line_fill_liquid | 0 | 70.957 | not in the work-order budget |
| spray_hardware | 90 | 90 |  |
| spray_water | 150 | 150 |  |
| wiring_misc | 45 | 45 |  |
| TOTAL | 1872 | 1979 |  |

## Checks

- R-08 mass, full tank: 2029 g vs cap 1950 g -> FAIL (margin -79 g; identified risks 55 g -> FAIL with risks)
- D-09 authority ratio at 1.2 V_stall: 6.30 (1 g), 4.38 (n = 1.44) vs >= 3 -> PASS
- Thrust/weight at the cap: 0.68 vs >= 0.6 -> PASS
- R-05 (see S1): nominal corners PASS

## Configuration rules from the Gate-1 and Gate-2 decisions

- Work-order record configuration: tank sizes as written in the work order, no margin rule.
- LIQUID_FULL entry check (decision 6): tolerance 0.39 deg = min(static-margin reserve 1.03 deg, share of pitch-loop authority 0.26 deg); 1 mm of CG error = 0.28 deg of elevon trim; YAML value 0.35 deg.
- Directional stability about the CG at C_L 0.44: C_n_beta -0.0154 /rad (wing +0.0011, fins +0.0000, pod -0.0176) vs target 0.050 (decision 4; sizing sweep: S15).

## Balance

- CG target x = 22.3 mm (static margin 9.0 %), current x = 22.3 mm (static margin 9.00 %).
- battery station required: x = 273.8 mm (YAML: 273.8 mm).
