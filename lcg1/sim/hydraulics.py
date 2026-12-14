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

    def __init__(self, cfg: dict, key: str, line_id: float | None = None):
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
        self.seal_run = float(seal["friction_per_m"]) * np.pi * self.geo.bore  # per syringe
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
