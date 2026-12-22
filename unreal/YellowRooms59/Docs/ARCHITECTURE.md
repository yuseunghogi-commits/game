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
6. With `bUseLumen` on (default off), the hidden Lumen proxies are filled: instanced cubes for walls, floor, ceiling and lenses (see below).
7. The east and south stand-ins are rebuilt from the neighbours' current walls.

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
| Lighting | rect light pool, `AssignLights`, leak-free radii | same algorithm, on `AYRLightRig`, with candidates from `yr::LightField` | The Phase 2a leak rules are kept unchanged. The pool only holds troffers that light floor in view, and what is known about a troffer survives changes elsewhere in the level. |
| GI for procedural meshes | Lumen on the procedural meshes | + **hidden instanced-cube proxies** with `bAffectIndirectLightingWhileHidden` | Lumen's software path needs mesh distance fields and surface cards, which procedural meshes do not have. In 5.9 the proxies did not help either, so Lumen is off by default and bounce lights plus an ambient fill replace it (see STATUS). |
| Materials | built in C++ at runtime (with fallbacks) | assets made by `yr_setup.py` from generated PNG/WAV; flat fallbacks | These are real textures with mips and compression, editable in the editor. The game still runs without them. |
| Audio | procedural `USoundWaveProcedural` | imported WAVs (seamless 4 s hum loop, flicker buzz) | Simpler and engine-native; the generator is tested for a seamless loop point. |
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
- A new level: a `yr::LevelProfile` (core), as the core's design describes. The game layer is
  already level-agnostic, apart from the start pose and the jump rule.
