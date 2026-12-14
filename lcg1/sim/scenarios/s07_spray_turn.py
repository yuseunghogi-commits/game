"""S7 — spraying the whole tank in a 25 deg turn; asserts R-04 (turn).

LIQUID_FULL, bank captured before the pump starts.  Same bag-position cases as
S6 (fore-aft and sideways, in still air and in light turbulence), turns in both
directions.  R-04: altitude deviation <= 10 m and no guard trip while the tank
empties.  The bank, airspeed and piston travel during the pass are reported as
well (the R-02 / R-03 bands are shown for reference).
"""
from __future__ import annotations

from . import s06_spray_pass as s6
from .common import *  # noqa: F401,F403

NAME = "s07_spray_turn"
ASSERTS = ["R-04"]


def run(cfg: dict) -> dict:
    out = report.scenario_dir(NAME, cfg)
    r2, r3, r4 = (cfg["requirements"][k] for k in ("R-02", "R-03", "R-04"))
    bank = float(r2["bank_deg"])
    cases = []
    for sgn, side in ((+1, "right"), (-1, "left")):
        for c in s6.cases_straight(cfg, sgn * bank):
            if "ELEVON" in c["name"] or "LIQUID_ROLL" in c["name"] or "pump delivers" in c["name"] or "half tank" in c["name"]:
                if sgn < 0:
                    continue
            d = dict(c)
            d["name"] = f"{side} turn, {c['name']}"
            cases.append(d)
    sim, log = s6.fly(cfg, cases, duration=50.0, seed=707)
    rows = s6.evaluate(cfg, cases, sim, log)
    report.write_csv(out / "spray_turn.csv", rows)
    tol = 1e3 * float(cfg["spray"]["bag"]["position_tolerance_m"])
    liquid = [r for r in rows if r["mode"] == "LIQUID_FULL"]
    in_tol = [r for r in liquid if abs(r["bag_dx_mm"]) <= tol + 1e-6 and abs(r["bag_dy_mm"]) <= tol + 1e-6]
    robust = [r for r in liquid if r not in in_tol]
    passed = bool(all(r["R-04"] for r in in_tol))
    names = [c["name"] for c in cases]
    pick = ["right turn, bag in place", "left turn, bag in place"] + [n for n in names if n.startswith("right") and "fore-aft" in n and "gust" not in n and "20" in n] \
        + [n for n in names if n.startswith("right") and "sideways" in n and "20" in n]
    s6.spray_plot(out / "spray_turn.png", cfg, cases, log, rows, f"S7 spraying in a 25 deg turn, LIQUID_FULL, still air ({cfg['meta']['variant']})", pick)
    save_run_csv(out / "timeseries_right_turn.csv", log, 0)
    worst, worst_r = max(in_tol, key=lambda r: r["altitude_dev_max_m"]), max(robust, key=lambda r: r["altitude_dev_max_m"])
    sat = [r for r in liquid if r["pitch_piston_max"] >= 0.995]
    md = header("S7 spraying in a 25 deg turn (R-04)", cfg) + [
        f"**R-04 (turn): {pf(passed)}** — bag within its +-{tol:.0f} mm mounting tolerance: altitude deviation at most {worst['altitude_dev_max_m']:.2f} m "
        f"(limit {r4['altitude_tol_m']:.0f} m), no guard trip, in {len(in_tol)} cases ({sum(r['turbulence'] for r in in_tol)} in turbulence).", "",
        f"- Bank error during the pass at most {max(r['bank_err_max_deg'] for r in in_tol):.2f} deg (R-02 band +-{r2['tolerance_deg']:.0f} deg), airspeed deviation at most "
        f"{max(r['airspeed_dev_max_mps'] for r in in_tol):.2f} m/s (R-03 band +-{r3['airspeed_tol']:.1f} m/s).",
        f"- Bag off its place by 20 mm (robustness): worst altitude deviation {worst_r['altitude_dev_max_m']:.2f} m ({worst_r['case']}); "
        f"R-04 {'met in all of these' if all(r['R-04'] for r in robust) else 'NOT met in: ' + ', '.join(r['case'] for r in robust if not r['R-04'])}.",
        f"- Pitch piston: up to {max(r['pitch_piston_max'] for r in liquid):.2f} of its travel; on its end stop at some moment in {len(sat)} of {len(liquid)} runs "
        "(the turn itself needs about 0.6 aft in a right turn; the throttle spill-over takes the rest).",
        f"- Roll piston: up to {max(r['roll_piston_max'] for r in liquid):.2f} of its travel (in turbulence); in still air up to "
        f"{max(r['roll_piston_max'] for r in liquid if not r['turbulence']):.2f} with the bag 20 mm sideways.", "",
        report.md_table(rows, digits=3), "",
        "Files: `spray_turn.csv/.png`, `timeseries_right_turn.csv`.", ""]
    write_md(out, "s07.md", md)
    report.update_summary(NAME, cfg, (
        f"whole tank sprayed in 25 deg turns (both directions, {len(in_tol)} cases within the bag tolerance): altitude deviation <= "
        f"{worst['altitude_dev_max_m']:.2f} m, bank error <= {max(r['bank_err_max_deg'] for r in in_tol):.2f} deg, no guard trip -> R-04 (turn) {pf(passed)}; "
        f"bag 20 mm off: {worst_r['altitude_dev_max_m']:.2f} m."))
    return {"passed": passed, "requirements": {"R-04": passed}, "rows": rows, "dir": str(out)}
