"""Monte Carlo sampling for S12 (work order section 5.6).

``sample(cfg, n, seed)`` draws one set of airframe / actuator / atmosphere
perturbations per run from the ``monte_carlo`` block of the YAML (uniform
distributions) and returns the ``perturb`` dict understood by
:class:`sim.flight.FlightSim`, the turbulence scale and a table of the draws.

What is varied (all independent):
  mass (unmodelled mass at the CG), CG position x / y (the whole mass
  distribution displaced), neutral point, every aerodynamic derivative, the
  adverse-yaw derivative over a range that includes a sign reversal, the
  section pitching moment (C_m0), C_D0, C_Lmax, thrust, liquid-servo speed,
  seal friction, spray-bag position, turbulence intensity and seed.
"""
from __future__ import annotations

import numpy as np

from .aero import SCALABLE


def sample(cfg: dict, n: int, seed: int | None = None, bag_error_m: float | None = None, nominal_first: bool = True) -> dict:
    mc = cfg["monte_carlo"]
    rng = np.random.default_rng(int(mc["seed"]) if seed is None else seed)

    def uni(half):
        return rng.uniform(-float(half), float(half), n)

    frac = float(mc["derivative_fraction"])
    scales = {name: 1.0 + uni(frac) for name in SCALABLE}
    lo, hi = (float(v) for v in mc["cn_delta_a_scale"])
    scales["Cnda"] = rng.uniform(lo, hi, n)
    lo_b, hi_b = (float(v) for v in mc["cn_beta_scale"])
    scales["Cnb"] = rng.uniform(lo_b, hi_b, n)
    cm_lo, cm_hi = (float(v) for v in mc["cm_c4_range"])
    cm_nom = float(cfg["wing"]["airfoil"]["cm_c4"])
    bag = float(mc["bag_error_m"]) if bag_error_m is None else float(bag_error_m)
    # fore-aft CG and neutral-point tolerances: as built, or what is left after the neutral-point measurement
    measured = cfg["pitch_loop"].get("end_stop", {}).get("state", "as_built") == "np_measured"
    cg_x = float(mc["after_np_measurement"]["cg_x_m"]) if measured else float(mc["cg_x_m"])
    x_np = float(mc["after_np_measurement"]["x_np_m"]) if measured else float(mc["x_np_m"])
    draws = {
        "extra_mass": uni(mc["mass_kg"]),
        "cg_dx": uni(cg_x), "cg_dy": uni(mc["cg_y_m"]),
        "xnp_shift": uni(x_np),
        "cm0_shift": rng.uniform(cm_lo, cm_hi, n) - cm_nom,
        "cd0_scale": 1.0 + uni(mc["cd0_fraction"]),
        "clmax_scale": 1.0 + uni(mc["cl_max_fraction"]),
        "thrust_scale": 1.0 + uni(mc["thrust_fraction"]),
        "servo_speed_scale": 1.0 + uni(mc["actuator_speed_fraction"]),
        "friction_scale": 1.0 + uni(mc["friction_fraction"]),
        "bag_dx": uni(bag), "bag_dy": uni(bag),
        "pump_scale": 1.0 + uni(cfg["spray"]["logic"]["pump_calibration_error"]),
        "sigma_scale": rng.uniform(float(mc["turbulence_sigma_scale"][0]), float(mc["turbulence_sigma_scale"][1]), n),
    }
    if nominal_first:  # run 0 is the nominal aircraft (reference trace in the plots)
        for key, arr in draws.items():
            arr[0] = 1.0 if key.endswith("_scale") else 0.0
        for arr in scales.values():
            arr[0] = 1.0
    from .mass_model import MassModel
    from .sizing import nominal_fill
    cg = MassModel(cfg).properties(0, 0, nominal_fill(cfg)).cg
    zero = np.zeros(n)
    perturb = {
        "extra_mass": draws["extra_mass"], "extra_pos": np.broadcast_to(cg, (n, 3)).copy(),
        "cg_shift": np.stack([draws["cg_dx"], draws["cg_dy"], zero], axis=1),
        "bag_error": np.stack([draws["bag_dx"], draws["bag_dy"], zero], axis=1),
        "aero_scales": scales, "cm0_shift": draws["cm0_shift"], "xnp_shift": draws["xnp_shift"],
        "cd0_scale": draws["cd0_scale"], "clmax_scale": draws["clmax_scale"], "thrust_scale": draws["thrust_scale"],
        "servo_speed_scale": draws["servo_speed_scale"], "friction_scale": draws["friction_scale"],
        "pump_scale": draws["pump_scale"],
    }
    table = dict(draws)
    table.update({f"scale_{k}": v for k, v in scales.items()})
    return {"perturb": perturb, "sigma_scale": draws["sigma_scale"], "table": table, "rng": rng}


def take(perturb: dict, idx) -> dict:
    """Sub-set of a perturbation dict (rows ``idx``)."""
    out = {}
    for key, val in perturb.items():
        if isinstance(val, dict):
            out[key] = {k: np.asarray(v)[idx] for k, v in val.items()}
        else:
            out[key] = np.asarray(val)[idx]
    return out


def tile(perturb: dict, reps: int) -> dict:
    """Repeat every run ``reps`` times (blocks: run0 x reps? no — whole set repeated)."""
    out = {}
    for key, val in perturb.items():
        if isinstance(val, dict):
            out[key] = {k: np.concatenate([np.asarray(v)] * reps) for k, v in val.items()}
        else:
            out[key] = np.concatenate([np.asarray(val)] * reps)
    return out
