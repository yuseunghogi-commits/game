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
    """Codes 7 (piston mismatch), 10 (roll saturation) and 11 (pitch saturation) have their own tests below."""
    assert {GUARD_NAMES[code] for code in GUARD_CASES} == {name for name, _, _ in GUARD_CASES.values()}
    assert set(GUARD_NAMES) == set(GUARD_CASES) | {0, 7, 10, 11}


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


def _slow(b: Bench, error: float) -> None:
    """Hold the measured airspeed ``error`` below the commanded speed (the bench aircraft does not respond)."""
    _set(b.s.v, b.par["v_ref"] - error)
    _set(b.s.gs, b.par["v_ref"] - error)


def test_pitch_saturation_guard(cfg, ctl_params):
    """Gate-2 decision E: the same guard on the pitch loop — pitch piston commanded to its end stop while the airspeed
    error stays large, for longer than the dwell time."""
    gd = cfg["control"]["guard"]
    dwell, err = float(gd["pitch_saturation_time_s"]), float(gd["pitch_saturation_speed_err_mps"])
    assert dwell > 0 and err > 0, "the baseline carries the pitch-saturation guard"
    assert ctl_params["v_ref"] - (err + 1.0) > ctl_params["v_guard"]         # the airspeed guard is not what trips here
    b = _bench(cfg, ctl_params)
    b.engage()
    _slow(b, err + 1.0)
    t_stop = b.run_until(lambda x: abs(x.out.xp[0]) >= ctl_params["xp_stop"] - 1e-6, 10.0)
    assert t_stop is not None, "the speed error drives the pitch piston to its stop"
    t = b.run_until(lambda x: x.out.trip[0], dwell + 2.0)
    assert t is not None and b.ctl.reason[0] == 11 and GUARD_NAMES[11] == "pitch_saturation"
    assert dwell - 2 * DT <= t <= dwell + 0.5                                # counted from the moment both conditions hold
    assert b.ctl.latch[0] and b.ctl.mode[0] == ELEVON


def test_pitch_saturation_guard_uses_a_dwell_not_an_instantaneous_trip(cfg, ctl_params):
    """Gate-2 item 9: an interruption of the condition starts the dwell again."""
    gd = cfg["control"]["guard"]
    dwell, err = float(gd["pitch_saturation_time_s"]), float(gd["pitch_saturation_speed_err_mps"])
    b = _bench(cfg, ctl_params)
    b.engage()
    _slow(b, err + 1.0)
    assert b.run_until(lambda x: abs(x.out.xp[0]) >= ctl_params["xp_stop"] - 1e-6, 10.0) is not None
    for _ in range(4):                        # four bursts, each shorter than the dwell, separated by one good second
        b.run(dwell - 0.3)
        assert not b.out.trip[0]
        _slow(b, 0.0)                         # speed error gone: the timer starts again
        b.run(1.0)
        _slow(b, err + 1.0)
        assert b.run_until(lambda x: abs(x.out.xp[0]) >= ctl_params["xp_stop"] - 1e-6, 10.0) is not None
    assert np.isnan(b.ctl.t_trip[0]) and b.ctl.mode[0] == LIQUID_FULL
    assert b.ctl.sat_pitch_longest[0] < dwell + 0.5


def test_pitch_saturation_guard_needs_both_conditions_and_liquid_full(cfg, ctl_params):
    gd = cfg["control"]["guard"]
    dwell, err = float(gd["pitch_saturation_time_s"]), float(gd["pitch_saturation_speed_err_mps"])
    # (a) speed error inside the threshold: no trip however long it lasts
    b = _bench(cfg, ctl_params)
    b.engage()
    _slow(b, err - 0.2)
    b.run(dwell + 4.0)
    assert np.isnan(b.ctl.t_trip[0]) and b.ctl.mode[0] == LIQUID_FULL
    # (b) LIQUID_ROLL: the pitch piston is not in use, so the guard does not exist there
    b = _bench(cfg, ctl_params)
    b.engage(LIQUID_ROLL)
    _slow(b, err + 1.0)
    b.run(dwell + 4.0)
    assert np.isnan(b.ctl.t_trip[0]) and b.ctl.mode[0] == LIQUID_ROLL and abs(b.out.xp[0]) < 1e-9
    # (c) dwell 0 in the YAML switches the guard off
    c = copy.deepcopy(cfg)
    c["control"]["guard"]["pitch_saturation_time_s"] = 0.0
    b = _bench(c, ctl_params)
    b.engage()
    _slow(b, err + 1.0)
    b.run(dwell + 4.0)
    assert np.isnan(b.ctl.t_trip[0]) and b.ctl.mode[0] == LIQUID_FULL


def test_roll_saturation_guard_dwell_restarts_after_an_interruption(cfg, ctl_params):
    gd = cfg["control"]["guard"]
    dwell = float(gd["roll_saturation_time_s"])
    big = np.radians(float(gd["roll_saturation_bank_err_deg"]) + 20.0)
    b = _bench(cfg, ctl_params)
    b.engage()
    for _ in range(4):
        b.cmd.phi[:] = big
        b.run(dwell - 0.2)                    # piston at its stop, bank error large, but shorter than the dwell
        assert not b.out.trip[0]
        b.s.phi[:] = big                      # one cycle without a bank error ...
        b.step()
        b.s.phi[:] = 0.0                      # ... and the dwell starts again
    assert np.isnan(b.ctl.t_trip[0]) and b.ctl.mode[0] == LIQUID_FULL
    b.run(dwell + 0.5)                        # the condition now holds without interruption
    assert b.out.trip[0] or b.ctl.reason[0] == 10


def test_pitch_piston_command_never_passes_the_end_stop(cfg, cfg_np, ctl_params):
    """D-04 / Gate-2 item 10(a): the software end stop is the mechanical end-stop setting, in both directions."""
    stop = float(cfg["pitch_loop"]["end_stop"]["fraction"])
    assert ctl_params["xp_stop"] == pytest.approx(stop) and 0.0 < stop < 1.0   # initial setting: part of the stroke only
    assert float(cfg["pitch_loop"]["end_stop"]["fraction_after_np"]) >= stop
    assert float(cfg_np["pitch_loop"]["end_stop"]["fraction"]) == pytest.approx(float(cfg["pitch_loop"]["end_stop"]["fraction_after_np"]))
    c = copy.deepcopy(cfg)
    c["control"]["guard"]["pitch_saturation_time_s"] = 0.0     # look at the limit itself, not at the guard
    ends = []
    for error in (+2.5, -2.5):
        b = _bench(c, ctl_params)
        b.engage()
        _slow(b, error)
        xp = []
        for _ in range(int(8.0 / DT)):
            b.step()
            xp.append((float(b.out.xp[0]), float(b.pitch.x[0])))
        xp = np.array(xp)
        assert np.abs(xp[:, 0]).max() == pytest.approx(stop, abs=1e-9)       # commanded position stops at the setting
        assert np.abs(xp[:, 1]).max() <= stop + 1e-6                         # and so does the carriage of the loop model
        assert b.ctl.mode[0] == LIQUID_FULL
        ends.append(xp[-1, 0])
    assert ends[0] == pytest.approx(-ends[1]) and abs(ends[0]) == pytest.approx(stop)   # one stop each way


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
    _set(b.s.agl, _spray_height(cfg, LIQUID_FULL))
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
# spray logic (section 6.5; modes of Gate-2 decision B and items 7, 8)
# ---------------------------------------------------------------------------
SPRAY_OFF, SPRAY_LOW, SPRAY_DEMO, SPRAY_DUMP = 0, 1, 2, 3


def _modes(cfg) -> dict:
    return cfg["spray"]["logic"]["modes"]


def _spray_height(cfg, level=ELEVON) -> float:
    """A height inside the spray window of the state: SPRAY_LOW in ELEVON, SPRAY_DEMO in the liquid states."""
    md = _modes(cfg)
    if level > ELEVON:
        return float(md["demo"]["agl_nominal_m"])
    return 0.5 * (float(md["low"]["agl_min_m"]) + float(md["low"]["agl_max_m"]))


def _spraying(cfg, par, level=ELEVON) -> Bench:
    b = _bench(cfg, par)
    _set(b.s.agl, _spray_height(cfg, level))
    if level > ELEVON:
        b.engage(level)
    b.cmd.spray[:] = True
    b.run(0.2)
    assert b.out.pump[0] == pytest.approx(b.pwm_nominal) and b.pwm_nominal > 0
    return b


@pytest.mark.parametrize("level", [ELEVON, LIQUID_ROLL, LIQUID_FULL])
def test_spray_works_in_every_state(cfg, ctl_params, level):
    """Section 6.5 "works in every state": SPRAY_LOW in ELEVON, SPRAY_DEMO in both liquid states."""
    b = _spraying(cfg, ctl_params, level)
    assert b.ctl.mode[0] == level
    assert b.ctl.spray_mode[0] == (SPRAY_LOW if level == ELEVON else SPRAY_DEMO)


def test_spray_windows_follow_the_decisions(cfg):
    """Gate-2 decision B / item 8 and D-12: the low pass stays below the demonstration, which starts at the liquid floor."""
    md, lg = _modes(cfg), cfg["spray"]["logic"]
    tc = lg["terrain_clearance"]
    assert float(md["low"]["agl_min_m"]) == pytest.approx(sum(float(v) for v in tc.values()))    # justified minimum
    assert float(md["low"]["agl_max_m"]) < float(md["demo"]["agl_min_m"])
    assert float(md["demo"]["agl_min_m"]) >= float(cfg["flight"]["agl_liquid_min_m"]) >= 50.0   # D-12
    assert float(md["demo"]["agl_min_m"]) < float(md["demo"]["agl_nominal_m"]) < float(md["demo"]["agl_max_m"]) <= 120.0
    assert float(lg["agl_min_m"]) == float(md["low"]["agl_min_m"]) and float(lg["agl_max_m"]) == float(md["demo"]["agl_max_m"])
    assert float(md["dump"]["agl_min_m"]) == float(md["low"]["agl_min_m"])
    assert 0.0 < float(md["demo"]["wind_max_mps"]) <= 3.0                                         # "light wind"


def _logic(b: Bench) -> dict:
    return b.cfg["spray"]["logic"]


def _low_height(b: Bench) -> float:
    return _spray_height(b.cfg, ELEVON)


SPRAY_GATES = {
    "switch off": (lambda b: _set(b.cmd.spray, False), lambda b: _set(b.cmd.spray, True)),
    "outside the zone": (lambda b: _set(b.cmd.in_zone, False), lambda b: _set(b.cmd.in_zone, True)),
    "below the SPRAY_LOW window": (lambda b: _set(b.s.agl, float(_modes(b.cfg)["low"]["agl_min_m"]) - 0.1),
                                   lambda b: _set(b.s.agl, _low_height(b))),
    "above the SPRAY_LOW window": (lambda b: _set(b.s.agl, float(_modes(b.cfg)["low"]["agl_max_m"]) + 0.1),
                                   lambda b: _set(b.s.agl, _low_height(b))),
    "at the SPRAY_DEMO height in ELEVON": (lambda b: _set(b.s.agl, _spray_height(b.cfg, LIQUID_FULL)),
                                           lambda b: _set(b.s.agl, _low_height(b))),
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
    assert b.out.pump[0] == 0.0 and b.ctl.spray_mode[0] == SPRAY_OFF, gate
    b.run(0.5)
    assert b.out.pump[0] == 0.0
    reopen(b)
    b.step()
    assert b.out.pump[0] == pytest.approx(b.pwm_nominal), gate


def test_spray_window_limits_are_inclusive_of_the_yaml_values(cfg, ctl_params):
    lg, low = cfg["spray"]["logic"], _modes(cfg)["low"]
    b = _spraying(cfg, ctl_params)
    for agl in (float(low["agl_min_m"]), float(low["agl_max_m"])):
        _set(b.s.agl, agl)
        b.step()
        assert b.out.pump[0] > 0
    _set(b.s.agl, _low_height(b))
    _set(b.s.gs, float(lg["groundspeed_min_mps"]))
    b.step()
    assert b.out.pump[0] > 0


def test_spray_demo_window_and_wind_limit(cfg, ctl_params):
    """SPRAY_DEMO (liquid states): only inside its height window and only in light wind."""
    demo = _modes(cfg)["demo"]
    b = _spraying(cfg, ctl_params, LIQUID_FULL)
    for agl in (float(demo["agl_min_m"]), float(demo["agl_max_m"])):          # limits are inclusive
        _set(b.s.agl, agl)
        b.step()
        assert b.out.pump[0] == pytest.approx(b.pwm_nominal) and b.ctl.spray_mode[0] == SPRAY_DEMO
    _set(b.s.agl, float(demo["agl_max_m"]) + 0.1)
    b.step()
    assert b.out.pump[0] == 0.0 and b.ctl.mode[0] == LIQUID_FULL              # too high: no spray, no guard
    _set(b.s.agl, float(demo["agl_nominal_m"]))
    b.step()
    assert b.out.pump[0] > 0
    wind = float(demo["wind_max_mps"])
    b.s.wind_ne[:] = [0.0, wind]                                               # at the limit: allowed
    b.step()
    assert b.out.pump[0] > 0
    b.s.wind_ne[:] = [0.6 * (wind + 0.1), 0.8 * (wind + 0.1)]                  # just above, from any direction
    b.step()
    assert b.out.pump[0] == 0.0 and b.ctl.mode[0] == LIQUID_FULL and not b.out.trip[0]
    b.s.wind_ne[:] = 0.0
    b.step()
    assert b.out.pump[0] == pytest.approx(b.pwm_nominal)                       # not latched: it is a condition, not a guard


def test_spray_low_has_no_wind_limit_of_its_own(cfg, ctl_params):
    """The low pass is limited by the drift check against the zone (below), not by the SPRAY_DEMO wind limit."""
    b = _spraying(cfg, ctl_params)
    b.s.wind_ne[:] = [0.0, float(_modes(cfg)["demo"]["wind_max_mps"]) + 2.0]
    b.step()
    assert b.out.pump[0] == pytest.approx(b.pwm_nominal) and b.ctl.spray_mode[0] == SPRAY_LOW


def _zone_bench(cfg, par, level=ELEVON) -> tuple[Bench, float]:
    """Bench with a spray zone centred on the origin; returns it with the usable radius (radius - margin)."""
    lg = cfg["spray"]["logic"]
    b = _bench(cfg, par)
    b.ctl.zone_centre = np.zeros((1, 2))
    _set(b.s.agl, _spray_height(cfg, level))
    if level > ELEVON:
        b.engage(level)
    b.cmd.spray[:] = True
    return b, float(lg["zone_radius_m"]) - float(lg["drift"]["zone_margin_m"])


def test_spray_zone_edge_is_the_radius_less_the_margin(cfg, ctl_params):
    b, usable = _zone_bench(cfg, ctl_params)
    b.s.v_e[:] = [0.0, b.par["v_ref"], 0.0]                 # flying east, i.e. along the edge (the lead point moves out by ~1 m)
    for north, runs in ((-(usable - 3.0), True), (-(usable + 1.0), False), (0.0, True)):
        b.s.pos_ne[:] = [north, 0.0]
        b.step()
        assert (b.out.pump[0] > 0) == runs, north
    assert usable < float(cfg["spray"]["logic"]["zone_radius_m"])


def test_spray_stops_before_the_aircraft_leaves_the_zone(cfg, ctl_params):
    """The pump needs time to stop: the point reached after the lead time must be inside as well."""
    b, usable = _zone_bench(cfg, ctl_params)
    lead = float(cfg["spray"]["logic"]["drift"]["pump_lead_s"]) * b.par["v_ref"]     # flying north at v_ref
    assert lead > 5.0
    b.s.pos_ne[:] = [usable - lead - 1.0, 0.0]
    b.step()
    assert b.out.pump[0] > 0
    b.s.pos_ne[:] = [usable - lead + 1.0, 0.0]              # still inside, but not one lead time from now
    b.step()
    assert b.out.pump[0] == 0.0
    b.s.pos_ne[:] = [-(usable - 1.0), 0.0]                  # entering: inside, and the lead point is further inside
    b.step()
    assert b.out.pump[0] > 0


@pytest.mark.parametrize("level", [ELEVON, LIQUID_FULL])
def test_spray_zone_check_includes_the_predicted_drift(cfg, ctl_params, level):
    """Gate-2 item 8: the landing point of the design droplet (height / settling speed x wind) must be inside the zone."""
    dr = cfg["spray"]["logic"]["drift"]
    b, usable = _zone_bench(cfg, ctl_params, level)
    b.s.v_e[:] = [0.0, b.par["v_ref"], 0.0]                 # flying east through the centre line
    wind = 1.5                                              # below the SPRAY_DEMO wind limit
    assert wind < float(_modes(cfg)["demo"]["wind_max_mps"])
    drift = wind * b.s.agl[0] / float(dr["settling_speed_mps"])
    assert drift > 5.0
    b.s.wind_ne[:] = [wind, 0.0]                            # blowing north
    b.s.pos_ne[:] = [usable - drift - 1.0, 0.0]
    b.step()
    assert b.out.pump[0] > 0
    b.s.pos_ne[:] = [usable - drift + 1.0, 0.0]             # the aircraft is inside, the droplets would land outside
    b.step()
    assert b.out.pump[0] == 0.0
    b.s.wind_ne[:] = [-wind, 0.0]                           # same place, wind towards the centre
    b.step()
    assert b.out.pump[0] > 0
    if level > ELEVON:                                      # the higher release drifts further than the low pass
        assert drift > wind * _spray_height(cfg, ELEVON) / float(dr["settling_speed_mps"])


def test_spray_stops_when_the_estimated_volume_is_used_up(cfg, ctl_params):
    """Dry-run protection: the script integrates the commanded flow and stops at zero."""
    flow = float(cfg["spray"]["flow_nominal_m3_s"])
    b = _bench(cfg, ctl_params)
    _set(b.s.agl, _low_height(b))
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
    _set(b.s.agl, _low_height(b))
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
    _set(b.s.agl, _low_height(b))             # back in ELEVON after the trip: only SPRAY_LOW could run, so go to its height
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
    _set(b.s.agl, _low_height(b))
    b.cmd.spray[:] = True
    b.run(0.2)
    nominal = b.out.pump[0]
    assert nominal == pytest.approx(b.pwm_nominal, rel=1e-6)   # at the reference ground speed nothing changes
    _set(b.s.gs, 0.8 * ctl_params["v_ref"])
    b.step()
    curve = b.ctl.pump_curve
    flow = np.interp(b.out.pump[0], curve[0], curve[1])
    assert flow == pytest.approx(0.8 * float(c["spray"]["flow_nominal_m3_s"]), rel=1e-6)


# ---------------------------------------------------------------------------
# dump before landing (Gate-2 item 7)
# ---------------------------------------------------------------------------
def _dumping(cfg, par) -> Bench:
    b = _bench(cfg, par)
    _set(b.s.agl, _low_height(b))
    b.cmd.dump[:] = True
    b.run(0.2)
    assert b.out.pump[0] == 1.0 and b.ctl.spray_mode[0] == SPRAY_DUMP        # full rate, not the nominal spray rate
    return b


def test_dump_runs_at_full_rate_and_past_the_estimated_empty_point(cfg, ctl_params):
    """The remaining-volume estimate is +-10 %: the dump runs on by the extra-run allowance so that the tank is really empty."""
    tank = float(cfg["spray"]["tank_nominal_m3"])
    extra = float(_modes(cfg)["dump"]["extra_run_fraction"])
    b = _bench(cfg, ctl_params)
    flow_max = float(np.interp(1.0, b.ctl.pump_curve[0], b.ctl.pump_curve[1]))
    assert flow_max > float(cfg["spray"]["flow_nominal_m3_s"])
    assert extra >= float(cfg["spray"]["logic"]["pump_calibration_error"])  # covers the calibration error of the estimate
    _set(b.s.agl, _low_height(b))
    b.cmd.dump[:] = True
    t_empty = b.run_until(lambda x: x.ctl.spray_remaining[0] == 0.0, 60.0)
    assert t_empty == pytest.approx(tank / flow_max, abs=3 * DT)
    assert b.out.pump[0] == 1.0                                             # estimate at zero: the pump keeps running
    t_stop = b.run_until(lambda x: x.out.pump[0] == 0.0, 30.0)
    assert t_stop == pytest.approx(extra * tank / flow_max, abs=3 * DT)
    b.run(1.0)
    assert b.out.pump[0] == 0.0 and b.ctl.spray_mode[0] == SPRAY_OFF        # and then stays off (dry-run protection)


DUMP_GATES = {
    "dump switch off": (lambda b: _set(b.cmd.dump, False), lambda b: _set(b.cmd.dump, True)),
    "outside the zone": (lambda b: _set(b.cmd.in_zone, False), lambda b: _set(b.cmd.in_zone, True)),
    "below the dump window": (lambda b: _set(b.s.agl, float(_modes(b.cfg)["dump"]["agl_min_m"]) - 0.1),
                              lambda b: _set(b.s.agl, _low_height(b))),
    "above the dump window": (lambda b: _set(b.s.agl, float(_modes(b.cfg)["dump"]["agl_max_m"]) + 0.1),
                              lambda b: _set(b.s.agl, _low_height(b))),
    "ground speed too low": (lambda b: _set(b.s.gs, float(_logic(b)["groundspeed_min_mps"]) - 0.1),
                             lambda b: _set(b.s.gs, b.par["v_ref"])),
    "not flying": (lambda b: _set(b.cmd.flying, False), lambda b: _set(b.cmd.flying, True)),
    "failsafe": (lambda b: _set(b.cmd.failsafe, True), lambda b: _set(b.cmd.failsafe, False)),
}


@pytest.mark.parametrize("gate", sorted(DUMP_GATES))
def test_dump_gate_stops_the_pump_and_releases_it_again(cfg, ctl_params, gate):
    """Item 7: "inside the spray zone only" — and every other spray condition holds for the dump as well."""
    close, reopen = DUMP_GATES[gate]
    b = _dumping(cfg, ctl_params)
    close(b)
    b.step()
    assert b.out.pump[0] == 0.0, gate
    reopen(b)
    b.step()
    assert b.out.pump[0] == 1.0, gate


def test_dump_window_reaches_from_the_low_pass_to_the_demo_ceiling(cfg, ctl_params):
    b = _dumping(cfg, ctl_params)
    for agl in (float(_modes(cfg)["dump"]["agl_min_m"]), 40.0, float(_modes(cfg)["dump"]["agl_max_m"])):
        _set(b.s.agl, agl)
        b.step()
        assert b.out.pump[0] == 1.0, agl


@pytest.mark.parametrize("level", [LIQUID_ROLL, LIQUID_FULL])
def test_dump_is_an_elevon_mode_function(cfg, ctl_params, level):
    """Item 7: "in ELEVON mode" — in a liquid state the dump position does nothing (and is not a guard)."""
    b = _bench(cfg, ctl_params)
    _set(b.s.agl, _spray_height(cfg, level))
    b.engage(level)
    b.cmd.dump[:] = True
    b.run(0.5)
    assert b.out.pump[0] == 0.0 and b.ctl.mode[0] == level and not b.out.trip[0]
    b.cmd.sw[:] = ELEVON                      # back on the elevons the dump starts
    b.run(0.2)
    assert b.ctl.mode[0] == ELEVON and b.out.pump[0] == 1.0


def test_dump_respects_the_zone_with_drift(cfg, ctl_params):
    dr = cfg["spray"]["logic"]["drift"]
    b, usable = _zone_bench(cfg, ctl_params)
    b.cmd.spray[:] = False
    b.cmd.dump[:] = True
    b.s.v_e[:] = [0.0, b.par["v_ref"], 0.0]
    wind = 4.0
    drift = wind * b.s.agl[0] / float(dr["settling_speed_mps"])
    b.s.wind_ne[:] = [wind, 0.0]
    b.s.pos_ne[:] = [usable - drift - 1.0, 0.0]
    b.step()
    assert b.out.pump[0] == 1.0
    b.s.pos_ne[:] = [usable - drift + 1.0, 0.0]
    b.step()
    assert b.out.pump[0] == 0.0


def test_spray_and_dump_cannot_be_on_together(cfg, ctl_params):
    """One three-position switch on the aircraft; if both flags are ever set the controller sprays at the nominal rate."""
    b = _dumping(cfg, ctl_params)
    b.cmd.spray[:] = True
    b.step()
    assert b.out.pump[0] == pytest.approx(b.pwm_nominal) and b.ctl.spray_mode[0] == SPRAY_LOW


def test_dump_stops_on_a_guard_trip_like_the_spray(cfg, ctl_params):
    """A latched guard stops every pump function until spray, dump and mode switch are all back to safe."""
    b = _spraying(cfg, ctl_params, LIQUID_FULL)
    _set(b.s.phi, np.radians(50.0))
    b.step()
    assert b.out.trip[0]
    _set(b.s.phi, 0.0)
    _set(b.s.agl, _low_height(b))
    b.cmd.spray[:] = False
    b.cmd.dump[:] = True                      # mode switch still in LIQUID_FULL: latched
    b.run(0.5)
    assert b.out.pump[0] == 0.0
    b.cmd.sw[:] = ELEVON                      # dump still selected: not "all safe" yet
    b.run(0.5)
    assert b.out.pump[0] == 0.0
    b.cmd.dump[:] = False
    b.run(0.1)
    b.cmd.dump[:] = True
    b.run(0.2)
    assert b.out.pump[0] == 1.0
