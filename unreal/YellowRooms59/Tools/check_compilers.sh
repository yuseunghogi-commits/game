#!/bin/bash
# The same seed must give the same map whatever compiler built it: compares g++ and clang++ (needs both).
# usage: Tools/check_compilers.sh [work folder]
set -e
root=$(cd "$(dirname "$0")/.." && pwd)
core=$root/Source/YellowRooms/Spatial
work=${1:-$(mktemp -d)}
for cc in g++ clang++; do
  mkdir -p "$work/$cc"
  for f in "$root/Tests/Core/Fingerprint.cpp" "$core"/Private/Core/*.cpp; do
    o=$work/$cc/$(basename "$f" .cpp).o
    if [ ! -f "$o" ] || [ -n "$(find "$f" "$core" -newer "$o" \( -name '*.h' -o -path "$f" \) -print -quit)" ]; then printf '%s\0' "$cc -std=c++17 -O2 -DYELLOWROOMSSPATIAL_API= -I'$core/Public' -I'$core/Private' -c '$f' -o '$o'"; fi
  done
done | xargs -0 -P4 -I{} sh -c '{}'
for cc in g++ clang++; do $cc "$work/$cc"/*.o -o "$work/$cc/fingerprint" && "$work/$cc/fingerprint" > "$work/$cc.txt" & done
wait
cat "$work/g++.txt"
if cmp -s "$work/g++.txt" "$work/clang++.txt"; then echo "same maps with both compilers"; else echo "DIFFERENT with clang++:"; diff "$work/g++.txt" "$work/clang++.txt" | grep '^>'; exit 1; fi
