"""State machine of fc/lcg1.lua: transitions and entry conditions (work order 6.3)."""
import pytest
from conftest import enter, flying, rad, said
from harness import ELEVON, FC, LIQUID_FULL, LIQUID_ROLL, MANUAL, RTL


def test_script_loads_and_reports():
    fc = FC()
    assert fc.S.mode == ELEVON
    assert said(fc, "script loaded")
    assert not fc.W.script_dead


def test_elevon_state_only_centres_the_pistons(fc):
    writes = fc.W.writes
    fc.step(10)
    assert fc.S.mode == ELEVON
    assert fc.W.writes - writes == 30               # roll piston, pitch piston, pump: nothing on the elevons or throttle
    assert fc.pistons() == pytest.approx((0.0, 0.0), abs=1e-3)
    assert fc.pump() == 0.0
    assert fc.messages() == []


def test_on_the_ground_the_switch_does_nothing():
    fc = FC()                                       # disarmed, not flying
    fc.switch(2)
    fc.run(3.0)
    assert fc.S.mode == ELEVON
    assert said(fc, "not entering LIQUID_FULL: not flying")


def test_switch_to_liquid_roll(fc):
    fc.switch(1)
    fc.step(1)
    assert fc.S.mode == LIQUID_ROLL
    assert said(fc, "ELEVON -> LIQUID_ROLL")
    writes = fc.W.writes
    fc.step(10)
    assert fc.W.writes - writes == 50               # + the two elevons every cycle (D-08)


def test_switch_straight_to_full_passes_through_liquid_roll(fc):
    fc.switch(2)
    fc.step(1)
    assert fc.S.mode == LIQUID_ROLL
    fc.run(0.9)
    assert fc.S.mode == LIQUID_ROLL                 # the capture filters need LCG_CAP_TAU in LIQUID_ROLL first
    fc.run(0.3)
    assert fc.S.mode == LIQUID_FULL
    assert said(fc, "LIQUID_ROLL -> LIQUID_FULL")
    writes = fc.W.writes
    fc.step(10)
    assert fc.W.writes - writes == 60               # + the throttle


def test_switch_down_one_step_at_a_time(full):
    full.switch(1)
    full.step(1)
    assert full.S.mode == LIQUID_ROLL and not full.S.latch
    full.switch(0)
    full.step(1)
    assert full.S.mode == ELEVON and not full.S.latch
    assert said(full, "LIQUID_FULL -> LIQUID_ROLL") and said(full, "LIQUID_ROLL -> ELEVON")


def test_switch_from_full_to_elevon(full):
    full.switch(0)
    full.step(1)
    assert full.S.mode == ELEVON and not full.S.latch and full.S.reason == 0
    full.switch(2)                                  # no latch: straight back in
    full.run(1.5)
    assert full.S.mode == LIQUID_FULL


def _set(name, value):
    def act(fc):
        fc.set(**{name: value})
    return act


def _world(**kw):
    def act(fc):
        for k, v in kw.items():
            setattr(fc.W, k, v)
    return act


def _sensor(xr, xp):
    def act(fc):
        fc.auto_feedback = False
        fc.feedback(xr, xp)
    return act


def _mixer(fc):
    fc.W.elevon_extra[1] = 40                       # the firmware puts out something the script's mixer model does not give
    fc.run(4.0)


def _speed(v):
    def act(fc):
        fc.airspeed(v)
        fc.run(3.0)
    return act


BLOCKS = [
    ("LCG_ENABLE off", _set("LCG_ENABLE", 0), 1, "disabled"),
    ("elevon output not found", _set("SERVO1_FUNCTION", 0), 2, "outputs not found"),
    ("no airspeed sensor", _set("ARSPD_TYPE", 0), 3, "no airspeed sensor"),
    ("airspeed sensor not used", _set("ARSPD_USE", 0), 3, "no airspeed sensor"),
    ("servo auto trim on", _set("SERVO_AUTO_TRIM", 1), 4, "SERVO_AUTO_TRIM"),
    ("elevon mixer differs", _mixer, 5, "mixer"),
    ("RC failsafe", _world(rc_valid=False), 7, "failsafe"),
    ("battery failsafe", _world(batt_failsafe=True), 7, "failsafe"),
    ("emergency stop", _world(estop=True), 7, "failsafe"),
    ("flight mode RTL", _world(mode=RTL), 8, "flight mode"),
    ("flight mode MANUAL", _world(mode=MANUAL), 8, "flight mode"),
    ("disarmed", _world(armed=False), 9, "not flying"),
    ("not flying", _world(likely_flying=False), 9, "not flying"),
    ("flying for less than LCG_FLY_S", _world(time_flying_ms=1000), 9, "not flying"),
    ("below LCG_ALT_MIN", lambda fc: fc.height(49.0), 10, "height"),
    ("banked 16 deg", _world(roll=rad(16.0)), 11, "bank"),
    ("banked -16 deg", _world(roll=rad(-16.0)), 11, "bank"),
    ("too slow", _speed(15.2), 12, "airspeed"),
    ("too fast", _speed(25.5), 12, "airspeed"),
    ("no airspeed reading", _world(eas_valid=False), 16, "sensor data"),
    ("no velocity", _world(vel_valid=False), 16, "sensor data"),
    ("AHRS unhealthy", _world(healthy=False), 16, "sensor data"),
    ("position sensor silent", _sensor(None, None), 14, "piston sensor"),
    ("roll piston off centre", _sensor(0.2, 0.0), 13, "pistons not centred"),
    ("pitch piston off centre", _sensor(0.0, -0.2), 13, "pistons not centred"),
]


@pytest.mark.parametrize("name,act,code,text", BLOCKS, ids=[b[0] for b in BLOCKS])
def test_entry_condition(fc, name, act, code, text):
    act(fc)
    fc.clear_messages()
    fc.switch(1)
    fc.run(0.5)
    assert fc.S.mode == ELEVON, name
    assert fc.S.block == code
    assert said(fc, "not entering LIQUID_ROLL: ") and said(fc, text)
    assert fc.W.writes > 0 and fc.pistons() == pytest.approx((0.0, 0.0), abs=0.21)


@pytest.mark.parametrize("act", [_world(roll=rad(14.0)), lambda fc: fc.height(51.0), _speed(15.7), _speed(24.7),
                                 _sensor(0.04, -0.04)],
                         ids=["bank 14", "height 51", "15.7 m/s", "24.7 m/s", "pistons within tolerance"])
def test_entry_allowed_just_inside_the_limits(fc, act):
    act(fc)
    fc.switch(1)
    fc.step(2)
    assert fc.S.mode == LIQUID_ROLL


def test_entry_follows_when_the_condition_clears(fc):
    fc.W.roll = rad(20.0)
    fc.switch(1)
    fc.run(1.0)
    assert fc.S.mode == ELEVON
    fc.W.roll = rad(5.0)
    fc.step(1)
    assert fc.S.mode == LIQUID_ROLL                 # an entry condition does not latch


def test_block_message_is_not_repeated_every_cycle(fc):
    fc.W.roll = rad(20.0)
    fc.switch(1)
    fc.run(4.0)
    assert sum("not entering" in m for m in fc.messages()) == 1
    fc.run(2.0)
    assert sum("not entering" in m for m in fc.messages()) == 2      # repeated after 5 s


def test_second_allowed_flight_mode(fc):
    fc.set(LCG_MODE2=RTL)
    fc.W.mode = RTL
    fc.switch(1)
    fc.step(2)
    assert fc.S.mode == LIQUID_ROLL


def test_liquid_full_needs_the_pitch_piston_centred(roll):
    roll.auto_feedback = False
    roll.feedback(roll.pistons()[0], 0.3)
    roll.switch(2)
    roll.run(0.25)                                  # shorter than the piston-mismatch guard time
    assert roll.S.mode == LIQUID_ROLL and roll.S.block == 13


def test_without_position_sensors_the_commands_count_as_positions(fc):
    fc.set(LCG_FB_TYPE=0)
    fc.auto_feedback = False
    fc.feedback(None, None)
    enter(fc, LIQUID_FULL)


def test_missing_firmware_integrator_parameters_block_entry():
    fc = FC(load=False)
    fc.W.params["PTCH_RATE_IMAX"] = None
    fc.load()
    fc.set(SPR_LAT=fc.W.lat * 1e-7, SPR_LNG=fc.W.lng * 1e-7)
    fc.fly()
    fc.run(2.0)
    fc.switch(1)
    fc.run(0.5)
    assert fc.S.mode == ELEVON and fc.S.block == 17
    fc.set(LCG_FW_IHOLD=0)                          # without the integrator hold the parameter is not needed
    fc.step(2)
    assert fc.S.mode == LIQUID_ROLL


@pytest.mark.parametrize("board", ["h743wing", "h7a3wing"])
def test_both_board_parameter_files_fly_the_script(board):
    fc = flying(board=board)
    enter(fc, LIQUID_FULL)
    assert fc.S.mix_err < 1.0
