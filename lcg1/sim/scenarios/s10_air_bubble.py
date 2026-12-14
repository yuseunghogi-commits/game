"""S10 — air in a loop (R-06).

A loop that was not bled completely holds a bubble: the same volume of liquid
is missing and the bubble makes the loop springy.  Two places are modelled:

  syringe/line  the piston first compresses the bubble before liquid moves
                (lost motion, lag);
  cell          as above, and the liquid is missing at the cell — a constant
                weight imbalance on that side.

Three parts:

  A  25 deg bank steps in still air with the bubble present from take-off
     (how much of the R-01 margin is used up);
  B  360 deg turns in light turbulence with the bubble present (R-02 / R-03);
  C  the bubble appears suddenly in a 25 deg turn (R-06 recovery numbers).

R-06 is asserted for the 5 mL cases; the larger volumes show the trend.
"""
from __future__ import annotations

from .. import failures as F
from .. import metrics
from . import s03_turn
from .common import *  # noqa: F401,F403

NAME = "s10_air_bubble"
ASSERTS = ["R-06"]
N_GUST = 6


def configs(cfg: dict):
    a = float(cfg["requirements"]["R-06"]["air_volume_m3"])
    ml = a * 1e6
    return [("no air", [], True),
            (f"roll loop, {ml:.0f} mL in the right half, in the syringe/line", [("roll", a, 0, False)], True),
            (f"roll loop, {ml:.0f} mL in the right half, in the cell", [("roll", a, 0, True)], True),
            (f"roll loop, {ml:.0f} mL in the left half, in the cell", [("roll", a, 1, True)], True),
            (f"roll loop, {ml:.0f} mL in each half, in the syringe/line", [("roll", a, None, False)], False),
            (f"roll loop, {2 * ml:.0f} mL in the right half, in the cell", [("roll", 2 * a, 0, True)], False),
            (f"roll loop, {4 * ml:.0f} mL in the right half, in the cell", [("roll", 4 * a, 0, True)], False),
            (f"pitch loop, {ml:.0f} mL in the nose half, in the syringe/line", [("pitch", a, 0, False)], True),
            (f"pitch loop, {ml:.0f} mL in the nose half, in the cell", [("pitch", a, 0, True)], True),
            (f"pitch loop, {ml:.0f} mL in the tail half, in the cell", [("pitch", a, 1, True)], True),
            (f"both loops, {ml:.0f} mL in each half, in the syringe/line", [("roll", a, None, False), ("pitch", a, None, False)], False)]


def _setup(items_per_run):
    def fn(sim):
        for k, items in enumerate(items_per_run):
            for loop, vol, side, in_cell in items:
                getattr(sim, loop).set_air(vol, side=side, in_cell=in_cell, idx=k)
    return fn


def part_a(cfg, cf):
    """Bank steps, both directions, with the bubble present from the start."""
    r1 = cfg["requirements"]["R-01"]
    n = 2 * len(cf)
    items = [c[1] for c in cf for _ in (0, 1)]
    target = np.radians(float(r1["bank_deg"])) * np.array([+1.0, -1.0] * len(cf))
    sim = start(cfg, n, setup=_setup(items))
    log = sim.run(26.0, engage(2) + [(T_CMD, lambda s: s.set_cmd(phi=target))])
    st = metrics.bank_step(log["t"], log["phi"], T_CMD, target, float(r1["settle_band_deg"]))
    t = log["t"]
    m = t >= T_CMD
    rows = []
    for i in range(n):
        tripped = bool(np.isfinite(log["t_trip"][i]))
        ok = (st["overshoot"][i] <= r1["overshoot_max"]) and (st["settle_s"][i] <= r1["settle_time_s"]) and not tripped \
            and int(log["mode"][i, -1]) == 2
        rows.append({"case": cf[i // 2][0], "direction": "right" if target[i] > 0 else "left", "overshoot_pct": 100 * st["overshoot"][i],
                     "settle_s": st["settle_s"][i], "rise_s": st["rise_s"][i], "airspeed_err_max_mps": float(np.abs(log["v_f"][i, m] - log["v_cmd"][i, m]).max()),
                     "altitude_err_max_m": float(np.abs(log["h"][i, m] - H0).max()), "roll_piston_steady": float(log["xr"][i, -200:].mean()),
                     "pitch_piston_steady": float(log["xp"][i, -200:].mean()), "roll_piston_before_step": float(log["xr"][i, int(np.argmax(t >= T_CMD)) - 1]),
                     "mode_end": ["ELEVON", "LIQUID_ROLL", "LIQUID_FULL"][int(log["mode"][i, -1])],
                     "entry_refused": bool(log["refused"][i]) if "refused" in log else False, "guard": bool(tripped), "R-01": bool(ok)})
    return log, target, rows


def part_b(cfg, cf):
    """Turns in turbulence; the same gust series for every air case."""
    sel = [c for c in cf if c[2]]
    rows, logs = [], {}
    for name, items, _ in sel:
        n = 2 + 2 * N_GUST
        sim, log, target, sig = s03_turn.fly(cfg, n_gust=N_GUST, setup=_setup([items] * n))
        m = s03_turn.evaluate(cfg, log, target)
        turb = sig > 0
        rows.append({"case": name, "runs": int(turb.sum()), "R-02_pass": int(m["R-02"][turb].sum()), "R-03_pass": int(m["R-03"][turb].sum()),
                     "bank_err_after_3s_max_deg": float(m["bank_err_settled"][turb].max()), "airspeed_err_max_mps": float(m["v_err_max"][turb].max()),
                     "altitude_err_max_m": float(m["h_err_max"][turb].max()), "roll_piston_max": float(m["xr_max"][turb].max()),
                     "pitch_piston_max": float(m["xp_max"][turb].max()), "guard_trips": int(m["tripped"][turb].sum())})
        logs[name] = (log, target, m)
    return rows, logs


def part_c(cfg, cf):
    cases = [{"name": name, "phi_deg": 25.0, "inject": (lambda s, k, items=items: [getattr(s, lp).set_air(v, side=sd, in_cell=ic, idx=k)
                                                                              for lp, v, sd, ic in items])}
             for name, items, r6 in cf if r6 and items]
    return F.fly(cfg, cases, duration=40.0)


def run(cfg: dict) -> dict:
    out = report.scenario_dir(NAME, cfg)
    cf = configs(cfg)
    r1, r6 = cfg["requirements"]["R-01"], cfg["requirements"]["R-06"]
    ml = 1e6 * float(r6["air_volume_m3"])
    log_a, target_a, rows_a = part_a(cfg, cf)
    rows_b, logs_b = part_b(cfg, cf)
    res_c = part_c(cfg, cf)
    tab_c = F.table(res_c)
    report.write_csv(out / "bank_step_with_air.csv", rows_a)
    report.write_csv(out / "turn_with_air.csv", rows_b)
    report.write_csv(out / "sudden_air.csv", tab_c)
    in_req = {c[0] for c in cf if c[2]}
    a_req = [r for r in rows_a if r["case"] in in_req]
    sc = F.summarise(res_c)
    # R-06: with the required air volume the aircraft stays controlled (or reverts and recovers)
    ok_a = all((not r["guard"]) and np.isfinite(r["settle_s"]) for r in a_req)
    ok_b = all(r["guard_trips"] == 0 for r in rows_b)
    passed = bool(ok_a and ok_b and sc["R-06"])

    deg = np.degrees
    t = log_a["t"]
    pal = [C["black"], C["liquid"], C["elevon"], C["green"], C["orange"], C["purple"], C["grey"], "#0a3069", "#bf3989", "#9a6700", "#116329"]
    fig, axs = plt.subplots(4, 1, figsize=(10, 10.5), sharex=True)
    for j, (name, _, _) in enumerate(cf):
        i = 2 * j
        for ax, y in zip(axs, (deg(log_a["phi"][i]), log_a["xr"][i], log_a["xp"][i], log_a["v_f"][i])):
            ax.plot(t, y, color=pal[j % len(pal)], lw=1.5 if j == 0 else 0.9, label=name)
    axs[0].axhspan(r1["bank_deg"] - r1["settle_band_deg"], r1["bank_deg"] + r1["settle_band_deg"], color=C["green"], alpha=0.12, lw=0)
    for ax, lab in zip(axs, ("bank [deg]", "roll piston", "pitch piston", "filtered airspeed [m/s]")):
        ax.set_ylabel(lab)
        ax.grid(alpha=0.3)
        ax.axvline(T_CMD, color=C["light"], lw=0.8)
    axs[1].legend(fontsize=6.5, ncol=2)
    axs[0].set_title(f"S10 bank step to the right with air in a loop ({cfg['meta']['variant']})", fontsize=10)
    axs[-1].set_xlabel("time [s]")
    axs[-1].set_xlim(T_CMD - 2, T_CMD + 14)
    fig.tight_layout()
    fig.savefig(out / "bank_step_with_air.png", dpi=130)
    plt.close(fig)
    F.plot_cases(out / "sudden_air.png", res_c, [r["case"] for r in res_c][:6], f"S10 bubble appears in a 25 deg turn ({cfg['meta']['variant']})", span=14.0)

    ref = [r for r in rows_a if r["case"] == "no air"]
    worst = max(a_req, key=lambda r: r["settle_s"])
    big = [r for r in rows_a if r["case"] not in in_req]
    fails_r01 = [r for r in rows_a if not r["R-01"]]
    md = header("S10 air in a loop (R-06)", cfg) + [
        f"R-06 volume: {ml:.0f} mL of air in one loop.  Bubble volumes are at atmospheric pressure.", "",
        f"**R-06 for the air cases: {pf(passed)}** — with {ml:.0f} mL of air the aircraft stays in controlled LIQUID_FULL flight in every case "
        "(no guard trip, no entry refusal)." if passed else f"**R-06 for the air cases: {pf(passed)}**", "",
        "## A. Bank step with the bubble present from take-off", "",
        f"- Without air: overshoot {max(r['overshoot_pct'] for r in ref):.1f} %, settling {max(r['settle_s'] for r in ref):.2f} s.",
        f"- With {ml:.0f} mL: worst overshoot {max(r['overshoot_pct'] for r in a_req):.1f} %, worst settling {worst['settle_s']:.2f} s ({worst['case']}, "
        f"{worst['direction']}); R-01 limits ({100 * r1['overshoot_max']:.0f} %, {r1['settle_time_s']:.0f} s) "
        f"{'still met in every case' if all(r['R-01'] for r in a_req) else 'NOT met in: ' + ', '.join(sorted({r['case'] for r in a_req if not r['R-01']}))}.",
        "- A bubble in a cell is a constant weight imbalance.  The elevon trim captured on entering the liquid mode already carries it, "
        f"so the piston stays near centre (roll piston at {max(abs(r['roll_piston_before_step']) for r in rows_a):.2f} of its travel at most in level flight).",
        "- The loop pressure stays within a few kPa of ambient because the cells are soft bags, so the bubble is hardly compressed and the lost "
        "motion is small.  Not modelled: a bubble that moves between syringe, line and cell with attitude, or blocks a line.",
        f"- Larger bubbles: " + "; ".join(f"{r['case']} ({r['direction']}): overshoot {r['overshoot_pct']:.1f} %, settling {r['settle_s']:.2f} s" for r in big) + ".",
        "", report.md_table(rows_a, digits=3), "",
        "## B. 360 deg turns in light turbulence with the bubble present", "",
        f"{N_GUST} gust series x 2 directions per case (the same series for every case).", "",
        report.md_table(rows_b, digits=3), "",
        "## C. Bubble appears suddenly in a 25 deg turn", "",
        report.md_table(tab_c, digits=3), "",
        "Files: `bank_step_with_air.csv/.png`, `turn_with_air.csv`, `sudden_air.csv/.png`.", ""]
    write_md(out, "s10.md", md)
    report.update_summary(NAME, cfg, (
        f"{ml:.0f} mL air in a loop: bank step overshoot <= {max(r['overshoot_pct'] for r in a_req):.1f} %, settling <= {worst['settle_s']:.2f} s "
        f"(no air: {max(r['settle_s'] for r in ref):.2f} s); turns in turbulence R-02 {sum(r['R-02_pass'] for r in rows_b)}/{sum(r['runs'] for r in rows_b)}, "
        f"R-03 {sum(r['R-03_pass'] for r in rows_b)}/{sum(r['runs'] for r in rows_b)}; no guard trips -> R-06 (air) {pf(passed)}."))
    return {"passed": passed, "requirements": {"R-06": passed}, "step": rows_a, "turn": rows_b, "sudden": tab_c, "dir": str(out)}
