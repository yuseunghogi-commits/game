"""S14 — bungee launch and belly landing (Gate-2 decision A, Phase-2b item 4),
with the spray tank full and empty.

Launch.  Two ways of releasing the aircraft with the bungee stretched:

``ramp``  the aircraft sits in a cradle on an inclined guide rail
          (``launch_landing.ramp``) and is held back at the tail; it leaves the
          rail with speed and an upward flight path.  The run along the rail
          is a 1-DOF integration (line pull, weight, rail friction; wing lift
          on the rail ignored); the 6-DOF flight starts at the end of the rail.
``hand``  released from the hand at rest (hook ``release.height_m`` above the
          ground, attitude ``release.pitch_deg``).

The baseline controller (stand-in for ArduPlane FBWA) holds wings level and
``release.pitch_cmd_deg``; the motor stays off until ``motor.start_delay_s``
after the line has left the hook (pusher propeller behind the line), then runs
at ``motor.climb_throttle``.  ``launch_landing.method`` names the recommended
way; the other one is flown for comparison.

  * hook-position sweep  -> ``launch_landing.hook.x_ahead_of_cg_m``
  * line tension x stretch sweep -> smallest tension that meets the rules, and
    the recommended set-up (``launch_landing.bungee``) with its margin
  * disturbance cases at the recommended set-up: head wind, cross wind, bank
    and pitch error at release, weak pull, motor not starting, one elevon
    jammed at its trailing-edge-up limit, one elevon stuck at neutral

Belly landing.  Power-off approach at ``landing.approach_speed_ratio`` x stall
with the propeller folded, flare, touchdown and slide on dry and wet grass,
empty tank (after the dump before landing) and full tank, with cross wind and
without a flare.

The rules checked here are the lead engineer's design rules
(``launch_landing.rules``); there is no numbered requirement for launch and
landing.  The verdict of this scenario feeds the Gate-2 instruction "state
clearly if a safe bungee launch at this mass is marginal".

Not modelled: ground effect, the launcher's hand, rubber hysteresis and
non-linearity (linear spring), line mass and drag, uneven ground, turf
ploughing.
"""
from __future__ import annotations

import copy

from .. import launch as launchlib
from .. import sizing
from .. import trim as trimlib
from ..aero import aero_model
from ..dynamics import quat_from_euler, rotmat
from ..flight import FlightSim
from ..mass_model import MassModel
from .common import *  # noqa: F401,F403

NAME = "s14_launch_landing"
ASSERTS: list[str] = []
T_LAUNCH = 8.0
METHOD_TEXT = {"ramp": "guide-rail (ramp) release", "hand": "hand-held release"}
LOG_DT = 0.02


def _alpha_stall(cfg) -> float:
    aero, mm = aero_model(cfg), MassModel(cfg)
    return float(trimlib.trimmed_cl_max(cfg, aero, mm.properties(0, 0, sizing.nominal_fill(cfg)))["alpha_stall"])


def _heights(sim, points):
    """Heights above the ground (N,K) of body points (K,3)."""
    r = rotmat(sim.quat)
    return -(sim.pos[:, 2:3] + np.einsum("nj,kj->nk", r[:, 2, :], points))


def _stall(cfg, sim):
    st = sizing.stall_speeds(cfg)
    mass = sim.mass_props()[0]
    return st["v_stall_full"] * np.sqrt(mass / st["mass_full"]), mass


# ---------------------------------------------------------------------------
# bungee launch
# ---------------------------------------------------------------------------
def ramp_run(cfg, mass, tension, stretch, headwind):
    """1-DOF run along the guide rail, vectorised over the cases.

    The hook moves from the foot of the rail to its end; the line pulls towards
    the ground anchor.  Returns the speed along the rail at its end, the time
    taken and the anchor position (north) so that the 6-DOF run continues with
    the same line."""
    ll = cfg["launch_landing"]
    rp, bg = ll["ramp"], ll["bungee"]
    th, length, mu = np.radians(float(rp["angle_deg"])), float(rp["length_m"]), float(rp["friction"])
    h0 = float(rp["start_height_m"])
    g = float(cfg["constants"]["g"])
    slack = float(bg["rubber_length_m"]) + float(bg["line_length_m"])
    k = tension / stretch
    anchor_n = np.sqrt((slack + stretch) ** 2 - h0**2)
    e_r = np.array([np.cos(th), np.sin(th)])            # rail direction (north, up)
    n_up = np.array([-np.sin(th), np.cos(th)])          # rail normal, pointing up
    n = len(mass)
    s_pos, v, t = np.zeros(n), np.zeros(n), np.zeros(n)
    done = np.zeros(n, bool)
    dt = 5e-4
    for _ in range(int(4.0 / dt)):
        hook = np.stack([s_pos * e_r[0], h0 + s_pos * e_r[1]], axis=1)
        d = np.stack([anchor_n - hook[:, 0], -hook[:, 1]], axis=1)
        dist = np.linalg.norm(d, axis=1)
        T = k * np.maximum(dist - slack, 0.0)
        u = d / dist[:, None]
        normal = np.maximum(mass * g * np.cos(th) - T * (u @ n_up), 0.0)
        acc = (T * (u @ e_r) - mass * g * np.sin(th) - mu * normal) / mass
        v = np.where(done, v, np.maximum(v + acc * dt, 0.0))
        s_pos = np.where(done, s_pos, s_pos + v * dt)
        t = np.where(done, t, t + dt)
        done |= s_pos >= length
        if done.all():
            break
    return {"v_exit": v, "t_ramp": t, "anchor_north": anchor_n, "left_ramp": done,
            "exit_pos": np.array([length * e_r[0], h0 + length * e_r[1]]), "angle": th}


def launch(cfg, cases, alpha_stall, t_end=T_LAUNCH, keep_log=False):
    """Fly the launch for a list of case dicts.  Keys (all optional): method
    ('ramp' | 'hand'), volume, tension, stretch, headwind, crosswind, bank0,
    pitch0, motor (bool), jam (None | 'up' | 'neutral')."""
    n = len(cases)
    ll = cfg["launch_landing"]
    rel, bg, rules = ll["release"], ll["bungee"], ll["rules"]
    tank = float(cfg["spray"]["tank_max_m3"])

    def col(key, default):
        return np.array([float(c.get(key, default)) for c in cases])

    wind = np.stack([-col("headwind", 0.0), col("crosswind", 0.0), np.zeros(n)], axis=1)
    sim = FlightSim(cfg, n=n, ground=True, surface="grass_dry", wind=wind)
    vol = col("volume", tank)
    sim.spray.volume[:] = vol
    sim.ctl.spray_remaining[:] = vol
    vs, mass = _stall(cfg, sim)
    sim.wind[:] = 0.0
    sim.trim(float(ll["climb_speed_ratio"]) * vs, 30.0)   # feed-forward values of the baseline controller for the climb
    sim.wind[:] = wind
    geo = sim.belly
    method = [c.get("method", ll["method"]) for c in cases]
    on_ramp = np.array([m == "ramp" for m in method])
    tension, stretch = col("tension", bg["tension_start_n"]), col("stretch", bg["stretch_m"])
    slack = float(bg["rubber_length_m"]) + float(bg["line_length_m"])
    rr = ramp_run(cfg, mass, tension, stretch, col("headwind", 0.0))
    rp = ll["ramp"]
    th_hand = np.radians(col("pitch0", rel["pitch_deg"]))
    th_ramp = rr["angle"] + np.radians(float(rp["incidence_deg"])) + np.radians(col("pitch0", rel["pitch_deg"]) - float(rel["pitch_deg"]))
    th0, phi0 = np.where(on_ramp, th_ramp, th_hand), np.radians(col("bank0", 0.0))
    sim.quat = quat_from_euler(phi0, th0, np.zeros(n))
    r = rotmat(sim.quat)
    hook_e = np.einsum("nij,j->ni", r, geo.hook)
    h_hand = float(rel["height_m"])
    start_n = np.where(on_ramp, rr["exit_pos"][0], 0.0)
    start_h = np.where(on_ramp, rr["exit_pos"][1], h_hand)
    sim.pos = np.stack([start_n - hook_e[:, 0], -hook_e[:, 1], -start_h - hook_e[:, 2]], axis=1)
    v_e = np.stack([rr["v_exit"] * np.cos(rr["angle"]), np.zeros(n), -rr["v_exit"] * np.sin(rr["angle"])], axis=1) * on_ramp[:, None]
    sim.vb = np.einsum("nji,nj->ni", r, v_e)
    sim.om[:] = 0.0
    sim.prop.set_steady(np.zeros(n), np.zeros(n))
    sim.throttle[:] = 0.0
    sim.ctl.v_f[:] = col("headwind", 0.0) + np.where(on_ramp, rr["v_exit"], 0.0)
    sim.ctl.thr_out[:] = 0.0
    sim.ctl.i_roll[:] = 0.0
    anchor_n = np.where(on_ramp, rr["anchor_north"], np.sqrt((slack + stretch) ** 2 - h_hand**2))
    anchor = np.stack([anchor_n, np.zeros(n), np.zeros(n)], axis=1)
    t_before = np.where(on_ramp, rr["t_ramp"], 0.0)       # time spent on the rail before the 6-DOF run starts
    h0 = start_h
    sim.tow = launchlib.Bungee(anchor, np.full(n, slack), tension / stretch, geo.hook)
    sim.set_cmd(pitch_override=True, theta=np.radians(float(rel["pitch_cmd_deg"])), throttle_override=True, throttle=0.0, flying=True, phi=0.0)
    motor = np.array([bool(c.get("motor", True)) for c in cases])
    jam = [c.get("jam") for c in cases]
    limit = np.radians(float(cfg["wing"]["elevon"]["surface_limit_deg"]))
    for i, j in enumerate(jam):
        if j == "up":
            sim.el_force["de_right"][i] = -limit
        elif j == "neutral":
            sim.el_force["de_right"][i] = 0.0
    pts = np.vstack([geo.contacts] + [p[None, :] for p in launchlib.prop_points(cfg).values()])
    delay = float(ll["motor"]["start_delay_s"])
    up, roll_throw = sim.ctl.pitch_up_throw, sim.ctl.roll_throw
    rec = {"h_low": [], "sat_pitch": np.zeros(n), "sat_roll": np.zeros(n), "touched": np.zeros(n, bool), "t_touch": np.full(n, np.nan)}

    def hook(s, sens):
        start = motor & s.tow.released & (s.t >= s.tow.t_release + delay)
        s.cmd.throttle[:] = np.where(start, float(ll["motor"]["climb_throttle"]), 0.0)
        rec["h_low"].append(_heights(s, pts).min(axis=1))
        o = s.out
        rec["sat_pitch"] += s.dt_ctl * ((o.de_base <= -up + 1e-6) | (o.de_base >= s.ctl.pitch_throw - 1e-6))
        rec["sat_roll"] += s.dt_ctl * (np.abs(o.da_base) >= roll_throw - 1e-6)
        loads = getattr(s, "last_loads", None)
        if loads is not None and s.t > 0.05:
            hit = (loads.sum(axis=1) > 0.0) & ~rec["touched"]
            rec["t_touch"] = np.where(hit, s.t, rec["t_touch"])
            rec["touched"] |= hit

    log = sim.run(t_end, hooks=[hook], log_dt=LOG_DT)
    t = log["t"]
    tow = sim.tow
    t_rel = np.where(np.isnan(tow.t_release), t_end, tow.t_release)
    h_low = np.array(rec["h_low"]).T   # (N, control steps)
    t_ctl = np.arange(h_low.shape[1]) * sim.dt_ctl
    deg = np.degrees
    rows = []
    g = float(cfg["constants"]["g"])
    for i, c in enumerate(cases):
        after = t >= t_rel[i]
        k_rel = min(int(np.searchsorted(t, t_rel[i])), len(t) - 1)
        # the release is from rest: until the wing has flying speed the aircraft falls and the angle of attack is
        # whatever the attitude makes it.  The stall margin is judged from the moment the stall speed is first reached.
        flying = np.cumsum(log["v"][i] >= vs[i]) > 0
        alpha_max = float(deg(log["alpha"][i, flying]).max()) if flying.any() else float("nan")
        k_fly = int(np.argmax(flying)) if flying.any() else len(t) - 1
        v_after = log["v"][i, after]
        hl_after = h_low[i, t_ctl >= t_rel[i]]
        tt = rec["t_touch"][i]
        ok_flight = (not rec["touched"][i]) and float(np.abs(deg(log["phi"][i])).max()) < float(cfg["control"]["guard"]["bank_max_deg"])
        row = {
            "case": c.get("name", f"case {i}"), "method": method[i], "tank": "full" if vol[i] > 0.5 * tank else "empty", "mass_g": 1e3 * mass[i],
            "ramp_exit_speed_mps": float(rr["v_exit"][i]) if on_ramp[i] else float("nan"),
            "ramp_exit_speed_ratio": float(rr["v_exit"][i] / vs[i]) if on_ramp[i] else float("nan"),
            "tension_N": tension[i], "stretch_m": stretch[i], "stiffness_N_per_m": tension[i] / stretch[i],
            "stored_energy_J": 0.5 * tension[i] * stretch[i],
            "stretch_ratio": 1.0 + stretch[i] / float(bg["rubber_length_m"]),
            "initial_acceleration_g": tension[i] / (mass[i] * g),
            "hook_load_peak_N": float(tow.tension_max[i]),
            "released": bool(tow.released[i]), "release_time_s": float(t_rel[i] + t_before[i]),
            "release_speed_mps": float(log["v"][i, k_rel]), "release_speed_ratio": float(log["v"][i, k_rel] / vs[i]),
            "release_height_m": float(log["h"][i, k_rel]), "release_distance_m": float(log["north"][i, k_rel] - log["north"][i, 0] + (float(rp["length_m"]) if on_ramp[i] else 0.0)),
            "line_angle_at_release_deg": float(deg(tow.angle[i])),
            "min_speed_after_release_ratio": float(v_after.min() / vs[i]) if v_after.size else float("nan"),
            "min_height_after_release_m": float(hl_after.min()) if hl_after.size else float("nan"),
            "min_height_m": float(h_low[i].min()),
            "time_to_stall_speed_s": float(t[k_fly]), "height_lost_before_stall_speed_m": float(h_low[i, 0] - h_low[i, min(int(t[k_fly] / sim.dt_ctl), h_low.shape[1] - 1)]),
            "height_lost_max_m": float(h_low[i, 0] - h_low[i].min()),
            "alpha_max_deg": alpha_max, "alpha_margin_deg": float(deg(alpha_stall) - alpha_max),
            "pitch_max_deg": float(deg(log["theta"][i]).max()), "pitch_min_deg": float(deg(log["theta"][i]).min()),
            "bank_max_deg": float(np.abs(deg(log["phi"][i])).max()),
            "elevon_peak_deg": float(max(np.abs(deg(log["de_left"][i])).max(), np.abs(deg(log["de_right"][i])).max())),
            "pitch_channel_saturated_s": float(rec["sat_pitch"][i]), "roll_channel_saturated_s": float(rec["sat_roll"][i]),
            "height_at_end_m": float(log["h"][i, -1]), "speed_at_end_ratio": float(log["v"][i, -1] / vs[i]),
            "lateral_offset_at_end_m": float(log["east"][i, -1]), "heading_change_deg": float(deg(log["psi"][i, -1])),
            "ground_contact": bool(rec["touched"][i]), "ground_contact_time_s": float(tt),
            "flew_away": bool(ok_flight and log["h"][i, -1] > h0[i]),
        }
        row["rules_met"] = bool(
            row["flew_away"] and row["released"]
            and row["release_speed_ratio"] >= float(rules["release_speed_ratio_min"]) - 1e-9
            and row["min_height_m"] >= float(rules["ground_clearance_min_m"])
            and row["height_lost_max_m"] <= float(rules["height_loss_max_m"])
            and row["alpha_margin_deg"] >= float(rules["alpha_margin_deg"])
            and row["pitch_channel_saturated_s"] <= float(rules["elevon_saturation_time_max_s"])
            and row["initial_acceleration_g"] <= float(rules["load_factor_max"])
            and row["stretch_ratio"] <= float(bg["stretch_ratio_max"]) + 1e-9)
        rows.append(row)
    return (rows, log, sim) if keep_log else rows


def hook_sweep(cfg, alpha_stall):
    """Hook station sweep at the recommended bungee set-up, full and empty tank."""
    out = []
    for ahead in cfg["launch_landing"]["bungee"]["hook_sweep_ahead_m"]:
        c = copy.deepcopy(cfg)
        c["launch_landing"]["hook"]["x_ahead_of_cg_m"] = float(ahead)
        sizing.solve_calc_values(c, size_hydraulics=False)
        rows = launch(c, [{"name": "full tank", "volume": float(c["spray"]["tank_max_m3"])}, {"name": "empty tank", "volume": 0.0}], alpha_stall)
        for r in rows:
            out.append({"hook_ahead_of_cg_mm": 1e3 * float(ahead), **r})
    return out


def choose_hook(rows) -> float | None:
    """Station that meets the rules for both tank states with the smallest peak
    elevon deflection (worst of the two)."""
    best, best_val = None, np.inf
    for ahead in sorted({r["hook_ahead_of_cg_mm"] for r in rows}):
        pair = [r for r in rows if r["hook_ahead_of_cg_mm"] == ahead]
        if all(r["rules_met"] for r in pair):
            val = max(r["elevon_peak_deg"] for r in pair)
            if val < best_val:
                best, best_val = ahead, val
    return best


def bungee_sweep(cfg, alpha_stall):
    bg = cfg["launch_landing"]["bungee"]
    tank = float(cfg["spray"]["tank_max_m3"])
    cases = [{"name": f"{m}, {name} tank, {T:.0f} N x {s:.0f} m", "volume": v, "tension": float(T), "stretch": float(s), "method": m}
             for m in ("ramp", "hand") for name, v in (("full", tank), ("empty", 0.0)) for s in bg["stretch_sweep_m"] for T in bg["tension_sweep_n"]]
    return launch(cfg, cases, alpha_stall)


def minimum_tension(rows, stretch: float, method: str) -> float | None:
    """Smallest tension of the sweep that meets the rules for both tank states at this stretch."""
    ok = []
    for T in sorted({r["tension_N"] for r in rows}):
        pair = [r for r in rows if r["tension_N"] == T and abs(r["stretch_m"] - stretch) < 1e-9 and r["method"] == method]
        if pair and all(r["rules_met"] for r in pair):
            ok.append(T)
    return min(ok) if ok else None


def disturbance_cases(cfg):
    rel = cfg["launch_landing"]["release"]
    tank = float(cfg["spray"]["tank_max_m3"])
    T0 = float(cfg["launch_landing"]["bungee"]["tension_start_n"])
    p0 = float(rel["pitch_deg"])
    base = [("nominal, no wind", {}),
            (f"head wind {rel['headwind_mps']:g} m/s", {"headwind": float(rel["headwind_mps"])}),
            (f"tail wind {0.5 * rel['headwind_mps']:g} m/s", {"headwind": -0.5 * float(rel["headwind_mps"])}),
            (f"cross wind {rel['crosswind_mps']:g} m/s", {"crosswind": float(rel["crosswind_mps"])}),
            (f"released with {rel['bank_error_deg']:g} deg bank", {"bank0": float(rel["bank_error_deg"])}),
            (f"released {rel['pitch_error_deg']:g} deg steeper", {"pitch0": p0 + float(rel["pitch_error_deg"])}),
            (f"released {rel['pitch_error_deg']:g} deg flatter", {"pitch0": p0 - float(rel["pitch_error_deg"])}),
            (f"weak pull ({100 * rel['weak_pull_fraction']:.0f} % tension)", {"tension": float(rel["weak_pull_fraction"]) * T0}),
            ("motor does not start", {"motor": False}),
            ("right elevon jammed at its up limit", {"jam": "up"}),
            ("right elevon stuck at neutral", {"jam": "neutral"})]
    other = "hand" if cfg["launch_landing"]["method"] == "ramp" else "ramp"
    out = [{"name": f"{label}", "volume": v, "tank_label": tl, **kw} for tl, v in (("full", tank), ("empty", 0.0)) for label, kw in base]
    out += [{"name": f"other method ({other}), nominal", "volume": v, "tank_label": tl, "method": other} for tl, v in (("full", tank), ("empty", 0.0))]
    return out


# ---------------------------------------------------------------------------
# belly landing
# ---------------------------------------------------------------------------
def landing(cfg, cases, alpha_stall, keep_log=False):
    """Power-off approach, flare, touchdown and slide.  Case keys: volume,
    surface is one per call; crosswind, flare (bool), bank (deg at touchdown command)."""
    n = len(cases)
    ll = cfg["launch_landing"]
    ld, rules = ll["landing"], ll["rules"]
    surface = cases[0].get("surface", "grass_dry")
    tank = float(cfg["spray"]["tank_max_m3"])

    def col(key, default):
        return np.array([float(c.get(key, default)) for c in cases])

    wind = np.stack([np.zeros(n), col("crosswind", 0.0), np.zeros(n)], axis=1)
    sim = FlightSim(cfg, n=n, ground=True, surface=surface, wind=wind)
    vol = col("volume", 0.0)
    sim.spray.volume[:] = vol
    sim.ctl.spray_remaining[:] = vol
    vs, mass = _stall(cfg, sim)
    v_app = float(ld["approach_speed_ratio"]) * vs
    geo = sim.belly
    h_start = float(ld["start_height_m"]) + geo.z_skid
    sim.wind[:] = 0.0
    sim.trim(v_app, h_start)
    sim.wind[:] = wind
    th_level = sim.ctl.theta_ff.copy()                  # level-flight attitude at the approach speed
    glide = np.radians(float(ld["approach_glide_deg"]))
    flare_h, th_flare = float(ld["flare_height_m"]), np.radians(float(ld["flare_attitude_deg"]))
    do_flare = np.array([bool(c.get("flare", True)) for c in cases])
    sim.set_cmd(pitch_override=True, theta=th_level - glide, throttle_override=True, throttle=0.0, flying=True, phi=0.0)
    pts = np.vstack([geo.contacts] + [p[None, :] for p in launchlib.prop_points(cfg).values()])
    names = list(geo.names) + list(launchlib.prop_points(cfg))
    i_prop = names.index("folded_low") if "folded_low" in names else names.index("disc_bottom")
    st = {"down": np.zeros(n, bool), "t_td": np.full(n, np.nan), "x_td": np.full(n, np.nan), "v_td": np.full(n, np.nan),
          "gs_td": np.full(n, np.nan), "sink_td": np.full(n, np.nan), "theta_td": np.full(n, np.nan), "phi_td": np.full(n, np.nan),
          "stopped": np.zeros(n, bool), "x_stop": np.full(n, np.nan), "t_stop": np.full(n, np.nan), "y_td": np.full(n, np.nan),
          "y_stop": np.full(n, np.nan), "load_max": np.zeros(n), "tip_load_max": np.zeros(n), "prop_min": np.full(n, np.inf),
          "decel_max": np.zeros(n), "gs_prev": None, "theta_min_after": np.full(n, np.inf), "alpha_max": np.zeros(n),
          "first": [""] * n}

    def hook(s, sens):
        h = _heights(s, pts)
        belly_h = h[:, :6].min(axis=1)
        # approach: hold the speed with pitch on a power-off glide; flare: raise the attitude as the height runs out
        th_app = th_level - glide + 0.03 * (sens.v - v_app)
        frac = np.clip(1.0 - belly_h / flare_h, 0.0, 1.0)
        th_cmd = np.where(do_flare & (belly_h < flare_h), th_app + frac * (th_flare - th_app), th_app)
        loads = getattr(s, "last_loads", None)
        if loads is not None:
            hit = (loads.sum(axis=1) > 0.0) & ~st["down"]
            for key, val in (("t_td", s.t), ("x_td", s.pos[:, 0]), ("y_td", s.pos[:, 1]), ("v_td", sens.v), ("gs_td", sens.gs),
                             ("sink_td", -sens.h_dot), ("theta_td", sens.theta), ("phi_td", sens.phi)):
                st[key] = np.where(hit, val, st[key])
            for i in np.flatnonzero(hit):
                st["first"][i] = geo.names[int(np.argmax(loads[i]))]
            st["down"] |= hit
            st["load_max"] = np.maximum(st["load_max"], loads.sum(axis=1))
            st["tip_load_max"] = np.maximum(st["tip_load_max"], loads[:, 6:].max(axis=1))
        st["alpha_max"] = np.where(~st["down"], np.maximum(st["alpha_max"], np.arctan2(sens.v_air[:, 2], np.maximum(sens.v_air[:, 0], 1.0))),
                                   st["alpha_max"])
        st["prop_min"] = np.minimum(st["prop_min"], h[:, i_prop])
        if st["gs_prev"] is not None:
            st["decel_max"] = np.where(st["down"], np.maximum(st["decel_max"], (st["gs_prev"] - sens.gs) / s.dt_ctl), st["decel_max"])
        st["gs_prev"] = sens.gs.copy()
        stop = st["down"] & (sens.gs < 0.3) & ~st["stopped"]
        st["x_stop"] = np.where(stop, s.pos[:, 0], st["x_stop"])
        st["y_stop"] = np.where(stop, s.pos[:, 1], st["y_stop"])
        st["t_stop"] = np.where(stop, s.t, st["t_stop"])
        st["stopped"] |= stop
        st["theta_min_after"] = np.where(st["down"], np.minimum(st["theta_min_after"], sens.theta), st["theta_min_after"])
        s.cmd.theta[:] = np.where(st["down"], 0.0, th_cmd)
        s.cmd.on_ground[:] = st["down"]

    log = sim.run(float(ld["sim_time_s"]), hooks=[hook], log_dt=LOG_DT)
    g = float(cfg["constants"]["g"])
    deg = np.degrees
    rows = []
    for i, c in enumerate(cases):
        slide = float(st["x_stop"][i] - st["x_td"][i])
        row = {
            "case": c.get("name", f"case {i}"), "surface": surface, "tank": "full" if vol[i] > 0.5 * tank else "empty", "mass_g": 1e3 * mass[i],
            "stall_speed_mps": float(vs[i]), "approach_speed_mps": float(v_app[i]),
            "touched_down": bool(st["down"][i]), "stopped": bool(st["stopped"][i]),
            "touchdown_airspeed_mps": float(st["v_td"][i]), "touchdown_speed_ratio": float(st["v_td"][i] / vs[i]),
            "touchdown_ground_speed_mps": float(st["gs_td"][i]), "sink_rate_at_touchdown_mps": float(st["sink_td"][i]),
            "touchdown_attitude_deg": float(deg(st["theta_td"][i])), "touchdown_bank_deg": float(deg(st["phi_td"][i])),
            "alpha_max_before_touchdown_deg": float(deg(st["alpha_max"][i])),
            "alpha_margin_deg": float(deg(alpha_stall - st["alpha_max"][i])),
            "first_contact": st["first"][i], "contact_load_max_over_weight": float(st["load_max"][i] / (mass[i] * g)),
            "tip_load_max_N": float(st["tip_load_max"][i]), "propeller_min_height_mm": float(1e3 * st["prop_min"][i]),
            "slide_distance_m": slide, "slide_time_s": float(st["t_stop"][i] - st["t_td"][i]),
            "deceleration_max_g": float(st["decel_max"][i] / g),
            "lateral_drift_m": float(st["y_stop"][i] - st["y_td"][i]), "heading_change_deg": float(deg(log["psi"][i, -1])),
            "pitch_min_after_touchdown_deg": float(deg(st["theta_min_after"][i])),
            "friction_coefficient": float(ll["skid_friction"][surface]),
        }
        row["rules_met"] = bool(row["touched_down"] and row["stopped"] and row["sink_rate_at_touchdown_mps"] <= float(rules["touchdown_sink_max_mps"])
                                and row["slide_distance_m"] <= float(rules["slide_distance_max_m"]) and row["propeller_min_height_mm"] > 0.0
                                and row["alpha_margin_deg"] > 0.0)
        rows.append(row)
    return (rows, log, sim) if keep_log else rows


def landing_cases(cfg, surface):
    tank = float(cfg["spray"]["tank_max_m3"])
    cw = float(cfg["launch_landing"]["release"]["crosswind_mps"])
    out = []
    for tl, v in (("empty tank (after the dump)", 0.0), ("full tank (dump not possible)", tank)):
        out.append({"name": f"{tl}", "volume": v, "surface": surface})
        out.append({"name": f"{tl}, cross wind {cw:g} m/s", "volume": v, "surface": surface, "crosswind": cw})
        out.append({"name": f"{tl}, no flare", "volume": v, "surface": surface, "flare": False})
    return out


# ---------------------------------------------------------------------------
def run(cfg: dict) -> dict:
    out = report.scenario_dir(NAME, cfg)
    ll = cfg["launch_landing"]
    bg, rules, rel = ll["bungee"], ll["rules"], ll["release"]
    a_stall = _alpha_stall(cfg)
    st = sizing.stall_speeds(cfg)
    aero, mm = aero_model(cfg), MassModel(cfg)

    # --- 1. hook station -------------------------------------------------
    hrows = hook_sweep(cfg, a_stall)
    report.write_csv(out / "hook_sweep.csv", hrows)
    hook_pick = choose_hook(hrows)
    hook_now = 1e3 * float(ll["hook"]["x_ahead_of_cg_m"])

    # --- 2. line tension and stretch ---------------------------------------
    srows = bungee_sweep(cfg, a_stall)
    report.write_csv(out / "bungee_sweep.csv", srows)
    stretch_now, tension_now = float(bg["stretch_m"]), float(bg["tension_start_n"])
    method = ll["method"]
    other = "hand" if method == "ramp" else "ramp"
    t_min = minimum_tension(srows, stretch_now, method)
    t_min_other = minimum_tension(srows, stretch_now, other)
    margin = tension_now / t_min if t_min else float("nan")

    # --- 3. recommended set-up with disturbances -----------------------------
    dcases = disturbance_cases(cfg)
    drows, dlog, dsim = launch(cfg, dcases, a_stall, keep_log=True)
    for r, c in zip(drows, dcases):
        r["tank"] = c["tank_label"]
    report.write_csv(out / "launch_cases.csv", drows)
    nominal = [r for r in drows if r["case"].startswith("nominal")]
    informative = ("motor does not start", "right elevon jammed", "right elevon stuck", "other method")
    design = [r for r in drows if not r["case"].startswith(informative)]
    fail_cases = [r for r in drows if r["case"].startswith(informative[:3])]
    other_rows = [r for r in drows if r["case"].startswith("other method")]
    hook_load = max(r["hook_load_peak_N"] for r in drows)
    hook_design = float(ll["hook"]["design_load_factor"]) * hook_load

    # --- 4. belly landing -------------------------------------------------------
    lrows, llog = [], None
    for surface in ll["skid_friction"]:
        res = landing(cfg, landing_cases(cfg, surface), a_stall, keep_log=(surface == "grass_dry"))
        if surface == "grass_dry":
            rows, llog, _ = res
        else:
            rows = res
        lrows += rows
    report.write_csv(out / "landing_cases.csv", lrows)
    land_main = [r for r in lrows if "no flare" not in r["case"]]
    land_hard = [r for r in lrows if "no flare" in r["case"]]

    # --- verdict -----------------------------------------------------------------
    belly = launchlib.protection_checks(cfg, mm, a_stall)
    checks = {
        "hook_station_meets_rules": bool(hook_pick is not None),
        "hook_station_is_the_chosen_one": bool(hook_pick is not None and abs(hook_pick - hook_now) < 1e-6),
        "nominal_launch_meets_rules": bool(all(r["rules_met"] for r in nominal)),
        "tension_margin": bool(t_min is not None and margin >= float(rules["tension_margin"]) - 1e-9),
        "disturbed_launches_fly_away": bool(all(r["flew_away"] for r in design)),
        "disturbed_launches_keep_height": bool(all(r["min_height_m"] >= float(rules["ground_clearance_min_m"]) for r in design)),
        "landing_rules": bool(all(r["rules_met"] for r in land_main)),
        "belly_protection": bool(belly["pass"]),
    }
    launch_ok = all(checks[k] for k in ("hook_station_meets_rules", "nominal_launch_meets_rules", "tension_margin", "disturbed_launches_fly_away",
                                        "disturbed_launches_keep_height"))
    marginal = not launch_ok
    other_ok = bool(other_rows and all(r["rules_met"] for r in other_rows)
                    and t_min_other is not None and tension_now / t_min_other >= float(rules["tension_margin"]) - 1e-9)
    passed = bool(all(checks.values()))

    # --- figures -----------------------------------------------------------------
    t = dlog["t"]
    i_full = next(i for i, c in enumerate(dcases) if c["name"].startswith("nominal") and c["tank_label"] == "full")
    i_empty = next(i for i, c in enumerate(dcases) if c["name"].startswith("nominal") and c["tank_label"] == "empty")
    i_weak = next(i for i, c in enumerate(dcases) if c["name"].startswith("weak") and c["tank_label"] == "full")
    deg = np.degrees
    vs_full = st["v_stall_full"]
    timeplot(out / "launch_nominal.png", t, [
        {"ylabel": "airspeed [m/s]", "lines": [(dlog["v"][i_full], "full tank", C["liquid"], "-"), (dlog["v"][i_empty], "empty tank", C["green"], "-"),
                                               (dlog["v"][i_weak], "full tank, weak pull", C["orange"], "--")],
         "hlines": [(float(rules["release_speed_ratio_min"]) * vs_full, C["elevon"]), (vs_full, C["grey"])]},
        {"ylabel": "height [m]", "lines": [(dlog["h"][i_full], "full tank", C["liquid"], "-"), (dlog["h"][i_empty], "empty tank", C["green"], "-"),
                                           (dlog["h"][i_weak], "full tank, weak pull", C["orange"], "--")]},
        {"ylabel": "pitch / alpha [deg]", "lines": [(deg(dlog["theta"][i_full]), "pitch, full", C["liquid"], "-"), (deg(dlog["alpha"][i_full]), "alpha, full", C["purple"], "-")],
         "hlines": [(deg(a_stall), C["elevon"])], "ylim": (-10, 30)},
        {"ylabel": "elevons [deg]", "lines": [(deg(dlog["de_left"][i_full]), "left", C["liquid"], "-"), (deg(dlog["de_right"][i_full]), "right", C["orange"], "-")],
         "hlines": [(-float(cfg["wing"]["elevon"]["surface_limit_deg"]), C["grey"])]},
        {"ylabel": "throttle", "lines": [(dlog["throttle"][i_full], "full tank", C["liquid"], "-")]},
    ], f"S14 bungee launch, {METHOD_TEXT[method]}, {tension_now:.0f} N x {stretch_now:.0f} m ({cfg['meta']['variant']}); red dashed = {rules['release_speed_ratio_min']} x stall (full tank)",
        xlim=(0, T_LAUNCH))

    fig, axs = plt.subplots(1, 2, figsize=(12, 4.6))
    cols = [C["liquid"], C["green"], C["orange"], C["purple"]]
    for ax, tankname in zip(axs, ("full", "empty")):
        for col_, s_ in zip(cols, bg["stretch_sweep_m"]):
            sub = sorted([r for r in srows if r["tank"] == tankname and abs(r["stretch_m"] - s_) < 1e-9 and r["method"] == method],
                         key=lambda r: r["tension_N"])
            ax.plot([r["tension_N"] for r in sub], [r["release_speed_ratio"] for r in sub], "-", color=col_, label=f"stretch {s_:g} m")
            ok = [r for r in sub if r["rules_met"]]
            bad = [r for r in sub if not r["rules_met"]]
            ax.plot([r["tension_N"] for r in ok], [r["release_speed_ratio"] for r in ok], "o", color=col_)
            ax.plot([r["tension_N"] for r in bad], [r["release_speed_ratio"] for r in bad], "x", color=col_, ms=8)
        ax.axhline(float(rules["release_speed_ratio_min"]), color=C["elevon"], ls="--", lw=0.9)
        ax.axvline(tension_now, color=C["grey"], lw=0.9)
        ax.set_xlabel("line tension at release [N]")
        ax.set_ylabel("speed when the line leaves the hook / stall speed")
        ax.set_title(f"{tankname} tank (o = all launch rules met, x = not)", fontsize=9)
        ax.grid(alpha=0.3)
        ax.legend(fontsize=8)
    fig.suptitle(f"S14 bungee sweep, {METHOD_TEXT[method]} ({cfg['meta']['variant']})", fontsize=11)
    fig.tight_layout()
    fig.savefig(out / "bungee_sweep.png", dpi=130)
    plt.close(fig)

    if llog is not None:
        tl = llog["t"]
        timeplot(out / "landing_grass_dry.png", tl, [
            {"ylabel": "height [m]", "lines": [(llog["h"][0], "empty tank", C["green"], "-"), (llog["h"][3], "full tank", C["liquid"], "-"),
                                               (llog["h"][2], "empty, no flare", C["orange"], "--")], "ylim": (0, 8)},
            {"ylabel": "ground speed [m/s]", "lines": [(llog["gs"][0], "empty tank", C["green"], "-"), (llog["gs"][3], "full tank", C["liquid"], "-"),
                                                       (llog["gs"][2], "empty, no flare", C["orange"], "--")]},
            {"ylabel": "pitch [deg]", "lines": [(deg(llog["theta"][0]), "empty tank", C["green"], "-"), (deg(llog["theta"][3]), "full tank", C["liquid"], "-")]},
            {"ylabel": "elevon [deg]", "lines": [(deg(0.5 * (llog["de_left"][0] + llog["de_right"][0])), "empty tank", C["green"], "-")]},
        ], f"S14 belly landing on dry grass ({cfg['meta']['variant']})")

    # --- report -----------------------------------------------------------------------
    f_n = next(r for r in nominal if r["tank"] == "full")
    e_n = next(r for r in nominal if r["tank"] == "empty")
    hcols = ["hook_ahead_of_cg_mm", "tank", "release_speed_ratio", "height_lost_max_m", "min_height_m", "alpha_max_deg", "alpha_margin_deg", "pitch_max_deg",
             "elevon_peak_deg", "pitch_channel_saturated_s", "height_at_end_m", "rules_met"]
    scols = ["case", "stored_energy_J", "stretch_ratio", "initial_acceleration_g", "ramp_exit_speed_ratio", "release_speed_mps", "release_speed_ratio",
             "height_lost_max_m", "min_height_m", "alpha_margin_deg", "pitch_channel_saturated_s", "rules_met"]
    dcols = ["case", "tank", "release_speed_ratio", "release_height_m", "min_speed_after_release_ratio", "height_lost_max_m", "min_height_m", "alpha_margin_deg",
             "bank_max_deg", "elevon_peak_deg", "pitch_channel_saturated_s", "roll_channel_saturated_s", "height_at_end_m", "lateral_offset_at_end_m",
             "ground_contact", "flew_away", "rules_met"]
    rp = ll["ramp"]
    oth_full = next((r for r in other_rows if r["tank"] == "full"), None)
    srows_m = [r for r in srows if r["method"] == method]
    srows_o = [r for r in srows if r["method"] == other and abs(r["stretch_m"] - stretch_now) < 1e-9]
    method_note = {
        "ramp": (f"guide rail {rp['length_m']:g} m long at {rp['angle_deg']:g} deg, aircraft held in a cradle at {rp['incidence_deg']:g} deg to the rail, "
                 f"foot of the rail {rp['start_height_m']:g} m above the ground, rail friction {rp['friction']:g} (EST)"),
        "hand": (f"aircraft held by a helper at {rel['height_m']:g} m, nose {rel['pitch_deg']:g} deg up, released from rest"),
    }
    other_line = (
        f"- **{METHOD_TEXT[other].capitalize()} ({method_note[other]}): "
        f"{'meets the launch rules as modelled' if other_ok else 'MARGINAL / NOT SAFE as modelled'}** at {tension_now:.0f} N x {stretch_now:.0f} m"
        + (f" — full tank: height lost after release {oth_full['height_lost_max_m']:.2f} m (rule <= {rules['height_loss_max_m']:g} m), lowest point of the "
           f"airframe {oth_full['min_height_m']:.2f} m above the ground (rule >= {rules['ground_clearance_min_m']:g} m), angle-of-attack margin to the stall "
           f"once flying speed is reached {oth_full['alpha_margin_deg']:+.1f} deg (rule >= {rules['alpha_margin_deg']:g}); "
           f"smallest tension of the sweep that meets all rules: {f'{t_min_other:.0f} N' if t_min_other else 'none up to ' + format(max(bg['tension_sweep_n']), 'g') + ' N'}."
           if oth_full else "."))
    lcols = ["case", "surface", "touchdown_airspeed_mps", "touchdown_speed_ratio", "sink_rate_at_touchdown_mps", "touchdown_attitude_deg",
             "first_contact", "contact_load_max_over_weight", "deceleration_max_g", "slide_distance_m", "lateral_drift_m", "heading_change_deg",
             "propeller_min_height_mm", "tip_load_max_N", "rules_met"]
    md = header("S14 bungee launch and belly landing (Gate-2 decision A)", cfg) + [
        "## Verdict", "",
        f"- Bungee launch at {1e3 * st['mass_full']:.0f} g (full tank), recommended method = {METHOD_TEXT[method]} ({method_note[method]}): "
        f"**{'MARGINAL / NOT SAFE as modelled' if marginal else 'not marginal as modelled'}** — "
        + ", ".join(f"{k} {pf(v)}" for k, v in checks.items() if k not in ("landing_rules", "belly_protection")) + ".",
        other_line,
        f"- Belly landing: landing rules {pf(checks['landing_rules'])}, belly protection geometry {pf(checks['belly_protection'])}.",
        "- The rules are design rules of the lead engineer (`launch_landing.rules`), not numbered requirements.  Everything here is a model "
        "result on estimated rubber, friction and aerodynamic data; the launch must be approached in steps on the real aircraft "
        "(test plan, Phase 5).", "",
        "## Recommended bungee set-up", "",
        f"- Line tension at release {tension_now:.0f} N ({tension_now / float(cfg['constants']['g']):.1f} kgf on a spring scale), rubber pulled "
        f"{stretch_now:.0f} m beyond slack (stiffness {tension_now / stretch_now:.1f} N/m, stored energy {0.5 * tension_now * stretch_now:.0f} J); "
        f"{bg['rubber_length_m']:g} m of rubber -> stretch ratio {1 + stretch_now / float(bg['rubber_length_m']):.1f} "
        f"(limit {bg['stretch_ratio_max']:g}, TODO-VERIFY) + {bg['line_length_m']:g} m line; anchor "
        f"{float(bg['rubber_length_m']) + float(bg['line_length_m']) + stretch_now:.0f} m ahead of the release point."
        + (f"\n- Rail: the aircraft leaves the rail at {f_n['ramp_exit_speed_mps']:.1f} m/s = {f_n['ramp_exit_speed_ratio']:.2f} x stall (full tank) with "
           "the line still pulling; the rail carries the weight until then, which is what removes the sink of a release from rest."
           if method == "ramp" else ""),
        f"- Full tank: the line leaves the hook after {f_n['release_time_s']:.2f} s and {f_n['release_distance_m']:.1f} m at "
        f"{f_n['release_speed_mps']:.1f} m/s = **{f_n['release_speed_ratio']:.2f} x stall** (rule >= {rules['release_speed_ratio_min']}), "
        f"{f_n['release_height_m']:.1f} m high; lowest speed afterwards {f_n['min_speed_after_release_ratio']:.2f} x stall; height lost at any time "
        f"{f_n['height_lost_max_m']:.2f} m (rule <= {rules['height_loss_max_m']:g} m), lowest point of the airframe {f_n['min_height_m']:.2f} m above "
        f"the ground (rule >= {rules['ground_clearance_min_m']:g} m; on the rail the lowest point is at the rail foot); {f_n['height_at_end_m']:.0f} m high after {T_LAUNCH:.0f} s.",
        f"- Empty tank: {e_n['release_speed_mps']:.1f} m/s = {e_n['release_speed_ratio']:.2f} x stall.",
        f"- Smallest tension in the sweep that meets all launch rules at {stretch_now:.0f} m stretch (both tank states): "
        + (f"{t_min:.0f} N -> the recommended tension is {margin:.2f} x that (rule >= {rules['tension_margin']})." if t_min else "none."),
        f"- Hook load: peak line tension {hook_load:.0f} N; initial acceleration {f_n['initial_acceleration_g']:.1f} g (full) / "
        f"{e_n['initial_acceleration_g']:.1f} g (empty), rule <= {rules['load_factor_max']:g} g.  Design load of the hook and its reinforcement: "
        f"{hook_design:.0f} N ({ll['hook']['design_load_factor']:g} x peak), acting {abs(f_n['line_angle_at_release_deg']):.0f}-"
        f"{max(abs(r['line_angle_at_release_deg']) for r in drows):.0f} deg below the body axis at the end of the tow.",
        f"- Elevon demand, nominal full-tank launch: peak surface deflection {f_n['elevon_peak_deg']:.1f} deg of "
        f"{cfg['wing']['elevon']['surface_limit_deg']:g}; pitch channel on its limit ({cfg['wing']['elevon']['pitch_up_throw_deg']:g} deg up / "
        f"{cfg['wing']['elevon']['pitch_throw_deg']:g} deg down) for {f_n['pitch_channel_saturated_s']:.2f} s, roll channel "
        f"{f_n['roll_channel_saturated_s']:.2f} s.", "",
        "## Hook station", "",
        f"The line pulls forward and down at a point below the CG.  Too close to the CG the pull pitches the nose up before the elevons have "
        f"air speed to work with; too far forward it holds the nose down.  Station now in the YAML: {hook_now:.0f} mm ahead of the CG; "
        + (f"chosen by the rule (all launch rules met for both tank states, smallest peak elevon deflection): {hook_pick:.0f} mm "
           f"-> {'consistent' if checks['hook_station_is_the_chosen_one'] else 'UPDATE launch_landing.hook.x_ahead_of_cg_m'}." if hook_pick is not None
           else "NO station in the sweep meets the launch rules."), "",
        report.md_table(hrows, hcols, 3), "",
        f"## Line tension and stretch sweep ({METHOD_TEXT[method]})", "", report.md_table(srows_m, scols, 3), "",
        f"## Comparison: {METHOD_TEXT[other]} at {stretch_now:.0f} m stretch", "",
        f"Same aircraft, hook and line; {method_note[other]}.", "", report.md_table(srows_o, scols, 3), "",
        "## Recommended set-up with disturbances and failures", "",
        "The failure cases (motor does not start, elevon jammed or stuck) and the other launch method are shown for information; they do "
        "not enter the verdict of the recommended method.", "",
        report.md_table(drows, dcols, 3), ""]
    for r in fail_cases:
        if r["tank"] != "full":
            continue
        md.append(f"- {r['case']} (full tank): " + (f"ground contact {r['ground_contact_time_s']:.1f} s after release, "
                  f"{abs(r['lateral_offset_at_end_m']):.0f} m to the side; peak bank {r['bank_max_deg']:.0f} deg." if r["ground_contact"] else
                  f"no ground contact within {T_LAUNCH:.0f} s; peak bank {r['bank_max_deg']:.0f} deg, height at the end {r['height_at_end_m']:.1f} m, "
                  f"lowest speed {r['min_speed_after_release_ratio']:.2f} x stall."))
    l_e = next(r for r in lrows if r["case"].startswith("empty") and r["surface"] == "grass_dry" and "," not in r["case"])
    l_f = next(r for r in lrows if r["case"].startswith("full") and r["surface"] == "grass_dry" and "," not in r["case"])
    l_w = next(r for r in lrows if r["case"].startswith("empty") and r["surface"] == "grass_wet" and "," not in r["case"])
    md += ["",
           "- One elevon at its limit: the pitch channel is limited to the collective throw above and the roll channel to "
           f"+-{cfg['wing']['elevon']['roll_throw_deg']:g} deg, so a surface reaches its mechanical limit only when both channels are at their limits "
           "together; each channel keeps its own authority (columns `pitch_channel_saturated_s`, `roll_channel_saturated_s`).  A surface that is "
           "mechanically jammed at its limit is a different matter: see the failure rows.", "",
           "## Belly landing", "",
           f"Power-off approach at {ll['landing']['approach_speed_ratio']} x stall with the propeller folded, flare from "
           f"{ll['landing']['flare_height_m']} m to {ll['landing']['flare_attitude_deg']} deg, sliding friction "
           + ", ".join(f"{k} {v}" for k, v in ll["skid_friction"].items()) + " (EST, TODO-VERIFY by a pull test).", "",
           report.md_table(lrows, lcols, 3), "",
           f"- Empty tank on dry grass: touchdown at {l_e['touchdown_airspeed_mps']:.1f} m/s ({l_e['touchdown_speed_ratio']:.2f} x stall), sink "
           f"{l_e['sink_rate_at_touchdown_mps']:.2f} m/s, first contact `{l_e['first_contact']}`, slide {l_e['slide_distance_m']:.0f} m in "
           f"{l_e['slide_time_s']:.1f} s; on wet grass {l_w['slide_distance_m']:.0f} m.",
           f"- Full tank (dump not possible): touchdown at {l_f['touchdown_airspeed_mps']:.1f} m/s, slide {l_f['slide_distance_m']:.0f} m on dry grass.",
           f"- Without a flare: sink {max(r['sink_rate_at_touchdown_mps'] for r in land_hard):.1f} m/s, contact load up to "
           f"{max(r['contact_load_max_over_weight'] for r in land_hard):.1f} x weight (with the flare: "
           f"{max(r['contact_load_max_over_weight'] for r in land_main):.1f} x).",
           f"- Folded propeller: lowest point never closer than {min(r['propeller_min_height_mm'] for r in lrows):.0f} mm to the ground in these "
           f"cases.  A spinning propeller would reach {1e3 * belly['prop_disc_below_skid_m']:.0f} mm below the skid surface: the motor must be "
           "stopped (ESC brake on, blades folded) before touchdown.", "",
           "## Limits of this model", "",
           "- Linear rubber without hysteresis; the real pull falls off faster at first and the energy returned is lower.  The tension margin "
           "and the weak-pull case are there to cover it; the first launches must be approached in steps (test plan).",
           "- No ground effect, no turf ploughing, flat ground; sliding friction is an estimate.",
           "- The guide rail is a 1-DOF run (no pitching or yawing on the rail, constant rail friction); the hand-held release is instantaneous "
           "from rest with no push from the helper.  A helper who runs or throws adds speed the model does not credit.",
           "- The aircraft must be held back at the rail foot (hold-back fitting at the tail) until the line is tight; the motor starts "
           f"{ll['motor']['start_delay_s']:g} s after the launch is detected, so the propeller never turns next to the line or the helper.", "",
           "Files: `hook_sweep.csv`, `bungee_sweep.csv`, `launch_cases.csv`, `landing_cases.csv`, `launch_nominal.png`, `bungee_sweep.png`, "
           "`landing_grass_dry.png`.", ""]
    write_md(out, "s14.md", md)
    report.update_summary(NAME, cfg, (
        f"bungee {tension_now:.0f} N x {stretch_now:.0f} m: release at {f_n['release_speed_ratio']:.2f} x stall (full tank, rule >= "
        f"{rules['release_speed_ratio_min']}), tension margin {margin:.2f} (rule >= {rules['tension_margin']}), hook load {hook_load:.0f} N; "
        f"{METHOD_TEXT[method]} {'MARGINAL' if marginal else 'not marginal as modelled'}, {METHOD_TEXT[other]} "
        f"{'meets the rules' if other_ok else 'MARGINAL'}; belly landing on dry grass: touchdown {l_e['touchdown_airspeed_mps']:.1f} m/s, "
        f"slide {l_e['slide_distance_m']:.0f} m (wet {l_w['slide_distance_m']:.0f} m)."))
    return {"passed": passed, "requirements": {}, "checks": checks, "launch_marginal": bool(marginal), "method": method,
            "other_method": other, "other_method_meets_rules": other_ok, "minimum_tension_other_N": t_min_other, "hook_sweep": hrows, "hook_pick_mm": hook_pick,
            "bungee_sweep": srows, "minimum_tension_N": t_min, "tension_margin": margin, "launch_cases": drows, "landing": lrows,
            "hook_load_peak_N": hook_load, "hook_design_load_N": hook_design, "alpha_stall_deg": float(np.degrees(a_stall)),
            "belly": belly, "dir": str(out)}
