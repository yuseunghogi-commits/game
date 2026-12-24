# Migration assessment: UE 5.4 layer → UE 5.9 layer

Baseline: commit `22b5b06`. That commit contains:
- the UE 5.4 project, `unreal/YellowRooms/`, with the Phase 2a fixes;
- the browser prototype, `src/yellowrooms/`.

Both are unchanged by this work.

## Reused as is

| Item | How |
|---|---|
| Spatial core, `Source/YRSpatial` in 5.4 → `Source/YellowRooms/Spatial` here (≈3,200 lines). It covers generation, topology, passages, visibility, residency, director/jobs/commits, phenomena, persistence, lighting rules and serialization. | Copy, byte-identical except the files listed in `Tools/check_core_sync.sh` |
| Core tests (24 tests, 3,897 checks), including the Phase 2a regressions | Byte-identical copy as `Tests/Core/CoreTests.cpp` |
| Coordinate conversion `YRConvert.h` | Copied |
| Save game (`UYRSaveGame`: seed, world blob, pose) | Copied; save format unchanged |
| The browser prototype's original texture patterns | Ported into `Source/YellowRooms/Art`, unchanged in design |

## Adapted (same algorithm, new home)

| Item | 5.4 | 5.9 |
|---|---|---|
| Wall, arch, pillar, floor and hole geometry | inside `AYRRegionActor::Build` (Unreal types) | `Source/YellowRooms/Meshing` (plain C++, tested) |
| Streaming, seams, events, light pool, fall guard, save/load | `AYRWorldManager` actor | `UYRWorldSubsystem` + `FYRWorldTickFunction` |
| Boundary stand-ins | built from `EdgeWalls` inside the actor | `yr::mesh::BuildEdge` (tested equal to the owner's boxes) |
| Light flicker and sag | instance custom data on a cube ISM | lens vertex colour (red channel) |

## Redesigned for UE 5.9

| Item | Reason |
|---|---|
| Collision: box sets from core solids, no cooking | independent of rendering; removes the sync/async/grace machinery |
| Components created once as default subobjects; actors pooled | lifecycle safety by construction |
| Ceiling: tiles + tees + framed troffers | visual identity; the 5.4 slab with cube troffers read as a placeholder |
| Enhanced Input built in code | legacy input is deprecated |
| `UDeveloperSettings` | central tunables |
| Imported texture and sound assets via `yr_setup.py` | proper mips and compression; editable |
| Real light with traced rays, and stand-ins for it (`YRRealLight`) | procedural meshes lack distance fields and cards, so Lumen can only see them by traced rays |

## Dropped for this milestone

- **Light switches and interaction (E).** They are not part of the requested milestone, and the
  logical group switching remains in the core. The core's `Fixture::group` still exists, so
  switches can be added back as a mesher element plus an input action.
- **Procedural sound synthesis at runtime.** It is replaced by imported loops.

## Known limitations carried over

- Walls in gradual motion update lighting only at the motion's start and end.
- Pillars count as occluders for light leaks, so pillar halls can be slightly darker than
  intended.
- The core's leak-free radius near walls averages about 2.2 m. Where the shadowed lights run out,
  the light there comes from the emissive lenses and the even fill alone. (Not with real light: there every lamp casts shadows.)
