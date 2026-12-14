"""LIQUID_FULL entry checks (Gate-1 decision 6, Gate-2 item 11) and the hold of the firmware's roll / pitch
integrators while the script overrides the elevons (fc/API_NOTES.md section 16)."""
import math

import pytest
from conftest import enter, flying, rad, said
from harness import ELEVON, FC, LIQUID_FULL, LIQUID_ROLL

IMAX = 0.666


def ask_full(fc: FC, seconds: float = 1.5) -> FC:
    fc.switch(2)
    fc.run(seconds)
    return fc


# ---- trim check ---------------------------------------------------------------------------------------
def test_trim_as_predicted_is_accepted(fc):
    assert abs(math.degrees(fc.S.trim_error)) < 0.01
    assert ask_full(fc).S.mode == LIQUID_FULL


@pytest.mark.parametrize("off_deg,enters", [(0.30, True), (-0.30, True), (0.45, False), (-0.45, False)])
def test_trim_check_tolerance(off_deg, enters):
    fc = FC()
    fc.fly()
    fc.demand(de=fc.predicted_trim(17.5) + rad(off_deg))
    fc.run(20.0)
    assert math.degrees(fc.S.trim_error) == pytest.approx(off_deg, abs=0.02)
    assert fc.param("LCG_TRIM_TOL") == pytest.approx(0.35)
    ask_full(fc)
    assert (fc.S.mode == LIQUID_FULL) == enters
    if not enters:
        assert fc.S.mode == LIQUID_ROLL and fc.S.block == 15 and fc.S.refused
        assert sum("LIQUID_FULL refused: elevon trim" in m for m in fc.messages()) == 1
        fc.run(8.0)
        assert sum("LIQUID_FULL refused" in m for m in fc.messages()) == 1          # said once per switch movement


def test_trim_check_can_be_switched_off():
    fc = FC()
    fc.fly()
    fc.demand(de=fc.predicted_trim(17.5) + rad(0.6))
    fc.run(20.0)
    fc.set(LCG_TRIM_EN=0)
    assert ask_full(fc).S.mode == LIQUID_FULL


def test_trim_prediction_follows_speed_and_tank_volume():
    fc = FC()
    fc.fly(v=16.6)                                   # slower: more lift coefficient, more up elevon
    assert fc.predicted_trim(16.6) < fc.predicted_trim(17.5) - rad(0.4)
    fc.run(20.0)
    assert ask_full(fc).S.mode == LIQUID_FULL
    fc = FC()
    fc.fly(v=16.6)
    fc.demand(de=fc.predicted_trim(17.5))            # the elevons sit where the 17.5 m/s trim would be
    fc.run(20.0)
    assert ask_full(fc).S.mode == LIQUID_ROLL and fc.S.block == 15
    fc = flying()
    fc.S.spray_remaining = 0.0                       # tank empty: lighter aircraft, less up elevon
    fc.demand(de=fc.predicted_trim(17.5, spray_ml=0.0))
    fc.run(20.0)
    assert abs(math.degrees(fc.S.trim_error)) < 0.02


def test_a_gust_does_not_open_the_gate():
    fc = FC()
    fc.fly()
    off = fc.predicted_trim(17.5) + rad(0.8)
    fc.demand(de=off)
    fc.run(20.0)
    fc.switch(1)
    fc.step(2)
    fc.demand(de=fc.predicted_trim(17.5))            # for half a second the elevons pass through the predicted trim
    fc.run(0.5)
    fc.demand(de=off)
    assert ask_full(fc).S.mode == LIQUID_ROLL


def test_refusal_clears_when_the_trim_is_right(fc):
    fc.demand(de=fc.predicted_trim(17.5) + rad(0.8))
    fc.run(20.0)
    assert ask_full(fc).S.mode == LIQUID_ROLL
    fc.demand(de=fc.predicted_trim(17.5))
    fc.run(12.0)
    assert fc.S.mode == LIQUID_FULL                  # the switch was left in LIQUID_FULL: entered once the average agrees


# ---- reflex and the firmware-trim check ----------------------------------------------------------------
def test_reflex_parameter_is_the_surface_angle_at_servo_trim(fc):
    assert fc.param("LCG_ELV_REFLEX") == pytest.approx(fc.param("LCG_TRIM_DE0"))
    assert fc.W.scaled[19] == pytest.approx(0.0, abs=1.0)                  # the firmware asks for nothing: trim is in the servo trims
    assert fc.pwm("elevon_left") == 1500 and fc.pwm("elevon_right") == 1500
    assert fc.elevons()[0] == pytest.approx(rad(fc.param("LCG_TRIM_DE0")), abs=1e-4)


def test_trim_carried_by_the_firmware_integrator_is_refused():
    fc = FC()
    fc.set(LCG_ELV_REFLEX=0.0)                       # surfaces flush at SERVOn_TRIM: FBWA's integrator holds the whole trim
    fc.fly()
    fc.run(30.0)
    assert math.degrees(fc.S.lp_de_slow) == pytest.approx(fc.param("LCG_TRIM_DE0"), abs=0.02)
    assert abs(math.degrees(fc.S.trim_error)) < 0.02                       # the trim itself is as predicted
    ask_full(fc)
    assert fc.S.mode == LIQUID_ROLL and fc.S.block == 18
    assert said(fc, "FBWA elevator trim") and said(fc, "not in servo trims")
    assert fc.param("PTCH_RATE_IMAX") == pytest.approx(IMAX)
    fc.set(LCG_FW_IHOLD=0)                           # without the hold the check does not apply
    fc.run(1.5)
    assert fc.S.mode == LIQUID_FULL


@pytest.mark.parametrize("off_deg,enters", [(0.9, True), (1.1, False)])
def test_firmware_trim_tolerance(off_deg, enters):
    fc = FC()
    fc.set(LCG_TRIM_EN=0)
    fc.fly()
    fc.demand(de=fc.predicted_trim(17.5) - rad(off_deg))
    fc.run(20.0)
    assert (ask_full(fc).S.mode == LIQUID_FULL) == enters


# ---- integrator hold --------------------------------------------------------------------------------------
def imax(fc):
    return fc.param("RLL_RATE_IMAX"), fc.param("PTCH_RATE_IMAX")


def test_integrator_limits_follow_the_state(fc):
    assert imax(fc) == pytest.approx((IMAX, IMAX))
    fc.switch(1)
    fc.step(1)
    assert imax(fc) == pytest.approx((0.0, IMAX))    # roll held by the script, pitch still flown by FBWA
    fc.switch(2)
    fc.run(1.5)
    assert fc.S.mode == LIQUID_FULL and imax(fc) == (0.0, 0.0)
    fc.switch(1)
    fc.step(1)
    assert imax(fc) == pytest.approx((0.0, IMAX))
    fc.switch(0)
    fc.step(1)
    assert imax(fc) == pytest.approx((IMAX, IMAX))


def test_integrator_limits_are_restored_on_a_guard(full):
    full.W.roll = rad(46.0)
    full.step(1)
    assert full.S.mode == ELEVON and imax(full) == pytest.approx((IMAX, IMAX))


def test_integrator_limits_are_restored_on_a_script_error(full):
    full.W.rel_d_valid = False
    full.step(1)
    assert full.S.reason == 9 and imax(full) == pytest.approx((IMAX, IMAX))


def test_a_tuned_integrator_limit_is_put_back_as_found(fc):
    fc.set(PTCH_RATE_IMAX=0.4, RLL_RATE_IMAX=0.5)
    enter(fc, LIQUID_FULL)
    assert imax(fc) == (0.0, 0.0)
    fc.switch(0)
    fc.step(1)
    assert imax(fc) == pytest.approx((0.5, 0.4))


def test_integrator_limit_found_at_zero_is_repaired_at_start():
    fc = FC(firmware={"PTCH_RATE_IMAX": 0.0})        # an earlier run of the script died in LIQUID_FULL
    assert fc.param("PTCH_RATE_IMAX") == pytest.approx(IMAX)
    assert said(fc, "PTCH_RATE_IMAX was 0")


def test_hold_switched_off_leaves_the_firmware_alone(fc):
    fc.set(LCG_FW_IHOLD=0)
    enter(fc, LIQUID_FULL)
    assert imax(fc) == pytest.approx((IMAX, IMAX))


def test_dead_script_leaves_the_limit_at_zero_until_the_next_start(full):
    """Known consequence (docs/open_items.md): a script removed by the firmware cannot restore the parameter;
    FBWA then flies without its integrators until the script starts again."""
    full.W.script_dead = True
    full.step(50)
    assert imax(full) == (0.0, 0.0)
    again = FC(firmware={"PTCH_RATE_IMAX": 0.0, "RLL_RATE_IMAX": 0.0})
    assert imax(again) == pytest.approx((IMAX, IMAX))
