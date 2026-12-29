#!/bin/sh
# Runs every fast suite side by side. Usage: tools/check.sh   (PYTHON=... to pick an interpreter)
cd "$(dirname "$0")/.." || exit 1
PY="${PYTHON:-python3}"
LOG="$(mktemp -d)"
trap 'rm -rf "$LOG"' EXIT
pids=""
run() { name="$1"; shift; ( "$@" >"$LOG/$name" 2>&1; echo $? >"$LOG/$name.code" ) & pids="$pids $!"; }
for f in rules services random_play api; do
  run "$f" "$PY" -m pytest -q -p no:cacheprovider "tests/test_$f.py"
done
run content "$PY" tools/validate_content.py
run sprites node --test tests/sprites.test.mjs
wait $pids
bad=0
for f in rules services random_play api content sprites; do
  code="$(cat "$LOG/$f.code")"
  if [ "$code" = 0 ]; then echo "ok    $f: $(grep -E 'passed|^OK|^# pass' "$LOG/$f" | tail -1)"
  else echo "FAIL  $f"; tail -40 "$LOG/$f"; bad=1; fi
done
exit $bad
