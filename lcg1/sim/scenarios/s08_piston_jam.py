"""S8 — piston jam; part of R-06 (and R-07 for the cases caught by the bank guard).

Failures of the roll and pitch units, with and without the position pot on the
carriage:

  hard-over   the servo runs to an end stop and stays there (worst case);
  stuck       the carriage stops where it is.

With the pot the piston-follow check trips the guard within a few tenths of a
second.  Without it the script only notices when an attitude or airspeed limit
is reached.  After the guard the elevons hold the aircraft against the
off-centre liquid (D-09 gives them at least three times the authority).
"""
from __future__ import annotations

from .. import failures as F
from .common import *  # noqa: F401,F403

NAME = "s08_piston_jam"
ASSERTS = ["R-06"]
NOPOT = {"control": {"guard": {"piston_feedback_fitted": False}}}


def cases():
    base = [("roll hard-over right, straight", F.roll_hardover(1.0), 0.0, F.T_FAIL),
            ("roll hard-over left, straight", F.roll_hardover(-1.0), 0.0, F.T_FAIL),
            ("roll hard-over into a 25 deg turn", F.roll_hardover(1.0), 25.0, F.T_FAIL),
            ("roll hard-over out of a 25 deg turn", F.roll_hardover(-1.0), 25.0, F.T_FAIL),
            ("roll stuck during roll-in (piston near the stop)", F.roll_stuck, 25.0, F.T_BANK + 0.7),
            ("pitch hard-over forward, straight", F.pitch_hardover(1.0), 0.0, F.T_FAIL),
            ("pitch hard-over aft, straight", F.pitch_hardover(-1.0), 0.0, F.T_FAIL),
            ("pitch hard-over forward in a 25 deg turn", F.pitch_hardover(1.0), 25.0, F.T_FAIL),
            ("pitch hard-over aft in a 25 deg turn", F.pitch_hardover(-1.0), 25.0, F.T_FAIL),
            ("pitch stuck in the turn, then roll out", F.pitch_stuck, 25.0, F.T_FAIL)]
    out = []
    for pot in (True, False):
        for name, fn, phi, tf in base:
            c = {"name": f"{name} [{'pot' if pot else 'no pot'}]", "inject": fn, "phi_deg": phi, "t_fail": tf}
            if not pot:
                c["overrides"] = NOPOT
            out.append(c)
    return out


def run(cfg: dict) -> dict:
    out = report.scenario_dir(NAME, cfg)
    cs = cases()
    res = F.fly(cfg, cs, duration=44.0)
    # the "stuck in the turn, then roll out" cases: command wings level 6 s after the failure is part of the case
    tab = F.table(res)
    report.write_csv(out / "piston_jam.csv", tab)
    sm = F.summarise(res)
    F.plot_cases(out / "roll_hardover.png", res, ["roll hard-over right, straight [pot]", "roll hard-over right, straight [no pot]",
                                                  "roll hard-over into a 25 deg turn [no pot]", "roll hard-over out of a 25 deg turn [no pot]"],
                 f"S8 roll piston hard-over ({cfg['meta']['variant']})")
    F.plot_cases(out / "pitch_hardover.png", res, ["pitch hard-over forward, straight [no pot]", "pitch hard-over aft, straight [no pot]",
                                                   "pitch hard-over aft in a 25 deg turn [no pot]", "pitch hard-over aft, straight [pot]"],
                 f"S8 pitch piston hard-over ({cfg['meta']['variant']})")
    pot = [r for r in res if "[pot]" in r["case"]]
    nopot = [r for r in res if "[no pot]" in r["case"]]
    r6 = cfg["requirements"]["R-06"]
    det = [r["detect_time_s"] for r in pot if r["guard_tripped"]]
    worst_np = max(nopot, key=lambda r: r["altitude_loss_m"])
    md = header("S8 piston jam (R-06)", cfg) + [
        f"LIQUID_FULL at v_ref, still air.  Pass criteria (EST): controlled flight within {r6['recover_time_s']:.0f} s, altitude loss <= "
        f"{r6['altitude_loss_max_m']:.0f} m, no stall.", "",
        f"**R-06 for the jam cases: {pf(sm['R-06'])}** ({sm['n_cases'] - sm['n_fail_R06']} of {sm['n_cases']} cases).", "",
        f"- With the position pot the piston-follow check trips after {min(det):.2f}-{max(det):.2f} s; largest bank {max(r['bank_max_deg'] for r in pot):.1f} deg, "
        f"largest altitude loss {max(r['altitude_loss_m'] for r in pot):.1f} m.",
        f"- Without the pot a roll hard-over is only caught by the bank guard: bank up to {max(r['bank_max_deg'] for r in nopot):.1f} deg, altitude "
        f"loss up to {worst_np['altitude_loss_m']:.1f} m ({worst_np['case']}), recovery within {max(r['recover_time_s'] for r in nopot):.1f} s.",
        "- A pitch hard-over without the pot does not trip any guard: the end stops limit the trim change (D-04), and the aircraft settles "
        f"at {min(r['airspeed_min_mps'] for r in nopot if 'pitch hard-over aft' in r['case']):.1f} m/s (aft) or "
        f"{max(r['airspeed_max_mps'] for r in nopot if 'pitch hard-over forward' in r['case']):.1f} m/s (forward) with the throttle holding altitude.",
        f"- After the guard the elevons hold the jammed liquid with at most {max(r['elevon_roll_share_end_pct'] for r in res):.0f} % of their roll throw.", "",
        report.md_table(tab, digits=3), "",
        "`piston_recentre_time_s` = inf means the jammed piston cannot re-centre (expected).", "",
        "Files: `piston_jam.csv`, `roll_hardover.png`, `pitch_hardover.png`.", ""]
    write_md(out, "s08.md", md)
    report.update_summary(NAME, cfg, (
        f"{sm['n_cases']} jam cases: with pot detected in <= {max(det):.2f} s (bank <= {max(r['bank_max_deg'] for r in pot):.0f} deg); without pot "
        f"bank up to {max(r['bank_max_deg'] for r in nopot):.0f} deg, altitude loss up to {worst_np['altitude_loss_m']:.1f} m, recovery <= "
        f"{max(r['recover_time_s'] for r in nopot):.1f} s -> R-06 (jam) {pf(sm['R-06'])}."))
    return {"passed": bool(sm["R-06"]), "requirements": {"R-06": bool(sm["R-06"])}, "rows": tab, "summary": sm, "dir": str(out)}
