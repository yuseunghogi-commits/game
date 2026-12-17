#!/usr/bin/env bash
# The spatial core is shared with the validated UE 5.4 project. This checks that the copy compiled
# into this project (Source/YellowRooms/Spatial) is byte-identical to the 5.4 project's
# Source/YRSpatial core files, and the core tests identical to its Tests/Core/Main.cpp.
set -euo pipefail
here="$(cd "$(dirname "$0")/.." && pwd)"
base="$here/../YellowRooms"
if [ ! -d "$base/Source/YRSpatial" ]; then echo "baseline project not found at $base (zip copy: nothing to compare)"; exit 0; fi
# The generator (YRGenerate.h/.cpp) diverges on purpose: denser partitions, asked for after the
# first UE 5.9 runs (see Docs/STATUS.md). Every other core file must stay identical.
x=(-x YRGenerate.h -x YRGenerate.cpp)
diff -r "${x[@]}" "$here/Source/YellowRooms/Spatial/Public" "$base/Source/YRSpatial/Public"
diff -r "${x[@]}" "$here/Source/YellowRooms/Spatial/Private/Core" "$base/Source/YRSpatial/Private/Core"
cmp "$here/Tests/Core/CoreTests.cpp" "$base/Tests/Core/Main.cpp"
echo "spatial core (except the generator, changed on purpose) and core tests are identical to the 5.4 baseline"
