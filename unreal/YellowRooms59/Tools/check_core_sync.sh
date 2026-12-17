#!/usr/bin/env bash
# The spatial core is shared with the validated UE 5.4 project. This checks the copy here is
# byte-identical to unreal/YellowRooms/Source/YRSpatial, and the core tests identical to its
# Tests/Core/Main.cpp. Run from anywhere inside the repository.
set -euo pipefail
here="$(cd "$(dirname "$0")/.." && pwd)"
base="$here/../YellowRooms"
if [ ! -d "$base/Source/YRSpatial" ]; then echo "baseline project not found at $base (zip copy: nothing to compare)"; exit 0; fi
diff -r "$here/Source/YRSpatial" "$base/Source/YRSpatial" && cmp "$here/Tests/Core/CoreTests.cpp" "$base/Tests/Core/Main.cpp" \
  && echo "YRSpatial and the core tests are identical to the 5.4 baseline"
