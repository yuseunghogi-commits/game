# Migration assessment: browser prototype → UE5

Source of truth for the port: `src/yellowrooms/world/` (from commit `0c3cd44` onward, through
`652413d` topology, `ee7a3f9` and `8d54bbd` optimisations) and `tests/yellowrooms/*.test.ts`.
The browser prototype is unchanged.

## 1. Reused as concepts, re-implemented in C++

None of this is line-by-line translation. The C++ is written for a native engine (no generators,
no garbage collector, explicit state machines, fixed-size grids).

| Browser | UE5 core | Notes |
|---|---|---|
| `geom.ts` joint/clearance rule (CLEAR 0.9, DOOR_CLEAR 0.6, PILLAR_CLEAR 0.7, EPS 0.02) | `YRGeom` | Same rule and defect names; the bucket hash is local to `FindDefects` |
| `OccGrid` 0.2 m + `sealedPockets` (row-run union-find) | `OccGrid` + flood fill | Same result (scan-order numbering); simpler code, fast enough (~1 ms) |
| `passage.ts` folded passage, seam, `carry` | `YRPassage` | Same local geometry, so lane B looks the same in every passage |
| `topology.ts` permutation σ, swap/straighten/cycle/reverse/shuffle, `involved`, `sync` | `YRTopology` | Same semantics; plus `Valid()` and serialisation |
| `eligibility.ts` instant / gradual / ordinaryChance | `YRSense` | Same thresholds (HIDE_TIME 1.2 s, MIN_DIST 2.5 m, 4 m gradual) |
| `zones.ts` openness ≥ 0.6 m, passage links LINK_W 100, zones of 2–4 | `YRSense::Zones` | The old zone is kept as a region list until fully left (see 4) |
| mulberry32 | `yr::Rng` | Bit-identical stream |

## 2. Algorithms that had to be adapted

- **Generation** (`generate.ts`, generator functions with `yield`) → `yr::Generation`, a state machine
  (`Step()`): interiors one region per step, then passages, boundary lines, repair (4 iterations per
  step), assembly with the sealed check, and fixtures. 4-region job: 17 steps, worst step 1.9 ms
  on this container's CPU.
- **Repair loop**: the budget is now 60 iterations *per region*, and past half of it offending
  interior walls are dropped instead of trimmed. In the C++ port, dense 4-region jobs never
  converged under the flat limit of 60: trimming can cascade.
- **Visibility** (`visibility.ts`, region cells + rays on the light grid) → rays on a *world-fixed*
  angular grid (0.5°) marched through the occupancy grid. Turning the camera only adds or removes rays
  at the edges of the view, so rotation alone cannot hide a region.
- **Gradual change**: in the browser, a gradual job's final rebuild could re-cut boundary lines
  in view. Now the end state is exactly the moved wall, validated before the motion starts, and
  committed when it lands. The wall also holds still while the player is near its path.
- **Starting world**: the browser built it from a hand-authored layout and then repaired it. The
  port generates every region in scan order against its already-built neighbours. The start
  region uses an "opening" archetype (a near wall framing a wide opening, a large room, and a
  partition in the middle distance). The arcade, pillar, nave, colonnade and hole variations are
  pinned to fixed regions; the rest is weighted from the level profile.

## 3. Redesigned for UE5

| Concern | Browser | UE5 |
|---|---|---|
| Rendering | one merged mesh set + baked light field textures | a region actor per resident region: `ProceduralMeshComponent` for architecture (world-aligned UVs in metres), instanced troffers |
| Lighting | CPU light field (half floats, blends) | Lumen GI/reflections + emissive troffers + a pool of 40 rect lights moved to the nearest lit troffers (10 shadowed). No baked lighting: reconstruction stays compatible |
| Collision | 2D occupancy grid | UE collision from the same meshes; the core's grid still drives visibility, zones and validation |
| Streaming | everything resident | Active / Visible / Preload / Dormant per region; at most N actor builds per frame; seam destinations preloaded |
| Materials | canvas textures | `UTexture2D::CreateTransient` procedural textures + MIDs of two parent materials (Python setup) |
| Audio | WebAudio | `USoundWaveProcedural`: a continuous hum whose level follows nearby lit troffers; one-shot cues (tick, knock, buzz); the warning sound plays from the mirrored position |
| Save | none | `UYRSaveGame`: a text serialisation of the whole logical world (exact round trip) plus the player's pose |
| Input / player | free camera | `ACharacter`: walk, run, crouch, interact; jump off in Level 0 |

## 4. Limitations found and addressed

- Zone ids changed on every recluster, so zone exits were missed. The old zone is now kept as a
  list of regions and stays protected until the player is ≥ 1 m clear of all of it.
- A one-frame stale visibility set could let a commit land on a region that had just become
  visible. Commits run after the observation of the same frame.
- Thin-wall tunnelling in coarse collision sampling (found by the exploration test) was a flaw in
  the test helper; in the game, collision is UE's.
- Dense jobs failed to converge (see 2).

## 5. Not migrated yet

- Archetypes: gallery, cells and gallery-cells (lane modules); echo copies whole regions only.
- Phenomena: `bore` and `tangle`. `expand`, `compress` and `duplicate` are simplified to block
  rebuilds with hall, dense and echo recipes.
- The browser's per-fixture light-field shading (replaced by Lumen, see 3).
- Doors: Level 0 has open passages and no doors, so none are built. Interaction covers only light
  switches.
