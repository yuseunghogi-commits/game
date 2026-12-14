"""Liquid loop hydraulics: friction laws, stroke kinematics, servo-limited travel,
and the volume bookkeeping of the loop model used in flight (work order section 5.7)."""
from __future__ import annotations

import numpy as np
import pytest

from sim.hydraulics import LoopDynamics, LoopHydraulics, ServoSpec, friction_factor, line_pressure_drop, servo_from_class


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
    """Both loops of every configuration reach the far end stop without stalling,
    without pulling the suction side below the line limit, and within the
    travel time the design asks for."""
    for key in ("roll_loop", "pitch_loop"):
        res = LoopHydraulics(any_cfg, key).simulate_stroke()
        assert not res["stalled"], key
        assert res["suction_ok"], key
        assert res["travel_time_s"] <= float(any_cfg[key]["servo"]["travel_time_max_s"]), key


def test_slew_limit_protects_the_suction_side(any_cfg):
    """Section 6.4 slew limit: the pitch loop needs it, and it caps the carriage speed."""
    h = LoopHydraulics(any_cfg, "pitch_loop")
    assert h.slew_time > 0
    free, limited = h.simulate_stroke(slew_time=0.0), h.simulate_stroke()
    assert limited["p_suction_min_Pa"] > free["p_suction_min_Pa"]
    assert limited["travel_time_s"] >= h.slew_time
    assert limited["travel_time_s"] == pytest.approx(h.slew_time, rel=0.10)


# ---------------------------------------------------------------------------
# LoopDynamics: volume conservation in each loop (section 5.7), leak, trapped air
# ---------------------------------------------------------------------------
DT = 0.01          # the 6-DOF simulation advances the loops at 100 Hz
ML = 1.0e-6


def _balance(loop: LoopDynamics, half) -> np.ndarray:
    """Liquid of each half loop that is not accounted for: cell + syringe chamber + line stretch - total."""
    p_c = (loop.v_cell - loop.v_mid) / loop.c_cell
    return loop.v_cell + loop._chamber(loop.x) + loop.c_line * p_c - half


@pytest.mark.parametrize("key", ["roll_loop", "pitch_loop"])
def test_loop_dynamics_conserves_volume_without_a_leak(flying_cfg, key):
    loop = LoopDynamics(flying_cfg, key, 3)
    geo = loop.geo
    half0 = loop.half_liq.copy()
    assert np.allclose(half0, geo.half_volume)
    # centred and at rest: every cell holds half the displaced volume plus its residual
    assert np.allclose(loop.v_cell, 0.5 * geo.v_c + geo.residual, atol=1e-15)
    assert np.allclose(_balance(loop, half0), 0.0, atol=1e-15)
    x_cmd = np.array([1.0, -1.0, 0.4])
    worst = 0.0
    for _ in range(300):
        loop.step(x_cmd, DT)
        assert np.array_equal(loop.half_liq, half0)      # no liquid appears or disappears
        worst = max(worst, float(np.abs(_balance(loop, half0)).max()))
    # while the piston moves the cell lags the syringe (line resistance x compliance): a small, bounded error
    assert 0.0 < worst < 0.01 * geo.v_c
    # at rest the books close: cell + syringe + line stretch = the liquid of the half loop
    assert np.allclose(_balance(loop, half0), 0.0, atol=1e-12)
    # the carriage stops at the adjustable mechanical end stop (D-04; 1.0 = full stroke, the roll loop has none)
    x_end = np.clip(x_cmd, -loop.x_stop, loop.x_stop)
    assert loop.x_stop == pytest.approx(float(flying_cfg[key].get("end_stop", {}).get("fraction", 1.0)))
    assert np.allclose(loop.x, x_end, atol=2e-3)
    # the liquid that left one cell arrived in the other (less the stretch of lines and cells, well under 1 %)
    moved = (loop.v_cell[:, 0] - loop.v_cell[:, 1]) / geo.v_c
    assert np.allclose(moved, x_end, rtol=2e-3)
    assert np.all(np.abs(moved) < np.abs(x_cmd))
    assert np.all(loop.leaked == 0.0) and not loop.cavitation.any()
    # both cells keep liquid at the end stops (the residual volume)
    assert loop.v_cell.min() > 0.9 * geo.residual


def test_loop_dynamics_leak_loses_exactly_the_leaked_volume(cfg):
    rate, t_end = 2.0 * ML, 4.0
    loop = LoopDynamics(cfg, "roll_loop", 2)
    half0 = loop.half_liq.copy()
    loop.leak[0, 0] = rate                                # plus cell of run 0; run 1 is the tight twin
    x_cmd = np.array([0.5, 0.5])
    for _ in range(int(round(t_end / DT))):
        loop.step(x_cmd, DT)
        assert np.allclose(half0 - loop.half_liq, loop.leaked, atol=1e-18)   # loss = leaked, every step
    assert loop.leaked[0, 0] == pytest.approx(rate * t_end, rel=1e-9)
    assert loop.leaked[0, 1] == 0.0 and np.all(loop.leaked[1] == 0.0)
    assert loop.half_liq[0, 1] == half0[0, 1] and np.array_equal(loop.half_liq[1], half0[1])
    # the liquid is missing in the leaking cell (the syringe chamber is set by the piston)
    assert loop.v_cell[1, 0] - loop.v_cell[0, 0] == pytest.approx(rate * t_end, rel=0.01)
    assert loop.x[0] == pytest.approx(loop.x[1], abs=1e-4)
    assert np.allclose(_balance(loop, loop.half_liq), 0.0, atol=1e-10)


def test_loop_dynamics_leak_stops_when_the_cell_is_empty(cfg):
    loop = LoopDynamics(cfg, "roll_loop", 1)
    half0 = loop.half_liq.copy()
    loop.leak[0, 0] = 20.0 * ML
    x_cmd = np.array([0.5])
    history = []
    for _ in range(800):
        loop.step(x_cmd, DT)
        history.append(loop.leaked[0, 0])
    assert history[-1] == history[-200]                   # nothing left to lose
    assert loop.v_cell[0, 0] < 0.1 * ML
    assert np.allclose(half0 - loop.half_liq, loop.leaked, atol=1e-18)
    # what is left of that half loop is what the syringe chamber holds; a cell cannot lose more than it had
    assert loop.half_liq[0, 0] == pytest.approx(loop._chamber(loop.x)[0, 0], abs=0.05 * ML)
    assert 0.0 < loop.leaked[0, 0] < half0[0, 0] and loop.half_liq.min() >= 0.0


def test_trapped_air_in_a_cell_reduces_the_cell_liquid_not_the_cell_volume(cfg):
    air = 8.0 * ML
    loop = LoopDynamics(cfg, "roll_loop", 2)
    v0, liq0, half0 = loop.v_cell.copy(), loop.cell_liquid.copy(), loop.half_liq.copy()
    assert np.array_equal(v0, liq0)                       # bled loop: a cell holds liquid only
    loop.set_air(air, side=0, in_cell=True, idx=0)
    assert loop.half_liq[0, 0] == pytest.approx(half0[0, 0] - air, rel=1e-12)   # air replaces liquid
    assert loop.v_cell[0, 0] == pytest.approx(v0[0, 0], rel=1e-12)              # the cell is as full as before ...
    assert loop.cell_liquid[0, 0] == pytest.approx(liq0[0, 0] - air, rel=1e-12)  # ... but part of it is air
    # the other side and the other run are untouched
    assert loop.half_liq[0, 1] == half0[0, 1] and np.array_equal(loop.half_liq[1], half0[1])
    assert np.allclose(loop.cell_liquid[1], liq0[1], rtol=1e-12) and loop.cell_liquid[0, 1] == pytest.approx(liq0[0, 1], rel=1e-12)
    # setting the same bubble again does not remove more liquid; removing it restores the loop
    loop.set_air(air, side=0, in_cell=True, idx=0)
    assert loop.half_liq[0, 0] == pytest.approx(half0[0, 0] - air, rel=1e-12)
    loop.set_air(0.0, side=0, in_cell=True, idx=0)
    assert np.allclose(loop.half_liq, half0, rtol=1e-12) and np.allclose(loop.cell_liquid, liq0, rtol=1e-12)


def test_trapped_air_in_the_syringe_leaves_the_cell_liquid_alone(cfg):
    air = 8.0 * ML
    loop = LoopDynamics(cfg, "roll_loop", 2)
    liq0, half0 = loop.cell_liquid.copy(), loop.half_liq.copy()
    loop.set_air(air, side=0, in_cell=False, idx=0)
    assert loop.half_liq[0, 0] == pytest.approx(half0[0, 0] - air, rel=1e-12)
    assert np.allclose(loop.cell_liquid, liq0, rtol=1e-12)   # the liquid is missing at the unit, not at the cell
    assert np.allclose(loop.v_cell, liq0, rtol=1e-12)


@pytest.mark.parametrize("in_cell", [True, False])
def test_trapped_air_costs_stroke_volume(cfg, in_cell):
    """A full stroke towards the cell with the bubble delivers less liquid to it than the bled twin gets, the
    bubble is compressed by the cell pressure, and the liquid of the half loop is still all accounted for."""
    air = 8.0 * ML
    loop = LoopDynamics(cfg, "roll_loop", 2)
    loop.set_air(air, side=0, in_cell=in_cell, idx=0)
    half = loop.half_liq.copy()
    for _ in range(300):
        loop.step(np.ones(2), DT)
    assert np.array_equal(loop.half_liq, half)
    assert loop.cell_liquid[1, 0] - loop.cell_liquid[0, 0] > 0.5 * air
    assert loop.cell_liquid[0, 0] <= half[0, 0] + 1e-15           # never more liquid in a cell than the half loop has
    assert 0.8 * air < loop.air_now[0, 0] < air                   # compressed, by a few per cent
    if in_cell:
        assert loop.v_cell[0, 0] - loop.cell_liquid[0, 0] == pytest.approx(loop.air_now[0, 0], rel=1e-9)
    else:
        assert loop.v_cell[0, 0] == pytest.approx(loop.cell_liquid[0, 0], rel=1e-12)
    # the minus side (no air) is the same in both runs
    assert loop.v_cell[0, 1] == pytest.approx(loop.v_cell[1, 1], rel=1e-4)
