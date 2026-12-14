"""Spray system model (work order section 5.4).

* :class:`SprayBatch` — pump flow vs PWM (calibration curve in the YAML) with a
  first-order build-up, tank depletion with dry-run stop, nozzle reaction
  force.  Vectorised over N runs for the 6-DOF simulation.
* :func:`droplet_trajectory` / :func:`footprint` — ballistic droplets (three
  sizes) with drag, released from the nozzles in a flat fan, drifting with a
  steady cross wind: swath width and deposition per metre of track.

The CG effect of a mis-positioned tank is part of the mass model
(``spray_pos_error`` / ``FastMass(bag_error=...)``) and is evaluated in S1, S6,
S7 and S12.

Not modelled: evaporation, propeller wash and wing wake, turbulence dispersion,
droplet break-up.  The footprint is a first estimate for planning the spray
calibration test, not a deposition prediction.
"""
from __future__ import annotations

import numpy as np

from .geometry import wing_geometry


class SprayBatch:
    def __init__(self, cfg: dict, n: int, volume=None):
        sp = cfg["spray"]
        self.rho = float(cfg["constants"]["rho_liquid"])
        curve = np.array(sp["pump"]["curve"], dtype=float)
        self.pwm_pts, self.flow_pts = curve[:, 0], curve[:, 1]
        self.tau = float(sp["pump"]["tau_s"])
        self.capacity = float(sp["tank_max_m3"])
        self.flow_nominal = float(sp["flow_nominal_m3_s"])
        self.pwm_nominal = float(np.interp(self.flow_nominal, self.flow_pts, self.pwm_pts))
        nz = sp["nozzle"]
        self.n_nozzles = int(nz["count"])
        self.orifice_area = np.pi / 4.0 * float(nz["orifice_diameter_m"]) ** 2
        d = np.array(nz["direction"], dtype=float)
        self.direction = d / np.linalg.norm(d)
        wing = wing_geometry(cfg)
        right = wing.station(float(nz["eta"]), 0.60, +1, 0.020)
        self.nozzle_pos = np.array([right[0], 0.0, right[2]])  # mean position of the symmetric pair
        self.nozzle_y = float(right[1])
        self.n = n
        self.volume = np.full(n, float(sp["tank_nominal_m3"]) if volume is None else 0.0) + (0.0 if volume is None else np.asarray(volume, dtype=float))
        self.flow = np.zeros(n)
        self.stuck_on = np.zeros(n, dtype=bool)
        self.sprayed = np.zeros(n)
        self.flow_scale = np.ones(n)   # real pump flow / calibration curve (the script only knows the curve)

    def flow_for_pwm(self, pwm):
        return np.interp(pwm, self.pwm_pts, self.flow_pts)

    def step(self, pwm, dt: float) -> None:
        """``pwm`` (N,) pump command 0..1 from the controller (0 = off)."""
        pwm = np.where(self.stuck_on, 1.0, pwm)
        target = np.where(self.volume > 0.0, self.flow_for_pwm(pwm) * self.flow_scale, 0.0)
        self.flow = self.flow + (target - self.flow) * (1.0 - np.exp(-dt / self.tau))
        out = np.minimum(self.flow * dt, self.volume)
        self.volume = self.volume - out
        self.sprayed = self.sprayed + out
        self.flow = np.where(self.volume <= 0.0, 0.0, self.flow)

    def jet_speed(self, flow=None):
        flow = self.flow if flow is None else flow
        return flow / (self.n_nozzles * self.orifice_area)

    def reaction_force(self):
        """Body-axis force [N] (N,3) on the aircraft: -m_dot * v_jet * direction."""
        return -(self.rho * self.flow * self.jet_speed())[:, None] * self.direction[None, :]


# ---------------------------------------------------------------------------
# Droplet footprint
# ---------------------------------------------------------------------------
def droplet_trajectory(diameter: float, v0: np.ndarray, height: float, wind: np.ndarray, rho_air: float = 1.225,
                       mu_air: float = 1.789e-5, rho_liquid: float = 1000.0, g: float = 9.80665, dt: float = 2e-3,
                       t_max: float = 400.0) -> dict:
    """Integrate one droplet from release to the ground.

    ``v0`` release velocity in ground axes [forward, lateral, down] (m/s),
    ``wind`` steady wind [forward, lateral, 0].  Drag: Schiller-Naumann sphere
    correlation.  Semi-implicit in the drag term (stable for small droplets).
    Returns landing offset from the release point and the time of flight."""
    m = rho_liquid * np.pi / 6.0 * diameter**3
    area = np.pi / 4.0 * diameter**2
    v = np.array(v0, dtype=float)
    pos = np.zeros(3)
    t = 0.0
    while pos[2] < height and t < t_max:
        rel = v - wind
        speed = float(np.linalg.norm(rel))
        re = max(rho_air * speed * diameter / mu_air, 1e-9)
        cd = 24.0 / re * (1.0 + 0.15 * re**0.687) if re < 1000.0 else 0.44
        k = 0.5 * rho_air * cd * area * speed / m  # drag rate [1/s]
        acc_g = np.array([0.0, 0.0, g * (1.0 - rho_air / rho_liquid)])
        v = (v + dt * (acc_g + k * wind)) / (1.0 + dt * k)
        pos = pos + v * dt
        t += dt
    return {"x": float(pos[0]), "y": float(pos[1]), "time_s": t, "v_impact": float(np.linalg.norm(v)),
            "landed": bool(pos[2] >= height)}


def footprint(cfg: dict, airspeed: float, agl: float, crosswind: float, n_fan: int = 9) -> dict:
    """Swath and deposition estimate for straight and level spraying.

    Droplets leave each nozzle at the jet speed inside a flat fan (spanwise
    spread ``fan_angle_deg``) about the nozzle direction, on top of the aircraft
    speed.  For each droplet size: lateral landing positions of the fan edges of
    both nozzles, downwind drift and along-track lag.  Swath width per size =
    lateral extent of the landing points; deposition = flow / airspeed."""
    sp, k = cfg["spray"], cfg["constants"]
    batch = SprayBatch(cfg, 1)
    flow = batch.flow_nominal
    v_jet = float(batch.jet_speed(np.array([flow]))[0])
    fan = np.radians(float(sp["nozzle"]["fan_angle_deg"]))
    d0 = batch.direction
    wind = np.array([0.0, crosswind, 0.0])
    rows = []
    for diameter, frac in zip(sp["droplets"]["diameters_m"], sp["droplets"]["volume_fractions"]):
        ys, xs, ts = [], [], []
        for side in (+1, -1):
            for ang in np.linspace(-fan / 2, fan / 2, n_fan):
                # rotate the jet direction about the body x axis by the fan angle
                d = np.array([d0[0], d0[2] * np.sin(ang), d0[2] * np.cos(ang)])
                v0 = np.array([airspeed, 0.0, 0.0]) + v_jet * d
                tr = droplet_trajectory(float(diameter), v0, agl, wind, k["rho_air"], k["mu_air"], k["rho_liquid"], k["g"])
                ys.append(side * batch.nozzle_y + tr["y"])
                xs.append(tr["x"])
                ts.append(tr["time_s"])
        rows.append({"diameter_um": float(diameter) * 1e6, "volume_fraction": float(frac), "fall_time_s": float(np.mean(ts)),
                     "drift_m": float(np.mean(ys)), "swath_m": float(max(ys) - min(ys)),
                     "forward_carry_m": float(np.mean(xs)), "y_min": float(min(ys)), "y_max": float(max(ys))})
    y_lo, y_hi = min(r["y_min"] for r in rows), max(r["y_max"] for r in rows)
    dep = flow / airspeed  # m^3 per metre of track
    mean_swath = sum(r["volume_fraction"] * r["swath_m"] for r in rows)
    return {"airspeed": airspeed, "agl_m": agl, "crosswind": crosswind, "jet_speed": v_jet, "flow_m3_s": flow,
            "deposition_ml_per_m": dep * 1e6, "sizes": rows, "footprint_width_all_sizes_m": y_hi - y_lo,
            "swath_volume_weighted_m": mean_swath,
            "deposition_ml_per_m2_in_swath": dep * 1e6 / max(mean_swath, 1e-9)}
