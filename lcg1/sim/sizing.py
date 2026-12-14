"""Sizing: recompute every number of work order section 3 and the CALC values
of the configuration (balance, spray capacity, tip-fin split, tail bumper, hook
station, servo and line selection, trim-check tolerance).

Nothing here is hard-coded: the work-order values used for the comparison come
from ``work_order_baseline`` in the YAML, the recomputed values from the models.
"""
from __future__ import annotations

import numpy as np
from scipy.optimize import brentq

from . import launch as launchlib
from . import trim as trimlib
from .aero import AeroModel, aero_model
from .hydraulics import LoopHydraulics, servo_from_class, size_loop
from .mass_model import MassModel
from .propulsion import Propulsion


# ---------------------------------------------------------------------------
# helpers shared with the scenarios
# ---------------------------------------------------------------------------
def nominal_fill(cfg: dict) -> float:
    return float(cfg["spray"]["tank_nominal_m3"]) / float(cfg["spray"]["tank_max_m3"])


def dyn_pressure(cfg: dict, v: float) -> float:
    return 0.5 * float(cfg["constants"]["rho_air"]) * v**2


def speed_band(cfg: dict) -> tuple[float, float]:
    """Liquid-mode speed range of R-01..R-03: v_ref +- v_liquid_band."""
    v, b = float(cfg["flight"]["v_ref"]), float(cfg["flight"]["v_liquid_band"])
    return v - b, v + b


def stall_speeds(cfg: dict, mm: MassModel | None = None) -> dict:
    """Stall speeds on the elevon-trimmed C_Lmax basis (Gate-1 decision 5) and
    the airspeed-guard threshold of section 6.3."""
    mm = mm or MassModel(cfg)
    area = mm.wing.area
    cl_max = float(cfg["aero"]["cl_max_trimmed"]) * float(cfg["aero"].get("cl_max_clean_factor", 1.0))
    full, empty = mm.properties(0, 0, 1.0).mass, mm.properties(0, 0, 0.0).mass
    v_full = trimlib.stall_speed(cfg, full, cl_max, area)
    return {"cl_max": cl_max, "v_stall_full": v_full, "v_stall_empty": trimlib.stall_speed(cfg, empty, cl_max, area),
            "v_guard": float(cfg["limits"]["guard_speed_ratio"]) * v_full, "mass_full": full, "mass_empty": empty}


def pitch_stop(cfg: dict) -> float:
    """Mechanical end-stop setting of the pitch carriage: share of the full stroke available each way (D-04)."""
    return float(cfg["pitch_loop"].get("end_stop", {}).get("fraction", 1.0))


def cg_extremes(cfg: dict, mm: MassModel, stop: float | None = None) -> dict:
    """Aft-most / forward-most CG over pitch piston (between its end stops), spray fill and the bag position tolerance."""
    tol = float(cfg["spray"]["bag"].get("position_tolerance_m", 0.0))
    f = pitch_stop(cfg) if stop is None else float(stop)
    pts = [mm.properties(0.0, xp, fs, spray_pos_error=(e, 0.0, 0.0)).cg
           for xp in (-f, f) for fs in (0.0, 1.0) for e in (-tol, tol)]
    return {"aft": min(pts, key=lambda c: c[0]), "fwd": max(pts, key=lambda c: c[0])}


def end_stop_fractions(cfg: dict, aero: AeroModel, mm: MassModel) -> dict:
    """Pitch end-stop settings that keep the static margin inside the R-05 window at the worst corner (Gate-2 item 10).

    Worst corner = pitch piston on a stop, spray tank full or empty, bag at the edge of its position tolerance, CG and
    neutral point at the edges of their tolerances with the unfavourable signs, lightest airframe of the mass tolerance
    (the liquid then moves the CG furthest).  Two tolerance sets: as built (``monte_carlo.cg_x_m`` + ``x_np_m``) and
    after the neutral-point measurement (``monte_carlo.after_np_measurement``).  The setting is rounded down to the
    adjustment step of the stops."""
    lim, mc = cfg["limits"], cfg["monte_carlo"]
    es = cfg["pitch_loop"].get("end_stop", {})
    step = float(es.get("step", 0.05))
    mac = aero.wing.mac
    m_nom = mm.properties(0, 0, 1.0).mass
    grow = float(mc["mass_kg"]) / m_nom

    def window(f: float, err_m: float) -> tuple[float, float]:
        ext = cg_extremes(cfg, mm, stop=f)
        lo, hi = aero.static_margin(ext["aft"][0]), aero.static_margin(ext["fwd"][0])
        mid, half = 0.5 * (lo + hi), 0.5 * (hi - lo) * (1.0 + grow)
        return mid - half - err_m / mac, mid + half + err_m / mac

    def largest(err_m: float) -> dict:
        best, exact = 0.0, 0.0
        for k in range(0, 2001):
            f = k / 2000.0
            lo, hi = window(f, err_m)
            if lo >= float(lim["static_margin_min"]) - 1e-12 and hi <= float(lim["static_margin_max"]) + 1e-12:
                exact = f
        best = min(np.floor(exact / step + 1e-9) * step, 1.0)
        lo, hi = window(best, err_m)
        return {"fraction": round(float(best), 4), "fraction_unrounded": float(exact), "error_m": float(err_m),
                "sm_min": float(lo), "sm_max": float(hi)}

    after = mc["after_np_measurement"]
    as_built = largest(float(mc["cg_x_m"]) + float(mc["x_np_m"]))
    measured = largest(float(after["cg_x_m"]) + float(after["x_np_m"]))
    nominal_full = window(1.0, 0.0)
    return {"as_built": as_built, "np_measured": measured, "step": step,
            "sm_per_full_travel": 0.5 * (nominal_full[1] - nominal_full[0]) / (1.0 + grow),
            "window": (float(lim["static_margin_min"]), float(lim["static_margin_max"]))}


def battery_tray(cfg: dict, mm: MassModel) -> dict:
    """What the adjustable battery tray can correct (Gate-2 item 10 b)."""
    tray = cfg["mass"]["cg_target"]["battery_tray"]
    comp = next(c for c in cfg["mass"]["components"] if c["name"] == cfg["mass"]["cg_target"]["solve_with"])
    m_b, length = float(comp["mass_kg"]), float(comp["size_m"][0])
    travel, step = float(tray["travel_m"]), float(tray["step_m"])
    m_full, m_empty = mm.properties(0, 0, 1.0).mass, mm.properties(0, 0, 0.0).mass
    x_b = float(cfg["mass"]["cg_target"]["balance_x_m"])
    front = x_b + 0.5 * length + travel
    room = float(cfg["pod"]["nose_x"]) - float(tray["nose_clearance_min_m"]) - front
    mc = cfg["monte_carlo"]
    return {"travel_m": travel, "step_m": step, "battery_mass_kg": m_b,
            "cg_shift_full_m": travel * m_b / m_full, "cg_shift_empty_m": travel * m_b / m_empty,
            "cg_step_m": step * m_b / m_full, "battery_front_max_m": front, "nose_room_m": room,
            "fits": bool(room >= -1e-9),
            "covers_np_tolerance": bool(travel * m_b / m_full >= float(mc["x_np_m"])),
            "left_for_build_trim_m": travel * m_b / m_full - float(mc["x_np_m"])}


def balance(cfg: dict, aero: AeroModel, mm: MassModel) -> dict:
    """Station of the balance component (battery) that puts the reference CG at
    the nominal static margin."""
    mp = mm.properties(0.0, 0.0, nominal_fill(cfg))
    tgt = cfg["mass"]["cg_target"]
    sm_target = float(tgt["static_margin_nominal"])
    x_target = aero.x_np + sm_target * aero.wing.mac
    comp = next(c for c in cfg["mass"]["components"] if c["name"] == tgt["solve_with"])
    x_now = float(tgt["balance_x_m"])
    x_req = x_now + (x_target - mp.cg[0]) * mp.mass / float(comp["mass_kg"])
    return {"x_cg_target": float(x_target), "x_cg_now": float(mp.cg[0]),
            "static_margin_now": aero.static_margin(mp.cg[0]), "static_margin_target": sm_target,
            "balance_component": tgt["solve_with"], "x_now": x_now, "x_required": float(x_req),
            "bag_x_now": float(cfg["spray"]["bag"]["pos_m"][0])}


def required_margin(cfg: dict, mm: MassModel | None = None) -> float:
    """Nominal margin to the mass cap that the full-tank take-off mass must keep
    (Gate-2 decision, Phase-2b rule 1): at least ``limits.mass_margin_min_kg``
    and at least ``limits.mass_margin_after_risk_min_kg`` after the identified
    mass risks.  Zero for a configuration without the capacity rule (the
    work-order record variant)."""
    if not cfg["spray"].get("capacity_rule", True):
        return 0.0
    lim = cfg["limits"]
    risk = (mm or MassModel(cfg)).risk_total()
    return max(float(lim["mass_margin_min_kg"]), float(lim["mass_margin_after_risk_min_kg"]) + risk)


def spray_capacity(cfg: dict) -> dict:
    """Largest spray tank (in steps) whose full-tank take-off mass keeps the
    required margin to the cap (Gate-1 decision 3: recover excess mass from the
    spray volume first, never exceed the cap; Gate-2 decision: margin rule of
    :func:`required_margin`)."""
    sp, lim = cfg["spray"], cfg["limits"]
    mm = MassModel(cfg)
    margin = required_margin(cfg, mm)
    rho = float(cfg["constants"]["rho_liquid"])
    dry = mm.properties(0, 0, 0.0).mass
    step, lo, hi = float(sp["tank_step_m3"]), float(sp["tank_min_m3"]), float(sp["tank_design_max_m3"])
    room = float(lim["mass_cap_kg"]) - margin - dry
    vol = min(hi, np.floor(room / rho / step + 1e-9) * step)
    feasible = bool(vol >= lo - 1e-12)
    target = float(sp.get("tank_target_m3", hi))
    return {"dry_mass_kg": dry, "room_kg": room, "capacity_m3": float(max(vol, lo)), "feasible": feasible,
            "required_margin_kg": margin, "margin_at_capacity_kg": float(lim["mass_cap_kg"]) - dry - rho * max(vol, lo),
            "margin_at_min_kg": float(lim["mass_cap_kg"]) - dry - rho * lo,
            "target_m3": target, "target_reached": bool(vol >= target - 1e-12),
            "margin_at_target_kg": float(lim["mass_cap_kg"]) - dry - rho * target}


def trim_check_tolerance(cfg: dict, aero: AeroModel, mm: MassModel) -> dict:
    """Tolerance of the LIQUID_FULL entry check (Gate-1 decision 6).

    The captured elevon trim is an in-flight measurement of where the CG is.
    Two limits, the smaller one is used:

    * static-margin reserve: the CG error that would take the static margin out
      of the R-05 window at full pitch-piston travel, expressed as elevon angle;
    * authority: ``tolerance_fraction`` of the elevon equivalent of the full
      pitch-piston travel (the rest stays available for speed control)."""
    f_nom = nominal_fill(cfg)
    v = float(cfg["flight"]["v_ref"])
    lim = cfg["limits"]
    stop = pitch_stop(cfg)
    de = {x: trimlib.trim_elevon(cfg, aero, mm.properties(0, x * stop, f_nom), v)["de"] for x in (-1.0, 0.0, 1.0)}
    authority = min(abs(de[1.0] - de[0.0]), abs(de[-1.0] - de[0.0]))
    ext = cg_extremes(cfg, mm)
    sm_aft, sm_fwd = aero.static_margin(ext["aft"][0]), aero.static_margin(ext["fwd"][0])
    reserve = min(sm_aft - float(lim["static_margin_min"]), float(lim["static_margin_max"]) - sm_fwd)
    mp = mm.properties(0, 0, f_nom)
    cl = trimlib.level_cl(cfg, mp, aero, v)
    de_per_sm = cl / abs(aero.Cmde)  # elevon [rad] per unit static-margin change at constant speed
    tol_sm = max(reserve, 0.0) * de_per_sm
    tol_auth = float(cfg["control"]["trim_check"]["tolerance_fraction"]) * authority
    # what the comparison can resolve (Gate-2 item 11): +- bounds combined root-sum-square
    eb = cfg["control"]["trim_check"]["error_budget"]
    dv = 0.5
    de_per_v = abs(trimlib.trim_elevon(cfg, aero, mp, v + dv)["de"] - trimlib.trim_elevon(cfg, aero, mp, v - dv)["de"]) / (2 * dv)
    rho_l = float(cfg["constants"]["rho_liquid"])
    d_mass = float(cfg["spray"]["logic"]["pump_calibration_error"]) * rho_l * float(cfg["spray"]["tank_nominal_m3"])
    terms = {
        "servo dead band": 0.5 * float(eb["servo_deadband_us"]) / float(eb["pwm_us_per_surface_deg"]),
        "linkage free play": 0.5 * float(eb["free_play_share_in_flight"]) * float(eb["linkage_free_play_deg"]),
        "airspeed repeatability": float(np.degrees(de_per_v)) * float(eb["airspeed_repeatability_mps"]),
        "spray volume estimate": float(np.degrees(de_per_sm * aero.static_margin(mp.cg[0]))) * d_mass / mp.mass,
        "turbulence residual": float(eb["turbulence_residual_deg"]),
    }
    rss = float(np.sqrt(sum(x * x for x in terms.values())))
    factor = float(eb["floor_factor"])
    floor = factor * rss
    design = float(np.degrees(min(tol_sm, tol_auth)))
    tol = max(design, floor)
    # largest free play for which the design tolerance still stands on its own
    others = sum(x * x for k, x in terms.items() if k != "linkage free play")
    play_bound = np.sqrt(max((design / factor) ** 2 - others, 0.0))
    play_allowed = 2.0 * play_bound / float(eb["free_play_share_in_flight"])
    return {"authority_deg": float(np.degrees(authority)), "sm_reserve": float(reserve),
            "tol_sm_deg": float(np.degrees(tol_sm)), "tol_authority_deg": float(np.degrees(tol_auth)),
            "tolerance_deg": round(tol, 2), "design_tolerance_deg": design,
            "set_by": "measurement error" if floor > design else ("static-margin reserve" if tol_sm <= tol_auth else "authority share"),
            "meaningful": bool(floor <= design + 1e-9), "error_terms_deg": terms, "error_rss_deg": rss, "floor_deg": floor,
            "free_play_allowed_deg": float(play_allowed), "resolution_deg": 1.0 / float(eb["pwm_us_per_surface_deg"]),
            "cg_error_at_tolerance_mm": tol / float(np.degrees(de_per_sm / aero.wing.mac * 1e-3)),
            "cg_resolution_mm": rss / float(np.degrees(de_per_sm / aero.wing.mac * 1e-3)),
            "de_per_mm_cg_deg": float(np.degrees(de_per_sm / aero.wing.mac * 1e-3)),
            "trim_speed_per_deg_mps": float(0.5 * v * np.radians(1.0) / (de_per_sm * aero.static_margin(mp.cg[0])))}


def solve_calc_values(cfg: dict, iterations: int = 5, size_hydraulics: bool = True) -> dict:
    """Recompute the CALC entries of the YAML for a configuration.  ``cfg`` is
    modified in place so the caller can keep working with it.

    Order: roll-loop line bore and servo class (selection rule) -> piston-face
    offset -> tip-fin split and tail-bumper depth (belly-landing rules) ->
    spray capacity (cap margin rule) -> [balance station, spray-bag station
    (= loaded CG, D-06), hook station, thrust-line height (= CG height)]
    iterated -> elevon-trimmed C_Lmax -> trim-check tolerance."""
    out: dict = {}
    rl = cfg["roll_loop"]
    if size_hydraulics and rl["lines"].get("id_candidates_m"):
        sized = size_loop(cfg, "roll_loop")
        out["roll_sizing"] = sized
        if sized["choice"] is not None:
            ch = sized["choice"]
            rl["lines"]["id_m"] = round(ch["line_id_mm"] * 1e-3, 4)
            rl["servo"]["class"] = ch["servo_class"]
            rl["servo"]["slew_time_s"] = round(ch["slew_time_s"], 2)
    area = np.pi / 4 * float(rl["syringe"]["bore_m"]) ** 2
    rl["unit"]["piston_face_offset_m"] = round(float(rl["unit"]["carriage_mass_kg"]) / (float(cfg["constants"]["rho_liquid"]) * area), 3)
    ll_on = launchlib.enabled(cfg)
    cap = None
    for _ in range(iterations):
        if ll_on:
            cfg["tip_fins"]["fraction_above"] = launchlib.solve_fin_split(cfg)
            cfg["launch_landing"]["tail_bumper"]["drop_below_skid_m"] = launchlib.solve_tail_bumper(cfg)
        if "tank_step_m3" in cfg["spray"] and cfg["spray"].get("capacity_rule", True):
            cap = spray_capacity(cfg)
            cfg["spray"]["tank_max_m3"] = round(cap["capacity_m3"], 9)
            cfg["spray"]["tank_nominal_m3"] = round(cap["capacity_m3"], 9)
        aero, mm = aero_model(cfg), MassModel(cfg)
        bal = balance(cfg, aero, mm)
        cfg["mass"]["cg_target"]["balance_x_m"] = round(bal["x_required"], 4)
        cfg["spray"]["bag"]["pos_m"][0] = round(bal["x_cg_target"], 4)
        if ll_on:
            cfg["launch_landing"]["hook"]["x_m"] = round(bal["x_cg_target"] + float(cfg["launch_landing"]["hook"]["x_ahead_of_cg_m"]), 4)
        mm = MassModel(cfg)
        mp = mm.properties(0, 0, nominal_fill(cfg))
        if cfg["propulsion"].get("thrust_through_cg", True):
            cfg["propulsion"]["thrust_pos_m"][2] = round(float(mp.cg[2]), 3)
    aero, mm = aero_model(cfg), MassModel(cfg)
    mp = mm.properties(0, 0, nominal_fill(cfg))
    cl = trimlib.trimmed_cl_max(cfg, aero, mp)
    cfg["aero"]["cl_max_trimmed"] = round(cl["CL_max_trimmed"], 2)
    stops = None
    if "end_stop" in cfg["pitch_loop"]:
        stops = end_stop_fractions(cfg, aero, mm)
        es = cfg["pitch_loop"]["end_stop"]
        es["fraction_after_np"] = stops["np_measured"]["fraction"]
        es["fraction"] = stops[es.get("state", "as_built")]["fraction"]
    out["end_stops"] = stops
    lg = cfg["spray"]["logic"]
    if "modes" in lg:
        from .spray import terminal_velocity
        k = cfg["constants"]
        lg["modes"]["low"]["agl_min_m"] = round(float(sum(float(v) for v in lg["terrain_clearance"].values())), 1)
        lg["agl_min_m"] = lg["modes"]["low"]["agl_min_m"]
        lg["agl_max_m"] = lg["modes"]["demo"]["agl_max_m"]
        lg["modes"]["dump"]["agl_min_m"] = lg["modes"]["low"]["agl_min_m"]
        lg["modes"]["dump"]["agl_max_m"] = lg["modes"]["demo"]["agl_max_m"]
        lg["drift"]["settling_speed_mps"] = round(terminal_velocity(float(lg["drift"]["design_droplet_m"]), float(k["rho_air"]),
                                                                    float(k["mu_air"]), float(k["rho_liquid"]), float(k["g"])), 2)
    tol = trim_check_tolerance(cfg, aero, mm)
    cfg["control"]["trim_check"]["tolerance_deg"] = tol["tolerance_deg"]
    out.update({"balance_x_m": cfg["mass"]["cg_target"]["balance_x_m"], "bag_x_m": cfg["spray"]["bag"]["pos_m"][0],
                "cl_max_trimmed": cfg["aero"]["cl_max_trimmed"],
                "roll_piston_face_offset_m": rl["unit"]["piston_face_offset_m"],
                "roll_line_id_m": rl["lines"]["id_m"], "roll_servo_class": rl["servo"]["class"],
                "roll_slew_time_s": rl["servo"]["slew_time_s"],
                "tank_max_m3": cfg["spray"]["tank_max_m3"], "thrust_z_m": cfg["propulsion"]["thrust_pos_m"][2],
                "fin_fraction_above": cfg["tip_fins"]["fraction_above"],
                "trim_tolerance_deg": tol["tolerance_deg"], "spray_capacity": cap, "trim_check": tol})
    return out


def roll_moment(cfg: dict, mm: MassModel) -> dict:
    """Rolling moment at 1 g from the lateral CG shift at full roll-piston travel."""
    g = float(cfg["constants"]["g"])
    cell = mm.roll.cell_moment()[1] * g
    parasitic = mm.roll.parasitic_moment()[1] * g
    analytic = float(cfg["constants"]["rho_liquid"]) * mm.roll.v_c * g * mm.roll.arm
    return {"cell_Nm": float(cell), "parasitic_Nm": float(parasitic), "total_Nm": float(cell + parasitic),
            "analytic_rho_Vc_g_arm_Nm": float(analytic), "parasitic_fraction": float(parasitic / cell),
            "pitch_coupling_kgm": float(mm.roll.parasitic_moment()[0])}


def roll_rate_steady(cfg: dict, aero: AeroModel, moment: float, v: float, cl: float = 0.4) -> float:
    """Steady roll rate [rad/s] = M / L_p."""
    wg = aero.wing
    lp = dyn_pressure(cfg, v) * wg.area * wg.span**2 / (2 * v) * abs(aero.lateral("Clp", cl))
    return moment / lp


def elevon_roll_moment(cfg: dict, aero: AeroModel, v: float, defl_deg: float, cl: float = 0.4) -> float:
    wg = aero.wing
    return dyn_pressure(cfg, v) * wg.area * wg.span * aero.lateral("Clda", cl) * np.radians(defl_deg)


def d09_check(cfg: dict, aero: AeroModel, mm: MassModel, cl_max: float) -> dict:
    """D-09: elevon roll authority vs the maximum liquid roll moment at 1.2 V_stall."""
    lim, el = cfg["limits"], cfg["wing"]["elevon"]
    mp_full = mm.properties(0.0, 0.0, 1.0)
    v_s = trimlib.stall_speed(cfg, mp_full.mass, cl_max, aero.wing.area)
    v = float(lim["d09_speed_ratio"]) * v_s
    tr = trimlib.trim_elevon(cfg, aero, mp_full, v)
    de_trim_deg = float(np.degrees(tr["de"]))
    avail = min(float(el["roll_throw_deg"]), float(el["surface_limit_deg"]) - abs(de_trim_deg))
    m_el = elevon_roll_moment(cfg, aero, v, avail, tr["CL"])
    m_liq = roll_moment(cfg, mm)["total_Nm"]
    n_max = float(lim["d09_speed_ratio"]) ** 2
    return {"v_stall": v_s, "v_eval": v, "de_trim_deg": de_trim_deg, "roll_throw_available_deg": avail,
            "elevon_moment_Nm": float(m_el), "liquid_moment_1g_Nm": m_liq, "ratio_1g": float(m_el / m_liq),
            "n_max": n_max, "ratio_at_n_max": float(m_el / (m_liq * n_max)),
            "required": float(lim["elevon_to_liquid_ratio_min"]),
            "pass": bool(m_el / m_liq >= float(lim["elevon_to_liquid_ratio_min"]))}


def enumerate_corners(cfg: dict, aero: AeroModel, mm: MassModel, bag_error_x: float = 0.0,
                      bag_error_y: float = 0.0) -> list[dict]:
    """R-05: static margin and lateral CG for every corner of the state space."""
    rows = []
    stop = pitch_stop(cfg)           # the pitch carriage cannot pass its mechanical end stops (D-04)
    for f_s in (0.0, nominal_fill(cfg), 1.0):
        for x_p in (-stop, 0.0, stop):
            for x_r in (-1.0, 0.0, 1.0):
                mp = mm.properties(x_r, x_p, f_s, spray_pos_error=(bag_error_x, bag_error_y, 0.0))
                rows.append({"f_s": f_s, "x_p": x_p, "x_r": x_r, "mass_kg": mp.mass,
                             "x_cg_mm": mp.cg[0] * 1e3, "y_cg_mm": mp.cg[1] * 1e3, "z_cg_mm": mp.cg[2] * 1e3,
                             "static_margin": aero.static_margin(mp.cg[0]),
                             "Ixx": mp.inertia[0, 0], "Iyy": mp.inertia[1, 1], "Izz": mp.inertia[2, 2],
                             "Ixz": mp.inertia[0, 2]})
    return rows


def r05_check(cfg: dict, aero: AeroModel, mm: MassModel) -> dict:
    """R-05 over all corners, without and with the spray-bag position errors."""
    lim = cfg["limits"]
    lo, hi = float(lim["static_margin_min"]), float(lim["static_margin_max"])
    out = {"sm_min_allowed": lo, "sm_max_allowed": hi, "cases": []}
    y_auth = None
    for err in [0.0] + [float(e) for e in cfg["spray"]["position_error_cases_m"]]:
        sms, y_asym = [], []
        for sx in ((0.0,) if err == 0 else (-err, err)):
            rows = enumerate_corners(cfg, aero, mm, bag_error_x=sx, bag_error_y=err)
            sms += [r["static_margin"] for r in rows]
            y_asym += [abs(r["y_cg_mm"]) for r in rows if r["x_r"] == 0.0]
            if y_auth is None:
                y_auth = min(abs(r["y_cg_mm"]) for r in rows if abs(r["x_r"]) == 1.0)
        frac = max(y_asym) / y_auth
        out["cases"].append({"bag_error_mm": err * 1e3, "sm_min": min(sms), "sm_max": max(sms),
                             "sm_pass": bool(min(sms) >= lo and max(sms) <= hi),
                             "lateral_asymmetry_mm": max(y_asym), "lateral_authority_mm": y_auth,
                             "lateral_fraction": frac,
                             "lateral_pass": bool(frac <= float(lim["lateral_asymmetry_fraction_max"]))})
    out["pass_nominal"] = out["cases"][0]["sm_pass"] and out["cases"][0]["lateral_pass"]
    return out


# ---------------------------------------------------------------------------
# main recompute
# ---------------------------------------------------------------------------
def recompute(cfg: dict) -> dict:
    wo = cfg["work_order_baseline"]
    k, lim = cfg["constants"], cfg["limits"]
    mm = MassModel(cfg)
    aero = aero_model(cfg)
    wg = aero.wing
    f_nom = nominal_fill(cfg)
    mp_nom, mp_full, mp_empty = mm.properties(0, 0, f_nom), mm.properties(0, 0, 1.0), mm.properties(0, 0, 0.0)
    v_ref = float(cfg["flight"]["v_ref"])
    v_lo, v_hi = (float(v) for v in wo["cruise_mps"])  # work-order comparison speeds
    band = speed_band(cfg)
    nom_ml, max_ml = float(cfg["spray"]["tank_nominal_m3"]) * 1e6, float(cfg["spray"]["tank_max_m3"]) * 1e6

    rows: list[dict] = []

    def row(label, unit, wo_val, calc, note=""):
        rows.append({"parameter": label, "unit": unit, "work_order": wo_val, "recomputed": calc, "note": note})

    # --- geometry ---------------------------------------------------------
    row("Span", "m", wo["span_m"], wg.span)
    row("Mean chord", "m", wo["mean_chord_m"], wg.mean_chord)
    row("Wing area", "m2", wo["area_m2"], wg.area)
    row("Mean aerodynamic chord", "m", None, wg.mac, "tapered, swept planform (work order used the mean chord)")
    row("Aspect ratio", "-", None, wg.aspect_ratio)

    # --- mass ---------------------------------------------------------------
    row(f"Take-off mass, reference fill ({nom_ml:.0f} mL spray)", "g", wo["takeoff_mass_150_kg"] * 1e3, mp_nom.mass * 1e3,
        "work-order column: 150 mL; its budget omits the liquid filling the lines")
    row(f"Take-off mass, full tank ({max_ml:.0f} mL spray)", "g", wo["takeoff_mass_200_kg"] * 1e3, mp_full.mass * 1e3,
        "work-order column: 200 mL")
    row("Mass with empty spray tank", "g", wo["empty_spray_mass_kg"] * 1e3, mp_empty.mass * 1e3)
    row("Identified mass risks (not included above)", "g", None, mm.risk_total() * 1e3,
        "; ".join(f"{n} +{r * 1e3:.0f} g" for n, r, _ in mm.risk_items()))
    row("Wing loading, reference fill", "g/dm2", wo["wing_loading_g_dm2"], mp_nom.mass * 1e3 / (wg.area * 100))

    # --- stall ---------------------------------------------------------------
    cl = trimlib.trimmed_cl_max(cfg, aero, mp_nom)
    cl_max = float(cfg["aero"]["cl_max_trimmed"])  # design value stored in the YAML
    v_s_nom = trimlib.stall_speed(cfg, mp_nom.mass, cl_max, wg.area)
    v_s_full = trimlib.stall_speed(cfg, mp_full.mass, cl_max, wg.area)
    row("C_Lmax", "-", wo["assumptions"]["cl_max"], cl["CL_max_trimmed"],
        f"elevon-trimmed (elevon {np.degrees(cl['de_at_stall']):.1f} deg at stall); clean wing {cl['CL_max_clean']:.2f}")
    row("Stall speed, reference fill", "m/s", wo["stall_mps"], v_s_nom, "trimmed C_Lmax basis")
    row("Stall speed, full tank", "m/s", None, v_s_full, "trimmed C_Lmax basis")
    row("Guard speed 1.25 V_stall, full tank", "m/s", None, float(lim["guard_speed_ratio"]) * v_s_full,
        f"liquid-mode band {band[0]:.1f}-{band[1]:.1f} m/s (v_ref {v_ref:.1f}); R-03 tolerance "
        f"+-{cfg['requirements']['R-03']['airspeed_tol']} m/s")

    # --- roll authority -----------------------------------------------------
    rm = roll_moment(cfg, mm)
    row("Roll cell arm", "m", wo["roll_cell_arm_m"], mm.roll.arm)
    row("Max liquid roll moment (cells only, 1 g)", "N.m", wo["roll_moment_max_Nm"], rm["cell_Nm"],
        "= rho V_c g arm")
    row("Max liquid roll moment incl. parasitic shift", "N.m", None, rm["total_Nm"],
        f"syringe liquid and carriage add {rm['parasitic_fraction'] * 100:+.1f} %")
    cl16, cl18 = trimlib.level_cl(cfg, mp_nom, aero, v_lo), trimlib.level_cl(cfg, mp_nom, aero, v_hi)
    throw = float(cfg["wing"]["elevon"]["roll_throw_deg"])
    row("Elevon roll derivative C_l_delta_a", "1/rad", wo["assumptions"]["cl_delta_a_per_rad"],
        aero.lateral("Clda", cl16), f"VLM ({aero.lat['backend']}) x effectiveness {aero.eta_ctl}")
    row("Roll damping C_lp", "-", wo["assumptions"]["cl_p"], aero.lateral("Clp", cl16), "VLM")
    row(f"Elevon roll moment @{v_lo:.0f} m/s", "N.m", wo["elevon_roll_moment_16_Nm"], elevon_roll_moment(cfg, aero, v_lo, throw, cl16))
    row(f"Elevon roll moment @{v_hi:.0f} m/s", "N.m", wo["elevon_roll_moment_18_Nm"], elevon_roll_moment(cfg, aero, v_hi, throw, cl18))
    p16 = roll_rate_steady(cfg, aero, rm["total_Nm"], v_lo, cl16)
    row(f"Steady liquid roll rate @{v_lo:.0f} m/s", "deg/s", wo["liquid_roll_rate_16_dps"], np.degrees(p16))
    row(f"pb/2V @{v_lo:.0f} m/s", "-", wo["liquid_pb_2v_16"], p16 * wg.span / (2 * v_lo))
    row("Time for 30 deg bank at steady rate", "s", wo["time_to_30deg_s"], np.radians(30.0) / p16)
    row(f"Liquid / elevon roll moment @{v_lo:.0f} m/s", "%", 100 * wo["roll_moment_max_Nm"] / wo["elevon_roll_moment_16_Nm"],
        100 * rm["total_Nm"] / elevon_roll_moment(cfg, aero, v_lo, throw, cl16))
    d09 = d09_check(cfg, aero, mm, cl_max)
    row("D-09 ratio elevon/liquid at 1.2 V_stall (1 g)", "-", None, d09["ratio_1g"],
        f"at {d09['v_eval']:.1f} m/s; {d09['ratio_at_n_max']:.1f} at n = {d09['n_max']:.2f}; requirement >= {d09['required']:.0f}")

    # --- roll hydraulics -----------------------------------------------------
    hr = LoopHydraulics(cfg, "roll_loop")
    c10, c07 = hr.constant_speed_case(1.0), hr.constant_speed_case(float(wo["travel_time_target_s"]))
    row("Roll syringe stroke", "mm", wo["syringe_stroke_m"] * 1e3, hr.geo.stroke * 1e3)
    row("Roll line length (each)", "m", wo["line_length_m"], hr.geo.line_len_plus)
    row("Liquid filling the roll lines", "g", 0.0,
        sum(i.mass for i in mp_nom.items if i.group == "line_fill_liquid" and i.loop == "roll_loop") * 1e3,
        "missing from the work-order budget")
    row("Carriage force, 1.0 s constant-speed stroke", "N", wo["carriage_force_1p0s_N"], c10["force_N"])
    row("Carriage force, 0.7 s constant-speed stroke", "N", wo["carriage_force_0p7s_N"], c07["force_N"])
    row("Mechanical power, 0.7 s stroke", "W", None, c07["power_W"],
        f"servo class {cfg['roll_loop']['servo']['class']} peak output {hr.servo.max_power:.1f} W")
    row("Roll servo lever arm", "mm", wo["servo_arm_m"] * 1e3, hr.arm * 1e3)
    row("Roll servo torque, 1.0 s stroke", "N.m", wo["servo_torque_Nm"], c10["torque_Nm"])
    stroke_base = hr.simulate_stroke()
    row(f"Full-travel time, servo class {cfg['roll_loop']['servo']['class']}", "s", wo["travel_time_target_s"],
        stroke_base["travel_time_s"], "servo at full effort through the lever; generic class data (TODO-VERIFY)")
    alt = {}
    for name in cfg["servo_classes"]:
        alt[name] = hr.simulate_stroke(servo_from_class(cfg, name))["travel_time_s"]
    row("Suction-side minimum absolute pressure", "kPa", None, stroke_base["p_suction_min_Pa"] / 1e3,
        f"vapour pressure {k['p_vapour_liquid'] / 1e3:.1f} kPa -> no cavitation; check tube collapse")

    # --- pitch loop -----------------------------------------------------------
    cg_fwd, cg_aft = mm.properties(0, 1, f_nom).cg[0], mm.properties(0, -1, f_nom).cg[0]
    travel = 0.5 * (cg_fwd - cg_aft)
    sm_nom = aero.static_margin(mp_nom.cg[0])
    row("Pitch-loop CG travel", "+-mm", wo["pitch_cg_travel_mm"], travel * 1e3)
    row("Pitch-loop CG travel", "+-% MAC", wo["pitch_cg_travel_pct_mac"], 100 * travel / wg.mac)
    row("Static margin, pistons centred", "% MAC", wo["static_margin_nominal_pct"], 100 * sm_nom,
        f"neutral point {aero.x_np * 1e3:+.1f} mm from ARP (wing {aero.x_np_wing * 1e3:+.1f} mm, pod estimate "
        f"{(aero.x_np - aero.x_np_wing) * 1e3:+.1f} mm)")
    row("Static margin window (pitch travel only)", "% MAC",
        f"{wo['static_margin_window_pct'][0]} .. {wo['static_margin_window_pct'][1]}",
        f"{100 * aero.static_margin(cg_aft):.1f} .. {100 * aero.static_margin(cg_fwd):.1f}")
    hp = LoopHydraulics(cfg, "pitch_loop")
    sp, sp_free = hp.simulate_stroke(), hp.simulate_stroke(slew_time=0.0)
    row(f"Pitch full-travel time, servo class {cfg['pitch_loop']['servo']['class']}", "s", None, sp["travel_time_s"],
        f"with the {hp.slew_time:.1f} s software slew limit; {sp_free['travel_time_s']:.2f} s at full effort" if hp.slew_time > 0
        else "servo at full effort")
    row("Pitch loop suction-side minimum absolute pressure", "kPa", None, sp["p_suction_min_Pa"] / 1e3,
        f"line limit {hp.p_suction_limit / 1e3:.0f} kPa; without the slew limit {sp_free['p_suction_min_Pa'] / 1e3:.0f} kPa "
        "(tube collapse / degassing risk)")

    # --- spray ------------------------------------------------------------------
    flow, vmax = float(cfg["spray"]["flow_nominal_m3_s"]), float(cfg["spray"]["tank_max_m3"])
    row(f"Spray duration, full tank ({max_ml:.0f} mL)", "s", wo["spray_duration_200_s"], vmax / flow, "work-order column: 200 mL")
    row(f"Spray track, full tank @{v_ref:.1f} m/s", "m", wo["spray_track_200_m"], v_ref * vmax / flow,
        "work-order column: 200 mL at 16 m/s")
    row(f"Deposition @{v_ref:.1f} m/s", "mL/m", wo["spray_ml_per_m"], flow * 1e6 / v_ref, "work-order column: at 16 m/s")

    # --- propulsion -----------------------------------------------------------
    prop = Propulsion(cfg)
    st = prop.static_thrust()
    w_cap = float(lim["mass_cap_kg"]) * k["g"]
    row("Static thrust (generic motor/prop model)", "N", None, st["thrust_N"],
        f"{st['battery_current_A']:.0f} A, {st['electrical_power_W']:.0f} W; TODO-VERIFY with real data")
    row("Static thrust / weight at the mass cap", "-", lim["thrust_to_weight_min"], st["thrust_N"] / w_cap,
        "requirement >= 0.6")
    tr_ref = trimlib.trim_elevon(cfg, aero, mp_nom, float(cfg["flight"]["v_ref"]))
    cr = prop.throttle_for_thrust(tr_ref["thrust_N"], tr_ref["v"])
    row(f"Cruise current @{v_ref:.1f} m/s", "A", None, cr["battery_current_A"],
        f"L/D {tr_ref['CL'] / tr_ref['CD']:.1f}; about {0.8 * prop.capacity_ah / cr['battery_current_A'] * 60:.0f} min on 80 % of the pack")

    # --- trim (open physics issue of section 3) -----------------------------------
    de_ref = tr_ref["de"]
    liq = {x: trimlib.trim_liquid(cfg, aero, mm.properties(0, x, f_nom), de_ref) for x in (-1.0, 0.0, 1.0)}
    guard_v = float(lim["guard_speed_ratio"]) * v_s_full

    def v_at(xp):
        return trimlib.trim_liquid(cfg, aero, mm.properties(0, xp, f_nom), de_ref)["v"]

    xp_guard = brentq(lambda xp: v_at(xp) - guard_v, -1.0, 1.0) if v_at(-1.0) < guard_v < v_at(1.0) else float("nan")
    wo_trim = wo["trim_issue"]
    wo_sm = [s / 100 for s in wo["static_margin_window_pct"]]
    wo_v = [float(np.sqrt(2 * wo["takeoff_mass_150_kg"] * k["g"] / (k["rho_air"] * wo["area_m2"] * wo_trim["cm0"] / s)))
            for s in wo_sm]
    row("Effective C_m0 at zero elevon (about the neutral point)", "-", wo_trim["cm0"],
        aero.Cm0 - aero.CL0 * (aero.x_np / wg.mac),
        "airfoil section moment + washout; section data are NeuralFoil estimates (TODO-VERIFY)")
    row("Trim speed range with C_m0 = 0.02 (work-order check)", "m/s",
        f"{wo_trim['trim_speed_range_mps'][0]:.0f} .. {wo_trim['trim_speed_range_mps'][1]:.0f}",
        f"{wo_v[0]:.1f} .. {wo_v[1]:.1f}", "reproduces the work-order observation")
    row(f"Elevon trim for {v_ref:.1f} m/s, pitch piston centred", "deg", None, np.degrees(de_ref),
        "trailing edge up negative; frozen at this value in LIQUID_FULL (D-08)")
    row("LIQUID_FULL trim speed, pitch piston full aft / centre / full forward", "m/s", None,
        f"{liq[-1.0]['v']:.1f} / {liq[0.0]['v']:.1f} / {liq[1.0]['v']:.1f}",
        "elevons frozen; the pitch loop moves trim speed by changing static margin")
    row("Pitch piston position where trim speed = guard speed", "-", None, xp_guard,
        "aft travel beyond this is unusable in LIQUID_FULL (guard trips first)" if np.isfinite(xp_guard)
        else "n/a: the trim speed stays above the guard speed over the whole pitch travel (no margin at full aft)")
    row("Max trim C_L in LIQUID_FULL (piston full aft)", "-", None, liq[-1.0]["CL"],
        f"below C_Lmax {cl_max:.2f}: the wing cannot be stalled statically with frozen elevons")

    # --- balance ---------------------------------------------------------------------
    bal = balance(cfg, aero, mm)

    # --- checks -----------------------------------------------------------------------
    cap = float(lim["mass_cap_kg"])
    risk = mm.risk_total()
    need = required_margin(cfg, mm)
    checks = {
        "R-08_mass": {"mass_full_kg": mp_full.mass, "cap_kg": cap, "margin_kg": cap - mp_full.mass,
                      "pass": bool(mp_full.mass <= cap), "mass_nominal_kg": mp_nom.mass,
                      "pass_nominal_fill": bool(mp_nom.mass <= cap), "risk_kg": risk,
                      "pass_with_risk": bool(mp_full.mass + risk <= cap),
                      "required_margin_kg": need, "pass_margin_rule": bool(cap - mp_full.mass >= need - 1e-9),
                      "margin_after_risk_kg": cap - mp_full.mass - risk,
                      "legal_class_pass": bool(mp_full.mass <= float(lim["legal_class_kg"]))},
        "D-09": d09,
        "R-05": r05_check(cfg, aero, mm),
        "thrust_to_weight": {"value": st["thrust_N"] / w_cap, "required": float(lim["thrust_to_weight_min"]),
                             "pass": bool(st["thrust_N"] / w_cap >= float(lim["thrust_to_weight_min"]))},
    }
    if launchlib.enabled(cfg):
        checks["belly"] = launchlib.protection_checks(cfg, mm, cl["alpha_stall"])
        checks["belly"]["drag_cd0"] = aero.extra.get("launch_CD0", 0.0)
        checks["belly"]["mass_kg"] = float(dict(mp_nom.group_masses()).get("launch_landing", 0.0))
        checks["belly"]["hook_ahead_of_cg_m"] = float(launchlib.belly_geometry(cfg).hook[0] - mp_nom.cg[0])
        checks["belly"]["elevon_at_stall_deg"] = float(np.degrees(cl["de_at_stall"]))
    if cfg["spray"].get("capacity_rule", True):
        checks["spray_capacity"] = spray_capacity(cfg)
    checks["trim_check"] = trim_check_tolerance(cfg, aero, mm)
    checks["directional"] = directional_summary(cfg, aero, mp_nom, tr_ref["CL"])
    budget = budget_table(cfg, mp_nom)
    return {"rows": rows, "checks": checks, "budget": budget, "balance": bal, "cl_max": cl,
            "servo_travel_times": alt, "trim_ref": {"de_ref_deg": float(np.degrees(de_ref)), "alpha_deg": float(np.degrees(tr_ref["alpha"])),
                                                     "CL": tr_ref["CL"], "thrust_N": tr_ref["thrust_N"]},
            "stall": {"v_stall_nominal": v_s_nom, "v_stall_full": v_s_full, "cl_max_design": cl_max,
                      "v_stall_empty": trimlib.stall_speed(cfg, mp_empty.mass, cl_max, wg.area),
                      "v_guard": float(lim["guard_speed_ratio"]) * v_s_full},
            "speed_band": band,
            "aero": aero.as_table(tr_ref["CL"]), "aero_backend": aero.lat["backend"],
            "inertia_nominal": {"Ixx": mp_nom.inertia[0, 0], "Iyy": mp_nom.inertia[1, 1], "Izz": mp_nom.inertia[2, 2],
                                "Ixz": mp_nom.inertia[0, 2]},
            "roll_moment": rm}


def directional_summary(cfg: dict, aero: AeroModel, mp, cl: float) -> dict:
    """Directional stability about the CG: wing (lattice), tip fins, pod."""
    b = aero.wing.span
    wing = aero.lat["Cnb_k0"] + aero.lat["Cnb_k1"] * cl
    cyb = aero.lateral("CYb", cl)
    total_arp = aero.lateral("Cnb", cl)
    shift = -cyb * mp.cg[0] / b  # moment transfer ARP -> CG
    return {"Cnb_wing": float(wing), "Cnb_fins": float(aero.extra.get("fin_Cnb", 0.0)), "Cnb_pod": float(aero.extra.get("pod_Cnb", 0.0)),
            "Cnb_total_arp": float(total_arp), "Cnb_total_cg": float(total_arp + shift),
            "Clb_total": float(aero.lateral("Clb", cl)), "target": float(cfg["aero"]["cn_beta_target"]), "CL": float(cl)}


def budget_table(cfg: dict, mp) -> list[dict]:
    """Recomputed mass per budget line (reference spray fill) next to the work-order budget."""
    wo = cfg["work_order_baseline"]["mass_budget_g"]
    groups = dict(mp.group_masses())
    out = []
    for name in cfg["mass"]["budget_lines"]:
        calc = groups.pop(name, 0.0) * 1e3
        note = "" if name in wo else "not in the work-order budget"
        out.append({"item": name, "work_order_g": float(wo.get(name, 0.0)), "recomputed_g": calc, "note": note})
    for name, m in groups.items():  # anything not listed (must not happen: test_config checks it)
        out.append({"item": name, "work_order_g": 0.0, "recomputed_g": m * 1e3, "note": "NOT IN mass.budget_lines"})
    out.append({"item": "TOTAL", "work_order_g": float(sum(wo.values())),
                "recomputed_g": float(sum(r["recomputed_g"] for r in out)), "note": ""})
    return out
