"""Aerodynamic model: built-in lattice against theory and against AeroSandbox."""
from __future__ import annotations

import numpy as np
import pytest

from sim import vlm_builtin
from sim.aero import aero_model, clean_cl_max, have_asb, lattice_derivatives


def _rect(ar: float, n_chord: int = 6) -> vlm_builtin.Lattice:
    pf = vlm_builtin.Planform(span=ar, c_root=1.0, c_tip=1.0, sweep_c4=0.0, twist_tip=0.0, eta_in=0.5, eta_out=0.95,
                              hinge_xc=0.75)
    return vlm_builtin.build_lattice(pf, n_span=20, n_chord=n_chord)


@pytest.mark.parametrize("ar", [6.0, 10.0])
def test_builtin_lift_slope_matches_helmbold(ar):
    lat = _rect(ar)
    a = np.radians(2.0)
    cla = (vlm_builtin.solve(lat, alpha=a)["CL"] - vlm_builtin.solve(lat, alpha=0.0)["CL"]) / a
    helmbold = 2 * np.pi * ar / (2 + np.sqrt(ar**2 + 4))
    # Helmbold is exact for elliptic loading; a rectangular planform carries a few per cent less
    assert cla == pytest.approx(helmbold, rel=0.07)
    assert cla < helmbold


def test_builtin_symmetric_flight_has_no_lateral_loads():
    res = vlm_builtin.solve(_rect(6.0), alpha=np.radians(4.0))
    for name in ("Cl", "Cn", "CY"):
        assert abs(res[name]) < 1e-9
    # flat rectangular wing: lift acts at the quarter chord
    assert abs(res["Cm"]) < 0.01


def test_builtin_roll_damping_and_control_signs():
    lat = _rect(6.0)
    damp = vlm_builtin.solve(lat, alpha=0.05, p=0.05)["Cl"] - vlm_builtin.solve(lat, alpha=0.05)["Cl"]
    assert damp < 0  # positive roll rate -> opposing moment
    both = vlm_builtin.solve(lat, alpha=0.0, de_left=0.1, de_right=0.1)
    assert both["CL"] > 0 and abs(both["Cl"]) < 1e-9  # trailing edge down adds lift
    roll = vlm_builtin.solve(lat, alpha=0.0, de_left=0.1, de_right=-0.1)
    assert roll["Cl"] > 0 and abs(roll["CL"]) < 1e-9  # left down / right up rolls right (+)


def test_aero_model_basics(cfg, aero):
    assert 3.5 < aero.CLa < 5.0
    assert aero.Cmde < 0 < aero.CLde  # trailing edge down: more lift, nose-down moment
    assert aero.lateral("Clp", 0.4) < 0 and aero.lateral("Clda", 0.4) > 0
    assert aero.lateral("Clb", 0.6) < aero.lateral("Clb", 0.2) < 0.02  # sweep: dihedral effect grows with C_L
    assert aero.static_margin(aero.x_np) == pytest.approx(0.0, abs=1e-12)
    # CG ahead of the neutral point -> positive margin (x forward)
    assert aero.static_margin(aero.x_np + 0.02) == pytest.approx(0.02 / aero.wing.mac)
    # the pod is destabilising: it moves the neutral point forward
    assert aero.x_np > aero.x_np_wing
    # drag polar uses the YAML Oswald factor
    k = 1.0 / (np.pi * aero.wing.aspect_ratio * cfg["aero"]["oswald_e"])
    assert aero.CD(0.5) - aero.CD(0.0) == pytest.approx(k * 0.25, rel=1e-12)


def test_trimmed_cl_max_is_below_clean(cfg):
    clean = clean_cl_max(cfg, de=0.0)["CL_max"]
    up = clean_cl_max(cfg, de=np.radians(-10.0))["CL_max"]
    assert up < clean < cfg["wing"]["airfoil"]["cl_max"]
    assert cfg["aero"]["cl_max_trimmed"] < clean


@pytest.mark.skipif(not have_asb(), reason="AeroSandbox not installed")
def test_builtin_backend_agrees_with_aerosandbox(cfg):
    a = lattice_derivatives(cfg, backend="asb")
    b = lattice_derivatives(cfg, backend="builtin")
    tol = {"CLa": 0.04, "CLde": 0.10, "Cmde": 0.10, "Clp_k0": 0.08, "Clda_k0": 0.10, "CLq_k0": 0.08, "Cmq_k0": 0.08,
           "Clb_k1": 0.06, "Cnp_k1": 0.08, "Clr_k1": 0.06}
    for name, rel in tol.items():
        assert b[name] == pytest.approx(a[name], rel=rel), name
    # neutral point of the bare wing within 1.5 % MAC
    mac = aero_model(cfg).wing.mac
    assert abs(a["Cma"] / a["CLa"] - b["Cma"] / b["CLa"]) < 0.015
    assert mac > 0


def test_fallback_backend_gives_a_usable_model(cfg):
    """Work order section 5: the sim must run without AeroSandbox."""
    m = aero_model(cfg, backend="builtin")
    assert m.lat["backend"] == "builtin"
    assert 3.5 < m.CLa < 5.0 and m.lateral("Clp", 0.4) < 0
