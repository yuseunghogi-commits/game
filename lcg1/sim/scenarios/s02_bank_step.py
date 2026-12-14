"""S2 — bank-angle step, liquid vs elevon; asserts R-01.

A 25 deg bank command (both directions) in still air at v_ref - band, v_ref and
v_ref + band, flown three ways:

  LIQUID_FULL   roll and pitch by liquid, elevons frozen (the R-01 case)
  LIQUID_ROLL   roll by liquid, pitch by elevons
  ELEVON        baseline controller (reference)

plus LIQUID_FULL with the spray tank empty.  R-01: overshoot <= 20 % of the
step and settling into +-2 deg within 6 s, for every liquid case.

The scenario also measures the size of the "internal motion" terms of the
equations of motion (work order section 5.3) on the nominal step: peak value of
each term next to the steering moment, and the change of the response when the
term is switched off.
"""
from __future__ import annotations

from .. import metrics
from ..dynamics import TERMS_ALL
from .common import *  # noqa: F401,F403

NAME = "s02_bank_step"
ASSERTS = ["R-01"]
MODES = (("LIQUID_FULL", 2), ("LIQUID_ROLL", 1), ("ELEVON", 0))
DURATION = 24.0


def _cases(cfg):
    fl = cfg["flight"]
    v_ref, band = float(fl["v_ref"]), float(fl["v_liquid_band"])
    tank = float(cfg["spray"]["tank_nominal_m3"])
    cases = []
    for v in (v_ref - band, v_ref, v_ref + band):
        for sgn in (+1, -1):
            for name, level in MODES:
                cases.append({"mode": name, "level": level, "v": v, "dir": sgn, "spray_mL": tank * 1e6})
            cases.append({"mode": "LIQUID_FULL", "level": 2, "v": v, "dir": sgn, "spray_mL": 0.0})
    return cases


def fly(cfg, cases, terms=TERMS_ALL, prop_momentum=True, hooks=None):
    n = len(cases)
    bank = np.radians(float(cfg["requirements"]["R-01"]["bank_deg"]))
    sim = start(cfg, n, v=np.array([c["v"] for c in cases]), spray_volume=np.array([c["spray_mL"] for c in cases]) * 1e-6, terms=terms)
    sim.prop_momentum_on = prop_momentum
    level = np.array([c["level"] for c in cases])
    target = bank * np.array([c["dir"] for c in cases], dtype=float)
    ev = [(T_ROLL, lambda s: s.set_cmd(level >= 1, sw=1)), (T_FULL, lambda s: s.set_cmd(level >= 2, sw=2)),
          (T_CMD, lambda s: s.set_cmd(phi=target))]
    log = sim.run(DURATION, ev, hooks=hooks)
    return sim, log, target


def internal_terms(cfg) -> dict:
    """Peak size of the internal-motion terms on the nominal LIQUID_FULL step."""
    v_ref = float(cfg["flight"]["v_ref"])
    case = [{"mode": "LIQUID_FULL", "level": 2, "v": v_ref, "dir": +1, "spray_mL": float(cfg["spray"]["tank_nominal_m3"]) * 1e6}]
    peaks = {}
    prev = {}

    def hook(sim, sens):
        r = sim.last_rates
        h_liq = sim.roll.relative_momentum(sim.rho_l) + sim.pitch.relative_momentum(sim.rho_l)
        h_prop = sim.prop.momentum()
        dh_liq = (h_liq - prev.get("liq", h_liq)) / sim.dt_ctl
        dh_prop = (h_prop - prev.get("prop", h_prop)) / sim.dt_ctl
        prev["liq"], prev["prop"] = h_liq.copy(), h_prop.copy()
        if r is None or sim.t < T_CMD:
            return
        om = sim.om
        mass, S, J = sim.mass_props()
        rc = S / mass[:, None]
        vals = {
            "steering moment M g y_cg (roll)": np.abs(mass * sim.g * rc[:, 1]),
            "J_dot * omega (roll)": np.abs(np.einsum("nij,nj->ni", r["J_dot"], om)[:, 0]),
            "J_dot * omega (all axes)": np.linalg.norm(np.einsum("nij,nj->ni", r["J_dot"], om), axis=1),
            "omega x h_rel, liquid + carriage": np.linalg.norm(np.cross(om, h_liq), axis=1),
            "omega x h_rel, propeller": np.linalg.norm(np.cross(om, np.stack([sim.prop.momentum(), 0 * mass, 0 * mass], axis=1)), axis=1),
            "h_rel_dot, liquid + carriage": np.linalg.norm(dh_liq, axis=1),
            "h_rel_dot, propeller spin-up (roll)": np.abs(dh_prop),
            "Coriolis force 2 omega x S_dot [N]": np.linalg.norm(2 * np.cross(om, r["S_dot"]), axis=1),
            "relative-acceleration force S_ddot [N]": np.linalg.norm(r["S_ddot"], axis=1),
            "moment of S_ddot about the CG (r_c x S_ddot)": np.linalg.norm(np.cross(rc, r["S_ddot"]), axis=1),
        }
        for key, val in vals.items():
            peaks[key] = max(peaks.get(key, 0.0), float(val[0]))

    _, base, target = fly(cfg, case, hooks=[hook])
    rows = [{"term": k, "peak": v, "unit": "N" if "[N]" in k else "N.m"} for k, v in peaks.items()]
    steer = peaks["steering moment M g y_cg (roll)"]
    for r in rows:
        r["share_of_steering_moment_pct"] = 100.0 * r["peak"] / steer if r["unit"] == "N.m" else None
    # switch-off comparison
    variants = [("all terms (reference)", TERMS_ALL, True), ("without S_dot, S_ddot (reaction forces)", TERMS_ALL - {"S_dot", "S_ddot"}, True),
                ("without J_dot", TERMS_ALL - {"J_dot"}, True), ("without h_rel_dot", TERMS_ALL - {"h_rel_dot"}, True),
                ("without propeller angular momentum", TERMS_ALL, False), ("without any internal term", frozenset(), False)]
    t = base["t"]
    off = []
    for label, terms, prop_on in variants:
        _, log, _ = fly(cfg, case, terms=terms, prop_momentum=prop_on)
        st = metrics.bank_step(t, log["phi"], T_CMD, target, float(cfg["requirements"]["R-01"]["settle_band_deg"]))
        m = t >= T_CMD
        off.append({"model": label, "overshoot_pct": 100 * st["overshoot"][0], "settle_s": st["settle_s"][0],
                    "max_bank_difference_deg": float(np.degrees(np.abs(log["phi"][0, m] - base["phi"][0, m]).max())),
                    "max_pitch_piston_difference": float(np.abs(log["xp"][0, m] - base["xp"][0, m]).max()),
                    "max_airspeed_difference_mps": float(np.abs(log["v"][0, m] - base["v"][0, m]).max())})
    share = {r["term"]: r["share_of_steering_moment_pct"] for r in rows}
    small = max(share["J_dot * omega (all axes)"], share["omega x h_rel, liquid + carriage"])
    impulsive = max(share["h_rel_dot, liquid + carriage"], share["moment of S_ddot about the CG (r_c x S_ddot)"])
    d_liq = max(o["max_bank_difference_deg"] for o in off[1:4])
    reading = (
        f"Reading: the inertia-rate term and the gyroscopic term of the moving liquid stay below {small:.2f} % of the steering moment. "
        f"The relative-acceleration terms (S_ddot, h_rel_dot of the liquid) reach {impulsive:.0f} % of it, but only for the few "
        f"hundredths of a second in which a piston accelerates; switching any of the liquid terms off changes the bank response by at "
        f"most {d_liq:.2f} deg. The propeller is different: its spin-up torque reaches {share['h_rel_dot, propeller spin-up (roll)']:.0f} % "
        f"of the steering moment when the throttle moves, and without its angular momentum the pitch piston sits "
        f"{off[4]['max_pitch_piston_difference']:.2f} of its travel elsewhere in the turn. None of the terms is dropped from the model; "
        "the propeller terms are the ones that matter for the controller (turn feed-forward, control.pitch.gyro_ff).")
    return {"peaks": rows, "switch_off": off, "reading": reading}


def run(cfg: dict, with_terms: bool = True) -> dict:
    out = report.scenario_dir(NAME, cfg)
    req = cfg["requirements"]["R-01"]
    cases = _cases(cfg)
    sim, log, target = fly(cfg, cases)
    t = log["t"]
    st = metrics.bank_step(t, log["phi"], T_CMD, target, float(req["settle_band_deg"]))
    after = t >= T_CMD
    rows = []
    for i, c in enumerate(cases):
        ok = bool(st["overshoot"][i] <= req["overshoot_max"] and st["settle_s"][i] <= req["settle_time_s"])
        stayed = bool(log["mode"][i, -1] == c["level"]) and bool(np.isnan(log["t_trip"][i]))
        rows.append({"mode": c["mode"], "airspeed_mps": c["v"], "direction": "right" if c["dir"] > 0 else "left", "spray_mL": c["spray_mL"],
                     "overshoot_pct": 100 * st["overshoot"][i], "settle_s": st["settle_s"][i], "rise90_s": st["rise_s"][i],
                     "max_roll_rate_dps": float(np.degrees(np.abs(log["p"][i, after]).max())),
                     "max_sideslip_deg": float(np.degrees(np.abs(log["beta"][i, after]).max())),
                     "airspeed_dev_mps": float(np.abs(log["v"][i, after] - c["v"]).max()),
                     "altitude_dev_m": float(np.abs(log["h"][i, after] - H0).max()),
                     "roll_piston_peak": float(np.abs(log["xr"][i, after]).max()), "pitch_piston_peak": float(np.abs(log["xp"][i, after]).max()),
                     "stayed_in_mode": stayed, "R-01": ok and stayed if c["level"] > 0 else None})
    liquid = [r for r in rows if r["mode"] != "ELEVON"]
    passed = all(r["R-01"] for r in liquid)
    report.write_csv(out / "bank_step.csv", rows)
    nom = next(i for i, c in enumerate(cases) if c["mode"] == "LIQUID_FULL" and c["dir"] > 0 and abs(c["v"] - cfg["flight"]["v_ref"]) < 1e-9
               and c["spray_mL"] > 0)
    save_run_csv(out / "timeseries_liquid_full_nominal.csv", log, nom)

    # figure: three modes at v_ref, right turn
    sel = {c["mode"]: i for i, c in enumerate(cases) if c["dir"] > 0 and abs(c["v"] - cfg["flight"]["v_ref"]) < 1e-9 and c["spray_mL"] > 0}
    col = {"LIQUID_FULL": C["liquid"], "LIQUID_ROLL": C["green"], "ELEVON": C["elevon"]}
    deg = np.degrees
    bank = float(req["bank_deg"])
    panels = [
        {"ylabel": "bank [deg]", "lines": [(deg(log["phi"][i]), m, col[m], "-") for m, i in sel.items()],
         "band": (bank - req["settle_band_deg"], bank + req["settle_band_deg"], C["grey"]),
         "hlines": [(bank * (1 + req["overshoot_max"]), C["grey"])]},
        {"ylabel": "roll rate [deg/s]", "lines": [(deg(log["p"][i]), "", col[m], "-") for m, i in sel.items()]},
        {"ylabel": "roll piston x_r", "lines": [(log["xr"][i], "", col[m], "-") for m, i in sel.items()], "ylim": (-1.05, 1.05)},
        {"ylabel": "pitch piston x_p", "lines": [(log["xp"][i], "", col[m], "-") for m, i in sel.items()], "ylim": (-1.05, 1.05)},
        {"ylabel": "elevon L / R [deg]", "lines": [(deg(log["de_left"][i]), "", col[m], "-") for m, i in sel.items()]
         + [(deg(log["de_right"][i]), "", col[m], ":") for m, i in sel.items()]},
        {"ylabel": "airspeed [m/s]", "lines": [(log["v"][i], "", col[m], "-") for m, i in sel.items()]},
        {"ylabel": "sideslip [deg]", "lines": [(deg(log["beta"][i]), "", col[m], "-") for m, i in sel.items()]},
    ]
    timeplot(out / "bank_step.png", t, panels, f"S2 bank step to {bank:.0f} deg at {cfg['flight']['v_ref']:.1f} m/s, still air "
             f"({cfg['meta']['variant']}); band = +-{req['settle_band_deg']:.0f} deg, dashed = overshoot limit", vlines=(T_ROLL, T_FULL, T_CMD),
             xlim=(0, DURATION))

    worst = max(liquid, key=lambda r: r["settle_s"])
    worst_os = max(liquid, key=lambda r: r["overshoot_pct"])
    el = [r for r in rows if r["mode"] == "ELEVON"]
    md = header("S2 bank-angle step (R-01)", cfg) + [
        f"R-01: capture {bank:.0f} deg bank with liquid only, overshoot <= {100 * req['overshoot_max']:.0f} %, settle within "
        f"+-{req['settle_band_deg']:.0f} deg in <= {req['settle_time_s']:.0f} s, at {cases[0]['v']:.1f} .. {cases[-1]['v']:.1f} m/s, still air.", "",
        f"**Result: {pf(passed)}** — worst liquid case: settle {worst['settle_s']:.2f} s ({worst['mode']}, {worst['airspeed_mps']:.1f} m/s, "
        f"{worst['direction']}), overshoot {worst_os['overshoot_pct']:.1f} % ({worst_os['mode']}, {worst_os['airspeed_mps']:.1f} m/s, "
        f"{worst_os['direction']}).  Elevon reference: settle {max(r['settle_s'] for r in el):.2f} s.", "",
        report.md_table(rows, ["mode", "airspeed_mps", "direction", "spray_mL", "overshoot_pct", "settle_s", "rise90_s", "max_roll_rate_dps",
                               "max_sideslip_deg", "airspeed_dev_mps", "altitude_dev_m", "roll_piston_peak", "pitch_piston_peak", "R-01"], 3), ""]
    terms = None
    if with_terms:
        terms = internal_terms(cfg)
        report.write_csv(out / "internal_terms.csv", terms["peaks"])
        report.write_csv(out / "internal_terms_switch_off.csv", terms["switch_off"])
        tmd = header("S2 — size of the internal-motion terms (work order section 5.3)", cfg) + [
            "Nominal LIQUID_FULL bank step (right, v_ref).  Peak values after the bank command:", "",
            report.md_table(terms["peaks"], digits=3), "",
            "Response with individual terms switched off (difference to the full model):", "",
            report.md_table(terms["switch_off"], digits=3), "",
            terms["reading"], ""]
        write_md(out, "internal_terms.md", tmd)
        md += ["## Internal-motion terms", "", "See `internal_terms.md`.", ""]
    md += ["Files: `bank_step.csv`, `timeseries_liquid_full_nominal.csv`, `bank_step.png`, `internal_terms*.csv`.", ""]
    write_md(out, "s02.md", md)
    report.update_summary(NAME, cfg, (
        f"25 deg bank step, {cases[0]['v']:.1f}-{cases[-1]['v']:.1f} m/s: liquid worst-case overshoot {worst_os['overshoot_pct']:.1f} %, "
        f"settle {worst['settle_s']:.2f} s (limits {100 * req['overshoot_max']:.0f} %, {req['settle_time_s']:.0f} s) -> R-01 {pf(passed)}; "
        f"elevon settle {max(r['settle_s'] for r in el):.2f} s."))
    return {"passed": passed, "requirements": {"R-01": passed}, "rows": rows, "terms": terms, "dir": str(out),
            "nominal": {"overshoot": float(st["overshoot"][nom]), "settle_s": float(st["settle_s"][nom]), "rise_s": float(st["rise_s"][nom])}}
