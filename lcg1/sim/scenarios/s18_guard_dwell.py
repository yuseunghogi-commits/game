"""S18 — dwell time of the saturation guards (Gate-2 decisions E and 9).

The two saturation guards trip when a piston is commanded to its stop while
the error it is working on stays large:

  roll    roll piston at its limit and |bank error| > roll_saturation_bank_err_deg
  pitch   pitch piston at its end stop and |airspeed error| >
          pitch_saturation_speed_err_mps (LIQUID_FULL only)

Each condition must hold without interruption for a dwell time before the guard
trips.  A short dwell catches a leaking cell early; a long dwell avoids trips
in turbulence when nothing is wrong.  This scenario quantifies both:

  A  nuisance trips.  Healthy aircraft, saturation guards switched off, flown
     straight and through the R-02 turn (both directions) at several turbulence
     levels.  The longest uninterrupted time each condition held is recorded,
     so the trip rate of ANY dwell time follows from one set of runs.
  B  the same runs with the dwell times of the YAML switched on (check of A and
     the trip rate of all guards together).
  C  leak of one cell at the R-06 rate, flown once per candidate dwell time:
     detection time and altitude lost.

Selection rule (lead engineer): the shortest candidate dwell whose nuisance-trip
rate is at most ``dwell_study.nuisance_rate_max`` at twice the R-02 turbulence
level, provided the leak cases still meet R-06 with it.  The turbulence limit
for liquid mode is the highest level at which the trip rate of all guards
together stays below the same limit; it goes into ``operating_limits`` of the
YAML.  The YAML values are compared with the result (``yaml_matches``).
"""
from __future__ import annotations

from .. import control as ctl
from .. import failures as F
from .. import metrics
from .common import *  # noqa: F401,F403

NAME = "s18_guard_dwell"
ASSERTS: list[str] = []
T_TURN = 46.0
T_LEAK = 150.0
MANOEUVRES = ("straight", "right turn", "left turn")


def _study(cfg):
    return cfg["control"]["guard"]["dwell_study"]


def nuisance_batch(cfg, guards_on: bool):
    """All (turbulence level x gust series x manoeuvre) runs in one batch."""
    st = _study(cfg)
    sig0 = float(cfg["flight"]["turbulence_sigma_w"])
    sigmas = [float(s) for s in st["sigma_w_mps"]]
    n_seed = int(st["n_seeds"])
    combos = [(s, seed, man) for s in sigmas for seed in range(n_seed) for man in range(3)]
    n = len(combos)
    sig = np.array([c[0] for c in combos])
    man = np.array([c[2] for c in combos])
    bank = np.radians(float(cfg["requirements"]["R-02"]["bank_deg"]))
    target = np.where(man == 1, bank, np.where(man == 2, -bank, 0.0))
    gust_idx = np.array([sigmas.index(c[0]) * n_seed + c[1] for c in combos])
    gains = None if guards_on else {"guard.roll_saturation_time_s": np.zeros(n), "guard.pitch_saturation_time_s": np.zeros(n)}
    sim = start(cfg, n, turbulence_on=True, seed=1818, gust_index=gust_idx, sigma_scale=sig / sig0, gains=gains)
    log = sim.run(T_TURN, engage(2) + [(T_CMD, lambda s: s.set_cmd(phi=target))])
    r2, r3 = cfg["requirements"]["R-02"], cfg["requirements"]["R-03"]
    m = metrics.turn_metrics(log, T_CMD, target, float(cfg["flight"]["v_ref"]), H0, float(r2["tolerance_deg"]), float(r2["heading_change_deg"]))
    i_cmd = int(np.argmax(log["t"] >= T_CMD))
    entered = log["mode"][:, i_cmd - 1] == 2
    ok = m["captured"] & m["completed"] & ~m["tripped"] & m["liquid_all"] & entered
    return {"sigma": sig, "manoeuvre": man, "entered": entered, "reason": log["reason_final"].copy(), "tripped": np.isfinite(log["t_trip"]),
            "roll_longest": sim.ctl.sat_roll_longest.copy(), "pitch_longest": sim.ctl.sat_pitch_longest.copy(),
            "R-02": ok & (m["bank_err_max"] <= r2["tolerance_deg"] + 1e-6),
            "R-03": ok & (m["v_err_max"] <= r3["airspeed_tol"]) & (m["h_err_max"] <= r3["altitude_tol_m"]),
            "sigmas": sigmas, "n_seed": n_seed}


def leak_batch(cfg):
    """One leak case per candidate dwell time (the other loop's guard keeps its YAML value)."""
    st, gd = _study(cfg), cfg["control"]["guard"]
    rate = float(cfg["requirements"]["R-06"]["leak_rate_m3_s"])
    bank = float(cfg["requirements"]["R-02"]["bank_deg"])
    base = {"roll": [("roll right cell, straight", 0, 0.0), ("roll left cell, straight", 1, 0.0),
                     ("roll right cell, right turn", 0, bank), ("roll left cell, right turn", 1, bank)],
            "pitch": [("pitch nose cell, straight", 0, 0.0), ("pitch tail cell, straight", 1, 0.0),
                      ("pitch nose cell, right turn", 0, bank), ("pitch tail cell, right turn", 1, bank)]}
    dwell = {"roll": [0.0] + [float(x) for x in st["roll_dwell_s"]], "pitch": [0.0] + [float(x) for x in st["pitch_dwell_s"]]}
    cases = [(loop, name, side, phi, d) for loop in ("roll", "pitch") for d in dwell[loop] for name, side, phi in base[loop]]
    n = len(cases)
    d_roll = np.array([c[4] if c[0] == "roll" else float(gd["roll_saturation_time_s"]) for c in cases])
    d_pitch = np.array([c[4] if c[0] == "pitch" else float(gd["pitch_saturation_time_s"]) for c in cases])
    sim = start(cfg, n, gains={"guard.roll_saturation_time_s": d_roll, "guard.pitch_saturation_time_s": d_pitch})
    phi = np.radians([c[3] for c in cases])
    ev = engage(2) + [(F.T_BANK, lambda s: s.set_cmd(phi=phi))]
    for k, c in enumerate(cases):
        ev.append((F.T_FAIL, (lambda s, k=k, fn=F.leak(c[0], c[2], rate): fn(s, k))))
    log = sim.run(T_LEAK, ev)
    par = ctl.controller_params(cfg)
    rows = []
    for k, c in enumerate(cases):
        r = F.recovery_metrics(cfg, log, k, F.T_FAIL, H0, par=par)
        rows.append({"loop": c[0], "case": c[1], "dwell_s": c[4], "guard": r["guard"], "detect_time_s": r["detect_time_s"],
                     "bank_at_guard_deg": r["bank_at_guard_deg"], "bank_max_deg": r["bank_max_deg"], "airspeed_min_mps": r["airspeed_min_mps"],
                     "airspeed_max_mps": r["airspeed_max_mps"], "altitude_loss_m": r["altitude_loss_m"], "recover_time_s": r["recover_time_s"],
                     "mode_end": r["mode_end"], "R-06": r["R-06"]})
    return rows


def _rate_table(res, key, dwells):
    """Share of runs [%] in which the condition held longer than each dwell time, per turbulence level and manoeuvre group."""
    rows = []
    for s in res["sigmas"]:
        for label, sel in (("straight", res["manoeuvre"] == 0), ("25 deg turn", res["manoeuvre"] > 0)):
            m = (res["sigma"] == s) & sel & res["entered"]
            row = {"sigma_w_mps": s, "flight": label, "runs": int(m.sum()), "longest_s": float(res[key][m].max()) if m.any() else float("nan")}
            for d in dwells:
                row[f"dwell_{d:g}s_pct"] = 100.0 * float((res[key][m] > d).mean()) if m.any() else float("nan")
            rows.append(row)
    return rows


def run(cfg: dict) -> dict:
    out = report.scenario_dir(NAME, cfg)
    st, gd = _study(cfg), cfg["control"]["guard"]
    lim = 100.0 * float(st["nuisance_rate_max"])
    sig0 = float(cfg["flight"]["turbulence_sigma_w"])
    r6 = cfg["requirements"]["R-06"]
    dw = {"roll": [float(x) for x in st["roll_dwell_s"]], "pitch": [float(x) for x in st["pitch_dwell_s"]]}
    yaml_dwell = {"roll": float(gd["roll_saturation_time_s"]), "pitch": float(gd["pitch_saturation_time_s"])}

    off = nuisance_batch(cfg, guards_on=False)
    on = nuisance_batch(cfg, guards_on=True)
    leaks = leak_batch(cfg)
    tabs = {"roll": _rate_table(off, "roll_longest", dw["roll"]), "pitch": _rate_table(off, "pitch_longest", dw["pitch"])}
    report.write_csv(out / "nuisance_roll.csv", tabs["roll"])
    report.write_csv(out / "nuisance_pitch.csv", tabs["pitch"])
    report.write_csv(out / "leak_vs_dwell.csv", leaks)

    # ---- trips of all guards with the YAML dwell times -----------------------------------------------
    all_rows = []
    for s in off["sigmas"]:
        for label, sel in (("straight", on["manoeuvre"] == 0), ("25 deg turn", on["manoeuvre"] > 0)):
            m = (on["sigma"] == s) & sel & on["entered"]
            m_off = (off["sigma"] == s) & sel & off["entered"]
            rs = on["reason"][m]
            row = {"sigma_w_mps": s, "flight": label, "runs": int(m.sum()),
                   "roll_saturation_trips": int((rs == 10).sum()), "pitch_saturation_trips": int((rs == 11).sum()),
                   "other_guard_trips": int(((rs != 0) & (rs != 10) & (rs != 11)).sum()),
                   "trip_rate_pct": 100.0 * float((rs != 0).mean()) if m.any() else float("nan"),
                   "other_guard_trips_guards_off": int((off["reason"][m_off] != 0).sum())}
            if label != "straight":
                row["R-02_pass_pct"] = 100.0 * float(on["R-02"][m].mean())
                row["R-03_pass_pct"] = 100.0 * float(on["R-03"][m].mean())
            all_rows.append(row)
    report.write_csv(out / "trips_with_yaml_dwell.csv", all_rows)

    # ---- selection ----------------------------------------------------------------------------------------
    def worst_rate(loop, d, sigma_max):
        return max(r[f"dwell_{d:g}s_pct"] for r in tabs[loop] if r["sigma_w_mps"] <= sigma_max + 1e-9)

    def leak_ok(loop, d):
        return all(r["R-06"] for r in leaks if r["loop"] == loop and abs(r["dwell_s"] - d) < 1e-9)

    def leak_loss(loop, d):
        return max(r["altitude_loss_m"] for r in leaks if r["loop"] == loop and abs(r["dwell_s"] - d) < 1e-9)

    sel, sel_rows = {}, []
    for loop in ("roll", "pitch"):
        for d in [0.0] + dw[loop]:
            sel_rows.append({"loop": loop, "dwell_s": d if d > 0 else "guard off",
                             "nuisance_pct_at_R02_level": worst_rate(loop, d, sig0) if d > 0 else 0.0,
                             "nuisance_pct_at_twice_R02_level": worst_rate(loop, d, 2 * sig0) if d > 0 else 0.0,
                             "leak_altitude_loss_max_m": leak_loss(loop, d), "leak_cases_meet_R06": leak_ok(loop, d)})
        good = [d for d in dw[loop] if worst_rate(loop, d, 2 * sig0) <= lim and leak_ok(loop, d)]
        sel[loop] = min(good) if good else None
    report.write_csv(out / "dwell_selection.csv", sel_rows)

    # turbulence limit for liquid mode: highest level with the trip rate of all guards together within the limit, and
    # every lower level too
    limit_sigma = None
    for s in off["sigmas"]:
        worst = max(r["trip_rate_pct"] for r in all_rows if abs(r["sigma_w_mps"] - s) < 1e-9)
        if worst <= lim:
            limit_sigma = s
        else:
            break
    ol = cfg.get("operating_limits", {}).get("liquid_mode", {})
    checks = {
        "roll_dwell_found": sel["roll"] is not None,
        "pitch_dwell_found": sel["pitch"] is not None,
        "yaml_roll_dwell_matches": sel["roll"] is not None and abs(yaml_dwell["roll"] - sel["roll"]) < 1e-9,
        "yaml_pitch_dwell_matches": sel["pitch"] is not None and abs(yaml_dwell["pitch"] - sel["pitch"]) < 1e-9,
        "turbulence_limit_found": limit_sigma is not None,
        "yaml_turbulence_limit_matches": limit_sigma is not None and abs(float(ol.get("sigma_w_max_mps", -1.0)) - limit_sigma) < 1e-9,
        "no_trips_at_R02_level": all(r["trip_rate_pct"] == 0.0 for r in all_rows if abs(r["sigma_w_mps"] - sig0) < 1e-9),
    }
    measured = cfg["pitch_loop"]["end_stop"].get("state", "as_built") == "np_measured"
    if not measured:
        # The dwell times and the turbulence limit are chosen with the pitch end stops widened (the operating state).
        # At the initial end-stop setting the pitch loop cannot fly the 25 deg turn, so the pitch guard trips there by design.
        turn_trip = max(r["trip_rate_pct"] for r in all_rows if r["flight"] != "straight" and abs(r["sigma_w_mps"] - sig0) < 1e-9)
        straight_trip = max(r["trip_rate_pct"] for r in all_rows if r["flight"] == "straight" and r["sigma_w_mps"] <= 2 * sig0 + 1e-9)
        checks = {"leak_cases_meet_R06_with_yaml_dwell": leak_ok("roll", yaml_dwell["roll"]) and leak_ok("pitch", yaml_dwell["pitch"]),
                  "no_trips_in_straight_flight_up_to_twice_R02_level": straight_trip == 0.0}
    report.write_json(out / "guard_dwell.json", {"variant": cfg["meta"]["variant"], "selected_dwell_s": sel, "yaml_dwell_s": yaml_dwell,
                                                 "turbulence_limit_sigma_w_mps": limit_sigma, "nuisance_rate_max_pct": lim, "checks": checks})

    # ---- figure ---------------------------------------------------------------------------------------------
    fig, axs = plt.subplots(1, 3, figsize=(15, 4.6))
    for ax, loop in zip(axs[:2], ("roll", "pitch")):
        for s, colr in zip(off["sigmas"], (C["green"], C["liquid"], C["purple"], C["orange"], C["elevon"])):
            y = [max(r[f"dwell_{d:g}s_pct"] for r in tabs[loop] if abs(r["sigma_w_mps"] - s) < 1e-9) for d in dw[loop]]
            ax.plot(dw[loop], y, "o-", color=colr, lw=1.3, label=f"sigma_w {s:g} m/s")
        ax.axhline(lim, color=C["grey"], lw=0.9, ls="--")
        ax.axvline(yaml_dwell[loop], color=C["black"], lw=0.9, ls=":")
        ax.set_xlabel(f"{loop} saturation dwell [s]")
        ax.set_ylabel("healthy runs that would trip [%]")
        ax.set_title(f"{loop} guard: nuisance trips (worse of straight / turn)", fontsize=9)
        ax.grid(alpha=0.3)
        ax.legend(fontsize=7)
    ax = axs[2]
    for loop, colr in (("roll", C["liquid"]), ("pitch", C["orange"])):
        ax.plot(dw[loop], [leak_loss(loop, d) for d in dw[loop]], "o-", color=colr, lw=1.3, label=f"{loop} cell leak")
        ax.axhline(leak_loss(loop, 0.0), color=colr, lw=0.8, ls=":")
    ax.axhline(float(r6["altitude_loss_max_m"]), color=C["elevon"], lw=0.9, ls="--")
    ax.set_xlabel("dwell [s]")
    ax.set_ylabel("largest altitude loss [m]")
    ax.set_title(f"Leak {1e6 * float(r6['leak_rate_m3_s']):.0f} mL/s (dotted: guard off; dashed: R-06 limit)", fontsize=9)
    ax.grid(alpha=0.3)
    ax.legend(fontsize=7)
    fig.suptitle(f"S18 saturation-guard dwell ({cfg['meta']['variant']})", fontsize=11)
    fig.tight_layout()
    fig.savefig(out / "guard_dwell.png", dpi=130)
    plt.close(fig)

    passed = all(checks.values())
    w20 = None if limit_sigma is None else limit_sigma / float(st["sigma_w_per_wind_6m"])

    def dwell_txt(x):
        """A selected dwell time, or the plain statement that no candidate meets the nuisance-trip rule."""
        return "none (no candidate meets the rule)" if x is None else f"{x} s"
    md = header("S18 saturation-guard dwell time (Gate-2 decisions E, 9)", cfg) + [
        f"Pitch end stops at {100 * float(cfg['pitch_loop']['end_stop']['fraction']):.0f} % of the stroke "
        f"(state `{cfg['pitch_loop']['end_stop'].get('state', 'as_built')}`).  {off['n_seed']} gust series per turbulence level, flown straight "
        f"and in the 25 deg turn (both directions), LIQUID_FULL at v_ref; R-02 turbulence level sigma_w = {sig0} m/s.", "",
        "## A. Nuisance trips of a healthy aircraft", "",
        f"Share of runs [%] in which the guard condition held longer than the dwell time (the guard would have tripped).  Limit: {lim:g} %.", "",
        f"Roll guard (piston at its limit and bank error > {gd['roll_saturation_bank_err_deg']:g} deg):", "",
        report.md_table(tabs["roll"], digits=3), "",
        f"Pitch guard (piston at its end stop and airspeed error > {gd['pitch_saturation_speed_err_mps']:g} m/s, LIQUID_FULL):", "",
        report.md_table(tabs["pitch"], digits=3), "",
        "## B. All guards with the dwell times of the YAML "
        f"(roll {yaml_dwell['roll']:g} s, pitch {yaml_dwell['pitch']:g} s)", "",
        report.md_table(all_rows, digits=3), "",
        "`other_guard_trips_guards_off`: trips of the work-order guards in the same runs with both saturation guards switched off.", "",
        f"## C. Leak of one cell at {1e6 * float(r6['leak_rate_m3_s']):.0f} mL/s, per dwell time", "",
        report.md_table(sel_rows, digits=3), "",
        report.md_table(leaks, digits=3), "",
        "## Result", "",
        *([] if measured else [
            f"- **Initial end-stop setting**: the selection below is informative only; the YAML values come from the run with the stops widened "
            f"(variant `np_measured`).  With the stops at {100 * float(cfg['pitch_loop']['end_stop']['fraction']):.0f} % the guards trip in "
            f"{turn_trip:.0f} % of the 25 deg turns at the R-02 turbulence level (the pitch loop has too little travel for that turn) and in "
            f"{straight_trip:.0f} % of the straight runs up to twice that level."]),
        f"- Roll dwell selected: **{dwell_txt(sel['roll'])}** (YAML {yaml_dwell['roll']:g} s); pitch dwell selected: **{dwell_txt(sel['pitch'])}** "
        f"(YAML {yaml_dwell['pitch']:g} s).",
        (f"- Turbulence limit for liquid mode: sigma_w <= **{limit_sigma} m/s** (trip rate of all guards together <= {lim:g} %)."
         if limit_sigma is not None else
         f"- Turbulence limit for liquid mode: **no level meets the rule** (trip rate of all guards together <= {lim:g} %) with these end stops.")
        + (f"  With the low-altitude Dryden relation sigma_w = {st['sigma_w_per_wind_6m']} x (mean wind at 6 m) this corresponds to a mean wind of "
           f"about {w20:.0f} m/s; the operating limit in the YAML is set well below that (see `operating_limits`)." if w20 else ""),
        "- Checks: " + ", ".join(f"`{k}` {pf(v)}" for k, v in checks.items()) + ".", "",
        "Files: `nuisance_roll.csv`, `nuisance_pitch.csv`, `trips_with_yaml_dwell.csv`, `leak_vs_dwell.csv`, `dwell_selection.csv`, "
        "`guard_dwell.json`, `guard_dwell.png`.", ""]
    write_md(out, "s18.md", md)
    report.update_summary(NAME, cfg, (
        f"saturation-guard dwell selected: roll {dwell_txt(sel['roll'])}, pitch {dwell_txt(sel['pitch'])} (YAML {yaml_dwell['roll']:g} / {yaml_dwell['pitch']:g} s); "
        f"leak altitude loss with them {leak_loss('roll', yaml_dwell['roll']) if yaml_dwell['roll'] in dw['roll'] else float('nan'):.1f} m (roll), "
        f"{leak_loss('pitch', yaml_dwell['pitch']) if yaml_dwell['pitch'] in dw['pitch'] else float('nan'):.1f} m (pitch); turbulence limit for "
        + (f"liquid mode sigma_w {limit_sigma} m/s." if limit_sigma is not None else "liquid mode: no level meets the rule with these end stops.")))
    return {"passed": passed, "requirements": {}, "checks": checks, "selected": sel, "limit_sigma": limit_sigma, "nuisance": tabs,
            "all_guards": all_rows, "leaks": leaks, "selection": sel_rows, "dir": str(out)}
