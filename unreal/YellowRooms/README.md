# Yellow Rooms — Unreal Engine 5 (Level 0)

Yellow Rooms is an original liminal-space game: an endless, slightly wrong old office interior.
It is inspired by the general mood of "Backrooms Level 0" stories. It is not a reconstruction of
any photograph, and it uses no third-party art: every texture and sound is generated in code.

This folder is the start of the standalone UE5 game. The browser prototype (`src/yellowrooms/`,
Vite + Three.js) stays untouched as the technical reference.

> **Status: written, not yet built in Unreal.** The engine-independent spatial core is compiled and
> tested here (24 tests, 3,897 checks, all passing; see Phase 2a in Docs/STATUS.md). The Unreal game layer has not been compiled,
> run, screenshotted or profiled: this environment had no Unreal Engine, no GPU and no Windows
> machine. See [Docs/STATUS.md](Docs/STATUS.md) for exactly what is verified and what is not.

## Requirements

- Unreal Engine 5.4 (the project file says 5.4; 5.3–5.5 should work with small API changes).
- Windows: Visual Studio 2022 with "Game development with C++". Linux: the UE toolchain.
- Built-in plugins used: ProceduralMeshComponent, PythonScriptPlugin, EditorScriptingUtilities.

## Build and run

1. Right-click `YellowRooms.uproject` and choose *Generate Visual Studio project files*. Or run:
   ```
   <UE>/Engine/Build/BatchFiles/Build.bat YellowRoomsEditor Win64 Development -Project="<path>/YellowRooms.uproject"
   ```
2. Open `YellowRooms.uproject` and let it compile the two modules.
3. Run the material setup once: **Tools → Execute Python Script… → `Content/Python/yr_setup.py`**.
   It creates `/Game/YellowRooms/M_YRSurface` and `M_YREmissive`. Without them the game still runs,
   but with flat colours and no wallpaper, carpet or ceiling pattern.
4. Press **Play**. The map is the engine's empty `Entry` map; `AYRGameMode` builds Level 0
   procedurally and puts you at the opening view.

## Controls

| Key | Action |
|---|---|
| W A S D, mouse | Walk and look |
| Shift | Run |
| C or Ctrl | Crouch (toggle) |
| E | Use (light switches) |
| F5 / F9 | Quick save / quick load |
| F3 | Debug line: director state and per-frame timings |

There is no jumping in Level 0; the setting lives in the level profile.

## Tests

The spatial core builds and runs on its own, without Unreal:

```
cmake -S Tests/Core -B build/core -DCMAKE_BUILD_TYPE=Release
cmake --build build/core -j
./build/core/yr_core_tests                 # all tests
./build/core/yr_core_tests --plan a.svg b.svg   # export the logical plan (start / after 10 min)
```

In the editor there are also automation tests under `YellowRooms.Core.*` and `YellowRooms.Region.*` (Session Frontend →
Automation). They have not been run, because no editor was available.

## Layout

```
YellowRooms.uproject
Config/                     DefaultEngine.ini (Lumen, VSM, Entry map, game mode), DefaultGame.ini, DefaultInput.ini
Content/Python/yr_setup.py  creates the two parent materials
Source/YRSpatial/           engine-independent spatial core (C++17, namespace yr)
  Public/Core/  YRTypes YRRng YRGeom YRPassage YRTopology YRWorld YRGenerate YRSense YRDirector
Source/YellowRooms/         game layer: game mode, character, HUD, world manager, region actors,
                            materials, audio, save game, automation tests
Tests/Core/                 standalone CMake build + test suite for the core
Docs/                       MIGRATION.md, ARCHITECTURE.md, STATUS.md, plan images, test log
```
