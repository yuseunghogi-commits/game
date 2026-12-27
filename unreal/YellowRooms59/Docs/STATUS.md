# Status: UE 5.9, Levels 0 to 13 and 0.5, creatures in Levels 1 to 7 and 13

**Verified here** means built and run in this environment (Linux, g++ 13 / clang 18, no Unreal, no GPU).
**Seen in UE** means seen on the user's PC in UE 5.9 (their screenshots and build output).
**Not seen yet** means written and reviewed at source level only.

## Implementation status

| Milestone item | Status |
|---|---|
| 1. Clean UE 5.9 project | **seen in UE**: builds and opens (last confirmed code: commit `cf2ab7d`, see "What the PC has really run") |
| 2. Spatial core integrated | **verified here**: 24/24 core tests. Identical to the 5.4 baseline except the files listed in `Tools/check_core_sync.sh` |
| 3. Level 0 start environment generated | **seen in UE** (32-36 regions built around the player) |
| 4. Walls, floors, ceilings, troffers rendered | **seen in UE**. Arches, pillar halls and floor holes: not looked at yet |
| 5. Walk, run, crouch | **seen in UE** |
| 6. Collision and spawning | **seen in UE**: `fall recoveries 0` in every screenshot |
| 7. Basic lighting and materials | **seen in UE**; still being tuned |
| 8. World manager connected | **seen in UE**: streaming and director run |
| Reconstruction, phenomena | commits and phenomena **seen in UE** as F3 counters; the visible result has not been checked |
| Door-and-corridor layout, corridor lights, steady ceiling light, shallow holes | **verified here** (see "Level fixes" below); not seen yet |
| Non-Euclidean seams | core **verified here**; never crossed in UE (`seams 0`) |
| Level 1: layout, shapes, collision, textures | **verified here** (see "Level 1" below); not seen yet |
| Level 1: materials, light, sound, *Start Level* setting | written; checked only against stand-ins for the engine (see "Level 1"); not built, not seen |
| Level 1's way out: rules, door, keypad, sounds | **verified here** (see "Level 1's way out"); not seen yet |
| Level 1's way out: keys, movement, fade, next place | written; checked only against stand-ins; not built, not seen |
| Level 1: tubes going off and on, wear and stains, cars | rules, meshes and textures **verified here**; materials and lights checked only against stand-ins; not built, not seen |
| Level 2: map, circuits, meshes, collision, textures, sounds | **verified here** (see "Level 2" below); not seen yet |
| Level 2: streaming, lights, lamps that come out, iron door, saving, way there and out | written; checked only against stand-ins for the engine; not built, not seen |
| Level 3: map, what is put right again, meshes, collision, textures, sounds | **verified here** (see "Level 3" below); not seen yet |
| Level 3: streaming, lights, lamps, pictures, lever, bolt and door, music, saving, way there and out | written; checked only against stand-ins for the engine; not built, not seen |
| Level 4: map, clock and way out, meshes, collision, textures, sounds, the sum that puts the sun on the walls | **verified here** (see "Level 4" below); not seen yet |
| Level 4: streaming, windows as lamps, sunlit materials, clock, shutters, organ and children, saving, way there and out | written; checked only against stand-ins for the engine; not built, not seen |
| Level 5: map, ages and way out, meshes of all four ages, collision, textures, sounds, music | **verified here** (see "Level 5" below); not seen yet |
| Level 5: streaming, growing older and younger, bars, handles, escalator gate, music, saving, way there and out | written; checked only against stand-ins for the engine; not built, not seen |
| Level 6: map, houses that are one, way out, meshes, collision, textures, sounds, the musical box's tune | **verified here** (see "Level 6" below); not seen yet |
| Level 6: streaming out of doors, mist, street lamps, flags, front doors, saving, way there and out | written; checked only against stand-ins for the engine; not built, not seen |
| Level 7: map, ripples and way out, floors at different heights, meshes, collision, textures, sounds | **verified here** (see "Level 7" below); not seen yet |
| Level 7: streaming, moving water, wading and lapping, windows as lamps, saving, way there and out | written; checked only against stand-ins for the engine; not built, not seen |
| Level 8: wells and storeys, walking, the can, light, meshes, sounds, way out | **verified here**, played through by the tests (see "Level 8" below); not seen yet |
| Level 8: showing what the stage says, sounds, saving, way there and out | written; checked only against stand-ins for the engine; not built, not seen |
| Level 9: mud, channels, prints, water that comes back, walking, light, meshes, sounds, way out | **verified here**, played through by the tests (see "Level 9" below); not seen yet |
| Level 9: showing it, open sky and haze, wet mud, moving water, sounds, saving, way there and out | written; checked only against stand-ins for the engine; not built, not seen |
| Level 10: train, brake, tunnel, station on two storeys, walking, light, meshes, sounds, way out | **verified here**, played through by the tests (see "Level 10" below); not seen yet |
| Level 10: showing it, straps and door leaves that move, sounds, saving, way there and out | written; checked only against stand-ins for the engine; not built, not seen |
| Level 11: airport on two storeys, gates, belts, cases, tag, walking, light, meshes, sounds, way out | **verified here**, played through by the tests (see "Level 11" below); not seen yet |
| Level 11: showing it, bags on the belts, shutters, sounds, saving, way there and out | written; checked only against stand-ins for the engine; not built, not seen |
| Level 12: museum, pictures that lead into their rooms, the canvas, walking, light, meshes, painted pictures, sounds, way out | **verified here**, played through by the tests (see "Level 12" below); not seen yet |
| Level 12: showing it, the picture one carries, pictures that change, sounds, saving, way there and out | written; checked only against stand-ins for the engine; not built, not seen |
| Level 13: map, windows, the thirteen scenes behind them, what they tell of the player's own way, way out, meshes, collision, textures, sounds | **verified here** (see "Level 13" below); not seen yet |
| Level 13: streaming, windows that change, climbing in, handing on what was done in Levels 8 to 12, what is heard at them, saving, way there and out | written; checked only against stand-ins for the engine; not built, not seen |
| Level 0.5: map, moving with any face as the floor, door in pieces, light, meshes, collision, textures, sounds | **verified here** (see "Level 0.5" below); not seen yet |
| Level 0.5: streaming, camera, mist, input, pieces setting solid, saving, way there and out | written; checked only against stand-ins for the engine; not built, not seen |
| Way out of Level 0: a corridor whose carpet turns blue | place, shape, collision and save **verified here**; its lamps, the lighter step and the fade checked only against stand-ins; not seen yet |
| Save/load, sound playback, unlit section, automation tests | not seen yet |
| All levels: relief and roughness of the surfaces, finer light in Levels 0.5 and 8 to 12, glass, no two faces in one place | pictures, meshes and light **verified here** (see "The realism pass" below); materials checked only against stand-ins; not built, not seen |
| Levels 0 to 7 and 13: real light (Lumen by traced rays, shadows from every lamp, reflections) where the card can | written; checked only against stand-ins; not built, not seen |
| Creatures of Levels 1 to 7 and 13: finding the way, seeing, hearing, behaviour, bodies, movement, skin, sounds | **verified here** (see "Creatures" below); not seen yet |
| Creatures: showing them, sounds in place, the push, being caught, waking up, the setting | written; checked only against stand-ins for the engine; not built, not seen |
| Performance on an integrated GPU | **too slow**: see "GPU cost" below |

## Verified results (this environment)

See `Docs/test-results.log`.

| Suite | Tests | Checks | Failures |
|---|---|---|---|
| `yr_core_tests` (same tests as the 5.4 project) | 24 | 3,892 | 0 |
| `yr_mesh_tests` (Level 0) | 20 | 30,271 | 0 |
| `yr_level_tests` (Level 0) | 8 | 455 | 0 |
| `yr_level05_tests` (Level 0.5 and the corridor to it) | 19 | 6,335,400 | 0 |
| `yr_level05_mesh_tests` (Level 0.5) | 9 | 28,131 | 0 |
| `yr_level1_tests` (Level 1) | 12 | 80,549 | 0 |
| `yr_level1_mesh_tests` (Level 1) | 21 | 165,549 | 0 |
| `yr_level2_tests` (Level 2) | 14 | 126,759 | 0 |
| `yr_level2_mesh_tests` (Level 2) | 10 | 127,580 | 0 |
| `yr_level3_tests` (Level 3) | 18 | 175,000 | 0 |
| `yr_level3_mesh_tests` (Level 3) | 14 | 9,624 | 0 |
| `yr_level4_tests` (Level 4) | 20 | 486,578 | 0 |
| `yr_level4_mesh_tests` (Level 4) | 16 | 4,274 | 0 |
| `yr_level5_tests` (Level 5) | 21 | 207,552 | 0 |
| `yr_level5_mesh_tests` (Level 5) | 13 | 7,926,921 | 0 |
| `yr_level6_tests` (Level 6) | 22 | 929,113 | 0 |
| `yr_level6_mesh_tests` (Level 6) | 18 | 940,055 | 0 |
| `yr_level7_tests` (Level 7) | 19 | 534 | 0 |
| `yr_level7_mesh_tests` (Level 7) | 16 | 2,326 | 0 |
| `yr_level8_tests` (Level 8: everything) | 11 | 1,049 | 0 |
| `yr_level9_tests` (Level 9: everything) | 9 | 1,609 | 0 |
| `yr_level10_tests` (Level 10: everything) | 10 | 17,363 | 0 |
| `yr_level11_tests` (Level 11: everything) | 14 | 21,919 | 0 |
| `yr_level12_tests` (Level 12: everything) | 13 | 8,206 | 0 |
| `yr_level13_tests` (Level 13) | 20 | 44,604 | 0 |
| `yr_level13_mesh_tests` (Level 13) | 19 | 17,630 | 0 |
| `yr_shape_tests` (shapes the levels share) | 13 | 194,985 | 0 |
| `yr_relief_tests` (relief, roughness and shade of the surfaces) | 8 | 745 | 0 |
| `yr_asset_tests` (pictures and sounds) | 22 | 3,512 | 0 |

- The full run is 471 tests with 17,912,284 checks; none failed.
- What measures how long something takes counts the time the program itself works, or leaves room: other programs run beside it.
- All suites build with `-Wall -Wextra -Wshadow -Werror -fno-exceptions -fno-rtti`.
- The mesher is also clean under `-Wconversion -Wfloat-conversion`; the generator has a few warnings there (sizes turned into fractions, bytes cut from larger numbers), all meant.
- The mesher, asset and level suites of Levels 0 and 1 pass under AddressSanitizer + UndefinedBehaviorSanitizer (g++).
- **Mesher facts checked over all 64 regions** (several seeds where noted):
  - every triangle faces along its normal, in the core frame and after `EngineFrame`;
  - every core solid sample is inside a collision box, and no collision stands where the occupancy
    grid has no solid;
  - the floor has collision everywhere except holes; every hole has a lid; the ceiling is closed;
  - 54 arches over 5 seeds: the middle 60 % of each opening is clear up to 1.8 m or the spring line,
    and the spandrel above the crown is solid;
  - each boundary stand-in box equals one of the owner's own boxes (161 compared);
  - lenses: one per fixture, 1.14 × 0.54 m, centred; no tile or tee inside any lens;
  - grid lines at region seams are neither doubled nor missing;
  - meshes stay valid through 3 minutes of simulated reconstruction.
- **Size and cost:**
  - starting world: 427,119 triangles, worst region 8,570;
  - building all 64 regions takes 136 ms on this container's CPU (2.1 ms per region, other tests ran beside it).
  This is CPU mesh construction only. No GPU measurements were made.
- **Browser preview** (`Docs/preview/*.jpg`, three.js + SwiftShader). It shows the mesher's output
  with the generated textures and simple stand-in lights. It is not an Unreal render and says
  nothing about Lumen, exposure or the final materials.

## First UE 5.9 run (on the user's PC, 2026-12-18)

Observed in the editor and in Play In Editor. These are the user's screenshots, not renders made here.

- The C++ build succeeded. `yr_setup.run()` created `/Game/YellowRooms/{Textures,Materials,Audio}`
  with no errors or warnings in the Output Log.
- Play generated Level 0. F3 showed 36 regions built, 29 pool lights on, `fall recoveries 0`,
  `seams 0`, reconstruction commits and phenomena firing, director 0.38 ms, lights 0.43 ms.
- Walking, mouse look, running and crouching worked.
- **Winding was reversed.** Floors, ceilings and lenses were invisible and walls showed their far
  face. Turning on *Flip Winding* fixed every mesh. It is now on by default (`YRSettings.h`,
  `DefaultGame.ini`).
- **The ceiling was black.** `viewmode unlit` showed the ceiling tiles, grid and lenses present,
  so they were not lit at all. Raising the exposure (EV100 7.5 → 6.5) brightened walls and floor
  but not the ceiling. `sg.GlobalIlluminationQuality 3` did not change it either, so Lumen is giving
  these procedural meshes no indirect light. The hidden cube proxies are not working as intended.
  - Fix in this version: each pool light gets a floor-bounce companion, an unshadowed upward rect
    light under the troffer (`BounceFraction` 0.3, `BounceHeightCm` 90). Its reach over the ceiling
    is held to the troffer's leak-free radius. **Not yet seen in UE.**
  - EV100 6.5 is the new default.
- Second run, with the bounce lights: the ceiling is now lit (tiles, grid and lens frames visible).
  Two faults showed: a horizontal line across the walls at the bounce light's height (90 cm), and
  hard edges from the barn doors, which were set to angle 0 (that collimates a rect light).
  Fixed: bounce height 10 cm, barn doors fully open. **Not yet seen in UE.**
- `LOAD_NoWarning` does not exist in UE 5.9 (build error). Only `LOAD_Quiet` is used now.
- **Layout too open** (user's review: "the walls are far apart, it does not feel like the place").
  The generator now partitions more tightly: smaller office leaves (3.0–5.2 m, dense 2.6–4.0 m),
  fewer skipped or stubbed walls, fewer very wide gaps, more free partitions in large rooms, at
  least two in every hall. Archetype weights moved from hall to dense. The start's north neighbour
  is `islands` instead of `hall`. This is the first intended change to the core: `YRGenerate.*`
  no longer matches the 5.4 baseline, and `check_core_sync.sh` excludes it. All 24 core tests
  still pass. **Not yet seen in UE.**
- **Second layout review** (user: lone stub "pillars" and empty space, not walls; answers: pillar
  and arcade zones very rare, door-sized openings, narrow corridors with small rooms):
  - openings are mostly 0.9–1.2 m doors (a few 1.2–1.6 m, rare 2–3 m), with at least 1.2 m of wall
    on each side; wall pieces shorter than 1.2 m are dropped instead of left standing;
  - office rooms are about 4–6 m, and long splits become 2–2.9 m corridors walled on both sides;
  - borders between regions always stand (with doors, a wide opening or a partial wall), except
    around the rare pillar halls and the start opening;
  - pillar hall, colonnade, arcade and nave weights are now 0.03–0.08 (from 0.15–0.45); the start
    world keeps one arcade, two pillar halls and one colonnade as the documented variations;
  - fewer free-standing partitions inside rooms.
  - Starting world: 457 walls, 13 pillars, 8 archetypes. Core 24/3891, mesh 15/7149, assets 6/40,
    all pass. **Not yet seen in UE.**
- **Distance going to black:** `AmbientLux` (first 8, now 40) adds four unshadowed directional lights
  (down, up, two across), a faint even fill so rooms beyond the light pool stay readable.
  **Not yet seen in UE.** (A low-end graphics mode was drafted and then reverted at the user's request.)

## What the PC has really run

The last screenshot from UE (2026-12-18, after a build that reported success) shows the **old** layout: a search
over all positions finds its walls, troffers and pillar in the map of `3b87fbb` and nowhere in that of `2f64de4`.
*Bounce Height* also still had its old default there. So no code after `cf2ab7d` is known to have run in UE, and
the layout reviews and GPU numbers in this file describe that older code.

Likely cause: files in the release ZIP carried UTC times, which Windows reads as local time, 9 hours too early in
Korea. New sources then look older than the last build and are not compiled. (Sources that were never copied
over would look the same.) The ZIP now carries Korean times, and the update steps in `README.md` stamp the files
with the time of unpacking.

## Brightness

`AmbientLux` went from 8 to 40 at the user's choice, from pictures drawn here: with 8, the ceilings of narrow
corridors and unlit corners were close to black. In a narrow corridor the bounce light's reach is held to about
half the corridor's width, so it cannot light the ceiling. The pictures use the game's level, meshes, textures,
light choice and light values in a small ray tracer (direct light only, like the game without Lumen). One
brightness factor for the troffers was fitted to a real screenshot; after that eight sampled areas differ by 6.5
of 255 on average. The fill light itself has not been compared with UE. It costs the same as before: the two
lights were already on.

## Eye height

Lowered from 1.60 m to 1.45 m standing and from 1.05 m to 0.95 m crouched, at the user's request ("the view is a bit
high"). Now settings (*Eye Height Cm*, *Crouch Eye Height Cm*), so they can be changed without a build. The capsule
stays 1.80 m tall. Not seen in UE.

## Light at the foot of walls

Found in the pictures drawn here: a bright line or patch at the bottom of a wall, with no lamp on that side.

- **Cause.** The floor-bounce light casts no shadow. Its radius was chosen so that it stayed within the troffer's
  leak-free radius at the *ceiling*. A sphere that wide at the ceiling is wider near the floor, so it lit the foot
  of walls in the next room. Both levels had it: 61,370 cells (0.2 m) behind walls got more than 2 % of its strength
  in the Level 0 sample (every second troffer), 13,019 in Level 1.
- **Fix.** The light is now a spot light: a cone from just above the floor that reaches the leak-free radius at the
  ceiling and is narrower below (`yr::BounceFor`). No cell behind a wall gets any of it, at any height, in either
  level. A test in each level's suite checks that; four deliberate faults were planted and caught.
- **Near outer walls** the cone also ends just past the nearest wall. Nothing free lies behind an outer wall, so the
  leak-free radius alone let the cone's edge draw a bright arc on it (5 troffers in the Level 0 sample, 16 tubes in
  Level 1). The same tests now catch that.
- **Look.** In seven views drawn here (`Docs/preview/bounce-fix.jpg` shows two, from before Level 1 was darkened), ceilings keep their brightness (within
  0.6 of 255 in Level 0). The bottom third of the picture is 3-9 of 255 darker in Level 0: the lower walls get no
  bounce any more.
- **To check in UE.** Not built or seen there. A spot light's strength is set in candela, the old light's in lumens. The
  lumens showed about twice as bright on screen as they should, so the candela value is raised to match
  (`RectLightGain` in `YRWorldSubsystem.cpp`). That is an estimate from one screenshot. If ceilings come out too
  bright or too dark, change *Bounce Fraction* (and *Tube Bounce Fraction*).

## Level fixes (audit of the start level)

Checked here with the tests, simulated walks and the browser preview. **None of it has been built or seen in UE.**
"Before" is commit `f5ef8cf`.

- **Walls vanished.** Interior walls that ran to the edge of their region were judged to stick out of it and
  were thrown away: 76 % of the planned length. Those walls now stop exactly at the edge, and meeting walls
  count as joined (`YRGeom.cpp`). Wall lines are laid out whole first; the doors are cut afterwards, clear of
  the places where other walls meet. A line with no room for a door is left out. Averages over three seeds:

  | | before | now |
  |---|---|---|
  | interior wall per office region (12.5 x 12.5 m) | 10.8 m | 30.0 m |
  | rooms with at least 70 % of their outline walled | 3 % | 72 % |
  | detached wall pieces under 1.25 m, per level | 20-25 | 1-2 |

  Room sizes were set again to match (rooms mostly 4-6 m, corridors 2-2.9 m). No area is cut off and no gap is
  too narrow, at the start or after 30 simulated minutes (3 seeds). 512 rebuilds in the tests: none failed.
- **Corridors had no troffers.** 87 % of corridor floor had no light of its own, now 5 %. Every room and
  corridor has at least one troffer (1,328 rooms over 4 seeds); about 5 % of all troffers are off on purpose (dead tubes and the unlit section).
- **Holes trapped the player.** The unseen lid lay 35 cm down, the step height is 30 cm and there is no jump.
  The lid is now 22 cm down. Both numbers sit in `YRRegionMesh.h`, and a test compares them.
- **The ceiling light pulsed.** Any change of the level, once a second while walking, threw away everything known
  about the lights; until it was worked out again, a guessed reach was used. `yr::LightField` now forgets only the
  troffers near a change (93 % are kept) and nothing is guessed. Bounce reach jumping by more than 0.5 m, in a
  simulated 3-minute walk: 13-22 times a second with the old rule on the new layout, now 0. The test compares
  remembered values with fresh ones after 40 changes.
- **Light cost.** More rooms means more lights that reach nothing in view. The pool now holds only troffers
  that light floor in view (or in view after a step or a small turn), and `LightRadiusCm` is 600 instead of 700.
  Light evaluations per pixel, calculated: 5.3-5.9 before, 9.2-9.3 with the new layout alone, 5.7-5.8 now.
  Walls and floor get more direct light than before (mean +43 % on the default seed). CPU for the light refresh,
  here: 0.6-0.8 ms, worst 3.1 ms. Not measured on a GPU.

- **Halls and pillars piled up.** The phenomena choose those layouts, and an ordinary rebuild never touched them
  again: from 8-9 of 64 regions at the start to 24-26 after 30 simulated minutes. Now a rebuild makes rooms
  instead when there are already 5 halls or 3 pillar or arch zones (`DirectorConfig`), and such a layout made by
  a phenomenon turns back into rooms, out of sight, once it is 4 minutes old. At most one arcade stays for good.
  After 30 simulated minutes: 6, 6 and 7 of 64 (3 seeds). They still come and go; a test walks 20 minutes on two seeds.

Known and not changed yet:

- Passages to elsewhere die out over an hour, and a simulated walker rarely or never crosses one.

Pictures: `Docs/preview/plan-walls-before-after.png` (plan) and `Docs/preview/views-new-layout.jpg` (eye level,
browser preview with stand-in lights; its dark ceiling is the preview's, not the game's).

## Level 0's way out

Level 0 now leads somewhere: one corridor leaves the map through its outer wall. It is 1.5 m wide and 16 m long, and lies
outside the grid of regions, so nothing the director does can touch it. The region it leaves from never changes again.

- **What one sees:** the carpet turns from ochre to blue, step by step; the lamps grow fewer; over the last 2.4 m walls and
  ceiling are gone and there is only mist. **What one feels:** steps carry a little farther, down to three tenths of one's weight.
- **Tested here:** it can be walked into on every seed tried, shows no gap to the outside, changes little by little, and is
  saved. A save from before there was one is given one when it is loaded.
- **Not compiled:** its three lamps, the cool light from the end (`AYRSeamCorridor`), the change of weight, the pale fade.
  In-engine test: `YellowRooms.Seam`. Picture: `Docs/preview/level0-way-out.jpg` (the small path tracer, not Unreal).
- Nothing says where it is. It is on the outer wall, so whoever keeps to that wall finds it.

## Level 0.5

Blocks covered in blue carpet that hang in mist, with a weak pull toward whichever face is near. A place of that kind is known
in the genre; this one's plan, look, rules of moving, sounds, door and way out were made for this game.

### The map: tested here

- 389 x 387 x 115 m (seed 20190512): 589 blocks, 24 of them hollow, the largest 33 m. In those lie 1,840 cells, a maze in three dimensions: a hole
  in one floor is a doorway for whoever stands on the next wall. Every cell can be reached.
- About 1,200 yellow rooms, like Level 0's, stand on the faces of blocks and inside them: on floors, walls and ceilings.
  Each can be entered, and stood in on its own floor.
- Six more seeds build as well, and can be crossed. Laying it out takes about a second, its light about ten (both on threads of their own).

### Moving: tested here (`YRDriftWalk`)

- Any of six directions can be down. The pull reaches 3 m from a face, at three tenths of the usual strength.
- A tap of the jump is a hop: 1.5 m high, two seconds long. Held for a quarter of a second and let go it is a leap in a
  straight line to where one looks; the face it ends on is the floor from then on. Walking over an edge takes one round it.
- Whoever misses drifts, and after three seconds the mist carries them to the nearest block. Nobody is hurt or lost: 32 people
  at random for 160 minutes made 852 leaps; the longest in the air was 23 s, and no eye was ever inside a wall.
- When the floor changes the view turns by at most 4.7 degrees a frame (at 60 frames a second) and nothing jumps. Whether that
  makes anyone dizzy can only be found out by playing.

### The way out (this gives the answer away)

- The door hangs in the air in 44 pieces, 9 to 27 m off. From one spot, and only from there, they lie before one another
  as a whole door in a wall. A step beside it 91 % still fit, which is what shows that one is near, and which way they are off
  shows which way to move.
- That spot is on the underside of a block: one stands there with the head towards the ground.
- Stand still there and look at it for a moment, and the pieces set: the door is solid, and stairs with a tube light lie behind.
- Two smaller pictures teach this before: the corridor one arrives by falls apart as one leaves it, and a chair before a wall,
  in sight of the start, comes together from a spot nearby.
- Loose papers in the mist drift toward the way out, slowly.
- For somebody who knows the way it takes 11 leaps and 3 minutes (seed 20190512), 32 leaps and 6 minutes (seed 7).

### Shapes, light and collision: tested here

- 407,540 triangles in 192 cells of the map, at most 22,632 vertices in one section.
- There are no lamps for the engine here: the light of all 1,209 lamps and of the mist is worked out beforehand for 1.1 million
  places and stored in the corners of the mesh. So this level needs none of the light budget.
- Surfaces have no slits between them: of 239,000 edges asked, 13 have a hair's breadth, all in the corners of skirtings. (The
  mist is bright and dark rooms showed dotted lines before this was tested.)
- All 1,070 chairs of two seeds stand on something, whichever way that is.
- The same seed gives the same map with g++ and clang (`Tools/check_compilers.sh`). At first it did not: the order in which two
  random numbers inside one call are drawn is up to the compiler.
- Rooms no lamp and no mist reaches are dark, but walls and doorways can still be told apart.

### The game layer: not compiled

First to look at: whether the mist is there and thickens with distance (`Mist…` in `yr_setup.py`), whether blue carpet is blue
and not grey (then `yr_setup.run()` was not run again), the turn of the view on landing, whether looking up and down is the right
way round, the hop and the leap, stepping round an edge, the pieces of the door, and arriving in Level 1. In-engine test:
`YellowRooms.Drift`. Pictures: `Docs/preview/level0.5-views.jpg`, map: `Docs/preview/level0.5-map.jpg` (drawn here, not Unreal).

The engine's own movement is off here; `UYRDriftLevel` moves the player and the camera. Saves hold the pose, the floor one
stands on and which pictures are whole. Nobody has measured what this level costs on an integrated GPU.

## Level 1

### The layout

The core can now hold more than one level, and Level 1's layout is built on it (`YRBays.*`; how it works is in
`ARCHITECTURE.md`). None of the code has been compiled in UE.

- **Level 0 is unchanged.** 24 start worlds and three simulated 8-minute walks give the same content, saves and
  director counters, byte for byte, as commit `b90466a` before the core was changed.
- Start worlds from 40 seeds: no defects, every aisle, corridor and doorway within reach of a body of 0.3 m
  radius (crates included, passages not needed), 2 or more passages in one loop, at least one light in every lit area.
- 600 rebuilds on 4 seeds: none failed, none cut anything off.
- Two simulated walks of 20 minutes, from one place to the next while the level changes: never shut in, no change in
  view, columns and locked rooms exactly where they were, passages crossed 15 times.
- The tests were tried against deliberate faults (crates in doorways, a blocked corridor, closed openings, a looser
  limit on variations): each one was caught.
- CPU, here: start world 136 ms (Level 0: 190 ms); one generation slice at most 2.7 ms (Level 0: 3.9 ms).

Plan at the start and after 20 minutes: `Docs/preview/level1-plan.png`.

### Shapes, collision, textures: tested here

- 1.35 to 2.35 million triangles in the whole level, at most 141,000 in a region; most of that is cars, which have up to 29,300 each. Not measured on a GPU.
- A region takes 0.8 ms to build on average and 3.3 ms at most (this container's CPU; the game waits for it). A car is made once and kept, and only moved into its stall;
  without that a region with four of them took 33 ms.
- Checked on four worlds, one of them after 220 rebuilds: collision stands exactly where the core says something
  is solid, crates included; floor and slab are closed; every opening has a closed head; nothing drawn in the way
  can be walked through; the neighbours' stand-ins equal the owner's walls; both ends of every passage look alike.
- Eight deliberate faults were planted in the mesher. Three got past the first version of the tests, which were
  then tightened; now each is caught.
- Level 0's meshes, layout and textures are byte for byte those of commit `31f5dc3`, before the lamps, wear and cars (3 seeds,
  at the start and after 150 simulated seconds).

### The game layer: not compiled

There is no Unreal here. The changed game-layer files pass a compiler's syntax and type check against
hand-written stand-ins for the engine's classes, and `yr_setup.py` runs against a stand-in for its Python module. That
finds slips in our own code. **It does not show that UE 5.9 accepts the calls**, since the stand-ins were written
from memory. New calls to watch in the first build: `USoundAttenuation` (`Attenuation.FalloffDistance`),
`PlaySoundAtLocation` with an attenuation, the `UENUM` setting, `CreateMeshSection_LinearColor` with four UV sets for
the shell, and in `yr_setup.py` the new material nodes.

### Look: previewed here

`Docs/preview/level1-game-views.jpg` shows this level's real meshes, textures, light positions and light values in a small
ray tracer (direct light only, like the game without Lumen). It is not an Unreal render.

- **Dark on purpose** (user's review of the first pictures: far too bright, everything could be seen). `TubeLumens`
  went from 8000 to 3500 and then, after a second review ("still bright under the lamps"), to 2200; `TubeBounceFraction` from
  0.45 to 0.25; `TubeAmbientLux` from 140 to 32 (now 40, at the user's choice). The lit floor under a tube is less than half as bright as in the first
  dark version. Each working tube makes a pool of light and there are only outlines between them. The unlit hall is not quite black: there is no
  torch, so columns and walls must still be found. `TubeAmbientLux` decides how much can be made out there.

- Puddles mirrored the tubes and nothing else at first, to keep the cost down. Since the realism pass they mirror the hall with real light, and what is on the screen without.
- Speed on the integrated GPU is unknown. Level 1 needs fewer lights than Level 0 (at most 16 at once in the test), but
  its lights reach further and its views are longer.

Next: build and look at it in UE, then the way in from Level 0.

## Level 1: lamps, wear, cars

After the user's review of the pictures: lamps should go off and on, everything looked too much the same, it was still
too bright under the lamps, and there were no cars.

- **Lamps.** Every working tube is unsteady, each at its own time. Three habits go out every
  2.6-4.2 s and burn 72, 49 and 32 % of the time, dark for 2.5 s at the longest; a fourth only winks (85 %, 0.5 s) and is used
  where there must be light, by the way out. (At first they went out every 10 s or so; the user asked for faster.) Never
  more than three flashes in a second, for people who cannot bear them. A tube that strikes close by can be heard.
- **Wear.** In the game's own building 15 areas have 13 tones of wall and 15 of floor; 42 of 72 bays have some blockwork;
  634 stains, at least six kinds in each area. Some columns carry a fire extinguisher or a switch box.
- **Cars.** About 76 per building (89 in the game's own): saloons, hatchbacks, estates, vans, and some under a cover, in different
  colours and states of dust. No make in particular. They stand in the painted stalls, block the way, and never shut anything in
  (at most 0.5 % of the floor is out of reach behind them). They cannot be used.
- **Tested here** (`tubes_go_off_and_on`, `halls_do_not_look_alike`, `cars_stand_where_they_should`, and the whole-level checks).
  Eight deliberate faults were planted. One, all lamps of a kind burning in step, got past the first version of its test,
  which was then tightened; now each is caught. A real fault was found too: folded-over panels at the front corners of cars.
- **To check in UE:** stains should darken the wall. If they show as black or grey squares, delete `MI_YRStain` in the content
  browser; the game then leaves them out. Cars cost triangles and draw calls: compare `stat unit` in a hall and in a store.

`Docs/preview/level1-game-views.jpg` shows the new look (small ray tracer, not an Unreal render).

## Level 1's way out

One steel door in a service corridor has a small keypad on the wall beside it: the letters A to L, the digits, clear and OK.
The rest of the locked doors have none. It stands right in front of a place where a column is missing, because the closed
rooms take up its place, and it opens on **the number that column would have**. If the next columns in its line are E6
and E8 it is E7. Nothing in the level says so. (User's choice, over a card key and over a written trail of numbers. The first
version had two large dials on the door itself; the user asked for a small keypad beside it.)

- **Keys:** look at one from close by and left click or press E; right click or Q clears. The display shows what was typed.
- **A wrong number** is refused with a buzz and a red light, and the pad then takes no keys for a while, longer after every
  third, so trying all 144 is no use.
- **Right:** the door swings into the dark. Walking in fades the picture out, and since there is no further level yet
  one is back at Level 0's start, with a line of text. That is a stand-in: the place to change is `TickExit()`.
- The building is always the seed's, but the door's place is drawn anew for every new game (15 places in the game's
  own building). The Output Log names it: `The way out: region 38 at (-933, 417), opens on E7`. That is for testing.
- Saved with F5 as it stands. A save from before gets a door too.

Tested here (`the_way_out_can_be_worked_out`, `the_lock`, `the_keypad`, `the_way_out_swings`, `the_way_out_opens`, and in every
other check of the level while it changes): in 97 places in 8 buildings the door can be walked up to, has a working lamp
by it, and its number follows from the painted columns in its row and its line alone, which are never the wrong ones. The
number itself stands on no column. No column's number changes during a game. (Until now they could: the wrong ones were
drawn again with each rebuild, and some numbers then showed up twice.) Shut, the door is a wall; open, one gets into the
dark behind it and nowhere else. Six deliberate faults were planted; each is caught.

`Docs/preview/level1-way-out.jpg` shows it in the small ray tracer used before (not an Unreal render): the door with
its keypad, the keypad from close by, a wrong number, and the door open.

A simulated aimless walk (24 games, 1.4 m/s) first had the door in view after 8 minutes in the middle case, after 18 in
the slowest quarter. How long people take to see through it is not known.

**In UE, look for:** the door in the corridor named in the log; keys whose characters are not mirrored; a small
dot and the keys at the bottom of the screen only while looking at a key from close by; the key looked at lighting up; the
leaf swinging inwards on its left side; the fade. New engine calls: `StartCameraFade`, `ClearAllMeshSections`, `DrawRect`,
`GetTextSize`. In the Session Frontend: `YellowRooms.Region.WayOut`. The new sounds, textures and materials need `yr_setup.run()` once more.

## Level 2

The pipe tunnels under everything. The kind of place is a familiar one of the genre; its map, look, sounds and way out
were made for this game.

### The map: tested here

Three seeds are looked at closely, more of them briefly.

- 500 x 500 m with about 90,000 m2 of floor: some 20 districts, each on a slanting grid of its own, 340 rooms (boilers,
  tanks, switchgear, stores, brick rooms), about 4,000 lamps, walls at 65 to 74 different angles.
- 99.95 % of the floor where a person fits can be walked to, 99.9 % without the folded passages. No room is shut.
- 28 folded passages lead elsewhere; both ends look the same from the middle, and none leads next door.
- Rooms get lamps by their size. About one in eight is dark for good; some 28 % of the lamps fail now and then, by
  the same rule as Level 1's (never more than three flashes in a second).
- At most 15 lamps light what is in view (there are 40 lights), and in 15,000 places in view none was missed.

### The way out (this gives the answer away)

- An iron door 23 to 26 m from the start is held by a magnet that hums; a red lamp burns over it.
- One wire leaves the lock and runs under the ceiling with others, for 177 to 272 m. Only the shape of its brackets
  tells it from the rest. It ends at the lamp of a tunnel.
- Any lamp in a tunnel can be taken out of its holder. An ordinary one darkens the 2 to 8 on its circuit. The one the
  wire ends at darkens its whole district and frees the door. Putting it back holds the door again.
- The dark behind the door leads on to Level 3.

### Shapes and collision: tested here

- 67 million triangles over the whole map, but at most 259,000 in one chunk and at most ten chunks at once.
- A chunk takes 18 ms to build at the median and 56 ms at most, on a worker thread (this container's CPU).
- Checked: triangles face along their normals, nothing is covered twice, every wall has collision where it is drawn
  and none where one can walk, both ends of a folded passage are alike, taking a lamp out changes that lamp only.

### The game layer: not compiled

Written against the 5.9 API from memory and checked with clang against declarations of it only. First to look at:
`FKBoxElem::Rotation` (turned boxes), `Async(EAsyncExecution::Thread, ...)` returning a `TSharedPtr`,
`UAudioComponent::AttenuationSettings` set at runtime (the lock's hum), three directional lights at once.
`YellowRooms.Plan.Chunk` is an in-engine test for the first of these, on every later level; it has not been run.

### Look: previewed here

`Docs/preview/level2-views.jpg` is drawn by a small path tracer made for this project from the very meshes and
textures the game uses, with the light values in `UYRSettings` and an imitation of UE's tone curve. It is not an Unreal
picture. Brightness on screen, material detail and speed are unknown until it runs there.

## Texture coordinates on large maps

The engine stores a procedural mesh's texture coordinates as 16 bit floats. On a map 480 m across that is too coarse:
the pattern on a door frame or a picture would have been pulled about. `yr::mesh::NearUv` now moves every piece's
coordinates close to zero, by whole repeats, before they are handed over; the large-scale tones of the materials repeat
every 100 m for the same reason. Tested for every level by rounding to 16 bits here; not yet seen in Unreal. Because the
materials changed, `yr_setup.run()` has to be run once more after building.

## Level 3

The Lily Bell Inn: corridors, guest rooms, staff rooms and halls in perfect order, and nobody about. An inn is a common
kind of place in the genre; this one's name, plan, look, waltz, rules and way out were made for this game.

### The map: tested here

Two seeds are looked at closely, six more briefly.

- 480 x 380 m with about 130,000 m2 of floor: some 5,400 rooms (guest rooms, baths, staff rooms, odd ones), 14 lounges,
  5 dining rooms, 5 ballrooms; whole wings set in at an angle, walls at 58 to 61 different angles.
- 6,700 doorways, 5,800 doors that stay shut with their numbers, 9,400 pictures, 8,300 lamps, 25,000 pieces of furniture. Nothing
  stands before a numbered door, and no picture hangs behind a wardrobe or a mirror.
- 99.4 % of the floor where a person fits can be walked to. Every doorway can be passed.
- At most 23 lamps light what is in view, about 6 as a rule. In 1 of 13,200 places in view a far lamp is left out.

### The way out (this gives the answer away)

- A dark door 26 to 49 m from the start is bolted. The lever that draws the bolt is in a staff room 120 to 176 m away on foot.
- The inn puts everything right again that is out of order: one thing at a time, in the order it was disturbed, seven
  seconds each, and only while nobody looks at it. The lever is one of these things.
- Pulling the lever alone gives too little time. Putting out lamps and tilting pictures first keeps the inn busy: the row
  of small lights over the lever shows how many things wait, and the waltz slows down with them.
- The door leads on: for now back to Level 0.

### Shapes and collision: tested here

- 54 million triangles over the whole map, at most 211,000 in one chunk (about 118,000 as a rule), at most ten chunks at once.
- A chunk takes 18 ms to build at the median and 51 ms at most, on a worker thread (this container's CPU).
- Checked: every wall, floor and ceiling is covered exactly once, collision stands where walls are drawn and none where one
  can walk, no furniture can be walked through, door numbers read right, both ends of a folded passage are alike.

### The game layer: not compiled

First to look at: `USTRUCT` settings (`FYRPlanLighting`) in the project settings, `SpawnSoundAtLocation` with looping
sounds, `URectLightComponent::SourceWidth` read back, `NewObject` with a class from a table. In-engine test:
`YellowRooms.Inn.Door`. Pictures of the level: `Docs/preview/level3-views.jpg` (the small path tracer again, not Unreal).

## Level 4

Starling Lane School: an old school with thick walls, patterned tiles and wooden shutters, on an afternoon that does not end.
A school is a common kind of place in the genre; this one's name, plan, look, tune, signs, clock and way out were made for this game.

### The map: tested here

- 500 x 320 m with about 128,000 m2 of floor: some 3,280 rooms (classrooms, stores, odd ones, staff rooms, libraries,
  gyms, assembly halls) and 13 yards of the same make at different angles.
- 4,067 doorways, 2,496 doors that stay shut, 2,531 rows of windows, 2,602 blackboards, 973 timetables, 2,220 wall clocks,
  about 20,900 pieces of furniture, none of them before a shut door, a drawing or a map.
- Every doorway can be passed, and what can be stood on can be walked to.
- At most 20 lamps are wanted at once (budget 40, 24 of them with shadows); in none of 300 places does a view want more than there are.

### The way out (this gives the answer away)

- Two shutters at the end of a corridor are closed. A large clock stands 120 to 215 m away on foot, stopped at twenty to six.
- Its two red wheels move the hands on by an hour and by five minutes; the sun outside every window moves with them.
- The right time is when today's lessons are over. Which day it is stands on every blackboard, as a sign. A timetable shows
  how many lessons that day has. A row of eight clocks in each staff room shows when each lesson ends.
- A wrong time: the clock strikes once for each lesson that is over by then. The right time: a bell, and the shutters open.
- Afterwards every clock in the building shows the new time. A save keeps it.
- The shutters lead on to Level 5.

### Shapes and collision: tested here

- 33 million triangles over the whole map, at most 439,000 in one chunk (the library with its books), at most 377 collision boxes in one.
- A chunk takes 15 ms to build at the median and 208 ms at most, on a worker thread (this container's CPU).

### The sun

There is no shadow map for it: each surface knows how it lies to the windows of its room (two extra texture coordinates), and
the material works out whether the sun gets there. The same sum exists in C++ (`school::SunThrough`) and in `yr_setup.py`
(`SUN_CODE`). The two were compared at two million points here: the largest difference was 0.0001. So furniture throws no
shadow in the sun, and the sun does not shine from one room through a doorway into the next.

### The game layer: not compiled

First to look at: the `Custom` nodes that `yr_setup.py` makes (if one fails, the material editor names it; sunlit surfaces would
turn to the grey default material), the height taken from the world position, the masked chalk, lights that shine sideways from
the windows, and the time it takes to rebuild the clock while its hands turn. `yr_setup.run()` has to be run once more after
building. In-engine test: `YellowRooms.School.Door`. Pictures: `Docs/preview/level4-views.jpg` (the small path tracer, not Unreal).

## Level 5

Tansy Cross: a shopping centre at night that is four ages old, one at a time: new, worn, left behind, in ruins.
A deserted shopping centre is a common kind of place in the genre; this one's name, plan, look, shop names, tune, ages and way
out were made for this game.

### The map: tested here

- 520 x 340 m with about 147,000 m2 of floor: some 3,730 rooms (1,690 shops, 1,700 stores, 310 odd ones), supermarkets, food
  halls, cinema lobbies, small patios, and narrow staff corridors behind the shops.
- 5,277 doorways, 3,170 shop signs, 1,128 shut rollers, 950 shop windows, 925 windows in the ceiling, 5,972 lamps, about 25,000 things.
- Every doorway can be passed, and 99.5 % of the floor a person fits on can be walked to, with and without the folded passages.
- At most 31 lamps are wanted at once in the first ages (budget 40, 24 of them with shadows); in 1 of 300 places a view wants more than there are.

### The way out (this gives the answer away)

- In the middle is the Well, a court with a dead escalator, and a way leads all round it. Once round it, the way the brass leaves
  in the floor grow (acorn, sapling, tree, stump), makes everything one age older; once round the other way, one age younger.
- The grille before the Well falls away only in the last age.
- The gate at the escalator hangs on two bolts, drawn by two handles far behind the shops (205 and 197 m on foot; painted lines
  on the floor lead there). One handle's room is shut off once the place is no longer new, the other's is boarded up while it
  is new. In the later ages both handles are rusted fast. What has been drawn stays drawn.
- A save keeps the age and the bolts. The gate leads on: for now back to Level 0.

### Shapes and collision: tested here, for each age

- 49 to 109 million triangles over the whole map, at most 1.49 million in one chunk (a full supermarket), at most 447 collision boxes in one.
- A chunk takes 18 to 45 ms to build at the median and 265 ms at most, on a worker thread (this container's CPU). When the age changes, one chunk is
  built again per frame while the light is low.

### The game layer: not compiled

First to look at: the cut-out moss and leaves (`M_YRMoss`, `M_YRLeaf`), the shop signs' glow (`M_YRLit`), the change of age (the
light dips for about a second and a half), whether the fill light's colour follows the age, and the music, which slows as the
place gets older. `yr_setup.run()` has to be run once more after building. In-engine test: `YellowRooms.Mall.Gate`. Pictures:
`Docs/preview/level5-views.jpg` (the small path tracer, not Unreal). In them the undersides of some leaves are nearly black.

## Level 6

Fennel Rise: an estate of houses on a misty night. A deserted suburb is a common kind of place in the genre; this one's name,
plan, houses, street names, signs, tune and way out were made for this game.

### The map: tested here

- 700 x 700 m with 281 streets (21.1 km): 704 houses that stand alone, 276 of them with rooms one can walk through, and 26
  grown together from 309 more; 3,459 rooms, 5,530 doorways and gaps in fences, 9,788 windows (light in 2,219).
- 3,563 lengths of fence, wall and hedge, 386 street lamps that burn and 239 that do not, about 23,300 things: trees, cars,
  letter boxes, garden things, furniture. Wardrobes, tall shelves and mirrors keep clear of the windows.
- Every doorway can be passed, and 99.3 % of the ground a person fits on can be walked to, with and without the folded passages.
- 293 signs. From the start to the locked front door it is 334 m on foot, and one never walks more than 108 m without a sign in view.
- At most 28 lamps are wanted at once (budget 40, 24 of them with shadows). In 1 of 300 places a view wants more shadows than
  there are; the farthest lamps then go without.

### The way out (this gives the answer away)

- Signs with two houses and an arrow lead to a pair of houses that look the same, down to the plants on their sills. A musical
  box plays in both, at the same moment.
- They are one house. Whoever raises the flag of the one's letter box raises the other's; whoever tries the one's front door is
  heard knocking at the other's.
- The one has rooms, and its back door stands open. Its front door is locked from inside: turn the latch, and the other's
  front door opens too. Behind that one lies the next place.
- Other pairs only look alike. In each something differs (a window, the chimney, the porch's rail, a light, the colour of the
  door), and their flags do not follow each other.
- A save keeps the latch and the flags. The way out leads on to Level 7.

### Shapes and collision: tested here

- 77 million triangles over the whole map, at most 211,000 in one chunk, at most 382 collision boxes in one.
- A chunk takes 13 ms to build at the median and 54 ms at most, on a worker thread (this container's CPU).
- What stops the player outdoors can be seen there: of 4,000 looks at a fence, hedge or house wall 32 found nothing drawn at that
  very spot (between two boards, past the rounded corner of a hedge). Rooms are closed all round.
- The two halves of the one house have the same shapes and colours to the last corner (1,964 corners compared); false pairs
  differ.

### The game layer: not compiled

First to look at: the mist (`AExponentialHeightFog`, spawned by the level; how far one can see and how bright the sky is), the
cut-out leaves (`M_YRCrown`), puddles on the road (`MI_YRAsphalt` from Level 1's concrete master), the lit windows (`MI_YRPanes`),
whether letter box flags swing the right way, and the two front doors. `yr_setup.run()` has to be run once more after building.
In-engine test: `YellowRooms.Suburb.FrontDoors`. Pictures: `Docs/preview/level6-views.jpg` (the small path tracer, not Unreal).

Everything within 56 m is kept built here, because one sees over fences and between houses: some 40 chunks and 2.5 million
triangles, more than most levels, and street lamps throw long shadows. On an integrated GPU this may well be the
slowest level so far; nobody has measured it. `SightM` in `UYRSuburbLevel::Take` and *Lighting (Level 6)* are the first things
to turn down.

## Level 7

Marram Baths: halls of tiles that open into one another, most of them under water. A flooded bath is a common kind of place in
the genre; this one's name, plan, tiles, water, sounds and way out were made for this game.

### The map: tested here

- 500 x 450 m, 195,000 m2 of floor: 4,680 halls, 6,375 doorways (3,581 arched), 2,219 rows of windows, 2,781 columns, 1,613
  flights of steps, 27 round passages cut through the rest, 10 folded passages, about 8,460 things. No corridors.
- 72 % of the floor lies 0.80 m down, under 0.34 m of water. Dry floors are joined to it by steps the player can walk.
- Every doorway can be passed, and 99.95 % of the floor a person fits on can be walked to. 16 more seeds build as well.
- From the start to the way out it is 282 m. At most 15 lamps are wanted at once (budget 40).

### The way out (this gives the answer away)

- Ripples start at one place and run on through every opening. Behind a column, on the side away from it, the water lies still
  (true of all 1,161 columns looked at). So the way to go is the way they come from.
- In about one place in seven a second set crosses the first: it only comes back off a wall. Where the water does not move at
  all, nothing leads on.
- They start in the middle of a dark round basin. Steps with two rails go down there under the water: that is the way out.
  Nothing has to be found, opened or changed. It leads on to Level 8.

### Shapes and collision: tested here

- 19.5 million triangles over the whole map, at most 82,700 in one chunk, at most 1,390 collision boxes in one.
- A chunk takes 10 ms to build at the median and 63 ms at most, on a worker thread (this container's CPU).
- Of 74,764 places one could stand on, all lie at the height the map says; 2 of them are within a hand of an edge.
- The water is drawn exactly where the floor is low, 140,813 m2 of it, and its corners carry the ripples the map says (a few
  dozen places right at a turn of their way do not).

### The game layer: not compiled

First to look at: the water (`M_YRRipple`: whether ripples run, which way, and whether windows show in it the right way up), the
sun on tiles and on the bed, whether one stands on the floor and not on the water, the steps in and out, the sound of wading,
and the screen going dark on the steps that lead on. `yr_setup.run()` has to be run once more after building. In-engine test:
`YellowRooms.Pools.Ground`. Pictures: `Docs/preview/level7-views.jpg` (the small path tracer, not Unreal).

One wades as fast as one walks, and nothing of the water shows round the legs. The bed seen through the water is painted
by the water's own material: things that stand in it are not seen under the surface.
Nobody has measured what this level costs on an integrated GPU.

## Level 8

An emergency staircase without an end, its landings, corridors, plant rooms and stores. Endless stairs are a common sight in the
genre; this one's plan, look, sounds and way out were made for this game.

### How it runs: one program for the tests, the previews and the game

This level and those after it are a `yr::stage::Stage` (`Mesh/YRStage.h`): C++ without Unreal that lays the level out, moves whoever
plays, knows the rule, and says what is to be seen and heard. The tests play it from the first step to the door. The game
(`UYRStageLevel`) only shows and sounds what it says. The engine lights nothing in it: the light of every lamp, its shadows and what
the walls throw back are worked out once and come with the meshes, so lamps cost nothing while one plays.

### The map: tested here

- Nine stairwells in 246 x 246 m, twenty storeys of 3.4 m, on every storey another net of corridors between four to six of the
  wells: some 40 km of corridors, 3,200 plant rooms, tank rooms, stores and locker rooms.
- The twenty storeys are a ring: below the lowest comes the highest again, for walking, for looking and for falling.
- 26 flights are behind gratings. Every landing with a door can still be reached if any one other flight is taken away, and
  after the ring is broken as well, wherever that happens. Checked for four numbers.
- 41 cans lie about, at least one near the start.

### The way out (this gives the answer away)

- A can dropped down the gap of any well comes past again from above every 4.7 s, seven times, then lands.
- In one well (more than 90 m from the start) a rail is bent into the gap; in some fifteen other places rails are bent back or torn, which does nothing.
  A can dropped above that end of it is caught. The ring breaks: one breath of darkness, and from then on every stair has a top and a bottom.
- At the bottom of that well stands an open door with daylight behind it. The two storeys above are lit.

### Shapes, light, sounds: tested here

- A part has at most 313,000 triangles (a room behind a door). At the start 50 parts are up, 39 of
  them different. Working one out takes 0.5 s on one core of this container, its light included; the first forty are ready before one arrives.
- No surface without light, no face turned away, no number that is none, in 48 parts at random and in all that is round the door.
- Eleven sounds of its own: the well, a step with its echo, the can in the hand, on a rail, on a landing, caught, the break, wind behind the door.

### The game layer: not compiled

First to look at: whether the walls are lit at all (materials `MI_YR<Surface>Own`, made by `yr_setup.run()`, which has to be run
once more), whether parts of the corridor ahead appear late, whether the can falls smoothly, and how many ms the F3 line says a
frame costs. In-engine test: `YellowRooms.Stage`. Pictures: `Docs/preview/level8-views.jpg`, `level8-map.jpg` (drawn here, not Unreal).

Nobody has measured what it costs on an integrated GPU.

It leads on to Level 9.

## Level 9

A sea without its water: mud flats under a white sky, channels deeper than a person, stranded ships, a breakwater. Dried seas and
ships on land are a common sight in the genre; this one's plan, look, sounds and way out were made for this game. It runs as a stage, like Level 8.

### The map: tested here

- 600 x 600 m. Past any edge it begins again on the other side, so nobody comes to an end of it and nothing marks one.
- 56 islands of mud between channels 2.75 m deep. One slides down a bank but cannot climb it; ramps lead up again. 30 footbridges and 18 dams
  of stone cross channels, 43 barges lie on their beds. 18 ships, 274 things stuck in the mud, 9 trails with 4,352 footprints.
- From nearly every square metre one comes back to the breakwater on foot, at low and at high water; where the map says no, the tests put
  somebody there and walk them out. Eight numbers build.

### The way out (this gives the answer away)

- All trails lead from the sea to the breakwater: people who came, it seems. Eight of them begin at a ship, and there is nothing at those ships.
- One was walked backwards: deep heels, short steps, and at one place the walker backed into a ship and went round it. Whoever made it did not come but left.
- Followed out from the breakwater it leads by that ship to a way down into an underground station, in the middle of the mud.
- Between the ship and the station lie channels no foot gets over. When one has come to that ship, or to five others, a horn sounds far off and
  in 95 s the water rises 2.30 m, at most 5 cm a second. Barges and ships lift and become crossings; dams and ramps go under.
- Water deeper than 40 cm carries one off, always to the nearest bank from where one can go on. Nobody drowns.
- One leaves prints oneself. While one does not look, a second line appears beside them, always a little behind.

### Shapes, light, sounds: tested here

- The ground is drawn in three finenesses; at the start 282 parts are up, 187 of them different.
- The sky's light and the shade of ships and banks come with the meshes. The haze, the wet mud's shine and the waves are worked out in the materials.
- Nine sounds of its own: wind over the mud, water, the horn, hulls that creak, steps on mud, planks and iron, a splash, the hall below.

### The game layer: not compiled

First to look at: whether the mud shines where it is wet and not everywhere (`M_YROwnMud`), whether the far ground ends in white and not in an
edge, whether the water moves without jumps, whether the ground changes its fineness visibly. In-engine test: `YellowRooms.Stage`.
Pictures: `Docs/preview/level9-views.jpg`, `level9-map.jpg` (drawn here, not Unreal).

Nobody has measured what it costs on an integrated GPU.

## Level 10

A train that does not stop, and behind it a station with nobody in it. Endless trains and empty stations are a common sight in the genre;
this train, its tunnel, the station's plan, look, sounds and way out were made for this game. It runs as a stage, like Levels 8 and 9.

### The map: tested here

- Fourteen cars of 13 m that close into a ring: whoever walks on through the last comes into the first. The train stands still and the tunnel moves
  past it: 1,092 m that begin again, 68 s for a round. A platform of 24 m goes by each time, and 14 other things in the tunnel wall.
- The station: two storeys of 400 x 300 m, 10 km of passages, seven platforms, four ticket halls, some 700 rooms, 18 stairs. Every place on
  foot reaches every other, also when any one of the stairs is taken away; four numbers build and were walked through.
- Trains pass the other platforms slowly and do not stop.
- The lamps of the tunnel never pass faster than three a second.

### The way out (this gives the answer away)

- The emergency brake can be pulled at the end of any car once the train is up to speed. It then slides 168.4 m before it stands, always the same.
- Pulled anywhere, the doors open on the tunnel wall. The first time, the lamps go out and only the emergency lamps come back: that is how the
  train stays. After 15 s the doors shut and it goes on.
- One of the things in the wall, a lit niche with one chair in it, lies 168.4 m before the platform. Pulled when the chair is beside one, a door
  comes to stand at the platform. Up to 0.4 s too early or too late still does; the platform is as long as two cars.
- In the station somebody has left bags. There are more of them the nearer one is to the airport, and each stands as it was let go of: its wheels ahead,
  its handle towards where it came from. The way ends in the hall of the airport's railway.

### Shapes, light, sounds: tested here

- 674 parts, at most 60 of them up at once while walking, the largest with 177,000 triangles.
- Straps swing with the train's speed and lean when it brakes; door leaves, handles and their lamps move.
- Nine sounds of its own: the car under way, the brakes, the station, joints of the rails, doors, a chime of three notes, the handle, the failing of the
  lamps, steps on tiles.

### The game layer: not compiled

First to look at: whether the tunnel goes by without jumps at 60 frames and at 30, whether the straps' and leaves' shapes sit where they should, whether
the ends of the train look closed while the first and last car are joined. In-engine test: `YellowRooms.Stage`.
Pictures: `Docs/preview/level10-views.jpg`, `level10-map.jpg` (drawn here, not Unreal).

Nobody has measured what it costs on an integrated GPU.

## Level 11

An airport in the white middle of nowhere: all its lamps are on, nobody is there, and no flight is called. Empty terminals are a common sight in
the genre; this airport's plan, look, sounds and way out were made for this game. It runs as a stage, like Levels 8 to 10.

### The map: tested here

- 600 x 500 m on two storeys, some 160,000 m2 of floor and 11 km of passages: a check-in hall of 244 x 50 m with four islands of desks, a long hall,
  security, six piers of 180 to 250 m, lounges, shops, offices, washrooms, stores; below them staff passages, the hall where baggage is sorted, and the
  baggage claim with three carousels. 30 to 34 gates, 15 stairs, 58 cases somebody has left.
- Every place on foot reaches every other, round the cases that stand about, also when any one of the stairs is taken away; four numbers build and were walked through.
- Beyond the panes: haze, the apron, aircraft at the gates.

### The rules

- Every gate is another gate of the same airport. In the middle of its bridge one walks on without a seam and comes out at the partner, in another pier; it is
  never one in sight. The light outside is another one then: there are five, and going back the same way brings the last one back.
- Cases can be carried, set down, and put on a belt at any desk. The first one that is put on a belt starts all of them, and the shutters of the sorting hall and
  the baggage claim go up. Belts and moving walks carry whoever stands on them.

### The way out (this gives the answer away)

- What has a tag leaves the airport by the belt behind the sorting hall. What has none is turned aside by an arm and comes out at the baggage claim: cases, and
  people as well. A reader over the belt shows which: green, or red. Whoever slips through behind a tagged case still comes round again at the end.
- Three cases have a tag. They stand at the far ends of three piers. The tag comes off, and it sticks to one's sleeve.
- With it on, one lies down among the baggage: the ride from a desk takes about two and a half minutes and ends beyond the wall.

### Shapes, light, sounds: tested here

- 1,677 parts, at most 53 of them up at once while walking, the largest with 224,000 triangles; bags, belts, shutters, flaps and the arm move.
- A floor of its own (large pale slabs) and twelve sounds: the airport's air, belts, moving walks, belts starting, shutters, the reader's two answers, a case taken
  and set down, rubber flaps, a tag torn off, steps on carpet.

### The game layer: not compiled

First to look at: whether the middle of a bridge is really without a seam (camera, sound and the parts behind one change in the same frame), whether bags ride on
their belts and not in them, and whether one is carried smoothly down the chutes at 30 frames. In-engine test: `YellowRooms.Stage`.
Pictures: `Docs/preview/level11-views.jpg`, `level11-map.jpg` (drawn here, not Unreal).

## Level 12

A museum whose pictures show nothing but its own rooms. Museums that lead one astray are a common idea; this museum's plan, look, pictures, sounds and way out were made for this game.
It runs as a stage, like Levels 8 to 11.

### The map: tested here

- 350 x 350 m, 370 to 460 rooms (four numbers), 5 to 7 km of passages. Six blocks of galleries that lie at different angles, with doorways between nearly all neighbours; between them passages, stores and staff rooms.
  At most four rooms have one doorway only.
- 14 rooms have no door at all. In the middle lies a yard behind glass; no door leads there either.
- 118 pictures on 380 to 450 hooks, and 23 large ones that are part of their walls.

### The rules

- A picture is the room it shows: whoever walks into it stands there, and looks the way the picture looks. Taken down and hung on another hook it leads there from that place.
- One carries one picture at a time. On a hook that is taken the two are changed.
- As soon as anything has been moved, the pictures show each other: what hangs where, one level deep. A picture is only painted anew while nobody looks at it.
- Every room without a door has a picture that shows it and a large one that leads out, so nobody can shut himself in; a test does 6,000 things at random on each of four maps.

### The way out (this gives the answer away)

- No picture shows the yard. But in a studio without a door, which is reached by a picture in another room without a door, stands an empty canvas.
- Four seconds after everybody has stopped looking at it, the canvas paints the farthest place it faces. In the long gallery across from the glass that is the yard.
- One walks into it, and out by the gate on the far side.

### Shapes, light, sounds: tested here

- 324 parts of the building (the largest 137,000 corners, 14.7 million triangles in all) and one for each hook; at most 42 up at once on the whole way.
- **The pictures are painted from the map**, not from photographs: rays from the picture's place into the plan, its furniture and lamps, in the colours and light the room has. Near by a picture has up to
  21,500 triangles, from afar 9,900. A fine one takes some 0.14 s on a worker.
- Two textures (a damask wall covering and oil paint) and seven sounds: the museum's air, a picture taken down and hung, walking through paint, the canvas painting itself, something shifting far away, a creaking board.
- The whole way takes some three minutes for somebody who knows it.

### The game layer: not compiled

First to look at: whether the step into a picture is free of a jerk (the room behind is made and hidden before), whether the picture under one's arm keeps out of walls, and whether a picture that has changed
appears without a gap. In-engine test: `YellowRooms.Stage`. Pictures: `Docs/preview/level12-views.jpg`, `level12-map.jpg` (drawn here, not Unreal).

Nobody has measured what it costs on an integrated GPU.

Nobody has measured what it costs on an integrated GPU.

## Doorways that were walls (Levels 3 to 6 and 8, repaired with Level 10)

The tests of Level 10 found rooms nobody could get into. Where two rooms are parted by a wall of only 15 cm, the program that fills in what cannot be
reached sometimes took the doorway itself for unreachable, because no point of its 25 cm raster lay in it, and walled it up. Now a doorway is judged by its two sides
(`Kit::Join` in `YRPlanKit.cpp`). In the maps of the game's own number this gives back 443 shapes in Level 3 (245 of them doorways, the others rooms
behind them), 31 in Level 4, 24 in Level 5 and 115 in Level 6; Level 8 is changed only for other numbers. Those maps now differ a little from the
pictures in `Docs/preview`, and saves made in them before begin their level again.

Two things follow from the rooms that are open again. In Level 3, five of 300 places tried now see more lit lamps than the game keeps lights for (16, for
up to 6 of 300 the test allows; it was 4), so a far lamp may come on a little late there. In Level 4 one map had been left without a washing trough in any yard;
troughs may now be narrower where there is no wall for a wide one, and every map tried has 9 to 11 of them.

## Level 13

Bryony Court: courtyards indoors, with walls that are nothing but windows, and layers of small rooms behind those. Too many
windows that all look alike are a common sight in the genre; this one's name, plan, look, sounds and way out were made for this game.

### The map: tested here

- 360 x 300 m: 5,966 rooms and corridors on 86,769 m2, 30 yards of together 12,632 m2, each facing another way, 6,522 doorways,
  14 folded passages, 2,647 lamps, 14,574 things.
- 712 stretches of wall with four windows each, one above the other. On the ground floor 399 have their curtains drawn, 105 are
  open on a room one can see into (and go into, by its door), 144 can have a scene behind them, 64 are gates.
- Every doorway can be passed. 98.52 % of the floor can be walked to; the rest lies behind the windows with scenes. 6 more seeds build as well.
- From the start to the right yard it is 387 m. At most 31 lamps are wanted at once (budget 40).

### The rules

- Behind the open windows lie pieces of the thirteen levels before this one, 0 to 12. At first every one of them is as it was before
  the player came: the canvas empty, the picture crooked, the sea away. However often the windows change by themselves, that stays so.
- One can climb in at any window whose curtains are open, and comes out at the window on the other side of the same yard.
- **The one large change:** the first time somebody climbs through, it is dark for a moment, all curtain rings there are run on their
  rails, and from then on the windows show what has been done. Three things can be seen in each place: in the inn, for one, the
  picture hangs straight, the lever is down and the barred door stands open.
- When the windows of a yard have been seen and then been out of sight for 0.7 s, other ones are open.

### The way out (this gives the answer away)

- 12 yards show none of the three things (406 m from the right one, on average), 10 one at a time (257 m), 7 two (144 m). One window of
  one yard shows a place with all three as **this** player left it: that is the way out. It is never the same window twice running.
- Beside it another shows the same place, also with all three things done, but by somebody else: another can hangs on the rail, another
  ship floats, the chairs of the train are another colour, another case was opened, another picture stands against the wall.
- What counts is what the player really did in Levels 8 to 12: the colour of the can that caught (5), the ship at which the tide turned (6),
  the car and the side of the brake (8), the case the tag came off (12), the wall the canvas was hung on (7). The place behind the right
  window is one of these. Whoever starts in Level 13 without having played them gets one of the thirteen, and no second one like it.
- Two ways that look much the same from outside never hang side by side (`court::Unlike`): a greenish can and a bluish one, a teal seat and a blue one.
- The pale path of each yard leads to the gate that is on the way to the right one.
- It leads back to Level 0: there is no level after it. (Built as Level 8 and moved to the end when the stairs took that number.)

### Shapes and collision: tested here

- 32.7 million triangles over the whole map, at most 279,000 in one chunk, at most 530 collision boxes in one.
- A chunk takes 23 ms to build at the median, 156 ms at most, on a worker thread; the windows of a yard 31 ms at most (this container's CPU).
- What a window shows is a room built at its true size, 4.4 to 6.5 m deep (the sea much more), and then pressed into 2.4 m so that from 2 m before the
  window it looks as deep as it is. From the side it looks a little shallower. It has no gaps from any side one can look in from.
- Thirteen scenes of 2,010 to 15,170 triangles. Each of the three things changes at least 0.12 % of what is seen through the window from 2 m straight
  before it (some 28 by 28 points on a screen of 1920 x 1080, for the smallest) and at least 0.20 % of the window from 5 m. From one side some of
  them are hidden.
- The ways in which Levels 8 to 12 can have been left differ in at least 0.34 % of what is seen from 2 m, except the pairs that never hang side by side.
- The levels' own whole-way tests check what each of them says was done (`Stage::Deed`), and that a save keeps it.
- Nobody can walk through a window. Climbing is a fade, not a movement.

### The game layer: not compiled

First to look at: whether scenes stand in their windows as soon as a yard comes into view, whether they look like rooms, the
curtains with a light behind them (`MI_YRDrape`), windows changing behind one's back and never in sight, all of them changing at the first climb, climbing in at a wrong
one (dark, then the other side of the yard, looking into it) and at the right one. `yr_setup.run()` has to be run once more
after building. In-engine test: `YellowRooms.Court.Windows`. Pictures: `Docs/preview/level13-views.jpg`, and every window before and after in
`Docs/preview/level13-windows.jpg` (the small path tracer, not Unreal).

What was done is handed on by `UYRWorldSubsystem` (`Deeds`, one number a level, written when a level is left, kept in the save) to
`UYRCourtLevel::Remember`. To check on the PC: leave Level 8 with a red can, go on to 13, climb through any window, and look for a red one.
A save made in Level 13 before this change does not fit any more and starts at its beginning.
Sight reaches 75 m here, so that the far side of a yard is always there. Nobody has measured what that costs on an integrated GPU.

## The detail pass (Levels 2 to 8)

After all seven levels stood, each was looked at in random views and what was bare or odd was mended. The user chose:
moderately fuller rooms (some stay bare), soft wear, the dark places as dark as they were, clear water in Level 7.

- **Level 2**: pipes that ended in the open now run into walls or are capped; boxes, brackets, papers and stains in the tunnels.
- **Level 3**: chairs at the tables, dressers and wardrobes in guest rooms, linen rooms with shelves full.
- **Level 4**: rooms that had no use now have one; coats, notices and drawings in the corridors.
- **Level 5**: goods on the walls of shops, ends on the shelves, papers left in the empty ones.
- **Level 6**: trees with leaves, kerbs, drains, wires between poles, windows in blank walls; nothing stands before one's eyes at the start.
- **Level 7**: clear water with the bed's tiles seen wavering through it (painted by the water's material), more in the dry rooms.
- **Level 13**: rooms with a use each, washing lines in the yards, moss with smaller cushions so that it does not repeat.
- **All**: stains, cracks, lifted wallpaper, dropped papers; cracks one could see through between walls are closed.

This costs triangles: 1.2 to 2.4 times as many as before. Only `stat unit` on the PC can tell what that means there. The first
things to try are the distance at which chunks are built (`SightM` in each level's `Take`) and *Shadowed Lights*.
`Docs/preview/level*-map.jpg` shows each map from above, `Docs/preview/level*-views.jpg` about twelve places in it (drawn here, not in Unreal).

## The realism pass (all levels)

The user asked for it as realistic as possible, and not to hold back for the laptop. The laptop's way of running it stays as the fallback.

What was done (how it works: `ARCHITECTURE.md`, from "Surfaces" on):

- **Surfaces**: 50 of them at 2K to 4K with relief, roughness and shade in their hollows, drawn on the PC by `yr_setup.run()`. Most were drawn anew to be
  looked at from close by: carpets are single loops and tufts of twisted yarn, wood has rings, knots and pores, asphalt and bare ground are stones and crumbs with a few
  old leaves, concrete keeps the marks of its boards and its trowel, bricks have folds and burnt pores, boards lose their paint along the grain, the lagging of
  pipes is wound cloth under paint, the sea bed has ripples, prints of worms and shells, its banks run down in rills. The mean colour was held to what it was, so
  no level gets brighter or darker by it.
- **Paint that comes off**: painted walls and painted metal are two materials, one over the other. Where the wall is damp the paint cracks into plates, curls up at
  their edges and shows the plaster under it; metal rusts where it was chipped, and rust runs down from there. A picture alone cannot do that: it would repeat.
  What somebody looks after (signs, the airport's halls) keeps all of its paint.
- **Mirrors** (`Surface::Mirror`): over washbasins, in the inn, in shops. With real light they show the room; without it they stay a dull grey, since only what is
  on the screen could be shown. Old ones are blind at the edges. The player has no body, so one does not see oneself.
- **Shapes**: round things are round (nowhere more than .8 mm off, unless they would need more than 72 sides), edges are taken off, and nothing has a missing side: frames,
  casings, drawers, hems and undersides were gone over level by level. What is soft has truly round edges. Books and goods are things with a depth instead of one painted strip a shelf; coats, shirts
  and dresses hang in folds, curtains in folds that differ; shoes stand in pairs; towels and bedding are folded cloth; sofas are stuffed; sacks are tied, bags have straps, the museum's figures
  stand under a veil in folds, the wreckage on the sea bed lies between real stones.
- **Cars** (Levels 1, 6, 9): built anew from one closed skin each: doors, bonnet and boot with their gaps, lamps with reflectors, wheel arches, tyres and rims, mirrors, wipers.
  One sees through their dusty panes (`M_YRDustyGlass`) to the seats, the wheel and the belts. No make in particular; the number plates are blank. The panes of
  cars had no material at all in Level 9 until now, and the cars there stood in the mud as if washed: they are caked in silt up to where they once sank in, with weed over
  it, their panes are blind, and rust has eaten through the paint in patches. The sea has laid mud against them and against the roofs that look out of its bed.
- **Plants** (Levels 4, 5, 6, 11, 13): trees grow from a trunk over boughs to twigs and carry leaves in sprays, seen against the light they glow; hedges are leaves and not a
  box with a picture of leaves; ivy creeps in shoots with a stem and keeps clear of windows; potted plants are six kinds in four states, from fresh to dead; leaves
  have fallen under trees and drifted against walls. In Level 13 the moss is a thick carpet with cushions, and creeps up the walls, the benches and the urns.
- **Shops** (Level 5): 948 windows were a pane with one of six painted pictures behind it. Now they are let into the wall, up to 0.62 m deep, and dressed with what is sold there:
  clothes on forms, shoes, books, toys, cakes, crockery, records, a furnished corner. Each has a lamp of its own: all burn in the first age, most in the second. From age to age they lose things; in the
  last ages some are boarded up, their panes broken, with weeds between what was left. Vending machines and ticket booths (Levels 5, 10, 11) are things to look into, with cans on
  their spirals and a lit front. The mall's machines had stood with their fronts to the wall. The checkouts of its supermarkets were white boxes with a till stuck inside the belt;
  now they have a belt between steel rails, a pane to draw things over, a slope to pack on, trays with goods, keys, a screen and paper for the cashier, and the number of the lane on a lamp.
- **Pipes** (Level 2): pipes go round corners in swept elbows, are bolted together at flanges, and have valves and dials; boilers are riveted plates with a door, a water glass and
  lagging; tanks have man-lids, pumps a base, barrels their rings.
- **Level 0**: a metal angle where ceiling meets wall, a baseboard with its edge taken off, ceiling panels that hang a little uneven, sprinklers,
  smoke detectors, louvred intakes and sockets here and there, holes that show the layers of the floor they are broken through, round arches.
- **Level 13**: the moss swells over the ground and stops at the paths; closed windows have panes.
- **Level 10**: a row of gates stands open in the last hall, before its wall of glass, and the hall is no longer glaring.
- **Level 11**: the check-in counters and the desks at the gates were white boxes. They are furniture now: boards of wood over a foot of steel, a shelf of stone, and behind it
  a desk with a dark screen, a keyboard, a telephone, a printer for baggage tags, drawers and a bin; over some of them a yellow panel is still lit. Columns are sheet metal in shells with
  a steel foot, some with a poster bent round them. The ceilings carry air outlets, loudspeakers, smoke detectors and camera domes; strips of steel divide the stone floor, which is darker than it was.
- **Level 8**: in a room whose lamp is dead its two ends still glow, so that one finds the way out again. Such rooms had pale spots in their corners that nothing lit;
  they are gone (`ARCHITECTURE.md`, "The light in a room").
- **Level 12**: the pattern of the cloth on the walls was cut off along every length; its stems and leaves now reach over into the next one.
- **What hangs on walls** goes before the rails, which stop on both sides of it. Every tenth picture of the inn and every twentieth drawing of the school hung behind a
  wardrobe, a mirror or a cupboard, 137 numbered doors of the inn and 443 shut doors of the school had something standing before them, and one in twenty windows of the
  houses was hidden by a wardrobe or a shelf; none of that any more (5 windows of 6,810 are left). Wall shelves no longer run through the mirrors of chests of drawers (Levels 3, 6, 13).
- **Light**: with a card that traces rays, Lumen, shadows from up to 96 lamps, reflections. Levels 0.5 and 8 to 12 bring finer light of their own:
  soft edges of shadows, corners that darken, relief and sheen by where the light comes from, glass, walls that hold light in their corners.
- **Dark rooms**: a room of Levels 10 to 12 whose lamps are all dead or too weak now always has one that burns.
- **Flicker**: faces that lay in one place were set apart, within a piece and between neighbours. In the suburb that was 3,026 m2, in the airport 1,067, in the
  car park 57, in Level 0 23; what is left is 0 to 4 m2 a level, in strips of a few square centimetres that do not show.
- **Building the map while walking** (Levels 2 to 7 and 13) happens on worker threads now, as it already did in Levels 8 to 12. Round, full shapes cost triangles, two to six
  times as many as before the pass, and in the shopping centre while its shops are still full ten times (millions a level; the piece with the most):

  | Level | Before | Now |
  |---|---|---|
  | 1 | 0.6 (30,700) | 2.4 (116,515: a hall with cars) |
  | 2 | 11.0 (38,848) | 67.4 (258,720) |
  | 3 | 16.7 (87,804) | 53.9 (211,294) |
  | 4 | 13.0 (104,122) | 33.2 (439,320: the library) |
  | 5, first age | 9.6 (84,534) | 108.6 (1,494,281: a supermarket) |
  | 5, second | 9.3 (77,656) | 91.9 (1,265,213) |
  | 5, third | 8.1 (67,695) | 49.4 (670,887) |
  | 5, last | 7.7 (62,589) | 53.3 (734,846) |
  | 6 | 13.4 (43,158) | 77.3 (210,787) |
  | 7 | 8.9 (35,480) | 19.5 (82,699) |
  | 13 | 9.0 (53,584) | 32.7 (278,533) |
- **Camera**: a little glow round lamps (0.3), slightly darker corners (0.18), faint grain (0.12). No fringes, blur or fog.

**Tested here:** the maps' relief points the way it should and matches its colour picture (`yr_relief_tests`); no picture has a seam: the step over its edge is held against every
other step in it (`yr_asset_tests`; this found the cloth above and a joint in Level 13's limewashed walls); every corner knows where its light comes from and
that direction lies in its surface; no picture is pulled; no two faces share a place; every mesh is the same each time; what is rounded, moulded, sewn or bent is
closed and seen from its right side, each shape by itself in many sizes (`yr_shape_tests`). The shaders are checked by running their
code on the CPU, the material script and the game code against stand-ins for the engine.

**Not tried in Unreal at all.** The names of the settings and nodes were taken from memory and from what search engines quote of Epic's documentation, which cannot be opened from here. What to
look at first:

1. The log line `LogYRLight: Real light: ...`. It says whether the project and the card allow it.
2. Without a card that traces rays: does the project still open and look as before? `r.RayTracing=True` and shader model 6 are new in `Config/DefaultEngine.ini`.
   If it does not, set `r.RayTracing=False` there.
3. `yr_setup.run()`: errors about a material property or node by name. The script reports what it had to leave out.
4. With such a card: whether procedural meshes really show up in traced light (`r.RayTracing.Geometry.ProceduralMeshes`). If rooms are pitch black
   apart from their lamps, set *Real Light* to *Never* and say so.
5. Brightness with real light. The gains (`...RealGain`, `...RealFill`) come from a path tracer that is not Unreal.
6. `stat unit` in Levels 9 to 12 while walking: their pieces have up to 224,000 triangles, and two are handed over per frame.

## Creatures

After the Backrooms wiki's entries 3, 4, 5, 6, 8, 9, 10, 15, 67 and 232. Who wrote those, what was taken and what was not: `CREDITS.md`. The whole
game is under CC BY-SA 3.0 because of them (`LICENSE`).

| Creature | Where | At most | What it does |
|---|---|---|---|
| Hound | Level 1 | 1 | hunts by sight and hearing; crouches and growls while it is looked in the face, for six seconds in all; runs at 3.2 m/s and tires |
| Smiler | Level 2 | 2 | eyes and teeth in the dark; stays where it is while one looks; comes after one who runs near it, turns their back and hurries off, or walks up to it; does not enter light |
| Skin-stealer | Levels 1, 3 | 1, 2 | walks about as a person; hungry, or stood too close to, it slips out of the skin and gives chase; having lost its prey it searches, then goes away |
| Faceling | Levels 4, 5, 6 | 4, 6, 4 | people without faces; harmless unless crowded for three seconds or run into; then those near by push, and the third push is one too many |
| Wretch | Levels 2, 6 | 2, 2 | shuffles about and moans; sees badly, hears well, calls the other one; runs at 2.85 m/s for four and a half seconds, then stands bent over for nine, and cannot run again for half a minute |
| Duller | Levels 3, 4, 13 | 1 each | tall and thin, keeps behind walls near the player; seen, it runs at 3.5 m/s; with only a wall between, an arm comes through, slowly |
| Partygoer | Levels 5, 13 | 1, 1 | yellow, with a painted smile; waves, comes nearer (slower while looked at), and runs once one runs or it is within 2.3 m |
| Drowner | Level 7 | 3 | a raincoat under the water; gets up when somebody wades within 3.4 m; 2.9 m/s in water, 1.7 on dry floor |
| Clump | Levels 2, 3 | 1, 1 | a knot of limbs; nearer than 2.1 m it lifts one as a warning, 1.3 s later it goes for one, for four and a half seconds |
| Deathmoth | Level 1 | 5 | flies round lamps; the big ones go for whoever stays under their lamp for four seconds, and four hits are too many; in the dark they give up |

Levels 0, 0.5 and 8 to 12 have none. There are no weapons, no wounds and no blood. Being caught is a blackout: one wakes up
some way back along one's own path, with everything done in the level still done.

### Behaviour: tested here (`YRBeast`)

- Ways round walls and furniture on a grid of 0.25 m, at most one search a step. What a step costs is printed by the tests.
- Nothing appears in sight or in a wall, nothing jumps: 27 minutes of walking about in each level.
- A smiler lets one go who backs away, comes after one who runs, and stops at the light. A hound holds off while it is stared at.
- Found while filming them: creatures that wander used up the step's one search on choosing a place and then had no way to it, so that
  they mostly stood. They keep the way now, and a test measures how far they get.

- One who runs gets away: some thirty runs from each creature in each level, at the player's 3.4 m/s. At most a quarter are caught (starts where the
  only way out leads past the creature are left out). That test showed that a wretch had its breath back too soon, and a creature pushed
  back out of the player's way could jump half a metre through a wall's corner; both are mended.

### Movement: tested here (`YRMotion`, `YRBeastWalk.cpp`, `YRBeastPose.cpp`)

- Whoever goes on two feet moves after recordings of real people: 162 stretches, eleven minutes in all, of 40 recordings of 100STYLE (CC BY 4.0,
  see `CREDITS.md`), with their starts, stops, turns and changes of pace. Nothing is a loop any more. Several times a second a creature looks
  through everything it may do for the moment that fits best to how it holds itself and to where it is going, and passes over to that.
- A foot that stands stays where it was set down until it is lifted, also while the body turns, and bends at the ball: it slides by 0.002 to
  0.023 m a step. Before, feet slid at up to 4 m/s for moments, bodies turned at up to 430 degrees a second, and legs went on walking while
  the body stood.
- No recording of a four-legged animal with a licence that fits was found. The hound and the clump are worked out by hand: each hand and foot
  is set down for itself, shoulders and hips ride over their own limbs, and the body has weight and gives when it lands.
- Ways have round corners. Shoulders, hips and head turn one after another; a turn on the spot is made of steps. The drowner sits up, draws its
  feet in and stands before it turns; the skin-stealer climbs out of its skin, which sinks to the floor and stays there.
- Whoever meets somebody sees it coming and walks round them. Where there is no room, one of the two stands aside.
- Measured in every kind and mood, thirty times a second: no bone's turning changes by more than 60 rad/s from one picture to the next, nobody goes
  sideways by more than 25 degrees for long, hands keep out of the clothes, and a face in the dark does not shake.
- Found by these tests: a creature that had reached a place with a last bit of its way left never looked for the next place, and stood there for
  good. Two that met in a narrow door stood against each other for ever. Both have a test of their own now.

### Bodies: tested here (`YRBeastMesh`)

- Skin-stealers, facelings, drowners, hounds, wretches, dullers and the limbs of a clump are real human shapes now (`YRFigure`, from
  MakeHuman's CC0 mesh; before, they were put together from rounded lumps): faces with lids, lips and teeth, hands with nails, ribs and
  knees. Clothes are laid over that shape. A partygoer's trunk, legs and arms down to the wrists are too.
  Its head is a skull with hide drawn over it, with a slit and two holes in it and somebody's eyes and teeth behind; its arms turn into
  a lamprey's (seven gill holes, a funnel with five rings of hooks), as the wiki describes. The moth and the smiler are as they were.
- One takes up to 1.5 s to make here, a partygoer 3.7 s (half of what it was: most of that went into measuring the empty air round it), on a
  worker thread; there is a gap that long before a creature nobody has met yet can be seen.
- Built from bones, flesh and cloth, moved by the joints; feet stay where they are set down while the body passes over them.
- Tied-up hair starts at the nape, is wound round its knot, and goes with the head when that bends.
- Found while filming them: bodies drawn by `BeastPiece`, and turned heads everywhere, were turned the wrong way about. A test now
  compares where they look with where the plan says. The grin was too small and too dim to be seen at ten metres: it is 1.45 times as large,
  and its light went from 14 to 160.

### The game layer: not compiled

- `UYRCreatures` keeps the `Pack` of the open level, `AYRCreature` shows one of them. Bodies are built and posed on worker threads; near ones
  fine, far ones coarse. What can only be judged in the engine: whether posing keeps up with the picture, how the skin's light
  looks, whether the sounds seem to come from the right place, whether the push feels right.

### Look: previewed here

Stills and a film were drawn from the game's own maps, bodies and behaviour code by a separate program. They are not Unreal pictures.

## GPU cost (integrated GPU laptop)

Measured by the user with `stat unit`, before the changes below: GPU 104-120 ms (about 9 fps) at default
quality, 55 ms with `scalability 1`. There is no `stat gpu` breakdown yet.

Changed then, each with the same picture by design (**not measured in UE yet**):

- No Lumen: it lit nothing here, because it could not see procedural meshes without traced rays. (With a card that traces rays it now runs, see above.)
- No screen-space ambient occlusion in its place: there is no indirect light for it. Screen-space reflections are on again since the realism pass,
  for wet floors, tiles and glass.
- Ambient fill from two directional lights instead of four. The light on each of the six axis-aligned
  directions is unchanged (computed); only the curved undersides of arches get a slightly different fill.

Tried on the old layout and dropped (it pays on the new one, see "Level fixes"): leaving off the pool lights that cannot reach any visible surface. Simulated on the
start world and two other seeds (120 views each), it cut light evaluations per pixel by about 10 % and lights
on from about 22 to 18, for 2-3 ms of CPU per refresh (worst 9 ms).

The simulation gives about 5.6 shadowed rect lights per pixel, so shadows (virtual shadow maps) and
anti-aliasing (TSR) are the next suspects. Neither is changed: both can be compared at run time with
`r.Shadow.Virtual.Enable 0` and `r.AntiAliasingMethod 2`, and the choice should follow the measurement.

The realism pass makes this laptop slower, not faster: more triangles, two more pictures per surface, screen-space reflections. How much is not known.

## Unverified, and what could break first

The highest-risk API uses, as checked at source level. The UE 5.9 API documentation could not be
reached from this environment, so these are judged against UE 5.4–5.7.

1. **Real light** (`YRRealLight`): the console variables in `Config/DefaultEngine.ini`, `GRHIGlobals.RayTracing.Supported`, and Lumen
   seeing procedural meshes by traced rays. See "The realism pass".
2. **Creatures** (`AYRCreature`): `UpdateMeshSection` with up to 140 000 vertices each frame for every creature near by, and Lumen's traced rays
   following a mesh that changes its shape. If it stutters, set *Creatures* off to see what they cost.
2. **Face winding convention.** The mesher emits faces whose (B−A)×(C−A) points along the normal in
   Unreal's frame (the same convention the 5.4 layer used).
   - Settled in the first run: the engine needs the reverse, so *Flip Winding* is on by default.
3. **`UYRCollisionSet`**: a primitive component with its own `UBodySetup` of box elements, and no
   render proxy. Collision profile, `RecreatePhysicsState` and the body setup's lifetime need
   confirming.
   - Check: the `Region.CollisionImmediate` automation test.
4. **`FYRWorldTickFunction`** (USTRUCT subclass of `FTickFunction`, registered on the persistent
   level) and its use as a prerequisite of the pawn and its movement component.
5. **Enhanced Input objects created at runtime** (actions, modifiers, mapping context).
6. **Exposure:** histogram auto exposure with min = max = `ExposureEV100`, plus the troffer lumen
   value. Both are first guesses that need tuning on screen.
7. **`yr_setup.py`:** names of material expression properties and texture/sound properties in the
   5.9 Python API.
8. **`EAutomationTestFlags`** used as a constexpr flag set; this type changed in 5.5.
9. **Single game module.** The core and the mesher are compiled inside `YellowRooms` with
   `bUseUnity = false`. If UBT in 5.9 still merges them, or a core file collides with an engine
   macro, the error shows up in a `Spatial/` or `Meshing/` file. Fix it in the build settings, not
   in the core.

## Source review fixes applied before release

An independent source-level review of the Unreal layer (it did not compile either) found these
issues. All are fixed in this version.

| Issue | Fix |
|---|---|
| **Link blocker:** `YRSpatial` and `YRMeshing` as separate modules with no `*_API` exports. In the modular editor build they are separate DLLs, so the game module could not link against them. | Both are compiled into the game module (`Docs/ARCHITECTURE.md`). The core files are unchanged. |
| A local `Owner` shadowed `AActor::Owner` (a -Wshadow error in UBT). | Renamed to `OwnerRegion`. |
| The macro texture is imported as masks, but was sampled as linear colour. | `SAMPLERTYPE_MASKS`. |
| Missing includes (`Engine/World.h`, `Camera/PlayerCameraManager.h`). | Added. |
| The director judged visibility from the viewpoint before a seam or fall-recovery teleport. | The viewpoint is read after both. |
| Pooled region actors kept their hidden Lumen proxies and collision boxes. | `AYRRegionActor::Park()` clears both on release. |
| Rect light yaw was swapped, so the long side lay across the troffer. | `bAlongX ? 90 : 0`. |
| The gamepad look stick had no dead zone, inverted pitch and frame-rate-dependent speed. | Dead zone, negate Y, scalar, scale by delta time. |
| The crouched camera stayed at the standing offset. | Camera Z follows `BaseEyeHeight` on crouch and uncrouch; crouched eye 1.05 m (0.95 m since the eye was lowered). |
| Load replaced the world while the director still referenced it, and kept velocity and crouch. | Director reset first; crouch and velocity cleared. |
| Spawn-name outer was the world, not the level the actors spawn into. | `PersistentLevel`. |
| Lens custom data used `MarkRenderStateDirty` (rebuilds the whole render state). | Last `SetCustomDataValue` marks dirty. |
| Tick prerequisites were never removed. | `UnhookPawn` on pawn change and on deinitialize. |
| An empty collision set still handed physics a body setup. | `GetBodySetup` returns null with no boxes. |
| Mouse pitch relies on the legacy input scales. | `bEnableLegacyInputScales=True` stated in `DefaultInput.ini`. |

**Known issue in the untouched UE 5.4 project:** it has the same module link problem. Its
`YRSpatial` is a separate module without exports, so its modular editor build is expected to fail
at link time. It was not changed, as required. If that project is to be used, the same fix applies.

**Fallback materials:** if `yr_setup.py` has not been run, each surface gets a flat-colour dynamic
instance of the engine's basic shape material. Walls, floors and ceilings still show, but with no
texture, and the lenses glow only through the rect lights. Run the setup script before judging
the look.

## First run checklist (UE 5.9)

1. Build `YellowRoomsEditor` (README). Keep the complete error list if it fails.
2. Run `import yr_setup; yr_setup.run()`. Check the Output Log for `[yr_setup] done`.
3. Run `Automation RunTests YellowRooms`. Expected: all 16 tests pass, from
   `Region.RebuildLifecycle` to `Core.Conversion`, one or more for each level.
4. Play:
   - you start standing on carpet, facing an opening;
   - walls are visible from inside;
   - F3 shows `fall recoveries 0`.
5. Walk for at least 10 minutes:
   - through arches, pillar halls and the unlit section;
   - across passage seams (F3 counts `seams`);
   - checking that you never fall, never pass through a wall, and never see a hole in a long view
     (boundary stand-ins).
6. Look for light leaking through walls next to dark rooms, above all at the foot of walls, and check that ceilings
   are about as bright as before (see "Light at the foot of walls"). Check the cost with `stat gpu` and
   `stat unit`, and tune `LightBudget` and `ShadowedLights`.
7. F5, walk away, F9: you should reappear on the floor with the same surroundings.
8. Level 1: *Start Level* = Level 1, Play. You start in a parking aisle between columns C11 and D11. Look for: a
   concrete floor with painted lines (not a flat grey: that means step 2 was not repeated), readable column numbers
   that are not mirrored, tubes that light the ceiling, crates and columns you cannot walk through, doors that stay
   shut, dark puddles that mirror only the tubes. Then `stat unit`.

9. Creatures: *Start Level* = Level 5, Play, and walk about for a minute. Look for: people without faces who walk and stand about, feet
   that do not slide, heads that turn towards you (not away). F3 names the creatures and how far off they are. Then Level 2: a grin at
   the end of a dark passage; back away from it. Then Level 1: stare at the hound; then run from it, and see whether you wake up further back.
   Level 7: wade into the deep water and wait. Level 3: a tall thin figure that runs away when seen.

## Sound (December 2026)

Before: a hum of five pure sine tones, voices and steps worked out by formulas, no room, no distance, no walls, and no steps at all in
Levels 0 to 7 and 13. Now:

- **Recordings.** 114 files are cut from 44 sets of CC0 recordings (`Tools/Sounds/make_sounds.py`, credited in `CREDITS.md`): creatures,
  steps, doors, water, wind, the air of the places. What is heard again and again exists two to five times over and never comes twice running.
- **Lamps.** The buzz is worked out from what makes it: a choke pulled 120 times a second, dozens of unsteady overtones, loose sheet metal.
  `S_YRHumLoop` is all lamps of a floor from everywhere; `S_YRLampLoop` hangs under the four nearest lamps, each a little different in
  pitch, and stops and starts with the lamp's flicker.
- **Level 0** has air of its own now (`S_YRRoomLoop`).
- **Steps** of the player on carpet, wood, concrete or tiles, as the floor of the room is, in Levels 0 to 7 and 13, by pace, softer when crouching.
- **Something far off**, every one to three minutes in Levels 0 to 5 and 13: a door, a thud, something dragged, steps, a lift. Nothing is ever there.
- **Rooms** (`YRAcoustics`): each level answers for its own length of time; sounds grow dull with distance and behind walls.

Tested here: every recorded file is there, has its length and loudness, no offset, no clipping, no jump where a loop begins again; the
game code was checked against stand-ins of the engine's classes. **Not tested:** nothing was compiled or heard in Unreal, and the
sounds were judged by measurement and spectrum, not by ear. First to look at in the build: the names in `FSoundAttenuationSettings`
(`OcclusionTraceChannel`, `ReverbSendMethod`, `LPFFrequencyAtMax`) and `UReverbEffect`. New files need `yr_setup.run()` once more.
To make the sounds again: put each set of `Tools/Sounds/sources.txt` into a folder of its name and run the script.

## Not in this milestone

- More creatures of the wiki (some 200 are listed there), and any in Levels 0, 0.5 and 8 to 12.
- Levels 0 and 1 at the size of the later ones (500 x 500 m).
- Menus.
- Packaging.
- Final material tuning.
