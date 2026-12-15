"""S19 — which pitch end-stop setting the 25 deg turn in turbulence needs.

The pitch end stops start at a reduced setting (``pitch_loop.end_stop.fraction``,
S17) and are widened in stages as the neutral point becomes known.  The reduced
travel keeps the static margin inside the R-05 window, but it also takes away
pitch-loop authority: in a 25 deg turn the pitch piston has to hold the extra
load factor, and in turbulence it has to hold the airspeed as well.

This scenario flies the R-02 / R-03 turn of S3 (same gust series, both
directions, nominal airframe) once per setting in
``pitch_loop.end_stop.turn_study_fractions``.  For each setting the trim-check
tolerance is recomputed (it depends on the travel).  Result: the smallest
setting at which every run meets R-02 and R-03.  Below it LIQUID_FULL is to be
used for straight flight and gentle turns only; the 25 deg turn in LIQUID_FULL
waits until the neutral-point measurement allows that setting.

Part B repeats the turn over the uncertain as-built airframes of S12
(``monte_carlo``, as-built CG and neutral-point tolerances, random speed inside
the liquid band, random turn direction) at the settings of
``pitch_loop.end_stop.turn_mc_fractions``, and counts the static R-05 check on
the same airframes.  It shows what is traded when the initial setting is chosen
by the worst corner of the tolerances (YAML value) or by the Monte Carlo of S17.

The setting is applied to the configuration it is run with; the other values
(gains, guards) stay as they are, so the run with the baseline configuration
shows what the first flights can do and the last row of part A reproduces S3 of
the variant ``np_measured``.
"""
from __future__ import annotations

import copy

from .. import sizing
from ..aero import aero_model
from ..mass_model import MassModel
from . import s03_turn as s3
from . import s12_monte_carlo as s12
from .common import *  # noqa: F401,F403

NAME = "s19_turn_vs_stops"
ASSERTS: list[str] = []


def with_stop(cfg: dict, fraction: float, aero=None, mm=None) -> dict:
    """Copy of the configuration with the pitch end stops at ``fraction`` and the trim-check tolerance that goes with it."""
    c = copy.deepcopy(cfg)
    c["pitch_loop"]["end_stop"]["fraction"] = float(fraction)
    aero = aero or aero_model(c)
    mm = mm or MassModel(c)
    c["control"]["trim_check"]["tolerance_deg"] = float(sizing.trim_check_tolerance(c, aero, mm)["tolerance_deg"])
    return c


def study(cfg: dict, fractions=None, n_gust: int = s3.N_GUST) -> list[dict]:
    es = cfg["pitch_loop"]["end_stop"]
    fractions = [float(f) for f in (fractions if fractions is not None else es["turn_study_fractions"])]
    aero, mm = aero_model(cfg), MassModel(cfg)
    rows = []
    for f in fractions:
        c = with_stop(cfg, f, aero, mm)
        assert abs(sizing.pitch_stop(c) - f) < 1e-12
        sim, log, target, sig = s3.fly(c, n_gust=n_gust)
        m = s3.evaluate(c, log, target)
        turb = sig > 0
        rows.append({
            "end_stop_fraction": f, "turbulent_runs": int(turb.sum()),
            "R-02_pass_pct": 100.0 * float(m["R-02"][turb].mean()), "R-03_pass_pct": 100.0 * float(m["R-03"][turb].mean()),
            "still_air_pass": bool(m["R-02"][~turb].all() and m["R-03"][~turb].all()),
            "guard_trips": int(m["tripped"].sum()),
            "airspeed_err_max_mps": float(m["v_err_max"][turb].max()), "altitude_err_max_m": float(m["h_err_max"][turb].max()),
            "bank_err_after_3s_max_deg": float(m["bank_err_settled"][turb].max()),
            "pitch_piston_peak": float(m["xp_max"][turb].max()),
            "pitch_piston_still_air_right": float(np.abs(log["xp"][0, -100:]).mean()),
            "pitch_piston_still_air_left": float(np.abs(log["xp"][1, -100:]).mean()),
            "trim_check_tolerance_deg": float(c["control"]["trim_check"]["tolerance_deg"]),
        })
    return rows


def monte_carlo(cfg: dict, fractions=None, n: int | None = None) -> list[dict]:
    """Part B: the R-02 / R-03 turn and the static R-05 check over the uncertain as-built airframes, per setting."""
    es, mcfg = cfg["pitch_loop"]["end_stop"], cfg["monte_carlo"]
    fractions = [float(f) for f in (fractions if fractions is not None else es.get("turn_mc_fractions", []))]
    n = int(mcfg["n_runs"]) if n is None else int(n)
    seed = int(mcfg["seed"])
    base = copy.deepcopy(cfg)
    base["pitch_loop"]["end_stop"]["state"] = "as_built"          # as-built CG / neutral-point tolerances (sim/montecarlo.py)
    aero, mm = aero_model(base), MassModel(base)
    rows = []
    for f in fractions:
        c = with_stop(base, f, aero, mm)
        smp, pt = s12.airframes(c, n, seed=seed)
        res, _ = s12.batch_turn(c, smp, pt, np.random.default_rng(seed + 11), seed + 1)
        ent = res["entered"]
        k = int(ent.sum())
        r05 = s12.static_r05(c, pt, n, stop=f)
        sat = int((res["tripped"] & (res["reason"] == 11) & ent).sum())
        rows.append({
            "end_stop_fraction": f, "airframes": n, "entered_LIQUID_FULL": k, "refused_by_trim_check": int(n - k),
            "R-02_pass_pct_of_entered": 100.0 * float(res["R-02"][ent].mean()) if k else float("nan"),
            "R-03_pass_pct_of_entered": 100.0 * float(res["R-03"][ent].mean()) if k else float("nan"),
            "R-02_and_R-03_pass_pct_of_all": 100.0 * float((res["R-02"] & res["R-03"] & ent).mean()),
            "guard_trips": int((res["tripped"] & ent).sum()), "pitch_saturation_trips": sat,
            "airspeed_err_p95_mps": float(np.percentile(res["v_err_max"][ent], 95)) if k else float("nan"),
            "R-05_static_pass_pct": 100.0 * float(np.asarray(r05["R-05"]).mean()),
            "trim_check_tolerance_deg": float(c["control"]["trim_check"]["tolerance_deg"]),
        })
    return rows


def smallest_passing(rows: list[dict]):
    """Smallest setting from which every larger setting passes as well (None if the largest one fails)."""
    best = None
    for r in sorted(rows, key=lambda r: -r["end_stop_fraction"]):
        ok = r["R-02_pass_pct"] >= 100.0 - 1e-9 and r["R-03_pass_pct"] >= 100.0 - 1e-9 and r["still_air_pass"] and r["guard_trips"] == 0
        if not ok:
            break
        best = r["end_stop_fraction"]
    return best


def run(cfg: dict) -> dict:
    out = report.scenario_dir(NAME, cfg)
    es = cfg["pitch_loop"]["end_stop"]
    f0, f1 = float(es["fraction"]), float(es["fraction_after_np"])
    r2, r3 = cfg["requirements"]["R-02"], cfg["requirements"]["R-03"]
    rows = study(cfg)
    report.write_csv(out / "turn_vs_stops.csv", rows)
    mc_rows = monte_carlo(cfg)
    if mc_rows:
        report.write_csv(out / "turn_vs_stops_monte_carlo.csv", mc_rows)
    need = smallest_passing(rows)
    by = {round(r["end_stop_fraction"], 6): r for r in rows}
    first, last = by.get(round(f0, 6)), by.get(round(f1, 6))
    checks = {
        "study_includes_the_initial_and_the_widened_setting": first is not None and last is not None,
        "turn_meets_R02_R03_at_the_widened_setting": bool(last and last["R-02_pass_pct"] >= 100.0 - 1e-9 and last["R-03_pass_pct"] >= 100.0 - 1e-9
                                                          and last["guard_trips"] == 0),
        "a_passing_setting_exists": need is not None,
    }
    initial_ok = bool(need is not None and need <= f0 + 1e-9)

    x = [100 * r["end_stop_fraction"] for r in rows]
    fig, axs = plt.subplots(1, 3, figsize=(14, 4.2))
    axs[0].plot(x, [r["R-02_pass_pct"] for r in rows], "o-", color=C["liquid"], label="R-02")
    axs[0].plot(x, [r["R-03_pass_pct"] for r in rows], "s--", color=C["orange"], label="R-03")
    axs[0].set_ylabel("turbulent runs passing [%]")
    axs[0].set_ylim(0, 105)
    axs[0].legend(fontsize=8)
    axs[1].plot(x, [r["airspeed_err_max_mps"] for r in rows], "o-", color=C["liquid"])
    axs[1].axhline(float(r3["airspeed_tol"]), color=C["elevon"], ls="--", lw=1)
    axs[1].set_ylabel("largest filtered-airspeed error [m/s] (dashed: R-03 limit)")
    axs[2].plot(x, [r["pitch_piston_peak"] for r in rows], "o-", color=C["liquid"], label="peak in turbulence")
    axs[2].plot(x, [max(r["pitch_piston_still_air_right"], r["pitch_piston_still_air_left"]) for r in rows], "s--", color=C["grey"],
                label="steady turn, still air")
    axs[2].plot(x, [r["end_stop_fraction"] for r in rows], ":", color=C["elevon"], label="end stop")
    axs[2].set_ylabel("pitch piston position [share of the stroke]")
    axs[2].legend(fontsize=8)
    for ax in axs:
        ax.axvline(100 * f0, color=C["light"], lw=0.8)
        ax.set_xlabel("pitch end-stop setting [% of the stroke each way]")
        ax.grid(alpha=0.3)
    fig.suptitle(f"S19 25 deg turn in turbulence against the pitch end-stop setting ({cfg['meta']['variant']})", fontsize=11)
    fig.tight_layout()
    fig.savefig(out / "turn_vs_stops.png", dpi=130)
    plt.close(fig)

    need_txt = "none of the settings studied" if need is None else f"{100 * need:.0f} % of the stroke"
    md = header("S19 25 deg turn in turbulence against the pitch end-stop setting", cfg) + [
        f"The R-02 / R-03 turn of S3 ({rows[0]['turbulent_runs']} turbulent runs + 2 in still air, sigma_w = {cfg['flight']['turbulence_sigma_w']} m/s, "
        f"bank {r2['bank_deg']:.0f} deg, LIQUID_FULL at v_ref = {float(cfg['flight']['v_ref']):.1f} m/s, nominal airframe) flown once per end-stop "
        f"setting.  Initial setting {100 * f0:.0f} %, setting after the neutral-point measurement {100 * f1:.0f} %.", "",
        report.md_table(rows, digits=3), "",
        "## Result", "",
        f"- Smallest setting at which every run meets R-02 and R-03 without a guard trip: **{need_txt}**.",
        f"- With the initial setting ({100 * f0:.0f} %): " + (
            "the turn meets both requirements." if initial_ok else
            f"**the 25 deg turn in turbulence does not meet R-02 / R-03** ({first['R-02_pass_pct']:.1f} % / {first['R-03_pass_pct']:.1f} % of the "
            f"turbulent runs, {first['guard_trips']} guard trips).  The steady turn alone needs the pitch piston at "
            f"{last['pitch_piston_still_air_right']:.2f} (right turn) / {last['pitch_piston_still_air_left']:.2f} (left turn) of the stroke "
            f"(still air, widened stops; the two differ by the gyroscopic pitching moment of the propeller, whose sign follows the turn "
            f"direction and `propulsion.prop.rotation_sign`), so little or nothing is left for airspeed control.  Until the stops have been widened to {need_txt}, LIQUID_FULL is for straight "
            "flight and gentle turns; the 25 deg turn is flown in LIQUID_ROLL (pitch on the elevons)." if first and last else "not in the study."),
        "- Checks: " + ", ".join(f"`{k}` {pf(v)}" for k, v in checks.items()) + ".", ""]
    if mc_rows:
        md += ["## B. The same turn over the uncertain as-built airframes", "",
               f"{mc_rows[0]['airframes']} airframes drawn as in S12 (as-built CG and neutral-point tolerances, airspeed anywhere in the liquid band, "
               "turn direction at random, turbulence level scattered).  `refused_by_trim_check`: LIQUID_FULL was not entered.  "
               "`R-05_static_pass_pct`: static margin inside the window at every corner for the same airframes (mass model, no flight).", "",
               report.md_table(mc_rows, digits=3), "",
               "The worst corner of the tolerances (all at their limits together) is not among the sampled airframes; the worst-corner "
               "setting is the YAML value (`pitch_loop.end_stop.fraction`, S17).", ""]
    md += ["Files: `turn_vs_stops.csv`, `turn_vs_stops_monte_carlo.csv`, `turn_vs_stops.png`.", ""]
    write_md(out, "s19.md", md)
    report.update_summary(NAME, cfg, (
        f"25 deg turn in turbulence against the pitch end-stop setting: R-02/R-03 met from {need_txt}; at the initial setting "
        f"({100 * f0:.0f} %) " + (f"{first['R-02_pass_pct']:.1f} % / {first['R-03_pass_pct']:.1f} % of the runs pass, {first['guard_trips']} guard trips."
                                   if first else "not studied.")))
    return {"passed": all(checks.values()), "requirements": {}, "checks": checks, "rows": rows, "monte_carlo": mc_rows, "smallest_passing_fraction": need,
            "initial_fraction": f0, "widened_fraction": f1, "initial_setting_meets_turn": initial_ok, "dir": str(out)}
