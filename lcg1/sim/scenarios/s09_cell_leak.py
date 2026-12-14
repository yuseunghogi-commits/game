"""S9 — cell leak (R-06).

One cell of a loop leaks at up to 5 mL/s (R-06) while the aircraft flies in
LIQUID_FULL.  The piston still follows its command, so the piston-follow check
sees nothing.  The controller keeps the aircraft balanced by pumping the
healthy half of the loop the other way, until the leaking half is empty and
the piston sits on its end stop: the loop then has no authority left.

The scenario is flown twice:

  A  with the guard list of work order section 6.3 only;
  B  with the two saturation guards approved at Gate 2 (decision E):
     ``control.guard.roll_saturation_*`` and ``pitch_saturation_*``, each with
     its dwell time (chosen in S18).
"""
from __future__ import annotations

from .. import failures as F
from .common import *  # noqa: F401,F403

NAME = "s09_cell_leak"
ASSERTS = ["R-06"]
DURATION = 150.0


def cases(cfg: dict):
    rate = float(cfg["requirements"]["R-06"]["leak_rate_m3_s"])
    base = [("roll right cell, 5 mL/s, straight", "roll", 0, rate, 0.0),
            ("roll left cell, 5 mL/s, straight", "roll", 1, rate, 0.0),
            ("roll right cell, 5 mL/s, 25 deg right turn", "roll", 0, rate, 25.0),
            ("roll left cell, 5 mL/s, 25 deg right turn", "roll", 1, rate, 25.0),
            ("roll right cell, 1 mL/s, straight", "roll", 0, 0.2 * rate, 0.0),
            ("pitch nose cell, 5 mL/s, straight", "pitch", 0, rate, 0.0),
            ("pitch tail cell, 5 mL/s, straight", "pitch", 1, rate, 0.0),
            ("pitch nose cell, 5 mL/s, 25 deg right turn", "pitch", 0, rate, 25.0),
            ("pitch tail cell, 5 mL/s, 25 deg right turn", "pitch", 1, rate, 25.0)]
    out = []
    gd = cfg["control"]["guard"]
    for tag, t_roll, t_pitch in (("A", 0.0, 0.0), ("B", float(gd["roll_saturation_time_s"]), float(gd["pitch_saturation_time_s"]))):
        for name, loop, side, q, phi in base:
            out.append({"name": f"{name} [{tag}]", "inject": F.leak(loop, side, q), "phi_deg": phi,
                        "overrides": {"control": {"guard": {"roll_saturation_time_s": t_roll, "pitch_saturation_time_s": t_pitch}}},
                        "set": tag, "loop": loop})
    return out


def run(cfg: dict) -> dict:
    out = report.scenario_dir(NAME, cfg)
    gd = cfg["control"]["guard"]
    if float(gd["roll_saturation_time_s"]) <= 0:
        raise SystemExit("S9 needs control.guard.roll_saturation_time_s > 0 for set B")
    cs = cases(cfg)
    res = F.fly(cfg, cs, duration=DURATION)
    for r, c in zip(res, cs):
        r["set"], r["loop"] = c["set"], c["loop"]
        log, k = r["_log"], r["_k"]
        r["liquid_lost_mL"] = 1e6 * float(log["mass"][k, int(np.argmax(log["t"] >= F.T_FAIL))] - log["mass"][k, -1]) / float(cfg["constants"]["rho_liquid"])
        # time at which the roll piston reaches its end stop (authority exhausted)
        sat = np.where((np.abs(log["xr_cmd"][k]) >= 0.999) & (log["t"] > F.T_FAIL))[0]
        r["roll_piston_at_stop_after_s"] = float(log["t"][sat[0]] - F.T_FAIL) if len(sat) and r["loop"] == "roll" else float("nan")
    cols = F.PUBLIC[:4] + ("roll_piston_at_stop_after_s", "bank_at_guard_deg", "altitude_loss_before_guard_m") + F.PUBLIC[5:] + ("liquid_lost_mL",)
    tab = [{k: r.get(k) for k in cols if k != "handback_delay_s"} for r in res]
    report.write_csv(out / "cell_leak.csv", tab)
    a = [r for r in res if r["set"] == "A"]
    b = [r for r in res if r["set"] == "B"]
    sa, sb = F.summarise(a), F.summarise(b)
    F.plot_cases(out / "roll_leak.png", res, ["roll left cell, 5 mL/s, straight [A]", "roll left cell, 5 mL/s, straight [B]",
                                              "roll left cell, 5 mL/s, 25 deg right turn [A]", "roll left cell, 5 mL/s, 25 deg right turn [B]"],
                 f"S9 roll cell leak, A = work-order guards, B = with the saturation guards ({cfg['meta']['variant']})", span=110.0)
    F.plot_cases(out / "pitch_leak.png", res, ["pitch nose cell, 5 mL/s, straight [B]", "pitch tail cell, 5 mL/s, straight [B]",
                                               "pitch tail cell, 5 mL/s, 25 deg right turn [B]"],
                 f"S9 pitch cell leak ({cfg['meta']['variant']})", span=60.0)
    ra = [r for r in a if r["loop"] == "roll" and r["guard_tripped"]]
    rb = [r for r in b if r["loop"] == "roll" and r["guard_tripped"]]
    pa, pb = [r for r in a if r["loop"] == "pitch"], [r for r in b if r["loop"] == "pitch"]
    pb_trip = [r for r in pb if r["guard_tripped"]]
    r6 = cfg["requirements"]["R-06"]
    stop5 = [r["roll_piston_at_stop_after_s"] for r in a if r["loop"] == "roll" and "5 mL/s" in r["case"] and np.isfinite(r["roll_piston_at_stop_after_s"])]
    passed = bool(sb["R-06"])
    worst_a, worst_b = max(a, key=lambda r: r["altitude_loss_m"]), max(b, key=lambda r: r["altitude_loss_m"])
    md = header("S9 cell leak (R-06)", cfg) + [
        f"LIQUID_FULL at v_ref, still air, leak starts at t = {F.T_FAIL:.0f} s; run length {DURATION:.0f} s.  Pass criteria (EST): controlled "
        f"flight within {r6['recover_time_s']:.0f} s of the guard, altitude loss <= {r6['altitude_loss_max_m']:.0f} m, no stall.", "",
        f"**R-06 for the leak cases: {pf(passed)}** with the saturation guards (set B: {sb['n_cases'] - sb['n_fail_R06']} of {sb['n_cases']}); "
        f"with the work-order guard list only (set A): {sa['n_cases'] - sa['n_fail_R06']} of {sa['n_cases']} "
        f"({pf(sa['R-06'])}).", "",
        "What happens (model): the controller balances the leak by pumping towards the leaking side, so the whole leaking half loop "
        f"(cell + syringe chamber, up to {max(r['liquid_lost_mL'] for r in res):.0f} mL) is lost.  The piston follows its command all the time, so the "
        "piston-follow check cannot see a leak.",
        f"- Roll loop, 5 mL/s: the piston reaches its end stop {min(stop5):.0f}-{max(stop5):.0f} s after the leak starts; from then on there is "
        "no liquid roll authority.  (In a turn towards the leaking side the remaining half can still hold the bank.)",
        (f"- Set A (work-order guards): nothing trips until the bank guard at 45 deg, {min(r['detect_time_s'] for r in ra):.0f}-"
         f"{max(r['detect_time_s'] for r in ra):.0f} s after the leak started; by then the aircraft is in a descending spiral with both pistons "
         f"on their stops: altitude loss up to {worst_a['altitude_loss_m']:.1f} m ({worst_a['case']})." if ra else
         "- Set A: no guard trips within the run."),
        (f"- Set B, roll loop (roll piston on its stop and bank error > {gd['roll_saturation_bank_err_deg']:.0f} deg for "
         f"{gd['roll_saturation_time_s']:.1f} s): a guard trips {min(r['detect_time_s'] for r in rb):.0f}-{max(r['detect_time_s'] for r in rb):.0f} s "
         f"after the leak started at a bank of {min(r['bank_at_guard_deg'] for r in rb):.0f}-{max(r['bank_at_guard_deg'] for r in rb):.0f} deg "
         f"(guards seen: {', '.join(sorted({r['guard'] for r in rb}))}); altitude loss at most {max(r['altitude_loss_m'] for r in rb):.1f} m."
         if rb else "- Set B: no guard tripped in the roll-loop cases."),
        f"- Pitch loop, 5 mL/s, set A: the end stops bound the trim change (D-04); airspeed stays within "
        f"{min(r['airspeed_min_mps'] for r in pa):.1f}-{max(r['airspeed_max_mps'] for r in pa):.1f} m/s, altitude loss at most "
        f"{max(r['altitude_loss_m'] for r in pa):.1f} m; guards seen: {', '.join(sorted({r['guard'] for r in pa}))}.",
        (f"- Pitch loop, set B (pitch piston on its end stop and airspeed error > {gd['pitch_saturation_speed_err_mps']:g} m/s for "
         f"{gd['pitch_saturation_time_s']:.1f} s): trips in {len(pb_trip)} of {len(pb)} cases, {min(r['detect_time_s'] for r in pb_trip):.0f}-"
         f"{max(r['detect_time_s'] for r in pb_trip):.0f} s after the leak started; altitude loss at most {max(r['altitude_loss_m'] for r in pb):.1f} m.  "
         "In the other cases the airspeed stays within the guard's error band and the flight continues in LIQUID_FULL."
         if pb_trip else f"- Pitch loop, set B: the pitch-saturation guard does not trip; altitude loss at most {max(r['altitude_loss_m'] for r in pb):.1f} m."),
        f"- After the guard the pistons re-centre; the remaining liquid then sits on one side and the elevons carry it with at most "
        f"{max(r['elevon_roll_share_end_pct'] for r in res):.0f} % of their roll throw (D-09).", "",
        report.md_table(tab, digits=3), "",
        "Files: `cell_leak.csv`, `roll_leak.png`, `pitch_leak.png`.", ""]
    write_md(out, "s09.md", md)
    report.update_summary(NAME, cfg, (
        f"leak 5 mL/s: roll authority gone after {min(stop5):.0f}-{max(stop5):.0f} s; "
        f"work-order guards only: altitude loss up to {worst_a['altitude_loss_m']:.1f} m (R-06 {pf(sa['R-06'])}); with the "
        f"saturation guards (dwell {gd['roll_saturation_time_s']:g} / {gd['pitch_saturation_time_s']:g} s): up to {worst_b['altitude_loss_m']:.1f} m "
        f"-> R-06 (leak) {pf(passed)}."))
    return {"passed": passed, "requirements": {"R-06": passed}, "rows": tab, "summary": {"A": sa, "B": sb}, "dir": str(out)}
