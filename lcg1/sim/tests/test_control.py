"""State machine, guards (work order section 6.3), elevon override (D-08) and
spray logic (section 6.5) of ``sim.control.Controller``.

The controller is exercised on a bench (sim/tests/helpers.py): the test sets
the sensor values, the piston feedback comes from the hydraulic loop models
following the controller's own commands.  Nothing here depends on the 6-DOF
model, so each guard is tested in isolation.
"""
from __future__ import annotations

import copy

import numpy as np
import pytest

from sim.control import ELEVON, GUARD_NAMES, LIQUID_FULL, LIQUID_ROLL

from .helpers import DT, Bench


def _bench(cfg, par, **kw) -> Bench:
    return Bench(cfg, par, **kw)


def _no_saturation_guard(cfg):
    """Configuration without the proposed roll-saturation guard (to look at the other guards alone)."""
    c = copy.deepcopy(cfg)
    c["control"]["guard"]["roll_saturation_time_s"] = 0.0
    return c


# ---------------------------------------------------------------------------
# entry
# ---------------------------------------------------------------------------
def test_engage_sequence_reaches_liquid_full(cfg, ctl_params):
    b = _bench(cfg, ctl_params)
    b.run(0.2)
    assert b.ctl.mode[0] == ELEVON and not b.out.override[0]
    b.cmd.sw[:] = LIQUID_FULL                 # asking for LIQUID_FULL directly goes through LIQUID_ROLL first
    b.step()
    assert b.ctl.mode[0] == LIQUID_ROLL
    tau = float(cfg["control"]["capture_filter_tau_s"])
    t_full = b.run_until(lambda x: x.ctl.mode[0] == LIQUID_FULL, 5.0)
    assert t_full is not None and t_full >= tau - DT   # the trim capture filter must have settled
    assert b.out.override[0] and not b.ctl.refused[0] and not b.ctl.latch[0]


@pytest.mark.parametrize("what, change", [
    ("bank too large", lambda b: b.s.phi.__setitem__(slice(None), np.radians(16.0))),
    ("too slow", lambda b: (b.s.v.__setitem__(slice(None), b.par["v_guard"] + 0.5), b.ctl.v_f.__setitem__(slice(None), b.par["v_guard"] + 0.5))),
    ("too low", lambda b: b.s.agl.__setitem__(slice(None), b.par["agl_min"] - 1.0)),
    ("not flying", lambda b: b.cmd.flying.__setitem__(slice(None), False)),
    ("flight mode not allowed", lambda b: b.cmd.mode_ok.__setitem__(slice(None), False)),
    ("failsafe", lambda b: b.cmd.failsafe.__setitem__(slice(None), True)),
])
def test_entry_conditions_block_the_switch(cfg, ctl_params, what, change):
    b = _bench(cfg, ctl_params)
    change(b)
    b.cmd.sw[:] = LIQUID_ROLL
    b.run(1.0)
    assert b.ctl.mode[0] == ELEVON, what
    assert not b.out.override[0]
    assert np.isnan(b.ctl.t_trip[0])          # refusing entry is not a guard trip


def test_entry_needs_centred_pistons(cfg, ctl_params):
    b = _bench(cfg, ctl_params)
    tol = float(cfg["control"]["entry"]["piston_centred_tol"])
    b.roll.set_x(2.0 * tol)
    b.stuck.add("roll")
    b.cmd.sw[:] = LIQUID_ROLL
    b.run(1.0)
    assert b.ctl.mode[0] == ELEVON
    b.roll.set_x(0.5 * tol)
    b.run(0.1)
    assert b.ctl.mode[0] == LIQUID_ROLL


# ---------------------------------------------------------------------------
# guards
# ---------------------------------------------------------------------------
def _set(arr, value):
    arr[...] = value


GUARD_CASES = {
    1: ("bank", lambda b: _set(b.s.phi, np.radians(float(b.cfg["control"]["guard"]["bank_max_deg"]) + 1.0)),
        lambda b: _set(b.s.phi, 0.0)),
    2: ("pitch", lambda b: _set(b.s.theta, np.radians(float(b.cfg["control"]["guard"]["pitch_max_deg"]) + 1.0)),
        lambda b: _set(b.s.theta, b.par["theta_ff"])),
    3: ("airspeed_low", lambda b: _set(b.s.v, b.par["v_guard"] - 1.0), lambda b: _set(b.s.v, b.par["v_ref"])),
    4: ("airspeed_high", lambda b: _set(b.s.v, b.par["v_max"] + 1.0), lambda b: _set(b.s.v, b.par["v_ref"])),
    5: ("agl", lambda b: _set(b.s.agl, b.par["agl_min"] - 1.0), lambda b: _set(b.s.agl, 80.0)),
    6: ("failsafe", lambda b: _set(b.cmd.failsafe, True), lambda b: _set(b.cmd.failsafe, False)),
    8: ("flight_mode", lambda b: _set(b.cmd.mode_ok, False), lambda b: _set(b.cmd.mode_ok, True)),
    9: ("script_error", lambda b: _set(b.cmd.script_error, True), lambda b: _set(b.cmd.script_error, False)),
}


def test_guard_table_matches_the_controller():
    """Codes 7 (piston mismatch) and 10 (roll saturation) have their own tests below."""
    assert {GUARD_NAMES[code] for code in GUARD_CASES} == {name for name, _, _ in GUARD_CASES.values()}
    assert set(GUARD_NAMES) == set(GUARD_CASES) | {0, 7, 10}


@pytest.mark.parametrize("code", sorted(GUARD_CASES))
@pytest.mark.parametrize("level", [LIQUID_ROLL, LIQUID_FULL])
def test_guard_trips_latches_and_rearms_only_by_cycling_the_switch(cfg, ctl_params, code, level):
    name, violate, restore = GUARD_CASES[code]
    b = _bench(cfg, ctl_params)
    b.engage(level)
    assert b.ctl.mode[0] == level, "bench did not reach the liquid mode"
    violate(b)
    # the airspeed guards act on the filtered airspeed (flight.airspeed_filter_tau_s), the others on the next cycle
    limit = 3.0 if code in (3, 4) else DT
    t = b.run_until(lambda x: x.out.trip[0], limit)
    assert t is not None, f"guard '{name}' did not trip"
    if code in (3, 4):
        assert t > DT, "the airspeed guard must not act on a single sample"
    assert b.ctl.mode[0] == ELEVON
    assert b.ctl.reason[0] == code and GUARD_NAMES[int(b.ctl.reason[0])] == name
    assert b.ctl.latch[0] and b.ctl.spray_stop[0]
    assert np.isfinite(b.ctl.t_trip[0])
    assert b.out.xr[0] == 0.0 and b.out.xp[0] == 0.0     # pistons are sent to centre at once
    # condition gone, switch still asking for the liquid mode: stays in ELEVON
    restore(b)
    b.run(3.0)
    assert b.ctl.mode[0] == ELEVON and b.ctl.latch[0], f"'{name}' re-armed without cycling the switch"
    assert not b.out.override[0]
    # cycle the switch: re-armed
    b.cycle_switch()
    assert not b.ctl.latch[0]
    b.engage(level)
    assert b.ctl.mode[0] == level, f"'{name}' did not re-arm after cycling the switch"
    assert b.ctl.reason[0] == code                        # the last reason stays readable for the log


def test_guards_do_nothing_in_elevon_mode(cfg, ctl_params):
    b = _bench(cfg, ctl_params)
    for _, violate, _ in GUARD_CASES.values():
        violate(b)
    b.run(1.0)
    assert b.ctl.mode[0] == ELEVON and not b.ctl.latch[0] and np.isnan(b.ctl.t_trip[0])
    assert b.ctl.reason[0] == 0


def test_cycling_the_switch_while_the_condition_persists_does_not_rearm(cfg, ctl_params):
    b = _bench(cfg, ctl_params)
    b.engage()
    _set(b.s.agl, b.par["agl_min"] - 5.0)
    b.run(0.2)
    assert b.ctl.latch[0]
    b.cycle_switch()
    b.engage()
    assert b.ctl.mode[0] == ELEVON            # still below the floor: entry is refused
    _set(b.s.agl, 80.0)
    b.cycle_switch()
    b.engage()
    assert b.ctl.mode[0] == LIQUID_FULL


# ---------------------------------------------------------------------------
# piston-follow check (guard 7) and roll-saturation guard (guard 10)
# ---------------------------------------------------------------------------
def _stroke_cycle(b: Bench, seconds_each: float = 1.5) -> None:
    """Bank commands that send the roll piston stop to stop: centre -> +1 -> -1 (a full stroke) -> +1."""
    bank = np.radians(float(b.cfg["flight"]["bank_cmd_deg"]))
    for sign in (+1.0, -1.0, +1.0):
        b.cmd.phi[:] = sign * bank
        b.run(seconds_each)


def test_piston_follow_check_accepts_a_normal_full_stroke(cfg, ctl_params):
    c = _no_saturation_guard(cfg)
    b = _bench(c, ctl_params)
    b.engage()
    _stroke_cycle(b)
    xr = np.array([h["xr_fb"][0] for h in b.history])
    assert xr.max() > 0.98 and xr.min() < -0.98, "the bench did not produce a full stroke"
    assert np.isnan(b.ctl.t_trip[0]) and b.ctl.mode[0] == LIQUID_FULL
    assert b.ctl.mismatch_t[0] == 0.0


def test_piston_follow_check_accepts_the_slowest_credible_servo(cfg, ctl_params):
    """A servo at ``piston_follow_fraction`` of the nominal stroke speed is still inside the band."""
    c = _no_saturation_guard(cfg)
    frac = float(c["control"]["guard"]["piston_follow_fraction"])
    b = _bench(c, ctl_params, speed_scale=frac + 0.1)
    b.engage()
    _stroke_cycle(b, seconds_each=2.5)
    assert np.isnan(b.ctl.t_trip[0])


def test_piston_follow_check_catches_a_jammed_piston(cfg, ctl_params):
    c = _no_saturation_guard(cfg)
    gd = c["control"]["guard"]
    b = _bench(c, ctl_params)
    b.engage()
    b.stuck.add("roll")                       # jammed at centre
    b.cmd.phi[:] = np.radians(float(c["flight"]["bank_cmd_deg"]))
    t = b.run_until(lambda x: x.out.trip[0], 3.0)
    assert t is not None and b.ctl.reason[0] == 7 and GUARD_NAMES[7] == "piston_mismatch"
    # not before the persistence time, and soon enough to matter (S8: detected in about a second)
    assert float(gd["piston_mismatch_time_s"]) < t < 1.5
    assert b.ctl.mode[0] == ELEVON and b.ctl.latch[0]


def test_piston_follow_check_catches_a_runaway_piston(cfg, ctl_params):
    """Piston driven to an end stop against a centred command (hard-over)."""
    c = _no_saturation_guard(cfg)
    b = _bench(c, ctl_params)
    b.engage()
    b.stuck.add("roll")
    for _ in range(200):
        b.roll.step(np.ones(1), DT / 2)       # something else drives the carriage to +1
        if abs(b.roll.x[0]) > 0.6:
            break
    t = b.run_until(lambda x: x.out.trip[0], 2.0)
    assert t is not None and b.ctl.reason[0] == 7


def test_without_feedback_pot_the_follow_check_is_absent(cfg, ctl_params):
    c = _no_saturation_guard(cfg)
    c["control"]["guard"]["piston_feedback_fitted"] = False
    b = _bench(c, ctl_params)
    b.engage()
    b.stuck.add("roll")
    b.cmd.phi[:] = np.radians(float(c["flight"]["bank_cmd_deg"]))
    b.run(3.0)
    assert np.isnan(b.ctl.t_trip[0]) and b.ctl.mode[0] == LIQUID_FULL


def test_roll_saturation_guard(cfg, ctl_params):
    """Proposed guard (not in work order section 6.3): piston commanded to its stop while the bank error stays large."""
    gd = cfg["control"]["guard"]
    t_sat = float(gd["roll_saturation_time_s"])
    assert t_sat > 0, "the baseline carries the proposed guard"
    b = _bench(cfg, ctl_params)
    b.engage()
    b.cmd.phi[:] = np.radians(float(gd["roll_saturation_bank_err_deg"]) + 20.0)   # the bench aircraft never banks
    t = b.run_until(lambda x: x.out.trip[0], t_sat + 2.0)
    assert t is not None and b.ctl.reason[0] == 10 and GUARD_NAMES[10] == "roll_saturation"
    assert t_sat < t < t_sat + 0.5
    assert b.ctl.latch[0] and b.ctl.mode[0] == ELEVON


def test_roll_saturation_guard_needs_both_conditions(cfg, ctl_params):
    gd = cfg["control"]["guard"]
    t_sat = float(gd["roll_saturation_time_s"])
    # (a) large bank error that is shorter than the persistence time
    b = _bench(cfg, ctl_params)
    b.engage()
    b.cmd.phi[:] = np.radians(25.0)
    b.run(t_sat - 0.5)
    b.s.phi[:] = np.radians(25.0)             # the aircraft arrives
    b.run(t_sat + 1.0)
    assert np.isnan(b.ctl.t_trip[0]) and b.ctl.mode[0] == LIQUID_FULL
    # (b) bank error inside the threshold: the piston is not at its stop for long, no trip however long it lasts
    b = _bench(cfg, ctl_params)
    b.engage()
    b.cmd.phi[:] = np.radians(float(gd["roll_saturation_bank_err_deg"]) - 1.0)
    b.run(t_sat + 3.0)
    assert np.isnan(b.ctl.t_trip[0])
    # (c) switched off by the YAML
    b = _bench(_no_saturation_guard(cfg), ctl_params)
    b.engage()
    b.cmd.phi[:] = np.radians(25.0)
    b.run(t_sat + 3.0)
    assert np.isnan(b.ctl.t_trip[0])


# ---------------------------------------------------------------------------
# elevon override (D-08) and hand-back (R-07)
# ---------------------------------------------------------------------------
def _time_to_override_off(b: Bench) -> float:
    t = b.run_until(lambda x: not x.out.override[0], 1.0)
    assert t is not None, "the elevon override never ended"
    return t


def test_override_freezes_the_elevons_only_while_it_is_refreshed(cfg, ctl_params):
    b = _bench(cfg, ctl_params)
    b.engage()
    frozen = (b.out.de_left[0], b.out.de_right[0])
    b.s.q[:] = np.radians(20.0)               # a disturbance the baseline controller would answer with elevon
    b.s.p[:] = np.radians(20.0)
    b.run(0.5)
    assert b.out.override[0]
    assert (b.out.de_left[0], b.out.de_right[0]) == pytest.approx(frozen, abs=1e-12)
    # LIQUID_ROLL: roll is frozen (same differential), pitch belongs to the baseline controller
    b2 = _bench(cfg, ctl_params)
    b2.engage(LIQUID_ROLL)
    d0, c0 = b2.out.de_left[0] - b2.out.de_right[0], b2.out.de_left[0] + b2.out.de_right[0]
    b2.s.q[:] = np.radians(20.0)
    b2.s.p[:] = np.radians(20.0)
    b2.run(0.2)
    assert b2.out.de_left[0] - b2.out.de_right[0] == pytest.approx(d0, abs=1e-12)
    assert abs((b2.out.de_left[0] + b2.out.de_right[0]) - c0) > np.radians(1.0)


def test_override_expires_after_a_guard_trip(cfg, ctl_params):
    timeout = float(cfg["control"]["override_timeout_s"])
    b = _bench(cfg, ctl_params)
    b.engage()
    b.s.q[:] = np.radians(20.0)
    b.run(0.2)
    frozen = b.out.de_left[0]
    _set(b.cmd.failsafe, True)
    b.step()
    assert b.out.trip[0] and b.ctl.mode[0] == ELEVON
    t_off = DT + _time_to_override_off(b) if b.out.override[0] else DT
    assert t_off <= timeout + DT + 1e-9       # one refresh period after the trip cycle at most
    assert t_off <= float(cfg["requirements"]["R-07"]["revert_time_s"])
    assert abs(b.out.de_left[0] - frozen) > np.radians(1.0)   # the baseline controller has the elevons again
    b.run(1.0)
    assert not b.out.override[0]


def test_override_expires_by_itself_when_the_script_dies(cfg, ctl_params):
    """D-08: nothing has to "release" the elevons — the override is a time-limited request."""
    timeout = float(cfg["control"]["override_timeout_s"])
    b = _bench(cfg, ctl_params)
    b.engage()
    b.cmd.phi[:] = np.radians(10.0)
    b.cmd.spray[:] = True
    b.run(0.3)
    xr, pump = b.out.xr[0], b.out.pump[0]
    assert b.out.override[0] and abs(xr) > 0.1 and pump > 0
    _set(b.cmd.alive, False)                  # script stops running; mode, latch and commands are never touched again
    t_off = _time_to_override_off(b)
    assert timeout - DT - 1e-9 <= t_off <= timeout + DT + 1e-9
    b.run(1.0)
    assert not b.out.override[0]
    assert np.isnan(b.ctl.t_trip[0])          # no guard can run in a dead script
    assert b.out.xr[0] == xr                  # the servo keeps its last command ...
    assert b.out.pump[0] == pump              # ... and so does the pump (S11: Phase-3 requirement for the pump output)


def test_switching_back_to_elevon_releases_within_the_timeout(cfg, ctl_params):
    b = _bench(cfg, ctl_params)
    b.engage()
    b.cmd.sw[:] = ELEVON
    b.step()
    assert b.ctl.mode[0] == ELEVON and not b.ctl.latch[0] and np.isnan(b.ctl.t_trip[0])
    t_off = DT + _time_to_override_off(b) if b.out.override[0] else DT
    assert t_off <= float(cfg["control"]["override_timeout_s"]) + DT + 1e-9


# ---------------------------------------------------------------------------
# trim check on entry to LIQUID_FULL (Gate-1 decision 6)
# ---------------------------------------------------------------------------
@pytest.mark.parametrize("offset_in_tolerances, enters", [(0.0, True), (0.8, True), (-0.8, True), (1.3, False), (-1.3, False)])
def test_trim_check_refuses_entry_outside_the_tolerance(cfg, ctl_params, offset_in_tolerances, enters):
    tol = ctl_params["trim_tol"]
    assert tol == pytest.approx(np.radians(float(cfg["control"]["trim_check"]["tolerance_deg"])))
    b = _bench(cfg, ctl_params)
    b.ctl.pred_de0 = b.ctl.pred_de0 - offset_in_tolerances * tol   # captured trim differs from the prediction
    b.engage()
    if enters:
        assert b.ctl.mode[0] == LIQUID_FULL and not b.ctl.refused[0]
    else:
        assert b.ctl.mode[0] == LIQUID_ROLL   # stays where it was: roll by liquid, pitch by elevon
        assert b.ctl.refused[0]
        assert np.isnan(b.ctl.t_trip[0]) and not b.ctl.latch[0]   # a refusal is not a guard trip
        b.run(3.0)
        assert b.ctl.mode[0] == LIQUID_ROLL


def test_trim_check_can_be_switched_off_in_the_yaml(cfg, ctl_params):
    c = copy.deepcopy(cfg)
    assert c["control"]["trim_check"]["enabled"] is True
    c["control"]["trim_check"]["enabled"] = False
    b = _bench(c, ctl_params)
    b.ctl.pred_de0 = b.ctl.pred_de0 - 3.0 * ctl_params["trim_tol"]
    b.engage()
    assert b.ctl.mode[0] == LIQUID_FULL and not b.ctl.refused[0]


def test_trim_check_follows_the_spray_load_and_speed(cfg, ctl_params):
    """The prediction is a line in C_L: a lighter aircraft (tank empty) at the same speed is predicted with
    less up-elevon, so the same captured trim is refused."""
    b = _bench(cfg, ctl_params)
    b.ctl.spray_remaining[:] = 0.0
    k, tol = ctl_params["trim_k_cl"], ctl_params["trim_tol"]
    d_cl = ctl_params["cl_ref"] * (ctl_params["rho_liquid"] * float(cfg["spray"]["tank_nominal_m3"])
                                   / (ctl_params["mass_dry"] + ctl_params["rho_liquid"] * float(cfg["spray"]["tank_nominal_m3"])))
    shift = abs(k * d_cl)
    b.engage()
    assert b.ctl.refused[0] == (shift > tol)
    assert abs(b.ctl.trim_error[0]) == pytest.approx(shift, rel=0.02)


# ---------------------------------------------------------------------------
# spray logic (section 6.5)
# ---------------------------------------------------------------------------
def _spraying(cfg, par, level=ELEVON) -> Bench:
    b = _bench(cfg, par)
    if level > ELEVON:
        b.engage(level)
    b.cmd.spray[:] = True
    b.run(0.2)
    assert b.out.pump[0] == pytest.approx(b.pwm_nominal) and b.pwm_nominal > 0
    return b


@pytest.mark.parametrize("level", [ELEVON, LIQUID_ROLL, LIQUID_FULL])
def test_spray_works_in_every_state(cfg, ctl_params, level):
    b = _spraying(cfg, ctl_params, level)
    assert b.ctl.mode[0] == level


def _logic(b: Bench) -> dict:
    return b.cfg["spray"]["logic"]


SPRAY_GATES = {
    "switch off": (lambda b: _set(b.cmd.spray, False), lambda b: _set(b.cmd.spray, True)),
    "outside the zone": (lambda b: _set(b.cmd.in_zone, False), lambda b: _set(b.cmd.in_zone, True)),
    "below the AGL window": (lambda b: _set(b.s.agl, float(_logic(b)["agl_min_m"]) - 0.1), lambda b: _set(b.s.agl, 80.0)),
    "above the AGL window": (lambda b: _set(b.s.agl, float(_logic(b)["agl_max_m"]) + 0.1), lambda b: _set(b.s.agl, 80.0)),
    "ground speed too low": (lambda b: _set(b.s.gs, float(_logic(b)["groundspeed_min_mps"]) - 0.1),
                             lambda b: _set(b.s.gs, b.par["v_ref"])),
    "not flying": (lambda b: _set(b.cmd.flying, False), lambda b: _set(b.cmd.flying, True)),
    "failsafe": (lambda b: _set(b.cmd.failsafe, True), lambda b: _set(b.cmd.failsafe, False)),
}


@pytest.mark.parametrize("gate", sorted(SPRAY_GATES))
def test_spray_gate_stops_the_pump_and_releases_it_again(cfg, ctl_params, gate):
    close, reopen = SPRAY_GATES[gate]
    b = _spraying(cfg, ctl_params)            # ELEVON mode: no guard is involved, only the spray logic
    close(b)
    b.step()
    assert b.out.pump[0] == 0.0, gate
    b.run(0.5)
    assert b.out.pump[0] == 0.0
    reopen(b)
    b.step()
    assert b.out.pump[0] == pytest.approx(b.pwm_nominal), gate


def test_spray_window_limits_are_inclusive_of_the_yaml_values(cfg, ctl_params):
    lg = cfg["spray"]["logic"]
    b = _spraying(cfg, ctl_params)
    for agl in (float(lg["agl_min_m"]), float(lg["agl_max_m"])):
        _set(b.s.agl, agl)
        b.step()
        assert b.out.pump[0] > 0
    _set(b.s.agl, 80.0)
    _set(b.s.gs, float(lg["groundspeed_min_mps"]))
    b.step()
    assert b.out.pump[0] > 0


def test_spray_stops_when_the_estimated_volume_is_used_up(cfg, ctl_params):
    """Dry-run protection: the script integrates the commanded flow and stops at zero."""
    flow = float(cfg["spray"]["flow_nominal_m3_s"])
    b = _bench(cfg, ctl_params)
    b.ctl.spray_remaining[:] = 2.0 * flow     # two seconds of spraying left
    b.cmd.spray[:] = True
    t = b.run_until(lambda x: x.out.pump[0] == 0.0, 5.0)
    assert t == pytest.approx(2.0, abs=2 * DT)
    assert b.ctl.spray_remaining[0] == 0.0
    b.run(1.0)
    assert b.out.pump[0] == 0.0               # stays off
    b.cmd.spray[:] = False                    # cycling the switch does not conjure liquid
    b.run(0.1)
    b.cmd.spray[:] = True
    b.run(0.2)
    assert b.out.pump[0] == 0.0


def test_remaining_volume_follows_the_commanded_flow(cfg, ctl_params):
    flow = float(cfg["spray"]["flow_nominal_m3_s"])
    b = _bench(cfg, ctl_params)
    v0 = b.ctl.spray_remaining[0]
    assert v0 == pytest.approx(float(cfg["spray"]["tank_nominal_m3"]))
    b.cmd.spray[:] = True
    b.run(4.0)
    assert v0 - b.ctl.spray_remaining[0] == pytest.approx(4.0 * flow, rel=0.01)
    b.cmd.spray[:] = False
    b.run(1.0)
    left = b.ctl.spray_remaining[0]
    b.run(1.0)
    assert b.ctl.spray_remaining[0] == left   # nothing is counted while the pump is off


def test_guard_trip_stops_the_spray_until_both_switches_are_safe(cfg, ctl_params):
    b = _spraying(cfg, ctl_params, LIQUID_FULL)
    _set(b.s.phi, np.radians(50.0))           # bank guard
    b.step()
    assert b.out.trip[0] and b.out.pump[0] == 0.0
    _set(b.s.phi, 0.0)
    b.run(1.0)
    assert b.out.pump[0] == 0.0               # spray switch still on: stays stopped
    b.cmd.spray[:] = False                    # spray switch off alone is not enough ...
    b.run(0.1)
    b.cmd.spray[:] = True
    b.run(0.2)
    assert b.out.pump[0] == 0.0
    b.cmd.spray[:] = False                    # ... the mode switch must be back in ELEVON as well
    b.cmd.sw[:] = ELEVON
    b.run(0.1)
    b.cmd.spray[:] = True
    b.run(0.2)
    assert b.out.pump[0] == pytest.approx(b.pwm_nominal)


def test_speed_proportional_flow_option(cfg, ctl_params):
    c = copy.deepcopy(cfg)
    c["spray"]["logic"]["speed_proportional"] = True
    b = _bench(c, ctl_params)
    b.cmd.spray[:] = True
    b.run(0.2)
    nominal = b.out.pump[0]
    assert nominal == pytest.approx(b.pwm_nominal, rel=1e-6)   # at the reference ground speed nothing changes
    _set(b.s.gs, 0.8 * ctl_params["v_ref"])
    b.step()
    curve = b.ctl.pump_curve
    flow = np.interp(b.out.pump[0], curve[0], curve[1])
    assert flow == pytest.approx(0.8 * float(c["spray"]["flow_nominal_m3_s"]), rel=1e-6)
