# Yellow Rooms — Unreal Engine 5.9 (Level 0 foundation)

Yellow Rooms is an original liminal-space game, inspired by the general mood of "Backrooms" Level 0.
It is not a reconstruction of any existing work. This folder holds the UE 5.9-native game layer:
a playable, procedural, reconstructing, non-Euclidean Level 0.

It is a separate project. The validated UE 5.4 project (`unreal/YellowRooms/`) and the browser
prototype (`src/yellowrooms/`) are unchanged.

> **Status: not yet compiled in Unreal.** This environment has no Unreal Engine. The engine-independent
> parts (spatial core, mesher, asset generator) are built and tested here. The Unreal layer has been
> written against the UE 5 APIs and checked at source level only. See `Docs/STATUS.md`.

## Layout

```
YellowRooms59/
  YellowRooms.uproject            EngineAssociation 5.9; plugins: ProceduralMeshComponent, EnhancedInput, Python (editor)
  Source/
    YellowRooms/                  the one game module
      Spatial/                    spatial core, C++17, no Unreal types (copy of the 5.4 project's YRSpatial; only the generator differs, on purpose)
      Meshing/                    geometry + collision from the core, C++17, no Unreal types (new)
      Public/, Private/           the Unreal game layer (new, UE 5.9)
  Tests/Core/                     standalone CMake build: core tests (24, unchanged), mesher tests, asset tests
  Tools/AssetGen/                 generator of the textures (PNG) and sounds (WAV), C++17
  Tools/check_core_sync.sh        checks Spatial/ is still identical to the 5.4 baseline
  Content/SourceArt/              generated textures and sounds (inputs of the editor import)
  Content/Python/yr_setup.py      editor script: imports SourceArt, builds the materials
  Config/                         engine, game and input settings
  Docs/                           ARCHITECTURE, STATUS (verified / unverified / risks), MIGRATION, preview images
```

## First build (Windows, UE 5.9.0)

1. Install Unreal Engine 5.9.0 and Visual Studio 2022 with the "Game development with C++" workload.
   Use the toolchain version that the 5.9 release notes require.
2. Right-click `YellowRooms.uproject` and choose **Generate Visual Studio project files**.
   If the menu entry is missing, run this from a command prompt:

   ```bash
   "<UE_5.9>/Engine/Build/BatchFiles/Build.bat" YellowRoomsEditor Win64 Development -Project="<path>/YellowRooms59/YellowRooms.uproject" -WaitMutex
   ```

3. Open `YellowRooms.sln`, select **Development Editor / Win64**, and build `YellowRoomsEditor`.
   You can also double-click the `.uproject` and accept the module rebuild.
4. Open the project. The editor starts on the engine's empty Entry map. Level 0 is generated at
   runtime, so no map asset is needed.
5. Import the art once, from the Output Log's Python console (Cmd → Python):

   ```
   import yr_setup; yr_setup.run()
   ```

   This creates `/Game/YellowRooms/{Textures,Audio,Materials}`. Without this step the game still
   runs, with flat stand-in materials and no sound. The F3 overlay then says
   `STAND-IN MATERIALS`.
6. Press **Play** (Selected Viewport or Standalone Game).

If the build fails, the error list is the first thing to send back. `Docs/STATUS.md` lists the API
calls that were most likely to have changed by 5.9.

## Controls

| Key | Action |
|---|---|
| W A S D | walk |
| Mouse | look |
| Shift (hold) | run |
| C or Left Ctrl | crouch (toggle) |
| Esc or Tab | release / recapture the mouse (in the editor, Esc ends Play-In-Editor: use Tab) |
| F3 | world statistics overlay |
| F5 / F9 | quick save / quick load |

Jumping is disabled in Level 0 (the level profile does not allow it).

## Tests without Unreal

```bash
cmake -S Tests/Core -B build/core -DCMAKE_BUILD_TYPE=Release
```

```bash
cmake --build build/core -j
```

```bash
./build/core/yr_core_tests && ./build/core/yr_mesh_tests && ./build/core/yr_asset_tests
```

`Docs/test-results.log` has the latest results. To regenerate the source art after changing
the generator:

```bash
./build/core/yr_assetgen Content/SourceArt
```

## Tests in Unreal

```bash
UnrealEditor-Cmd.exe "<path>/YellowRooms.uproject" -ExecCmds="Automation RunTests YellowRooms;Quit" -unattended -nullrhi -log
```

You can also run them from Session Frontend → Automation, filtered to `YellowRooms`.

## Settings

Project Settings → Game → **Yellow Rooms** (stored in `Config/DefaultGame.ini`) holds:
- seed and generation budget;
- light pool size and shadowed share;
- troffer lumens and fixed exposure;
- movement speeds and mouse sensitivity;
- the winding flip (see `Docs/STATUS.md`).
