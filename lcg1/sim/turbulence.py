"""Dryden turbulence (MIL-F-8785C low-altitude model) and steady wind.

Used by the reduced-order roll study (S13) in Phase 1 and by the 6-DOF
simulation in Phase 2.

The vertical intensity ``sigma_w`` is an input (R-02 specifies ~0.5 m/s);
the horizontal intensities and the scale lengths follow the low-altitude
relations (altitude h in feet inside the formulas):

    L_w = h                         L_u = L_v = h / (0.177 + 0.000823 h)^1.2
    sigma_u = sigma_v = sigma_w / (0.177 + 0.000823 h)^0.4

Shaping filters (driven by white noise of unit one-sided PSD per rad/s):

    H_u = sigma_u sqrt(2 L_u / (pi V)) / (1 + L_u/V s)
    H_v = sigma_v sqrt(L_v / (pi V)) (1 + sqrt(3) L_v/V s) / (1 + L_v/V s)^2     (same form for w)
    H_p = sigma_w sqrt(0.8 / V) (pi / (4 b))^(1/6) / (L_w^(1/3) (1 + 4 b / (pi V) s))
"""
from __future__ import annotations

from dataclasses import dataclass

import numpy as np
from scipy import signal

_FT = 0.3048


@dataclass(frozen=True)
class DrydenParams:
    sigma_u: float
    sigma_v: float
    sigma_w: float
    l_u: float
    l_v: float
    l_w: float


def dryden_params(sigma_w: float, altitude_m: float) -> DrydenParams:
    h_ft = max(altitude_m, 3.0) / _FT
    denom = 0.177 + 0.000823 * h_ft
    l_uv = h_ft / denom**1.2 * _FT
    s_uv = sigma_w / denom**0.4
    return DrydenParams(s_uv, s_uv, sigma_w, l_uv, l_uv, h_ft * _FT)


def _filter(num, den, n_steps: int, dt: float, rng: np.random.Generator, n_series: int) -> np.ndarray:
    """Run white noise through a continuous filter (exact ZOH discretisation).

    Returns (n_series, n_steps).  White noise variance pi/dt gives unit
    one-sided PSD per rad/s.
    """
    if not np.any(np.asarray(num, dtype=float)):
        return np.zeros((n_series, n_steps))
    a, b, c, d = signal.tf2ss(num, den)
    ad, bd, cd, dd, _ = signal.cont2discrete((a, b, c, d), dt, method="zoh")
    noise = rng.standard_normal((n_series, n_steps)) * np.sqrt(np.pi / dt)
    x = np.zeros((n_series, ad.shape[0]))
    out = np.empty((n_series, n_steps))
    for k in range(n_steps):
        out[:, k] = x @ cd[0] + dd[0, 0] * noise[:, k]
        x = x @ ad.T + noise[:, k : k + 1] * bd[:, 0]
    return out


def gust_series(params: DrydenParams, v: float, span: float, n_steps: int, dt: float, seed: int,
                n_series: int = 1) -> dict:
    """Time series of the body-axis gust components u, v, w [m/s] and the roll gust p [rad/s]."""
    rng = np.random.default_rng(seed)
    tu, tv, tw = params.l_u / v, params.l_v / v, params.l_w / v
    out = {"u": _filter([params.sigma_u * np.sqrt(2 * params.l_u / (np.pi * v))], [tu, 1.0], n_steps, dt, rng, n_series)}
    for key, sig, length, tau in (("v", params.sigma_v, params.l_v, tv), ("w", params.sigma_w, params.l_w, tw)):
        gain = sig * np.sqrt(length / (np.pi * v))
        out[key] = _filter([gain * np.sqrt(3.0) * tau, gain], [tau**2, 2 * tau, 1.0], n_steps, dt, rng, n_series)
    gain_p = params.sigma_w * np.sqrt(0.8 / v) * (np.pi / (4 * span)) ** (1.0 / 6.0) / params.l_w ** (1.0 / 3.0)
    out["p"] = _filter([gain_p], [4 * span / (np.pi * v), 1.0], n_steps, dt, rng, n_series)
    return out
