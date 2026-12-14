# S0 sizing re-check

Configuration variant: `np_measured` — aero backend: `asb`.
Work-order values are first-pass estimates; recomputed values are model outputs, not measurements.

## Section 3 table

| parameter | unit | work_order | recomputed | note |
|---|---|---|---|---|
| Span | m | 1.2 | 1.2 |  |
| Mean chord | m | 0.21 | 0.21 |  |
| Wing area | m2 | 0.252 | 0.252 |  |
| Mean aerodynamic chord | m | — | 0.2157 | tapered, swept planform (work order used the mean chord) |
| Aspect ratio | - | — | 5.714 |  |
| Take-off mass, reference fill (115 mL spray) | g | 1872 | 1870 | work-order column: 150 mL; its budget omits the liquid filling the lines |
| Take-off mass, full tank (115 mL spray) | g | 1922 | 1870 | work-order column: 200 mL |
| Mass with empty spray tank | g | 1722 | 1755 |  |
| Identified mass risks (not included above) | g | — | 25 | motor_prop +10 g; roll_loop.unit +15 g |
| Wing loading, reference fill | g/dm2 | 74 | 74.21 |  |
| C_Lmax | - | 1 | 0.889 | elevon-trimmed (elevon -9.9 deg at stall); clean wing 0.97 |
| Stall speed, reference fill | m/s | 10.9 | 11.55 | trimmed C_Lmax basis |
| Stall speed, full tank | m/s | — | 11.55 | trimmed C_Lmax basis |
| Guard speed 1.25 V_stall, full tank | m/s | — | 14.44 | liquid-mode band 16.5-18.5 m/s (v_ref 17.5); R-03 tolerance +-1.5 m/s |
| Roll cell arm | m | 0.42 | 0.42 |  |
| Max liquid roll moment (cells only, 1 g) | N.m | 0.41 | 0.2471 | = rho V_c g arm |
| Max liquid roll moment incl. parasitic shift | N.m | — | 0.2589 | syringe liquid and carriage add +4.8 % |
| Elevon roll derivative C_l_delta_a | 1/rad | 0.2 | 0.2666 | VLM (asb) x effectiveness 0.8 |
| Roll damping C_lp | - | -0.45 | -0.4416 | VLM |
| Elevon roll moment @16 m/s | N.m | 2.48 | 3.31 |  |
| Elevon roll moment @18 m/s | N.m | 3.14 | 4.167 |  |
| Steady liquid roll rate @16 m/s | deg/s | 29.5 | 18.89 |  |
| pb/2V @16 m/s | - | 0.019 | 0.01236 |  |
| Time for 30 deg bank at steady rate | s | 1 | 1.588 |  |
| Liquid / elevon roll moment @16 m/s | % | 16.53 | 7.822 |  |
| D-09 ratio elevon/liquid at 1.2 V_stall (1 g) | - | — | 9.679 | at 13.9 m/s; 6.7 at n = 1.44; requirement >= 3 |
| Roll syringe stroke | mm | 124 | 74.6 |  |
| Roll line length (each) | m | 0.55 | 0.4871 |  |
| Liquid filling the roll lines | g | 0 | 27.54 | missing from the work-order budget |
| Carriage force, 1.0 s constant-speed stroke | N | 25 | 27.51 |  |
| Carriage force, 0.7 s constant-speed stroke | N | 33 | 46.28 |  |
| Mechanical power, 0.7 s stroke | W | — | 4.933 | servo class std_20kg peak output 3.2 W |
| Roll servo lever arm | mm | 72 | 43.07 |  |
| Roll servo torque, 1.0 s stroke | N.m | 1.8 | 1.185 |  |
| Full-travel time, servo class std_20kg | s | 0.7 | 0.8876 | servo at full effort through the lever; generic class data (TODO-VERIFY) |
| Suction-side minimum absolute pressure | kPa | — | 50.24 | vapour pressure 2.3 kPa -> no cavitation; check tube collapse |
| Pitch-loop CG travel | +-mm | 5.6 | 4.81 |  |
| Pitch-loop CG travel | +-% MAC | 2.7 | 2.23 |  |
| Static margin, pistons centred | % MAC | 9 | 8.499 | neutral point +2.9 mm from ARP (wing -0.5 mm, pod estimate +3.4 mm) |
| Static margin window (pitch travel only) | % MAC | 6.3 .. 11.7 | 6.3 .. 10.7 |  |
| Pitch full-travel time, servo class mini_9kg | s | — | 0.8014 | with the 0.8 s software slew limit; 0.59 s at full effort |
| Pitch loop suction-side minimum absolute pressure | kPa | — | 49.73 | line limit 40 kPa; without the slew limit 25 kPa (tube collapse / degassing risk) |
| Spray duration, full tank (115 mL) | s | 40 | 23 | work-order column: 200 mL |
| Spray track, full tank @17.5 m/s | m | 640 | 402.5 | work-order column: 200 mL at 16 m/s |
| Deposition @17.5 m/s | mL/m | 0.31 | 0.2857 | work-order column: at 16 m/s |
| Static thrust (generic motor/prop model) | N | — | 13.02 | 21 A, 310 W; TODO-VERIFY with real data |
| Static thrust / weight at the mass cap | - | 0.6 | 0.681 | requirement >= 0.6 |
| Cruise current @17.5 m/s | A | — | 4.486 | L/D 9.7; about 21 min on 80 % of the pack |
| Effective C_m0 at zero elevon (about the neutral point) | - | 0.02 | 0.00289 | airfoil section moment + washout; section data are NeuralFoil estimates (TODO-VERIFY) |
| Trim speed range with C_m0 = 0.02 (work-order check) | m/s | 19 .. 26 | 19.4 .. 26.4 | reproduces the work-order observation |
| Elevon trim for 17.5 m/s, pitch piston centred | deg | — | -4.121 | trailing edge up negative; frozen at this value in LIQUID_FULL (D-08) |
| LIQUID_FULL trim speed, pitch piston full aft / centre / full forward | m/s | — | 15.0 / 17.5 / 19.7 | elevons frozen; the pitch loop moves trim speed by changing static margin |
| Pitch piston position where trim speed = guard speed | - | — | n/a | n/a: the trim speed stays above the guard speed over the whole pitch travel (no margin at full aft) |
| Max trim C_L in LIQUID_FULL (piston full aft) | - | — | 0.5263 | below C_Lmax 0.89: the wing cannot be stalled statically with frozen elevons |

## Mass budget (115 mL spray), g

| item | work_order_g | recomputed_g | note |
|---|---|---|---|
| airframe | 602 | 602 |  |
| tip_fins | 0 | 16.24 | not in the work-order budget |
| launch_landing | 0 | 32.887 | not in the work-order budget |
| motor_prop | 75 | 105 |  |
| esc | 35 | 35 |  |
| battery | 220 | 220 |  |
| fc | 30 | 30 |  |
| avionics | 55 | 61 |  |
| position_sensors | 0 | 15 | not in the work-order budget |
| elevon_servos | 28 | 28 |  |
| roll_unit_dry | 176 | 128.8 |  |
| pitch_unit_dry | 61 | 61 |  |
| cells_tubing | 45 | 57.278 |  |
| roll_liquid | 200 | 130 |  |
| pitch_liquid | 60 | 55 |  |
| line_fill_liquid | 0 | 42.865 | not in the work-order budget |
| spray_hardware | 90 | 90 |  |
| spray_water | 150 | 115 |  |
| wiring_misc | 45 | 45 |  |
| TOTAL | 1872 | 1870.1 |  |

## Checks

- R-08 mass, full tank: 1870 g vs cap 1950 g -> PASS (margin +80 g; identified risks 25 g -> PASS with risks)
- D-09 authority ratio at 1.2 V_stall: 9.68 (1 g), 6.72 (n = 1.44) vs >= 3 -> PASS
- Thrust/weight at the cap: 0.68 vs >= 0.6 -> PASS
- R-05 (see S1): nominal corners PASS

## Configuration rules from the Gate-1 and Gate-2 decisions

- Margin to the cap with a full tank: +79.9 g vs the required 75 g (+54.9 g after the identified 25 g of mass risks) -> the margin rule is met (Gate-2 decision, Phase-2b rule 1; a configuration can be within the cap and still not meet this rule).
- Spray capacity by the margin rule: 115 mL (feasible; margin with the minimum 100 mL tank +94.9 g; with the 150 mL target +44.9 g -> target NOT reached); configured tank 115 mL.
- Bungee launch and belly landing hardware (Gate-2 decision A): skid, tail bumper, hook and reinforcement 32.9 g, drag C_D0 0.00020, hook 180 mm ahead of the CG.
- Belly-landing protection (Gate-2 item 6): lying on the skid the aircraft rolls 5.1 deg before a tip fin touches (bare wing tip: 7.4 deg); folded blades clear of the ground up to 16.7 deg nose-up on the tail bumper (stall angle of attack 14.3 deg; the spinning disc would reach 64 mm below the skid surface); spray nozzles 41 mm above the ground wings level and 25 mm when a fin touches; lowest liquid-carrying part `pitch_loop.syringe_minus_liquid` 8.2 mm above the skid surface (5.5 mm above the pod floor) -> protection rules PASS (launch and landing: S14).
- LIQUID_FULL entry check (decision 6): tolerance 0.54 deg = min(static-margin reserve 0.54 deg, share of pitch-loop authority 0.59 deg); 1 mm of CG error = 0.25 deg of elevon trim; YAML value 0.54 deg.
- Directional stability about the CG at C_L 0.39: C_n_beta +0.0528 /rad (wing +0.0010, fins +0.0618, pod -0.0176) vs target 0.050 (decision 4; sizing sweep: S15).

## Balance

- CG target x = 21.2 mm (static margin 8.5 %), current x = 21.2 mm (static margin 8.50 %).
- battery station required: x = 302.8 mm (YAML: 302.8 mm).
