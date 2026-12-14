"""Reduced-order roll model and turbulence generator used by the trade study."""
from __future__ import annotations

import numpy as np
import pytest

from sim import roll_reduced as rr
from sim import sizing, turbulence
from sim import trim as trimlib
from sim.mass_model import MassModel


def _plant(travel=0.7, mismatch=0.0, m_max=0.4, lp=0.8, ixx=0.065, l_beta=-2.0):
    f = lambda v: np.array([v], dtype=float)  # noqa: E731
    return rr.RollPlant(f(ixx), f(lp), f(m_max), f(l_beta), f(travel), f(mismatch))


def test_steady_roll_rate_is_moment_over_roll_damping():
    """Section 5.7: steady roll rate = M / L_p."""
    plant = _plant()
    res = rr.simulate(plant, 0.0, 0.0, 0.0, 0.0, duration=4.0, band=1.0, x_open_loop=1.0, level_turn=False)
    assert res["p_final"][0] == pytest.approx(0.4 / 0.8, rel=1e-4)
    half = rr.simulate(plant, 0.0, 0.0, 0.0, 0.0, duration=4.0, band=1.0, x_open_loop=0.5, level_turn=False)
    assert half["p_final"][0] == pytest.approx(0.5 * 0.4 / 0.8, rel=1e-4)


def test_sizing_roll_rate_uses_the_same_relation(cfg, aero):
    mm = MassModel(cfg)
    m = sizing.roll_moment(cfg, mm)["total_Nm"]
    v, cl = 16.0, 0.5
    wg = aero.wing
    lp = 0.5 * cfg["constants"]["rho_air"] * v**2 * wg.area * wg.span**2 / (2 * v) * abs(aero.lateral("Clp", cl))
    assert sizing.roll_rate_steady(cfg, aero, m, v, cl) == pytest.approx(m / lp, rel=1e-12)


def test_piston_respects_rate_limit_and_end_stops():
    plant = _plant(travel=1.0)
    res = rr.simulate(plant, 0.0, 0.0, 0.0, 0.0, duration=0.5, band=1.0, x_open_loop=1.0, level_turn=False, store=True)
    # centre to end stop takes half the end-to-end travel time
    assert res["x"][0, -1] == pytest.approx(1.0, abs=0.03)
    assert np.max(np.diff(res["x"][0])) <= 2.0 / 1.0 * rr.DT * 1.0001
    assert res["x_abs_max"][0] <= 1.0


def test_bank_capture_meets_r01_in_the_reduced_model(cfg):
    req = cfg["requirements"]["R-01"]
    plant = _plant(travel=1.0, m_max=0.26)
    out = rr.tune_and_score(plant, np.radians(req["bank_deg"]), np.radians(req["settle_band_deg"]), req["overshoot_max"])
    assert out["overshoot"][0] <= req["overshoot_max"]
    assert out["settle_time"][0] <= req["settle_time_s"]


def test_holding_a_bank_needs_the_piston_back_near_centre():
    """A CG offset commands roll rate, not bank angle (section 5.5)."""
    plant = _plant(travel=0.7)
    res = rr.simulate(plant.expand(), np.array([2.0]), np.array([1.0]), np.radians(25), 0.0, 12.0, np.radians(2), store=True)
    assert abs(res["phi"][0, 0, -1] - np.radians(25)) < np.radians(0.5)
    assert abs(res["x"][0, 0, -1]) < 0.05
    assert res["x_abs_max"][0, 0] > 0.5  # but it travels far while rolling in


def test_open_loop_actuator_drifts_without_feedback():
    """Variant B: a direction-dependent speed error accumulates in the position estimate."""
    gust = np.sin(np.linspace(0, 60 * np.pi, int(30 / rr.DT)))[None, :] * 0.15
    ok = rr.simulate(_plant(travel=2.4), 2.0, 1.0, 0.0, 0.0, 30.0, np.radians(2), p_gust=gust)
    bad = rr.simulate(_plant(travel=2.4, mismatch=0.15), 2.0, 1.0, 0.0, 0.0, 30.0, np.radians(2), p_gust=gust)
    assert abs(ok["x_final"][0] - ok["x_hat_final"][0]) < 1e-9
    assert abs(bad["x_final"][0] - bad["x_hat_final"][0]) > 0.2
    assert bad["max_dev"][0] > ok["max_dev"][0]


def test_dryden_statistics():
    sigma_w, v, span = 0.5, 17.0, 1.2
    dp = turbulence.dryden_params(sigma_w, 100.0)
    assert dp.sigma_w == sigma_w and dp.sigma_u > sigma_w  # low-altitude model: horizontal gusts are larger
    g = turbulence.gust_series(dp, v, span, n_steps=60000, dt=0.005, seed=3, n_series=8)
    assert g["w"].std() == pytest.approx(dp.sigma_w, rel=0.12)
    assert g["u"].std() == pytest.approx(dp.sigma_u, rel=0.15)
    assert g["v"].std() == pytest.approx(dp.sigma_v, rel=0.15)
    # roll gust: first-order filter gain / (tau s + 1) driven by unit-PSD noise -> sigma = gain * sqrt(pi / (2 tau))
    tau = 4 * span / (np.pi * v)
    gain = sigma_w * np.sqrt(0.8 / v) * (np.pi / (4 * span)) ** (1 / 6) / dp.l_w ** (1 / 3)
    assert g["p"].std() == pytest.approx(gain * np.sqrt(np.pi / (2 * tau)), rel=0.08)
    # reproducible for a given seed, different for another
    one = turbulence.gust_series(dp, v, span, n_steps=100, dt=0.005, seed=3, n_series=2)
    again = turbulence.gust_series(dp, v, span, n_steps=100, dt=0.005, seed=3, n_series=2)
    other = turbulence.gust_series(dp, v, span, n_steps=100, dt=0.005, seed=4, n_series=2)
    assert np.array_equal(again["w"], one["w"]) and not np.array_equal(other["w"], one["w"])
    # no turbulence requested -> no gusts
    calm = turbulence.gust_series(turbulence.dryden_params(0.0, 100.0), v, span, n_steps=50, dt=0.005, seed=1)
    assert all(np.allclose(calm[key], 0.0) for key in ("u", "v", "w", "p"))


def test_stall_and_guard_speeds_are_consistent(any_cfg):
    """Stall on the elevon-trimmed C_Lmax basis (Gate-1 decision 5); the whole
    liquid-mode speed band lies above the airspeed guard of section 6.3."""
    mm = MassModel(any_cfg)
    st = sizing.stall_speeds(any_cfg, mm)
    k, wing = any_cfg["constants"], mm.wing
    assert wing.area == pytest.approx(any_cfg["wing"]["span_m"] * any_cfg["wing"]["mean_chord_m"])
    assert st["cl_max"] == pytest.approx(any_cfg["aero"]["cl_max_trimmed"])
    assert st["cl_max"] < any_cfg["wing"]["airfoil"]["cl_max"]          # not the section value of the work order
    v_s = trimlib.stall_speed(any_cfg, mm.properties(0, 0, 1.0).mass, st["cl_max"], wing.area)
    assert st["v_stall_full"] == pytest.approx(v_s, rel=1e-12)
    assert 0.5 * k["rho_air"] * v_s**2 * wing.area * st["cl_max"] == pytest.approx(st["mass_full"] * k["g"], rel=1e-12)
    assert st["v_stall_empty"] < st["v_stall_full"]
    assert 10.0 < v_s < 13.0
    assert st["v_guard"] == pytest.approx(any_cfg["limits"]["guard_speed_ratio"] * v_s, rel=1e-12)
    v_lo, v_hi = sizing.speed_band(any_cfg)
    assert v_lo < any_cfg["flight"]["v_ref"] < v_hi
    assert st["v_guard"] < v_lo and v_hi < any_cfg["flight"]["v_max"]
