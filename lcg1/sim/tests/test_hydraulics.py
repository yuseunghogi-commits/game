"""Liquid loop hydraulics: friction laws, stroke kinematics, servo-limited travel."""
from __future__ import annotations

import numpy as np
import pytest

from sim.hydraulics import LoopHydraulics, ServoSpec, friction_factor, line_pressure_drop, servo_from_class


def test_friction_factor_laminar_and_turbulent():
    assert friction_factor(1000.0) == pytest.approx(64.0 / 1000.0, rel=1e-9)
    # smooth-pipe turbulent value close to the Blasius correlation
    assert friction_factor(2.0e4) == pytest.approx(0.316 / 2.0e4**0.25, rel=0.05)
    # monotonic blend across transition
    re = np.linspace(2000, 4500, 40)
    f = np.array([friction_factor(r) for r in re])
    assert np.all(np.isfinite(f)) and f.min() > 0.02 and f.max() < 0.06


def test_laminar_pressure_drop_is_hagen_poiseuille():
    rho, mu, d, length = 1000.0, 1.0e-3, 0.008, 0.55
    q = 5.0e-6  # m3/s -> Re about 800
    expected = 128.0 * mu * length * q / (np.pi * d**4)
    assert line_pressure_drop(q, d, length, 0.0, rho, mu) == pytest.approx(expected, rel=1e-6)
    # fittings add K * dynamic pressure
    v = q / (np.pi / 4 * d**2)
    assert line_pressure_drop(q, d, length, 3.0, rho, mu) - expected == pytest.approx(3.0 * 0.5 * rho * v**2, rel=1e-6)


@pytest.mark.parametrize("key", ["roll_loop", "pitch_loop"])
def test_stroke_times_bore_area_is_the_displaced_volume(any_cfg, key):
    h = LoopHydraulics(any_cfg, key)
    assert h.geo.stroke * h.geo.area == pytest.approx(any_cfg[key]["displaced_volume_m3"], rel=1e-12)
    # lever: s = R sin(theta) over +-travel covers the stroke
    assert 2 * h.arm * np.sin(h.travel) == pytest.approx(h.geo.stroke, rel=1e-12)


def test_constant_speed_case_power_balance(cfg):
    h = LoopHydraulics(cfg, "roll_loop")
    c = h.constant_speed_case(1.0)
    assert c["power_W"] == pytest.approx(c["force_N"] * h.geo.stroke / 1.0, rel=1e-12)
    assert c["force_N"] > 2 * h.seal_run  # line loss adds to the seal friction
    faster = h.constant_speed_case(0.5)
    assert faster["force_N"] > c["force_N"] and faster["p_suction_min_Pa"] < c["p_suction_min_Pa"]


def test_servo_curve_is_linear():
    s = ServoSpec(2.0, 8.0, 0.05)
    assert s.torque(0.0) == 2.0 and s.torque(8.0) == 0.0 and s.torque(4.0) == pytest.approx(1.0)
    assert s.max_power == pytest.approx(4.0)


def test_stroke_simulation_trends(cfg):
    h = LoopHydraulics(cfg, "roll_loop")
    w0 = np.radians(60.0) / 0.14
    weak = h.simulate_stroke(ServoSpec(0.05, w0, 0.0))
    assert weak["stalled"] and not np.isfinite(weak["travel_time_s"])
    t = [h.simulate_stroke(ServoSpec(tq, w0, 0.0))["travel_time_s"] for tq in (2.5, 3.5, 5.0)]
    assert t[0] > t[1] > t[2]
    # a stroke can never be faster than the no-load sweep of the servo
    assert t[2] > 2 * h.travel / w0
    # a very strong servo pulls the suction side below the collapse limit (cavitation risk is flagged)
    assert not h.simulate_stroke(ServoSpec(20.0, w0, 0.0))["suction_ok"]


def test_vectorised_sizing_curve_matches_single_stroke(cfg):
    h = LoopHydraulics(cfg, "roll_loop")
    name = cfg["roll_loop"]["servo"]["class"]
    servo = servo_from_class(cfg, name)
    single = h.simulate_stroke(servo)["travel_time_s"]
    curve = h.stroke_time_vs_torque(np.array([servo.stall_torque]), servo.noload_speed)
    assert curve["travel_time_s"][0] == pytest.approx(single, rel=0.03)


def test_selected_servo_classes_complete_the_stroke(any_cfg):
    """Both loops of both configurations reach the far end stop without stalling
    and without pulling the suction side below the line limit."""
    for key in ("roll_loop", "pitch_loop"):
        res = LoopHydraulics(any_cfg, key).simulate_stroke()
        assert not res["stalled"], key
        assert res["suction_ok"], key
        assert res["travel_time_s"] < 1.0, key


def test_slew_limit_protects_the_suction_side(any_cfg):
    """Section 6.4 slew limit: the pitch loop needs it, and it caps the carriage speed."""
    h = LoopHydraulics(any_cfg, "pitch_loop")
    assert h.slew_time > 0
    free, limited = h.simulate_stroke(slew_time=0.0), h.simulate_stroke()
    assert limited["p_suction_min_Pa"] > free["p_suction_min_Pa"]
    assert limited["travel_time_s"] >= h.slew_time
    assert limited["travel_time_s"] == pytest.approx(h.slew_time, rel=0.10)
