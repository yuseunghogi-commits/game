# Yellow Rooms — Unreal Engine 5.9 (Levels 0 to 13 and 0.5)

Yellow Rooms is a liminal-space game after the mood of the "Backrooms". Its levels are its own places; its creatures are
those of the [Backrooms Wiki](https://backrooms-wiki.wikidot.com/). This folder holds the UE 5.9-native game.

**Licence:** the whole game is under [CC BY-SA 3.0](LICENSE), because its creatures are. The wiki's authors are named in
[CREDITS.md](CREDITS.md): leave both files with every copy.

It is a separate project. The validated UE 5.4 project (`unreal/YellowRooms/`) and the browser
prototype (`src/yellowrooms/`) are unchanged.

> **Status:** builds and runs in UE 5.9 (walking around a generated Level 0). It is still slow on
> integrated GPUs, and several systems have not been tried in the engine yet. See `Docs/STATUS.md`.
>
> **Level 0.5** (some 400 x 400 x 115 m of blue blocks adrift in mist, where any face can be the floor) can be crossed and
> left, but it has **not been built or seen in UE yet**. One corridor of Level 0 leads there; its own way out leads to Level 1.
>
> **Level 1** (concrete car park and warehouse) is complete enough to walk through and leave, but it too has **not been
> built or seen in UE yet**. Play starts in Level 0; see "Walking the later levels" below. `Docs/STATUS.md` says how
> each level is left, and so gives the answers away.
>
> **Level 2** (some 500 x 500 m of pipe tunnels, machine rooms and stores) can be walked and left, but it too has
> **not been built or seen in UE yet**. Level 1's way out leads there.
>
> **Level 3**, the Lily Bell Inn (some 480 x 380 m of corridors, guest rooms and halls that somebody keeps in order), likewise.
> Level 2's way out leads there.
>
> **Level 4**, Starling Lane School (some 500 x 320 m of classrooms, corridors, halls and yards, always late in the afternoon),
> likewise. Level 3's way out leads there.
>
> **Level 5**, Tansy Cross (some 520 x 340 m of shopping centre that is new, worn, left behind or in ruins), likewise. Level 4's
> way out leads there.
>
> **Level 6**, Fennel Rise (some 700 x 700 m of streets, gardens and houses on a misty night), likewise, and the first one
> out of doors. Level 5's way out leads there.
>
> **Level 7**, Marram Baths (some 500 x 450 m of tiled halls that open into one another, most of them knee-deep in water), likewise.
> Level 6's way out leads there.
>
> **Level 8** (nine emergency stairwells round 246 x 246 m, twenty storeys that repeat for ever, some 40 km of corridors), likewise.
> Level 7's way out leads there.
>
> **Level 9** (a sea without its water, 600 x 600 m of mud flats and channels that begin again past every edge), likewise. Level 8's way out leads there.
>
> **Level 10** (a train of fourteen cars that does not stop, and a station of 400 x 300 m on two storeys), likewise. Level 9's way out leads there.
>
> **Level 11** (an airport of 600 x 500 m on two storeys, with nobody in it), likewise. Level 10's way out leads there.
>
> **Level 12** (a museum of 350 x 350 m whose pictures show its own rooms, some of which have no door), likewise. Level 11's way out leads there.
>
> **Level 13**, Bryony Court (some 360 x 300 m of small rooms behind the windows of thirty indoor courtyards), likewise. Level 12's way out leads
> there. Its windows show the thirteen levels before it, and what the player did in them. It is the last one: its way out leads back to Level 0.

## What lives there

| | Where | How to get away |
|---|---|---|
| Smiler | Level 2, in the dark | look at it and back away slowly; it does not follow into the light |
| Hound | Level 1 | look it in the eye: it cowers for some seconds. Be gone by then |
| Skin-Stealer | Levels 1 and 3 | it seems to be a person, and leaves you alone until it is hungry. Get out of its sight |
| Faceling | Levels 4 to 6 | leave it alone and it leaves you alone |
| Wretch | Levels 2 and 6 | it can run for a few seconds only: gain distance and it stands there bent over |
| Duller | Levels 3, 4 and 13 | it runs from whoever sees it. Do not stand beside a wall it is behind: an arm comes through |
| Partygoer | Levels 5 and 13 | it waves. Do not run while it only looks; do not let it come close, and get out of its sight |
| Drowner | Level 7 | it lies under the water. Keep to the edge; on dry floor it is slow |
| Clump | Levels 2 and 3 | keep two metres away; when it lifts a limb, step back |
| Deathmoth | Level 1 | harmless in the main; do not stand under its lamp for long |

One who is caught wakes up somewhere they have been before, and what they have done in the level stays done. Levels 0, 0.5 and
8 to 12 have none. *Project Settings → Game → Yellow Rooms → Creatures* turns them off. **Not built or seen in UE yet.**

## Layout

```
YellowRooms59/
  YellowRooms.uproject            EngineAssociation 5.9; plugins: ProceduralMeshComponent, EnhancedInput, Python (editor)
  Source/
    YellowRooms/                  the one game module
      Spatial/                    spatial core, C++17, no Unreal types (copy of the 5.4 project's YRSpatial; what differs on purpose is listed in Tools/check_core_sync.sh)
      Meshing/                    geometry + collision from the core, C++17, no Unreal types: YRRegionMesh (Level 0), YRBayMesh and YRCarMesh (Level 1), YRPipeMesh (Level 2), YRHotelMesh (Level 3), YRSchoolMesh (Level 4), YRMallMesh (Level 5), YRSuburbMesh (Level 6), YRPoolsMesh (Level 7), YRStairsMesh (Level 8), YRSeaMesh (Level 9), YRMetroMesh and YRStationMesh (Level 10), YRPortMesh and YRPortBelts (Level 11), YRMuseumMesh and YRMuseumPaint (Level 12), YRCourtMesh (Level 13), YRDriftMesh (Level 0.5); YRPlanMeshParts, YRFurniture, YRDressing (wear, papers, what hangs on walls), YRShelved (books, goods), YRCloth (clothes, bags, shoes), YRPlants (trees, hedges, ivy, potted plants, fallen leaves), YRShopWindow and YRVending (shop windows, vending machines, ticket booths) are shared by the later ones; YRRoomFittings has what is fixed to the walls and ceiling of Level 0, YRBeastMesh (creatures)
      Public/, Private/           the Unreal game layer (new, UE 5.9)
  Tests/Core/                     standalone CMake build: core tests (24, unchanged), mesher and level tests of every level, tests of the shared shapes, of the pictures and sounds and of the surfaces
  Source/YellowRooms/Art/         generator of the textures (PNG) and sounds (WAV), C++17; Tools/AssetGen is it as a program
  Tools/check_compilers.sh        checks that g++ and clang lay out the same maps from the same seeds
  Tools/check_core_sync.sh        checks the rest of Spatial/ is still identical to the 5.4 baseline
  Content/SourceArt/              textures and sounds (inputs of the editor import)
  Tools/Sounds/                   makes the recorded sounds (sources and authors: CREDITS.md)
  Content/Python/yr_setup.py      editor script: imports SourceArt, builds the materials
  Config/                         engine, game and input settings
  Docs/                           ARCHITECTURE, STATUS (verified / unverified / risks), MIGRATION; preview images (in the repository only, not in the ZIP)
```

## Updating an existing copy (Windows)

Close the editor. The `-m` stamps the files with the current time, so that the build sees them as new.
Replace the two paths with your own: the ZIP, and the folder that *contains* `YellowRooms59`.

```bat
tar -xmf "C:\path\to\YellowRooms59.zip" -C "C:\path\to\folder" YellowRooms59/Source YellowRooms59/Config YellowRooms59/Content/SourceArt YellowRooms59/Content/Python
```

`Config` belongs to it since the realism pass, which turns on traced light there. It also sets the project settings back to those of the ZIP.

Then build. Lines with `Compile [x64]` must appear; if there are none, the new code was not built.
When `Content/SourceArt` or `yr_setup.py` changed, as with every new level, run the import (step 5 below) once more.

## Walking the later levels

Project Settings → Game → **Yellow Rooms** → World → **Start Level** = *Level 1* to *Level 13*, or *Level 0.5* (last in the list), then Play. Set it back to
*Level 0* the same way. F5 / F9 keep one save for all; loading it goes to the level it was made in.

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

   This creates `/Game/YellowRooms/{Textures,Audio,Materials}`. The first run takes a while: it draws the walls, floors and
   other surfaces at up to 4K, each with its relief, into `Saved/YRArt` (nearly 3 GB), and then imports them.
   `yr_setup.run(2048)` is quicker and needs less room. Without this step the game still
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
| Left click or E | from close by: press the key of a keypad that is looked at; in Level 2, take a tunnel's lamp out of its holder or put it back; in Level 3, put a wall lamp out or light it, tilt or straighten a picture, pull the lever; in Level 4, turn one of the clock's two wheels; in Level 5, turn one of the two handles; in Level 6, raise or lower the flag of a letter box, try a front door, turn a latch |
| Space | in Level 0.5 (and in the last steps of the corridor that leads there): tap to hop; hold, look where to go and let go to leap there. On a gamepad: right shoulder |
| Right click or Q | on a keypad, from close by: clear what was typed |
| Esc or Tab | release / recapture the mouse (in the editor, Esc ends Play-In-Editor: use Tab) |
| F3 | world statistics overlay |
| F5 / F9 | quick save / quick load |

In Level 0.5, C or Ctrl switches to treading carefully and back: slower, lower, and never over an edge. Jumping is disabled in all other levels.

## What the graphics card decides

With a card that can trace rays (DirectX 12, shader model 6), light is followed from surface to surface, every lamp casts shadows, and
glass, water and wet floors mirror the room. Without one the game says so in the log (`LogYRLight`) and uses stand-ins for that light; all surfaces
keep their relief, and Levels 0.5 and 8 to 12, whose light comes with the level, look nearly the same either way. Nothing has to be set.
The project now asks for ray tracing, so the editor compiles its shaders again the first time it is opened, which takes long.

## Tests without Unreal

```bash
cmake -S Tests/Core -B build/core -DCMAKE_BUILD_TYPE=Release
```

```bash
cmake --build build/core -j
```

```bash
for t in build/core/yr_*_tests; do $t || break; done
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
- start level, seed and generation budget;
- real light (*Real Light*: where the graphics card can trace rays, always, never) and how many lamps it may use;
- light pool size and shadowed share, for computers without it;
- troffer lumens and fixed exposure, and the light values of the later levels;
- whether anything lives in the levels;
- eye height, movement speeds and mouse sensitivity;
- the winding flip (see `Docs/STATUS.md`).
