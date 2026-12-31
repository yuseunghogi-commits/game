#!/bin/sh
# Runs every suite side by side. Usage: tools/check.sh   (PYTHON=... to pick an interpreter)
cd "$(dirname "$0")/.." || exit 1
PY="${PYTHON:-python3}"
LOG="$(mktemp -d)"
trap 'rm -rf "$LOG"' EXIT
pids=""
run() { name="$1"; shift; ( "$@" >"$LOG/$name" 2>&1; echo $? >"$LOG/$name.code" ) & pids="$pids $!"; }
# The sprite suite measures rendering time, so it runs alone first (about a second).
run sprites node --test tests/sprites.test.mjs
wait $pids
for f in rules services random_play api solo; do
  run "$f" "$PY" -m pytest -q -p no:cacheprovider "tests/test_$f.py"
done
BROWSER="first_session two_friends group_chat double_tap top_levels installable"
for t in $BROWSER; do
  run "browser_$t" "$PY" -m pytest -q -p no:cacheprovider tests/test_browser.py -k "$t"
done
for t in come_back without_storage; do
  run "solo_$t" "$PY" -m pytest -q -p no:cacheprovider tests/test_solo_browser.py -k "$t"
done
run content "$PY" tools/validate_content.py
wait $pids
bad=0
names="rules services random_play api content sprites solo solo_come_back solo_without_storage"
for t in $BROWSER; do names="$names browser_$t"; done
for f in $names; do
  code="$(cat "$LOG/$f.code")"
  if [ "$code" = 0 ]; then echo "ok    $f: $(grep -E ' passed|^OK|^# pass|^ℹ pass' "$LOG/$f" | tail -1)"
  else echo "FAIL  $f"; tail -40 "$LOG/$f"; bad=1; fi
done
exit $bad
