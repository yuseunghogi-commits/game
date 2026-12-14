"""Controllers (work order section 5.5), vectorised over N runs.

The structure mirrors the Lua script of Phase 3 line for line: one ``update``
per 50 Hz cycle with the same order of operations —

    1. filters (airspeed, trim capture)
    2. baseline controller (stands in for ArduPlane FBWA + pilot / autopilot
       outer loops; in flight this is NOT part of the script)
    3. guard check (section 6.3) -> latch to ELEVON
    4. state transitions (entry conditions, trim check of Gate-1 decision 6)
    5. liquid roll law, liquid pitch law, throttle law
    6. output stage: slew limits, software end stops, elevon override (D-08)
    7. spray logic (section 6.5): SPRAY_LOW in ELEVON, SPRAY_DEMO in the liquid
       states, dump before landing; the zone check includes the predicted drift

All gains and limits come from the ``control`` block of the YAML; the derived
parameters (guard speed, roll rate at full travel, trim feed-forward) come from
:func:`controller_params` so the Lua parameter generator can read the same
numbers.

Sign conventions: elevon angle positive trailing edge down; ``da`` > 0 rolls
right (left surface down); roll piston x_r > 0 moves liquid to the right wing
(rolls right); pitch piston x_p > 0 moves liquid to the nose (nose down, faster).
"""
from __future__ import annotations

from types import SimpleNamespace

import numpy as np

ELEVON, LIQUID_ROLL, LIQUID_FULL = 0, 1, 2
MODE_NAMES = {ELEVON: "ELEVON", LIQUID_ROLL: "LIQUID_ROLL", LIQUID_FULL: "LIQUID_FULL"}
GUARD_NAMES = {0: "none", 1: "bank", 2: "pitch", 3: "airspeed_low", 4: "airspeed_high", 5: "agl", 6: "failsafe",
               7: "piston_mismatch", 8: "flight_mode", 9: "script_error", 10: "roll_saturation", 11: "pitch_saturation"}


def controller_params(cfg: dict) -> dict:
    """Derived controller parameters of the nominal aircraft (scalars)."""
    from . import sizing
    from . import trim as trimlib
    from .aero import aero_model
    from .mass_model import MassModel
    from .propulsion import Propulsion

    aero, mm = aero_model(cfg), MassModel(cfg)
    f_nom = sizing.nominal_fill(cfg)
    mp = mm.properties(0, 0, f_nom)
    v_ref = float(cfg["flight"]["v_ref"])
    st = sizing.stall_speeds(cfg, mm)
    tr = trimlib.trim_elevon(cfg, aero, mp, v_ref)
    rm = sizing.roll_moment(cfg, mm)["total_Nm"]
    p_full = sizing.roll_rate_steady(cfg, aero, rm, v_ref, tr["CL"])
    thr = Propulsion(cfg).throttle_for_thrust(tr["thrust_N"], v_ref)["throttle"]
    k = cfg["constants"]
    # pitch-piston travel per unit of extra load factor (bank feed-forward): CL(x_p) with the elevons frozen
    cl_aft = trimlib.trim_liquid(cfg, aero, mm.properties(0, -1.0, f_nom), tr["de"])["CL"]
    xp_per_load = tr["CL"] / max(cl_aft - tr["CL"], 1e-6)
    # throttle per unit of extra load factor: induced drag grows with n^2
    prop = Propulsion(cfg)
    q_s = 0.5 * float(cfg["constants"]["rho_air"]) * v_ref**2 * aero.wing.area
    d_drag = q_s * (aero.CD(1.1 * tr["CL"]) - aero.CD(tr["CL"])) / 0.1
    thr_hi = prop.throttle_for_thrust(tr["thrust_N"] + 0.1 * d_drag, v_ref)["throttle"]
    thr_per_load = (thr_hi - thr) / 0.1
    # pitch moment of the full pitch-piston travel in 1 g flight, and what else a steady turn asks of it:
    # pitch damping (Cmq q) and the gyroscopic moment of the propeller (-r h_x)
    m_full = mp.mass * float(k["g"]) * (mm.properties(0, 1.0, f_nom).cg[0] - mp.cg[0])
    cmq = aero.lateral("Cmq", tr["CL"])
    xp_per_q = -cmq * q_s * aero.wing.mac**2 / (2.0 * v_ref) / m_full
    rev = prop.operating_point(thr, v_ref)["rev_per_s"]
    h_prop = float(cfg["propulsion"]["prop"].get("rotation_sign", 1.0)) * float(cfg["propulsion"]["prop"].get("inertia_kgm2", 0.0)) \
        * 2.0 * np.pi * rev
    xp_per_r = h_prop / m_full
    # nominal end-to-end stroke times (with the configured software slew limit) for the piston-follow check
    from .hydraulics import LoopHydraulics
    stroke = {key: LoopHydraulics(cfg, key).simulate_stroke()["travel_time_s"] for key in ("roll_loop", "pitch_loop")}
    # elevon trim prediction: de = de0 + k_cl (CL - CL_ref) at the nominal CG (Gate-1 decision 6)
    cl2 = tr["CL"] * 1.1
    tr2 = trimlib.trim_elevon(cfg, aero, mp, cl=cl2)
    return {"v_ref": v_ref, "v_guard": st["v_guard"], "v_stall_full": st["v_stall_full"], "v_max": float(cfg["flight"]["v_max"]),
            "agl_min": float(cfg["flight"]["agl_liquid_min_m"]), "p_full": float(p_full), "roll_moment_full": float(rm),
            "de_ff": float(tr["de"]), "theta_ff": float(tr["alpha"]), "thr_ff": float(thr),
            "xp_per_load": float(xp_per_load), "thr_per_load": float(thr_per_load), "xp_per_q": float(xp_per_q),
            "xp_per_r": float(xp_per_r), "pitch_moment_full": float(m_full), "h_prop": float(h_prop),
            "stroke_time_roll": float(stroke["roll_loop"]), "stroke_time_pitch": float(stroke["pitch_loop"]),
            "cl_ref": float(tr["CL"]), "trim_k_cl": float((tr2["de"] - tr["de"]) / (cl2 - tr["CL"])),
            "mass_dry": float(mm.properties(0, 0, 0.0).mass), "wing_area": aero.wing.area,
            "rho_air": float(k["rho_air"]), "rho_liquid": float(k["rho_liquid"]), "g": float(k["g"]),
            "trim_tol": float(np.radians(cfg["control"]["trim_check"]["tolerance_deg"])),
            "xp_stop": float(sizing.pitch_stop(cfg))}


class Controller:
    def __init__(self, cfg: dict, n: int, params: dict | None = None, gains: dict | None = None):
        c = cfg["control"]
        self.cfg, self.n = cfg, n
        self.c = c
        # optional per-run gain arrays {"roll.k_phi": (N,), ...} (used by tools/tune_gains.py)
        self.gains = dict(gains or {})
        self.par = dict(controller_params(cfg) if params is None else params)
        p = self.par
        el = cfg["wing"]["elevon"]
        self.roll_throw = np.radians(float(el["roll_throw_deg"]))
        self.pitch_throw = np.radians(float(el["pitch_throw_deg"]))
        self.surface_limit = np.radians(float(el["surface_limit_deg"]))
        # collective trailing-edge-up travel available to the pitch channel (the rest of the surface travel is kept for roll)
        self.pitch_up_throw = np.radians(float(el["pitch_up_throw_deg"]))
        self.slew = {"roll": float(cfg["roll_loop"]["servo"].get("slew_time_s", 0.0)),
                     "pitch": float(cfg["pitch_loop"]["servo"].get("slew_time_s", 0.0))}
        self.feedback_fitted = bool(c["guard"].get("piston_feedback_fitted", True))
        self.sat_err = np.radians(float(c["guard"].get("roll_saturation_bank_err_deg", 10.0)))
        self.sat_err_v = float(c["guard"].get("pitch_saturation_speed_err_mps", 1.0))
        self.trim_check_on = bool(c["trim_check"].get("enabled", True))
        self.trim_check_tau = float(c["trim_check"]["filter_tau_s"])
        self.pump_pwm = 0.0  # set by the simulation from the spray model
        z = np.zeros(n)
        one = np.ones(n)
        # per-run copies of parameters that calibration / Monte Carlo may change
        self.de_ff, self.theta_ff, self.thr_ff = p["de_ff"] * one, p["theta_ff"] * one, p["thr_ff"] * one
        self.pred_de0, self.pred_k = p["de_ff"] * one, p["trim_k_cl"] * one
        # state
        self.mode = np.zeros(n, dtype=int)
        self.latch = np.zeros(n, dtype=bool)
        self.reason = np.zeros(n, dtype=int)
        self.t_trip = np.full(n, np.nan)
        self.refused = np.zeros(n, dtype=bool)
        self.v_f = p["v_ref"] * one
        self.i_roll, self.i_pitch, self.i_thr = z.copy(), z.copy(), z.copy()
        self.lp_de, self.lp_da, self.lp_thr, self.lp_theta = self.de_ff.copy(), z.copy(), self.thr_ff.copy(), self.theta_ff.copy()
        self.lp_de_slow = self.de_ff.copy()               # long average of the elevon trim for the LIQUID_FULL entry check
        self.lp_cl_slow = None                            # ... and of the lift coefficient it is compared at
        self.de_cap, self.da_cap, self.thr_cap, self.theta_cap = self.de_ff.copy(), z.copy(), self.thr_ff.copy(), self.theta_ff.copy()
        self.xr_i, self.xp_i, self.thr_i = z.copy(), z.copy(), z.copy()
        self.xr_cmd, self.xp_cmd = z.copy(), z.copy()
        self.thr_out = self.thr_ff.copy()
        self.dwell = z.copy()
        self.mismatch_t, self.sat_t, self.sat_tp = z.copy(), z.copy(), z.copy()
        # longest uninterrupted time each saturation condition has held in a liquid state (dwell study S18)
        self.sat_roll_longest, self.sat_pitch_longest = z.copy(), z.copy()
        self.xr_slow, self.xp_slow = z.copy(), z.copy()   # slowest credible piston response (piston-follow check)
        self.since_refresh = np.full(n, 1e9)
        self.ov_full = np.zeros(n, dtype=bool)
        self.spray_remaining = float(cfg["spray"]["tank_nominal_m3"]) * one
        self.spray_stop = np.zeros(n, dtype=bool)
        self.pump = z.copy()
        self.spray_mode = np.zeros(n, dtype=int)          # 0 off, 1 SPRAY_LOW, 2 SPRAY_DEMO, 3 dump
        self.dump_extra = float(cfg["spray"]["logic"]["modes"]["dump"]["extra_run_fraction"]) * float(cfg["spray"]["tank_nominal_m3"]) * one
        self.zone_centre = None                           # (N, 2) north/east of the spray zone; None = zone flag of the command only
        self.t = 0.0

    # ------------------------------------------------------------------
    def update(self, s: SimpleNamespace, cmd: SimpleNamespace, dt: float) -> SimpleNamespace:
        """One control cycle.

        ``s`` sensors: phi, theta, p, q, r, v (airspeed), h, h_dot, agl, gs,
        xr_fb, xp_fb.  ``cmd``: sw (requested state 0/1/2), phi, h, v, spray
        (bool), failsafe (bool), mode_ok (bool: flight mode in the allowed
        list), alive (bool: script running)."""
        c, p, n = self.c, self.par, self.n

        def G(section, key):
            v = self.gains.get(f"{section}.{key}")
            return float(c[section][key]) if v is None else v

        self.t += dt
        g = p["g"]
        a_v = 1.0 - np.exp(-dt / float(self.cfg["flight"]["airspeed_filter_tau_s"]))
        self.v_f += a_v * (s.v - self.v_f)
        v = np.maximum(self.v_f, 5.0)
        alive = cmd.alive

        # ---- 2. baseline controller (ArduPlane stand-in) ----------------------
        e, pil = c["elevon"], c["pilot"]
        lim = np.radians(float(pil["pitch_limit_deg"]))
        th_cmd = self.theta_ff + np.clip(float(pil["k_h"]) * (cmd.h - s.h) - float(pil["k_hdot"]) * s.h_dot, -lim, lim)
        th_cmd = np.where(cmd.pitch_override, cmd.theta, th_cmd)
        bank_lim = np.radians(float(e["bank_limit_deg"]))
        phi_c = np.clip(cmd.phi, -bank_lim, bank_lim)
        # roll-angle rate from the gyro: phi_dot = p + tan(theta) (q sin(phi) + r cos(phi)).  The body rate p is not
        # zero in a steady turn, so using it directly would leave a bank offset.
        phi_dot = s.p + np.tan(s.theta) * (s.q * np.sin(s.phi) + s.r * np.cos(s.phi))
        p_cmd = (phi_c - s.phi) / float(e["roll_tau_s"])
        e_p = p_cmd - phi_dot
        da_base = np.clip(float(e["roll_rate_gain"]) * e_p + self.i_roll, -self.roll_throw, self.roll_throw)
        q_turn = g / v * np.tan(np.clip(s.phi, -1.0, 1.0)) * np.sin(s.phi)
        e_q = (th_cmd - s.theta) / float(e["pitch_tau_s"]) + q_turn - s.q
        de_base = np.clip(self.de_ff - float(e["pitch_rate_gain"]) * e_q - self.i_pitch, -self.pitch_up_throw, self.pitch_throw)
        thr_base = np.clip(self.thr_ff + float(pil["throttle_k_v"]) * (cmd.v - self.v_f) + self.i_thr, 0.0, 1.0)
        thr_base = np.where(cmd.throttle_override, cmd.throttle, thr_base)
        i_lim = np.radians(float(e.get("i_limit_deg", 8.0)))
        roll_by_elevon = (self.mode == ELEVON) | ~alive
        pitch_by_elevon = (self.mode <= LIQUID_ROLL) | ~alive
        on_ground = cmd.on_ground
        self.i_roll = np.where(roll_by_elevon & ~on_ground, np.clip(self.i_roll + float(e["roll_i"]) * e_p * dt, -i_lim, i_lim), self.i_roll)
        self.i_pitch = np.where(pitch_by_elevon & ~on_ground, np.clip(self.i_pitch + float(e["pitch_i"]) * e_q * dt, -i_lim, i_lim), self.i_pitch)
        self.i_thr = np.where(pitch_by_elevon & ~cmd.throttle_override,
                              np.clip(self.i_thr + float(pil["throttle_k_i"]) * (cmd.v - self.v_f) * dt, -0.5, 0.5), self.i_thr)

        # ---- 1b. trim capture filters (run while the elevons do the job) -------
        a_c = 1.0 - np.exp(-dt / float(c["capture_filter_tau_s"]))
        self.lp_da = np.where(self.mode == ELEVON, self.lp_da + a_c * (da_base - self.lp_da), self.lp_da)
        upd = self.mode <= LIQUID_ROLL
        self.lp_de = np.where(upd, self.lp_de + a_c * (de_base - self.lp_de), self.lp_de)
        a_s = 1.0 - np.exp(-dt / self.trim_check_tau)
        self.lp_de_slow = np.where(upd, self.lp_de_slow + a_s * (de_base - self.lp_de_slow), self.lp_de_slow)
        self.lp_thr = np.where(upd, self.lp_thr + a_c * (thr_base - self.lp_thr), self.lp_thr)
        self.lp_theta = np.where(upd, self.lp_theta + a_c * (s.theta - self.lp_theta), self.lp_theta)

        # ---- 3. guard (section 6.3) ---------------------------------------------
        gd = c["guard"]
        active = (self.mode > ELEVON) & alive
        conds = [
            (1, np.abs(s.phi) > np.radians(float(gd["bank_max_deg"]))),
            (2, (s.theta < np.radians(float(gd["pitch_min_deg"]))) | (s.theta > np.radians(float(gd["pitch_max_deg"])))),
            (3, self.v_f < p["v_guard"]),
            (4, self.v_f > p["v_max"]),
            (5, s.agl < p["agl_min"]),
            (6, cmd.failsafe),
            (8, ~cmd.mode_ok),
            (9, cmd.script_error),
        ]
        if self.feedback_fitted:
            # piston-follow check: the measured position must lie between the command and a model that moves at the
            # slowest credible servo speed (+- tolerance).  A plain |command - feedback| test would trip on every
            # large command, because a full stroke takes most of a second.
            tol_m, frac = float(gd["piston_mismatch"]), float(gd["piston_follow_fraction"])
            mis = np.zeros(n, dtype=bool)
            for slow_name, cmd_x, fb, t_stroke in (("xr_slow", self.xr_cmd, s.xr_fb, p["stroke_time_roll"]),
                                                   ("xp_slow", self.xp_cmd, s.xp_fb, p["stroke_time_pitch"])):
                step_s = 2.0 * frac / t_stroke * dt
                slow = getattr(self, slow_name)
                slow = np.where(active, slow + np.clip(cmd_x - slow, -step_s, step_s), fb)
                setattr(self, slow_name, slow)
                mis |= (fb < np.minimum(slow, cmd_x) - tol_m) | (fb > np.maximum(slow, cmd_x) + tol_m)
            self.mismatch_t = np.where(mis & active, self.mismatch_t + dt, 0.0)
            conds.append((7, self.mismatch_t > float(gd["piston_mismatch_time_s"])))
        # saturation guards (Gate-2 decision E; not in work order section 6.3): a piston is commanded to its end stop
        # while the error it is working on stays large — the loop has run out of authority (e.g. a leaking cell).
        # Dwell: the condition must hold without interruption for the dwell time; dwell 0 switches the guard off.
        dwell_r, dwell_p = G("guard", "roll_saturation_time_s"), G("guard", "pitch_saturation_time_s")
        sat = (np.abs(self.xr_cmd) >= G("roll", "x_limit") - 1e-6) & (np.abs(cmd.phi - s.phi) > self.sat_err)
        self.sat_t = np.where(sat & active, self.sat_t + dt, 0.0)
        self.sat_roll_longest = np.maximum(self.sat_roll_longest, self.sat_t)
        conds.append((10, (dwell_r > 0) & (self.sat_t > dwell_r)))
        xp_stop = np.minimum(G("pitch", "x_limit"), p["xp_stop"])
        sat_p = (np.abs(self.xp_cmd) >= xp_stop - 1e-6) & (np.abs(cmd.v - self.v_f) > self.sat_err_v)
        self.sat_tp = np.where(sat_p & active & (self.mode == LIQUID_FULL), self.sat_tp + dt, 0.0)
        self.sat_pitch_longest = np.maximum(self.sat_pitch_longest, self.sat_tp)
        conds.append((11, (dwell_p > 0) & (self.sat_tp > dwell_p)))
        trip = np.zeros(n, dtype=bool)
        why = np.zeros(n, dtype=int)
        for code, cond in conds:
            new = cond & active & ~trip
            why = np.where(new, code, why)
            trip |= cond & active
        self.reason = np.where(trip, why, self.reason)
        self.t_trip = np.where(trip & np.isnan(self.t_trip), self.t, self.t_trip)
        self.latch |= trip
        self.spray_stop |= trip
        self.latch &= ~((cmd.sw == ELEVON) & ~trip)  # re-arm only by cycling the switch
        prev_mode = self.mode.copy()
        self.mode = np.where(trip, ELEVON, self.mode)

        # ---- 4. state transitions --------------------------------------------------
        en = c["entry"]
        xr_meas = s.xr_fb if self.feedback_fitted else self.xr_cmd
        xp_meas = s.xp_fb if self.feedback_fitted else self.xp_cmd
        tol = float(en["piston_centred_tol"])
        margin = float(en["airspeed_margin_mps"])
        common = (alive & ~self.latch & ~cmd.failsafe & cmd.mode_ok & cmd.flying & (s.agl >= p["agl_min"])
                  & (np.abs(s.phi) < np.radians(float(en["bank_max_deg"])))
                  & (self.v_f >= p["v_guard"] + margin) & (self.v_f <= p["v_max"] - margin))
        to_roll = (self.mode == ELEVON) & (cmd.sw >= LIQUID_ROLL) & common & (np.abs(xr_meas) < tol) & (np.abs(xp_meas) < tol)
        # trim check (Gate-1 decision 6): captured vs predicted elevon trim
        m_est = p["mass_dry"] + p["rho_liquid"] * self.spray_remaining
        cl_est = 2.0 * m_est * g / (p["rho_air"] * v**2 * p["wing_area"])
        # long averages of both sides of the comparison: a gust must not open the gate for a moment
        self.lp_cl_slow = cl_est if self.lp_cl_slow is None else np.where(upd, self.lp_cl_slow + a_s * (cl_est - self.lp_cl_slow), self.lp_cl_slow)
        de_pred = self.pred_de0 + self.pred_k * (self.lp_cl_slow - p["cl_ref"])
        self.trim_error = self.lp_de_slow - de_pred
        trim_ok = (np.abs(self.trim_error) <= p["trim_tol"]) | (not self.trim_check_on)
        want_full = (self.mode == LIQUID_ROLL) & (cmd.sw == LIQUID_FULL) & common & (np.abs(xp_meas) < tol) \
            & (self.dwell >= float(c["capture_filter_tau_s"]))
        self.refused |= want_full & ~trim_ok
        to_full = want_full & trim_ok
        down = alive & ~trip & (cmd.sw < self.mode)
        self.da_cap = np.where(to_roll, self.lp_da, self.da_cap)
        self.xr_i = np.where(to_roll, 0.0, self.xr_i)
        for name, src in (("de_cap", self.lp_de), ("thr_cap", self.lp_thr), ("theta_cap", self.lp_theta)):
            setattr(self, name, np.where(to_full, src, getattr(self, name)))
        self.xp_i = np.where(to_full, 0.0, self.xp_i)
        self.thr_i = np.where(to_full, 0.0, self.thr_i)
        self.mode = np.where(to_roll, LIQUID_ROLL, self.mode)
        self.mode = np.where(to_full, LIQUID_FULL, self.mode)
        self.mode = np.where(down, cmd.sw, self.mode)
        self.dwell = np.where(self.mode == prev_mode, self.dwell + dt, 0.0)
        # bumpless hand-back to the baseline controller when leaving LIQUID_FULL
        left_full = (prev_mode == LIQUID_FULL) & (self.mode != LIQUID_FULL)
        self.i_pitch = np.where(left_full, self.de_ff - self.de_cap, self.i_pitch)
        self.i_thr = np.where(left_full, self.thr_out - self.thr_ff, self.i_thr)
        left_liquid = (prev_mode > ELEVON) & (self.mode == ELEVON)
        self.i_roll = np.where(left_liquid, self.da_cap, self.i_roll)

        # ---- 5. liquid laws -----------------------------------------------------------
        r = c["roll"]
        p_full = p["p_full"]
        p_des = np.clip(G("roll", "k_phi") * (cmd.phi - s.phi), -G("roll", "p_lim_fraction") * p_full, G("roll", "p_lim_fraction") * p_full)
        e_r = p_des - phi_dot
        x_lim = G("roll", "x_limit")
        xr_raw = (p_des + G("roll", "k_p") * e_r) / p_full + self.xr_i
        liquid_roll = (self.mode >= LIQUID_ROLL) & alive
        windup = ((xr_raw >= x_lim) & (e_r > 0)) | ((xr_raw <= -x_lim) & (e_r < 0))
        i_lim_r = G("roll", "integrator_limit")
        self.xr_i = np.where(liquid_roll & ~windup, np.clip(self.xr_i + G("roll", "k_i") * e_r / p_full * dt, -i_lim_r, i_lim_r), self.xr_i)
        xr_tgt = np.where(liquid_roll, np.clip(xr_raw, -x_lim, x_lim), 0.0)

        pc = c["pitch"]
        e_v = cmd.v - self.v_f
        xp_lim = np.minimum(G("pitch", "x_limit"), p["xp_stop"])   # software end stop = mechanical end-stop setting (D-04)
        # turn feed-forward: a level turn at bank phi needs 1/cos(phi) times the lift (CG further aft), the pitch
        # rate of the turn meets pitch damping, and the yaw rate of the turn tilts the propeller's angular momentum
        phi_l = np.clip(s.phi, -1.2, 1.2)
        n_turn = 1.0 / np.cos(phi_l) - 1.0
        r_turn = g / v * np.sin(phi_l)
        xp_ff = -(G("pitch", "bank_ff") * (p["xp_per_load"] * n_turn + p["xp_per_q"] * q_turn)
                  + G("pitch", "gyro_ff") * p["xp_per_r"] * r_turn)
        xp_raw = G("pitch", "k_v") * e_v + self.xp_i + G("pitch", "k_theta") * (s.theta - self.theta_cap) \
            + G("pitch", "k_q") * (s.q - q_turn) + xp_ff
        liquid_full = (self.mode == LIQUID_FULL) & alive
        windup = ((xp_raw >= xp_lim) & (e_v > 0)) | ((xp_raw <= -xp_lim) & (e_v < 0))
        i_lim_p = G("pitch", "integrator_limit")
        self.xp_i = np.where(liquid_full & ~windup, np.clip(self.xp_i + G("pitch", "k_i") * e_v * dt, -i_lim_p, i_lim_p), self.xp_i)
        xp_tgt = np.where(liquid_full, np.clip(xp_raw, -xp_lim, xp_lim), 0.0)

        tc = c["throttle"]
        e_h = cmd.h - s.h
        # spill-over: the part of the pitch-piston command that the end stop cannot deliver goes to the throttle
        # (too fast with the piston fully aft -> less power; too slow with the piston fully forward -> more power)
        spill = xp_raw - np.clip(xp_raw, -xp_lim, xp_lim)
        thr_raw = (self.thr_cap + G("throttle", "k_h") * e_h - G("throttle", "k_hdot") * s.h_dot + self.thr_i
                   + G("throttle", "bank_ff") * p["thr_per_load"] * n_turn + G("throttle", "k_v") * e_v
                   + G("throttle", "k_spill") * spill)
        windup = ((thr_raw >= G("throttle", "max")) & (e_h > 0)) | ((thr_raw <= G("throttle", "min")) & (e_h < 0))
        self.thr_i = np.where(liquid_full & ~windup, np.clip(self.thr_i + G("throttle", "k_i") * e_h * dt, -G("throttle", "integrator_limit"), G("throttle", "integrator_limit")), self.thr_i)
        thr_liq = np.clip(thr_raw, G("throttle", "min"), G("throttle", "max"))
        thr_tgt = np.where(liquid_full, thr_liq, thr_base)
        step = G("throttle", "slew_per_s") * dt
        self.thr_out = np.where(liquid_full, self.thr_out + np.clip(thr_tgt - self.thr_out, -step, step), thr_tgt)

        # ---- 6. output stage ---------------------------------------------------------------
        for name, tgt in (("roll", xr_tgt), ("pitch", xp_tgt)):
            attr = "xr_cmd" if name == "roll" else "xp_cmd"
            cur = getattr(self, attr)
            if self.slew[name] > 0:
                step = 2.0 / self.slew[name] * dt
                slewed = cur + np.clip(tgt - cur, -step, step)
                new = np.where(self.latch | trip, tgt, slewed)  # guard: re-centre at maximum rate (R-07)
            else:
                new = tgt
            setattr(self, attr, np.where(alive, new, cur))  # a dead script leaves the last command on the servo
        # D-08: the override is refreshed every cycle while a liquid mode is active and simply expires afterwards
        # (guard, switch back, or a dead script) — roll and pitch alike
        refresh = (self.mode > ELEVON) & alive
        self.since_refresh = np.where(refresh, 0.0, self.since_refresh + dt)
        self.ov_full = np.where(refresh, self.mode == LIQUID_FULL, self.ov_full)
        override = self.since_refresh < float(c["override_timeout_s"])
        sas = c["sas"]
        da_sas = np.clip(-float(sas["roll_rate_gain"]) * s.p, -np.radians(float(sas["limit_deg"])), np.radians(float(sas["limit_deg"]))) \
            if sas.get("enabled", False) else 0.0
        de_out = np.where(override & self.ov_full, self.de_cap, de_base)
        da_out = np.where(override, self.da_cap + da_sas, da_base)
        left = np.clip(de_out + da_out, -self.surface_limit, self.surface_limit)
        right = np.clip(de_out - da_out, -self.surface_limit, self.surface_limit)

        # ---- 7. spray logic (section 6.5) -----------------------------------------------------
        lg = self.cfg["spray"]["logic"]
        md, dr = lg["modes"], lg["drift"]

        def window(m):
            return (s.agl >= float(m["agl_min_m"])) & (s.agl <= float(m["agl_max_m"]))

        # spray zone: the aircraft and the point where the design droplet is predicted to land must both be inside
        in_zone = cmd.in_zone
        if self.zone_centre is not None:
            radius = float(lg["zone_radius_m"]) - float(dr["zone_margin_m"])
            t_fall = np.maximum(s.agl, 0.0) / float(dr["settling_speed_mps"])
            impact = s.pos_ne + s.wind_ne * t_fall[:, None]
            ahead = s.pos_ne + s.v_e[:, :2] * float(dr["pump_lead_s"])     # the flow needs about this long to stop
            in_zone = in_zone & (np.linalg.norm(s.pos_ne - self.zone_centre, axis=1) <= radius) \
                & (np.linalg.norm(ahead - self.zone_centre, axis=1) <= radius) \
                & (np.linalg.norm(impact - self.zone_centre, axis=1) <= radius)
        common = cmd.flying & alive & ~self.spray_stop & ~cmd.failsafe & in_zone & (s.gs >= float(lg["groundspeed_min_mps"]))
        wind_speed = np.linalg.norm(s.wind_ne, axis=1)
        low = cmd.spray & (self.mode == ELEVON) & window(md["low"])
        demo = cmd.spray & (self.mode > ELEVON) & window(md["demo"]) & (wind_speed <= float(md["demo"]["wind_max_mps"]))
        # dump before landing: ELEVON only, full rate, runs past the estimated empty point by the extra-run allowance
        dump = cmd.dump & ~cmd.spray & (self.mode == ELEVON) & window(md["dump"]) & common \
            & ((self.spray_remaining > 0.0) | (self.dump_extra > 0.0))
        allow = common & (low | demo) & (self.spray_remaining > 0.0)
        self.spray_stop &= ~(~cmd.spray & ~cmd.dump & (cmd.sw == ELEVON))  # re-arm with the switches back to safe
        pwm = self.pump_pwm
        if bool(lg.get("speed_proportional", False)):   # optional ground-speed-proportional flow
            flow = np.interp(self.pump_pwm, self.pump_curve[0], self.pump_curve[1]) * s.gs / p["v_ref"]
            pwm = np.interp(flow, self.pump_curve[1], self.pump_curve[0])
        self.pump = np.where(alive, np.where(dump, 1.0, np.where(allow, pwm, 0.0)), self.pump)
        self.spray_mode = np.where(alive, np.where(dump, 3, np.where(allow & demo, 2, np.where(allow, 1, 0))), self.spray_mode)
        # remaining volume: integral of the commanded flow (dry-run protection: stop at empty)
        used = np.interp(self.pump, self.pump_curve[0], self.pump_curve[1]) * dt
        self.dump_extra = np.where(dump & (self.spray_remaining <= 0.0), np.maximum(self.dump_extra - used, 0.0), self.dump_extra)
        self.spray_remaining = np.maximum(self.spray_remaining - used, 0.0)

        self.thr_out = np.where(alive, self.thr_out, thr_base)  # dead script: the throttle override expires too
        return SimpleNamespace(de_left=left, de_right=right, throttle=self.thr_out,
                               xr=self.xr_cmd, xp=self.xp_cmd, pump=self.pump, mode=self.mode, trip=trip,
                               da_base=da_base, de_base=de_base, override=override)
