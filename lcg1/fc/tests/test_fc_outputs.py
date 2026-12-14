"""Outputs of fc/lcg1.lua (work order 6.4, D-04, D-08) and the sign of every control law."""
import math

import pytest
from conftest import enter, flying, rad
from harness import ELEVON, FC, LIQUID_FULL, LIQUID_ROLL


def crank_pwm(x: float, travel_deg: float = 60.0) -> int:
    t = math.radians(travel_deg)
    return round(1500 + 500 * math.asin(x * math.sin(t)) / t)


# ---- pistons: PWM, slew limit, software end stops ------------------------------------------------------------
@pytest.mark.parametrize("x", [-1.0, -0.5, 0.0, 0.25, 0.5, 1.0])
def test_roll_piston_pwm_follows_the_crank_geometry(fc, x):
    fc.set(LCG_TEST_XR=x)                            # ground / calibration position in the ELEVON state
    assert fc.pwm("roll_piston") == crank_pwm(x)
    assert fc.pistons()[0] == pytest.approx(x, abs=2e-3)


def test_test_positions_respect_the_end_stops(fc):
    fc.set(LCG_TEST_XR=3.0, LCG_TEST_XP=-3.0)
    fc.run(2.0)
    assert fc.pistons() == pytest.approx((1.0, -fc.param("LCGP_STOP")), abs=2e-3)
    assert fc.param("LCGP_STOP") == pytest.approx(0.35)


def test_pitch_piston_slew_limit(fc):
    fc.W.params["LCG_TEST_XP"] = 0.35
    xs = []
    for _ in range(80):
        fc.step(1)
        xs.append(fc.S.xp_cmd)
    steps = [b - a for a, b in zip(xs, xs[1:])]
    per_cycle = 2.0 / fc.param("LCGP_SLEW") * 0.02   # full travel (-1..+1) in LCGP_SLEW seconds
    assert max(steps) == pytest.approx(per_cycle, rel=1e-3)
    assert xs[-1] == pytest.approx(0.35)


def test_roll_piston_slew_limit_when_set(fc):
    fc.set(LCGR_SLEW=1.0)
    fc.W.params["LCG_TEST_XR"] = 1.0
    xs = []
    for _ in range(100):
        fc.step(1)
        xs.append(fc.S.xr_cmd)
    assert max(b - a for a, b in zip(xs, xs[1:])) == pytest.approx(0.04, rel=1e-3)


def test_pitch_piston_never_passes_the_end_stop_setting(full):
    fc = full
    fc.set(LCG_G_PSAT_T=0)
    seen = []
    for v in (15.0, 21.0, 15.0):
        fc.airspeed(v)
        for _ in range(150):
            fc.step(1)
            seen.append(fc.pistons()[1])
    stop = fc.param("LCGP_STOP")
    assert max(seen) == pytest.approx(stop, abs=2e-3) and min(seen) == pytest.approx(-stop, abs=2e-3)
    assert fc.S.mode == LIQUID_FULL
    lo, hi = crank_pwm(-stop), crank_pwm(stop)
    assert lo <= fc.pwm("pitch_piston") <= hi


def test_software_stop_is_the_smaller_of_limit_and_stop(full):
    full.set(LCG_G_PSAT_T=0, LCGP_STOP=1.0, LCGP_XLIM=0.6)
    full.airspeed(15.0)
    full.run(3.0)
    assert full.pistons()[1] == pytest.approx(0.6, abs=2e-3)


def test_roll_piston_limit(roll):
    roll.set(LCG_G_RSAT_T=0, LCGR_XLIM=0.7)
    roll.roll_stick(25.0)
    roll.run(1.0)
    assert roll.pistons()[0] == pytest.approx(0.7, abs=2e-3)


def test_reversed_piston_servo(fc):
    fc.set(SERVO7_REVERSED=1, LCG_TEST_XR=0.5)
    assert fc.pwm("roll_piston") == 3000 - crank_pwm(0.5)


# ---- elevons and throttle -------------------------------------------------------------------------------------
def test_liquid_roll_leaves_pitch_to_the_firmware(roll):
    fc = roll
    trim = fc.predicted_trim(17.5)
    fc.demand(de=trim + rad(2.0), da=rad(5.0), throttle=0.6)
    fc.step(2)
    left, right = fc.elevons()
    assert (left + right) / 2 == pytest.approx(trim + rad(2.0), abs=rad(0.06))    # elevator passes through
    assert left - right == pytest.approx(0.0, abs=rad(0.06))                      # aileron held at the captured value
    assert fc.throttle() == pytest.approx(0.6, abs=0.01)                         # throttle not touched


def test_lateral_trim_is_captured():
    fc = FC()
    fc.fly()
    fc.demand(da=rad(1.0))                           # FBWA holds one degree of aileron to fly straight
    fc.run(16.0)
    enter(fc, LIQUID_FULL)
    fc.demand(da=rad(-6.0))
    fc.step(3)
    left, right = fc.elevons()
    assert left - right == pytest.approx(rad(2.0), abs=rad(0.1))


def test_liquid_full_freezes_the_elevons_at_the_captured_trim(full):
    fc = full
    trim = fc.predicted_trim(17.5)
    for de, da in ((3.0, 4.0), (-5.0, -8.0)):
        fc.demand(de=trim + rad(de), da=rad(da))
        fc.step(3)
        assert fc.elevons() == pytest.approx((trim, trim), abs=rad(0.06))


def test_sas_is_off_by_default_and_limited_when_on(roll):
    fc = roll
    fc.W.gyro[1] = rad(10.0)
    fc.step(2)
    left, right = fc.elevons()
    assert left - right == pytest.approx(0.0, abs=rad(0.06))
    fc.set(LCG_SAS=1, LCG_G_RSAT_T=0)
    left, right = fc.elevons()
    assert (left - right) / 2 == pytest.approx(-0.1 * rad(10.0), abs=rad(0.06))    # opposes the roll rate
    fc.W.gyro[1] = rad(-80.0)
    fc.step(2)
    left, right = fc.elevons()
    assert (left - right) / 2 == pytest.approx(rad(fc.param("LCG_SAS_LIM")), abs=rad(0.06))
    assert fc.param("LCG_SAS_LIM") <= 3.0


def test_throttle_in_liquid_full_is_bounded_and_slew_limited(full):
    fc = full
    assert fc.throttle() == pytest.approx(0.45, abs=0.01)                        # starts at the captured value
    fc.set(LCGT_KH=0.2)
    seen = [fc.throttle()]
    fc.height(70.0)                                  # 10 m below the height held
    for _ in range(100):
        fc.step(1)
        seen.append(fc.throttle())
    assert seen[-1] == pytest.approx(fc.param("LCGT_MAX"), abs=0.002)
    assert max(b - a for a, b in zip(seen, seen[1:])) <= fc.param("LCGT_SLEW") * 0.02 + 0.002
    fc.height(95.0)
    fc.run(3.0)
    assert fc.throttle() == pytest.approx(fc.param("LCGT_MIN"), abs=0.002)


def test_outputs_stay_inside_servo_limits(full):
    fc = full
    fc.set(LCG_G_PSAT_T=0, LCG_G_RSAT_T=0)
    fc.roll_stick(-25.0)
    fc.airspeed(15.0)
    fc.height(70.0)
    fc.W.gyro[1], fc.W.gyro[2] = rad(40.0), rad(-30.0)
    for _ in range(100):
        fc.step(1)
        for key in ("elevon_left", "elevon_right", "throttle", "roll_piston", "pitch_piston", "spray_pump"):
            assert 1000 <= fc.pwm(key) <= 2000, key


# ---- signs of the liquid laws --------------------------------------------------------------------------------
def test_roll_law_signs(roll):
    fc = roll
    fc.set(LCG_G_RSAT_T=0)
    fc.roll_stick(10.0)
    fc.step(2)
    assert fc.pistons()[0] > 0.3                     # bank right wanted: liquid to the right wing
    fc.roll_stick(-10.0)
    fc.step(2)
    assert fc.pistons()[0] < -0.3
    fc.roll_stick(0.0)
    fc.S.xr_i = 0.0
    fc.W.gyro[1] = rad(8.0)                          # rolling right with no bank error: liquid to the left
    fc.step(1)
    assert fc.pistons()[0] < -0.3


def test_bank_target_is_limited(roll):
    roll.rc(int(roll.param("RCMAP_ROLL")), norm=1.0)
    roll.step(1)
    assert math.degrees(roll.S.phi_cmd) == pytest.approx(roll.param("LCG_BANK_LIM"))
    assert roll.param("LCG_BANK_LIM") == 25.0


def test_pitch_law_signs(full):
    fc = full
    fc.airspeed(17.0)                                # slow: liquid forward, nose down
    fc.run(1.0)
    assert fc.pistons()[1] > 0.1
    fc.airspeed(18.0)
    fc.run(1.5)
    assert fc.pistons()[1] < -0.1
    fc.airspeed(17.5)
    fc.S.xp_i = 0.0
    fc.run(1.5)
    level = fc.pistons()[1]
    fc.W.roll = rad(25.0)                            # level turn: more lift needed, liquid aft
    fc.run(1.5)
    assert fc.pistons()[1] < level - 0.1
    fc.W.roll = 0.0
    fc.W.pitch += rad(2.0)                           # nose above the captured attitude: liquid forward
    fc.run(1.0)
    assert fc.pistons()[1] > level + 0.1


def test_throttle_law_signs(full):
    fc = full
    base = fc.throttle()
    fc.height(77.0)
    fc.run(1.0)
    assert fc.throttle() > base + 0.02               # below the height held: more throttle
    fc.height(80.0, climb=1.0)
    fc.run(1.5)
    assert fc.throttle() < base - 0.02               # climbing through it: less
    assert fc.S.h_cap == pytest.approx(80.0)


# ---- what the outputs do when the script stops (work order 6.4; fc.actuator_function) -----------------------
def test_script_function_outputs_keep_the_last_value_when_the_script_stops(roll):
    fc = roll
    fc.set(LCG_G_RSAT_T=0)
    fc.roll_stick(25.0)
    fc.run(0.5)
    assert fc.pistons()[0] == pytest.approx(1.0, abs=2e-3)
    fc.W.script_dead = True
    fc.step(150)
    assert fc.pistons()[0] == pytest.approx(1.0, abs=2e-3)      # the case S11 "script crash" flies


def test_watchdog_functions_centre_the_pistons_and_stop_the_pump():
    fc = flying(firmware={"SERVO7_FUNCTION": 135, "SERVO8_FUNCTION": 135, "SERVO9_FUNCTION": 134})
    fc.set(LCG_G_RSAT_T=0)
    fc.height(60.0)
    fc.spray_switch(1)
    enter(fc, LIQUID_ROLL)
    fc.roll_stick(25.0)
    fc.run(0.5)
    assert fc.pistons()[0] == pytest.approx(1.0, abs=2e-3) and fc.pump() > 0.5      # normal operation is unchanged
    fc.W.script_dead = True
    fc.step(80)                                      # 1.6 s: time limit of the last write (0.5 s) + the 1 Hz rewrite
    assert fc.pistons() == pytest.approx((0.0, 0.0), abs=1e-3)
    assert fc.pump() == 0.0
