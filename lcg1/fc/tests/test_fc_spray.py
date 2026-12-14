"""Spray logic of fc/lcg1.lua (work order 6.5; Gate-2 decision B and items 7, 8)."""
import math
import struct

import pytest
from conftest import enter, flying, rad, said
from harness import ELEVON, FC, LIQUID_FULL, LIQUID_ROLL

OFF, LOW, DEMO, DUMP = 0, 1, 2, 3
NOMINAL_CMD = 0.90                                   # pump command for SPR_FLOW = 5 mL/s on the calibration curve


def low_pass(**kw) -> FC:
    """ELEVON state, 12 m above the field, inside the zone, spray switch on."""
    fc = flying(**kw)
    fc.height(12.0)
    fc.spray_switch(1)
    fc.step(2)
    return fc


def demo(h: float = 60.0) -> FC:
    fc = flying()
    fc.height(h)
    enter(fc, LIQUID_ROLL)
    fc.spray_switch(1)
    fc.step(2)
    return fc


def test_spray_low_runs_the_pump_at_the_nominal_flow():
    fc = low_pass()
    assert fc.S.spray_mode == LOW
    assert fc.pump() == pytest.approx(NOMINAL_CMD, abs=0.002)
    assert said(fc, "spray on (SPRAY_LOW)")
    fc.step(6)
    assert fc.logs("LCG1")[-1]["Fl"] == pytest.approx(fc.param("SPR_FLOW"), abs=0.02)


def _world(**kw):
    def act(fc):
        for k, v in kw.items():
            setattr(fc.W, k, v)
    return act


STOPS = [
    ("spray switch off", lambda fc: fc.spray_switch(0)),
    ("not flying", _world(likely_flying=False)),
    ("disarmed", _world(armed=False)),
    ("below SPR_ALT_MIN", lambda fc: fc.height(7.0)),
    ("above SPR_LOW_MAX", lambda fc: fc.height(21.0)),
    ("between the two height windows", lambda fc: fc.height(40.0)),
    ("ELEVON state at demo height", lambda fc: fc.height(60.0)),
    ("outside the zone", lambda fc: fc.position(200.0, 0.0)),
    ("ground speed below SPR_SPD_MIN", lambda fc: fc.airspeed(7.0)),
    ("RC failsafe", _world(rc_valid=False)),
    ("battery failsafe", _world(batt_failsafe=True)),
    ("no position", _world(loc_valid=False)),
    ("no zone set", lambda fc: fc.set(SPR_LAT=0.0, SPR_LNG=0.0)),
]


@pytest.mark.parametrize("name,act", STOPS, ids=[s[0] for s in STOPS])
def test_each_condition_alone_stops_the_pump(name, act):
    fc = low_pass()
    assert fc.pump() > 0.5
    act(fc)
    fc.step(2)
    assert fc.pump() == 0.0 and fc.S.spray_mode == OFF, name
    assert fc.pwm("spray_pump") == 1000


def test_spray_demo_only_in_a_liquid_state_inside_its_window():
    fc = demo(60.0)
    assert fc.S.spray_mode == DEMO and fc.pump() == pytest.approx(NOMINAL_CMD, abs=0.002)
    assert said(fc, "spray on (SPRAY_DEMO)")
    fc.height(76.0)                                  # above SPR_ALT_MAX
    fc.step(2)
    assert fc.pump() == 0.0
    fc.height(60.0)
    fc.switch(0)                                     # back in ELEVON at 60 m: no mode covers it
    fc.step(2)
    assert fc.pump() == 0.0


def test_spray_demo_wind_limit():
    fc = demo(60.0)
    fc.W.wind[1] = -2.5                              # over SPR_DEMO_WIND
    fc.airspeed(17.5)
    fc.step(2)
    assert fc.pump() == 0.0
    fc.W.wind[1] = -1.5
    fc.airspeed(17.5)
    fc.step(2)
    assert fc.S.spray_mode == DEMO


def test_spray_low_has_no_wind_limit_but_checks_the_drift():
    fc = low_pass()
    fc.W.wind[2] = 6.0
    fc.airspeed(17.5)
    fc.step(2)
    assert fc.S.spray_mode == LOW
    assert fc.S.drift == pytest.approx(6.0 * 12.0 / fc.param("SPR_VSETTLE"), rel=1e-3)


# ---- spray zone: position, lead point, predicted landing point of the droplets (Gate-2 item 8) -------------
def test_zone_edge_uses_radius_minus_margin():
    fc = low_pass()
    edge = fc.param("SPR_RADIUS") - fc.param("SPR_MARGIN")
    assert edge == pytest.approx(140.0)
    fc.airspeed(17.5, heading_deg=180.0)             # flying towards the centre: the lead point is further in
    fc.position(edge - 2.0, 0.0)
    fc.step(2)
    assert fc.pump() > 0.5
    fc.position(edge + 2.0, 0.0)
    fc.step(2)
    assert fc.pump() == 0.0


def test_pump_stops_before_the_aircraft_leaves_the_zone():
    fc = low_pass()
    fc.position(130.0, 0.0)
    fc.airspeed(17.5, heading_deg=0.0)               # outbound: in SPR_LEAD_S the aircraft is at 147.5 m
    fc.step(2)
    assert fc.pump() == 0.0 and not fc.S.in_zone
    fc.airspeed(17.5, heading_deg=180.0)
    fc.step(2)
    assert fc.pump() > 0.5


def test_predicted_drift_counts_against_the_zone():
    fc = demo(60.0)
    fc.position(100.0, 0.0)
    fc.W.wind[1] = 1.9                               # the air moves north: the droplets land 47 m further out
    fc.airspeed(17.5, heading_deg=180.0)
    fc.step(2)
    drift = 1.9 * 60.0 / fc.param("SPR_VSETTLE")
    assert fc.S.drift == pytest.approx(drift, rel=1e-3) and 100.0 + drift > 140.0
    assert fc.pump() == 0.0
    assert fc.logs("LCG2")[-1]["Drf"] == pytest.approx(drift, rel=0.02)
    fc.W.wind[1] = -1.9                              # the same wind towards the centre
    fc.airspeed(17.5, heading_deg=180.0)
    fc.step(2)
    assert fc.S.spray_mode == DEMO


def test_zone_centre_precision_of_a_32_bit_parameter():
    """SPR_LAT / SPR_LNG are 32-bit floats: the centre moves by up to about half a metre (docs/open_items.md)."""
    worst = 0.0
    for deg, metres_per_deg in ((37.1234567, 111319.0), (127.7654321, 111319.0 * math.cos(math.radians(37.0)))):
        stored = struct.unpack("f", struct.pack("f", deg))[0]
        worst = max(worst, abs(stored - deg) * metres_per_deg)
    assert worst < 0.5
    assert worst < 0.1 * FC().param("SPR_MARGIN")


# ---- remaining volume, dry-run protection ---------------------------------------------------------------------
def test_remaining_volume_is_the_integral_of_the_commanded_flow():
    fc = low_pass()
    start = fc.S.spray_remaining
    fc.run(10.0)
    assert start - fc.S.spray_remaining == pytest.approx(50.0, abs=0.3)
    assert fc.logs("LCG1")[-1]["Rem"] == pytest.approx(fc.S.spray_remaining, abs=0.3)


def test_pump_stops_at_the_estimated_empty_point():
    fc = low_pass()
    tank = fc.param("SPR_TANK_ML")
    fc.run(tank / 5.0 - 1.0)
    assert fc.pump() > 0.5
    fc.run(2.0)
    assert fc.pump() == 0.0 and fc.S.spray_remaining == 0.0
    assert said(fc, "spray tank empty")
    fc.spray_switch(0)
    fc.step(2)
    fc.spray_switch(1)
    fc.run(1.0)
    assert fc.pump() == 0.0                          # stays off: dry-run protection


def test_arming_starts_a_new_flight_with_a_full_tank():
    fc = low_pass()
    fc.run(5.0)
    assert fc.S.spray_remaining < 100.0
    fc.W.armed = False
    fc.step(2)
    fc.W.armed = True
    fc.step(2)
    assert fc.S.spray_remaining == pytest.approx(fc.param("SPR_TANK_ML"), abs=0.3)


def test_flow_proportional_to_ground_speed_when_selected():
    fc = low_pass()
    fc.set(SPR_PROP=1)
    fc.airspeed(14.0)
    fc.step(2)
    flow = 5.0 * 14.0 / 17.5                         # 4.0 mL/s: between the (0.7, 3.8) and (0.9, 5.0) points of the curve
    assert fc.pump() == pytest.approx(0.7 + 0.2 * (flow - 3.8) / 1.2, abs=0.002)
    fc.step(6)
    assert fc.logs("LCG1")[-1]["Fl"] == pytest.approx(flow, abs=0.03)


# ---- dump before landing (Gate-2 item 7) ----------------------------------------------------------------------
def test_dump_runs_at_full_rate_past_the_estimated_empty_point():
    fc = flying()
    fc.height(30.0)
    fc.spray_switch(2)
    fc.step(2)
    assert fc.S.spray_mode == DUMP and fc.pump() == 1.0
    assert said(fc, "dump on")
    tank, extra = fc.param("SPR_TANK_ML"), fc.param("SPR_DUMP_XTRA")
    full_rate = 5.5
    fc.run(tank / full_rate + 0.5)
    assert fc.S.spray_remaining == 0.0 and fc.pump() == 1.0      # the estimate may be short: keep going
    fc.run(extra * tank / full_rate + 0.5)
    assert fc.pump() == 0.0 and fc.S.spray_mode == OFF
    assert extra == pytest.approx(0.15)


@pytest.mark.parametrize("name,act", [("outside the zone", lambda fc: fc.position(200.0, 0.0)),
                                      ("below SPR_ALT_MIN", lambda fc: fc.height(6.0)),
                                      ("RC failsafe", _world(rc_valid=False)),
                                      ("switch back", lambda fc: fc.spray_switch(0))])
def test_dump_stops(name, act):
    fc = flying()
    fc.height(30.0)
    fc.spray_switch(2)
    fc.step(2)
    assert fc.pump() == 1.0
    act(fc)
    fc.step(2)
    assert fc.pump() == 0.0, name


def test_dump_is_an_elevon_state_function(roll):
    roll.height(60.0)
    roll.spray_switch(2)
    roll.step(2)
    assert roll.pump() == 0.0 and roll.S.spray_mode == OFF


def test_spray_messages():
    fc = low_pass()
    fc.run(2.0)
    fc.spray_switch(0)
    fc.step(2)
    assert said(fc, "spray off, about 1")            # about 105 mL left
