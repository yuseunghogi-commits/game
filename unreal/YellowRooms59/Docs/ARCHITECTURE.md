# Architecture (UE 5.9 game layer)

## Three layers, one direction of dependency

```
Spatial/ (C++17, no Unreal)       Meshing/ (C++17, no Unreal)           Public/, Private/ (Unreal)
--------------------------------  ------------------------------------  --------------------------------------
yr::World    regions, topology,   yr::mesh::BuildRegion(world, r)       UYRWorldSubsystem   owns World + Director,
             occupancy grid         -> render buffers per Surface                           streams, seams, lights
yr::Director observation, jobs,     -> collision boxes (from solids)    AYRRegionActor      uploads a RegionBuild
             commits, phenomena     -> moving-wall piece, lens refs     UYRCollisionSet     boxes -> physics body
yr::Sense    visibility, LOS,     BuildEdge   neighbour stand-ins       AYRLightRig         rect light pool
             leak-free radius     BuildShell  outer walls               UYRMaterialLibrary  MI_YR<Surface> + sounds
yr::Lighting AssignLights         EngineFrame core m -> Unreal cm       AYRCharacter / AYRPlayerController / AYRGameMode / AYRHUD
```

The logical world never sees a mesh or an actor, and meshes never decide anything. The game layer
only presents what the two engine-independent layers decide and build. Both of them compile and
are tested without Unreal (`Tests/Core`).

All three layers live in one Unreal module, `YellowRooms`, under `Source/YellowRooms/{Spatial,Meshing,Public,Private}`.
The plain C++ layers are not separate modules on purpose. They have no `*_API` export macros, and the
core stays as close to the validated baseline as it can, so it does not gain them. As separate modules
they would become separate DLLs in the modular editor build, and the game layer could not link
against their functions. Compiled inside the game module, they need no exports. `Build.cs` adds their
`Public` folders to the include path and turns unity builds off, because several core files use the
same names for file-local helpers. The dependency direction is unchanged: Spatial includes nothing of
the others, Meshing includes only Spatial, and the standalone CMake build compiles both without Unreal.
The UE 5.4 project has the same link problem (separate `YRSpatial` module, no exports). It is
recorded in `Docs/STATUS.md` and left untouched, as required.

- **Spatial/** is the validated core of the 5.4 project, copied byte-for-byte except the files listed
  in `Tools/check_core_sync.sh`, which checks the rest: the generator, two small rules about walls at
  region edges (`YRGeom.cpp`, `YRSense.cpp`) and the new `YRLightField.*` (see STATUS). Its 24 tests (3,897 checks) are kept unchanged as `Tests/Core/CoreTests.cpp`.
- **Meshing/** is new. It contains what the 5.4 layer did inside its region actor (wall boxes,
  arch spandrels, floor-hole subtraction), moved out of Unreal so it can be tested. It adds:
  - collision boxes derived from the core's solids;
  - a modelled ceiling: 0.6 m tiles and 24 mm tees on the world grid, both cut around troffers;
  - troffers modelled as a frame, lamp-bay bars and a recessed lens.

## How a region gets on screen

1. The director commits new content for region *r*, or streaming makes *r* resident.
2. `UYRWorldSubsystem::Rebuild(r)` takes an actor from the pool, or spawns one if the pool is empty,
   then calls `AYRRegionActor::Build`.
3. `Build` calls `yr::mesh::BuildRegion`. The result has:
   - `main`: surfaces and boxes;
   - `moving`: the wall of a gradual phenomenon, if there is one;
   - `lenses`: where each troffer's lens vertices are.
4. Each surface buffer is converted with `EngineFrame` (metres → cm; (x, y-up, z) → (X, Y, Z-up);
   winding reversed because the axis swap is a reflection) and uploaded as one section of the
   `Surfaces` procedural mesh, using material `MI_YR<Surface>`.
5. The boxes go into `UYRCollisionSet`, which holds one `UBodySetup` of `FKBoxElem`s. Analytic boxes
   need no cooking, so the region is solid in the same frame.
6. The east and south stand-ins are rebuilt from the neighbours' current walls.

## Decisions, and why

| Concern | 5.4 layer | 5.9 layer | Why |
|---|---|---|---|
| Collision | cooked from the procedural mesh, sync near the player and async elsewhere, 1 s grace, stand-ins kept solid during async cooks | **box sets from core solids**, created instantly | Collision is independent of rendering (a requirement). There is no cooking, so there is nothing to wait for: the readiness problem disappears by construction. |
| Component lifecycle | runtime `NewObject` per build, unique names, one teardown path | **fixed default subobjects**; rebuild = replace section data and boxes | Nothing is created or destroyed at runtime, so names cannot collide and nothing is left pending kill. Streaming pools actors instead of destroying them. |
| Geometry | inside the actor, untested | `Meshing/`, 15 tests | Winding in both frames, collision vs. solids, walkable floors, passable arches, stand-in equality, lens bookkeeping, determinism. |
| Ceiling | slab + instanced cubes as troffers | tiles + tees + framed troffers with recessed lens | The grid and fixtures carry the space's character; a flat slab with boxes looks procedural. |
| Tick order | manager actor in TG_PrePhysics + prerequisites | `FYRWorldTickFunction` (TG_PrePhysics) registered by the subsystem; pawn and movement depend on it | Seams, commits and collision are settled before the player moves in the same frame. |
| Ownership | `AYRWorldManager` actor | `UYRWorldSubsystem` (game/PIE worlds only), started by the game mode | Single owner per world, reachable from anywhere through `GetWorld()->GetSubsystem<>()`. |
| Input | legacy axis/action mappings | Enhanced Input, actions and mapping context created in C++ | The legacy input system is deprecated; creating the actions in code means the project needs no input assets. |
| Lighting | rect light pool, `AssignLights`, leak-free radii | same algorithm, on `AYRLightRig`, with candidates from `yr::LightField` | The Phase 2a leak rules are kept unchanged. The unshadowed floor-bounce light is an upward spot light whose cone stays inside the leak-free radius at every height (`yr::BounceFor`). The pool only holds troffers that light floor in view, and what is known about a troffer survives changes elsewhere in the level. Where the graphics card can trace rays, "Real light" below takes the place of this. |
| GI for procedural meshes | Lumen on the procedural meshes | Lumen with **traced rays** on the same meshes where the card can; otherwise bounce lights plus an ambient fill | Lumen's software path needs mesh distance fields and surface cards, which procedural meshes do not have. Traced rays need neither. The hidden proxies tried first did not help in 5.9 and are gone. |
| Materials | built in C++ at runtime (with fallbacks) | assets made by `yr_setup.py` from generated PNG/WAV; flat fallbacks | These are real textures with mips and compression, editable in the editor. The game still runs without them. |
| Audio | procedural `USoundWaveProcedural` | imported WAVs (from recordings and from the generator), rooms and lamps by `UYRAcoustics` | Simpler and engine-native; the generator is tested for a seamless loop point. |
| Settings | `UPROPERTY`s on the manager actor | `UYRSettings` (`UDeveloperSettings`, `DefaultGame.ini`) | Tunable without code, and shared by every system. |

## Phase 2a fixes: where they live now

| Fix | 5.9 implementation |
|---|---|
| Component lifecycle and naming | default subobjects only (`AYRRegionActor` constructor); automation test `Region.RebuildLifecycle` |
| Collision readiness | `UYRCollisionSet` (instant), `PrepareArea` before spawn and load, seam destinations rebuilt before teleport, fall guard; tests `collision_matches_core_solids`, `floor_walkable_holes_lidded`, `Region.CollisionImmediate` |
| Occlusion-aware lights | core `LeakFreeRadius` + `AssignLights` (unchanged), remembered per troffer by `yr::LightField`; `LeakChecksPerFrame` unknown ones are worked out per frame, nearest first |
| Boundary wall continuity | `yr::mesh::BuildEdge` = the owner's own wall boxes; stand-in shown and solid only while the owner is not built; tests `edge_standins_match_owner`, `Region.EdgeStandIn` |
| Visibility / stale-neighbour commit guards | core (unchanged); covered by the 24 core tests |

## Frames and units

- **Core:** metres, plan (x, z), y up; yaw 0 faces −z.
- **Unreal:** cm, X = x, Y = z, Z = y.
- **Faces:** a triangle's front is where (B−A)×(C−A) points along its normal, in both frames (tested).
  The engine culls the other way, so `UYRSettings::bFlipWinding` is on by default (settled in the
  first UE 5.9 run, see STATUS).
- **Texture repeats** must match between the mesher and the generator (tested):
  - wallpaper 1.0 m;
  - carpet 0.8 m;
  - ceiling tile 0.6 m (one tile per grid cell);
  - macro variation 4 m on UV1.

## Adding to it

- A new architectural element: a function in `Meshing/` that writes into a `Piece` (render buffer
  plus collision boxes), and a test there. The Unreal side needs no change unless the element
  introduces a new surface kind; in that case add the `Surface` value and an `MI_YR<Name>` in
  `yr_setup.py`.
- A new level from Level 2 on: a map laid out once (see "Levels laid out once" below).
- A new level that rebuilds itself like Levels 0 and 1: a `yr::LevelProfile` (`YRGenerate.h`): its region grid, what it is built from, which phenomena
  happen. If it is built in a new way, it also gets a `yr::Layout` with its own builder, as Level 1 has. The core
  asks the world (`World::grid`, `World::RegionAt`, `EdgeOwner(world, ...)`), never the constants of Level 0's
  8 x 8 grid. The mesher and the material library ask for the world's `Layout`; what a level looks and sounds
  like is put together in one place, `UYRWorldSubsystem::DressLevel()` (materials, shell, light pool, sounds).

## Level 1's layout (`YRBays`)

A concrete building, 100 x 100 m, in 6 x 12 regions. One region is one structural bay, 16.7 x 8.3 m: a 6.7 m drive
aisle down the middle, a row of two 0.8 m columns, stalls on both sides.

| Never changes | Changes when a region is rebuilt, out of sight |
|---|---|
| which area a bay belongs to (parking, storage, service corridors, one unlit hall) | walls between bays, and which of the openings between areas are open |
| columns, the locked rooms along service corridors, the passages to elsewhere | crates, cars, and which lights work |

- **Clear by construction.** Aisles, corridors and the floor before every opening there is *or could be* are kept
  free, so no rebuild depends on what its neighbours did. `BayDefect` still checks each result, and refuses
  anything that cuts floor off. From the third attempt on every line keeps an opening.
- **Openings belong to the building.** They come from the seed, so both sides of a wall know them. A rebuild may
  close one or move it to the door that is always clear.
- **Passages** fill one end of a service area. The way round them stays open: they are never the only way.
- **Crates** (`RegionContent::crates`) block the way but not the view: they are not solids, so what stands behind
  them counts as visible and is never changed there.
- **Cars** (`RegionContent::cars`) stand in the parking stalls and are treated like crates. A stall on the line between
  two bays belongs to the bay above; after a rebuild `ShareStalls` makes sure that nothing of the other bay is in it.
- **What varies goes back.** A phenomenon can empty a storage bay or fill a parking bay. At most
  `DirectorConfig::maxVaried` (8 of 72) bays differ from what they were built as, each for about 4 minutes.
- `LevelProfile::restBetweenJobs` keeps the pace near Level 0's: a bay is worked out in 2 slices, a Level 0 region
  in about 9, so without a rest Level 1 changed about three times as often.

## Level 1's way out (`YRExit`)

- **State** is `World::exit` (`ExitLock`): which corridor bay and side, what has been typed, tries, open or not. It is saved
  with the world. Everything else follows from it and from the bay: where the door is, its number, its colour.
- **`YRExit` has all the rules**: the columns' numbers (`ColumnNumber`), where the door can be (`ChooseExit`), which key one
  is looking at (`ExitAim`), pressing it (`PressExitKey`), the pause after wrong numbers and the swing (`ExitSwing`). The
  game layer only passes the view and the clicks in and shows the result.
- **The logical world does not change when it opens.** The closed room stays a solid block for generation, sight and
  light; only `BuildRegion` carves a doorway into it, for the eye and for collision.
- **The leaf** (`BuildExitLeaf`) and **the keypad** (`BuildExitPad`) are meshes of their own in the region's actor, so the
  door can swing and the display can change without rebuilding the region. The leaf keeps blocking until it is most of
  the way open.
- **`UYRWorldSubsystem::EnterWorld()`** replaces the world and places the player: for a loaded save and for the way out.

## Level 1's shapes, light and sound

- **Shapes** are in `YRBayMesh.cpp`, behind the same three functions as Level 0's (`BuildRegion`, `BuildEdge`,
  `BuildShell`). `YRMeshParts.h` holds what both use. Slab at 3.3 m, beams down to 2.7 m, tubes at 2.95 m (2.62 m
  in corridors), doors 2.2 m, wide openings 2.4 m.
- **Every opening has a closed head.** An area's border is solid above its doors, and the neighbour's stand-in
  contains that head too, so nothing shows through while the owner is not built.
- **Column numbers.** A column's letter and number follow from its place, its colour from the block of 4 x 4 columns
  it stands in. About one in eighteen is wrong, always the same ones, and never one the way out's could be read from.
- **Passages** are meshed in their own frame, texture coordinates included, so both ends look alike and a
  crossing does not show.
- **Puddles** are in the material: a wet map tiled every 25 m, with the vertex alpha holding water back from walls and
  ledges. With real light they mirror the hall; without it, only what is on the screen already.
- **Light.** The same pool and the same rules, with other numbers (`Tube...` in the settings). Tubes hang 8.3 m apart,
  so each reaches 11 m, and the pool looks 40 m down the aisles. At most 16 of its 40 lights were wanted at once
  in 200 random places (`light_pool_covers_the_view`).
- **Failing tubes** (`YRTube`). How bright a tube is follows from the tube and the world's time alone, so lens, light, bounce
  and sound cannot disagree and a saved game goes on where it was. Four habits: goes out every few seconds, half the time, most
  of the time, only winks. The one by the way out only winks. Passages share one key, so both ends burn alike. The game
  layer changes two numbers per lamp and frame (`UpdateLamps`); no mesh or light is made anew.
- **Wear.** Each area (hall, store, corridor) gets a finish from the seed: painted or bare concrete, a painted band or none,
  its tint, its floor; some walls are blockwork. Stains are quads just off the surface that darken what is under them
  (`Surface::Stain`): runs, rust, soot, cracks, oil, tyre marks. Without their material they are left out.
- **Cars** (`YRCarMesh.cpp`) are lofted from a handful of curves per body (saloon, hatchback, estate, van, one under a
  cover); colour, dust, hub caps and steering come from `Car::look`. About 3,000 triangles each, one collision box.
- **Sound.** A low room tone everywhere, the hum only near a tube, a drop of water now and then somewhere around. What all levels share (rooms, walls, lamps, steps, far-off noises) is in `YRAcoustics`.

## Levels laid out once (`YRPlan`, from Level 2 on)

Levels 0 and 1 are region worlds: axis-aligned rectangles within 50 m of the origin that are rebuilt while nobody
looks. The later levels are far larger and their walls stand at any angle, so they do not fit that grid. They are
worked out once from the seed and then stay as they are.

```
Spatial/                           Meshing/                       Public/, Private/
yr::plan::Plan   shapes, walls,    BuildPipeChunk(level, chunk)   UYRPlanLevel   streams chunks, follows lamps, lights, noises
                 lamps, folds        -> render buffers per surface   UYRPipeLevel  Level 2: lamps that come out, iron door, saving
yr::plan::LampField  what a lamp     -> turned collision boxes    AYRPlanChunk   one 20 m chunk, pooled
                 lights, what is     -> which vertices are whose  AYRIronDoor    leaf, lock and its hum
                 in view               lamp                      AYRPlanDoor    a leaf on its hinge and two fixtures
yr::pipes::Level the map of Level 2                               UYRHotelLevel  Level 3: what is put out of order and right again
yr::hotel::Level the map of Level 3                               UYRSchoolLevel Level 4: the bell, the stairs that come and go
yr::school::Level the map of Level 4                             UYRMallLevel   Level 5: the ages, the bars, the gate, the music
yr::mall::Level  the map of Level 5                               UYRSuburbLevel Level 6: the two houses that are one, flags, the mist
yr::suburb::Level the map of Level 6                             UYRPoolsLevel  Level 7: wading, the lapping of the water
yr::pools::Level the map of Level 7                               UYRCourtLevel  Level 13: windows that change, climbing in at them
yr::court::Level the map of Level 13                              UYRStageLevel  Levels 8 to 12: shows and sounds a yr::stage::Stage
yr::stage::Stage a level that runs by itself: stairs (Level 8), the sea (Level 9), the train and its station (Level 10), the airport (Level 11),
                 the museum (Level 12)
```

- **The map** (`Plan`) is a list of polygons, each open floor or solid, later ones over earlier ones. `Finish()` works
  out the walls: every place where open floor meets solid or a lower ceiling. Shapes are cut against each other with
  exact ordering, so that floors are covered exactly once at any angle.
- **Chunks** are 20 m squares; each shape belongs to the one its middle is in. `Plan::Around(q, near, far)` names the
  chunks within `near` or in sight within `far`: at most ten in Levels 2 to 4, twelve in Level 5. Out of doors
  (`FYRPlanLook::bOpenAir`, Level 6) everything within sight is kept, some 40. Worker threads build them, nearest first and up to
  six at once (`FYRChunkJob`: the shapes and the engine's own arrays, all but the upload); a level only says how
  (`UYRPlanLevel::ChunkWork`, which hands over a copy of whatever may change meanwhile). What was built from an older state than the
  level has by now is thrown away. Only a chunk that is missing within 4 m of the player is built at once, on the game thread. Those
  just left are kept for six seconds, and their actors return to a pool.
- **Folded passages** are Level 0's seams again: `Plan::CrossFold` moves the player from the middle of one passage to
  the middle of its partner, which looks the same from there. The partner's surroundings are built as one comes near.
- **Lights**: the same `AssignLights` rule as elsewhere (an unshadowed light never reaches past a wall), with
  candidates from `plan::LampField`, which measures distances to walls instead of reading a grid. The even fill
  comes from three directional lights instead of two, because a wall may face any way.
- **Which levels there are** and in what order: `YRPlanKinds()` in `YRPlanLevel.cpp`. Everything else asks that list: the
  start level, saves, and where a way out leads.
- **What changes** in Level 2 is only which lamps are out (`pipes::Fuses`); the door is there while `pipes::DoorFree`, wall otherwise. A save holds the seed, those lamps and
  the pose. Lamps are saved by number, so `pipes::Print` is saved too: if a later version lays the map out
  differently, the save starts at the level's beginning instead of darkening the wrong lamps.
- **What changes** in Level 3 is a queue of things out of order (`hotel::Keeper`): lamps, pictures; and `hotel::Falter`, by which the lamps before the door falter and the door comes and goes. The keeper
  takes the first while it is not in view. Only the chunk of a picture is built again (`Renew`: the old one stays until the new
  one is there); lamps just lose their current.
- **What changes** in Level 4 is at which corridor's end the stairs are (`school::Bell`): it is told every frame where the player
  looks, and moves them once they have been seen and are no longer. The clocks and the sun stand still.
- **What changes** in Level 5 is its age (`mall::State`). The map is the same in every age; `BuildMallChunk(level,
  chunk, age)` dresses it, `UYRPlanLevel::LampNow` says which lamps still burn, and `AYRLightRig::SetAmbient` sets the fill light.
- **What changes** in Level 6 is which flags are up and whether the latch is turned (`suburb::State`); `suburb::Turn` moves both
  halves' flags. The flags about the player are one small mesh of their own; no chunk is ever built again.
- **Nothing changes** in Level 7. Which way the ripples run (`pools::At`) is worked out from the map and laid into the water's
  corners; the material moves them. `pools::At` is also what decides how loud the lapping is.
- **Walls that turn into ways** (Levels 2, 3 and 4): `AYRPlanDoor::Wall` gives a door the piece of wall that is there instead of it, with
  its own collision; `Hide` swaps the two. The map knows the opening all the time, so nothing is laid out again.
- **What changes** in Level 13 is which windows are open and on what (`court::State`; `court::Watch` changes a yard once nobody has
  looked for a moment, `court::Stir` all of them at the first climb). No chunk is built again: what the windows of a yard show is one
  mesh of its own (`BuildCourtScenes`), made when the yard comes near and when its windows change. A lamp behind drawn curtains has no
  current (`LampPower`).
- **Climbing** (Level 13): `UYRPlanLevel::TakesElsewhere` lets a level say where the player stands from this frame on; the subsystem asks it
  where it also looks for folded passages, before anything looks round.
- **What was done is told on**: `Stage::Deed` says in which way a level was left (Levels 8 to 12: one small number, `court::kHows` of them);
  the subsystem writes it down when the level is left (`Deeds`), a save keeps it, and `UYRPlanLevel::Remember` gives it to the next level.
  Only Level 13 uses it: `court::Begin(level, deeds)`.
- **Rooms behind windows** (Level 13) are built at their true size and then pressed flat towards the window (`PressScene`): points move along
  the line to an eye 2 m before it, so from there nothing moves.
- **Levels that run by themselves** (`yr::stage::Stage`, Level 8 on): the level moves the player (`foot::Walker`), knows its rule and names what
  should be up (`Wanted`: part, look, where, how near). `UYRStageLevel` makes those meshes on worker threads, nearest first, and hands two a frame to
  `AYRStageParts`, one procedural mesh each. Everything const in a stage may be asked from any thread and does not depend on what has happened.
- **Light that comes with the mesh** (Level 8 on, `mesh::OwnLight`): `glow::Field` holds upright prisms and lamps, `mesh::Shine` cuts a mesh finer where
  light is not even and writes what falls on each corner into `Buffer::sun` (UV2, UV3); `M_YROwn` multiplies it in and adds the mist. No engine lights and none of the engine's shadows; see "Levels that bring their light" below.
- **Open sky** (Level 9): `Stage::AirNow` can say that one is out of doors; the mist then takes the colour of the sky behind it, brighter towards the sun
  (`UYRMaterialLibrary::SetAir`). `M_YROwnMud` mirrors that sky where the mud is wet, `M_YROwnSea` in moving waves.
- **Ground that is not boxes** (Level 9): `foot::Ground::land` gives a height for any place; `Walker::steep` is the slope a foot holds on, steeper banks
  slide one down. What floats (`Ground::loose`) carries whoever stands on it.
- **What changes** in Level 9 is the height of the water, which ships have been looked at, and the prints one leaves (`YRSeaStage.cpp`). Prints are meshes of 64 each.
- **A train that stands still** (Level 10): while one is on board, the origin is the train and the tunnel's pieces are placed anew every frame (`Want::shift`); once one steps
  out, the origin is the station and what is left of the train moves. `metro::Drive` alone knows speed, doors and how far it still slides; how far it slides is worked out from the square of the speed, so it is the same at any frame rate.
- **What changes** in Level 10 is that `Drive`, whether the lamps have failed, and whether one has got out (`YRMetroStage.cpp`).
- **Gates that are other gates** (Level 11): `port::Across` turns a place in one bridge into the same place in its partner's; `YRPortStage.cpp` moves the walker there half way
  along. The bridges are alike down to their lamps, so nothing seen from inside changes. The light outside is the look (`LookOf`) of every part.
- **Belts** (Level 11): `port::Sorter` moves everything that lies on them in lengths along `port::Line` and `port::Loop`; the walker's `carry` gives the way of whatever one stands on. What
  changes besides: where the cases are, the shutters, the light, and which gate is called (`port::NextCall`).
- **Pictures that are places** (Level 12): `museum::Hung` knows what hangs where and turns a step into a picture into a place in the room it shows. `mesh::Painter` paints that room from the map: a grid of rays
  against the plan, its things and lamps, then patches of like colour, finer where there is much to see. What a picture shows of other pictures is in its look, so it is only made anew when that changes.
- **Pieces made ahead** (`Stage::Kept`, `Stage::Likely`, Level 12): a moving piece that is not made at load, such as the picture one is about to take down, is asked for early and made by a worker.
- **Kept ready** (`Want::asleep`): a part that will soon be needed is made and hidden: the farther pieces of the tunnel, and the station behind the short platform as long as the train is not near it.
- **Openings end at the wall** (`Kit::Abut`, Levels 10 to 12): a passage is laid a little into the hall it leads to, so as to be sure to meet it. Before the storey is
  finished its end is moved back onto the hall's wall; otherwise the wall over the opening stands out by those centimetres and shows as a dark line.
- **Ways along a lattice** (`kit::Net`, `YRNet.cpp`): lays a storey's passages along a turned lattice round what is there already, joins all openings, adds loops, and
  gives the ground beside them to rooms.
- **Floors at different heights** (Level 7): `Plan` stays flat, `Level::FloorHeight` says how high each shape lies. Nothing is under the
  lowest floor but the catch-all; what carries the rest are `pools::Slab`s, spawned with the ground (`UYRPlanLevel::GroundBoxes`).
- **Water** (`M_YRRipple`) looks clear but is drawn as an opaque surface: the shader bends the line of sight at the surface and paints
  the tiles it would meet on the bed 0.34 m down (`BED_CODE` in `yr_setup.py`), greener the longer the way. No translucency, no
  second pass. Without real light it works out what it mirrors from the row of windows of its hall and from how light the hall is;
  with it the hall itself is mirrored (scalar `Mirror`, set by `UYRMaterialLibrary`). The corners' UV1 hold how the tiles are turned, how light the hall is and its colour.
- **Wear and dressing** (`Meshing/Private/Mesh/YRDressing`, `YRFurniture`) are shared by Levels 2 to 7 and 13. `WallSpace` knows what already
  hangs on or stands before a wall; every level says in its own `OnTheWall` what may go there. What hangs is placed first and the rails
  of the wall then stop on both sides of it (`Rail`, `Gaps`), so nothing is cut by a dado rail. Stains are quads of the stain
  sheet, papers and gaps in walls quads of `T_YRPapers`. Folded passages never get any: both ends must stay alike.
- **Things are solid.** Books and goods (`YRShelved`) are shapes of their own, each with its part of the painted sheet on it: the tables that say
  where a spine or a tin is painted are worked out with the painter's own dice (`SpinesOf`, `GoodsOf`). Clothes (`YRCloth`) are bodies with
  folds, sleeves, collars and a dark inside; shoes come in pairs; bags, sacks and the veiled figures of the museum (`Holdall`, `Sack`, `Veiled`) are cloth
  laid over a body by rows of cuts. What can never be seen (backs against a wall, sides against the neighbour, tops above the eye) is left out.
- **Edges.** `Soft` is a box with truly round edges, drawn in as few steps as keep it within 1.6 mm of round; `Moulded` is a sheet pressed into shape, with its
  back and its rim (seats); `Strip` is webbing or paper along a path. `ShapeTests.cpp` makes each of them in hundreds of sizes and looks for gaps and turned faces.
- **Round things** have as many sides as keep their outline within .8 mm of round (`RoundEnough`), and share their corners
  (`Writer::Net`), which halves what they cost.
- **Which side is out** is decided for every triangle from its corners' normals, and garments take their normals from their own meshes.
  `PlanMeshChecks.h` fails a level with one triangle that faces away from its normals.
- **Slits**: `kit::Slits` finds corners of walls that all but touch, and closes the crack one could see through.
- **Street lamps** shine over fences: `UYRPlanLevel::GoesOver` makes them candidates wherever they are within sight, and only lights
  with shadows may show them.
- **Windows** are lamps that shine sideways (`Lamp::side`); their bounce rises from the floor in front of them (`plan::FootOf`).
- **The sun** is drawn by the surfaces themselves: `Buffer::sun` (UV2, UV3) says how a corner lies to the row of windows of its
  room, and materials named `MI_YR<Surface>Sun` add what falls through (`SetSun` sets its direction and colour).
- **Going there**: `UYRWorldSubsystem::EnterPlan` drops the region world and its director and opens the level. The
  map takes about a second to work out; that happens on a thread of its own from the moment the way out before it opens.

A further level of this kind needs: a builder that fills a `Plan` (`YRPlanKit` has the common parts), a `Build…Chunk` in
`Meshing/` (`YRPlanMeshParts`), a subclass of `UYRPlanLevel` for what is particular to it, and a line in `YRPlanKinds()`.
`Tests/Core/PlanChecks.h` and `PlanMeshChecks.h` hold the checks every such level has to pass.

## Surfaces: relief, roughness, shade

- **Drawn on the PC.** `Art/YRRelief` draws each of the 50 surfaces that repeat, and the two sheets of leaves, as three pictures: colour; relief (`_N`); and how open to the
  light, how rough and how high each spot is (`_S`). They are 2K, or 4K where a tile is two metres or more across. Together they are
  nearly 3 GB, too much for the repository or the ZIP, so `yr_setup.run()` has the editor draw them once (`UYRArtTools`, several cores) into
  `Saved/YRArt` and imports them from there. `yr_setup.run(2048)` is quicker and smaller.
- **The relief is not guessed from the picture.** The code that draws a surface knows where its joints, threads and dents are and draws those
  as heights; the normals and the shade in the hollows are worked out from the heights.
- **Which way relief turns** is given by the picture's own directions: `Writer` works out a tangent from the texture coordinates of each face
  (`mesh::Tangents`), and `YRUpload.h` hands it to the engine.
- Everything else (trim, lenses, plain colours) uses `T_YRFlat_N` and `T_YRFlat_S`, so there is one master for both.
- **Two layers.** Painted walls (`M_YRPeel`) and painted metal (`M_YRPainted`; `M_YROwnPeel` and `M_YROwnPainted` in Levels 8 to 12) are paint over plaster or rust. The
  paint's picture has a fourth channel, how soon each spot lets go; a second picture, 25 m across, says how damp the wall is there (`WetTex`). Where the damp is stronger
  than what holds the paint, the lower layer shows, with a lip and a shadow along the edge. The shader's function was compared in numbers with
  the one the previews use. A corner's alpha of 0 keeps all of the paint on, for signs and things that are looked after (`parts::Kept`); with 1, what `Writer` gives, it comes off as the damp has it.
- **Leaves** (`Surface::Foliage`, `Crown`) are cut out of sheets of 4 x 4 and 4 x 2 shoots, drawn leaf by leaf (`YRAssetGenLeaves`), and let light through (`THROUGH_CODE`). `YRPlants` makes trees,
  hedges, ivy, potted plants and fallen leaves out of them.
- **Mirrors** (`Surface::Mirror`, `M_YRMirror`, `M_YROwnMirror`) are metal with film, blind spots and a worn edge. The scalar `Silver` is set by
  `UYRMaterialLibrary`: 1 where real light runs, 0 where nothing could be seen in them but the screen.
- **Car glass** (`M_YRDustyGlass`) is a pane with dust on it: the corner's colour is the dust's and its alpha how much lies there, a picture (`T_YRCarDust`) says where drops ran.
- **Wrappers.** `T_YRDisplays` holds the labels of cans, bottles, bags, bars and cartons, keys, price cards and stickers (106 places, `mesh::PrintedAt`). No names of real makes.

## Real light (Levels 0 to 7 and 13)

`YRRealLight::Runs()` decides, once a world runs: the *Real Light* setting (where it can, always, never), `r.RayTracing` in the project and
whether the graphics card can trace rays. The log says which it was and why (`LogYRLight`).

| | It runs | It does not |
|---|---|---|
| Indirect light | Lumen, rays traced against the meshes, light worked out where they land | an even fill and a cone of light from the floor under each lamp |
| Lamps | up to *Real Light Budget* (96), every one casts shadows; MegaLights where the project allows it | the pool with 24 shadowed ones, the rest kept short of the walls |
| A lamp's strength | `...RealGain`: less for troffers, more for tubes, so that the rooms come out as bright as the user approved them | as before |
| Reflections | Lumen, on glass and water too | what is on the screen already |
| Glass shades | a second lamp that shines up (`FYRRealLamps::Up`) | nothing |

- `AYRLightRig` has both ways behind the same calls (`FYRRealLamps`); levels only say how strong their lamps are.
- The gains were found with the small path tracer used for the previews, by matching the brightness of the same views with and without the
  stand-ins. They have never been seen in Unreal.
- Nothing is needed from the player: a computer without a card that traces rays gets the stand-ins and all the surfaces above.

## Levels that bring their light (0.5 and 8 to 12)

Their light is worked out before one gets there (`YRDriftLight`; `YRGlow` and `mesh::Shine` on worker threads) and comes with the corners of the mesh.
What makes it look like light:

- **Where it comes from.** Beside how much light falls on a corner, `Buffer::way` (uploaded as the tangent; its length carries meaning) says which way
  most of it comes from, and the fourth number of `Buffer::sun` how much of it comes straight from lamps. With these the material can shade the
  relief (`LEANS_CODE`) and let lamps shine on what is smooth (`SHEEN_CODE`), without a single engine light.
- **Edges of shadows.** `Refine` cuts a side in half where the light at its middle is not what lies between its ends, down to 0.22 m; bars
  thinner than 0.05 m only down to 0.66 m. A side that goes on behind something else is cut first at the very place where that begins, so that the dark
  behind it does not run out into the open as a row of teeth.
- **The light in a room** (`glow::Probes`) is worked out on a lattice of points 1.5 m apart with 42 rays each and several bounces, and a corner takes from those
  points that can see it, and less the more it is shut in by what stands beside it (`Nook`). Where few of them can, in narrow places, a second lattice three times as fine is asked.
  A ray that finds more than four times what the 42 find on average, such as the lit floor behind the open door of a dark room, asks eleven more around it: one lucky ray
  would stand for a 42nd of all directions and leave a glowing spot on the wall.
- **Flights of stairs** are blocks that lean (`Block::lean`), so that light goes over and under them as it should.
- **Walls hold light.** Every side of a wall is a slab for the light 0.1 m thick, closed in the corners (`glow::Walls`). Between and above rooms lies
  bright nothing, so a gap shows as a white spot: `Tests/Core` looks for them.
- **Things with gaps** (shelves, chairs) are boxes for the light too, but *loose*: light that starts inside gets out, at half its strength.
- **Glass** (`Surface::Glass`, `M_YROwnGlass`, `M_YRGlass`) is see-through, slightly tinted, brighter at a slant, and shows the lamps before it.

## Two faces in one place

Where two faces lie in the same plane, a graphics card cannot decide which one is in front, and they flicker as one walks.
`mesh::Settle` runs over every finished piece and moves the smaller of the two out by a quarter of a millimetre; what hangs on something (papers,
pictures, signs) always comes before what it hangs on. Pieces are made apart from each other, so between neighbours each has a small offset of its
own from its number (skirtings, kerbs, fences, houses). `nothing_lies_twice` in every level's tests measures what is left.

## Level 0.5 (`YRDrift…`), where any face can be the floor

It shares the frame of the later levels (`UYRPlanLevel`: streaming, saves, start level, ways out) but not their `Plan`, which is flat.

- **Map** (`YRDrift`, `YRDriftKit`): solids are boxes. `Kit::Finish` cuts away every part of a face that another box covers and
  keeps the rest as `Facet`s, down to half a millimetre: what is dropped would be a slit one could see the bright mist through.
- **Light** (`YRDriftLight`): worked out once per seed on four threads: lamps, the mist, three bounces. Stored in the mesh's UV2 and
  UV3, and where it comes from in the tangents; the materials ending in *Adrift* turn it into what one sees. So no engine lights are used, and `Style.bOwnLight` keeps the rig dark.
- **Mist** is part of the same materials, by the true distance of each point, thinner indoors. No fog actor and no translucency.
- **Moving** (`YRDriftWalk`): `Walker::Step(map, wish, dt)` is the whole of it, tested without Unreal. `AYRCharacter` passes on what is
  pressed (`TakeWish`), `UYRDriftLevel::PosePlayer` puts body and camera where it says. The engine's movement, the capsule's
  collision and the controller's own turning are off meanwhile (`IsAfloat`). Collision boxes are still there, for whatever else moves.
- **Pictures** (`Picture`, `Shard`, `Gaze`): each shard is a part of the whole moved along the line from the one spot, and made larger
  by as much. `Gaze` watches where one stands and looks; `Picture::set` runs from 0 to 1 while the shards slide home.
- **The way there** (`YRSeam`, `AYRSeamCorridor`) belongs to Level 0's `World` and is saved with it, but is no region: `SeamDepth` says how
  far in one is, and weight, colour and the moment of leaving follow from that number.

## Creatures (`YRBeast`, `YRBeastMesh`, `YRCreatures`)

- **One mind for all levels.** `beast::Pack` knows no engine and no level. It asks a `Field` what is solid, what can be seen and how light it is;
  `WorldField` answers for Levels 0 and 1, `PlanField` for the maps laid out once. `HerdOf(level)` says who lives where.
- **A step** (`Pack::Step(watcher, dt)`) takes where the player is, looks and how fast they go, and leaves behind: every `Beast` (place, mood, gait),
  the sounds of that step, a push, and whether somebody was caught. The tests, the previews and the game all run this same code.
- **Looking for a way** is dear, so there is one search a step for the whole pack. Whoever finds a place to go to keeps the way
  found with it (`SomewhereNear`).
- **Bodies** (`BuildBody`) are skeleton and `Hide`s: vertices with up to four joints each. `PoseOf` makes a `Limbs` from a `Beast`, `Move` bends the
  hide. A skin-stealer has two bodies; `DrawnOut` says how much of each there is while it changes.
- **Human shapes** (`YRFigure`): `Mixed` blends eight shapes, `Into` brings the result into any skeleton (longer arms, on all fours),
  `Covered` gives it skin, `Around` tells clothes how far away it is, `Limb` cuts out one arm or leg. The data is `YRFigureData.inl`;
  `Tools/Figures/make_figures.py` makes it and is not needed for building.
- **Movement:** a mood only says what a creature wants (`Beast::want`: where to, how fast, what to look at). `Pack::Advance` (`YRBeastWalk.cpp`) makes a
  way with round corners of it, keeps clear of the others and writes down where the creature means to be a third, two thirds and a whole second later.
  `motion::Move` looks for the recorded moment that fits that best and to how the body holds itself (`Mover`), within the recordings its
  `Cast` allows. The difference to the moment before dies away with the speed it had, so nothing jumps.
- **Feet** (`Beast::soles`) are places in the level, not in the body: one that stands is held there until the recording lifts it and it is too far off.
  `OnTwo` in `YRBeastPose.cpp` puts the recorded turns on the skeleton and bends the legs to reach their soles. `OnFours` and `Knotted` have
  soles too but no recordings, `Winged` has neither.
- **The recordings** are `YRMotionData.inl` (whole numbers, written as text) and `YRMotionReels.inl` (their names), made by `Tools/Recordings/recordings.py`, which is not needed
  for building. It makes the same files again from the same data.
- **Turning:** a body at rest faces -z. `Heading` in the poses counts as the plan does; the game turns the actor by `YawToUE(yaw) + 90`.
- **The game** (`UYRCreatures`, owned by the world subsystem) steps the pack after the level, gives each beast an `AYRCreature`, and hands
  `Caught` and `Push` back. The blackout and the waking up are the subsystem's (`BlackOut`, `WakeUp`): `beast::Trail` remembers where the player
  came from.
- **Another creature:** a `Kind`, a function for its moods in `YRBeastMore.cpp`, a body in `YRBeastBodies.inl`, a pose, a row in `HerdOf`, and its source in
  `CREDITS.md`.
