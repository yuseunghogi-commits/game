"""S12 — Monte Carlo over the uncertain airframe (work order section 5.6):
pass rate per requirement, and the choice of the liquid-mode reference speed
(Gate-1 decision 5).

One set of N airframes (``monte_carlo`` block of the YAML: mass, CG, neutral
point, aerodynamic derivatives, section moment, drag, C_Lmax +-10 %, thrust,
servo speed, friction, bag position, pump calibration, turbulence level) is
flown through:

  speed   the R-02 / R-03 turn at each candidate reference speed, flown (a) at
          random speeds within v_ref +- band and (b) with every run at the lower
          edge of that range; the lowest candidate whose airspeed-guard trip
          rate is below the limit in both (95 % upper confidence bound) is
          selected (Gate-1 decision 5);
  R-01    bank step in still air at a random speed within v_ref +- band, random
          direction and spray fill;
  R-02/3  360 deg turn in turbulence at a random speed within the band;
  R-04    the whole tank sprayed in turbulence (SPRAY_DEMO, at the demonstration
          height of the YAML), half the runs straight and half in a 25 deg turn;
  R-05    static-margin window and lateral balance over the corners (piston end
          stops x spray fill), from the mass model of each airframe;
  R-06/7  one random failure per run (jam, hard-over, leak, air, pump stuck on,
          script crash, RC loss) in turbulence, at 80 m (above the SPRAY_DEMO
          window: the spray switch has no effect there, a stuck pump still runs);
  robust  R-02/3, R-04 and R-05 again with the bag up to 20 mm off its place.

A run in which the trim check refuses LIQUID_FULL is counted separately
("not entered"): it is neither a pass nor a requirement failure.
"""
from __future__ import annotations

import json

from scipy import stats

from .. import control as ctl
from .. import failures as F
from .. import metrics
from .. import montecarlo as mc
from .. import sizing
from ..aero import aero_model
from ..config import deep_merge
from ..flight import trim_prediction
from ..mass_model import FastMass, MassModel
from .common import *  # noqa: F401,F403

NAME = "s12_monte_carlo"
ASSERTS = []
T_SPRAY = 14.0
FAILURES = ("roll hard-over", "pitch hard-over", "roll stuck", "pitch stuck", "roll cell leak", "pitch cell leak", "air in a loop",
            "pump stuck on", "script crash", "RC loss")


def _cfg_v(cfg, v_ref):
    c = deep_merge(cfg, {"flight": {"v_ref": float(v_ref)}})
    c["meta"] = dict(cfg["meta"])
    return c


def airframes(cfg, n, bag=None, seed=None):
    smp = mc.sample(cfg, n, seed=seed, bag_error_m=bag)
    pt = dict(smp["perturb"])
    pt["trim_prediction"] = trim_prediction(cfg, n, pt)   # per-airframe calibration of the entry check (Gate-1 decision 6)
    return smp, pt


def rate(passes: int, n: int) -> dict:
    """Observed rate and one-sided 95 % Clopper-Pearson lower bound."""
    lo = 0.0 if passes == 0 else float(stats.beta.ppf(0.05, passes, n - passes + 1))
    return {"runs": int(n), "passes": int(passes), "rate_pct": 100.0 * passes / max(n, 1), "lower_95_pct": 100.0 * lo}


def upper(k: int, n: int) -> float:
    """One-sided 95 % upper bound of a rate observed as k of n [%]."""
    return 100.0 if k >= n else 100.0 * float(stats.beta.ppf(0.95, k + 1, n - k))


# ---- batches -------------------------------------------------------------------------------------
def batch_turn(cfg, smp, pt, rng, seed, lower_edge=False):
    n = len(smp["sigma_scale"])
    fl = cfg["flight"]
    r2, r3 = cfg["requirements"]["R-02"], cfg["requirements"]["R-03"]
    v = float(fl["v_ref"]) + rng.uniform(-float(fl["v_liquid_band"]), float(fl["v_liquid_band"]), n)
    v[0] = float(fl["v_ref"])
    if lower_edge:
        v[:] = float(fl["v_ref"]) - float(fl["v_liquid_band"])
    target = np.radians(float(r2["bank_deg"])) * np.where(rng.random(n) < 0.5, 1.0, -1.0)
    sim = start(cfg, n, v=v, perturb=pt, turbulence_on=True, seed=seed, sigma_scale=smp["sigma_scale"])
    log = sim.run(46.0, engage(2) + [(T_CMD, lambda s: s.set_cmd(phi=target))])
    m = metrics.turn_metrics(log, T_CMD, target, v, H0, float(r2["tolerance_deg"]), float(r2["heading_change_deg"]))
    i_cmd = int(np.argmax(log["t"] >= T_CMD))
    entered = log["mode"][:, i_cmd - 1] == 2
    ok = m["captured"] & m["completed"] & ~m["tripped"] & m["liquid_all"] & entered
    out = {"v_cmd": v, "direction": np.sign(target), "entered": entered, "trim_ok": log["trim_ok"], "tripped": m["tripped"], "reason": m["reason"],
           "R-02": ok & (m["bank_err_max"] <= r2["tolerance_deg"] + 1e-6),
           "R-03": ok & (m["v_err_max"] <= r3["airspeed_tol"]) & (m["h_err_max"] <= r3["altitude_tol_m"]),
           "bank_err_max": m["bank_err_max"], "bank_err_settled": m["bank_err_settled"], "v_err_max": m["v_err_max"], "h_err_max": m["h_err_max"],
           "v_min": m["v_min"], "xr_max": m["xr_max"], "xp_max": m["xp_max"]}
    return out, log


def batch_step(cfg, smp, pt, rng):
    n = len(smp["sigma_scale"])
    fl, r1 = cfg["flight"], cfg["requirements"]["R-01"]
    v = float(fl["v_ref"]) + rng.uniform(-float(fl["v_liquid_band"]), float(fl["v_liquid_band"]), n)
    v[0] = float(fl["v_ref"])
    fill = rng.uniform(0.0, 1.0, n) * float(cfg["spray"]["tank_nominal_m3"])
    fill[0] = float(cfg["spray"]["tank_nominal_m3"])
    target = np.radians(float(r1["bank_deg"])) * np.where(rng.random(n) < 0.5, 1.0, -1.0)
    sim = start(cfg, n, v=v, spray_volume=fill, perturb=pt)
    log = sim.run(26.0, engage(2) + [(T_CMD, lambda s: s.set_cmd(phi=target))])
    st = metrics.bank_step(log["t"], log["phi"], T_CMD, target, float(r1["settle_band_deg"]))
    i_cmd = int(np.argmax(log["t"] >= T_CMD))
    entered = log["mode"][:, i_cmd - 1] == 2
    tripped = np.isfinite(log["t_trip"])
    ok = entered & ~tripped & (log["mode"][:, -1] == 2) & (st["overshoot"] <= r1["overshoot_max"]) & (st["settle_s"] <= r1["settle_time_s"])
    return {"v_cmd": v, "fill_mL": 1e6 * fill, "direction": np.sign(target), "entered": entered, "trim_ok": log["trim_ok"], "tripped": tripped,
            "reason": log["reason_final"], "R-01": ok, "overshoot": st["overshoot"], "settle_s": st["settle_s"]}, log


def batch_spray(cfg, smp, pt, rng, seed):
    n = len(smp["sigma_scale"])
    r4 = cfg["requirements"]["R-04"]
    turn = np.arange(n) % 2 == 1
    phi = np.where(turn, np.radians(float(cfg["requirements"]["R-02"]["bank_deg"])) * np.where(rng.random(n) < 0.5, 1.0, -1.0), 0.0)
    h_demo = float(cfg["spray"]["logic"]["modes"]["demo"]["agl_nominal_m"])   # SPRAY_DEMO: the pump runs only inside its height window
    sim = start(cfg, n, h=h_demo, perturb=pt, turbulence_on=True, seed=seed, sigma_scale=smp["sigma_scale"])
    log = sim.run(52.0, engage(2) + [(T_CMD, lambda s: s.set_cmd(phi=phi)), (T_SPRAY, lambda s: s.set_cmd(spray=True))])
    t = log["t"]
    i0 = int(np.argmax(t >= T_SPRAY))
    flow_on = log["spray_flow"] > 0.05 * float(cfg["spray"]["flow_nominal_m3_s"])
    i1 = np.where(flow_on.any(axis=1), flow_on.shape[1] - 1 - np.argmax(flow_on[:, ::-1], axis=1), i0)
    idx = np.arange(len(t))[None, :]
    w = (idx >= i0) & (t[None, :] <= (t[i1] + 5.0)[:, None])
    alt = np.where(w, np.abs(log["h"] - h_demo), 0.0).max(axis=1)
    entered = log["mode"][:, i0 - 1] == 2
    tripped = np.isfinite(log["t_trip"])
    held = np.where(w, log["mode"] == 2, True).all(axis=1)
    ok = entered & ~tripped & held & (alt <= r4["altitude_tol_m"])
    return {"turn": turn, "entered": entered, "tripped": tripped, "reason": log["reason_final"], "R-04": ok, "alt_dev_max": alt,
            "left_in_tank_mL": 1e6 * log["v_spray"][:, -1], "xp_max": np.where(w, np.abs(log["xp"]), 0.0).max(axis=1)}, log


def batch_failure(cfg, smp, pt, rng, seed):
    n = len(smp["sigma_scale"])
    r6 = cfg["requirements"]["R-06"]
    kind = rng.integers(0, len(FAILURES), n)
    sign = np.where(rng.random(n) < 0.5, 1.0, -1.0)
    side = rng.integers(0, 2, n)
    leak_rate = rng.uniform(0.2, 1.0, n) * float(r6["leak_rate_m3_s"])
    in_cell = rng.random(n) < 0.5
    air_loop = rng.integers(0, 2, n)
    turn = rng.random(n) < 0.5
    phi = np.where(turn, np.radians(float(cfg["requirements"]["R-02"]["bank_deg"])) * np.where(rng.random(n) < 0.5, 1.0, -1.0), 0.0)
    spraying = rng.random(n) < 0.5
    sim = start(cfg, n, perturb=pt, turbulence_on=True, seed=seed, sigma_scale=smp["sigma_scale"])
    air_vol = float(r6["air_volume_m3"])

    def inject(s):
        for k in range(n):
            f = FAILURES[kind[k]]
            if f == "roll hard-over":
                s.xr_force[k] = sign[k]
            elif f == "pitch hard-over":
                s.xp_force[k] = sign[k]
            elif f == "roll stuck":
                s.roll.jam[k] = True
            elif f == "pitch stuck":
                s.pitch.jam[k] = True
            elif f == "roll cell leak":
                s.roll.leak[k, side[k]] = leak_rate[k]
            elif f == "pitch cell leak":
                s.pitch.leak[k, side[k]] = leak_rate[k]
            elif f == "air in a loop":
                (s.roll if air_loop[k] == 0 else s.pitch).set_air(air_vol, side=int(side[k]), in_cell=bool(in_cell[k]), idx=k)
            elif f == "pump stuck on":
                s.spray.stuck_on[k] = True
            elif f == "script crash":
                s.cmd.alive[k] = False
            elif f == "RC loss":
                s.cmd.failsafe[k] = True

    ev = engage(2) + [(F.T_BANK, lambda s: s.set_cmd(phi=phi)), (10.0, lambda s: s.set_cmd(spraying, spray=True)), (F.T_FAIL, inject)]
    log = sim.run(140.0, ev)
    par = ctl.controller_params(cfg)
    i_f = int(np.argmax(log["t"] >= F.T_FAIL))
    entered = log["mode"][:, i_f - 1] == 2
    rows = [F.recovery_metrics(cfg, log, k, F.T_FAIL, H0, par=par, bank_tol=10.0, hdot_tol=3.0) for k in range(n)]
    out = {"failure": np.array([FAILURES[k] for k in kind]), "turn": turn, "entered": entered,
           "R-06": np.array([bool(r["R-06"]) for r in rows]) & entered,
           "R-07_defined": np.array([r["R-07"] is not None for r in rows]) & entered,
           "R-07": np.array([bool(r["R-07"]) for r in rows]),
           "guard": np.array([r["guard"] for r in rows]), "altitude_loss_m": np.array([r["altitude_loss_m"] for r in rows]),
           "recover_time_s": np.array([r["recover_time_s"] for r in rows]), "handback_delay_s": np.array([r["handback_delay_s"] for r in rows]),
           "bank_max_deg": np.array([r["bank_max_deg"] for r in rows]), "detect_time_s": np.array([r["detect_time_s"] for r in rows]),
           "stalled": np.array([r["stalled"] for r in rows])}
    return out, log


def static_r05(cfg, pt, n, stop=None):
    """Static-margin window and lateral balance for each airframe over the corners.

    The pitch piston moves between its mechanical end stops (``pitch_loop.end_stop.fraction``, or ``stop``).  The
    fore-aft CG and neutral-point errors are those of the sample: as built, or what is left after the neutral-point
    measurement when the configuration is in the state ``np_measured`` (see sim/montecarlo.py)."""
    r5 = cfg["requirements"]["R-05"]
    mm, aero = MassModel(cfg), aero_model(cfg)
    cg_shift, xnp = np.array(pt["cg_shift"], dtype=float), np.array(pt["xnp_shift"], dtype=float)
    f_stop = sizing.pitch_stop(cfg) if stop is None else float(stop)
    fast = FastMass(mm, n, extra_mass=pt["extra_mass"], extra_pos=pt["extra_pos"], bag_error=pt["bag_error"], cg_shift=cg_shift)
    z, one = np.zeros(n), np.ones(n)
    tank = float(cfg["spray"]["tank_nominal_m3"])
    v_mid_r, v_mid_p = 0.5 * mm.roll.v_c + mm.roll.residual, 0.5 * mm.pitch.v_c + mm.pitch.residual
    x_np = aero.x_np + xnp
    sm, ycg, mass_full = [], [], None
    for xp in (-f_stop, 0.0, f_stop):
        for fill in (0.0, 1.0):
            vp_plus = v_mid_p + 0.5 * mm.pitch.v_c * xp
            vp_minus = v_mid_p - 0.5 * mm.pitch.v_c * xp
            mass, S, _ = fast.props(z, v_mid_r * one, v_mid_r * one, xp * one, vp_plus * one, vp_minus * one, fill * tank * one)
            sm.append((S[:, 0] / mass - x_np) / aero.wing.mac)
            ycg.append(S[:, 1] * float(cfg["constants"]["g"]))      # static rolling moment of the lateral offset [N m]
            if fill == 1.0 and xp == 0.0:
                mass_full = mass
    sm, m_lat = np.array(sm), np.abs(np.array(ycg)).max(axis=0)
    m_full = ctl.controller_params(cfg)["roll_moment_full"]
    share = m_lat / m_full
    ok = (sm.min(axis=0) >= r5["sm_min"] - 1e-9) & (sm.max(axis=0) <= r5["sm_max"] + 1e-9) & (share <= 1.0)
    return {"R-05": ok, "sm_min_pct": 100 * sm.min(axis=0), "sm_max_pct": 100 * sm.max(axis=0), "lateral_share": share,
            "mass_full_kg": mass_full, "cap_ok": mass_full <= float(cfg["limits"]["mass_cap_kg"]) + 1e-9}


# ---- reporting --------------------------------------------------------------------------------
def _hist(ax, x, limit, label, unit, color=None):
    x = np.asarray(x, dtype=float)
    x = x[np.isfinite(x)]
    ax.hist(x, bins=40, color=color or C["liquid"], alpha=0.8)
    ax.axvline(limit, color=C["elevon"], lw=1.2, ls="--")
    ax.set_xlabel(f"{label} [{unit}]", fontsize=8)
    ax.set_ylabel("runs", fontsize=8)
    ax.grid(alpha=0.3)
    if len(x):
        ax.set_title(f"median {np.median(x):.2f}, p95 {np.percentile(x, 95):.2f}, max {x.max():.2f}; limit {limit:g}", fontsize=8)


def sensitivities(table: dict, outputs: dict, top: int = 4, floor: float = 0.15) -> list[dict]:
    """Rank correlations of each output with the sampled parameters; values below ``floor`` are not listed
    (with 500 runs and some forty parameters they are indistinguishable from chance)."""
    rows = []
    for name, y in outputs.items():
        y = np.asarray(y, dtype=float)
        good = np.isfinite(y)
        cors = []
        for key, x in table.items():
            if np.ptp(x[good]) == 0:
                continue
            rho = stats.spearmanr(x[good], y[good]).statistic
            if abs(rho) >= floor:
                cors.append((abs(rho), rho, key))
        for _, rho, key in sorted(cors, reverse=True)[:top]:
            rows.append({"output": name, "parameter": key, "rank_correlation": float(rho)})
    return rows


def run(cfg: dict) -> dict:
    out = report.scenario_dir(NAME, cfg)
    mcfg, fl = cfg["monte_carlo"], cfg["flight"]
    n = int(mcfg["n_runs"])
    seed = int(mcfg["seed"])
    band = float(fl["v_liquid_band"])

    # ---- 1. reference-speed selection (Gate-1 decision 5) ----------------------------------------
    limit = 100.0 * float(fl["guard_trip_rate_max"])
    reps = max(1, int(np.ceil(int(mcfg["n_selection_runs"]) / n)))
    need_clear = bool(fl["v_ref_needs_r03_band_above_guard"])
    v_guard = ctl.controller_params(cfg)["v_guard"]
    sel_rows, per_v = [], {}
    for v_ref in [float(v) for v in fl["v_ref_candidates"]]:
        cv = _cfg_v(cfg, v_ref)
        acc = {key: {"entered": 0, "low": 0, "any": 0, "r2": 0, "r3": 0, "vmin": np.inf} for key in ("range", "edge")}
        for rep in range(reps):
            smp, pt = airframes(cv, n, seed=seed + 1000 * rep)
            for key in ("range", "edge"):
                res, _ = batch_turn(cv, smp, pt, np.random.default_rng(seed + 11 + 1000 * rep), seed + 1 + 1000 * rep + (500 if key == "edge" else 0),
                                    lower_edge=(key == "edge"))
                ent, a = res["entered"], acc[key]
                a["entered"] += int(ent.sum())
                a["low"] += int((res["tripped"] & (res["reason"] == 3) & ent).sum())
                a["any"] += int((res["tripped"] & ent).sum())
                a["r2"] += int(res["R-02"][ent].sum())
                a["r3"] += int(res["R-03"][ent].sum())
                a["vmin"] = min(a["vmin"], float(res["v_min"][ent].min()))
                if rep == 0 and key == "range":
                    per_v[v_ref] = (cv, smp, pt, res)
        rg, ed = acc["range"], acc["edge"]
        ok = upper(rg["low"], rg["entered"]) < limit and upper(ed["low"], ed["entered"]) < limit
        clear = v_ref - band - float(cfg["requirements"]["R-03"]["airspeed_tol"]) - v_guard
        sel_rows.append({"v_ref_mps": v_ref, "speed_range_mps": f"{v_ref - band:.1f}-{v_ref + band:.1f}",
                         "R03_band_above_guard_mps": clear,
                         "range_runs": rg["entered"], "range_airspeed_trips": rg["low"], "range_trip_pct": 100.0 * rg["low"] / max(rg["entered"], 1),
                         "range_upper_95_pct": upper(rg["low"], rg["entered"]),
                         "edge_runs": ed["entered"], "edge_airspeed_trips": ed["low"], "edge_trip_pct": 100.0 * ed["low"] / max(ed["entered"], 1),
                         "edge_upper_95_pct": upper(ed["low"], ed["entered"]),
                         "other_guard_trips": rg["any"] - rg["low"] + ed["any"] - ed["low"],
                         "R-02_pass_pct": 100.0 * rg["r2"] / max(rg["entered"], 1), "R-03_pass_pct": 100.0 * rg["r3"] / max(rg["entered"], 1),
                         "R-03_pass_pct_at_edge": 100.0 * ed["r3"] / max(ed["entered"], 1),
                         "lowest_filtered_airspeed_mps": min(rg["vmin"], ed["vmin"]), "monte_carlo_ok": bool(ok),
                         "qualifies": bool(ok and (clear >= 0.0 or not need_clear))})
    mc_only = [r["v_ref_mps"] for r in sel_rows if r["monte_carlo_ok"]]
    qualifying = [r["v_ref_mps"] for r in sel_rows if r["qualifies"]]
    v_sel = min(qualifying) if qualifying else max(r["v_ref_mps"] for r in sel_rows)
    for r in sel_rows:
        r["selected"] = bool(r["v_ref_mps"] == v_sel)
    report.write_csv(out / "v_ref_selection.csv", sel_rows)
    v_yaml = float(fl["v_ref"])
    # Gate-2 decision C: the reference speed is confirmed by the user.  The rule above is then only a check of that
    # speed (it must still qualify); the requirement batches fly the confirmed speed.
    confirmed = bool(fl.get("v_ref_confirmed", False)) and v_yaml in per_v
    v_rule = v_sel
    if confirmed:
        v_sel = v_yaml
    row_used = next(r for r in sel_rows if r["v_ref_mps"] == v_sel)
    for r in sel_rows:
        r["selected"] = bool(r["v_ref_mps"] == v_sel)
        r["lowest_by_rule"] = bool(r["v_ref_mps"] == v_rule)
    report.write_csv(out / "v_ref_selection.csv", sel_rows)
    cv, smp, pt, turn = per_v[v_sel]
    report.write_json(out / "selection.json", {"v_ref_selected": v_sel, "v_ref_yaml": v_yaml, "variant": cfg["meta"]["variant"],
                                               "a_candidate_qualifies": bool(qualifying), "guard_speed_mps": v_guard,
                                               "lowest_by_monte_carlo_alone": min(mc_only) if mc_only else None,
                                               "confirmed_by_user": confirmed, "lowest_by_rule": v_rule,
                                               "confirmed_speed_qualifies": bool(row_used["qualifies"])})

    # ---- 2. requirement batches at the selected speed ---------------------------------------------------
    step, _ = batch_step(cv, smp, pt, np.random.default_rng(seed + 12))
    spray, _ = batch_spray(cv, smp, pt, np.random.default_rng(seed + 13), seed + 2)
    fail, _ = batch_failure(cv, smp, pt, np.random.default_rng(seed + 14), seed + 3)
    r05 = static_r05(cv, pt, n)
    es = cv["pitch_loop"]["end_stop"]
    measured = es.get("state", "as_built") == "np_measured"
    tol_cg = float(mcfg["after_np_measurement"]["cg_x_m"] if measured else mcfg["cg_x_m"])
    tol_np = float(mcfg["after_np_measurement"]["x_np_m"] if measured else mcfg["x_np_m"])
    state_text = "after the neutral-point measurement" if measured else "as built (before the neutral-point measurement)"
    # ---- 3. robustness: bag up to 20 mm off ----------------------------------------------------------
    bag_r = float(mcfg["bag_error_robust_m"])
    smp_r, pt_r = airframes(cv, n, bag=bag_r)
    turn_r, _ = batch_turn(cv, smp_r, pt_r, np.random.default_rng(seed + 11), seed + 1)
    spray_r, _ = batch_spray(cv, smp_r, pt_r, np.random.default_rng(seed + 13), seed + 2)
    r05_r = static_r05(cv, pt_r, n)

    def line(req, what, ok, entered, note=""):
        e = np.asarray(entered, dtype=bool)
        d = {"requirement": req, "batch": what}
        d.update(rate(int(np.asarray(ok)[e].sum()), int(e.sum())))
        d["not_entered"] = int((~e).sum())
        d["pass_pct_of_all_runs"] = 100.0 * float(np.asarray(ok)[e].sum()) / len(e)
        d["note"] = note
        return d

    all_in = np.ones(n, dtype=bool)
    rates = [line("R-01", "bank step, still air", step["R-01"], step["entered"]),
             line("R-02", "360 deg turn, turbulence", turn["R-02"], turn["entered"]),
             line("R-03", "360 deg turn, turbulence", turn["R-03"], turn["entered"]),
             line("R-04", "whole tank sprayed, turbulence", spray["R-04"], spray["entered"]),
             line("R-05", f"static margin window and lateral balance, all corners; {state_text}", r05["R-05"], all_in,
                  f"mass model, no flight; pitch end stops at {100 * float(es['fraction']):.0f} % of the stroke, CG +-{1e3 * tol_cg:.0f} mm, "
                  f"neutral point +-{1e3 * tol_np:.0f} mm"),
             line("R-06", "one random failure per run", fail["R-06"], fail["entered"]),
             line("R-07", "failure runs in which a guard tripped or the script stopped", fail["R-07"], fail["R-07_defined"]),
             line("R-08", "full-tank mass <= cap (mass uncertainty included)", r05["cap_ok"], all_in, "D-09 ratio: see S0")]
    robust = [line("R-02", f"bag up to {1e3 * bag_r:.0f} mm off", turn_r["R-02"], turn_r["entered"]),
              line("R-03", f"bag up to {1e3 * bag_r:.0f} mm off", turn_r["R-03"], turn_r["entered"]),
              line("R-04", f"bag up to {1e3 * bag_r:.0f} mm off", spray_r["R-04"], spray_r["entered"]),
              line("R-05", f"bag up to {1e3 * bag_r:.0f} mm off", r05_r["R-05"], all_in)]
    report.write_csv(out / "pass_rates.csv", rates)
    report.write_csv(out / "pass_rates_robust.csv", robust)

    by_fail = []
    for name in FAILURES:
        m = (fail["failure"] == name) & fail["entered"]
        if not m.any():
            continue
        r7 = m & fail["R-07_defined"]
        guards = sorted({g for g in fail["guard"][m]})
        by_fail.append({"failure": name, "runs": int(m.sum()), "R-06_pass": int(fail["R-06"][m].sum()), "guards_seen": ", ".join(guards),
                        "altitude_loss_p50_m": float(np.median(fail["altitude_loss_m"][m])), "altitude_loss_max_m": float(fail["altitude_loss_m"][m].max()),
                        "recover_time_max_s": float(fail["recover_time_s"][m].max()), "bank_max_deg": float(fail["bank_max_deg"][m].max()),
                        "handback_max_s": float(np.nanmax(fail["handback_delay_s"][r7])) if r7.any() else float("nan"),
                        "R-07_pass": f"{int(fail['R-07'][r7].sum())}/{int(r7.sum())}"})
    report.write_csv(out / "failures.csv", by_fail)

    # guard trips that are not caused by an injected failure
    false_trip_rows, sat_trips, sat_runs = [], 0, 0
    for name, res in (("bank step", step), ("turn", turn), ("spray", spray)):
        ent = res["entered"]
        sat_runs += int(ent.sum())
        sat_trips += int((res["tripped"] & ent & np.isin(res["reason"], (10, 11))).sum())
        for code in np.unique(res["reason"][res["tripped"] & ent]):
            k = int((res["tripped"] & ent & (res["reason"] == code)).sum())
            false_trip_rows.append({"batch": name, "guard": ctl.GUARD_NAMES[int(code)], "runs_tripped": k, "runs_entered": int(ent.sum()),
                                    "rate_pct": 100.0 * k / max(int(ent.sum()), 1), "upper_95_pct": upper(k, int(ent.sum()))})
    if not false_trip_rows:
        false_trip_rows = [{"batch": "all", "guard": "none", "runs_tripped": 0, "runs_entered": sat_runs, "rate_pct": 0.0,
                            "upper_95_pct": upper(0, sat_runs)}]
    report.write_csv(out / "guard_trips_without_failure.csv", false_trip_rows)

    table = {k: np.asarray(v, dtype=float) for k, v in smp["table"].items()}
    table["v_cmd_turn"] = turn["v_cmd"]
    sens = sensitivities(table, {"turn: airspeed error": turn["v_err_max"], "turn: bank error after 3 s": turn["bank_err_settled"],
                                 "turn: altitude error": turn["h_err_max"], "step: settling time": step["settle_s"],
                                 "spray: altitude deviation": spray["alt_dev_max"], "static margin, lowest corner": r05["sm_min_pct"]})
    report.write_csv(out / "sensitivity.csv", sens)
    samples = [dict({"run": i}, **{k: float(v[i]) for k, v in table.items()},
                    **{"R-01": bool(step["R-01"][i]), "R-02": bool(turn["R-02"][i]), "R-03": bool(turn["R-03"][i]), "R-04": bool(spray["R-04"][i]),
                       "R-05": bool(r05["R-05"][i]), "R-06": bool(fail["R-06"][i]), "failure": str(fail["failure"][i]),
                       "entered_turn": bool(turn["entered"][i]), "overshoot": float(step["overshoot"][i]), "settle_s": float(step["settle_s"][i]),
                       "bank_err_max_deg": float(turn["bank_err_max"][i]), "airspeed_err_max_mps": float(turn["v_err_max"][i]),
                       "altitude_err_max_m": float(turn["h_err_max"][i]), "spray_altitude_dev_m": float(spray["alt_dev_max"][i]),
                       "sm_min_pct": float(r05["sm_min_pct"][i]), "sm_max_pct": float(r05["sm_max_pct"][i]),
                       "failure_altitude_loss_m": float(fail["altitude_loss_m"][i])}) for i in range(n)]
    report.write_csv(out / "samples.csv", samples)
    failing = []
    for i in np.where(step["entered"] & ~step["R-01"])[0]:
        failing.append({"batch": "bank step", "run": int(i), "what": f"overshoot {100 * step['overshoot'][i]:.1f} %, settling {step['settle_s'][i]:.2f} s, "
                        f"guard {ctl.GUARD_NAMES[int(step['reason'][i])] if step['tripped'][i] else 'none'}, speed {step['v_cmd'][i]:.2f} m/s"})
    for i in np.where(turn["entered"] & ~(turn["R-02"] & turn["R-03"]))[0]:
        failing.append({"batch": "turn", "run": int(i), "what": f"bank error {turn['bank_err_max'][i]:.2f} deg, airspeed error {turn['v_err_max'][i]:.2f} m/s, "
                        f"altitude error {turn['h_err_max'][i]:.2f} m, guard {ctl.GUARD_NAMES[int(turn['reason'][i])] if turn['tripped'][i] else 'none'}, "
                        f"speed {turn['v_cmd'][i]:.2f} m/s"})
    for i in np.where(spray["entered"] & ~spray["R-04"])[0]:
        failing.append({"batch": "spray", "run": int(i), "what": f"altitude deviation {spray['alt_dev_max'][i]:.2f} m, "
                        f"guard {ctl.GUARD_NAMES[int(spray['reason'][i])] if spray['tripped'][i] else 'none'}, turn {bool(spray['turn'][i])}"})
    for i in np.where(fail["entered"] & ~fail["R-06"])[0]:
        failing.append({"batch": "failure", "run": int(i), "what": f"{fail['failure'][i]}: altitude loss {fail['altitude_loss_m'][i]:.1f} m, recovery "
                        f"{fail['recover_time_s'][i]:.1f} s, bank max {fail['bank_max_deg'][i]:.1f} deg, guard {fail['guard'][i]}, stalled {bool(fail['stalled'][i])}"})
    report.write_csv(out / "failing_runs.csv", failing or [{"batch": "none", "run": "", "what": ""}])

    rq = cfg["requirements"]
    fig, axs = plt.subplots(3, 3, figsize=(14, 10.5))
    e = turn["entered"]
    _hist(axs[0, 0], 100 * step["overshoot"][step["entered"]], 100 * rq["R-01"]["overshoot_max"], "R-01 overshoot", "% of step")
    _hist(axs[0, 1], step["settle_s"][step["entered"]], rq["R-01"]["settle_time_s"], "R-01 settling time", "s")
    _hist(axs[0, 2], turn["bank_err_max"][e], rq["R-02"]["tolerance_deg"], "R-02 bank error in the turn", "deg")
    _hist(axs[1, 0], turn["v_err_max"][e], rq["R-03"]["airspeed_tol"], "R-03 airspeed error", "m/s")
    _hist(axs[1, 1], turn["h_err_max"][e], rq["R-03"]["altitude_tol_m"], "R-03 altitude error", "m")
    _hist(axs[1, 2], spray["alt_dev_max"][spray["entered"]], rq["R-04"]["altitude_tol_m"], "R-04 altitude deviation while spraying", "m")
    _hist(axs[2, 0], r05["sm_min_pct"], 100 * rq["R-05"]["sm_min"], "R-05 lowest static margin over the corners", "% MAC", C["green"])
    _hist(axs[2, 1], r05["sm_max_pct"], 100 * rq["R-05"]["sm_max"], "R-05 highest static margin over the corners", "% MAC", C["green"])
    _hist(axs[2, 2], fail["altitude_loss_m"][fail["entered"]], rq["R-06"]["altitude_loss_max_m"], "R-06 altitude lost after a failure", "m", C["orange"])
    fig.suptitle(f"S12 Monte Carlo, {n} airframes, v_ref = {v_sel:.1f} m/s ({cfg['meta']['variant']}); dashed = requirement limit", fontsize=11)
    fig.tight_layout()
    fig.savefig(out / "monte_carlo.png", dpi=130)
    plt.close(fig)

    target_rate = float(mcfg["pass_rate_target_pct"])
    flight_reqs = [r for r in rates if r["requirement"] in ("R-01", "R-02", "R-03", "R-04", "R-06", "R-07")]
    passed = bool(all(r["rate_pct"] >= target_rate for r in flight_reqs) and abs(v_sel - v_yaml) < 1e-9 and qualifying
                  and row_used["qualifies"])
    sm_lo, sm_hi = np.percentile(r05["sm_min_pct"], [1, 50]), np.percentile(r05["sm_max_pct"], [50, 99])
    ne_turn = int((~turn["entered"]).sum())
    md = header("S12 Monte Carlo", cfg) + [
        f"{n} airframes, seed {seed}.  Rates are observed pass rates; `lower_95_pct` is the one-sided 95 % lower confidence bound for that number of runs.", "",
        (f"**Reference speed: {v_sel:.1f} m/s, confirmed at Gate 2 (decision C)** — it {'meets' if row_used['qualifies'] else '**does not meet**'} "
         f"the rule below; the lowest candidate that meets it is {v_rule:.1f} m/s"
         + ("" if abs(v_rule - v_sel) < 1e-9 else f" (by {next(r for r in sel_rows if r['v_ref_mps'] == v_rule)['R03_band_above_guard_mps']:.2f} m/s on "
            "condition 2; the confirmed speed is kept)") if confirmed else
         f"**Reference speed: {v_sel:.1f} m/s selected**" + ("" if qualifying else " (**no candidate qualifies** — highest candidate shown)"))
        + ".  Rule: the "
        f"lowest candidate that (1) keeps the airspeed-guard trip rate of the R-02/R-03 turn below {limit:.0f} % (95 % upper confidence bound, {reps * n} "
        f"airframes per test) both (a) at random speeds within v_ref +- {band:.1f} m/s and (b) with every run at the lower edge of that range, and "
        + ("(2) keeps the whole R-03 airspeed tolerance above the guard speed at that lower edge.  " if need_clear else "(2) — not required by the YAML.  ")
        + f"Guard speed {v_guard:.2f} m/s (1.25 x stall, full tank).  Lowest candidate by the Monte Carlo test (1) alone: "
        + (f"{min(mc_only):.1f} m/s." if mc_only else "none.")
        + ("" if abs(v_sel - v_yaml) < 1e-9 else f"  **The YAML has {v_yaml:.1f} m/s — run `python tools/build_config.py --apply` and repeat all scenarios.**"), "",
        report.md_table(sel_rows, digits=3), "",
        "- `range_*`: test (a), the criterion of Gate-1 decision 5.  `edge_*`: test (b), added by the lead engineer because R-01..R-03 are stated for the whole "
        "speed range, so its lower edge must be usable too.",
        "- `R03_band_above_guard_mps` = lower edge of the speed range - R-03 airspeed tolerance - guard speed.  If negative, an aircraft at the lower edge "
        "can trip the airspeed guard while still inside the R-03 tolerance, so the two requirements would contradict each other there (condition 2, "
        "`flight.v_ref_needs_r03_band_above_guard`; a consistency rule of the lead engineer, not a Monte Carlo result).", "",
        f"## Pass rates at v_ref = {v_sel:.1f} m/s (bag within its +-{1e3 * float(mcfg['bag_error_m']):.0f} mm tolerance)", "",
        report.md_table(rates, digits=4), "",
        f"- Target used for the scenario verdict: >= {target_rate:.0f} % for the flight requirements (EST, lead engineer; the work order asks for the rates, "
        f"not for a threshold) -> **{pf(all(r['rate_pct'] >= target_rate for r in flight_reqs))}**.",
        f"- LIQUID_FULL refused by the trim check in {ne_turn} of {n} turn runs ({100 * ne_turn / n:.1f} %): these airframes have a loading error larger than the "
        "tolerance of Gate-1 decision 6 and stay in LIQUID_ROLL.",
        f"- R-05, {state_text}: pitch end stops at {100 * float(es['fraction']):.0f} % of the stroke each way; fore-aft CG uncertain by "
        f"+-{1e3 * tol_cg:.0f} mm and the neutral point by +-{1e3 * tol_np:.0f} mm (EST).  Lowest static margin over the corners: median {sm_lo[1]:.2f} %, "
        f"1st percentile {sm_lo[0]:.2f} %; highest: median {sm_hi[0]:.2f} %, 99th percentile {sm_hi[1]:.2f} % (window "
        f"{100 * rq['R-05']['sm_min']:.0f}-{100 * rq['R-05']['sm_max']:.0f} %).  The end-stop setting is the largest one for which the worst corner of "
        "these tolerances stays inside the window (Gate-2 item 10; derivation and the neutral-point measurement: S17).", "",
        f"## Robustness: bag up to {1e3 * bag_r:.0f} mm off its place", "",
        report.md_table(robust, digits=4), "",
        "## Failures (R-06, R-07)", "",
        "In turbulence the recovered state is judged with wider bands than in S8-S11 (bank within 10 deg of the command, vertical speed within 3 m/s).", "",
        report.md_table(by_fail, digits=3), "",
        "## Guard trips without an injected failure (nuisance trips, all guards on)", "",
        report.md_table(false_trip_rows, digits=3), "",
        f"Saturation guards (dwell {cfg['control']['guard']['roll_saturation_time_s']:g} s roll, {cfg['control']['guard']['pitch_saturation_time_s']:g} s "
        f"pitch): {sat_trips} trips in {sat_runs} healthy runs ({100.0 * sat_trips / max(sat_runs, 1):.2f} %, 95 % upper bound "
        f"{upper(sat_trips, sat_runs):.2f} %).", "",
        "## What drives the scatter (rank correlation, four strongest per output)", "",
        report.md_table(sens, digits=2), "",
        "## Runs that fail a flight requirement", "",
        report.md_table(failing or [{"batch": "none", "run": "", "what": ""}]), "",
        "Files: `failing_runs.csv`, `v_ref_selection.csv`, `pass_rates.csv`, `pass_rates_robust.csv`, `failures.csv`, `guard_trips_without_failure.csv`, `sensitivity.csv`, "
        "`samples.csv`, `monte_carlo.png`, `selection.json`.", ""]
    write_md(out, "s12.md", md)
    report.update_summary(NAME, cfg, (
        f"{n} airframes at v_ref {v_sel:.1f} m/s: " + ", ".join(f"{r['requirement']} {r['rate_pct']:.1f} %" for r in rates)
        + f"; LIQUID_FULL refused in {100 * ne_turn / n:.1f} %; with the bag 20 mm off: "
        + ", ".join(f"{r['requirement']} {r['rate_pct']:.1f} %" for r in robust) + "."))
    return {"passed": passed, "requirements": {}, "rates": rates, "robust": robust, "selection": sel_rows, "v_ref_selected": v_sel,
            "failures": by_fail, "nuisance_trips": false_trip_rows, "saturation_trips": {"trips": sat_trips, "runs": sat_runs},
            "not_entered_turn": ne_turn, "dir": str(out)}
