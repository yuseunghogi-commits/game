#!/usr/bin/env bash
# The spatial core is shared with the validated UE 5.4 project. This checks that the copy compiled
# into this project (Source/YellowRooms/Spatial) is byte-identical to the 5.4 project's
# Source/YRSpatial core files, and the core tests identical to its Tests/Core/Main.cpp.
set -euo pipefail
here="$(cd "$(dirname "$0")/.." && pwd)"
base="$here/../YellowRooms"
if [ ! -d "$base/Source/YRSpatial" ]; then echo "baseline project not found at $base (zip copy: nothing to compare)"; exit 0; fi
diff -r "$here/Source/YellowRooms/Spatial/Public" "$base/Source/YRSpatial/Public"
diff -r "$here/Source/YellowRooms/Spatial/Private/Core" "$base/Source/YRSpatial/Private/Core"
cmp "$here/Tests/Core/CoreTests.cpp" "$base/Tests/Core/Main.cpp"
echo "spatial core and core tests are identical to the 5.4 baseline"
