"""Independent hand checks (no lattice): classical lifting-line theory.

Used by S16 to decide which lattice predicts the yawing moment of differential
elevon correctly, and by the tests as an analytic cross-check.

Glauert series for the UNSWEPT wing of the same span, chord distribution,
washout and elevon span:

    Gamma(theta) = 2 b V sum A_n sin(n theta),   y = -(b/2) cos(theta)
    sum A_n sin(n theta) (mu n + sin(theta)) = mu (alpha - alpha_L0)(theta) sin(theta),   mu = a0 c / (4 b)

    CL  = pi AR A_1
    Cl  = -(pi AR / 4) A_2                         (rolling moment)
    Cn  =  (pi AR / 4) sum (2n + 1) A_n A_{n+1}    (induced yawing moment, stability axes)

For an untwisted elliptic wing only A_1 and A_2 exist and Cn / Cl = -3 CL / (pi AR).
Washout adds a negative A_3 (tips unloaded), which works against the adverse
yaw through the 5 A_2 A_3 term — the outboard elevons sit where the base
loading is light.  Sweep is NOT represented here (the lattices include it).
"""
from __future__ import annotations

import numpy as np

from .geometry import wing_geometry


def glauert_basis(cfg: dict, n_terms: int = 40) -> dict:
    """Series coefficients for unit angle of attack, for the washout and for
    unit differential elevon (roll right: left surface down)."""
    wg = wing_geometry(cfg)
    w = cfg["wing"]
    b = wg.span
    a0 = float(w["airfoil"]["cl_alpha_per_rad"])
    theta = (np.arange(1, n_terms + 1) - 0.5) * np.pi / n_terms
    y = -(b / 2.0) * np.cos(theta)
    eta = np.abs(y) / (b / 2.0)
    mu = a0 * wg.chord(eta) / (4.0 * b)
    n = np.arange(1, n_terms + 1)
    mat = np.sin(np.outer(theta, n)) * (mu[:, None] * n[None, :] + np.sin(theta)[:, None])
    el = w["elevon"]
    on = (eta >= float(el["eta_in"])) & (eta <= float(el["eta_out"]))
    e = 1.0 - float(el["hinge_xc"])
    th_f = np.arccos(2.0 * e - 1.0)
    tau = 1.0 - (th_f - np.sin(th_f)) / np.pi          # thin-airfoil flap effectiveness
    twist = -np.radians(float(w["washout_deg"])) * eta  # linear washout, tip leading edge down
    # roll right = left surface (y < 0) trailing edge down (+ lift), right surface up
    d_alpha = np.where(on, tau * np.where(y < 0, 1.0, -1.0), 0.0)
    rhs = {"alpha": np.ones(n_terms), "twist": twist, "delta": d_alpha}
    sol = {k: np.linalg.solve(mat, mu * v * np.sin(theta)) for k, v in rhs.items()}
    sol.update({"aspect_ratio": wg.aspect_ratio, "tau": float(tau), "n": n})
    return sol


def yaw_roll_ratio(cfg: dict, cl: float, basis: dict | None = None) -> dict:
    """C_n / C_l of differential elevon at lift coefficient ``cl`` (stability axes)."""
    bs = basis or glauert_basis(cfg)
    ar = bs["aspect_ratio"]
    alpha = (cl / (np.pi * ar) - bs["twist"][0]) / bs["alpha"][0]
    a0 = bs["twist"] + alpha * bs["alpha"]
    ad = bs["delta"]
    k = 2.0 * bs["n"][:-1] + 1.0
    dcn = (np.pi * ar / 4.0) * float(np.sum(k * (a0[:-1] * ad[1:] + ad[:-1] * a0[1:])))
    dcl = -(np.pi * ar / 4.0) * float(ad[1])
    # strip-theory part alone: the incremental lift of each strip tilted by the induced angle of the BASE loading
    th = np.linspace(1e-4, np.pi - 1e-4, 2001)
    nn = bs["n"][:, None]
    gam_d = (ad[:, None] * np.sin(nn * th)).sum(axis=0)
    ai0 = (bs["n"][:, None] * a0[:, None] * np.sin(nn * th)).sum(axis=0) / np.sin(th)
    w = np.cos(th) * np.sin(th)
    strip = -float(np.trapezoid(w * gam_d * ai0, th) / np.trapezoid(w * gam_d, th))
    return {"ratio": dcn / dcl, "strip": strip, "Cl_delta": dcl, "Cn_delta": dcn, "A1": float(a0[0]), "A3": float(a0[2]),
            "two_term": float(-(3.0 * a0[0] + 5.0 * a0[2]))}


def lattice_yaw_roll_ratio(lat: dict, cl: float, backend_raw: bool = False) -> float:
    """C_n / C_l of differential elevon in stability axes from raw lattice
    derivatives (lattice axes, angle of attack of the flat wing)."""
    alpha = (cl - lat["CL0_twist"]) / lat["CLa"]
    k0, k1 = ("Cnda_k0_backend", "Cnda_k1_backend") if backend_raw else ("Cnda_k0", "Cnda_k1")
    c_l = lat["Clda_k0"] + lat["Clda_k1"] * cl
    c_n = lat[k0] + lat[k1] * cl
    return float((c_n * np.cos(alpha) - c_l * np.sin(alpha)) / (c_l * np.cos(alpha) + c_n * np.sin(alpha)))
