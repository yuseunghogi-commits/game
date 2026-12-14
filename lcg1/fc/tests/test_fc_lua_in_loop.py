"""The Lua script flying the 6-DOF simulation (fc/tests/lua_in_loop.py), and the log overlay tool (work order 6.8).
The full comparison is written by ``python fc/tests/lua_in_loop.py`` to results/lua_in_loop/; these tests fly the
short cases."""
import math

import numpy as np
import pytest
from harness import LIQUID_FULL, LIQUID_ROLL, ROOT

import lua_in_loop as L
from sim.config import load_config
from sim.scenarios.common import T_CMD, engage
from tools import plot_log


@pytest.fixture(scope="module")
def cfg():
    return load_config(variant=L.OPERATING_VARIANT)


@pytest.fixture(scope="module")
def capture(cfg):
    return {c: L.bank_capture(cfg, c) for c in ("python", "lua")}


def test_lua_script_meets_r01_in_the_simulation(cfg, capture):
    req = cfg["requirements"]["R-01"]
    r = capture["lua"]
    assert r["stayed_in_state"] and r["guard"] == 0
    assert r["overshoot_pct"] <= 100.0 * req["overshoot_max"]
    assert r["settle_s"] <= req["settle_time_s"]


def test_lua_script_and_simulation_controller_agree(capture):
    """Work order 5.5: the gains transfer because the two implement the same law."""
    lua, py = capture["lua"], capture["python"]
    assert lua["settle_s"] == pytest.approx(py["settle_s"], abs=0.3)
    assert lua["rise90_s"] == pytest.approx(py["rise90_s"], abs=0.2)
    assert lua["overshoot_pct"] == pytest.approx(py["overshoot_pct"], abs=1.5)
    assert lua["airspeed_dev_mps"] == pytest.approx(py["airspeed_dev_mps"], abs=0.15)
    assert lua["altitude_dev_m"] == pytest.approx(py["altitude_dev_m"], abs=0.5)


def test_liquid_roll_capture_with_the_lua_script(cfg):
    req = cfg["requirements"]["R-01"]
    r = L.bank_capture(cfg, "lua", level=LIQUID_ROLL)
    assert r["stayed_in_state"] and r["overshoot_pct"] <= 100.0 * req["overshoot_max"] and r["settle_s"] <= req["settle_time_s"]


def test_guard_in_the_loop_returns_the_elevons_within_r07(cfg):
    target = math.radians(25.0)
    t_fail = T_CMD + 8.0
    ev = engage(LIQUID_FULL) + [(T_CMD, lambda s: s.set_cmd(phi=target)), (t_fail, lambda s: s.set_cmd(failsafe=True))]
    sim, log = L.fly(cfg, "lua", ev, t_fail + 4.0)
    assert sim.ctl.reason[0] == 6 and sim.ctl.mode[0] == 0
    assert sim.ctl.t_trip[0] - t_fail <= 0.04                        # the cycle after the failsafe flag
    assert sim.t_override_off[0] - t_fail <= cfg["requirements"]["R-07"]["revert_time_s"]
    late = log["t"] > t_fail + 1.5
    assert np.abs(log["xr"][0, late]).max() < 0.05 and np.abs(log["xp"][0, late]).max() < 0.05      # pistons re-centred
    assert sim.ctl.fc.param("PTCH_RATE_IMAX") > 0.6                  # firmware integrator limit restored


def test_flight_log_overlay_on_the_matching_scenario(tmp_path):
    """A 'flight log' written by the Lua script in the loop, laid over the S2 time series of the same manoeuvre."""
    cfg = load_config()                                              # the scenario result on disk is the baseline's
    target = math.radians(cfg["requirements"]["R-01"]["bank_deg"])
    sim, _ = L.fly(cfg, "lua", engage(LIQUID_FULL) + [(T_CMD, lambda s: s.set_cmd(phi=target))], T_CMD + 12.0)
    sim.ctl.fc.write_log_csv(tmp_path)
    scenario = ROOT / "results" / "s02_bank_step" / "timeseries_liquid_full_nominal.csv"
    out = tmp_path / "overlay.png"
    assert plot_log.main([str(tmp_path), "--sim", str(scenario), "-o", str(out), "--span", "-5", "12"]) == 0
    assert out.stat().st_size > 20000
    res = plot_log.compare(plot_log.read_flight(tmp_path), plot_log.with_time(plot_log.read_csv(scenario), "sim"), span=(-5.0, 12.0))
    assert res["rms"]["Bk"] < 1.0                                    # bank angle [deg]
    assert res["rms"]["XR"] < 0.1 and res["rms"]["XRf"] < 0.1        # roll piston command and position
    assert res["rms"]["As"] < 0.15 and res["rms"]["H"] < 0.5
    assert res["rms"]["St"] < 0.3


def test_overlay_tool_reports_missing_columns(tmp_path):
    (tmp_path / "LCG1.csv").write_text("TimeUS,St,Gd\n0,0,0\n", encoding="utf-8")
    with pytest.raises(SystemExit) as err:
        plot_log.read_flight(tmp_path)
    assert "columns missing" in str(err.value)
