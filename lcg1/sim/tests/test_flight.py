"""6-DOF flight model checks of work order section 5.7 that need the whole
simulation: steady roll rate = M / L_p, mass changes only by the sprayed
volume, the LIQUID_FULL entry check in turbulence, and the Monte Carlo
building blocks."""
from __future__ import annotations

import copy

import numpy as np
import pytest

from sim import control as ctl
from sim.config import deep_merge
from sim.scenarios import s12_monte_carlo as s12
from sim.scenarios.common import T_CMD, engage, start

NO_FOLLOW_CHECK = {"control": {"guard": {"piston_feedback_fitted": False, "roll_saturation_time_s": 0.0}}}


def test_steady_roll_rate_matches_moment_over_damping(cfg, ctl_params):
    """Roll piston driven hard over in LIQUID_ROLL (elevon differential frozen):
    once the stroke is complete the roll rate is the liquid moment divided by
    the roll damping, p = M / L_p (section 5.7).  Compared while the bank is
    still small: the sideslip that builds up (dihedral effect) holds the 6-DOF
    value a little below M / L_p; later the yaw rate of the developing turn
    (C_l_r) and the growing load factor push it above."""
    c = deep_merge(cfg, NO_FOLLOW_CHECK)
    c["meta"] = dict(cfg["meta"])
    sim = start(c, 2)
    sign = np.array([1.0, -1.0])

    def hard_over(s):
        s.xr_force[:] = sign

    log = sim.run(7.0, engage(1) + [(4.0, hard_over)])
    t, p, phi = log["t"], log["p"], np.abs(np.degrees(log["phi"]))
    done = (np.abs(log["xr"]) > 0.98) & (phi < 15.0) & (t[None, :] > 4.0)   # stroke complete, bank still small
    assert done.any(axis=1).all()
    p_full = ctl_params["p_full"]
    for k in range(2):
        peak = np.abs(p[k, done[k]]).max()
        assert 0.80 * p_full <= peak <= 1.02 * p_full, (np.degrees(peak), np.degrees(p_full))
        assert np.sign(p[k, done[k]].mean()) == sign[k]      # positive piston travel rolls right


def test_mass_changes_only_by_the_sprayed_volume(cfg_np):
    """Pistons moving in a turn do not change the mass; spraying removes exactly rho x volume (section 5.7).
    Flown in the operating state (pitch stops widened) at the SPRAY_DEMO height: liquid states spray only there."""
    cfg = cfg_np
    sim = start(cfg, 1, h=float(cfg["spray"]["logic"]["modes"]["demo"]["agl_nominal_m"]))
    bank = np.radians(float(cfg["flight"]["bank_cmd_deg"]))
    log = sim.run(22.0, engage(2) + [(T_CMD, lambda s: s.set_cmd(phi=bank)), (12.0, lambda s: s.set_cmd(spray=True))])
    t, mass, vol = log["t"], log["mass"][0], log["v_spray"][0]
    before = t < 12.0
    assert np.ptp(mass[before]) < 1e-9
    assert np.abs(log["xr"][0, before]).max() > 0.3            # the roll piston did move while the mass stayed constant
    rho = float(cfg["constants"]["rho_liquid"])
    sprayed = vol[0] - vol
    assert (log["mode"][0, t > 4.0] == 2).all() and (log["reason"][0] == 0).all()   # LIQUID_FULL throughout, no guard
    assert sprayed[-1] == pytest.approx(10.0 * float(cfg["spray"]["flow_nominal_m3_s"]), rel=0.1)   # 10 s at the nominal flow
    assert np.allclose(mass[0] - mass, rho * sprayed, atol=1e-7)
    assert (np.diff(mass) <= 1e-12).all()                       # never increases


def test_trim_check_in_turbulence_refuses_a_gross_loading_error(cfg):
    """Gate-1 decision 6: an aircraft whose CG is 5 mm off (about twice the tolerance) must never enter
    LIQUID_FULL, gusts or not; the nominal aircraft enters."""
    n = 6
    smp, pt = s12.airframes(cfg, n, seed=3)
    for key, val in pt.items():                                  # nominal airframes, only the CG differs
        if key == "aero_scales":
            for arr in val.values():
                arr[:] = 1.0
    pt["cg_shift"] = np.zeros((n, 3))
    pt["cg_shift"][:, 0] = [0.0, 0.0, 0.005, 0.005, -0.005, -0.005]
    pt["bag_error"] = np.zeros((n, 3))
    pt["extra_mass"] = np.zeros(n)
    pt["cm0_shift"] = np.zeros(n)
    pt["xnp_shift"] = np.zeros(n)
    for key in ("cd0_scale", "clmax_scale", "thrust_scale"):
        pt[key] = np.ones(n)
    pt["trim_prediction"] = s12.trim_prediction(cfg, n, pt)
    sim = start(cfg, n, perturb=pt, turbulence_on=True, seed=5, sigma_scale=np.ones(n))
    log = sim.run(12.0, engage(2))
    mode_end = log["mode"][:, -1]
    assert (mode_end[:2] == ctl.LIQUID_FULL).all()
    assert (mode_end[2:] == ctl.LIQUID_ROLL).all()               # refused: stays in LIQUID_ROLL, no guard trip
    assert np.isnan(log["t_trip"]).all()


def test_monte_carlo_confidence_bounds():
    r = s12.rate(500, 500)
    assert r["rate_pct"] == 100.0 and 99.3 < r["lower_95_pct"] < 99.5      # 0.05^(1/500)
    assert s12.rate(0, 10)["lower_95_pct"] == 0.0
    assert 0.59 < s12.upper(0, 500) < 0.61 and s12.upper(5, 5) == 100.0
    assert s12.upper(1, 500) < 1.0 < s12.upper(2, 500)


def test_monte_carlo_sample_is_reproducible_and_keeps_the_nominal_first(cfg):
    a, pa = s12.airframes(cfg, 4, seed=11)
    b, pb = s12.airframes(cfg, 4, seed=11)
    assert np.array_equal(pa["cg_shift"], pb["cg_shift"]) and np.array_equal(a["sigma_scale"], b["sigma_scale"])
    assert np.allclose(pa["cg_shift"][0], 0.0) and pa["extra_mass"][0] == 0.0 and a["sigma_scale"][0] == 1.0
    lim = float(cfg["monte_carlo"]["cl_max_fraction"])
    assert np.all(np.abs(pa["clmax_scale"] - 1.0) <= lim + 1e-12)          # Gate-1 decision 5: C_Lmax +-10 %


def test_static_r05_of_the_nominal_airframe_passes_and_gross_errors_fail(cfg):
    n = 3
    _, pt = s12.airframes(cfg, n, seed=1)
    pt = copy.deepcopy(pt)
    pt["cg_shift"] = np.zeros((n, 3))
    pt["cg_shift"][1, 0] = 0.006                                  # CG 6 mm forward: static margin too large
    pt["xnp_shift"] = np.array([0.0, 0.0, -0.006])               # neutral point 6 mm further forward... (x forward)
    pt["bag_error"] = np.zeros((n, 3))
    pt["extra_mass"] = np.zeros(n)
    res = s12.static_r05(cfg, pt, n)
    assert res["R-05"][0] and not res["R-05"][1] and not res["R-05"][2]
    assert res["sm_min_pct"][0] >= 100 * cfg["limits"]["static_margin_min"]
    assert res["cap_ok"].all()


@pytest.mark.parametrize("variant_cfg", ["cfg", "cfg_r80"])
def test_bank_step_batch_meets_r01_on_nominal_airframes(variant_cfg, request):
    cfg = request.getfixturevalue(variant_cfg)
    n = 4
    smp, pt = s12.airframes(cfg, n, seed=2)
    res, _ = s12.batch_step(cfg, smp, pt, np.random.default_rng(2))
    assert res["entered"][0] and res["R-01"][0]                   # run 0 is the nominal aircraft
    assert (res["R-01"] | ~res["entered"]).all()
