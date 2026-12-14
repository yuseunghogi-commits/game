"""Parameters, generated files, firmware limits and resource use of fc/lcg1.lua (work order 6.1, 6.2, 6.7)."""
import json
import pathlib
import re
import subprocess
import sys

import pytest
from conftest import enter, flying
from harness import FC, FC_DIR, LIQUID_FULL, LIQUID_ROLL, ROOT, parse_param_file

from sim.config import load_config
from tools import gen_fc_params as gen

LUA = (FC_DIR / "lcg1.lua").read_text(encoding="utf-8")
NOTES = (FC_DIR / "API_NOTES.md").read_text(encoding="utf-8")
CFG = load_config()


def test_generated_files_are_up_to_date():
    done = subprocess.run([sys.executable, str(ROOT / "tools" / "gen_fc_params.py"), "--check"], cwd=ROOT, capture_output=True,
                          text=True, env={"PYTHONPATH": str(ROOT)})
    assert done.returncode == 0, done.stdout + done.stderr


def test_parameter_tables_respect_the_firmware_limits():
    tables = gen.script_tables(CFG)
    assert len(tables) <= 10
    keys = [t["key"] for t in tables]
    assert len(set(keys)) == len(keys) and all(0 <= k <= 200 for k in keys)
    names = []
    for t in tables:
        assert 1 <= len(t["params"]) <= 63, t["prefix"]
        for par in t["params"]:
            full = t["prefix"] + par.name
            assert len(full) <= 16, full
            names.append(full)
    assert len(set(names)) == len(names)
    fc = FC()
    assert sorted(names) == sorted(n for n in fc.file_params if n.startswith(("LCG", "SPR_")))
    for name in names:
        assert fc.W.params[name] is not None


def test_every_parameter_the_script_reads_exists_and_every_parameter_is_read():
    tables = gen.script_tables(CFG)
    defined = {t["prefix"] + par.name for t in tables for par in t["params"]}
    used = set(re.findall(r"\bP\.((?:LCG|LCGR|LCGP|LCGT|SPR)_\w+)", LUA))
    assert used - defined == set()
    assert defined - used == set()


def test_defaults_come_from_the_yaml():
    fc = FC()
    p = fc.param
    assert p("LCG_V_REF") == pytest.approx(CFG["flight"]["v_ref"])
    assert p("LCG_ALT_MIN") == pytest.approx(CFG["flight"]["agl_liquid_min_m"]) == 50.0       # D-12
    assert p("LCG_G_BANK") == pytest.approx(CFG["control"]["guard"]["bank_max_deg"])
    assert p("LCG_OVR_MS") == pytest.approx(1000.0 * CFG["control"]["override_timeout_s"])
    assert p("SPR_TANK_ML") == pytest.approx(1.0e6 * CFG["spray"]["tank_nominal_m3"])
    assert p("LCGP_STOP") == pytest.approx(CFG["pitch_loop"]["end_stop"]["fraction"])
    assert p("LCG_FW_ITOL") == pytest.approx(CFG["fc"]["firmware_hold"]["trim_tolerance_deg"])
    assert fc.mock.interval == pytest.approx(1000.0 / CFG["control"]["rate_hz"])


def test_guard_speed_is_1_25_times_the_stall_speed():
    from sim.control import controller_params
    par = controller_params(CFG)
    fc = FC()
    assert fc.param("LCG_V_GUARD") == pytest.approx(par["v_guard"], rel=1e-5)
    assert fc.param("LCG_V_GUARD") / par["v_stall_full"] == pytest.approx(1.25, rel=1e-3)


def documented(name: str) -> bool:
    return re.search(r"(?<![A-Za-z0-9_])" + re.escape(name) + r"(?![A-Za-z0-9_])", NOTES) is not None or \
        re.sub(r"\d+", "n", name, count=1) in NOTES


def test_every_firmware_parameter_is_in_the_api_notes():
    names = gen.firmware_parameter_names(CFG) | set(re.findall(r'"([A-Z][A-Z0-9_]+)"', LUA.split("local SYSLIST")[1].split("}")[0]))
    names |= {"RLL_RATE_IMAX", "PTCH_RATE_IMAX"}
    assert sorted(n for n in names if not documented(n)) == []


def test_every_binding_the_script_calls_is_in_the_api_notes():
    calls = set(re.findall(r"\b(ahrs|vehicle|arming|battery|rc|gcs|logger|param|SRV_Channels|i2c|analog):(\w+)\(", LUA))
    assert len(calls) > 25
    assert sorted(f"{a}:{b}" for a, b in calls if f"{a}:{b}" not in NOTES) == []
    for method in set(re.findall(r":(\w+)\(", LUA)) - {b for _, b in calls}:
        assert method in NOTES, method
    for name in ("millis", "Parameter", "Location"):
        assert name in NOTES


def test_script_uses_only_what_the_firmware_sandbox_offers():
    allowed = {"assert", "error", "ipairs", "load", "next", "pairs", "pcall", "setmetatable", "tonumber", "tostring", "type",
               "math", "table", "string"}
    for name in ("print", "require", "select", "unpack", "rawget", "rawset", "getmetatable", "collectgarbage", "xpcall", "os",
                 "io", "dofile", "_G", "debug"):
        assert name not in allowed
        assert re.search(r"(?<![\w.:])" + name + r"\s*[(.]", LUA) is None, name


@pytest.mark.parametrize("board", sorted(CFG["fc"]["boards"]))
def test_board_meets_the_required_spec(board):
    profile = gen.load_board(CFG["fc"]["boards"][board])
    rows = gen.board_checks(CFG, profile)
    assert [r for r in rows if r["ok"] is False] == []
    by = {r["item"]: r for r in rows}
    assert any("I2C address" in k for k in by)


def test_board_files_differ_only_where_the_boards_differ():
    a, b = (parse_param_file(FC_DIR / f"lcg1_{n}.param") for n in ("h743wing", "h7a3wing"))
    assert set(a) ^ set(b) <= {n for n in set(a) | set(b) if n.startswith(("SERIAL", "BRD_"))}
    diff = {n for n in set(a) & set(b) if a[n] != b[n]}
    assert diff <= {n for n in diff if n.startswith("SERIAL")} | {"ARSPD_BUS", "LCG_FB_BUS"}
    assert "LCG_FB_BUS" in diff


def test_i2c_addresses_do_not_clash():
    fcc = CFG["fc"]
    used = [fcc["compass"]["i2c_address"], fcc["airspeed"]["i2c_address"], fcc["position_sensor"]["i2c_address"]]
    assert len(set(used)) == 3
    for profile in fcc["boards"].values():
        onboard = [d["address"] for d in gen.load_board(profile).get("i2c_devices_onboard", []) if "address" in d]
        assert set(used) & set(onboard) == set()


def test_airspeed_sensor_is_mandatory_in_the_parameter_files():
    for board in CFG["fc"]["boards"]:
        p = parse_param_file(FC_DIR / f"lcg1_{board}.param")
        assert p["ARSPD_TYPE"] >= 1 and p["ARSPD_USE"] == 1
        assert p["SERVO_AUTO_TRIM"] == 0
        assert p["SCR_ENABLE"] == 1


def test_bungee_launch_parameters_follow_the_s14_result():
    result = json.loads((ROOT / "results" / "s14_launch_landing" / "result.json").read_text())
    text = json.dumps(result)
    times = {round(float(x), 2) for x in re.findall(r'"release_time_s": ([0-9.]+)', text)}
    tk = CFG["fc"]["takeoff"]
    assert round(tk["tow_time_s"], 2) in times
    p = parse_param_file(FC_DIR / "lcg1_h743wing.param")
    assert p["TKOFF_THR_DELAY"] == round(10.0 * (tk["tow_time_s"] + tk["delay_margin_s"]))
    assert p["TKOFF_THR_MINACC"] == tk["accel_threshold_mps2"]


# ---- stored values, run-time changes ---------------------------------------------------------------------------
def test_stored_parameter_values_survive_a_restart():
    fc = FC(stored={"LCG_V_REF": 18.0, "SPR_TANK_ML": 100.0})
    assert fc.P.LCG_V_REF == 18.0 and fc.S.spray_remaining == 100.0


def test_parameter_change_is_picked_up_within_a_second(fc):
    fc.W.params["LCG_G_BANK"] = 40.0
    fc.run(1.0)
    assert fc.P.LCG_G_BANK == 40.0
    fc.W.params["MIXING_GAIN"] = 0.6
    fc.run(1.0)
    assert fc.T.SYS.MIXING_GAIN == pytest.approx(0.6)


def test_output_moved_to_another_servo_number_is_found(fc):
    fc.set(LCGR_CHAN=10, SERVO10_FUNCTION=94, SERVO10_MIN=1000, SERVO10_MAX=2000, SERVO10_TRIM=1500, LCG_TEST_XR=1.0) \
        if fc.W.params["SERVO10_FUNCTION"] is not None else None
    if fc.W.params["SERVO10_FUNCTION"] is None:
        for k, v in (("FUNCTION", 94), ("MIN", 1000), ("MAX", 2000), ("TRIM", 1500), ("REVERSED", 0)):
            fc.W.params[f"SERVO10_{k}"] = float(v)
        fc.set(LCGR_CHAN=10, LCG_TEST_XR=1.0)
    assert fc.mock.output_pwm(9) == 2000


# ---- resources (fc/API_NOTES.md section 5) ---------------------------------------------------------------------
def worst_instructions(fc: FC, cycles: int = 60) -> int:
    worst = 0
    for _ in range(cycles):
        fc.feedback(*fc.pistons())
        fc.W.time_ms += 20
        n, ok = fc.mock.count_instructions()
        assert ok
        worst = max(worst, int(n))
    return worst


def test_instructions_per_cycle_are_far_below_the_limit():
    limit = CFG["fc"]["script"]["vm_instruction_count"]
    fc = flying()
    worst = worst_instructions(fc)
    fc.set(LCG_G_RSAT_T=0)
    fc.height(60.0)
    fc.spray_switch(1)
    for state in (LIQUID_ROLL, LIQUID_FULL):
        fc.roll_stick(0.0)
        fc.switch(state)
        fc.run(1.5)
        assert fc.S.mode == state
        fc.roll_stick(20.0)
        worst = max(worst, worst_instructions(fc))
    assert 3000 < worst < 0.1 * limit, worst
    assert parse_param_file(FC_DIR / "lcg1_h743wing.param")["SCR_VM_I_COUNT"] == limit


def test_memory_use_is_below_the_script_heap():
    """PC Lua is 64-bit (16-byte values); the firmware's 32-bit build needs less.  This is an upper estimate."""
    fc = FC(load=False)
    before = fc.mock.memory_kb()
    fc.load()
    loaded = fc.mock.memory_kb() - before
    fc.fly()
    fc.switch(2)
    fc.run(10.0)
    fc.W.logs, fc.W.messages = fc.lua.table(), fc.lua.table()
    a = fc.mock.memory_kb()
    fc.run(60.0)
    fc.W.logs, fc.W.messages = fc.lua.table(), fc.lua.table()
    b = fc.mock.memory_kb()
    heap_kb = CFG["fc"]["script"]["heap_size_bytes"] / 1024.0
    assert loaded < 0.75 * heap_kb, loaded
    assert abs(b - a) < 5.0                           # no growth with time
