#!/usr/bin/env bash
# The spatial core is shared with the validated UE 5.4 project. This checks that, apart from the files
# listed below, the copy compiled into this project (Source/YellowRooms/Spatial) is byte-identical to
# the 5.4 project's Source/YRSpatial core files, and the core tests to its Tests/Core/Main.cpp.
set -euo pipefail
here="$(cd "$(dirname "$0")/.." && pwd)"
base="$here/../YellowRooms"
if [ ! -d "$base/Source/YRSpatial" ]; then echo "baseline project not found at $base (zip copy: nothing to compare)"; exit 0; fi
# Changed on purpose (see Docs/STATUS.md); every other core file must stay identical:
#   YRGenerate.*    denser partitions, walls that reach the region edge are kept, a light in every room
#   YRGeom.*        walls that meet end to end, or butt against a wall's side, are joints, not defects; solid blocks
#   YRTypes.h, YRWorld.*  a level has its own region grid; blocks, crates and areas (Level 0's data and saves are unchanged)
#   YRSense.cpp     a wall seen across a region edge marks both regions visible
#   YRDirector.*    halls and pillar zones stay rare however long the level changes; what happens in Level 1
#   YRBays.*        new: Level 1's layout
#   YRLightField.*  new: what each troffer lights and which of them light the view
#   YRTube.*        new: how a failing lamp burns
#   YRPlan.*        new: maps of any size with walls at any angle, and passages that lead elsewhere (Level 2 on)
#   YRPlanLight.*   new: what a lamp lights on such a map
#   YRPipes.*       new: Level 2's layout, circuits and way out
#   YRPlanKit.*     new: what the layouts from Level 3 on are drawn with
#   YRHotel.*       new: Level 3's layout, what can be put out of order, and way out
#   YRPlanFit.*     new: furniture and lamps for the layouts from Level 3 on
#   YRSchool.*      new: Level 4's layout, the sun, the hand bell and way out
#   YRMall.*        new: Level 5's layout, its ages, the rounds that bring them, and way out
#   YRSuburb.*      new: Level 6's layout, the letter boxes, the two houses that are one and way out
#   YRPools.*       new: Level 7's layout, its floors at two heights, how the ripples spread and way out
#   YRCourt.*       new: Level 13's layout, what its windows show and when that changes, and way out
#   YRSeam.*        new: Level 0's way out
#   YRFoot.*        new: walking for the levels that move the player themselves (Level 8 on)
#   YRGlow.*        new: the light of those levels, worked out before they are drawn
#   YRStairs.*      new: Level 8's wells and storeys, and what holds them together
#   YRSea.*         new: Level 9's mud, channels, ships and trails of prints
#   YRNet.*         new: ways laid along a turned lattice, for the stations and halls from Level 10 on
#   YRMetro.*       new: Level 10's train, tunnel and station
#   YRPort.*        new: Level 11's airport and its belts
#   YRMuseum.*      new: Level 12's museum and its pictures
#   YRBeast*        new: the creatures: ways, senses, behaviour
#   YRMotion*       new: recorded movements of people (100STYLE, CC BY 4.0; see CREDITS.md)
#   YRDrift*        new: Level 0.5's blocks, its light, how one moves there and way out
x=(-x "YRBeast*" -x "YRMotion*" -x YRExit.h -x YRExit.cpp -x YRGenerate.h -x YRGenerate.cpp -x YRTypes.h -x YRWorld.h -x YRWorld.cpp -x YRBays.h -x YRBays.cpp -x YRGeom.h -x YRGeom.cpp -x YRSense.cpp -x YRDirector.h -x YRDirector.cpp -x YRLightField.h -x YRLightField.cpp -x YRTube.h -x YRTube.cpp -x YRPlan.h -x YRPlan.cpp -x YRPlanLight.h -x YRPlanLight.cpp -x YRPipes.h -x YRPipes.cpp -x 'YRPlanKit.*' -x 'YRHotel.*' -x 'YRPlanFit.*' -x 'YRSchool.*' -x 'YRMall.*' -x 'YRSuburb.*' -x 'YRPools.*' -x 'YRCourt.*' -x 'YRSeam.*' -x 'YRDrift*' -x 'YRFoot.*' -x 'YRGlow.*' -x 'YRStairs.*' -x 'YRSea.*' -x 'YRNet.*' -x 'YRMetro.*' -x 'YRPort.*' -x 'YRMuseum.*')
diff -r "${x[@]}" "$here/Source/YellowRooms/Spatial/Public" "$base/Source/YRSpatial/Public"
diff -r "${x[@]}" "$here/Source/YellowRooms/Spatial/Private/Core" "$base/Source/YRSpatial/Private/Core"
cmp "$here/Tests/Core/CoreTests.cpp" "$base/Tests/Core/Main.cpp"
echo "spatial core (except the files changed on purpose, listed in this script) and core tests are identical to the 5.4 baseline"
