# Phase 2a — Level 0 stability fixes (latest)

The four P0 issues from the Phase 1 audit are fixed in code. The spatial core was rebuilt and
retested here. **Unreal was still not available:** the UE-side changes are written and reviewed,
**not compiled or run**.

| Fix | Where | Verified here? |
|---|---|---|
| 1. Component name collisions on rebuild | `AYRRegionActor`: unique names (`MakeUniqueObjectName`), instance-component registration, one teardown path (`DestroyBuiltComponents`) | No (UE). Automation test `YellowRooms.Region.RebuildLifecycle` written, not run |
| 2. Collision readiness | Sync collision within 8 m / start / seams / loads; async elsewhere with a 1 s grace; manager ticks before the player; fall guard | No (UE). `YellowRooms.Region.SyncCollisionReady` written, not run |
| 3. Light through walls | Core `LeakFreeRadius` + `AssignLights`; manager uses them (shadowed lights 10 → 24) | **Policy yes** (core tests); in-engine lighting no |
| 4. Missing boundary walls | Core `EdgeOwner`/`EdgeWalls`; per-side stand-ins in `AYRRegionActor`, switched by `UpdateEdges` | **Coverage yes** (core test); in-engine no. `YellowRooms.Region.EdgeStandIn` written, not run |

Two core defects were found while doing this, and fixed:

- **Walls in view did not always mark their owner visible.** In 2.6 % of wall hits (66 of 2,520),
  the wall in view belonged to a region the visibility pass did not mark. That region could then
  be committed while its wall was on screen. Rays now walk through the solid they hit
  (`YRSense.cpp`).
- **Jobs could commit against a neighbour that had changed.** This left a 0.8 m near-miss at a
  region corner. It is reproduced by director seed 77 / walker seed 9 at t = 537 s. Jobs now
  snapshot their 8-neighbourhood and abort if it changes (`YRDirector.cpp`). With the check
  disabled, the new test finds 55 defective commits; with it, 0.

These change the core's behaviour on purpose: more regions count as visible, and some jobs abort.
The 20-minute exploration now gives 945 commits, 16 aborts and 62 phenomena (was 830 / 6 / 75).
Every invariant still holds: nothing committed in view, nothing in the player's zone, no defects,
no sealed pockets, never inside a solid.

P1 review: removed the redundant `bProcedural = true` from `UYRHumWave` (the parent sets it). No
other change was clearly justified without a compiler. Left as risks: one-shot cues on procedural
waves (`YRAudio.cpp`), texture mipmaps (`YRMaterials.cpp`), `SetCrouchedHalfHeight` (`YRCharacter.cpp`).

**Checks run here:**
- Core suite: 24 tests, 3,897 checks, 0 failures, with g++ 13.3 and clang++, both `-Werror`.
- The same suite clean under AddressSanitizer + UBSan.
- clang-tidy (clang-analyzer, bugprone, performance) on the core: no bugs. Style notes only
  (floating-point loop counters, pre-existing).

**Must be checked in UE 5.4:** see "Phase 2a manual verification" below.

## Phase 2a manual verification (UE 5.4)

1. Build. Run `Automation RunTests YellowRooms`. Expect all `YellowRooms.Core.*` and
   `YellowRooms.Region.*` tests to pass.
2. Press Play. You start standing on the floor, with no drop (F3 shows `fall recoveries 0`).
3. Walk 10+ minutes through several seams. Fall recoveries stay 0, there is no wall
   pass-through, and there are no `Cannot create object` / name warnings in the log.
4. Stand still facing a long view; then sprint along a long corridor. No missing walls or holes
   at the far end of the view.
5. Stand in a lit room beside the unlit section, or a wall with a dark room behind it. No light
   pool on the far side of the wall. Check `stat gpu` with 24 shadowed rect lights; if it is too
   costly, lower `ShadowedLights` (unshadowed lights stay leak-free; fewer troffers get a light).
6. F5 / F9 save and load: you land on the floor, and lights and sag start fresh.

# Milestone 1 — completion report (previous)

## What was verified, and how

| Area | Verified? | Evidence |
|---|---|---|
| Spatial core compiles with strict flags | **Yes** | g++ 13.3, C++17, `-Wall -Wextra -Wshadow -Werror -fno-exceptions -fno-rtti`; also clean under AddressSanitizer + UBSan |
| Core logic tests | **Yes: 18 tests, 3,880 checks, 0 failures** | `Docs/core-tests.log` |
| Unreal game layer compiles | **No** | No Unreal Engine was available in this environment |
| Level 0 playable in the engine | **No** | Not run |
| Screenshots of the UE5 environment | **No** | None exist; `Docs/images/plan_*.png` are top-down *logical plans* exported from the core, not renders |
| GPU / frame-time performance | **No** | No GPU; nothing measured |
| CPU timings of the core | Yes (this container, 4 cores) | see below |
| Automation tests in the editor (`YellowRooms.Core.*`) | **No** | Written; not run |

The only attachable machine (the user's Windows PC) could not be connected from this cloud session,
so the editor build is the first thing to do on a machine with UE 5.4.

## Automated test coverage (core)

- determinism (same seed → byte-identical world; different seed → different world), and stepped
  vs. one-shot generation give the same result;
- starting layout: no joint/clearance defects, no sealed pocket over 1 m², start position free,
  ≥ 6 archetypes, arcade and pillar variations, passages, the unlit section dark;
- collision grid matches the solids, and arch openings are passable;
- every archetype generates validly in a 4-region transaction;
- passage frames round-trip; the walls seen from lane B are identical in every passage;
- topology: 2,000 random operations keep σ a permutation; every change was announced by `Involved`;
  serialisation round-trips;
- seam crossing carries the exact local pose and the way back returns;
- **rotation alone never qualifies**: 10 minutes of turning on the spot give 0 occlusions and
  0 rebuilds; a sidestep behind a wall does count;
- eligibility rules (hidden time, visibility, locks, permanent, player region, ordinary chance);
- overlapping phenomena combine, and the strongest persistence wins;
- **20 simulated minutes of exploration** (random walk with collision): 830 commits, 75 phenomena,
  nothing committed in view (gradual motions excepted, by design), nothing in the player's zone,
  no defects or sealed pockets after any commit, the player never inside a solid, topology valid;
- transient layouts revert after the zone is left, and a large restructure waits for that exit;
- conditional persistence ends when its link is straightened;
- save → reload gives the same digest, a stable blob and a valid world, and garbage is rejected;
- streaming: one active region, distant regions dormant, visible regions resident, seam destinations
  preloaded.

What these tests are *not*: gameplay verification. They simulate a walker on the core's own
collision grid. They say nothing about rendering, UE collision, lighting quality, audio or feel.

## CPU measurements (core only, this container, Release build)

| Measurement | Result |
|---|---|
| Starting world (64 regions, 9 passages) | 178–350 ms |
| 4-region generation job | 5.9–8.9 ms total, in 17 slices; worst slice 1.9–2.8 ms |
| Director + walker per simulated frame (60 Hz) | 0.09–0.15 ms |

The ranges cover runs in this session. These are not game frame times.

## Systems: status

| System | Status |
|---|---|
| Procedural generation (office, dense, hall, islands, hypostyle, colonnade, arcade, arcade2, nave, echo, opening) | Implemented, tested (core) |
| Geometry/collision coherence | Implemented, tested (core); UE collision built from the same meshes, untested |
| Non-Euclidean passages and topology | Implemented, tested (core); in-engine teleport written, untested |
| Ordinary reconstruction and eligibility | Implemented, tested (core) |
| Special phenomena (17 defs), warnings, overlap, persistence | Implemented, tested (core); light and sound cues in UE untested |
| Zone protection, large-scale waves | Implemented, tested (core) |
| Streaming (residency) | Policy tested (core); actor build and release in UE untested |
| Lighting (Lumen + emissive + rect light pool, flicker, sag, unlit section) | Written, untested |
| Materials (procedural textures) | Written, untested; needs `yr_setup.py` |
| Audio (procedural hum, cues, misleading direction) | Written, untested |
| Player (walk, run, crouch, no jump), interaction (light switches) | Written, untested |
| Save / load | Core round trip tested; UE slot save untested |
| Doors | Not built (Level 0 has none) |
| gallery / cells archetypes, bore / tangle phenomena | Not migrated |

## Known risks for the first editor build

- The UE code was written against 5.4 APIs from memory and has not been compiled. Expect a few
  compile fixes, most likely in `YRMaterials.cpp` (texture platform data), `YRAudio.cpp`
  (procedural wave) and `YRGameMode.cpp` (post-process fields).
- Triangle winding in `AYRRegionActor` follows `(B-A)×(C-A)` along the normal. The surface material
  is two-sided, so a wrong guess would only cost back-face culling.
- The exposure bias (9.5) and rect light intensity (1,800 lm) are starting values. Tune them in
  the editor against the screen.
- The procedural troffer is a scaled engine cube; there is no modelled lens or housing yet.

## Next steps

1. Open the project in UE 5.4, fix any compile errors, run `yr_setup.py`, then press Play.
2. Run `Automation RunTests YellowRooms`, and walk the level: check the opening view, the seams,
   that nothing visibly pops, and the light switches.
3. Take screenshots and profile (`stat unit`, `stat gpu`, Unreal Insights). Then tune the light
   budget, exposure and texture scale.
4. Port the gallery/cells archetypes and the remaining phenomena; model the troffer housing.
