"""Guards of fc/lcg1.lua: every guard latches back to ELEVON, re-arm only by cycling the switch, and what
happens on a guard (work order 6.3, Gate-2 decision E and item 9, D-08, R-07)."""
import math

import pytest
from conftest import enter, flying, rad, said
from harness import ELEVON, FC, LIQUID_FULL, LIQUID_ROLL, RTL

STATE = {LIQUID_ROLL: "LIQUID_ROLL", LIQUID_FULL: "LIQUID_FULL"}


def _world(**kw):
    def act(fc):
        for k, v in kw.items():
            setattr(fc.W, k, v)
    return act


def _gcs_lost(fc):
    fc.W.gcs_last_seen_ms = fc.W.time_ms - 6000     # a ground station was seen, then silent for longer than FS_LONG_TIMEOUT


# name, action, guard number, text in the message, time allowed [s]
GUARDS = [
    ("bank +46", _world(roll=rad(46.0)), 1, "bank", 0.02),
    ("bank -46", _world(roll=rad(-46.0)), 1, "bank", 0.02),
    ("pitch +26", _world(pitch=rad(26.0)), 2, "pitch", 0.02),
    ("pitch -21", _world(pitch=rad(-21.0)), 2, "pitch", 0.02),
    ("airspeed 13 m/s", lambda fc: fc.airspeed(13.0), 3, "airspeed low", 0.7),
    ("airspeed 30 m/s", lambda fc: fc.airspeed(30.0), 4, "airspeed high", 0.7),
    ("height 49 m", lambda fc: fc.height(49.0), 5, "height", 0.02),
    ("RC failsafe", _world(rc_valid=False), 6, "failsafe", 0.02),
    ("battery failsafe", _world(batt_failsafe=True), 6, "failsafe", 0.02),
    ("emergency stop", _world(estop=True), 6, "failsafe", 0.02),
    ("disarmed", _world(armed=False), 6, "failsafe", 0.02),
    ("ground station lost", _gcs_lost, 6, "failsafe", 0.02),
    ("flight mode change", _world(mode=RTL), 8, "flight mode", 0.02),
    ("no airspeed reading", _world(eas_valid=False), 12, "sensor data", 0.02),
    ("no velocity", _world(vel_valid=False), 12, "sensor data", 0.02),
    ("AHRS unhealthy", _world(healthy=False), 12, "sensor data", 0.02),
]


@pytest.mark.parametrize("name,act,code,text,within", GUARDS, ids=[g[0] for g in GUARDS])
def test_guard_latches_to_elevon(liquid, name, act, code, text, within):
    was = STATE[int(liquid.S.mode)]
    act(liquid)
    liquid.run(within)
    assert liquid.S.mode == ELEVON, name
    assert liquid.S.reason == code and liquid.S.latch
    msgs = [m for m in liquid.W.messages.values() if "GUARD" in m.text]
    assert len(msgs) == 1 and msgs[0].severity == 2
    assert msgs[0].text == f"LCG-1: GUARD {text} -> ELEVON (was {was})"


@pytest.mark.parametrize("act", [_world(roll=rad(44.0)), _world(pitch=rad(24.0)), _world(pitch=rad(-19.0)),
                                 lambda fc: fc.height(51.0), lambda fc: fc.airspeed(14.9), lambda fc: fc.airspeed(25.5)],
                         ids=["bank 44", "pitch 24", "pitch -19", "height 51", "14.9 m/s", "25.5 m/s"])
def test_no_guard_just_inside_the_limits(roll, act):
    roll.set(LCG_G_RSAT_T=0)                        # this test is about the fixed limits, not the saturation guard
    act(roll)
    roll.run(3.0)
    assert roll.S.mode == LIQUID_ROLL and not roll.S.latch


def test_ground_station_never_seen_or_failsafe_off_is_no_guard(roll):
    roll.W.gcs_last_seen_ms = 0
    roll.run(1.0)
    assert roll.S.mode == LIQUID_ROLL
    roll.set(FS_GCS_ENABL=0)
    roll.W.gcs_last_seen_ms = roll.W.time_ms - 60000
    roll.run(1.0)
    assert roll.S.mode == LIQUID_ROLL


def test_guards_do_nothing_in_elevon(fc):
    fc.W.roll, fc.W.pitch = rad(60.0), rad(-30.0)
    fc.height(20.0)
    fc.run(1.0)
    assert fc.S.mode == ELEVON and not fc.S.latch and fc.S.reason == 0
    assert fc.messages() == []


def test_rearm_only_by_cycling_the_switch(roll):
    roll.W.roll = rad(50.0)
    roll.step(1)
    roll.W.roll = 0.0                               # the condition is gone, the switch still asks for LIQUID_ROLL
    roll.run(6.0)
    assert roll.S.mode == ELEVON and roll.S.latch
    assert roll.S.block == 6 and said(roll, "guard latched: cycle switch")
    roll.switch(0)
    roll.step(1)
    assert not roll.S.latch
    roll.switch(1)
    roll.step(1)
    assert roll.S.mode == LIQUID_ROLL


def _busy(fc: FC) -> None:
    """Both pistons away from centre, the pump running, the firmware asking for different elevons."""
    fc.height(60.0)
    fc.spray_switch(1)
    fc.roll_stick(20.0)
    fc.W.roll = rad(12.0)
    fc.airspeed(16.6)
    fc.run(1.0)
    fc.demand(de=fc.predicted_trim(17.5) + rad(3.0), da=rad(4.0), throttle=0.7)
    fc.step(2)


def test_what_happens_on_a_guard(full):
    fc = full
    _busy(fc)
    xr, xp = fc.pistons()
    assert xr > 0.3 and xp > 0.1 and fc.pump() > 0.5
    frozen = fc.elevons()
    assert frozen == pytest.approx((fc.predicted_trim(17.5),) * 2, abs=rad(0.1))     # held at the captured trim
    assert fc.throttle() != pytest.approx(0.7, abs=0.02)
    fc.clear_messages()
    fc.W.roll = rad(46.0)
    fc.step(1)                                       # the cycle of the guard
    assert fc.S.mode == ELEVON and fc.S.latch and fc.S.reason == 1
    assert fc.pistons() == pytest.approx((0.0, 0.0), abs=1e-3)     # centred at once: no slew limit after a guard (R-07)
    assert fc.pump() == 0.0
    assert not fc.S.override
    assert said(fc, "GUARD bank")
    # D-08: nothing cancels the override; it is no longer refreshed and expires within LCG_OVR_MS
    fc.step(5)
    want = (fc.predicted_trim(17.5) + rad(3.0) + rad(4.0), fc.predicted_trim(17.5) + rad(3.0) - rad(4.0))
    assert fc.elevons() == pytest.approx(want, abs=rad(0.1))
    assert fc.throttle() == pytest.approx(0.7, abs=0.01)
    log = fc.logs("LCG1")[-1]
    assert log["St"] == ELEVON and log["Gd"] == 1


def test_elevons_revert_within_r07_time(full):
    fc = full
    fc.demand(da=rad(5.0))
    fc.step(3)
    assert fc.elevons()[0] == pytest.approx(fc.elevons()[1], abs=rad(0.05))      # frozen: the firmware is not heard
    fc.W.roll = rad(46.0)
    cycles = 0
    while abs(fc.elevons()[0] - fc.elevons()[1]) < rad(9.0):
        fc.step(1)
        cycles += 1
        assert cycles < 50
    assert cycles * 0.02 <= 0.3                      # R-07 (0.3 s); the time limit of the override is 0.1 s
    assert cycles * 0.02 <= fc.param("LCG_OVR_MS") * 1e-3 + 0.02


def test_spray_stays_off_after_a_guard_until_the_switches_are_safe(full):
    fc = full
    _busy(fc)
    fc.W.roll = rad(46.0)
    fc.step(1)
    fc.W.roll = 0.0
    fc.switch(0)
    fc.step(2)
    fc.switch(1)
    fc.run(1.0)                                      # back in a liquid state, spray switch never moved
    assert fc.S.mode == LIQUID_ROLL and fc.pump() == 0.0
    fc.switch(0)
    fc.spray_switch(0)
    fc.step(2)
    fc.spray_switch(1)
    fc.switch(1)
    fc.run(1.0)
    assert fc.pump() > 0.5


# ---- saturation guards with dwell time (Gate-2 decision E, item 9) ----------------------------------
def test_roll_saturation_guard_needs_the_dwell_time(roll):
    fc = roll
    fc.roll_stick(25.0)                              # the aircraft does not answer (leak, air in the loop)
    fc.run(1.4)
    assert fc.S.mode == LIQUID_ROLL and fc.pistons()[0] == pytest.approx(1.0, abs=1e-3)
    fc.run(0.2)
    assert fc.S.mode == ELEVON and fc.S.reason == 10
    assert said(fc, "GUARD roll saturation")


def test_roll_saturation_dwell_restarts_after_an_interruption(roll):
    fc = roll
    fc.roll_stick(25.0)
    fc.run(1.2)
    fc.W.roll = rad(22.0)                            # bank error back inside LCG_G_RSAT_E for one cycle
    fc.step(1)
    fc.W.roll = 0.0
    fc.run(1.4)
    assert fc.S.mode == LIQUID_ROLL
    fc.run(0.2)
    assert fc.S.reason == 10


def test_roll_saturation_without_bank_error_is_no_guard(roll):
    fc = roll
    fc.roll_stick(4.0)
    fc.W.gyro[1] = rad(-25.0)                        # a roll-rate disturbance drives the piston to the stop, bank error 4 deg
    fc.run(4.0)
    assert fc.pistons()[0] == pytest.approx(1.0, abs=1e-3)
    assert fc.S.mode == LIQUID_ROLL


def test_roll_saturation_guard_off_with_zero_dwell(roll):
    roll.set(LCG_G_RSAT_T=0)
    roll.roll_stick(25.0)
    roll.run(5.0)
    assert roll.S.mode == LIQUID_ROLL


def test_pitch_saturation_guard_needs_the_dwell_time(full):
    fc = full
    fc.airspeed(16.0)                                # 1.5 m/s slow and the piston cannot do more than its end stop
    fc.run(2.3)
    assert fc.S.mode == LIQUID_FULL
    assert fc.pistons()[1] == pytest.approx(fc.param("LCGP_STOP"), abs=2e-3)
    fc.run(0.6)
    assert fc.S.mode == ELEVON and fc.S.reason == 11
    assert said(fc, "GUARD pitch saturation")


def test_pitch_saturation_guard_only_in_liquid_full(roll):
    roll.airspeed(16.0)
    roll.run(6.0)
    assert roll.S.mode == LIQUID_ROLL


def test_pitch_saturation_guard_off_with_zero_dwell(full):
    full.set(LCG_G_PSAT_T=0)
    full.airspeed(16.0)
    full.run(6.0)
    assert full.S.mode == LIQUID_FULL


# ---- carriage position sensors (Gate-2 decision D) ----------------------------------------------------
def test_piston_that_does_not_follow_trips_the_mismatch_guard(roll):
    fc = roll
    fc.auto_feedback = False
    fc.feedback(0.0, 0.0)                            # roll carriage stuck at the centre
    fc.roll_stick(25.0)
    fc.run(0.3)
    assert fc.S.mode == LIQUID_ROLL
    fc.run(0.4)
    assert fc.S.mode == ELEVON and fc.S.reason == 7
    assert said(fc, "GUARD piston mismatch")


def test_piston_moving_at_the_slowest_credible_speed_is_no_mismatch(roll):
    fc = roll
    fc.set(LCG_G_RSAT_T=0)
    fc.auto_feedback = False
    fc.roll_stick(25.0)
    rate = 2.0 * 0.62 / fc.param("LCGR_STROKE")      # a little slower than LCG_G_PFOL allows for, inside the tolerance
    x = 0.0
    for _ in range(150):
        x = min(1.0, x + rate * 0.02)
        fc.feedback(x, 0.0)
        fc.step(1)
    assert fc.S.mode == LIQUID_ROLL


def test_silent_position_sensor_trips_the_mismatch_guard(full):
    full.auto_feedback = False
    full.feedback(None, None)
    full.run(0.2)
    assert full.S.mode == LIQUID_FULL                # shorter than LCG_G_PMIS_T: a single lost reading is tolerated
    full.run(0.2)
    assert full.S.mode == ELEVON and full.S.reason == 7


def test_position_sensor_on_a_bus_that_does_not_exist_blocks_entry():
    fc = FC(stored={"LCG_FB_BUS": 3})
    fc.fly()
    fc.run(2.0)
    fc.switch(1)
    fc.run(0.5)
    assert fc.S.mode == ELEVON and fc.S.block == 14 and not fc.W.script_dead


def test_analog_position_sensors():
    fc = FC(load=False, stored={"LCG_FB_TYPE": 2, "LCG_FB_R_SEL": 4, "LCG_FB_P_SEL": 8, "LCG_FB_R_LO": 0.3, "LCG_FB_R_HI": 3.0,
                                "LCG_FB_P_LO": 0.3, "LCG_FB_P_HI": 3.0}, auto_feedback=False)
    fc.W.analog_pins[4], fc.W.analog_pins[8] = 1.65, 1.65       # both carriages centred
    fc.load()
    fc.fly()
    fc.run(2.0)
    fc.switch(1)
    fc.step(2)
    assert fc.S.mode == LIQUID_ROLL and fc.S.xr_fb == pytest.approx(0.0, abs=1e-6)
    fc.W.analog_pins[4] = 3.0                        # reads +1 while the command is near the centre
    fc.run(0.5)
    assert fc.S.mode == ELEVON and fc.S.reason == 7


# ---- script errors (work order 6.3: protected call) ------------------------------------------------------
def test_script_error_latches_to_elevon_and_the_script_survives(full):
    fc = full
    _busy(fc)
    fc.clear_messages()
    fc.W.rel_d_valid = False                         # a binding returns nil where a number is expected
    assert fc.step(1)                                # the scheduler still has the script
    assert fc.S.mode == ELEVON and fc.S.latch and fc.S.reason == 9
    assert fc.pistons() == pytest.approx((0.0, 0.0), abs=1e-3) and fc.pump() == 0.0
    assert said(fc, "script error -> ELEVON")
    fc.step(5)
    want = fc.predicted_trim(17.5) + rad(3.0)
    assert sum(fc.elevons()) / 2 == pytest.approx(want, abs=rad(0.1))       # override expired: the firmware has the elevons
    assert fc.run(2.0) and not fc.W.script_dead
    assert sum("script error" in m for m in fc.messages()) == 1             # not one message per cycle
    fc.W.rel_d_valid = True
    fc.W.roll = 0.0
    fc.airspeed(17.5)
    fc.run(1.0)
    assert fc.S.mode == ELEVON                       # latched while the switch still asks for a liquid state
    fc.switch(0)
    fc.step(2)
    fc.switch(1)
    fc.step(2)
    assert fc.S.mode == LIQUID_ROLL


def test_script_error_in_elevon_blocks_entry_until_the_switch_is_cycled(fc):
    fc.switch(1)
    fc.W.rel_d_valid = False
    fc.run(0.5)
    fc.W.rel_d_valid = True
    fc.run(0.5)
    assert fc.S.mode == ELEVON and fc.S.latch
    fc.switch(0)
    fc.step(2)
    fc.switch(1)
    fc.step(2)
    assert fc.S.mode == LIQUID_ROLL


def test_dead_script_d08_override_expires_by_itself(full):
    fc = full
    fc.demand(da=rad(5.0), throttle=0.6)
    fc.step(2)
    fc.W.script_dead = True                          # the firmware removed the script (out of memory, instruction limit)
    fc.step(5)                                       # 100 ms, no cycle runs
    left, right = fc.elevons()
    assert left - right == pytest.approx(rad(10.0), abs=rad(0.1))
    assert fc.throttle() == pytest.approx(0.6, abs=0.01)
