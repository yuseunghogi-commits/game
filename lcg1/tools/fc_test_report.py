"""State-machine test report of the flight-controller script (work order section 10, Gate 3).

    python tools/fc_test_report.py

Runs the PC tests of ``fc/lcg1.lua`` (``fc/tests``: the real script in Lua 5.3
against mock ArduPilot bindings, and inside the flight simulation), and writes

    results/fc_tests/test_report.json     machine-readable (read by tools/make_gate3_report.py)
    results/fc_tests/state_machine_tests.md

These are PC tests.  Nothing here was run on a flight controller or in SITL.
"""
from __future__ import annotations

import importlib
import json
import os
import pathlib
import re
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET

ROOT = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from sim.config import results_dir  # noqa: E402

TESTS = ROOT / "fc" / "tests"
MODULES = [  # file, what it covers (work-order section)
    ("test_fc_state_machine", "state machine: states, switch, entry conditions (6.3)"),
    ("test_fc_guards", "guards, latch, re-arm, hand-back, script error, D-08 expiry (6.3)"),
    ("test_fc_trim_and_hold", "LIQUID_FULL trim check and firmware integrator hold (Gate-1 item 6, API_NOTES 14a)"),
    ("test_fc_outputs", "piston, pump, elevon and throttle outputs; control-law signs; watchdog (6.4)"),
    ("test_fc_spray", "spray modes, zone and drift check, remaining volume, dump before landing (6.5, Gate-2 items 7-8)"),
    ("test_fc_params", "generated parameter files, firmware names, board profiles, script load (6.2, 6.7)"),
    ("test_fc_lua_in_loop", "the Lua script flying the 6-DOF simulation; log overlay tool (5.5, 6.8)"),
]
LIQUID_STATES = ("LIQUID_ROLL", "LIQUID_FULL")     # ids of the parametrised fixture in fc/tests/conftest.py


def run_pytest(xml: pathlib.Path) -> int:
    env = dict(os.environ, PYTHONPATH=str(ROOT))
    env.pop("LCG1_VARIANT", None)
    cmd = [sys.executable, "-m", "pytest", "-p", "no:cacheprovider", "--no-header", str(TESTS), f"--junitxml={xml}", "-o", "junit_family=xunit1"]
    return subprocess.run(cmd, cwd=ROOT, env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL).returncode


def parse(xml: pathlib.Path) -> list[dict]:
    cases = []
    for tc in ET.parse(xml).getroot().iter("testcase"):
        outcome = "passed"
        for child in tc:
            if child.tag in ("failure", "error"):
                outcome = "failed"
            elif child.tag == "skipped":
                outcome = "skipped"
        name = tc.get("name", "")
        m = re.match(r"([^\[]+)(?:\[(.*)\])?$", name)
        cases.append({"module": tc.get("classname", "").split(".")[-1], "function": m.group(1), "case": m.group(2) or "",
                      "outcome": outcome, "time_s": float(tc.get("time", 0.0))})
    return cases


def tables() -> dict:
    """Entry-condition and guard case lists of the test modules (name, code, text)."""
    sys.path.insert(0, str(TESTS))
    sm, gd = importlib.import_module("test_fc_state_machine"), importlib.import_module("test_fc_guards")
    return {"entry": [{"name": b[0], "block_code": int(b[2]), "message_contains": b[3]} for b in sm.BLOCKS],
            "guards": [{"name": g[0], "guard_code": int(g[2]), "message_contains": g[3], "within_s": float(g[4])} for g in gd.GUARDS]}


def build(cases: list[dict]) -> dict:
    tab = tables()
    count = lambda rows, o: sum(1 for r in rows if r["outcome"] == o)  # noqa: E731
    modules = []
    for mod, title in MODULES:
        rows = [c for c in cases if c["module"] == mod]
        funcs = []
        for fn in dict.fromkeys(r["function"] for r in rows):
            fr = [r for r in rows if r["function"] == fn]
            funcs.append({"name": fn, "cases": len(fr), "passed": count(fr, "passed"), "failed": count(fr, "failed"), "skipped": count(fr, "skipped")})
        modules.append({"module": mod, "covers": title, "tests": len(rows), "passed": count(rows, "passed"), "failed": count(rows, "failed"),
                        "skipped": count(rows, "skipped"), "time_s": round(sum(r["time_s"] for r in rows), 1), "functions": funcs})
    known = {m for m, _ in MODULES}
    other = [c for c in cases if c["module"] not in known]
    by_case = {(c["function"], c["case"]): c["outcome"] for c in cases}
    for e in tab["entry"]:
        e["outcome"] = by_case.get(("test_entry_condition", e["name"]), "missing")
    for g in tab["guards"]:
        g["outcome"] = {s: by_case.get(("test_guard_latches_to_elevon", f"{s}-{g['name']}"),
                                       by_case.get(("test_guard_latches_to_elevon", f"{g['name']}-{s}"), "missing")) for s in LIQUID_STATES}
    return {"what": "PC tests of fc/lcg1.lua: Lua 5.3 (lupa) with mock ArduPilot bindings, and the script inside the 6-DOF simulation. "
                    "Not run on a flight controller or in SITL.",
            "total": len(cases), "passed": count(cases, "passed"), "failed": count(cases, "failed"), "skipped": count(cases, "skipped"),
            "unlisted_tests": len(other), "modules": modules, "entry_conditions": tab["entry"], "guards": tab["guards"]}


def markdown(rep: dict) -> str:
    L = ["# State-machine test report: fc/lcg1.lua", "",
         rep["what"], "",
         f"**{rep['passed']} of {rep['total']} tests passed** ({rep['failed']} failed, {rep['skipped']} skipped).", "",
         "## Test modules", "", "| module | covers | tests | passed | failed | time [s] |", "|---|---|---|---|---|---|"]
    for m in rep["modules"]:
        L.append(f"| `fc/tests/{m['module']}.py` | {m['covers']} | {m['tests']} | {m['passed']} | {m['failed']} | {m['time_s']} |")
    L += ["", "## Entry conditions (state stays ELEVON, block code and message checked)", "",
          "| condition | block code | message contains | result |", "|---|---|---|---|"]
    for e in rep["entry_conditions"]:
        L.append(f"| {e['name']} | {e['block_code']} | {e['message_contains']} | {e['outcome']} |")
    L += ["", "## Guards (latch to ELEVON from each liquid state, message and time checked)", "",
          "| condition | guard code | message contains | within [s] | from LIQUID_ROLL | from LIQUID_FULL |", "|---|---|---|---|---|---|"]
    for g in rep["guards"]:
        L.append(f"| {g['name']} | {g['guard_code']} | {g['message_contains']} | {g['within_s']:g} | {g['outcome']['LIQUID_ROLL']} | {g['outcome']['LIQUID_FULL']} |")
    L += ["", "Guards 7 (piston mismatch), 9 (script error), 10 and 11 (roll / pitch saturation with dwell) have their own tests in "
              "`test_fc_guards.py` (listed below).", "", "## All tests", ""]
    for m in rep["modules"]:
        L += [f"### `{m['module']}.py`", "", "| test | cases | passed |", "|---|---|---|"]
        L += [f"| {fn['name']} | {fn['cases']} | {fn['passed']} |" for fn in m["functions"]]
        L.append("")
    return "\n".join(L)


def main() -> int:
    try:
        import lupa  # noqa: F401
    except ImportError:
        print("the 'lupa' package (Lua 5.3 interpreter) is needed to run the script tests: pip install lupa", file=sys.stderr)
        return 2
    out = results_dir() / "fc_tests"
    out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        xml = pathlib.Path(tmp) / "junit.xml"
        code = run_pytest(xml)
        if not xml.exists():
            print(f"pytest did not produce a report (exit code {code})", file=sys.stderr)
            return 2
        rep = build(parse(xml))
    (out / "test_report.json").write_text(json.dumps(rep, indent=1) + "\n", encoding="utf-8")
    (out / "state_machine_tests.md").write_text(markdown(rep) + "\n", encoding="utf-8")
    print(f"{rep['passed']} of {rep['total']} passed, {rep['failed']} failed, {rep['skipped']} skipped -> {out / 'state_machine_tests.md'}")
    return 0 if rep["failed"] == 0 and rep["total"] > 0 else 1


if __name__ == "__main__":
    sys.exit(main())
