"""Command-line entry point: ``python -m sim.run <scenario> [--variant NAME]``.

Scenarios write CSV + PNG to ``results/<scenario>/`` and one line to
``results/summary.md`` (work order section 5.6); the runner adds
``result.json`` (the scenario's return value) to the same folder.
"""
from __future__ import annotations

import argparse
import importlib
import pathlib
import sys

from . import report
from .config import load_config
from .scenarios import REGISTRY


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(prog="python -m sim.run", description=__doc__)
    ap.add_argument("scenario", help="scenario name, 'list' or 'all'")
    ap.add_argument("--variant", default=None, help="overlay in config/variants/ (default: baseline)")
    ap.add_argument("--config", default=None, help="alternative YAML file")
    args = ap.parse_args(argv)
    if args.scenario == "list":
        for key, mod in REGISTRY.items():
            print(f"{key:8s} {mod}")
        return 0
    names = list(REGISTRY) if args.scenario == "all" else [args.scenario]
    cfg = load_config(args.config, args.variant)
    for name in names:
        key = name.lower()
        modname = REGISTRY.get(key) or next((m for m in REGISTRY.values() if m == key), None)
        if modname is None:
            print(f"unknown scenario '{name}'. Use 'list'.", file=sys.stderr)
            return 2
        mod = importlib.import_module(f"sim.scenarios.{modname}")
        res = mod.run(cfg)
        if res.get("dir"):   # machine-readable copy of what the scenario returned (read by tools/make_gate3_report.py)
            report.write_json(pathlib.Path(res["dir"]) / "result.json", {k: v for k, v in res.items() if k != "dir"})
        print(f"[{modname}] variant={cfg['meta']['variant']} -> {'PASS' if res.get('passed') else 'see report'}; "
              f"output: {res.get('dir')}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
