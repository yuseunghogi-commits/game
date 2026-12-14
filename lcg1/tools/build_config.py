"""Recompute the CALC values of the configuration and write them back.

    python tools/build_config.py            print stored vs recomputed values
    python tools/build_config.py --apply    edit config/lcg1.yaml in place (comments kept) and
                                            regenerate config/variants/r80.yaml

CALC values (sim/sizing.py:solve_calc_values): roll-loop line bore, servo class
and slew limit (selection rule), piston-face offset, spray tank capacity (cap
margin rule), balance station, spray-bag station, hook station, thrust-line
height, tip-fin split and tail-bumper depth (belly-landing rules),
elevon-trimmed C_Lmax, trim-check tolerance.

The R80 comparison variant (Gate-1 decision 2) is derived from the baseline and
the ``comparison_variants.r80`` block of the YAML with the same rules.

Reference speed (Gate-1 decision 5): when the Monte Carlo scenario has been run,
``results/s12_monte_carlo*/selection.json`` holds the speed it selected.  This
tool adopts it as ``flight.v_ref`` (baseline: in the YAML; a variant: in its
overlay, only if it differs from the baseline).  After a change of ``v_ref``
all scenarios must be repeated, S12 included.
"""
from __future__ import annotations

import argparse
import copy
import json
import pathlib
import sys

import numpy as np
import yaml

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))

from sim import yamledit  # noqa: E402
from sim.config import DEFAULT_CONFIG, VARIANT_DIR, deep_merge, load_config, results_dir  # noqa: E402
from sim.sizing import solve_calc_values  # noqa: E402

# dotted YAML path -> function(cfg) returning the value to store
CALC_PATHS = {
    "roll_loop.lines.id_m": lambda c: c["roll_loop"]["lines"]["id_m"],
    "roll_loop.servo.class": lambda c: c["roll_loop"]["servo"]["class"],
    "roll_loop.servo.slew_time_s": lambda c: c["roll_loop"]["servo"]["slew_time_s"],
    "roll_loop.unit.piston_face_offset_m": lambda c: c["roll_loop"]["unit"]["piston_face_offset_m"],
    "spray.tank_max_m3": lambda c: c["spray"]["tank_max_m3"],
    "spray.tank_nominal_m3": lambda c: c["spray"]["tank_nominal_m3"],
    "spray.bag.pos_m": lambda c: c["spray"]["bag"]["pos_m"],
    "mass.cg_target.balance_x_m": lambda c: c["mass"]["cg_target"]["balance_x_m"],
    "propulsion.thrust_pos_m": lambda c: c["propulsion"]["thrust_pos_m"],
    "launch_landing.hook.x_m": lambda c: c["launch_landing"]["hook"]["x_m"],
    "launch_landing.tail_bumper.drop_below_skid_m": lambda c: c["launch_landing"]["tail_bumper"]["drop_below_skid_m"],
    "tip_fins.fraction_above": lambda c: c["tip_fins"]["fraction_above"],
    "aero.cl_max_trimmed": lambda c: c["aero"]["cl_max_trimmed"],
    "control.trim_check.tolerance_deg": lambda c: c["control"]["trim_check"]["tolerance_deg"],
    "pitch_loop.end_stop.fraction": lambda c: c["pitch_loop"]["end_stop"]["fraction"],
    "pitch_loop.end_stop.fraction_after_np": lambda c: c["pitch_loop"]["end_stop"]["fraction_after_np"],
    "spray.logic.agl_min_m": lambda c: c["spray"]["logic"]["agl_min_m"],
    "spray.logic.agl_max_m": lambda c: c["spray"]["logic"]["agl_max_m"],
    "spray.logic.modes.low.agl_min_m": lambda c: c["spray"]["logic"]["modes"]["low"]["agl_min_m"],
    "spray.logic.modes.dump.agl_min_m": lambda c: c["spray"]["logic"]["modes"]["dump"]["agl_min_m"],
    "spray.logic.modes.dump.agl_max_m": lambda c: c["spray"]["logic"]["modes"]["dump"]["agl_max_m"],
    "spray.logic.drift.settling_speed_mps": lambda c: c["spray"]["logic"]["drift"]["settling_speed_mps"],
}


def selected_v_ref(variant: str | None = None) -> float | None:
    """Reference speed selected by S12 for the baseline or a variant; None if S12 has not been run."""
    name = "s12_monte_carlo" + ("" if variant in (None, "baseline") else f"__{variant}")
    path = results_dir() / name / "selection.json"
    if not path.exists():
        return None
    sel = json.loads(path.read_text(encoding="utf-8"))
    if sel.get("confirmed_by_user") or bool(load_config()["flight"].get("v_ref_confirmed", False)):
        return None                              # Gate-2 decision C: the reference speed is no longer chosen by S12
    return float(sel["v_ref_selected"]) if sel.get("a_candidate_qualifies") else None


def _get(cfg, dotted):
    node = cfg
    for part in dotted.split("."):
        node = node[part]
    return node


def _nest(dotted, value, into):
    parts = dotted.split(".")
    node = into
    for part in parts[:-1]:
        node = node.setdefault(part, {})
    node[parts[-1]] = value


def scale_roll_unit(cfg: dict, volume_m3: float) -> None:
    """Scale the roll unit to another displaced volume (trade-study scaling law)."""
    rl = cfg["roll_loop"]
    scale = (volume_m3 / float(rl["displaced_volume_m3"])) ** float(cfg["trade_study"]["roll_unit_structure_exponent"])
    rl["displaced_volume_m3"] = float(volume_m3)
    rl["unit"]["structure_mass_kg"] = round(float(rl["unit"]["structure_mass_kg"]) * scale, 4)
    rl["unit"]["carriage_mass_kg"] = round(float(rl["unit"]["carriage_mass_kg"]) * scale, 4)


def build_variant(base: dict, name: str) -> tuple[dict, dict]:
    """Overlay (dict) for a comparison variant and its CALC report."""
    spec = base["comparison_variants"][name]
    cfg = deep_merge(copy.deepcopy(base), spec.get("overrides") or {})
    if "roll_displaced_volume_m3" in spec:
        scale_roll_unit(cfg, float(spec["roll_displaced_volume_m3"]))
    if "roll_line_id_candidates_m" in spec:
        cfg["roll_loop"]["lines"]["id_candidates_m"] = list(spec["roll_line_id_candidates_m"])
    if "servo_torque_margin" in spec:
        cfg["servo_model"]["torque_margin"] = float(spec["servo_torque_margin"])
    v_sel = selected_v_ref(name)
    if v_sel is not None:
        cfg["flight"]["v_ref"] = v_sel
    calc = solve_calc_values(cfg)
    overlay: dict = {"variant_meta": {"name": name, "description": spec["description"],
                                      "generated_by": "tools/build_config.py --apply (do not edit by hand)"}}
    paths = list(CALC_PATHS) + ["roll_loop.displaced_volume_m3", "roll_loop.unit.structure_mass_kg",
                                "roll_loop.unit.carriage_mass_kg", "roll_loop.lines.id_candidates_m", "servo_model.torque_margin",
                                "flight.v_ref", "pitch_loop.end_stop.state"]
    for dotted in paths:
        new = _get(cfg, dotted)
        if new != _get(base, dotted):
            _nest(dotted, new, overlay)
    return overlay, calc


def calc_report(cfg: dict) -> tuple[dict, dict, dict]:
    """Stored CALC values, the recomputed ones and the report of the derivation.

    ``cfg`` is updated in place with the recomputed values.  The derivation is
    idempotent: on a configuration that already holds its CALC values
    ``stored == recomputed`` (checked in sim/tests/test_config.py)."""
    stored = {k: copy.deepcopy(fn(cfg)) for k, fn in CALC_PATHS.items()}
    calc = solve_calc_values(cfg)
    new = {k: copy.deepcopy(fn(cfg)) for k, fn in CALC_PATHS.items()}
    return stored, new, calc


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--apply", action="store_true")
    args = ap.parse_args()
    cfg = load_config()
    v_yaml, v_sel = float(cfg["flight"]["v_ref"]), selected_v_ref()
    if v_sel is not None:
        cfg["flight"]["v_ref"] = v_sel           # the CALC values below belong to the selected speed
    stored, new, calc = calc_report(cfg)
    if v_sel is None:
        print(f"flight.v_ref {v_yaml:g} m/s" + (" (confirmed at Gate 2; S12 checks it)" if cfg["flight"].get("v_ref_confirmed")
                                                else " (no S12 selection found: run `python -m sim.run s12`)"))
    else:
        print(f"flight.v_ref {v_yaml:g} m/s, S12 selection {v_sel:g} m/s" + ("" if v_sel == v_yaml else "   <-- differs: repeat all scenarios after --apply"))
        if v_sel != v_yaml:
            new["flight.v_ref"] = v_sel
    print("baseline CALC values")
    for k in CALC_PATHS:
        flag = "" if stored[k] == new[k] else "   <-- differs"
        print(f"  {k:38s} stored {str(stored[k]):28s} recomputed {str(new[k])}{flag}")
    cap = calc["spray_capacity"]
    print(f"  spray capacity rule: dry mass {cap['dry_mass_kg'] * 1e3:.1f} g, margin at capacity "
          f"{cap['margin_at_capacity_kg'] * 1e3:.1f} g -> {'meets' if cap['feasible'] else 'does not meet'} the "
          f"{cap['required_margin_kg'] * 1e3:.0f} g margin rule with >= {float(cfg['spray']['tank_min_m3']) * 1e6:.0f} mL")
    if args.apply:
        changed = yamledit.set_values(DEFAULT_CONFIG, new)
        print("config/lcg1.yaml:", "updated " + ", ".join(changed) if changed else "no change")
        reloaded = load_config()
        for k, fn in CALC_PATHS.items():
            assert fn(reloaded) == new[k], f"write-back failed for {k}"
    base = load_config()
    for name in base.get("comparison_variants", {}):
        overlay, vcalc = build_variant(base, name)
        cap = vcalc["spray_capacity"]
        if vcalc.get("end_stops"):
            print(f"variant {name}: pitch end stops {overlay.get('pitch_loop', {}).get('end_stop', {}).get('fraction', base['pitch_loop']['end_stop']['fraction'])}")
        print(f"variant {name}: lines {vcalc['roll_line_id_m'] * 1e3:.0f} mm, servo {vcalc['roll_servo_class']}, "
              f"tank {vcalc['tank_max_m3'] * 1e6:.0f} mL, margin to cap at that tank {cap['margin_at_capacity_kg'] * 1e3:+.1f} g "
              f"({'within' if cap['margin_at_capacity_kg'] >= 0 else 'OVER'} the cap) -> "
              f"{'meets' if cap['feasible'] else 'does not meet'} the {cap['required_margin_kg'] * 1e3:.0f} g margin rule")
        if args.apply:
            path = VARIANT_DIR / f"{name}.yaml"
            head = (f"# LCG-1 variant overlay: {base['comparison_variants'][name]['description']}\n"
                    "# Generated by tools/build_config.py --apply from config/lcg1.yaml — do not edit by hand.\n"
                    f"# Use:  python -m sim.run <scenario> --variant {name}\n")
            path.write_text(head + yaml.safe_dump(overlay, sort_keys=False, allow_unicode=True), encoding="utf-8")
            print(f"  wrote {path.relative_to(path.parents[2])}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
