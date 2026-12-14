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
