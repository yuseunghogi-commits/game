"""Electric propulsion model: battery + ESC + brushed-equivalent motor + propeller.

The propeller is described by polynomial thrust and power coefficients in the
YAML (``propulsion.prop``); the motor by Kv, winding resistance and no-load
current.  All of these are generic class estimates (TODO-VERIFY) until replaced
by the manufacturer's data or a static thrust test.
"""
from __future__ import annotations

import numpy as np
from scipy.optimize import brentq


class Propulsion:
    def __init__(self, cfg: dict):
        p = cfg["propulsion"]
        self.rho = float(cfg["constants"]["rho_air"])
        self.d = float(p["prop"]["diameter_m"])
        self.ct = np.array(p["prop"]["ct_poly"], dtype=float)
        self.cp = np.array(p["prop"]["cp_poly"], dtype=float)
        self.kv = float(p["motor"]["kv_rpm_per_v"]) * 2 * np.pi / 60.0  # rad/s per volt
        self.r_m = float(p["motor"]["r_ohm"])
        self.i0 = float(p["motor"]["i0_a"])
        self.v_batt = float(p["battery"]["v_nominal"])
        self.r_src = float(p["battery"]["r_internal_ohm"]) + float(p["esc"]["r_ohm"])
        self.i_max = float(p["esc"]["max_current_a"])
        self.capacity_ah = float(p["battery"]["capacity_ah"])
        self.pos = np.array(p["thrust_pos_m"], dtype=float)

    def _coeff(self, poly, j):
        return poly[0] + poly[1] * j + poly[2] * j**2

    def prop(self, n: float, v: float) -> tuple[float, float]:
        """Thrust [N] and shaft power [W] at ``n`` rev/s and airspeed ``v``."""
        j = v / max(n * self.d, 1e-9)
        thrust = self._coeff(self.ct, j) * self.rho * n**2 * self.d**4
        power = max(self._coeff(self.cp, j), 1e-4) * self.rho * n**3 * self.d**5
        return thrust, power

    def operating_point(self, throttle: float, v: float) -> dict:
        """Solve motor / propeller equilibrium at a throttle setting (0..1)."""
        v_cmd = throttle * self.v_batt

        def residual(n):
            _, power = self.prop(n, v)
            omega = 2 * np.pi * n
            torque = power / max(omega, 1e-9)
            current = torque * self.kv + self.i0
            v_motor = v_cmd - current * throttle**2 * self.r_src  # source drop reflected through the ESC duty
            return v_motor - current * self.r_m - omega / self.kv

        n_hi = v_cmd * self.kv / (2 * np.pi)
        if residual(1e-3) <= 0:
            n = 0.0
        else:
            n = brentq(residual, 1e-3, n_hi * 1.2)
        thrust, power = self.prop(n, v)
        omega = 2 * np.pi * n
        current = power / max(omega, 1e-9) * self.kv + self.i0 if n > 0 else 0.0
        return {"rev_per_s": n, "rpm": n * 60.0, "thrust_N": thrust, "shaft_power_W": power,
                "motor_current_A": current, "battery_current_A": current * throttle,
                "electrical_power_W": current * throttle * self.v_batt}

    def static_thrust(self) -> dict:
        return self.operating_point(1.0, 0.0)

    def throttle_for_thrust(self, thrust: float, v: float) -> dict:
        full = self.operating_point(1.0, v)
        if thrust >= full["thrust_N"]:
            return {**full, "throttle": 1.0, "saturated": True}
        thr = brentq(lambda th: self.operating_point(th, v)["thrust_N"] - thrust, 0.02, 1.0)
        return {**self.operating_point(thr, v), "throttle": thr, "saturated": False}


class PropBatch:
    """Vectorised propulsion for N simultaneous runs (6-DOF simulation).

    The motor/propeller equilibrium speed is tabulated over (throttle,
    airspeed) with :meth:`Propulsion.operating_point`; the shaft speed follows
    it with a first-order lag (``propulsion.motor.tau_s``).  Thrust and shaft
    torque come from the propeller polynomials at the current speed.

    Torque reaction: the air resists the propeller with torque Q about the
    shaft, so the aircraft feels ``-rotation_sign * Q`` about body x.  The
    angular momentum ``rotation_sign * I * omega`` along body x gives the
    gyroscopic and spin-up terms (handled by the dynamics as relative angular
    momentum)."""

    def __init__(self, cfg: dict, n: int, thrust_scale=None):
        self.base = Propulsion(cfg)
        b = self.base
        p = cfg["propulsion"]
        self.n_runs = n
        self.thr_grid = np.linspace(0.0, 1.0, 21)
        self.v_grid = np.linspace(0.0, 34.0, 18)
        self.table = np.array([[b.operating_point(float(t), float(v))["rev_per_s"] if t > 0 else 0.0
                                for v in self.v_grid] for t in self.thr_grid])
        self.tau = float(p["motor"].get("tau_s", 0.15))
        self.inertia = float(p["prop"].get("inertia_kgm2", 0.0))
        self.sign = float(p["prop"].get("rotation_sign", 1.0))
        self.pos = np.array(p["thrust_pos_m"], dtype=float)
        self.scale = np.ones(n) if thrust_scale is None else np.asarray(thrust_scale, dtype=float)
        self.rev = np.zeros(n)

    def n_steady(self, throttle, v):
        t = np.clip(throttle, 0.0, 1.0) * (len(self.thr_grid) - 1)
        u = np.clip(v, 0.0, self.v_grid[-1]) / self.v_grid[-1] * (len(self.v_grid) - 1)
        i = np.minimum(t.astype(int), len(self.thr_grid) - 2)
        j = np.minimum(u.astype(int), len(self.v_grid) - 2)
        ft, fu = t - i, u - j
        tab = self.table
        return ((1 - ft) * (1 - fu) * tab[i, j] + ft * (1 - fu) * tab[i + 1, j]
                + (1 - ft) * fu * tab[i, j + 1] + ft * fu * tab[i + 1, j + 1])

    def set_steady(self, throttle, v) -> None:
        self.rev = self.n_steady(throttle, v)

    def step(self, throttle, v, dt: float) -> None:
        self.rev = self.rev + (self.n_steady(throttle, v) - self.rev) * (1.0 - np.exp(-dt / self.tau))

    def thrust_torque(self, v, rev=None):
        """Thrust [N] and shaft torque [N m] at the current shaft speed."""
        b = self.base
        n = np.maximum(self.rev if rev is None else rev, 1e-3)
        j = np.clip(v, 0.0, None) / (n * b.d)
        ct = np.maximum(b.ct[0] + b.ct[1] * j + b.ct[2] * j**2, -0.05)
        cp = np.maximum(b.cp[0] + b.cp[1] * j + b.cp[2] * j**2, 1e-4)
        thrust = self.scale * ct * b.rho * n**2 * b.d**4
        torque = self.scale * cp * b.rho * n**2 * b.d**5 / (2 * np.pi)
        return thrust, torque

    def momentum(self):
        """Angular momentum of the rotating parts about body x [kg m^2/s]."""
        return self.sign * self.inertia * 2 * np.pi * self.rev
