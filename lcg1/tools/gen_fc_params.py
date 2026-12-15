"""Generate the flight-controller files from ``config/lcg1.yaml`` (work order 6.2, Gate-2 item 13).

    python tools/gen_fc_params.py            write the files
    python tools/gen_fc_params.py --check    exit 1 if a file on disk differs from what would be written

Written files
    fc/lcg1.lua               only the block between the BEGIN / END GENERATED markers
                              (defaults of the script parameters, pump curve, constants)
    fc/lcg1_<suffix>.param    firmware parameter file, one per board profile named in ``fc.boards``
    fc/lcg1_params.md         every parameter with unit, meaning and source; the required-spec
                              table checked against each board profile; how to load the files

Nothing here is typed in twice: script defaults come from the ``control``, ``flight``, ``spray``
and ``fc`` blocks of the YAML and from ``sim.control.controller_params`` (the same derived numbers
the simulation flies); board facts come from ``fc/boards/<profile>.yaml``.  Every firmware
parameter name used below is listed with its source line in ``fc/API_NOTES.md`` (a test checks
this), because names changed between ArduPlane versions.
"""
from __future__ import annotations

import argparse
import math
import pathlib
import sys
from dataclasses import dataclass

import yaml

ROOT = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))

from sim.config import load_config  # noqa: E402

FC_DIR = ROOT / "fc"
LUA_FILE = FC_DIR / "lcg1.lua"
PARAMS_MD = FC_DIR / "lcg1_params.md"
BOARD_DIR = FC_DIR / "boards"
BEGIN = "-- BEGIN GENERATED (tools/gen_fc_params.py from config/lcg1.yaml) -- do not edit by hand"
END = "-- END GENERATED"

# firmware limits (fc/API_NOTES.md A6)
MAX_PARAMS_PER_TABLE = 63
MAX_PARAM_NAME = 16
MAX_TABLES = 10

# SERVOn_FUNCTION numbers (fc/API_NOTES.md section 8)
FN_ELEVON_LEFT, FN_ELEVON_RIGHT, FN_THROTTLE = 77, 78, 70
FN_SCRIPT = {"roll_piston": 94, "pitch_piston": 95, "spray_pump": 96}       # Script1..Script3
FN_WATCHDOG = {"roll_piston": 135, "pitch_piston": 135, "spray_pump": 134}  # Trim, Trim, Min
# RCn_OPTION numbers (fc/API_NOTES.md section 9)
RC_SCRIPTING1, RC_SCRIPTING2, RC_ARM_DISARM = 300, 301, 153
FEEDBACK_TYPES = {"none": 0, "i2c_adc": 1, "analog": 2}


@dataclass
class Par:
    """One script parameter."""
    name: str          # without the table prefix
    value: float
    unit: str
    text: str
    source: str        # YAML key, or what it is computed from


def num(v) -> str:
    """Number as written into Lua / .param files: 6 significant digits (the firmware stores 32-bit floats)."""
    if isinstance(v, bool):
        return "1" if v else "0"
    f = float(v)
    if f == int(f) and abs(f) < 1e9:
        return str(int(f))
    return repr(float(f"{f:.6g}"))


def load_board(profile: str) -> dict:
    with open(BOARD_DIR / f"{profile}.yaml", encoding="utf-8") as fh:
        return yaml.safe_load(fh)


def external_bus(board: dict) -> int:
    """HAL index of the I2C bus the external devices go on: a bus without on-board devices if there is one."""
    buses = board["i2c"]["buses"]
    for bus in buses:
        if not bus.get("onboard_devices"):
            return int(bus["hal_index"])
    return int(buses[0]["hal_index"])


# ----------------------------------------------------------------------------------------------
# script parameters
# ----------------------------------------------------------------------------------------------
def script_tables(cfg: dict, par: dict | None = None) -> list[dict]:
    """The five script parameter tables with their default values."""
    if par is None:
        from sim.control import controller_params
        par = controller_params(cfg)
    c, fl, fc = cfg["control"], cfg["flight"], cfg["fc"]
    g, en, tc, sas = c["guard"], c["entry"], c["trim_check"], c["sas"]
    el = cfg["wing"]["elevon"]
    ps, sc, out = fc["position_sensor"], fc["script"], fc["outputs"]
    fh = fc["firmware_hold"]
    lg = cfg["spray"]["logic"]
    md, dr = lg["modes"], lg["drift"]
    rl, pl = cfg["roll_loop"]["servo"], cfg["pitch_loop"]["servo"]
    r, p, t = c["roll"], c["pitch"], c["throttle"]
    deg = math.degrees
    fitted = bool(g.get("piston_feedback_fitted", True))
    fb_type = FEEDBACK_TYPES[ps["type"]] if fitted else 0
    # the script has one lower and one upper spray height plus the two inner edges of the modes
    assert md["dump"]["agl_min_m"] == md["low"]["agl_min_m"] == lg["agl_min_m"], "spray height windows: lower edges differ"
    assert md["dump"]["agl_max_m"] == md["demo"]["agl_max_m"] == lg["agl_max_m"], "spray height windows: upper edges differ"

    lcg = [
        Par("ENABLE", 1, "", "0: the script never enters a liquid state (pistons centred, spray logic still works)", "fixed"),
        Par("RC_STATE", fc["rc_map"]["state"], "RC channel", "3-position switch ELEVON / LIQUID_ROLL / LIQUID_FULL", "fc.rc_map.state"),
        Par("MODE1", fc["liquid_modes"][0], "mode number", "flight mode in which the liquid states may be entered (5 = FBWA)", "fc.liquid_modes"),
        Par("MODE2", fc["liquid_modes"][1], "mode number", "second allowed flight mode, -1 = none", "fc.liquid_modes"),
        Par("ALT_MIN", fl["agl_liquid_min_m"], "m", "lowest height above home for the liquid states (entry condition and guard)", "flight.agl_liquid_min_m (D-12)"),
        Par("FLY_S", sc["time_flying_min_s"], "s", "the firmware's flying flag must have been set this long before a liquid state is entered", "fc.script.time_flying_min_s"),
        Par("V_REF", fl["v_ref"], "m/s", "airspeed held by the pitch loop in LIQUID_FULL", "flight.v_ref"),
        Par("V_GUARD", par["v_guard"], "m/s", "guard: filtered airspeed below this value", "CALC limits.guard_speed_ratio x stall speed, full tank"),
        Par("V_MAX", fl["v_max"], "m/s", "guard: filtered airspeed above this value", "flight.v_max"),
        Par("V_TAU", fl["airspeed_filter_tau_s"], "s", "low-pass of the airspeed used by the guards and the pitch loop", "flight.airspeed_filter_tau_s"),
        Par("BANK_LIM", fl["bank_cmd_deg"], "deg", "largest bank target in the liquid states (roll stick x ROLL_LIMIT_DEG, clipped to this)", "flight.bank_cmd_deg"),
        Par("G_BANK", g["bank_max_deg"], "deg", "guard: |bank| above this value", "control.guard.bank_max_deg"),
        Par("G_PIT_MIN", g["pitch_min_deg"], "deg", "guard: pitch below this value", "control.guard.pitch_min_deg"),
        Par("G_PIT_MAX", g["pitch_max_deg"], "deg", "guard: pitch above this value", "control.guard.pitch_max_deg"),
        Par("E_BANK", en["bank_max_deg"], "deg", "entry: |bank| must be below this value", "control.entry.bank_max_deg"),
        Par("E_VMARG", en["airspeed_margin_mps"], "m/s", "entry: airspeed must be this far inside the guard speeds", "control.entry.airspeed_margin_mps"),
        Par("E_PTOL", en["piston_centred_tol"], "-", "entry: pistons count as centred within this share of the travel", "control.entry.piston_centred_tol"),
        Par("OVR_MS", 1000.0 * c["override_timeout_s"], "ms", "time limit of every elevon / throttle override write (D-08)", "control.override_timeout_s"),
        Par("ACT_MS", fc["actuator_timeout_ms"], "ms", "time limit of every piston / pump write", "fc.actuator_timeout_ms"),
        Par("CAP_TAU", c["capture_filter_tau_s"], "s", "low-pass of the elevon trim, throttle and pitch attitude captured on entry", "control.capture_filter_tau_s"),
        Par("SAS", sas.get("enabled", False), "", "1: small-authority elevon roll-rate damper in the liquid states", "control.sas.enabled"),
        Par("SAS_K", sas["roll_rate_gain"], "rad/(rad/s)", "gain of the damper", "control.sas.roll_rate_gain"),
        Par("SAS_LIM", sas["limit_deg"], "deg", "authority limit of the damper", "control.sas.limit_deg"),
        Par("ELV_THROW", el["surface_limit_deg"], "deg", "surface angle at full servo travel (SERVOn_TRIM to SERVOn_MIN / _MAX)", "wing.elevon.surface_limit_deg"),
        Par("MIX_TOL", sc["mixer_check_tol_us"], "us", "entry: allowed difference between the script's and the firmware's elevon PWM", "fc.script.mixer_check_tol_us"),
        Par("ELV_REFLEX", deg(par["de_ff"]) if fc["elevon_reflex"] == "cruise_trim" else float(fc["elevon_reflex"]), "deg",
            "surface angle at SERVOn_TRIM (trailing edge down positive): the reflex built into the linkage; measured on the bench", "fc.elevon_reflex"),
        Par("FW_IHOLD", fh.get("enabled", True), "", "1: the script holds the firmware's roll / pitch integrators at zero while it overrides the elevons", "fc.firmware_hold.enabled"),
        Par("FW_PIMAX", fh["pitch_imax"], "rad", "PTCH_RATE_IMAX is set back to this if it is found at 0 when the script starts", "fc.firmware_hold.pitch_imax"),
        Par("FW_RIMAX", fh["roll_imax"], "rad", "RLL_RATE_IMAX is set back to this if it is found at 0 when the script starts", "fc.firmware_hold.roll_imax"),
        Par("FW_ITOL", fh["trim_tolerance_deg"], "deg", "entry to LIQUID_FULL: largest firmware elevator demand about SERVOn_TRIM (long average)", "fc.firmware_hold.trim_tolerance_deg"),
        Par("TRIM_EN", tc.get("enabled", True), "", "1: LIQUID_FULL is refused when captured and predicted elevon trim differ", "control.trim_check.enabled"),
        Par("TRIM_TOL", tc["tolerance_deg"], "deg", "tolerance of that comparison", "control.trim_check.tolerance_deg"),
        Par("TRIM_TAU", tc["filter_tau_s"], "s", "low-pass of both sides of the comparison", "control.trim_check.filter_tau_s"),
        Par("TRIM_DE0", deg(par["de_ff"]), "deg", "predicted elevon trim (trailing edge down positive) at LCG_CL_REF; replaced by the value measured in the calibration flight", "CALC trim at flight.v_ref"),
        Par("TRIM_KCL", deg(par["trim_k_cl"]), "deg", "change of the predicted trim per unit of lift coefficient", "CALC trim at 1.1 x CL"),
        Par("CL_REF", par["cl_ref"], "-", "lift coefficient the prediction is referred to", "CALC trim at flight.v_ref"),
        Par("M_DRY", par["mass_dry"], "kg", "mass with an empty spray tank (lift-coefficient estimate)", "CALC mass model"),
        Par("S_REF", par["wing_area"], "m2", "wing area", "CALC wing geometry"),
        Par("FB_TYPE", fb_type, "", "carriage position sensors: 0 none, 1 I2C ADC, 2 analog pins of the board", "fc.position_sensor.type"),
        Par("FB_BUS", 0, "", "I2C bus index as the firmware counts it (set per board in the .param file)", "board profile"),
        Par("FB_ADDR", ps["i2c_address"], "", "7-bit I2C address of the ADC", "fc.position_sensor.i2c_address"),
        Par("FB_R_SEL", ps["roll_select"], "", "type 1: command byte of the roll channel; type 2: analog pin number", "fc.position_sensor.roll_select"),
        Par("FB_P_SEL", ps["pitch_select"], "", "type 1: command byte of the pitch channel; type 2: analog pin number", "fc.position_sensor.pitch_select"),
        Par("FB_R_LO", ps["raw_at_minus1"], "raw", "roll sensor reading at x = -1 (bench calibration)", "fc.position_sensor.raw_at_minus1"),
        Par("FB_R_HI", ps["raw_at_plus1"], "raw", "roll sensor reading at x = +1 (bench calibration)", "fc.position_sensor.raw_at_plus1"),
        Par("FB_P_LO", ps["raw_at_minus1"], "raw", "pitch sensor reading at x = -1 (bench calibration)", "fc.position_sensor.raw_at_minus1"),
        Par("FB_P_HI", ps["raw_at_plus1"], "raw", "pitch sensor reading at x = +1 (bench calibration)", "fc.position_sensor.raw_at_plus1"),
        Par("G_PMIS", g["piston_mismatch"], "-", "guard: tolerance of the piston-follow check, share of the travel", "control.guard.piston_mismatch"),
        Par("G_PMIS_T", g["piston_mismatch_time_s"], "s", "guard: the position must be outside the expected band for this long", "control.guard.piston_mismatch_time_s"),
        Par("G_PFOL", g["piston_follow_fraction"], "-", "slowest credible piston speed, share of the nominal stroke speed", "control.guard.piston_follow_fraction"),
        Par("G_RSAT_T", g["roll_saturation_time_s"], "s", "guard dwell: roll piston at its end stop with the bank error below; 0 = off", "control.guard.roll_saturation_time_s (S18)"),
        Par("G_RSAT_E", g["roll_saturation_bank_err_deg"], "deg", "bank error of the roll saturation guard", "control.guard.roll_saturation_bank_err_deg"),
        Par("G_PSAT_T", g["pitch_saturation_time_s"], "s", "guard dwell: pitch piston at its end stop with the airspeed error below; 0 = off", "control.guard.pitch_saturation_time_s (S18)"),
        Par("G_PSAT_E", g["pitch_saturation_speed_err_mps"], "m/s", "airspeed error of the pitch saturation guard", "control.guard.pitch_saturation_speed_err_mps"),
        Par("TEST_XR", 0, "-", "ELEVON state only: roll piston position for ground tests (-1..+1)", "fixed"),
        Par("TEST_XP", 0, "-", "ELEVON state only: pitch piston position for ground tests and the neutral-point measurement", "fixed"),
        Par("LOG_DIV", sc["log_every_n_cycles"], "cycles", "LCG1 / LCG2 log lines every n-th cycle; 0 = no log", "fc.script.log_every_n_cycles"),
    ]
    roll = [
        Par("KPHI", r["k_phi"], "1/s", "bank error to roll-rate demand", "control.roll.k_phi"),
        Par("KP", r["k_p"], "-", "roll-rate damping", "control.roll.k_p"),
        Par("KI", r["k_i"], "1/s", "integral action on the piston demand", "control.roll.k_i"),
        Par("PLIM", r["p_lim_fraction"], "-", "roll-rate demand limit, share of LCGR_PFULL", "control.roll.p_lim_fraction"),
        Par("XLIM", r["x_limit"], "-", "software end stop of the roll piston", "control.roll.x_limit"),
        Par("ILIM", r["integrator_limit"], "-", "integrator limit", "control.roll.integrator_limit"),
        Par("PFULL", deg(par["p_full"]), "deg/s", "steady roll rate at full piston travel at LCG_V_REF", "CALC roll moment and roll damping"),
        Par("CHAN", out["roll_piston"], "SERVO number", "output of the roll piston servo; 0 = first output with function Script1", "fc.outputs.roll_piston"),
        Par("TRAVEL", rl["travel_deg"], "deg", "lever angle at SERVOn_MIN / _MAX (crank geometry of the carriage)", "roll_loop.servo.travel_deg"),
        Par("SLEW", rl.get("slew_time_s", 0.0), "s", "software slew limit: time for the full stroke, 0 = none", "roll_loop.servo.slew_time_s"),
        Par("STROKE", par["stroke_time_roll"], "s", "nominal time of the full stroke (piston-follow check)", "CALC hydraulics model"),
    ]
    pitch = [
        Par("KV", p["k_v"], "1/(m/s)", "airspeed error to pitch piston", "control.pitch.k_v"),
        Par("KI", p["k_i"], "1/(m/s)/s", "integral action", "control.pitch.k_i"),
        Par("KTH", p["k_theta"], "1/rad", "pitch-attitude damping", "control.pitch.k_theta"),
        Par("KQ", p["k_q"], "s/rad", "pitch-rate damping", "control.pitch.k_q"),
        Par("BFF", p["bank_ff"], "-", "turn feed-forward for load factor and pitch damping (1 = model value)", "control.pitch.bank_ff"),
        Par("GFF", p["gyro_ff"], "-", "turn feed-forward for the propeller gyroscopic moment (1 = model value)", "control.pitch.gyro_ff"),
        Par("XLIM", p["x_limit"], "-", "software limit of the pitch piston", "control.pitch.x_limit"),
        Par("STOP", par["xp_stop"], "-", "setting of the mechanical end stops (D-04); the script never commands beyond it", "pitch_loop.end_stop.fraction"),
        Par("ILIM", p["integrator_limit"], "-", "integrator limit", "control.pitch.integrator_limit"),
        Par("XLOAD", par["xp_per_load"], "-", "piston travel per unit of extra load factor", "CALC trim model"),
        Par("XQ", par["xp_per_q"], "s/rad", "piston travel per unit of turn pitch rate", "CALC pitch damping"),
        Par("XR", par["xp_per_r"], "s/rad", "piston travel per unit of turn yaw rate (propeller angular momentum)", "CALC propulsion.prop"),
        Par("CHAN", out["pitch_piston"], "SERVO number", "output of the pitch piston servo; 0 = first output with function Script2", "fc.outputs.pitch_piston"),
        Par("TRAVEL", pl["travel_deg"], "deg", "lever angle at SERVOn_MIN / _MAX", "pitch_loop.servo.travel_deg"),
        Par("SLEW", pl.get("slew_time_s", 0.0), "s", "software slew limit: time for the full stroke, 0 = none", "pitch_loop.servo.slew_time_s"),
        Par("STROKE", par["stroke_time_pitch"], "s", "nominal time of the full stroke (piston-follow check)", "CALC hydraulics model"),
    ]
    thr = [
        Par("KH", t["k_h"], "1/m", "height error to throttle", "control.throttle.k_h"),
        Par("KHD", t["k_hdot"], "1/(m/s)", "climb-rate damping", "control.throttle.k_hdot"),
        Par("KI", t["k_i"], "1/(m s)", "integral action", "control.throttle.k_i"),
        Par("BFF", t["bank_ff"], "-", "turn feed-forward (1 = model value)", "control.throttle.bank_ff"),
        Par("KV", t["k_v"], "1/(m/s)", "airspeed cross-feed", "control.throttle.k_v"),
        Par("KSP", t["k_spill"], "-", "throttle per unit of pitch-piston command beyond the end stop", "control.throttle.k_spill"),
        Par("MIN", t["min"], "0..1", "lowest throttle in LIQUID_FULL", "control.throttle.min"),
        Par("MAX", t["max"], "0..1", "highest throttle in LIQUID_FULL", "control.throttle.max"),
        Par("SLEW", t["slew_per_s"], "1/s", "throttle slew limit", "control.throttle.slew_per_s"),
        Par("LOAD", par["thr_per_load"], "-", "throttle per unit of extra load factor", "CALC drag polar and propulsion model"),
        Par("ILIM", t["integrator_limit"], "-", "integrator limit", "control.throttle.integrator_limit"),
    ]
    spr = [
        Par("ALT_MIN", lg["agl_min_m"], "m", "lowest height at which the pump may run (SPRAY_LOW and dump)", "spray.logic.agl_min_m"),
        Par("ALT_MAX", lg["agl_max_m"], "m", "highest height at which the pump may run (SPRAY_DEMO and dump)", "spray.logic.agl_max_m"),
        Par("LAT", 0, "deg", "latitude of the centre of the spray zone; with LAT = LNG = 0 the pump never runs", "set on the field"),
        Par("LNG", 0, "deg", "longitude of the centre of the spray zone", "set on the field"),
        Par("RADIUS", lg["zone_radius_m"], "m", "radius of the spray zone", "spray.logic.zone_radius_m"),
        Par("SPD_MIN", lg["groundspeed_min_mps"], "m/s", "lowest ground speed", "spray.logic.groundspeed_min_mps"),
        Par("LOW_MAX", md["low"]["agl_max_m"], "m", "upper edge of the SPRAY_LOW height window (ELEVON state)", "spray.logic.modes.low.agl_max_m"),
        Par("DEMO_MIN", md["demo"]["agl_min_m"], "m", "lower edge of the SPRAY_DEMO height window (liquid states)", "spray.logic.modes.demo.agl_min_m"),
        Par("DEMO_WIND", md["demo"]["wind_max_mps"], "m/s", "SPRAY_DEMO only below this estimated wind speed", "spray.logic.modes.demo.wind_max_mps"),
        Par("VSETTLE", dr["settling_speed_mps"], "m/s", "settling speed of the design droplet (drift prediction)", "spray.logic.drift.settling_speed_mps"),
        Par("MARGIN", dr["zone_margin_m"], "m", "position allowance taken off the zone radius", "spray.logic.drift.zone_margin_m"),
        Par("LEAD_S", dr["pump_lead_s"], "s", "the pump stops this long before the aircraft would leave the zone", "spray.logic.drift.pump_lead_s"),
        Par("TANK_ML", 1.0e6 * cfg["spray"]["tank_nominal_m3"], "mL", "volume filled in before the flight (remaining-volume estimate starts here at arming)", "spray.tank_nominal_m3"),
        Par("FLOW", 1.0e6 * cfg["spray"]["flow_nominal_m3_s"], "mL/s", "spray flow", "spray.flow_nominal_m3_s"),
        Par("DUMP_XTRA", md["dump"]["extra_run_fraction"], "-", "dump runs past the estimated empty point by this share of the tank", "spray.logic.modes.dump.extra_run_fraction"),
        Par("PROP", lg.get("speed_proportional", False), "", "1: flow proportional to ground speed / LCG_V_REF", "spray.logic.speed_proportional"),
        Par("CHAN", out["spray_pump"], "SERVO number", "output of the pump driver; 0 = first output with function Script3", "fc.outputs.spray_pump"),
        Par("RC", fc["rc_map"]["spray"], "RC channel", "3-position switch OFF / SPRAY / DUMP", "fc.rc_map.spray"),
    ]
    keys = sc["param_table_keys"]
    tables = [{"prefix": prefix, "key": int(keys[prefix]), "params": params}
              for prefix, params in (("LCG_", lcg), ("LCGR_", roll), ("LCGP_", pitch), ("LCGT_", thr), ("SPR_", spr))]
    check_tables(tables)
    return tables


def check_tables(tables: list[dict]) -> None:
    assert len(tables) <= MAX_TABLES
    assert len({t["key"] for t in tables}) == len(tables), "parameter table keys must differ"
    for t in tables:
        assert 0 <= t["key"] <= 200, t["key"]
        assert len(t["params"]) <= MAX_PARAMS_PER_TABLE, (t["prefix"], len(t["params"]))
        names = [p.name for p in t["params"]]
        assert len(set(names)) == len(names), f"duplicate name in {t['prefix']}"
        for n in names:
            assert len(t["prefix"] + n) <= MAX_PARAM_NAME, t["prefix"] + n


def script_defaults(tables: list[dict]) -> dict:
    return {t["prefix"] + p.name: float(p.value) for t in tables for p in t["params"]}


def lua_block(cfg: dict, tables: list[dict]) -> str:
    k = cfg["constants"]
    period_ms = 1000.0 / float(cfg["control"]["rate_hz"])
    assert period_ms == int(period_ms), "control.rate_hz must give a whole number of milliseconds"
    lines = [BEGIN,
             f"local UPDATE_MS = {int(period_ms)}                 -- control.rate_hz",
             f"local GRAV = {num(k['g'])}",
             f"local RHO_AIR = {num(k['rho_air'])}",
             f"local RHO_LIQUID = {num(k['rho_liquid'])}",
             "local PARAM_TABLES = {"]
    for t in tables:
        lines.append(f'    {{ key = {t["key"]}, prefix = "{t["prefix"]}", params = {{')
        for p in t["params"]:
            lines.append(f'        {{ "{p.name}", {num(p.value)} }},')
        lines.append("    } },")
    lines.append("}")
    curve = ", ".join(f"{{ {num(c)}, {num(1.0e6 * f)} }}" for c, f in cfg["spray"]["pump"]["curve"])
    lines.append(f"local PUMP_CURVE = {{ {curve} }}   -- {{ command 0..1, flow [mL/s] }}: spray.pump.curve")
    lines.append(END)
    return "\n".join(lines)


def lua_with_block(text: str, block: str) -> str:
    assert text.count(BEGIN) == 1 and text.count(END) == 1, "generated-block markers not found exactly once"
    i, j = text.index(BEGIN), text.index(END) + len(END)
    return text[:i] + block + text[j:]


# ----------------------------------------------------------------------------------------------
# firmware parameters
# ----------------------------------------------------------------------------------------------
def mixer_settings(cfg: dict) -> dict:
    """MIXING_GAIN / MIXING_OFFSET that give the elevon throws of the YAML.

    Firmware mixer (ArduPlane/servos.cpp, fc/API_NOTES.md): out = (elevator -+ aileron) x MIXING_GAIN, clipped to
    full servo travel; a positive MIXING_OFFSET multiplies the aileron input by (100 + offset) %, a negative one the
    elevator input by (100 - offset) %.  MIXING_GAIN is limited to 0.5 .. 1.2.
    """
    el = cfg["wing"]["elevon"]
    limit, roll, pitch = float(el["surface_limit_deg"]), float(el["roll_throw_deg"]), float(el["pitch_throw_deg"])
    gain = min(max(min(roll, pitch) / limit, 0.5), 1.2)
    small = gain * limit                                 # throw of the smaller input [deg]
    offset = round((max(roll, pitch) / small - 1.0) * 100.0)
    if pitch > roll:
        offset = -offset
    roll_fw = small * (1.0 + max(offset, 0) / 100.0)
    pitch_fw = small * (1.0 + max(-offset, 0) / 100.0)
    return {"gain": gain, "offset": int(offset), "roll_throw_deg": roll_fw, "pitch_throw_deg": pitch_fw,
            "corner_clip_deg": max(roll_fw + pitch_fw - limit, 0.0)}


def servo_rail_current(cfg: dict) -> dict:
    sr, classes = cfg["fc"]["servo_rail"], cfg["servo_classes"]
    roll = float(classes[cfg["roll_loop"]["servo"]["class"]]["stall_current_a"])
    pitch = float(classes[cfg["pitch_loop"]["servo"]["class"]]["stall_current_a"])
    servos = roll + pitch + 2.0 * float(sr["elevon_servo_stall_a"])
    return {"roll_a": roll, "pitch_a": pitch, "servos_stall_a": servos,
            "required_a": float(sr["simultaneity"]) * servos + float(sr["pump_a"])}


def firmware_params(cfg: dict, board: dict, par: dict) -> list[tuple[str, list[tuple[str, float, str]]]]:
    """Firmware parameters of one board as [(section title, [(name, value, comment)])]."""
    fc, fl = cfg["fc"], cfg["flight"]
    out, rc, fs, tk = fc["outputs"], fc["rc_map"], fc["failsafe"], fc["takeoff"]
    bat = cfg["propulsion"]["battery"]
    mix = mixer_settings(cfg)
    fn_act = {"script": FN_SCRIPT, "watchdog": FN_WATCHDOG}[fc["actuator_function"]]
    sections = []

    sc = fc["script"]
    sections.append(("Scripting", [
        ("SCR_ENABLE", 1, "Lua scripting on (reboot needed)"),
        ("SCR_VM_I_COUNT", sc["vm_instruction_count"], "instructions per script run before the firmware stops it"),
        ("SCR_HEAP_SIZE", sc["heap_size_bytes"], "script memory [bytes]"),
    ]))

    rows = []
    for key, fn in (("elevon_left", FN_ELEVON_LEFT), ("elevon_right", FN_ELEVON_RIGHT)):
        n, pw = out[key], fc["elevon_pwm"]
        rows += [(f"SERVO{n}_FUNCTION", fn, key.replace("_", " ")),
                 (f"SERVO{n}_MIN", pw["min_us"], "EST, set on the bench"), (f"SERVO{n}_MAX", pw["max_us"], "EST, set on the bench"),
                 (f"SERVO{n}_TRIM", pw["trim_us"], "EST, set on the bench")]
    rows.append((f"SERVO{out['throttle']}_FUNCTION", FN_THROTTLE, "throttle; MIN / MAX come from the ESC calibration"))
    for key in ("roll_piston", "pitch_piston"):
        n, pw = out[key], fc["piston_pwm"]
        rows += [(f"SERVO{n}_FUNCTION", fn_act[key], f"{key.replace('_', ' ')} servo ({fc['actuator_function']})"),
                 (f"SERVO{n}_MIN", pw["min_us"], "EST PWM at -travel, set on the bench"),
                 (f"SERVO{n}_MAX", pw["max_us"], "EST PWM at +travel, set on the bench"),
                 (f"SERVO{n}_TRIM", pw["trim_us"], "EST PWM at the centre, set on the bench")]
    n, pw = out["spray_pump"], fc["pump_pwm"]
    rows += [(f"SERVO{n}_FUNCTION", fn_act["spray_pump"], f"spray pump driver ({fc['actuator_function']})"),
             (f"SERVO{n}_MIN", pw["min_us"], "pump off"), (f"SERVO{n}_MAX", pw["max_us"], "pump at full rate"),
             (f"SERVO{n}_TRIM", pw["min_us"], "pump off")]
    used = set(out.values())
    for n in range(1, 5):                                 # the firmware defaults put aileron, elevator, throttle, rudder here
        if n not in used:
            rows.append((f"SERVO{n}_FUNCTION", 0, "not used (the firmware default would be a control surface)"))
    rows += [("MIXING_GAIN", mix["gain"], f"elevon mixer: pitch throw {mix['pitch_throw_deg']:.1f} deg"),
             ("MIXING_OFFSET", mix["offset"], f"elevon mixer: roll throw {mix['roll_throw_deg']:.1f} deg"),
             ("SERVO_AUTO_TRIM", 0, "must stay off: the script checks its own picture of the elevon PWM")]
    sections.append(("Outputs (work order 6.4)", rows))

    rows = [("RCMAP_ROLL", rc["roll"], ""), ("RCMAP_PITCH", rc["pitch"], ""), ("RCMAP_THROTTLE", rc["throttle"], ""),
            ("RCMAP_YAW", rc["spare"], "spare (no rudder)"), ("FLTMODE_CH", rc["flight_mode"], "")]
    rows += [(f"FLTMODE{i + 1}", m, "") for i, m in enumerate(fc["flight_modes"])]
    rows += [(f"RC{rc['state']}_OPTION", RC_SCRIPTING1, "ELEVON / LIQUID_ROLL / LIQUID_FULL, read by the script"),
             (f"RC{rc['spray']}_OPTION", RC_SCRIPTING2, "spray OFF / SPRAY / DUMP, read by the script"),
             (f"RC{rc['arm']}_OPTION", RC_ARM_DISARM, "arm / disarm"),
             ("ARMING_RUDDER", 0, "no rudder-stick arming (no rudder channel)"),
             ("RSSI_TYPE", 3, "signal strength from the receiver protocol")]
    sections.append(("RC map (work order 6.6)", rows))

    rows = []
    for role in ("rc_crsf", "gps", "telemetry", "vtx_displayport"):
        r = board["roles"][role]
        note = f"{role}: {r['uart']}" + ("" if r["uart"].replace("USART", "UART") == r["work_order_uart"]
                                         else f" (work order: {r['work_order_uart']})")
        rows += [(name, value, note) for name, value in r["params"].items()]
    sections.append(("Serial ports (work order 6.7, board profile)", rows))

    bus = external_bus(board)
    cells = int(bat["cells"])
    rows = [("ARSPD_TYPE", fc["airspeed"]["arspd_type"], "digital I2C airspeed sensor (mandatory)"),
            ("ARSPD_USE", 1, "use the airspeed sensor"),
            ("ARSPD_BUS", bus, "I2C bus index as the firmware counts it (board profile)"),
            ("BATT_MONITOR", board["battery_defaults"]["monitor"], "voltage and current sensor of the board"),
            ("BATT_CAPACITY", 1000.0 * bat["capacity_ah"], "mAh"),
            ("BATT_LOW_VOLT", cells * fs["battery_low_v_per_cell"], "V"),
            ("BATT_CRT_VOLT", cells * fs["battery_critical_v_per_cell"], "V"),
            ("BATT_LOW_MAH", 1000.0 * bat["capacity_ah"] * fs["battery_low_mah_fraction"], "mAh remaining"),
            ("BATT_FS_LOW_ACT", fs["battery_low_action"], "1 = RTL"),
            ("BATT_FS_CRT_ACT", fs["battery_critical_action"], "1 = RTL")]
    sections.append(("Sensors and battery", rows))

    rows = [("THR_FAILSAFE", 1, "RC failsafe on"),
            ("FS_SHORT_ACTN", fs["short_action"], "0 = circle"),
            ("FS_LONG_ACTN", fs["long_action"], "1 = RTL"),
            ("FS_LONG_TIMEOUT", fs["long_timeout_s"], "s"),
            ("FS_GCS_ENABL", fs["gcs"], "1 = ground-station heartbeat"),
            ("RTL_ALTITUDE", fc["rtl"]["altitude_m"], "m"),
            ("RTL_RADIUS", fc["rtl"]["loiter_radius_m"], "m"),
            ("WP_LOITER_RAD", fc["rtl"]["loiter_radius_m"], "m")]
    sections.append(("Failsafes (work order 6.7: to RTL)", rows))

    v_min = math.ceil(par["v_guard"] * 2.0) / 2.0
    rows = [("AIRSPEED_STALL", round(par["v_stall_full"], 1), "m/s, stall speed with a full tank (model)"),
            ("AIRSPEED_MIN", v_min, "m/s, guard speed of the script rounded up"),
            ("AIRSPEED_CRUISE", fl["v_ref"], "m/s, liquid-mode reference speed"),
            ("AIRSPEED_MAX", fc["airspeed"]["max_mps"], "m/s"),
            ("ROLL_LIMIT_DEG", cfg["control"]["elevon"]["bank_limit_deg"], "deg; the script maps the roll stick with it"),
            ("PTCH_LIM_MAX_DEG", cfg["control"]["pilot"]["pitch_limit_deg"], "deg"),
            ("PTCH_LIM_MIN_DEG", -cfg["control"]["pilot"]["pitch_limit_deg"], "deg")]
    sections.append(("Flight envelope (FBWA)", rows))

    delay_ds = round(10.0 * (float(tk["tow_time_s"]) + float(tk["delay_margin_s"])))
    rows = [("TKOFF_THR_MINACC", tk["accel_threshold_mps2"], "m/s^2 forward acceleration that starts the launch timer"),
            ("TKOFF_THR_DELAY", delay_ds, f"0.1 s; tow time {tk['tow_time_s']} s (S14) + {tk['delay_margin_s']} s after the line has left the hook"),
            ("TKOFF_THR_MINSPD", tk["min_ground_speed_mps"], "m/s ground speed needed when the delay has run out"),
            ("TKOFF_ALT", tk["altitude_m"], "m")]
    sections.append(("Bungee launch in TAKEOFF mode", rows))
    return sections


def script_params_for_board(tables: list[dict], board: dict) -> list[tuple[str, float, str]]:
    rows = []
    bus = external_bus(board)
    for t in tables:
        for p in t["params"]:
            value, note = p.value, ""
            if t["prefix"] + p.name == "LCG_FB_BUS":
                value, note = bus, "board profile"
            rows.append((t["prefix"] + p.name, value, note))
    return rows


def param_file(cfg: dict, suffix: str, board: dict, tables: list[dict], par: dict) -> str:
    fw = cfg["fc"]["firmware"]
    lines = [f"# LCG-1 parameter file for {board['board']['name']} (firmware target {board['board']['firmware_target']})",
             f"# {fw['vehicle']} {fw['tag']}.  GENERATED by tools/gen_fc_params.py from config/lcg1.yaml and",
             f"# fc/boards/{cfg['fc']['boards'][suffix]}.yaml -- do not edit by hand.",
             "# Values marked EST are estimates until set on the bench; see fc/lcg1_params.md.",
             "# The script parameters at the end exist only after the script has run once: load this file,",
             "# reboot with the script on the card, then load it a second time."]
    for title, rows in firmware_params(cfg, board, par):
        lines += ["", f"# --- {title}"]
        for name, value, note in rows:
            lines.append(f"{name},{num(value)}" + (f"    # {note}" if note else ""))
    lines += ["", "# --- Script parameters (defaults of fc/lcg1.lua; board-specific values noted)"]
    for name, value, note in script_params_for_board(tables, board):
        lines.append(f"{name},{num(value)}" + (f"    # {note}" if note else ""))
    return "\n".join(lines) + "\n"


# ----------------------------------------------------------------------------------------------
# board checks (Gate-2 item 13)
# ----------------------------------------------------------------------------------------------
def board_checks(cfg: dict, board: dict) -> list[dict]:
    """Required-spec table of the YAML against one board profile.  ok: True / False / None (not confirmed)."""
    fc = cfg["fc"]
    req, out = fc["required"], fc["outputs"]
    rows = []

    def row(item, required, available, ok, note=""):
        rows.append({"item": item, "required": required, "available": available, "ok": ok, "note": note})

    uarts = [s for s in board["serial"] if not s["uart"].startswith("OTG")]
    roles = board["roles"]
    moved = [f"{k}: {r['uart']} instead of {r['work_order_uart']}" for k, r in roles.items()
             if r["uart"].replace("USART", "UART") != r["work_order_uart"]]
    row("UARTs", req["uarts"], len(uarts), len(uarts) >= req["uarts"] and len(roles) >= req["uarts"], "; ".join(moved))
    count = int(board["pwm_outputs"]["count"])
    row("PWM outputs", req["pwm_outputs"], count, count >= req["pwm_outputs"] and max(out.values()) <= count,
        "outputs used: " + ", ".join(f"{k} {v}" for k, v in out.items()))
    # the throttle (ESC) must not share a timer group with a servo: one group has one output mode
    grp = next(g for g in board["pwm_outputs"]["groups"] if out["throttle"] in g)
    shared = sorted(k for k, v in out.items() if v in grp and k != "throttle")
    row("throttle alone in its timer group", "yes", "group " + str(grp), not shared, ", ".join(shared))
    buses = board["i2c"]["buses"]
    row("I2C buses", req["i2c_buses"], len(buses), len(buses) >= req["i2c_buses"])
    # address conflicts: every external device on the bus chosen for external devices, plus what is on board there
    bus = next(b for b in buses if int(b["hal_index"]) == external_bus(board))
    devices = {d["name"]: int(d["address"]) for d in bus.get("onboard_devices") or []}
    devices["compass"] = int(fc["compass"]["i2c_address"])
    devices["airspeed"] = int(fc["airspeed"]["i2c_address"])
    if FEEDBACK_TYPES[fc["position_sensor"]["type"]] == 1:
        devices["position ADC"] = int(fc["position_sensor"]["i2c_address"])
    addresses = list(devices.values())
    row(f"I2C addresses on bus {bus['hal_index']} ({bus['name']})", "all different",
        ", ".join(f"{k} 0x{v:02X}" for k, v in devices.items()), len(set(addresses)) == len(addresses))
    need = servo_rail_current(cfg)["required_a"]
    have = board["bec"].get("servo_rail")
    claim = next((c for c in board.get("gate2_claims", []) if "BEC" in c["claim"]), None)
    note = "not in the firmware board definition"
    if claim is not None:
        note += f"; Gate-2 decision: {claim['claim']} ({claim['result'].replace('_', ' ')})"
    row("servo-rail BEC current [A]", f"{need:.1f}", "not confirmed" if have is None else have,
        None if have is None else float(have) >= need, note)
    row("logging / script storage", req["logging"], board["logging"]["medium"], board["logging"]["medium"] == req["logging"])
    spare = board["adc"].get("spare_analog_pins") or []
    row("spare analog pins (option LCG_FB_TYPE 2)", "2 (option only)", str(spare) if spare else "none", None if len(spare) < 2 else True,
        "the I2C ADC is the default on every board" if len(spare) < 2 else "possible on this board")
    return rows


# ----------------------------------------------------------------------------------------------
# fc/lcg1_params.md
# ----------------------------------------------------------------------------------------------
def params_md(cfg: dict, tables: list[dict], boards: dict, par: dict) -> str:
    fh, sc = cfg["fc"]["firmware_hold"], cfg["fc"]["script"]
    fc = cfg["fc"]
    fw = fc["firmware"]
    mix, rail = mixer_settings(cfg), servo_rail_current(cfg)
    L = ["# LCG-1 flight-controller parameters", "",
         "GENERATED by `tools/gen_fc_params.py` from `config/lcg1.yaml` and `fc/boards/*.yaml` -- do not edit by hand.",
         f"Firmware: {fw['vehicle']} `{fw['tag']}` (first version with every board target used here: {fw['min_version']}).",
         "Every number is a model value or an estimate (EST) until measured; nothing here was run on hardware.", "",
         "## 1. Loading order", "",
         "1. Flash the firmware for the board (target name in the table of section 4).",
         "2. Load `lcg1_<board>.param`; parameters the firmware does not know yet (the script parameters) are skipped.",
         "3. Copy `lcg1.lua` to `APM/scripts/` on the SD card and reboot.  The script creates its parameter tables with",
         "   the defaults of section 2 and reports `LCG-1: script loaded`.",
         "4. Load the same `.param` file again: this sets the board-specific script parameters (`LCG_FB_BUS`).",
         "5. Set the values of section 3 on the bench and on the field.", "",
         "Parameter file format: one `NAME,VALUE` per line, `#` starts a comment (TODO-VERIFY that the ground station in",
         "use accepts trailing comments; if not, strip them).", "",
         "## 2. Script parameters", "",
         f"Tables are created by the script with `param:add_table` (keys {', '.join(str(t['key']) for t in tables)}).",
         "Defaults are generated into the block at the top of `lcg1.lua`.", ""]
    for t in tables:
        L += [f"### `{t['prefix']}` ({len(t['params'])} parameters, table key {t['key']})", "",
              "| Parameter | Default | Unit | Meaning | Source |", "|---|---|---|---|---|"]
        for p in t["params"]:
            L.append(f"| `{t['prefix']}{p.name}` | {num(p.value)} | {p.unit} | {p.text} | {p.source} |")
        L.append("")
    L += ["## 3. Values that must be set or measured before flight", "",
          "| Parameter | What to do |", "|---|---|",
          "| `SERVOn_MIN` / `_MAX` of both elevons | full travel = `LCG_ELV_THROW` at the surface |",
          "| `SERVOn_TRIM` of both elevons | the cruise trim (reflex): first by the linkage on the bench (`LCG_ELV_REFLEX` at the surface), "
          "then by the trim flight of section 3a |",
          "| `LCG_ELV_REFLEX` | surface angle measured on the bench with both elevon outputs at `SERVOn_TRIM`, after the trim flight |",
          "| `LCG_ELV_THROW` | measured surface angle at full servo travel |",
          "| `SERVOn_MIN` / `_MAX` / `_TRIM` of both piston servos | PWM at which the carriage is at -1 / +1 / centre; lever angle at the ends = `LCGR_TRAVEL` / `LCGP_TRAVEL` |",
          "| `LCG_FB_R_LO/HI`, `LCG_FB_P_LO/HI` | sensor reading with the carriage at -1 and +1 |",
          "| `LCG_FB_R_SEL`, `LCG_FB_P_SEL`, `LCG_FB_ADDR` | command bytes and address of the fitted ADC (TODO-VERIFY against its data sheet) |",
          "| `LCGP_STOP` | the setting of the mechanical pitch end stops; widened only together with the stops, after the neutral point has been measured |",
          "| `LCG_TRIM_DE0` | elevon trim measured in the calibration flight at `LCG_V_REF` in the ELEVON state |",
          "| `LCGR_STROKE`, `LCGP_STROKE` | measured time of a full stroke on the bench |",
          "| `SPR_LAT`, `SPR_LNG`, `SPR_RADIUS` | the spray zone of the field; with 0 / 0 the pump never runs |",
          "| `SPR_TANK_ML` | the volume actually filled in |",
          "| pump curve (generated block of `lcg1.lua`) | bench calibration of command against flow; change `spray.pump.curve` in the YAML and regenerate |",
          "| FBWA tuning (`RLL_RATE_*`, `PTCH_RATE_*`, `RLL2SRV_*`, `PTCH2SRV_*`) | not generated: the simulation uses a stand-in attitude controller; tune in flight |",
          "", "### 3a. Trim flight for the integrator hold (lead-engineer proposal, `fc/API_NOTES.md` 14a)", "",
          "While the script overrides the elevons it holds the firmware's roll / pitch integrators at zero (`LCG_FW_IHOLD`), so the",
          "trim those integrators normally carry has to be in the servo trims.  Once per airframe, and again after any change of",
          "the CG, the linkage or the reference speed:", "",
          "1. Set `SERVO_AUTO_TRIM = 1`.  The script refuses both liquid states while it is on (block code 4).",
          f"2. Fly FBWA straight and level at `LCG_V_REF` ({num(float(cfg['flight']['v_ref']))} m/s) in calm air, pistons centred, for a few minutes.",
          "3. Land, set `SERVO_AUTO_TRIM = 0`, read `SERVOn_TRIM` of both elevons and measure the surface angle at that PWM: this is `LCG_ELV_REFLEX`.",
          f"4. Check flight: the script lets LIQUID_FULL in only if the long average of the firmware's elevator demand is within `LCG_FW_ITOL` "
          f"({num(float(fh['trim_tolerance_deg']))} deg); otherwise it reports block code 18 (\"FBWA trim not in servo trims\") and the trim flight is repeated.",
          "", "Not verified on hardware or in SITL (open items).", "",
          "### 3b. Script memory and run time", "",
          f"`SCR_HEAP_SIZE` = {num(sc['heap_size_bytes'])} bytes (firmware default on both boards: 200000).  Basis: {sc['heap_basis']}",
          f"`SCR_VM_I_COUNT` = {num(sc['vm_instruction_count'])} (firmware default 10000).  Basis: {sc['vm_basis']}",
          "", "## 4. Boards", "",
          "Required-spec table of `fc.required` checked against each board profile.  `?` = the board definition of the",
          "firmware does not state it (open item).", ""]
    for suffix, profile in fc["boards"].items():
        b = boards[suffix]
        L += [f"### {b['board']['name']} -- `lcg1_{suffix}.param`", "",
              f"Firmware target `{b['board']['firmware_target']}`, profile `fc/boards/{profile}.yaml`.", "",
              "| Item | Required | Board | OK | Note |", "|---|---|---|---|---|"]
        for r in board_checks(cfg, b):
            ok = {True: "yes", False: "NO", None: "?"}[r["ok"]]
            L.append(f"| {r['item']} | {r['required']} | {r['available']} | {ok} | {r['note']} |")
        L += ["", "| Role | Port | Parameters | Work order |", "|---|---|---|---|"]
        for role, r in b["roles"].items():
            ps = ", ".join(f"`{k}` = {v}" for k, v in r["params"].items())
            L.append(f"| {role} | SERIAL{r['serial']} ({r['uart']}) | {ps} | {r['work_order_uart']} |")
        L += ["", "Not confirmed for this board (from the profile):", ""]
        L += [f"- {item}" for item in b.get("todo_verify", [])]
        L.append("")
    L += ["### Servo supply", "",
          f"Required current = {fc['servo_rail']['simultaneity']} x (roll piston servo {rail['roll_a']} A + pitch piston servo "
          f"{rail['pitch_a']} A + 2 x elevon servo {fc['servo_rail']['elevon_servo_stall_a']} A) + pump {fc['servo_rail']['pump_a']} A "
          f"= {rail['required_a']:.1f} A (stall currents are class estimates).", "",
          "### Elevon mixer", "",
          f"`MIXING_GAIN` {num(mix['gain'])} and `MIXING_OFFSET` {mix['offset']} give {mix['roll_throw_deg']:.1f} deg of roll throw and "
          f"{mix['pitch_throw_deg']:.1f} deg of pitch throw (up and down) with {num(cfg['wing']['elevon']['surface_limit_deg'])} deg at full servo travel.",
          f"The simulation uses {num(cfg['wing']['elevon']['roll_throw_deg'])} deg roll, {num(cfg['wing']['elevon']['pitch_throw_deg'])} deg down and "
          f"{num(cfg['wing']['elevon']['pitch_up_throw_deg'])} deg up; with both sticks at their limits the firmware mixer clips "
          f"{mix['corner_clip_deg']:.1f} deg.", "",
          "## 5. Firmware parameters written to the `.param` files", ""]
    for suffix in fc["boards"]:
        b = boards[suffix]
        L += [f"### {b['board']['name']}", "", "| Parameter | Value | Note |", "|---|---|---|"]
        for title, rows in firmware_params(cfg, b, par):
            L.append(f"| **{title}** | | |")
            for name, value, note in rows:
                L.append(f"| `{name}` | {num(value)} | {note} |")
        L.append("")
    return "\n".join(L)


# ----------------------------------------------------------------------------------------------
def generate(cfg: dict | None = None) -> dict:
    """Return {path: text} of every generated file."""
    from sim.control import controller_params
    cfg = cfg or load_config()
    par = controller_params(cfg)
    tables = script_tables(cfg, par)
    boards = {suffix: load_board(profile) for suffix, profile in cfg["fc"]["boards"].items()}
    files = {LUA_FILE: lua_with_block(LUA_FILE.read_text(encoding="utf-8"), lua_block(cfg, tables)),
             PARAMS_MD: params_md(cfg, tables, boards, par) + "\n"}
    for suffix, board in boards.items():
        files[FC_DIR / f"lcg1_{suffix}.param"] = param_file(cfg, suffix, board, tables, par)
    return files


def firmware_parameter_names(cfg: dict | None = None) -> set[str]:
    """Every firmware parameter name the .param files contain (for the test against fc/API_NOTES.md)."""
    from sim.control import controller_params
    cfg = cfg or load_config()
    par = controller_params(cfg)
    names = set()
    for profile in cfg["fc"]["boards"].values():
        for _, rows in firmware_params(cfg, load_board(profile), par):
            names |= {name for name, _, _ in rows}
    return names


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--check", action="store_true", help="do not write; exit 1 if a file is out of date")
    args = ap.parse_args()
    stale = []
    for path, text in generate().items():
        old = path.read_text(encoding="utf-8") if path.exists() else None
        if old == text:
            continue
        stale.append(path)
        if not args.check:
            path.write_text(text, encoding="utf-8")
            print(f"wrote {path.relative_to(ROOT)}")
    if args.check and stale:
        print("out of date: " + ", ".join(str(p.relative_to(ROOT)) for p in stale))
        return 1
    if not stale:
        print("flight-controller files are up to date")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
