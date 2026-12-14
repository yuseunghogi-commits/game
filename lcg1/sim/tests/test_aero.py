"""Aerodynamic model: built-in lattice against theory and against AeroSandbox,
the rotation of the lateral derivatives into body axes, and the lifting-line
hand check of the elevon yaw (sim/checks.py, Gate-1 decision 4)."""
from __future__ import annotations

from types import SimpleNamespace

import numpy as np
import pytest

from sim import checks, sizing, vlm_builtin
from sim.aero import aero_model, clean_cl_max, have_asb, lattice_derivatives, to_body_axes
from sim.mass_model import MassModel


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


# ---------------------------------------------------------------------------
# to_body_axes: rotation of the lateral-directional derivatives
# ---------------------------------------------------------------------------
PAIRS = ("b", "da")
RATES = ("Clp", "Clr", "Cnp", "Cnr", "CYp", "CYr")
ROTATED = tuple("C" + m + i for i in PAIRS for m in ("l", "n")) + RATES


def _random_lat(seed: int = 5) -> dict:
    rng = np.random.default_rng(seed)
    lat = {name + k: float(rng.normal()) for name in ROTATED for k in ("_k0", "_k1")}
    lat.update({"CLa": 4.2, "CYb_k0": -0.3, "CYb_k1": 0.1, "backend": "test"})
    return lat


def _close(a: dict, b: dict, tol: float = 1e-12) -> bool:
    return all(abs(a[k] - b[k]) < tol for k in a if isinstance(a[k], float))


def test_to_body_axes_zero_rotation_is_the_identity():
    lat = _random_lat()
    out = to_body_axes(lat, 0.0)
    assert out == lat and out is not lat


@pytest.mark.parametrize("delta_deg", [-1.65, 3.0, 25.0, 140.0])
def test_to_body_axes_round_trip_and_composition(delta_deg):
    lat = _random_lat()
    d = np.radians(delta_deg)
    there = to_body_axes(lat, d)
    assert not _close(there, lat, 1e-6)
    assert _close(to_body_axes(there, -d), lat)                       # back again
    assert _close(to_body_axes(to_body_axes(lat, 0.4 * d), 0.6 * d), there)   # two small rotations = one
    # what a rotation about the pitch axis cannot change
    for k in ("_k0", "_k1"):
        assert there["Clp" + k] + there["Cnr" + k] == pytest.approx(lat["Clp" + k] + lat["Cnr" + k], abs=1e-12)
        assert there["Clr" + k] - there["Cnp" + k] == pytest.approx(lat["Clr" + k] - lat["Cnp" + k], abs=1e-12)
        det = lambda m: m["Clp" + k] * m["Cnr" + k] - m["Clr" + k] * m["Cnp" + k]   # noqa: E731
        assert det(there) == pytest.approx(det(lat), abs=1e-12)
        for i in PAIRS:
            assert np.hypot(there["Cl" + i + k], there["Cn" + i + k]) == pytest.approx(np.hypot(lat["Cl" + i + k], lat["Cn" + i + k]))
        assert np.hypot(there["CYp" + k], there["CYr" + k]) == pytest.approx(np.hypot(lat["CYp" + k], lat["CYr" + k]))
    # everything that is not a roll / yaw quantity is passed through
    for name in ("CLa", "CYb_k0", "CYb_k1", "backend"):
        assert there[name] == lat[name]


def test_to_body_axes_is_the_vector_rotation_about_the_pitch_axis():
    """Independent statement of the same thing with 3-D vectors: the moment (and side force) a given angular
    velocity produces is one physical vector, whichever axes it is written in."""
    lat = _random_lat(11)
    d = np.radians(7.0)
    body = to_body_axes(lat, d)
    c, s = np.cos(d), np.sin(d)
    # aircraft body axes are pitched nose-DOWN by d relative to the lattice axes (x forward, y right, z down):
    # rows = body unit vectors written in lattice axes
    to_body = np.array([[c, 0.0, s], [0.0, 1.0, 0.0], [-s, 0.0, c]])
    rng = np.random.default_rng(2)
    for _ in range(5):
        p_b, r_b, beta, da = rng.normal(size=4)
        w_l = to_body.T @ np.array([p_b, 0.0, r_b])                  # the same angular velocity in lattice axes
        for k in ("_k0", "_k1"):
            def moment(m, p, r):
                return np.array([m["Clp" + k] * p + m["Clr" + k] * r + m["Clb" + k] * beta + m["Clda" + k] * da, 0.0,
                                 m["Cnp" + k] * p + m["Cnr" + k] * r + m["Cnb" + k] * beta + m["Cnda" + k] * da])
            assert np.allclose(moment(body, p_b, r_b), to_body @ moment(lat, w_l[0], w_l[2]), atol=1e-12)
            assert body["CYp" + k] * p_b + body["CYr" + k] * r_b == pytest.approx(lat["CYp" + k] * w_l[0] + lat["CYr" + k] * w_l[2])


def test_to_body_axes_quarter_turn_swaps_roll_and_yaw():
    """Hand check with a 90 deg nose-down rotation: body x = lattice z, body z = -lattice x."""
    lat = _random_lat(3)
    out = to_body_axes(lat, np.pi / 2.0)
    for k in ("_k0", "_k1"):
        assert out["Clb" + k] == pytest.approx(lat["Cnb" + k]) and out["Cnb" + k] == pytest.approx(-lat["Clb" + k])
        assert out["Clda" + k] == pytest.approx(lat["Cnda" + k]) and out["Cnda" + k] == pytest.approx(-lat["Clda" + k])
        assert out["Clp" + k] == pytest.approx(lat["Cnr" + k]) and out["Cnr" + k] == pytest.approx(lat["Clp" + k])
        assert out["Clr" + k] == pytest.approx(-lat["Cnp" + k]) and out["Cnp" + k] == pytest.approx(-lat["Clr" + k])
        assert out["CYp" + k] == pytest.approx(lat["CYr" + k]) and out["CYr" + k] == pytest.approx(-lat["CYp" + k])


def test_aero_model_holds_the_derivatives_in_aircraft_body_axes(cfg, aero):
    """The lattice analyses the flat wing; its axes are pitched nose-up by -alpha_L0 relative to the cambered
    wing at the same lift.  The model applies that rotation once and keeps the raw values."""
    assert aero.alpha_l0 == pytest.approx(np.radians(cfg["wing"]["airfoil"]["alpha_l0_deg"]))
    assert aero.lat == to_body_axes(aero.lat_raw, -aero.alpha_l0)
    back = to_body_axes(aero.lat, aero.alpha_l0)
    assert all(back[n + k] == pytest.approx(aero.lat_raw[n + k], abs=1e-12) for n in ROTATED for k in ("_k0", "_k1"))
    # a small rotation: roll damping and aileron power hardly change, the small yaw terms do
    cl = 0.4
    raw = lambda n: aero.lat_raw[n + "_k0"] + aero.lat_raw[n + "_k1"] * cl   # noqa: E731
    rot = lambda n: aero.lat[n + "_k0"] + aero.lat[n + "_k1"] * cl           # noqa: E731
    assert rot("Clp") == pytest.approx(raw("Clp"), rel=0.02) and rot("Clda") == pytest.approx(raw("Clda"), rel=0.02)
    assert rot("Cnda") - raw("Cnda") == pytest.approx(-raw("Clda") * np.sin(-aero.alpha_l0), rel=0.02)


# ---------------------------------------------------------------------------
# sim/checks.py: lifting-line hand check of the yaw of differential elevon
# ---------------------------------------------------------------------------
@pytest.fixture()
def elliptic_cfg(cfg, monkeypatch):
    """The baseline with the planform replaced by an untwisted elliptic wing of the same span and area."""
    import copy

    c = copy.deepcopy(cfg)
    c["wing"]["washout_deg"] = 0.0
    wg = checks.wing_geometry(cfg)
    c0 = 4.0 * wg.area / (np.pi * wg.span)
    fake = SimpleNamespace(span=wg.span, aspect_ratio=wg.aspect_ratio, chord=lambda eta: c0 * np.sqrt(1.0 - np.asarray(eta) ** 2))
    monkeypatch.setattr(checks, "wing_geometry", lambda _cfg: fake)
    return c


def test_lifting_line_elliptic_wing_matches_the_closed_form(elliptic_cfg):
    bs = checks.glauert_basis(elliptic_cfg)
    ar, a0 = bs["aspect_ratio"], float(elliptic_cfg["wing"]["airfoil"]["cl_alpha_per_rad"])
    # lift: only A_1, and the classical finite-wing lift slope a0 / (1 + a0 / (pi AR))
    assert np.allclose(bs["alpha"][1:], 0.0, atol=1e-12) and np.allclose(bs["twist"], 0.0, atol=1e-15)
    assert np.pi * ar * bs["alpha"][0] == pytest.approx(a0 / (1.0 + a0 / (np.pi * ar)), rel=1e-10)
    # differential elevon is antisymmetric: only even terms
    assert np.allclose(bs["delta"][0::2], 0.0, atol=1e-12) and abs(bs["delta"][1]) > 1e-3
    for cl in (0.2, 0.4, 0.8):
        res = checks.yaw_roll_ratio(elliptic_cfg, cl, bs)
        assert res["A1"] == pytest.approx(cl / (np.pi * ar), rel=1e-10)
        assert res["ratio"] == pytest.approx(-3.0 * cl / (np.pi * ar), rel=1e-9)      # lifting line
        assert res["two_term"] == pytest.approx(res["ratio"], rel=1e-9)
        assert res["strip"] == pytest.approx(-cl / (np.pi * ar), rel=1e-3)           # strip theory: one third of it


def test_lifting_line_on_the_design_wing(cfg, aero):
    """Washout unloads the tips (A_3 < 0), where the elevons are: less adverse yaw than the elliptic wing,
    proverse at zero lift, and linear in C_L."""
    bs = checks.glauert_basis(cfg)
    ar = bs["aspect_ratio"]
    assert ar == pytest.approx(aero.wing.aspect_ratio)
    r = {cl: checks.yaw_roll_ratio(cfg, cl, bs) for cl in (0.0, 0.3, 0.6, 0.9)}
    assert r[0.0]["ratio"] > 0.0 and r[0.0]["A3"] < 0.0 and r[0.0]["A1"] == pytest.approx(0.0, abs=1e-12)
    for cl in (0.3, 0.6, 0.9):
        assert -3.0 * cl / (np.pi * ar) < r[cl]["ratio"] < 0.0        # adverse, but less than the elliptic wing
        assert r[cl]["A1"] == pytest.approx(cl / (np.pi * ar), rel=1e-10)
        assert abs(r[cl]["strip"]) < abs(r[cl]["ratio"])              # strip theory alone underestimates it
    assert r[0.6]["ratio"] - r[0.3]["ratio"] == pytest.approx(r[0.9]["ratio"] - r[0.6]["ratio"], rel=1e-9)
    # more convergence terms do not change the answer
    fine = checks.yaw_roll_ratio(cfg, 0.6, checks.glauert_basis(cfg, n_terms=80))
    assert fine["ratio"] == pytest.approx(r[0.6]["ratio"], abs=2e-3)
    # same roll power as the lattice (the lifting line has no sweep): magnitude within 5 %.  The Glauert series
    # counts the rolling moment positive to the LEFT, so its sign is opposite to the aircraft convention.
    cl_ref = 0.4
    lattice = aero.lat_raw["Clda_k0"] + aero.lat_raw["Clda_k1"] * cl_ref
    assert lattice > 0.0 > r[0.3]["Cl_delta"]
    assert abs(r[0.3]["Cl_delta"]) == pytest.approx(lattice, rel=0.05)
    assert bs["alpha"][0] * np.pi * ar == pytest.approx(aero.CLa, rel=0.05)


def test_lattice_agrees_with_the_lifting_line_about_the_sign(cfg, aero):
    """Gate-1 decision 4: in stability axes the yaw of differential elevon is adverse at the cruise lift
    coefficient and proverse near zero lift — hand check and lattice agree."""
    bs = checks.glauert_basis(cfg)
    mm = MassModel(cfg)
    k = cfg["constants"]
    mass = mm.properties(0, 0, sizing.nominal_fill(cfg)).mass
    cl_cruise = 2.0 * mass * k["g"] / (k["rho_air"] * cfg["flight"]["v_ref"] ** 2 * aero.wing.area)
    for cl, sign in ((0.0, +1.0), (cl_cruise, -1.0), (0.8, -1.0)):
        hand = checks.yaw_roll_ratio(cfg, cl, bs)["ratio"]
        lattice = checks.lattice_yaw_roll_ratio(aero.lat_raw, cl)
        assert np.sign(hand) == sign and np.sign(lattice) == sign, cl
        assert lattice == pytest.approx(hand, abs=0.035), cl      # the lattice includes the sweep, the hand check does not
    # in BODY axes the same moment is proverse at cruise: the rolling moment tilted by the angle of attack
    assert aero.lateral("Cnda", cl_cruise) > 0.0 and aero.lateral("Clda", cl_cruise) > 0.0


def test_lattice_ratio_is_taken_in_stability_axes():
    """lattice_yaw_roll_ratio rotates the lattice-axis moments by the angle of attack."""
    lat = {"CL0_twist": 0.1, "CLa": 4.0, "Clda_k0": 0.30, "Clda_k1": 0.0, "Cnda_k0": 0.0, "Cnda_k1": 0.0}
    cl = 0.5
    alpha = (cl - 0.1) / 4.0
    # a pure rolling moment about the lattice x axis has a yaw component about the wind axis
    assert checks.lattice_yaw_roll_ratio(lat, cl) == pytest.approx(-np.tan(alpha), rel=1e-12)
    # a moment that is pure roll about the wind axis gives zero
    lat.update({"Clda_k0": 0.30 * np.cos(alpha), "Cnda_k0": 0.30 * np.sin(alpha)})
    assert checks.lattice_yaw_roll_ratio(lat, cl) == pytest.approx(0.0, abs=1e-12)
    # the raw backend value is used only on request
    lat.update({"Cnda_k0_backend": 0.0, "Cnda_k1_backend": 0.0})
    assert checks.lattice_yaw_roll_ratio(lat, cl, backend_raw=True) == pytest.approx(-np.tan(alpha), rel=1e-9)
