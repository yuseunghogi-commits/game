"""Recompute the CALC values of the configuration (balance station, spray-bag
station, elevon-trimmed C_Lmax, roll piston-face offset) and print them next to
the stored values.

Usage:  python tools/balance_writeback.py [--variant NAME] [--apply]

With --apply the baseline YAML is edited in place (text substitution keeps the
comments).  For a variant the values are only printed; copy them into the
overlay file.
"""
from __future__ import annotations

import argparse
import pathlib
import re
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))

from sim.config import DEFAULT_CONFIG, load_config  # noqa: E402
from sim.sizing import solve_calc_values  # noqa: E402


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--variant", default=None)
    ap.add_argument("--apply", action="store_true")
    args = ap.parse_args()
    cfg = load_config(variant=args.variant)
    stored = {"balance_x_m": cfg["mass"]["cg_target"]["balance_x_m"], "bag_x_m": cfg["spray"]["bag"]["pos_m"][0],
              "cl_max_trimmed": cfg["aero"]["cl_max_trimmed"],
              "roll_piston_face_offset_m": cfg["roll_loop"]["unit"]["piston_face_offset_m"]}
    new = solve_calc_values(cfg)
    for key in stored:
        print(f"{key:28s} stored {stored[key]:8.4f}   recomputed {new[key]:8.4f}")
    if args.apply:
        if args.variant:
            print("--apply only edits the baseline file; copy the values into the variant overlay.")
            return 1
        text = DEFAULT_CONFIG.read_text(encoding="utf-8")
        subs = [(r"(\n    balance_x_m: )[-0-9.]+", f"{new['balance_x_m']:.4f}"),
                (r"(\n  bag:\n    pos_m: \[)[-0-9.]+", f"{new['bag_x_m']:.4f}"),
                (r"(\n  cl_max_trimmed: )[0-9.]+", f"{new['cl_max_trimmed']:.2f}"),
                (r"(\n    piston_face_offset_m: )[0-9.]+(?=      # CALC)", f"{new['roll_piston_face_offset_m']:.3f}")]
        for pattern, value in subs:
            text, n = re.subn(pattern, lambda m, v=value: m.group(1) + v, text)
            assert n == 1, pattern
        DEFAULT_CONFIG.write_text(text, encoding="utf-8")
        print("config/lcg1.yaml updated.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
