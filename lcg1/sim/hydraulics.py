"""Liquid loop hydraulics (work order section 5.2).

Phase 1 content: steady pressure loss (Darcy-Weisbach, laminar / turbulent with
a blended transition, fittings factor), seal friction, liquid inertance, the
servo torque-speed line through the lever, the resulting end-to-end travel
time, and the suction-side cavitation check.

Phase 2 adds the dynamic part on top of this module (cell wall compliance,
trapped-air compliance, lag between piston and cell mass, servo current).

All inputs come from the YAML (``roll_loop`` / ``pitch_loop``).
"""
from __future__ import annotations

from dataclasses import dataclass

import numpy as np

from .geometry import wing_geometry
from .mass_model import LoopGeometry


def friction_factor(reynolds, rel_roughness: float = 0.0):
    """Darcy friction factor: 64/Re laminar, Haaland turbulent, linear blend
    across the transition band Re = 2300 .. 4000."""
    re = np.maximum(np.asarray(reynolds, dtype=float), 1e-9)
    lam = 64.0 / re
    turb = 1.0 / (-1.8 * np.log10((rel_roughness / 3.7) ** 1.11 + 6.9 / np.maximum(re, 2300.0))) ** 2
    w = np.clip((re - 2300.0) / (4000.0 - 2300.0), 0.0, 1.0)
    return (1.0 - w) * lam + w * turb


def line_pressure_drop(flow, diameter, length, k_fittings, rho, mu, roughness=0.0):
    """Pressure loss [Pa] of one line at volume flow ``flow`` [m^3/s] (>= 0)."""
    flow = np.abs(np.asarray(flow, dtype=float))
    area = np.pi / 4.0 * diameter**2
    v = flow / area
    re = rho * v * diameter / mu
    f = friction_factor(re, roughness / diameter)
    return (f * length / diameter + k_fittings) * 0.5 * rho * v**2


@dataclass
class ServoSpec:
    stall_torque: float  # N m
    noload_speed: float  # rad/s
    mass: float

    @property
    def max_power(self) -> float:
        return self.stall_torque * self.noload_speed / 4.0

    def torque(self, omega: float) -> float:
        """Available drive torque at output speed ``omega`` (linear curve)."""
        return self.stall_torque * max(0.0, 1.0 - abs(omega) / self.noload_speed)


def servo_from_class(cfg: dict, name: str) -> ServoSpec:
    c = cfg["servo_classes"][name]
    return ServoSpec(float(c["stall_torque_Nm"]), np.radians(60.0) / float(c["noload_s_per_60deg"]), float(c["mass_kg"]))


class LoopHydraulics:
    """Quasi-steady force model of one twin-syringe loop."""

    def __init__(self, cfg: dict, key: str, line_id: float | None = None, friction_scale: float = 1.0):
        self.cfg, self.key = cfg, key
        self.geo = LoopGeometry(cfg, key, wing_geometry(cfg))
        k = cfg["constants"]
        self.rho, self.mu = float(k["rho_liquid"]), float(k["mu_liquid"])
        self.p_atm, self.p_vap = float(k["p_atm"]), float(k["p_vapour_liquid"])
        c = cfg[key]
        self.line_id = float(line_id) if line_id else self.geo.line_id
        self.k_fit = float(c["lines"]["fittings_k"])
        self.rough = float(c["lines"]["roughness_m"])
        self.p_suction_limit = float(c["lines"]["min_abs_pressure_Pa"])
        seal = c["seal"]
        self.seal_run = float(seal["friction_per_m"]) * np.pi * self.geo.bore * friction_scale  # per syringe
        self.stiction = float(seal["stiction_factor"])
        self.travel = np.radians(float(c["servo"]["travel_deg"]))
        self.arm = self.geo.stroke / (2.0 * np.sin(self.travel))
        self.servo = servo_from_class(cfg, c["servo"]["class"])
        # software slew limit (section 6.4): shortest end-to-end travel the script may command, 0 = off
        self.slew_time = float(c["servo"].get("slew_time_s", 0.0))
        self.lengths = (self.geo.line_len_plus, self.geo.line_len_minus)
        line_area = np.pi / 4.0 * self.line_id**2
        # effective mass seen at the carriage: carriage + syringe liquid + line
        # liquid accelerated through the area ratio (inertance)
        self.m_eff = (self.geo.carriage_mass + self.rho * (self.geo.v_c + 2 * self.geo.dead)
                      + sum(self.rho * L * self.geo.area**2 / line_area for L in self.lengths))

    # -- forces ---------------------------------------------------------------
    def side_pressures(self, v) -> tuple:
        """Friction pressure loss [Pa] in the (plus, minus) line at carriage speed v
        (scalar or array)."""
        q = np.abs(v) * self.geo.area
        out = tuple(line_pressure_drop(q, self.line_id, L, self.k_fit, self.rho, self.mu, self.rough)
                    for L in self.lengths)
        return tuple(float(o) for o in out) if np.ndim(v) == 0 else out

    def resisting_force(self, v: float, moving: bool = True) -> float:
        """Force [N] opposing carriage motion at speed ``v`` (>= 0)."""
        dp = self.side_pressures(v)
        seal = 2.0 * self.seal_run * (1.0 if moving else self.stiction)
        return sum(dp) * self.geo.area + seal

    def constant_speed_case(self, travel_time: float) -> dict:
        """Loads for an idealised constant-speed end-to-end stroke."""
        v = self.geo.stroke / travel_time
        f = self.resisting_force(v)
        dp = self.side_pressures(v)
        return {
            "travel_time_s": travel_time, "speed_mps": v, "force_N": f,
            "torque_Nm": f * self.arm, "power_W": f * v,
            "dp_max_Pa": max(dp), "p_suction_min_Pa": self.p_atm - max(dp),
            "line_velocity_mps": v * self.geo.area / (np.pi / 4 * self.line_id**2),
        }

    # -- servo-limited stroke -------------------------------------------------
    def simulate_stroke(self, servo: ServoSpec | None = None, dt: float = 2e-4, slew_time: float | None = None) -> dict:
        """Integrate a full end-to-end stroke.

        Lever kinematics: carriage position s = R sin(theta), theta from
        -travel to +travel.

        ``slew_time`` = 0: step command, servo at full drive from the first
        instant (worst case for line pressures).
        ``slew_time`` > 0: the script ramps the commanded carriage position
        linearly over ``slew_time`` (section 6.4 slew limit) and the positional
        servo follows with a proportional loop that saturates at full drive
        beyond ``servo_model.proportional_band_deg`` of error.  Default: the
        loop's ``servo.slew_time_s``.

        Drive torque = stall * (drive - omega / omega_noload), i.e. the linear
        torque-speed curve at full drive.  Returns travel time and peak loads.
        """
        servo = servo or self.servo
        slew_time = self.slew_time if slew_time is None else float(slew_time)
        band = np.radians(float(self.cfg["servo_model"]["proportional_band_deg"]))
        R, m = self.arm, self.m_eff
        s_end = R * np.sin(self.travel)
        # a ramped stroke counts as complete within 1 % of the stroke from the end stop
        theta_end = self.travel if slew_time <= 0 else float(np.arcsin((s_end - 0.01 * self.geo.stroke) / R))
        theta, omega, t = -self.travel, 0.0, 0.0
        peak_force = peak_torque = peak_power = 0.0
        p_min = self.p_atm
        line_area = np.pi / 4.0 * self.line_id**2
        stalled = False
        while theta < theta_end:
            cos_t, sin_t = np.cos(theta), np.sin(theta)
            if slew_time > 0:
                s_cmd = min(-s_end + 2.0 * s_end * t / slew_time, s_end)
                drive = float(np.clip((np.arcsin(s_cmd / R) - theta) / band, -1.0, 1.0))
            else:
                drive = 1.0
            t_drive = servo.stall_torque * (drive - omega / servo.noload_speed)
            v = R * cos_t * omega
            inertia = m * (R * cos_t) ** 2 + 1e-9
            if omega <= 1e-9:  # at rest: must overcome seal stiction first
                f_res = self.resisting_force(0.0, moving=False)
                net = t_drive - f_res * R * cos_t
                if net <= 0.0 and drive >= 1.0:
                    stalled = True
                    break
                omega_dot = max(net, 0.0) / inertia
            else:
                f_res = self.resisting_force(v, moving=True)
                # (m R^2 cos^2) omega_dot = T - F_res R cos + m R^2 sin cos omega^2
                omega_dot = (t_drive - f_res * R * cos_t + m * R**2 * sin_t * cos_t * omega**2) / inertia
            accel = R * cos_t * omega_dot - R * sin_t * omega**2
            f_total = f_res + m * accel
            if omega > 1e-9 or omega_dot > 0.0:
                peak_force = max(peak_force, f_total)
                peak_torque = max(peak_torque, f_total * R * cos_t)
                peak_power = max(peak_power, f_total * v)
                dp = max(self.side_pressures(v)) + self.rho * max(self.lengths) * max(accel, 0.0) * self.geo.area / line_area
                p_min = min(p_min, self.p_atm - dp)
            omega = max(0.0, omega + omega_dot * dt)
            theta += omega * dt
            t += dt
            if t > 30.0:
                stalled = True
                break
        return {"travel_time_s": float("inf") if stalled else t, "stalled": stalled,
                "force_peak_N": peak_force, "torque_peak_Nm": peak_torque, "power_peak_W": peak_power,
                "p_suction_min_Pa": p_min, "cavitation_margin_Pa": p_min - self.p_vap,
                "suction_ok": bool(p_min >= self.p_suction_limit), "slew_time_s": slew_time,
                "servo_max_power_W": servo.max_power}

    def stroke_time_vs_torque(self, stall_torques: np.ndarray, noload_speed: float, dt: float = 1e-3,
                              t_max: float = 6.0) -> dict:
        """Vectorised version of :meth:`simulate_stroke` for a set of servo stall
        torques at one no-load speed (used by the trade study to size the servo
        for a target travel time).  Returns arrays over ``stall_torques``."""
        ts = np.asarray(stall_torques, dtype=float)
        R, m = self.arm, self.m_eff
        theta = np.full(ts.shape, -self.travel)
        omega = np.zeros(ts.shape)
        t_done = np.full(ts.shape, np.inf)
        p_min = np.full(ts.shape, self.p_atm)
        line_area = np.pi / 4.0 * self.line_id**2
        seal_run, seal_static = 2.0 * self.seal_run, 2.0 * self.seal_run * self.stiction
        for i in range(int(t_max / dt)):
            active = theta < self.travel
            if not active.any():
                break
            cos_t, sin_t = np.cos(theta), np.sin(theta)
            v = R * cos_t * omega
            dp = self.side_pressures(v)
            f_res = (dp[0] + dp[1]) * self.geo.area + np.where(v > 1e-6, seal_run, seal_static)
            t_drive = ts * np.maximum(0.0, 1.0 - omega / noload_speed)
            omega_dot = (t_drive - f_res * R * cos_t + m * R**2 * sin_t * cos_t * omega**2) / (m * (R * cos_t) ** 2 + 1e-9)
            accel = R * cos_t * omega_dot - R * sin_t * omega**2
            dp_tot = np.maximum(dp[0], dp[1]) + self.rho * max(self.lengths) * np.maximum(accel, 0.0) * self.geo.area / line_area
            p_min = np.where(active, np.minimum(p_min, self.p_atm - dp_tot), p_min)
            omega = np.where(active, np.maximum(0.0, omega + omega_dot * dt), omega)
            theta = np.where(active, theta + omega * dt, theta)
            t_done = np.where(active & (theta >= self.travel), (i + 1) * dt, t_done)
        return {"travel_time_s": t_done, "p_suction_min_Pa": p_min, "max_power_W": ts * noload_speed / 4.0}


# ---------------------------------------------------------------------------
# Selection rule for the line bore and the servo class of a loop
# ---------------------------------------------------------------------------
def size_loop(cfg: dict, key: str, id_candidates=None, classes=None) -> dict:
    """Lightest (line bore, servo class) combination that meets the selection
    rules of ``servo_model``:

    1. the end-to-end stroke completes within ``servo.travel_time_max_s``;
    2. stall torque >= ``torque_margin`` x torque of a constant-speed stroke in
       that time;
    3. the stroke still completes (in at most twice that time) with the seal
       friction multiplied by ``friction_robustness_factor``;
    4. the suction side stays above ``lines.min_abs_pressure_Pa``; if it does
       not at full servo effort, the shortest software slew time that fixes it
       is chosen (and must still meet rule 1).

    "Lightest" counts the servo, the tube walls and the liquid filling the
    lines.  Returns the choice and the table of all combinations."""
    import copy

    c = cfg[key]
    sm = cfg["servo_model"]
    ids = [float(v) for v in (id_candidates or c["lines"].get("id_candidates_m") or [c["lines"]["id_m"]])]
    names = list(classes or cfg["servo_classes"])
    t_max = float(c["servo"]["travel_time_max_s"])
    rows = []
    for d in ids:
        cc = copy.deepcopy(cfg)
        cc[key]["lines"]["id_m"] = d
        hyd = LoopHydraulics(cc, key)
        hyd_rough = LoopHydraulics(cc, key, friction_scale=float(sm["friction_robustness_factor"]))
        line_mass = sum((hyd.geo.tube_mass_per_m + hyd.rho * hyd.geo.line_area) * L for L in hyd.lengths)
        design = hyd.constant_speed_case(t_max)
        for name in names:
            servo = servo_from_class(cfg, name)
            slew = 0.0
            st = hyd.simulate_stroke(servo, dt=5e-4, slew_time=0.0)
            if not st["suction_ok"] and not st["stalled"]:
                for slew in np.arange(0.1, t_max + 1e-9, 0.1):
                    st = hyd.simulate_stroke(servo, dt=5e-4, slew_time=float(slew))
                    if st["suction_ok"]:
                        break
            rough = hyd_rough.simulate_stroke(servo, dt=5e-4, slew_time=float(slew))
            ok = {"travel_time": bool(st["travel_time_s"] <= t_max),
                  "torque_margin": bool(servo.stall_torque >= float(sm["torque_margin"]) * design["torque_Nm"]),
                  "friction_robust": bool(rough["travel_time_s"] <= 2.0 * t_max),
                  "suction": bool(st["suction_ok"])}
            rows.append({"line_id_mm": d * 1e3, "servo_class": name, "servo_mass_g": servo.mass * 1e3,
                         "line_mass_g": line_mass * 1e3, "total_g": (servo.mass + line_mass) * 1e3,
                         "travel_time_s": st["travel_time_s"], "slew_time_s": float(slew),
                         "travel_time_friction_x_s": rough["travel_time_s"],
                         "design_torque_Nm": design["torque_Nm"], "stall_torque_Nm": servo.stall_torque,
                         "torque_ratio": servo.stall_torque / design["torque_Nm"],
                         "p_suction_min_kPa": st["p_suction_min_Pa"] / 1e3, **{"ok_" + k: v for k, v in ok.items()},
                         "feasible": bool(all(ok.values()))})
    feas = [r for r in rows if r["feasible"]]
    best = min(feas, key=lambda r: (r["total_g"], r["travel_time_s"])) if feas else None
    return {"choice": best, "table": rows}


# ---------------------------------------------------------------------------
# Dynamic loop model for the 6-DOF simulation (vectorised over N runs)
# ---------------------------------------------------------------------------
class LoopDynamics:
    """One twin-syringe loop for N simultaneous runs.

    Servo and carriage (quasi-steady: the mechanical time constants are a few
    milliseconds, far below the simulation step):

    * full-effort speed from the torque balance  T_stall (1 - w / w_noload) =
      R cos(theta) [line loss(v) + seal friction + cell spring force];
    * small errors: w = error / small_signal_tau (position loop of the servo);
    * at rest the servo does not move until its error torque exceeds seal
      stiction (dead band);
    * a jammed unit does not move at all.

    Liquid (each half loop = one syringe + its line + its cell):

    * cell = linear spring around mid fill, p_c = (V_cell - V_mid) / C_cell;
    * syringe-side pressure p_s = p_c +- line loss;
    * the cell volume follows  V_cell = H + V_air(p_s) - V_chamber(x) - C_line p_s
      (H liquid in the half loop, V_air isothermal trapped air) through a first
      order lag tau = R_line * (C_line + dV_air/dp) — this is the lag between
      piston and cell mass asked for in work order section 5.2;
    * a leak removes liquid from a cell at a given rate while the cell holds any;
    * suction side: the minimum absolute pressure is recorded and compared with
      the vapour pressure (cavitation flag) — pressures are clamped there.

    Outputs: ``x`` piston position, ``v_cell`` (N,2) volume of the plus and minus
    cell, ``cell_liquid`` (N,2) the liquid in them (differs only when trapped air sits in a cell), ``half_liq`` (N,2) liquid per half loop, ``current`` servo
    current estimate, ``q_cell`` (N,2) flow into each cell, ``v_carriage``."""

    def __init__(self, cfg: dict, key: str, n: int, speed_scale=1.0, friction_scale=1.0):
        self.h = LoopHydraulics(cfg, key)
        h, geo = self.h, self.h.geo
        self.geo, self.n, self.key = geo, n, key
        sm = cfg["servo_model"]
        cls = cfg["servo_classes"][cfg[key]["servo"]["class"]]
        self.travel = h.travel
        self.sin_t = np.sin(h.travel)
        # adjustable mechanical end stops of the carriage (share of the stroke each way)
        self.x_stop = float(cfg[key].get("end_stop", {}).get("fraction", 1.0))
        self.theta_stop = float(np.arcsin(min(self.x_stop, 1.0) * self.sin_t))
        self.R, self.A = h.arm, geo.area
        self.t_stall = h.servo.stall_torque
        self.w_nl = h.servo.noload_speed * np.broadcast_to(np.asarray(speed_scale, dtype=float), (n,)).copy()
        self.band = np.radians(float(sm["proportional_band_deg"]))
        self.tau_ss = float(sm["small_signal_tau_s"])
        self.i_idle, self.i_stall = float(sm["idle_current_a"]), float(cls.get("stall_current_a", 2.5))
        fs = np.broadcast_to(np.asarray(friction_scale, dtype=float), (n,))
        self.f_seal = 2.0 * h.seal_run * fs
        self.stiction = h.stiction
        v_max = 1.5 * self.R * float(np.max(self.w_nl))
        self.v_grid = np.linspace(0.0, v_max, 240)
        dp = h.side_pressures(self.v_grid)
        self.dp_tab = (np.asarray(dp[0]), np.asarray(dp[1]))
        self.f_tab = (self.dp_tab[0] + self.dp_tab[1]) * self.A
        line_area = np.pi / 4.0 * h.line_id**2
        self.r_lam = np.array([128.0 * h.mu * L / (np.pi * h.line_id**4) for L in h.lengths])
        self.c_line = np.array(geo.line_compliance)
        self.c_cell = geo.cell_compliance
        self.v_mid = 0.5 * geo.v_c + geo.residual
        self.v_cell_max = geo.v_c + geo.residual + 2e-6
        self.p_atm, self.p_vap = h.p_atm, h.p_vap
        self.p_limit = h.p_suction_limit
        self.line_area = line_area
        # state
        self.theta = np.zeros(n)
        self.omega = np.zeros(n)
        self.v_cell = np.full((n, 2), self.v_mid)
        self.half_liq = np.full((n, 2), geo.half_volume)
        self.air = np.zeros((n, 2))          # trapped air per half loop, volume at atmospheric pressure
        self.air_in_cell = np.zeros((n, 2))  # 1 = that air sits in the cell, 0 = in the syringe / line
        self.air_now = np.zeros((n, 2))      # its volume at the current pressure
        self.leak = np.zeros((n, 2))
        self.jam = np.zeros(n, dtype=bool)
        # outputs
        self.current = np.full(n, self.i_idle)
        self.q_cell = np.zeros((n, 2))
        self.v_carriage = np.zeros(n)
        self.p_abs_min = np.full(n, self.p_atm)
        self.cavitation = np.zeros(n, dtype=bool)
        self.leaked = np.zeros((n, 2))

    @property
    def x(self):
        return np.sin(self.theta) / self.sin_t

    def set_air(self, volume, side=None, in_cell: bool = False, idx=None) -> None:
        """Replace liquid by trapped air (volume at atmospheric pressure) in one or
        both half loops of the runs ``idx`` (default all).  ``in_cell``: the bubble
        sits in the cell (liquid is missing at the cell) instead of in the syringe
        or line (liquid is missing at the unit)."""
        rows = slice(None) if idx is None else idx
        for k in ((0, 1) if side is None else (side,)):
            self.half_liq[rows, k] -= volume - self.air[rows, k]
            self.air[rows, k] = volume
            self.air_in_cell[rows, k] = 1.0 if in_cell else 0.0
        self.air_now = self.air.copy()
        self.v_cell = self._v_static()

    @property
    def cell_liquid(self):
        """Liquid in the plus and minus cell (N,2): cell volume minus the trapped air that sits in the cell."""
        return np.maximum(self.v_cell - self.air_in_cell * self.air_now, 0.0)

    def set_x(self, x) -> None:
        self.theta = np.arcsin(np.clip(x, -self.x_stop, self.x_stop) * self.sin_t) * np.ones(self.n)
        self.v_cell = self._v_static()

    def _chamber(self, x):
        geo = self.geo
        return np.stack([0.5 * geo.v_c * (1 - x) + geo.dead, 0.5 * geo.v_c * (1 + x) + geo.dead], axis=1)

    def _v_static(self):
        return np.clip(self.half_liq + self.air - self._chamber(self.x), 0.0, self.v_cell_max)

    def step(self, x_cmd, dt: float) -> None:
        th_cmd = np.arcsin(np.clip(x_cmd, -self.x_stop, self.x_stop) * self.sin_t)
        err = th_cmd - self.theta
        d = np.sign(err)
        aerr = np.abs(err)
        cos_t = np.cos(self.theta)
        arm = self.R * cos_t
        p_c = (self.v_cell - self.v_mid) / self.c_cell
        f_el = self.A * (p_c[:, 0] - p_c[:, 1])  # opposes motion towards +x when positive
        f_static = self.f_seal + d * f_el

        def net(w):
            return self.t_stall * (1.0 - w / self.w_nl) - arm * (np.interp(arm * w, self.v_grid, self.f_tab) + f_static)

        lo = np.zeros(self.n)
        hi = 1.4 * self.w_nl
        for _ in range(13):
            mid = 0.5 * (lo + hi)
            pos = net(mid) > 0.0
            lo = np.where(pos, mid, lo)
            hi = np.where(pos, hi, mid)
        w_full = np.where(net(np.zeros(self.n)) > 0.0, lo, 0.0)
        t_err = self.t_stall * np.minimum(aerr / self.band, 1.0)
        breakaway = arm * (self.f_seal * self.stiction + d * f_el)
        moving = (np.abs(self.omega) > 1e-3) | (t_err > breakaway)
        w = np.minimum(np.minimum(w_full, aerr / self.tau_ss), aerr / dt) * moving
        w = np.where(self.jam, 0.0, w)
        self.omega = d * w
        self.theta = np.clip(self.theta + self.omega * dt, -self.theta_stop, self.theta_stop)
        v = arm * self.omega
        self.v_carriage = v
        av, sgn = np.abs(v), np.sign(v)
        dp = np.stack([np.interp(av, self.v_grid, self.dp_tab[0]), np.interp(av, self.v_grid, self.dp_tab[1])], axis=1)
        p_s = p_c + np.stack([sgn, -sgn], axis=1) * dp
        p_abs = self.p_atm + p_s
        self.p_abs_min = np.minimum(self.p_abs_min, p_abs.min(axis=1))
        self.cavitation |= p_abs.min(axis=1) < self.p_vap
        p_abs = np.maximum(p_abs, self.p_vap)
        p_s = p_abs - self.p_atm
        # leak: liquid leaves a cell while the cell holds any
        out = np.where(self.v_cell > 1e-7, self.leak * dt, 0.0)
        out = np.minimum(out, np.maximum(self.half_liq, 0.0))
        self.half_liq = self.half_liq - out
        self.leaked = self.leaked + out
        # cell volume target and lag
        self.air_now = self.air * self.p_atm / p_abs
        v_t = self.half_liq - self._chamber(self.x) + self.air_now - self.c_line * p_s
        v_t = np.clip(v_t, 0.0, np.minimum(self.v_cell_max, np.maximum(self.half_liq, 0.0) + self.air_in_cell * self.air_now))
        q = self.A * av
        r_eff = np.maximum(dp / np.maximum(q, 1e-9)[:, None], self.r_lam)
        c_tot = self.c_line + self.air * self.p_atm / p_abs**2
        tau = r_eff * c_tot
        alpha = 1.0 - np.exp(-dt / np.maximum(tau, 1e-6))
        new = self.v_cell + alpha * (v_t - self.v_cell)
        self.q_cell = (new - self.v_cell) / dt
        self.v_cell = new
        # servo current estimate: proportional to the torque delivered
        torque = arm * (np.interp(av, self.v_grid, self.f_tab) + self.f_seal + d * f_el)
        torque = np.where(w > 0, torque, np.abs(arm * f_el))  # holding against the cell spring
        self.current = self.i_idle + (self.i_stall - self.i_idle) * np.clip(np.abs(torque) / self.t_stall, 0.0, 1.0)

    def relative_momentum(self, rho: float):
        """Angular momentum about the body origin of the liquid and parts moving
        relative to the airframe [kg m^2/s], (N,3): line flows rho Q (a x b) and
        the carriage with the syringe liquid columns."""
        geo = self.geo
        a = geo.unit_pos
        h = rho * (self.q_cell[:, 0:1] * np.cross(a, geo.cell_plus)[None, :] + self.q_cell[:, 1:2] * np.cross(a, geo.cell_minus)[None, :])
        m_moving = geo.carriage_mass + rho * np.maximum(self.half_liq - self.cell_liquid, 0.0).sum(axis=1)
        return h + (m_moving * self.v_carriage)[:, None] * np.cross(a, geo.axis)[None, :]
