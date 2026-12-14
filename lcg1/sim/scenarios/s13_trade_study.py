"""S13 — trade study (work order section 5.6).

Sweeps span, roll-loop displaced volume V_c, cell arm, actuator travel time
(including Variant B, the 360-degree continuous servo of D-05) and — added by
the lead engineer — the roll line bore, under the [FIXED] mass cap D-02.

For each configuration:
  * mass, inertia and roll moment from the same mass model as everything else
    (YAML overrides, no separate bookkeeping);
  * the servo sized for the requested travel time from the hydraulic model
    (stroke simulation), its mass from the YAML servo mass model;
  * stall speed, D-09 authority ratio;
  * reduced-order bank capture (R-01 indicator) and bank hold in Dryden
    turbulence (R-02 indicator) — see sim/roll_reduced.py for the limits of
    that model.

Outputs: trade_study.csv, pareto.csv, recommended.json,
recommended_overlay.yaml, pareto.png, travel_time.png, trade_study.md.
"""
from __future__ import annotations

import copy
import itertools

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np
import yaml

from .. import report, sizing, turbulence
from .. import roll_reduced as rr
from .. import trim as trimlib
from ..aero import aero_model
from ..hydraulics import LoopHydraulics, servo_from_class
from ..mass_model import MassModel

NAME = "s13_trade_study"
ASSERTS: list[str] = []


def _override(cfg: dict, span: float, vc_ml: float, arm: float, line_id_mm: float) -> dict:
    """Configuration with the trade-study variables applied (servo mass excluded)."""
    ts = cfg["trade_study"]
    c = copy.deepcopy(cfg)
    span0 = float(cfg["wing"]["span_m"])
    vc0 = float(cfg["roll_loop"]["displaced_volume_m3"])
    c["wing"]["span_m"] = float(span)
    c["wing"]["structure_mass_kg"] = float(cfg["wing"]["structure_mass_kg"]) * (span / span0) ** (
        1.0 + float(ts["wing_mass_span_exponent"]))
    rl = c["roll_loop"]
    rl["displaced_volume_m3"] = vc_ml * 1e-6
    rl["cells"]["arm_frac"] = float(arm)
    rl["lines"]["id_m"] = line_id_mm * 1e-3
    rl["lines"]["od_m"] = line_id_mm * 1e-3 + 2.0 * float(ts["line_wall_m"])
    servo0 = float(cfg["servo_classes"][cfg["roll_loop"]["servo"]["class"]]["mass_kg"])
    scale = (vc_ml * 1e-6 / vc0) ** float(ts["roll_unit_structure_exponent"])
    structure = (float(cfg["roll_loop"]["unit"]["dry_mass_kg"]) - servo0) * scale
    rl["unit"]["dry_mass_kg"] = structure  # servo added per travel time
    rl["unit"]["carriage_mass_kg"] = float(cfg["roll_loop"]["unit"]["carriage_mass_kg"]) * scale
    area = np.pi / 4 * float(rl["syringe"]["bore_m"]) ** 2
    rl["unit"]["piston_face_offset_m"] = rl["unit"]["carriage_mass_kg"] / (float(cfg["constants"]["rho_liquid"]) * area)
    return c


def _servo_mass_curve(cfg: dict):
    """Servo mass as a function of the peak mechanical power needed.

    Piecewise-linear through the generic classes of the YAML (peak power of a
    linear torque-speed curve = stall torque x no-load speed / 4); the smallest
    class is the floor, the last segment is extrapolated.
    """
    pts = sorted((servo_from_class(cfg, name).max_power, float(c["mass_kg"])) for name, c in cfg["servo_classes"].items())
    power, mass = np.array([p for p, _ in pts]), np.array([m for _, m in pts])
    slope = (mass[-1] - mass[-2]) / (power[-1] - power[-2])

    def curve(p_needed: float) -> float:
        if p_needed > power[-1]:
            return float(mass[-1] + slope * (p_needed - power[-1]))
        return float(np.interp(p_needed, power, mass))

    return curve


def _pareto(points: np.ndarray) -> np.ndarray:
    """Boolean mask of non-dominated rows (all objectives minimised)."""
    n = len(points)
    mask = np.ones(n, dtype=bool)
    for i in range(n):
        if not mask[i]:
            continue
        dominated = np.all(points <= points[i], axis=1) & np.any(points < points[i], axis=1)
        if dominated.any():
            mask[i] = False
    return mask


def evaluate(cfg: dict) -> list[dict]:
    ts, lim, k = cfg["trade_study"], cfg["limits"], cfg["constants"]
    v_ref = float(cfg["flight"]["v_ref"])
    cap = float(lim["mass_cap_kg"])
    cl_max = float(cfg["aero"]["cl_max_trimmed"])
    w0 = np.radians(60.0) / float(ts["servo_noload_s_per_60deg"])
    torques = np.geomspace(*[float(x) for x in ts["servo_torque_range_Nm"]], 28)
    servo_mass = _servo_mass_curve(cfg)
    power_margin = float(ts["servo_power_margin"])
    vb = ts["variant_b"]
    tank_max = float(cfg["spray"]["tank_max_m3"])
    tanks = [float(t) * 1e-6 for t in ts["spray_tank_options_ml"]]
    rows: list[dict] = []
    for span, vc_ml, arm, line_id in itertools.product(ts["span_m"], ts["displaced_volume_ml"], ts["arm_frac"],
                                                        ts["line_id_mm"]):
        c = _override(cfg, span, vc_ml, arm, line_id)
        aero, mm = aero_model(c), MassModel(c)
        wg = aero.wing
        mp = {t: mm.properties(0, 0, t / tank_max) for t in tanks}
        mp_nom = mm.properties(0, 0, sizing.nominal_fill(c))
        rm = sizing.roll_moment(c, mm)
        d09 = sizing.d09_check(c, aero, mm, cl_max)
        hyd = LoopHydraulics(c, "roll_loop")
        curve = hyd.stroke_time_vs_torque(torques, w0)
        fin = np.isfinite(curve["travel_time_s"])
        risk = mm.risk_total() if ts.get("mass_risk_included", True) else 0.0
        cl_ref = trimlib.level_cl(c, mp_nom, aero, v_ref)
        q = sizing.dyn_pressure(c, v_ref)
        lp = q * wg.area * wg.span**2 / (2 * v_ref) * abs(aero.lateral("Clp", cl_ref))
        l_beta = q * wg.area * wg.span * aero.lateral("Clb", cl_ref)
        base = {"span_m": span, "vc_ml": vc_ml, "arm_frac": arm, "arm_m": mm.roll.arm, "line_id_mm": line_id,
                "line_length_m": mm.roll.line_len_plus, "roll_moment_Nm": rm["total_Nm"],
                "roll_rate_dps": float(np.degrees(rm["total_Nm"] / lp)), "d09_ratio": d09["ratio_1g"],
                "d09_ok": d09["pass"], "ixx": mp_nom.inertia[0, 0], "izz": mp_nom.inertia[2, 2], "lp": lp,
                "l_beta": l_beta, "area_m2": wg.area, "risk_g": risk * 1e3}
        cases = [("positional", float(t), 0.0) for t in ts["travel_time_s"]]
        cases.append(("variant_b", float(vb["travel_time_s"]), float(vb["rate_mismatch"])))
        cases.append(("variant_b_ideal_feedback", float(vb["travel_time_s"]), 0.0))
        for actuator, travel, mismatch in cases:
            r = dict(base, actuator=actuator, travel_time_s=travel, rate_mismatch=mismatch)
            if actuator != "positional":
                cs = hyd.constant_speed_case(travel)
                # rack pinion radius that gives the travel time at 60 % of the no-load speed
                r.update(servo_torque_Nm=float(vb["stall_torque_Nm"]), servo_power_W=float("nan"),
                         servo_mass_g=float(vb["servo_mass_kg"]) * 1e3, p_suction_min_kPa=cs["p_suction_min_Pa"] / 1e3,
                         carriage_force_N=cs["force_N"], hyd_ok=True)
                m_servo = float(vb["servo_mass_kg"])
            else:
                t_fin, tq_fin = curve["travel_time_s"][fin], torques[fin]
                if fin.any() and travel >= t_fin.min():
                    tq = float(np.exp(np.interp(travel, t_fin[::-1], np.log(tq_fin)[::-1])))
                    p_min = float(np.interp(np.log(tq), np.log(torques), curve["p_suction_min_Pa"]))
                    power = tq * w0 / 4.0
                    m_servo = servo_mass(power * power_margin)
                    r.update(servo_torque_Nm=tq, servo_power_W=power, servo_mass_g=m_servo * 1e3,
                             p_suction_min_kPa=p_min / 1e3, carriage_force_N=hyd.constant_speed_case(travel)["force_N"],
                             hyd_ok=bool(p_min >= hyd.p_suction_limit))
                else:
                    m_servo = float("nan")
                    r.update(servo_torque_Nm=float("nan"), servo_power_W=float("nan"), servo_mass_g=float("nan"),
                             p_suction_min_kPa=float("nan"), carriage_force_N=float("nan"), hyd_ok=False)
            for t in tanks:
                tag = f"{t * 1e6:.0f}"
                m = mp[t].mass + m_servo
                r[f"mass_{tag}_g"] = m * 1e3
                r[f"margin_{tag}_g"] = (cap - m - risk) * 1e3
                r[f"v_stall_{tag}"] = trimlib.stall_speed(c, m, cl_max, wg.area) if np.isfinite(m) else float("nan")
            rows.append(r)
    return rows


def _simulate(cfg: dict, rows: list[dict]) -> None:
    """Reduced-order bank capture and gust hold for every row (in place)."""
    req1, req2 = cfg["requirements"]["R-01"], cfg["requirements"]["R-02"]
    v_ref = float(cfg["flight"]["v_ref"])
    cmd = np.radians(float(req1["bank_deg"]))
    band = np.radians(float(req1["settle_band_deg"]))
    g = float(cfg["constants"]["g"])
    arr = lambda key: np.array([r[key] for r in rows], dtype=float)  # noqa: E731
    plant = rr.RollPlant(arr("ixx"), arr("lp"), arr("roll_moment_Nm"), arr("l_beta"), arr("travel_time_s"),
                         arr("rate_mismatch"))
    tuned = rr.tune_and_score(plant, cmd, band, float(req1["overshoot_max"]))
    # gust hold over one 360-degree turn at the commanded bank
    turn_time = 2 * np.pi * v_ref / (g * np.tan(cmd))
    n_steps = int(round(turn_time / rr.DT))
    seeds = int(cfg["trade_study"]["gust_seeds"])
    dp = turbulence.dryden_params(float(cfg["flight"]["turbulence_sigma_w"]), float(cfg["flight"]["turbulence_altitude_m"]))
    max_dev = np.zeros(len(rows))
    rms_dev = np.zeros(len(rows))
    spans = arr("span_m")
    for span in np.unique(spans):
        sel = np.where(spans == span)[0]
        gust = turbulence.gust_series(dp, v_ref, float(span), n_steps, rr.DT, seed=1234, n_series=seeds)
        # sideslip gust, washed out by the weathercock response (needs the fin, see aero.cn_beta_target)
        q = sizing.dyn_pressure(cfg, v_ref)
        izz = float(np.mean(arr("izz")[sel]))
        area = float(rows[sel[0]]["area_m2"])
        tau = 1.0 / np.sqrt(q * area * span * float(cfg["aero"]["cn_beta_target"]) / izz)
        a = tau / (tau + rr.DT)
        beta_raw = gust["v"] / v_ref
        beta = np.zeros_like(beta_raw)
        for i in range(1, n_steps):
            beta[:, i] = a * (beta[:, i - 1] + beta_raw[:, i] - beta_raw[:, i - 1])
        sub = rr.RollPlant(*(getattr(plant, f)[sel] for f in ("ixx", "lp", "m_max", "l_beta", "travel_time", "rate_mismatch")))
        res = rr.simulate(sub.expand(), tuned["k_phi"][sel, None], tuned["k_p"][sel, None], cmd, cmd, turn_time, band,
                          p_gust=gust["p"][None, :, :], beta_gust=beta[None, :, :])
        max_dev[sel] = res["max_dev"].max(axis=-1)
        rms_dev[sel] = np.sqrt((res["rms_dev"] ** 2).mean(axis=-1))
    for i, r in enumerate(rows):
        r["k_phi"], r["k_p"] = float(tuned["k_phi"][i]), float(tuned["k_p"][i])
        r["overshoot_pct"] = float(100 * tuned["overshoot"][i])
        r["settle_time_s"] = float(tuned["settle_time"][i])
        r["gust_max_dev_deg"] = float(np.degrees(max_dev[i]))
        r["gust_rms_deg"] = float(np.degrees(rms_dev[i]))
        r["r01_ok"] = bool(tuned["overshoot"][i] <= float(req1["overshoot_max"])
                           and tuned["settle_time"][i] <= float(req1["settle_time_s"]))
        r["gust_ok"] = bool(np.degrees(max_dev[i]) <= float(req2["tolerance_deg"]))


TRAVEL_KEYS = ("span_m", "vc_ml", "arm_frac", "line_id_mm")


def _baseline_point(cfg: dict) -> dict:
    return {"span_m": float(cfg["wing"]["span_m"]), "vc_ml": float(cfg["roll_loop"]["displaced_volume_m3"]) * 1e6,
            "arm_frac": float(cfg["roll_loop"]["cells"]["arm_frac"]),
            "line_id_mm": float(cfg["roll_loop"]["lines"]["id_m"]) * 1e3,
            "travel_time_s": float(cfg["work_order_baseline"]["travel_time_target_s"])}


def _change_key(r: dict, b: dict, tank: str):
    """Sort key for 'smallest change from the work-order baseline' (ground rule 8).

    Lexicographic, most fundamental parameter first: span (the airframe), cell
    arm (D-03 says ~70 %), displaced volume (roll authority), line bore, travel
    time; remaining ties go to the larger mass margin.
    """
    return (round(abs(r["span_m"] - b["span_m"]), 6), round(abs(r["arm_frac"] - b["arm_frac"]), 6),
            round(abs(r["vc_ml"] - b["vc_ml"]), 6), round(abs(r["line_id_mm"] - b["line_id_mm"]), 6),
            round(abs(np.log(r["travel_time_s"] / b["travel_time_s"])), 6), r["travel_time_s"], -r[f"margin_{tank}_g"])


def _classify(cfg: dict, rows: list[dict]) -> dict:
    ts = cfg["trade_study"]
    tanks = [f"{float(t):.0f}" for t in ts["spray_tank_options_ml"]]
    b = _baseline_point(cfg)
    for r in rows:
        ok = r["hyd_ok"] and r["d09_ok"] and r["r01_ok"] and r["gust_ok"]
        r["pareto"] = False
        r["recommended"] = False
        for tag in tanks:
            r[f"feasible_{tag}"] = bool(ok and r[f"margin_{tag}_g"] >= 0.0)
    positional = [r for r in rows if r["actuator"] == "positional"]
    # preferred tank: the largest option with at least one feasible positional configuration
    tank = next((t for t in tanks if any(r[f"feasible_{t}"] for r in positional)), None)
    out = {"tank_ml": tank, "n_rows": len(rows), "baseline_point": b, "per_span": {}, "n_feasible": {}}
    for tag in tanks:
        feas = [r for r in positional if r[f"feasible_{tag}"]]
        out["n_feasible"][tag] = len(feas)
        picks = []
        for span in ts["span_m"]:
            cand = [r for r in feas if r["span_m"] == span]
            if cand:
                picks.append(min(cand, key=lambda r: _change_key(r, b, tag)))
        out["per_span"][tag] = picks
    if tank is None:
        return out
    feas = [r for r in positional if r[f"feasible_{tank}"]]
    # Pareto front: roll performance (bank-capture settling time), mass, stall speed — all minimised
    pts = np.array([[r["settle_time_s"], r[f"mass_{tank}_g"], r[f"v_stall_{tank}"]] for r in feas])
    for r, m in zip(feas, _pareto(pts)):
        r["pareto"] = bool(m)
    rec = min(feas, key=lambda r: _change_key(r, b, tank))
    rec["recommended"] = True
    out.update(recommended=rec, n_pareto=int(sum(r["pareto"] for r in feas)))
    return out


def _pick_servo_class(cfg: dict, c: dict, travel: float):
    """Lightest generic servo class of the YAML that completes the stroke in time without cavitation."""
    hyd = LoopHydraulics(c, "roll_loop")
    for name in sorted(cfg["servo_classes"], key=lambda n: float(cfg["servo_classes"][n]["mass_kg"])):
        res = hyd.simulate_stroke(servo_from_class(cfg, name))
        if not res["stalled"] and res["travel_time_s"] <= travel and res["suction_ok"]:
            return name, res
    return None, None


def _r05_stage(cfg: dict, c: dict) -> tuple[dict, list[dict]]:
    """Pitch-loop authority / nominal static margin for configuration ``c``.

    A lighter aircraft moves its CG further for the same pitch liquid, so the
    static-margin window of R-05 / D-04 is re-checked here, including the
    spray-bag position errors.  Returns the smallest change that passes with
    the largest bag error, and the whole table.  ``c`` is updated in place.
    """
    ts = cfg["trade_study"]
    vc0 = float(cfg["pitch_loop"]["displaced_volume_m3"]) * 1e6
    sm0 = float(cfg["mass"]["cg_target"]["static_margin_nominal"])
    rows = []
    for vc in ts["pitch_displaced_volume_ml"]:
        for sm in ts["static_margin_nominal"]:
            cc = copy.deepcopy(c)
            cc["pitch_loop"]["displaced_volume_m3"] = float(vc) * 1e-6
            cc["mass"]["cg_target"]["static_margin_nominal"] = float(sm)
            sizing.solve_calc_values(cc)
            aero, mm = aero_model(cc), MassModel(cc)
            cases = sizing.r05_check(cc, aero, mm)["cases"]
            mp = mm.properties(0, 0, sizing.nominal_fill(cc))
            de = trimlib.trim_elevon(cc, aero, mp, v=float(cc["flight"]["v_ref"]))["de"]
            v_trim = [trimlib.trim_liquid(cc, aero, mm.properties(0, xp, sizing.nominal_fill(cc)), de)["v"] for xp in (-1, 1)]
            row = {"pitch_vc_ml": float(vc), "sm_nominal_pct": 100 * float(sm),
                   "change": abs(vc - vc0) / vc0 + abs(sm - sm0) / sm0}
            for case in cases:
                tag = f"{case['bag_error_mm']:.0f}mm"
                row[f"sm_min_pct_{tag}"], row[f"sm_max_pct_{tag}"] = 100 * case["sm_min"], 100 * case["sm_max"]
                row[f"pass_{tag}"] = bool(case["sm_pass"] and case["lateral_pass"])
            row["pass_all"] = all(bool(case["sm_pass"] and case["lateral_pass"]) for case in cases)
            row["trim_speed_aft_mps"], row["trim_speed_fwd_mps"] = min(v_trim), max(v_trim)
            row["elevon_trim_deg"] = float(np.degrees(de))
            rows.append(row)
    passing = [r for r in rows if r["pass_all"]]
    pick = min(passing, key=lambda r: r["change"]) if passing else None
    for r in rows:
        r["selected"] = r is pick
    if pick:
        c["pitch_loop"]["displaced_volume_m3"] = pick["pitch_vc_ml"] * 1e-6
        c["mass"]["cg_target"]["static_margin_nominal"] = pick["sm_nominal_pct"] / 100
    return pick, rows


def _overlay(cfg: dict, rec: dict, tank_ml: str) -> tuple[dict, dict, list[dict]]:
    """Overlay file content for the recommended configuration (CALC values included)."""
    c = _override(cfg, rec["span_m"], rec["vc_ml"], rec["arm_frac"], rec["line_id_mm"])
    ts = cfg["trade_study"]
    name, stroke = _pick_servo_class(cfg, c, rec["travel_time_s"])
    extra_classes = {}
    if name is None:  # no generic class fits: write the sized servo as its own class
        name = "roll_sized"
        extra_classes[name] = {"stall_torque_Nm": round(rec["servo_torque_Nm"], 2),
                               "noload_s_per_60deg": float(ts["servo_noload_s_per_60deg"]),
                               "mass_kg": round(rec["servo_mass_g"] / 1e3, 4)}
        c["servo_classes"].update(extra_classes)
    c["roll_loop"]["servo"]["class"] = name
    c["roll_loop"]["unit"]["dry_mass_kg"] += float(c["servo_classes"][name]["mass_kg"])
    c["spray"]["tank_max_m3"] = float(tank_ml) * 1e-6
    c["spray"]["tank_nominal_m3"] = min(float(cfg["spray"]["tank_nominal_m3"]), float(tank_ml) * 1e-6)
    pick, r05_rows = _r05_stage(cfg, c)
    calc = sizing.solve_calc_values(c)
    rl = c["roll_loop"]
    overlay = {
        "variant_meta": {"name": "gate1_recommended",
                         "description": "Configuration recommended by S13 at Gate 1 — a proposal awaiting user approval",
                         "source": "results/s13_trade_study/recommended.json"},
        "wing": {"span_m": c["wing"]["span_m"], "structure_mass_kg": round(c["wing"]["structure_mass_kg"], 4)},
        "aero": {"cl_max_trimmed": calc["cl_max_trimmed"]},
        "mass": {"cg_target": {"static_margin_nominal": round(float(c["mass"]["cg_target"]["static_margin_nominal"]), 4),
                               "balance_x_m": calc["balance_x_m"]}},
        "pitch_loop": {"displaced_volume_m3": round(float(c["pitch_loop"]["displaced_volume_m3"]), 9)},
        "roll_loop": {
            "displaced_volume_m3": round(rl["displaced_volume_m3"], 9),
            "cells": {"arm_frac": rl["cells"]["arm_frac"]},
            "lines": {"id_m": rl["lines"]["id_m"], "od_m": round(rl["lines"]["od_m"], 5)},
            "unit": {"dry_mass_kg": round(rl["unit"]["dry_mass_kg"], 4),
                     "carriage_mass_kg": round(rl["unit"]["carriage_mass_kg"], 4),
                     "piston_face_offset_m": calc["roll_piston_face_offset_m"]},
            "servo": {"class": name},
        },
        "spray": {"tank_max_m3": round(c["spray"]["tank_max_m3"], 9), "tank_nominal_m3": c["spray"]["tank_nominal_m3"],
                  "bag": {"pos_m": [calc["bag_x_m"]] + list(cfg["spray"]["bag"]["pos_m"][1:])}},
    }
    if extra_classes:
        overlay["servo_classes"] = extra_classes
    servo = {"class": name, "travel_time_s": stroke["travel_time_s"] if stroke else rec["travel_time_s"],
             "mass_g": float(c["servo_classes"][name]["mass_kg"]) * 1e3,
             "p_suction_min_kPa": stroke["p_suction_min_Pa"] / 1e3 if stroke else rec["p_suction_min_kPa"]}
    return _plain(overlay), servo, r05_rows


def _plain(obj):
    """Convert numpy scalars to plain Python types (for YAML output)."""
    if isinstance(obj, dict):
        return {k: _plain(v) for k, v in obj.items()}
    if isinstance(obj, (list, tuple)):
        return [_plain(v) for v in obj]
    if isinstance(obj, np.generic):
        return obj.item()
    return obj


def _match(rows, ref: dict, actuator: str, travel: float | None = None):
    """Row with the same geometry as ``ref`` for the given actuator (and travel time)."""
    cand = [r for r in rows if r["actuator"] == actuator and all(r[k] == ref[k] for k in TRAVEL_KEYS)]
    if travel is not None:
        cand = [r for r in cand if r["travel_time_s"] == travel]
    return cand[0]


def run(cfg: dict) -> dict:
    out = report.scenario_dir(NAME, cfg)
    rows = evaluate(cfg)
    _simulate(cfg, rows)
    info = _classify(cfg, rows)
    tank = info["tank_ml"]
    ts = cfg["trade_study"]
    cap = float(cfg["limits"]["mass_cap_kg"]) * 1e3
    report.write_csv(out / "trade_study.csv", rows)
    b = info["baseline_point"]
    base_row = _match(rows, b, "positional", b["travel_time_s"])
    vb_row = _match(rows, b, "variant_b")
    vbi_row = _match(rows, b, "variant_b_ideal_feedback")
    rec = info.get("recommended")
    ptag = tank or f"{float(ts['spray_tank_options_ml'][0]):.0f}"
    mtag, gtag, vtag, ftag = f"mass_{ptag}_g", f"margin_{ptag}_g", f"v_stall_{ptag}", f"feasible_{ptag}"
    req1, req2 = cfg["requirements"]["R-01"], cfg["requirements"]["R-02"]
    pos = [r for r in rows if r["actuator"] == "positional" and np.isfinite(r[mtag])]
    feas = [r for r in pos if r[ftag]]
    infeas = [r for r in pos if not r[ftag]]

    # ---- figure 1: roll performance vs mass vs stall speed -----------------------------------
    fig, axs = plt.subplots(1, 2, figsize=(13.5, 5.4))
    panels = (("roll_rate_dps", f"steady liquid roll rate at {cfg['flight']['v_ref']:.0f} m/s [deg/s]  (higher = more authority)"),
              ("settle_time_s", f"bank capture 0 -> {req1['bank_deg']:.0f} deg settling time [s]  (lower = better)"))
    for ax, (ykey, ylabel) in zip(axs, panels):
        ax.scatter([r[mtag] for r in infeas], [r[ykey] for r in infeas], s=8, color="#c9d1d9", label="not feasible", zorder=1)
        sc = ax.scatter([r[mtag] for r in feas], [r[ykey] for r in feas], s=24, c=[r[vtag] for r in feas], cmap="viridis",
                        edgecolor="k", linewidth=0.3, label="feasible (colour = stall speed)", zorder=3)
        par = [r for r in feas if r["pareto"]]
        ax.scatter([r[mtag] for r in par], [r[ykey] for r in par], s=80, facecolor="none", edgecolor="#d1242f", linewidth=1.2,
                   label="Pareto front (settling time, mass, stall speed)", zorder=4)
        ax.scatter([base_row[mtag]], [base_row[ykey]], marker="s", s=90, color="#d1242f", label="work-order baseline", zorder=5)
        ax.scatter([vbi_row[mtag]], [vbi_row[ykey]], marker="D", s=70, color="#9a6700",
                   label="Variant B, ideal feedback", zorder=5)
        if rec:
            ax.scatter([rec[mtag]], [rec[ykey]], marker="*", s=280, color="#1a7f37", edgecolor="k", label="recommended", zorder=6)
        ax.axvline(cap, color="k", ls="--", lw=1)
        ax.axvline(cap - base_row["risk_g"], color="k", ls=":", lw=1)
        ax.set_xlim(min(r[mtag] for r in pos) - 20, min(max(r[mtag] for r in pos), cap + 320))
        ax.set_xlabel(f"take-off mass with full {ptag} mL spray tank [g]")
        ax.set_ylabel(ylabel)
        ax.grid(alpha=0.3)
        fig.colorbar(sc, ax=ax, label="stall speed [m/s]")
    ymax = axs[0].get_ylim()[1]
    axs[0].text(cap + 3, ymax, "mass cap", rotation=90, va="top", fontsize=8)
    axs[0].text(cap - base_row["risk_g"] - 3, ymax, "cap minus identified risks", rotation=90, va="top", ha="right", fontsize=8)
    axs[1].legend(fontsize=7, loc="upper right")
    axs[0].set_title("Roll authority vs mass vs stall speed")
    axs[1].set_title("R-01 indicator (reduced-order model) vs mass vs stall speed")
    fig.tight_layout()
    fig.savefig(out / "pareto.png", dpi=130)
    plt.close(fig)

    # ---- figure 2: effect of travel time (incl. Variant B) -------------------------------------
    fig, axs = plt.subplots(1, 3, figsize=(14.5, 4.4))
    for label, ref, color in (("baseline geometry", base_row, "#d1242f"), ("recommended geometry", rec, "#1a7f37")):
        if ref is None:
            continue
        same = sorted([r for r in rows if all(r[k] == ref[k] for k in TRAVEL_KEYS)], key=lambda r: r["travel_time_s"])
        p_rows = [r for r in same if r["actuator"] == "positional"]
        for ax, key in zip(axs, ("settle_time_s", "gust_max_dev_deg", "servo_mass_g")):
            ax.plot([r["travel_time_s"] for r in p_rows], [r[key] for r in p_rows], "-o", color=color, label=label)
            top = {"settle_time_s": 6.6, "gust_max_dev_deg": 11.0}.get(key)  # off-scale values are pinned here
            for act, marker in (("variant_b_ideal_feedback", "D"), ("variant_b", "x")):
                v = [r for r in same if r["actuator"] == act][0]
                y = v[key]
                if top is not None and not (np.isfinite(y) and y < top):
                    y, marker = top, "^"
                ax.plot([v["travel_time_s"]], [y], marker, color=color, mfc="none", ms=8)
    titles = (("Bank capture 0 -> 25 deg (R-01 indicator)", "settling time [s]"),
              ("Bank hold in light turbulence, 360 deg turn (R-02 indicator)", "max bank error [deg]"),
              ("Servo mass needed", "servo mass [g]"))
    for ax, (title, yl) in zip(axs, titles):
        ax.set_xlabel("actuator end-to-end travel time [s]")
        ax.set_ylabel(yl)
        ax.set_title(title, fontsize=10)
        ax.grid(alpha=0.3)
    axs[0].axhline(float(req1["settle_time_s"]), color="k", ls=":", lw=1)
    axs[0].set_ylim(0, 7)
    axs[1].axhline(float(req2["tolerance_deg"]), color="k", ls=":", lw=1)
    axs[1].set_ylim(0, 12)
    axs[0].plot([], [], "D", color="gray", mfc="none", label="Variant B, ideal feedback")
    axs[0].plot([], [], "x", color="gray", label="Variant B, no feedback")
    axs[0].plot([], [], "^", color="gray", mfc="none", label="Variant B, no feedback: never settles / diverges")
    axs[0].legend(fontsize=7, loc="center right")
    fig.tight_layout()
    fig.savefig(out / "travel_time.png", dpi=130)
    plt.close(fig)

    # ---- report ---------------------------------------------------------------
    cols = ["span_m", "vc_ml", "arm_frac", "line_id_mm", "travel_time_s", mtag, gtag, vtag, "roll_moment_Nm",
            "roll_rate_dps", "d09_ratio", "servo_torque_Nm", "servo_mass_g", "p_suction_min_kPa", "settle_time_s",
            "overshoot_pct", "gust_max_dev_deg", ftag]
    risk_on = ts.get("mass_risk_included", True)
    gust_all = [r["gust_max_dev_deg"] for r in pos]
    md = ["# S13 trade study", "",
          f"{len(rows)} configurations: span x V_c x cell arm x line bore x actuator travel time, plus Variant B "
          "(with and without position feedback) for every geometry.", "",
          "- Mass, inertia and roll moment come from the same mass model as every other scenario (YAML overrides).",
          "- The servo for each travel time is sized with the hydraulic stroke simulation; its mass is interpolated over "
          "the generic servo classes of the YAML.",
          "- Bank capture and turbulence hold come from the reduced-order roll model (`sim/roll_reduced.py`): a screening "
          "tool. R-01/R-02 are verified with the 6-DOF model in Phase 2.",
          f"- Feasible = D-09 ratio ok, suction pressure above the line limit, R-01/R-02 indicators ok, and mass with a "
          f"full tank <= {cap:.0f} g" + (f" with the identified mass risks ({base_row['risk_g']:.0f} g) held as margin."
                                         if risk_on else "."),
          f"- Turbulence bank error over all positional configurations: {min(gust_all):.1f} to {max(gust_all):.1f} deg "
          f"(limit {req2['tolerance_deg']:.0f} deg). It depends on the coarse gain grid more than on the design, so it is "
          "used as a check, not as a ranking objective.", "",
          "## Work-order baseline and Variant B (baseline geometry)", "",
          report.md_table([base_row, vbi_row, vb_row], ["actuator"] + cols), "",
          "Variant B without feedback drifts: the piston position is only an integral of the commanded speed, and a "
          f"direction-dependent speed error of {float(ts['variant_b']['rate_mismatch']) * 100:.0f} % (estimate) accumulates "
          "until the controller no longer knows where the piston is.", ""]
    result = {"tank_ml": tank, "n_rows": len(rows), "baseline": base_row, "variant_b": vb_row,
              "variant_b_ideal_feedback": vbi_row, "n_feasible": info["n_feasible"], "per_span": info["per_span"]}
    if rec is None:
        md += ["## No feasible configuration", "",
               "No swept configuration satisfies every constraint under the mass cap for any tank option.", ""]
    else:
        report.write_csv(out / "pareto.csv", [r for r in rows if r["pareto"]])
        overlay, servo, r05_rows = _overlay(cfg, rec, tank)
        report.write_csv(out / "r05_stage.csv", r05_rows)
        r05_pick = next((r for r in r05_rows if r["selected"]), None)
        (out / "recommended_overlay.yaml").write_text(
            "# Generated by sim/scenarios/s13_trade_study.py — proposal awaiting approval (Gate 1).\n"
            "# Copy to config/variants/gate1_recommended.yaml to evaluate it with the other scenarios.\n"
            + yaml.safe_dump(overlay, sort_keys=False, allow_unicode=True), encoding="utf-8")
        result.update(recommended=rec, recommended_servo=servo, n_pareto=info["n_pareto"], r05_stage=r05_rows)
        md += [f"## Feasible set (full {tank} mL tank)", "",
               f"{info['n_feasible'][tank]} feasible positional-servo configurations, {info['n_pareto']} on the Pareto "
               "front (minimum settling time, mass, stall speed). See `pareto.png`.", "",
               "## Recommended configuration", "",
               "Rule (ground rule 8, smallest change): among feasible configurations keep, in this order, the baseline "
               "span, the baseline cell arm, the displaced volume closest to the baseline, the baseline line bore and the "
               "travel time closest to the baseline target; remaining ties go to the larger mass margin.", "",
               report.md_table([rec], cols), "",
               f"Lightest generic servo class that completes this stroke in time: `{servo['class']}` "
               f"({servo['mass_g']:.0f} g, simulated travel {servo['travel_time_s']:.2f} s, minimum suction-side pressure "
               f"{servo['p_suction_min_kPa']:.0f} kPa abs).", "",
               "### R-05 stage for the recommended configuration (pitch loop, D-04)", "",
               "Static-margin range over all piston/spray corners, without and with spray-bag position errors; "
               "trim speeds are for LIQUID_FULL with the elevons frozen at the trim for "
               f"{cfg['flight']['v_ref']:.0f} m/s.", "",
               report.md_table(r05_rows, [k for k in r05_rows[0] if k != "change"]), "",
               (f"Selected (smallest change that passes with every bag error case): pitch V_c "
                f"{r05_pick['pitch_vc_ml']:.0f} mL, nominal static margin {r05_pick['sm_nominal_pct']:.1f} % MAC."
                if r05_pick else "No pitch-loop setting in the grid passes R-05 with every bag error case."), "",
               "The table rows above are grid values; the final numbers of the recommended configuration are in "
               "`results/s00_sizing__gate1_recommended/` and `results/s01_trim_map__gate1_recommended/`.", ""]
    for tag in info["per_span"]:
        if info["per_span"][tag]:
            c2 = [c.replace(f"_{ptag}", f"_{tag}") for c in cols]
            md += [f"## Smallest-change feasible configuration for each span — full {tag} mL tank", "",
                   report.md_table(info["per_span"][tag], c2), ""]
        else:
            md += [f"## Full {tag} mL tank", "", "No feasible configuration.", ""]
    md += ["Files: `trade_study.csv` (all rows), `pareto.csv`, `recommended.json`, `recommended_overlay.yaml`, "
           "`pareto.png`, `travel_time.png`.", ""]
    (out / "trade_study.md").write_text("\n".join(md), encoding="utf-8")
    report.write_json(out / "recommended.json", result)
    if rec:
        line = (f"{len(rows)} configurations, {info['n_feasible'][tank]} feasible under the cap with a full {tank} mL tank"
                + (f" and {base_row['risk_g']:.0f} g risk margin" if risk_on else "")
                + f"; recommended span {rec['span_m']} m, V_c {rec['vc_ml']:.0f} mL, arm {rec['arm_frac'] * 100:.0f} %, line "
                f"{rec['line_id_mm']:.0f} mm, travel {rec['travel_time_s']} s -> {rec[mtag]:.0f} g, stall {rec[vtag]:.1f} m/s, "
                f"roll rate {rec['roll_rate_dps']:.0f} deg/s. Baseline: {base_row[mtag]:.0f} g (over the cap).")
    else:
        line = f"{len(rows)} configurations, none feasible under the mass cap."
    report.update_summary(NAME, cfg, line)
    return {"passed": rec is not None, "requirements": {}, "dir": str(out), **result}
