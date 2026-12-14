"""Longitudinal trim of the tailless wing (trim-speed issue of work order section 3)."""
from __future__ import annotations

import numpy as np
import pytest

from sim import sizing
from sim import trim as trimlib
from sim.aero import aero_model
from sim.mass_model import MassModel


def _models(cfg):
    aero, mm = aero_model(cfg), MassModel(cfg)
    return aero, mm, mm.properties(0, 0, sizing.nominal_fill(cfg))


def test_elevon_trim_balances_lift_and_moment(any_cfg):
    aero, mm, mp = _models(any_cfg)
    v = any_cfg["flight"]["v_ref"]
    tr = trimlib.trim_elevon(any_cfg, aero, mp, v)
    k = any_cfg["constants"]
    lift = 0.5 * k["rho_air"] * v**2 * aero.wing.area * aero.CL(tr["alpha"], tr["de"])
    assert lift == pytest.approx(mp.mass * k["g"], rel=1e-9)
    arm = (any_cfg["propulsion"]["thrust_pos_m"][2] - mp.cg[2]) / aero.wing.mac
    cm_cg = aero.Cm_arp(tr["alpha"], tr["de"]) - tr["CL"] * mp.cg[0] / aero.wing.mac + arm * tr["CD"]
    assert abs(cm_cg) < 1e-10
    assert tr["de"] < 0  # reflex: trailing edge up


def test_liquid_trim_reproduces_the_reference_speed(any_cfg):
    """Freezing the elevons at the trim for v_ref and centring the pitch piston gives v_ref back."""
    aero, mm, mp = _models(any_cfg)
    v = any_cfg["flight"]["v_ref"]
    de = trimlib.trim_elevon(any_cfg, aero, mp, v)["de"]
    assert trimlib.trim_liquid(any_cfg, aero, mp, de)["v"] == pytest.approx(v, rel=1e-6)


def test_pitch_loop_moves_trim_speed_monotonically(any_cfg):
    aero, mm, mp = _models(any_cfg)
    f = sizing.nominal_fill(any_cfg)
    de = trimlib.trim_elevon(any_cfg, aero, mp, any_cfg["flight"]["v_ref"])["de"]
    v = [trimlib.trim_liquid(any_cfg, aero, mm.properties(0, xp, f), de)["v"] for xp in (-1, -0.5, 0, 0.5, 1)]
    assert np.all(np.diff(v) > 0)  # CG forward -> lower trim C_L -> faster
    # the pitch piston alone covers the liquid-mode speed range of R-01..R-03 (v_ref +- v_liquid_band)
    v_lo, v_hi = sizing.speed_band(any_cfg)
    assert v[0] < v_lo and v[-1] > v_hi
    assert v[2] == pytest.approx(any_cfg["flight"]["v_ref"], rel=1e-6)


def test_trim_cl_scales_with_cm0_over_static_margin(cfg):
    """C_L,trim = C_m0,eff / SM for a tailless wing (thrust offset removed)."""
    aero, mm, mp = _models(cfg)
    c = {**cfg, "propulsion": {**cfg["propulsion"], "thrust_pos_m": [cfg["propulsion"]["thrust_pos_m"][0], 0.0, mp.cg[2]]}}
    de = np.radians(-4.0)
    tr = trimlib.trim_liquid(c, aero, mp, de)
    # zero-lift moment: Cm at the angle of attack where C_L = 0 (x_np forward positive)
    cm0_eff = (aero.Cm0 + aero.Cmde * de) - (aero.CL0 + aero.CLde * de) * aero.x_np / aero.wing.mac
    assert tr["CL"] == pytest.approx(cm0_eff / aero.static_margin(mp.cg[0]), rel=1e-6)


def test_stall_speed_formula(cfg):
    k = cfg["constants"]
    v = trimlib.stall_speed(cfg, 1.9, 0.9, 0.252)
    assert 0.5 * k["rho_air"] * v**2 * 0.252 * 0.9 == pytest.approx(1.9 * k["g"], rel=1e-12)


def test_static_margin_at_balance_is_the_nominal_value(any_cfg):
    aero, mm, mp = _models(any_cfg)
    assert aero.static_margin(mp.cg[0]) == pytest.approx(any_cfg["mass"]["cg_target"]["static_margin_nominal"], abs=5e-4)
