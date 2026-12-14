"""Reduced-order roll model for the Phase-1 trade study (S13).

One rotational degree of freedom (bank angle) plus the actuator:

    I_xx p_dot = -L_p (p - p_gust) + L_beta beta_gust + n M_max x_cell
    phi_dot    = p                      n = 1 / cos(phi)  (level turn)

The liquid moment commands roll *rate*; holding a bank needs the piston back
near centre (work order section 5.5).  The controller has the same structure as
the roll channel planned for the Lua script:

    p_des = clip(K_phi (phi_cmd - phi), +-p_lim)
    x_cmd = clip((p_des + K_p (p_des - p)) / p_ss, +-1)

where p_ss = M_max / L_p is the steady roll rate at full piston travel.  The
piston is rate limited (end-to-end travel time) and the liquid follows it with
a small first-order lag.

This is a screening model: no sideslip dynamics, no spiral/dihedral coupling,
no pitch.  Requirements R-01/R-02 are verified with the 6-DOF model in Phase 2;
here the numbers only rank configurations.  Everything is vectorised over
arbitrary leading array dimensions and metrics are accumulated on line so that
large batches do not need the full time histories in memory.
"""
from __future__ import annotations

from dataclasses import dataclass

import numpy as np

DT = 0.005
CTRL_DIV = 4  # controller runs every 4th step = 50 Hz (work order section 6.2)
TAU_ACT = 0.03  # s, small-signal servo lag (EST)
TAU_HYD = 0.05  # s, piston -> cell lag (EST; refined by the hydraulic model in Phase 2)
P_LIM_FRACTION = 0.8  # commanded roll-rate limit as a fraction of p_ss

K_PHI_GRID = np.array([0.6, 1.0, 1.5, 2.0, 3.0, 4.0, 6.0])  # 1/s
K_P_GRID = np.array([0.0, 0.5, 1.0, 2.0])  # -


@dataclass
class RollPlant:
    ixx: np.ndarray
    lp: np.ndarray  # N m s / rad (positive)
    m_max: np.ndarray  # N m at full piston travel, 1 g
    l_beta: np.ndarray  # N m / rad (negative for positive dihedral effect)
    travel_time: np.ndarray  # s end to end
    rate_mismatch: np.ndarray  # 0 for a positional servo; > 0 for an open-loop actuator without feedback

    @property
    def p_ss(self):
        return self.m_max / self.lp

    def expand(self) -> "RollPlant":
        """Add a trailing axis so the plant broadcasts against a gain / seed axis."""
        return RollPlant(*(np.asarray(getattr(self, f), dtype=float)[..., None]
                           for f in ("ixx", "lp", "m_max", "l_beta", "travel_time", "rate_mismatch")))


def simulate(plant: RollPlant, k_phi, k_p, phi_cmd: float, phi0: float, duration: float, band: float,
             p_gust: np.ndarray | None = None, beta_gust: np.ndarray | None = None, store: bool = False,
             x_open_loop: float | None = None, level_turn: bool = True) -> dict:
    """Simulate; plant fields, gains and gust series broadcast against each other.

    ``p_gust`` / ``beta_gust``: arrays (..., n_steps) or None for still air.
    ``x_open_loop``: hold this piston command instead of running the controller
    (used by the analytic checks).  ``level_turn=False`` keeps the load factor
    at 1 instead of 1/cos(phi).
    Returns on-line metrics (overshoot as a fraction of the commanded step,
    settling time into +-band, maximum and RMS deviation from the command) and,
    with ``store=True``, the bank-angle and piston histories.
    """
    n_steps = int(round(duration / DT))
    shape = np.broadcast(plant.ixx, plant.lp, plant.m_max, plant.travel_time, k_phi, k_p).shape
    if p_gust is not None:
        shape = np.broadcast_shapes(shape, p_gust.shape[:-1])
    phi = np.full(shape, phi0, dtype=float)
    p = np.zeros(shape)
    x = np.zeros(shape)  # true piston position
    x_hat = np.zeros(shape)  # position the controller believes (differs only without feedback)
    x_cell = np.zeros(shape)
    x_cmd = np.zeros(shape)
    rate = 2.0 / plant.travel_time
    p_ss = plant.p_ss
    p_lim = P_LIM_FRACTION * p_ss
    phi_max = np.full(shape, -np.inf)
    last_out = np.full(shape, -1, dtype=int)
    max_dev = np.zeros(shape)
    sum_sq = np.zeros(shape)
    x_abs_max = np.zeros(shape)
    if store:
        hist = np.empty(shape + (n_steps,))
        x_hist = np.empty(shape + (n_steps,))
    for i in range(n_steps):
        if x_open_loop is not None:
            x_cmd = np.full(shape, float(x_open_loop))
        elif i % CTRL_DIV == 0:
            p_des = np.clip(k_phi * (phi_cmd - phi), -p_lim, p_lim)
            x_cmd = np.clip((p_des + k_p * (p_des - p)) / p_ss, -1.0, 1.0)
        xdot_hat = np.clip((x_cmd - x_hat) / TAU_ACT, -rate, rate)
        x_hat = x_hat + xdot_hat * DT
        x = np.clip(x + xdot_hat * (1.0 + plant.rate_mismatch * np.sign(xdot_hat)) * DT, -1.0, 1.0)
        x_cell = x_cell + (x - x_cell) * DT / TAU_HYD
        pg = 0.0 if p_gust is None else p_gust[..., i]
        bg = 0.0 if beta_gust is None else beta_gust[..., i]
        n = 1.0 / np.cos(np.clip(phi, -1.2, 1.2)) if level_turn else 1.0
        p_dot = (-plant.lp * (p - pg) + plant.l_beta * bg + n * plant.m_max * x_cell) / plant.ixx
        p = p + p_dot * DT
        phi = phi + p * DT
        dev = np.abs(phi - phi_cmd)
        phi_max = np.maximum(phi_max, phi)
        last_out = np.where(dev > band, i, last_out)
        max_dev = np.maximum(max_dev, dev)
        sum_sq += dev**2
        x_abs_max = np.maximum(x_abs_max, np.abs(x))
        if store:
            hist[..., i] = phi
            x_hist[..., i] = x
    settle = np.where(last_out >= n_steps - 1, np.inf, (last_out + 1) * DT)
    step = phi_cmd - phi0
    out = {"overshoot": np.maximum(phi_max - phi_cmd, 0.0) / step if step != 0 else np.zeros(shape),
           "settle_time": settle, "max_dev": max_dev, "rms_dev": np.sqrt(sum_sq / n_steps), "x_abs_max": x_abs_max,
           "p_final": p, "x_final": x, "x_hat_final": x_hat}
    if store:
        out.update({"t": (np.arange(n_steps) + 1) * DT, "phi": hist, "x": x_hist})
    return out


def tune_and_score(plant: RollPlant, cmd: float, band: float, overshoot_max: float, duration: float = 10.0) -> dict:
    """Grid-search the two gains per configuration and pick the fastest settling
    bank capture whose overshoot stays below half the allowed value (margin)."""
    kphi, kp = np.meshgrid(K_PHI_GRID, K_P_GRID, indexing="ij")
    kphi, kp = kphi.ravel(), kp.ravel()
    met = simulate(plant.expand(), kphi, kp, cmd, 0.0, duration, band)
    ok = met["overshoot"] <= 0.5 * overshoot_max
    cost = np.where(ok, met["settle_time"], 1e3 + met["overshoot"])
    best = np.argmin(cost, axis=-1)
    idx = np.arange(cost.shape[0])
    return {"k_phi": kphi[best], "k_p": kp[best], "overshoot": met["overshoot"][idx, best],
            "settle_time": met["settle_time"][idx, best]}
