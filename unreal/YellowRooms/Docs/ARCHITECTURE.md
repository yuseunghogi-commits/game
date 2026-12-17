# Architecture

Two modules, one rule: **the logical world is the truth, and everything visible or collidable is
derived from it.**

```
YRSpatial (plain C++17, no Unreal headers; also built standalone in Tests/Core)
  YRTypes     regions, content (walls, arch walls, pillars, holes, troffers, rooms, passages), persistence
  YRRng       mulberry32 + hash (deterministic, seed-only)
  YRGeom      solids, joint/clearance rule, occupancy grid, sealed pockets
  YRPassage   folded service passage, seam crossing, pose carry between passages
  YRTopology  permutation sigma over passage seams (where each seam leads)
  YRWorld     8x8 regions of 12.5 m, apply/commit, digest, exact serialisation
  YRGenerate  archetypes, boundary lines, repair, sealed check, fixtures; LevelProfile; starting world
  YRSense     visibility (rays through occupancy), logical graph, zones, eligibility
  YRDirector  observation, ordinary reconstruction, phenomena, jobs, commits, persistence, streaming

YellowRooms (Unreal game layer)
  AYRGameMode       spawns the world manager, post-process (fixed exposure), starts the player
  AYRWorldManager   owns World + Director; streaming, seams, light pool, events -> cues, save/load
  AYRRegionActor    one region's meshes (procedural architecture, instanced troffers, switches)
  UYRMaterials      procedural textures and material instances
  UYRHumWave / YRAudio   procedural hum and one-shot cues
  AYRCharacter      first-person walk / run / crouch / interact; no jump in Level 0
  AYRHUD            centre dot, use prompt, first-seconds controls line, F3 debug
  UYRSaveGame       logical world blob + player pose
```

## Geometry vs. connectivity

Geometry is per region: walls, arches and pillars obey one joint/clearance rule, so any region can
be regenerated against its fixed neighbours and still join them. Connectivity has two layers:

- **physical**: openings ≥ 0.6 m along region boundaries (measured on the occupancy grid);
- **logical**: passage seams. Every passage has an identical folded interior, and its seam can
  lead into any other passage's lane B. The permutation σ decides where. Changing σ (swap, cycle,
  reverse, straighten, shuffle) changes how the world connects without touching a single wall.

Zones are clusters of 2–4 regions joined by the strongest edges of the combined graph (a passage
link weighs 100). The player's zone is never reclustered under them.

## When the world may change

| Change | Condition |
|---|---|
| Instant rebuild (ordinary or phenomenon) | not visible now; out of sight ≥ 1.2 s; ≥ 2.5 m away; not in the player's zone, nor in the zone they have not fully left; not locked; not permanent |
| Ordinary reconstruction (per-second chance) | persistence ordinary; seen before; then lost behind something *while the player moved*, or walked ≥ 7–18 m away; graph distance ≥ 1; less likely when standing still |
| Gradual (a wall creeps) | outside the player's region and zone, ≥ 4 m away; validated end state; holds while the player is within 1 m of its path |
| Topology | never touches a link whose passage the player is standing in |
| Large (block of ≤ 3×3) | outside the player's zone; waits until that zone has been fully left; commits in waves of 3 |

Phenomena are picked by weight with per-phenomenon cooldowns. The weights depend on context:
topology changes are more likely in or near passages, large ones only after the first minute, and
echo only once there is some history. Some phenomena warn first: troffers in the target regions
sag, and a knock is played from the mirrored side. Overlapping intents on one region combine:
elongate + colonnade → nave, hollow + subdivide → islands. The tags of both are kept, and the
strongest persistence wins (permanent > conditional > overwritable > transient > ordinary).

Persistence:

- *ordinary*: free for ordinary reconstruction;
- *overwritable*: only a special phenomenon may replace it;
- *transient*: rebuilt once its zone has been left;
- *permanent*: never changes again;
- *conditional*: kept while the passage link it depends on exists, then ordinary.

## Jobs

Each job runs: queue → compose recipes from intents and lock the regions → generate a slice at a
time (one job at a time, `stepsPerUpdate` slices per frame) → ready → commit when every region is
still eligible, or abort after 25 s. A commit applies the content, refreshes the occupancy window
and the topology, and calls the game layer, which rebuilds only those region actors.

## Streaming

`ComputeResidency`:

- **Active**: the player's region.
- **Visible**: every region with any visible floor.
- **Preload**: regions within two logical hops or 30 m, plus every seam destination of a resident
  passage.
- **Dormant**: everything else. Its actor is destroyed and only the logical state is kept.

Actors are built in priority order, at most `BuildsPerFrame` per frame. The whole world is never
built at once.

## Stability rules (Phase 2a)

- **Visibility counts walls, not just floors.** A ray that hits a wall walks through it and marks
  every region the wall's body lies in. Boundary lines are owned by the region east/south of them,
  whose floor the ray never reaches; without this, that owner could be rebuilt (or left unbuilt)
  while its wall was on screen.
- **Jobs check their neighbourhood.** A job records the versions of the regions around it when
  generation starts. Generation fits the new boundary lines to those walls, so if any neighbour
  is committed first, the job is aborted ("neighbour changed") rather than committed.
- **Component lifecycle.** A region actor destroys its previous build's components and creates new
  ones under names unique within the actor (`MakeUniqueObjectName`), registered as instance
  components. A rebuild in the same frame never meets a component still pending kill.
- **Collision readiness.** Regions within `SyncCollisionDistanceM` (8 m) of the player, the
  start area, seam destinations and loaded areas are built with synchronous collision. Farther
  regions cook asynchronously and are not trusted for `CollisionGraceSeconds` (1 s). The manager
  ticks before the player's movement. A fall guard returns the player to the last safe spot if they
  ever drop below the floor.
- **Region edges.** A region owns its west and north lines. For its east and south lines it keeps a
  stand-in of the neighbour's walls (`EdgeWalls`), shown and collidable only while that neighbour
  is not built. It is never shown together with the owner, so nothing z-fights. Its collision
  stays on until the owner's async cook can be trusted.
- **No light through walls.** Pool lights are assigned by `AssignLights` (core, tested). A troffer
  gets an unshadowed light only within its leak-free radius (`LeakFreeRadius`: every free cell
  inside it is in plain view of the troffer). Any other troffer needs one of the shadowed lights,
  or an unshadowed one cut to that radius if it still reaches the floor (≥ 3 m). Otherwise it gets
  no light and relies on emissive + Lumen. Lights stay on their troffers while the choice holds.

## Adding levels (20+)

A level is a `LevelProfile`. It holds the archetype weights, the passage count, the size of the
unlit section, jump permission, *classes* (a composite classification: a level can be several
things at once) and *exits* (the hybrid level network). New levels add profiles, and new
archetypes only where their architecture differs. The director, topology, zones and streaming are
level-independent. Only Level 0 exists; exits are empty until a second level does.
