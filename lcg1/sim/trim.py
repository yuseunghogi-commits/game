"""Longitudinal trim of the tailless wing (work order section 3 "open physics
issue" and scenario S1).

Two trim problems are solved:

``trim_elevon``  ELEVON mode: airspeed given, solve angle of attack and elevon.
``trim_liquid``  LIQUID_FULL mode: elevons frozen (D-08), the CG position set by
                 the pitch loop decides the trim lift coefficient and therefore
                 the trim airspeed.

Moments are taken about the instantaneous CG:
    Cm_cg = Cm_arp(alpha, de) - CL * x_cg / c  + (z_T - z_cg) / c * C_T
with x forward and C_T = C_D in steady level flight.
"""
from __future__ import annotations

import numpy as np

from .aero import AeroModel, clean_cl_max
from .mass_model import MassProps


def _thrust_arm(cfg: dict, mp: MassProps, aero: AeroModel) -> float:
    return (float(cfg["propulsion"]["thrust_pos_m"][2]) - mp.cg[2]) / aero.wing.mac


def level_cl(cfg: dict, mp: MassProps, aero: AeroModel, v: float) -> float:
    k = cfg["constants"]
    return mp.mass * k["g"] / (0.5 * k["rho_air"] * v**2 * aero.wing.area)


def trim_elevon(cfg: dict, aero: AeroModel, mp: MassProps, v: float | None = None,
                cl: float | None = None) -> dict:
    """Trim angle of attack and elevon at airspeed ``v`` (or at a given CL)."""
    k = cfg["constants"]
    if cl is None:
        cl = level_cl(cfg, mp, aero, v)
    else:
        v = float(np.sqrt(mp.mass * k["g"] / (0.5 * k["rho_air"] * aero.wing.area * cl)))
    xh = mp.cg[0] / aero.wing.mac
    c_thrust = _thrust_arm(cfg, mp, aero) * aero.CD(cl)
    a = np.array([[aero.CLa, aero.CLde], [aero.Cma, aero.Cmde]])
    b = np.array([cl - aero.CL0, -aero.Cm0 + cl * xh - c_thrust])
    alpha, de = np.linalg.solve(a, b)
    q = 0.5 * k["rho_air"] * v**2
    return {"mode": "elevon", "v": v, "alpha": float(alpha), "de": float(de), "CL": cl, "CD": aero.CD(cl),
            "thrust_N": q * aero.wing.area * aero.CD(cl), "static_margin": aero.static_margin(mp.cg[0])}


def trim_liquid(cfg: dict, aero: AeroModel, mp: MassProps, de_frozen: float) -> dict:
    """Trim with the elevons frozen at ``de_frozen`` [rad]: the CG decides CL."""
    k = cfg["constants"]
    xh = mp.cg[0] / aero.wing.mac
    arm = _thrust_arm(cfg, mp, aero)
    cl = 0.4
    alpha = 0.0
    for _ in range(8):
        c_thrust = arm * aero.CD(cl)
        num = -aero.Cm0 - aero.Cmde * de_frozen + (aero.CL0 + aero.CLde * de_frozen) * xh - c_thrust
        alpha = num / (aero.Cma - aero.CLa * xh)
        cl = aero.CL(alpha, de_frozen)
    out = {"mode": "liquid", "alpha": float(alpha), "de": de_frozen, "CL": float(cl),
           "static_margin": aero.static_margin(mp.cg[0]), "v": float("nan"), "thrust_N": float("nan"),
           "trimmable": bool(cl > 0.02)}
    if out["trimmable"]:
        v = float(np.sqrt(mp.mass * k["g"] / (0.5 * k["rho_air"] * aero.wing.area * cl)))
        out["v"] = v
        out["CD"] = aero.CD(cl)
        out["thrust_N"] = 0.5 * k["rho_air"] * v**2 * aero.wing.area * aero.CD(cl)
    return out


def trimmed_cl_max(cfg: dict, aero: AeroModel, mp: MassProps, iterations: int = 6) -> dict:
    """Elevon-trimmed maximum lift coefficient.

    Fixed-point iteration between the critical-section stall of the wing with
    the elevons at ``de`` and the elevon needed to trim that lift coefficient
    at the given CG.  A tailless wing trims high lift with up-elevon, which
    costs lift: the trimmed CL_max is well below the clean value.
    """
    de = 0.0
    hist = []
    for _ in range(iterations):
        stall = clean_cl_max(cfg, de=de)
        tr = trim_elevon(cfg, aero, mp, cl=stall["CL_max"])
        hist.append((de, stall["CL_max"]))
        de = 0.5 * de + 0.5 * tr["de"]
    clean = clean_cl_max(cfg, de=0.0)
    return {"CL_max_trimmed": stall["CL_max"], "de_at_stall": de, "alpha_stall": stall["alpha_stall"],
            "CL_max_clean": clean["CL_max"], "eta_critical": stall["eta_critical"]}


def stall_speed(cfg: dict, mass: float, cl_max: float, area: float) -> float:
    k = cfg["constants"]
    return float(np.sqrt(2 * mass * k["g"] / (k["rho_air"] * area * cl_max)))
