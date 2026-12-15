"""Scenario registry, requirement mapping (work order section 5.7), the sizing
and trim-map results the Gate reports rely on, and the regression test on S2."""
from __future__ import annotations

import copy
import importlib
import json
import os
import pathlib

import numpy as np
import pytest

from sim import sizing
from sim.config import load_config
from sim.scenarios import REGISTRY

REGRESSION = pathlib.Path(__file__).parent / "regression" / "s02_bank_step.json"


def _module(name: str):
    return importlib.import_module(f"sim.scenarios.{name}")


def test_registry_modules_have_the_scenario_interface():
    for key, modname in REGISTRY.items():
        mod = _module(modname)
        assert mod.NAME == modname, key
        assert isinstance(mod.ASSERTS, list)
        assert callable(mod.run)
    # work order section 5.6: S1 ... S13; S14 launch and landing, S15 fins, S16 adverse yaw (Gate 1);
    # S17 end stops and neutral-point measurement, S18 saturation-guard dwell (Gate 2)
    assert {f"s{i}" for i in range(0, 19)} <= set(REGISTRY)


def test_every_requirement_is_mapped_to_a_scenario(cfg):
    req = cfg["requirements"]
    ids = sorted(k for k in req if k.startswith("R-"))
    assert ids == [f"R-0{i}" for i in range(1, 10)]
    assert sorted(req["verified_by"]) == ids
    assert all(len(v) >= 1 for v in req["verified_by"].values())


@pytest.mark.parametrize("rid", [f"R-0{i}" for i in range(1, 10)])
def test_requirement_has_a_scenario_asserting_it(cfg, rid):
    """Section 5.7.  A requirement verified in a later phase (R-09: CAD drip check, Phase 4) is reported as an
    expected failure until its check exists, so the open requirement stays visible."""
    scenarios = cfg["requirements"]["verified_by"][rid]
    implemented = set(REGISTRY.values())
    missing = [s for s in scenarios if s not in implemented]
    if missing:
        pytest.xfail(f"{rid}: check of a later phase not implemented yet: {', '.join(missing)}")
    for s in scenarios:
        assert rid in _module(s).ASSERTS, f"{s} does not assert {rid}"


def test_no_scenario_asserts_a_requirement_it_is_not_listed_for(cfg):
    verified = cfg["requirements"]["verified_by"]
    for modname in REGISTRY.values():
        for rid in _module(modname).ASSERTS:
            assert modname in verified[rid], f"{modname} asserts {rid} but requirements.verified_by does not list it"


def test_s0_baseline_meets_the_cap_with_launch_hardware_and_margin(cfg, results_tmp):
    """R-08 / D-02 / D-09 for the design of record, the Gate-2 margin rule and the belly-landing protection checks."""
    res = _module("s00_sizing").run(copy.deepcopy(cfg))
    checks = res["result"]["checks"]
    assert res["passed"] and res["requirements"]["R-08"]
    m = checks["R-08_mass"]
    assert m["pass"] and m["mass_full_kg"] <= cfg["limits"]["mass_cap_kg"]
    assert m["pass_margin_rule"] and m["margin_kg"] >= m["required_margin_kg"]
    assert checks["D-09"]["pass"] and checks["D-09"]["ratio_at_n_max"] > cfg["limits"]["elevon_to_liquid_ratio_min"]
    assert checks["thrust_to_weight"]["pass"]
    belly = checks["belly"]                       # Gate-2 item 6
    assert belly["pass"] and all(belly["checks"].values())
    assert belly["checks"]["folding_propeller"] and belly["nozzle_above_ground_level_m"] > 0.0
    assert belly["lowest_liquid_above_skid_m"] > 0.0 and belly["tail_bumper_below_skid_m"] > 0.0
    assert "gear" not in checks
    assert checks["spray_capacity"]["capacity_m3"] >= cfg["spray"]["tank_min_m3"]
    for name in ("sizing_table.csv", "mass_budget.csv", "checks.json", "sizing.md", "mass_budget.png"):
        assert (results_tmp / "s00_sizing" / name).exists(), name
    assert "s00_sizing" in (results_tmp / "summary.md").read_text(encoding="utf-8")


def test_s0_r80_is_inside_the_cap_but_misses_the_margin_rule(cfg_r80, results_tmp):
    """Gate-2 decision (Phase-2b rules 1-3): R80 is inside the cap but misses the 75 g margin rule, so R60 is kept."""
    res = _module("s00_sizing").run(copy.deepcopy(cfg_r80))
    m = res["result"]["checks"]["R-08_mass"]
    assert m["pass"] and m["mass_full_kg"] <= cfg_r80["limits"]["mass_cap_kg"]
    assert not m["pass_margin_rule"]
    assert res["result"]["checks"]["D-09"]["pass"]
    assert cfg_r80["spray"]["tank_nominal_m3"] >= cfg_r80["spray"]["tank_min_m3"] - 1e-12
    assert (results_tmp / "s00_sizing__r80" / "sizing.md").exists()


def test_s0_work_order_record_reproduces_the_gate1_finding(cfg_wo, results_tmp):
    """The work-order section-3 configuration is over the [FIXED] cap once the liquid filling the lines is counted."""
    res = _module("s00_sizing").run(copy.deepcopy(cfg_wo))
    m = res["result"]["checks"]["R-08_mass"]
    assert not m["pass"] and m["mass_full_kg"] > cfg_wo["limits"]["mass_cap_kg"]
    assert res["result"]["checks"]["D-09"]["pass"]


def test_s1_static_margin_window(flying_cfg, results_tmp):
    """R-05 over all corners, also with the bag at the edge of its CAD position tolerance (Gate-1 decision 7)."""
    res = _module("s01_trim_map").run(copy.deepcopy(flying_cfg))
    assert res["requirements"]["R-05"]
    lo, hi = flying_cfg["limits"]["static_margin_min"], flying_cfg["limits"]["static_margin_max"]
    tol_mm = 1e3 * float(flying_cfg["monte_carlo"]["bag_error_m"])
    inside = [c for c in res["r05"]["cases"] if c["bag_error_mm"] <= tol_mm + 1e-9]
    assert len(inside) >= 2
    for case in inside:
        assert lo <= case["sm_min"] and case["sm_max"] <= hi, case["bag_error_mm"]
        assert case["lateral_pass"]


def test_r05_enumerates_all_corners(cfg, aero, mm):
    rows = sizing.enumerate_corners(cfg, aero, mm)
    assert len(rows) == 27  # 3 roll x 3 pitch x 3 spray states (empty, reference fill, full)
    fills = {r["f_s"] for r in rows}
    assert fills >= {0.0, 1.0}   # the reference fill of the design of record is the full tank, so two distinct states
    assert len({(r["x_r"], r["x_p"], r["f_s"]) for r in rows}) == 9 * len(fills)
    stop = sizing.pitch_stop(cfg)                 # D-04: the pitch corners are the mechanical end stops, not the full stroke
    assert 0.0 < stop <= 1.0 and stop == pytest.approx(float(cfg["pitch_loop"]["end_stop"]["fraction"]))
    assert {r["x_r"] for r in rows} == {-1.0, 0.0, 1.0} and {r["x_p"] for r in rows} == {-stop, 0.0, stop}


def test_s2_bank_step_regression(cfg, results_tmp):
    """Section 5.7 regression test: the nominal LIQUID_FULL bank capture must not drift unnoticed.  After a deliberate
    model or gain change, regenerate the reference with LCG1_UPDATE_REGRESSION=1 and review the difference."""
    res = _module("s02_bank_step").run(copy.deepcopy(cfg), with_terms=False)
    assert res["passed"] and res["requirements"]["R-01"]
    now = {"overshoot_pct": 100.0 * res["nominal"]["overshoot"], "settle_s": res["nominal"]["settle_s"], "rise_s": res["nominal"]["rise_s"]}
    if os.environ.get("LCG1_UPDATE_REGRESSION") == "1":
        REGRESSION.write_text(json.dumps({"scenario": "s02_bank_step", "variant": "baseline", "case": "nominal LIQUID_FULL",
                                          "values": now, "tolerance": {"overshoot_pct": 1.0, "settle_s": 0.25, "rise_s": 0.25}},
                                         indent=1) + "\n", encoding="utf-8")
    ref = json.loads(REGRESSION.read_text(encoding="utf-8"))
    for key, tol in ref["tolerance"].items():
        assert abs(now[key] - ref["values"][key]) <= tol, (key, now[key], ref["values"][key])
    r1 = cfg["requirements"]["R-01"]
    liquid = [r for r in res["rows"] if r["mode"].startswith("LIQUID")]
    assert liquid and all(r["overshoot_pct"] <= 100 * r1["overshoot_max"] and r["settle_s"] <= r1["settle_time_s"] for r in liquid)
    assert (results_tmp / "s02_bank_step" / "bank_step.csv").exists()


def test_s13_reduced_grid(results_tmp):
    """Trade study (Gate-1 record) on a small grid: the work-order baseline is infeasible under the cap, the
    selection rule keeps the span and picks the largest feasible volume."""
    small = {"trade_study": {"span_m": [1.2], "displaced_volume_ml": [60.0, 100.0], "arm_frac": [0.70],
                             "line_id_mm": [8.0], "travel_time_s": [0.7, 1.0], "gust_seeds": 1,
                             "pitch_displaced_volume_ml": [30.0, 25.0], "static_margin_nominal": [0.09, 0.085]}}
    cfg = load_config(variant="wo_baseline", overrides=small)
    res = _module("s13_trade_study").run(cfg)
    assert res["n_rows"] == 2 * 2 + 2  # positional rows + the two Variant-B rows of the work-order geometry
    assert not res["baseline"]["feasible_200"]
    rec = res["recommended"]
    assert (rec["span_m"], rec["vc_ml"], rec["arm_frac"], rec["line_id_mm"]) == (1.2, 60.0, 0.7, 8.0)
    assert rec["margin_200_g"] >= 0 and rec["d09_ok"] and rec["hyd_ok"]
    # Variant B: slow but usable with feedback, not controllable without it (Gate-1 finding, kept as a record)
    assert res["variant_b_ideal_feedback"]["r01_ok"]
    assert not (res["variant_b"]["r01_ok"] and res["variant_b"]["gust_ok"])
    assert (results_tmp / "s13_trade_study__wo_baseline" / "trade_study.csv").exists()


# ---------------------------------------------------------------------------
# Phase 2b: bungee launch and belly landing (S14), pitch end stops (S17)
# ---------------------------------------------------------------------------
@pytest.fixture(scope="module")
def launch_rows(cfg):
    """One batch of launches at the recommended bungee set-up (the full S14 sweep takes minutes)."""
    s14 = _module("s14_launch_landing")
    tank = float(cfg["spray"]["tank_max_m3"])
    cases = [{"name": "full", "volume": tank}, {"name": "empty", "volume": 0.0},
             {"name": "hand", "volume": tank, "method": "hand"},
             {"name": "jam up", "volume": tank, "jam": "up"}, {"name": "jam neutral", "volume": tank, "jam": "neutral"},
             {"name": "weak", "volume": tank, "tension": 0.5 * float(cfg["launch_landing"]["bungee"]["tension_start_n"])}]
    return {r["case"]: r for r in s14.launch(cfg, cases, s14._alpha_stall(cfg))}


def test_s14_recommended_launch_meets_the_release_speed_rule(cfg, launch_rows):
    """Gate-2 item 4: release speed >= 1.2 x stall at full tank, with the hook loads and the line set-up of the YAML."""
    ll = cfg["launch_landing"]
    rules, bg = ll["rules"], ll["bungee"]
    assert ll["method"] == "ramp"
    assert float(rules["release_speed_ratio_min"]) >= 1.2
    for name in ("full", "empty"):
        r = launch_rows[name]
        assert r["rules_met"] and r["released"] and r["flew_away"] and not r["ground_contact"], name
        assert r["release_speed_ratio"] >= float(rules["release_speed_ratio_min"])
        assert r["tension_N"] == pytest.approx(float(bg["tension_start_n"])) and r["stretch_m"] == pytest.approx(float(bg["stretch_m"]))
        assert r["hook_load_peak_N"] <= float(bg["tension_start_n"]) + 1e-6           # linear line: the peak is the start tension
        assert r["initial_acceleration_g"] <= float(rules["load_factor_max"])
        assert r["stretch_ratio"] <= float(bg["stretch_ratio_max"])
        assert r["alpha_margin_deg"] >= float(rules["alpha_margin_deg"])
        assert r["min_height_m"] >= float(rules["ground_clearance_min_m"])
    assert launch_rows["full"]["mass_g"] > launch_rows["empty"]["mass_g"]
    assert launch_rows["full"]["release_speed_mps"] < launch_rows["empty"]["release_speed_mps"]   # the heavier aircraft leaves slower
    assert launch_rows["full"]["mass_g"] <= 1e3 * float(cfg["limits"]["mass_cap_kg"])


def test_s14_takeoff_parameters_of_the_fc_files_come_from_this_launch(cfg, launch_rows):
    """The motor may only start after the line has left the hook: the script files take the delay from this launch."""
    motor = cfg["launch_landing"]["motor"]
    assert float(motor["start_delay_s"]) > 0.0
    assert 0.3 < launch_rows["full"]["release_time_s"] < 3.0


def test_s14_hand_release_is_not_the_recommended_method(launch_rows):
    """Recorded finding: released from the hand at rest, the same line does not meet the rules (the report says so)."""
    assert not launch_rows["hand"]["rules_met"]
    assert launch_rows["hand"]["height_lost_max_m"] > launch_rows["full"]["height_lost_max_m"]


def test_s14_elevon_at_its_limit_is_reported_not_hidden(launch_rows):
    """Gate-2 item 4 "behaviour if one elevon is at its limit": the cases run and report what happened."""
    for name in ("jam up", "jam neutral"):
        r = launch_rows[name]
        assert r["released"] and np.isfinite(r["bank_max_deg"]) and np.isfinite(r["height_at_end_m"])
        assert isinstance(r["flew_away"], bool) and isinstance(r["ground_contact"], bool)
    assert launch_rows["jam up"]["bank_max_deg"] > launch_rows["full"]["bank_max_deg"] + 1.0   # the jam is really in the model
    assert launch_rows["weak"]["release_speed_mps"] < launch_rows["full"]["release_speed_mps"]


def test_s14_belly_landing_on_grass(cfg):
    """Touchdown speed and slide distance on dry and wet grass, empty tank (after the dump) and full tank."""
    s14 = _module("s14_launch_landing")
    ll = cfg["launch_landing"]
    a = s14._alpha_stall(cfg)
    tank = float(cfg["spray"]["tank_max_m3"])
    st = sizing.stall_speeds(cfg)
    rows = {}
    for surface in ("grass_dry", "grass_wet"):
        assert surface in ll["skid_friction"]
        res = s14.landing(cfg, [{"name": "empty", "volume": 0.0, "surface": surface}, {"name": "full", "volume": tank, "surface": surface}], a)
        rows[surface] = {r["case"]: r for r in res}
    for surface, pair in rows.items():
        for name, r in pair.items():
            assert r["touched_down"] and r["stopped"] and r["rules_met"], (surface, name)
            assert 1.0 < r["touchdown_speed_ratio"] < 1.5
            assert 0.0 < r["slide_distance_m"] <= float(ll["rules"]["slide_distance_max_m"])
            assert r["propeller_min_height_mm"] > 0.0                       # Gate-2 item 6: the folded propeller stays clear
        assert pair["empty"]["stall_speed_mps"] == pytest.approx(st["v_stall_empty"], rel=1e-6)
        assert pair["empty"]["touchdown_airspeed_mps"] < pair["full"]["touchdown_airspeed_mps"]   # why the dump is on the checklist
    assert rows["grass_wet"]["empty"]["slide_distance_m"] > rows["grass_dry"]["empty"]["slide_distance_m"]
    assert float(ll["skid_friction"]["grass_wet"]) < float(ll["skid_friction"]["grass_dry"])


def test_belly_protection_checks(cfg, mm):
    """Gate-2 item 6: nozzles and propeller above the skid line or protected, no liquid line as the lowest point."""
    from sim import launch as launchlib

    s14 = _module("s14_launch_landing")
    belly = launchlib.protection_checks(cfg, mm, s14._alpha_stall(cfg))
    assert belly["pass"] and all(belly["checks"].values())
    assert belly["checks"]["folding_propeller"]
    assert belly["nozzle_above_ground_level_m"] >= float(cfg["launch_landing"]["rules"]["nozzle_clearance_min_m"])
    assert belly["lowest_liquid_above_skid_m"] > 0.0 and belly["hook_above_skid_m"] >= 0.0
    assert belly["roll_to_tip_strike_deg"] >= float(cfg["launch_landing"]["rules"]["tip_strike_roll_min_deg"])
    assert "gear" not in cfg                                    # Gate-2 decision A: the wheeled gear is gone completely


def test_end_stop_settings_follow_the_tolerances(cfg, cfg_np, aero, mm):
    """Gate-2 item 10: the initial stop setting is the largest step that keeps every as-built airframe inside the R-05
    window at the worst corner; the widened setting needs the neutral-point measurement."""
    es, lim = cfg["pitch_loop"]["end_stop"], cfg["limits"]
    stops = sizing.end_stop_fractions(cfg, aero, mm)
    a, b = stops["as_built"], stops["np_measured"]
    assert a["fraction"] == pytest.approx(float(es["fraction"])) and es["state"] == "as_built"
    assert b["fraction"] == pytest.approx(float(es["fraction_after_np"]))
    assert cfg_np["pitch_loop"]["end_stop"]["state"] == "np_measured"
    assert float(cfg_np["pitch_loop"]["end_stop"]["fraction"]) == pytest.approx(b["fraction"])
    assert a["fraction"] < b["fraction"] <= 1.0 and a["error_m"] > b["error_m"] > 0.0
    step = float(es["step"])
    for s in (a, b):
        assert lim["static_margin_min"] - 1e-9 <= s["sm_min"] < s["sm_max"] <= lim["static_margin_max"] + 1e-9
        assert s["fraction"] <= s["fraction_unrounded"] + 1e-9                      # rounded down, never up
        assert abs(s["fraction"] / step - round(s["fraction"] / step)) < 1e-6       # a setting the stops can be put at
    assert a["fraction_unrounded"] - a["fraction"] < step                           # ... and the largest such setting


def test_s17_end_stops_battery_tray_and_np_measurement(cfg, results_tmp):
    c = copy.deepcopy(cfg)
    c["monte_carlo"]["np_measurement"]["n_airframes"] = 600        # smaller sample than the report run (2000 airframes)
    c["monte_carlo"]["np_measurement"]["n_compliance_large"] = 20000    # ... and than its large static sample
    res = _module("s17_r05_end_stops").run(c)
    full, stops = res["full_compliance_up_to"], res["stops"]
    # "100 % of a sample" is never below the worst-corner setting and shrinks towards it as the sample grows (Gate-2 item 10)
    assert full["sample"]["airframes"] == 600 and full["large_sample"]["airframes"] == 20000
    assert stops["as_built"]["fraction"] <= full["large_sample"]["fraction"] <= full["sample"]["fraction"] < 1.0
    big = {round(r["end_stop_fraction"], 2): r for r in res["compliance_large_sample"]}
    assert big[0.6]["airframes_outside"] > big[0.5]["airframes_outside"] > 0 == big[round(stops["as_built"]["fraction"], 2)]["airframes_outside"]
    assert (results_tmp / "s17_r05_end_stops" / "end_stop_compliance_large_sample.csv").exists()
    r = res
    assert res["passed"] and res["requirements"]["R-05"]
    checks = r["checks"]
    assert all(checks.values()), checks
    comp = {(c["tolerances"], round(c["end_stop_fraction"], 3)): c for c in r["compliance"]}
    stop0 = float(cfg["pitch_loop"]["end_stop"]["fraction"])
    assert comp[("as_built", round(stop0, 3))]["R05_pass_pct"] == 100.0           # the initial setting: every airframe complies
    assert comp[("as_built", 1.0)]["R05_pass_pct"] < 100.0                        # full travel before the measurement: not all do
    assert comp[("np_measured", 1.0)]["R05_pass_pct"] == 100.0
    tray = r["battery_tray"]
    assert tray["travel_m"] == pytest.approx(float(cfg["mass"]["cg_target"]["battery_tray"]["travel_m"]))
    assert tray["fits"] and tray["covers_np_tolerance"] and tray["cg_step_m"] < 0.001
    assert (results_tmp / "s17_r05_end_stops" / "end_stop_compliance.csv").exists()
    tc, tc_np = r["trim_check"], r["trim_check_after_np"]
    assert tc["tolerance_deg"] >= tc["floor_deg"] - 0.01 and tc_np["tolerance_deg"] >= tc_np["floor_deg"] - 0.01   # Gate-2 item 11
    assert tc_np["meaningful"] and tc_np["tolerance_deg"] == pytest.approx(0.54, abs=0.02)
    # the widened stops need the neutral point within about 2 mm: only the careful measurements get there
    reach = {(x["elevon_repeatability_deg"], x["repeats"]): x["np_error_997_mm"] for x in r["np_summary"]}
    need = 1e3 * sum(float(v) for v in cfg["monte_carlo"]["after_np_measurement"].values())
    assert min(reach.values()) < need < max(reach.values())
    assert reach[(0.05, 8)] < reach[(0.05, 2)] and reach[(0.05, 8)] < reach[(0.2, 8)]     # more repeats / better repeatability help


def test_s19_turn_needs_wider_end_stops_than_the_first_flights_have(cfg):
    """S19, reduced: the 25 deg turn in LIQUID_FULL is short of pitch authority at the initial end-stop setting and has
    it at full travel; the trim-check tolerance follows the setting."""
    s19 = _module("s19_turn_vs_stops")
    es = cfg["pitch_loop"]["end_stop"]
    f0, f1 = float(es["fraction"]), float(es["fraction_after_np"])
    assert set(es["turn_mc_fractions"]) <= set(es["turn_study_fractions"]) and f0 in es["turn_study_fractions"] and f1 in es["turn_study_fractions"]
    narrow, wide = s19.with_stop(cfg, f0), s19.with_stop(cfg, f1)
    assert narrow["pitch_loop"]["end_stop"]["fraction"] == f0 and wide["pitch_loop"]["end_stop"]["fraction"] == f1
    assert cfg["pitch_loop"]["end_stop"]["fraction"] == f0                                    # the configuration passed in is not changed
    assert narrow["control"]["trim_check"]["tolerance_deg"] <= wide["control"]["trim_check"]["tolerance_deg"]
    rows = s19.study(cfg, fractions=[f0, f1], n_gust=4)
    lo, hi = rows
    assert lo["end_stop_fraction"] == f0 and hi["end_stop_fraction"] == f1 and lo["turbulent_runs"] == hi["turbulent_runs"] == 2 * 4      # both turn directions
    assert hi["R-02_pass_pct"] == 100.0 and hi["R-03_pass_pct"] == 100.0 and hi["still_air_pass"] and hi["guard_trips"] == 0
    right, left = hi["pitch_piston_still_air_right"], hi["pitch_piston_still_air_left"]
    assert max(right, left) > f0             # the steady turn needs more than the initial stops give (in the worse direction)
    assert min(right, left) > 0.8 * f0       # ... and nearly all of them in the other one
    assert abs(right - left) > 0.05          # propeller gyroscopic moment: its sign follows the turn direction
    assert lo["pitch_piston_peak"] <= f0 + 1e-6 and lo["airspeed_err_max_mps"] > hi["airspeed_err_max_mps"]
    assert s19.smallest_passing(rows) in (f0, f1)
    assert s19.smallest_passing([dict(hi, guard_trips=1)]) is None                              # the largest setting fails -> no setting passes
    ok = dict(hi)
    assert s19.smallest_passing([dict(ok, end_stop_fraction=0.4, still_air_pass=False), dict(ok, end_stop_fraction=0.6), dict(ok, end_stop_fraction=1.0)]) == 0.6


def test_s19_monte_carlo_counts_refusals_and_static_compliance(cfg):
    s19 = _module("s19_turn_vs_stops")
    f0 = float(cfg["pitch_loop"]["end_stop"]["fraction"])
    row, = s19.monte_carlo(cfg, fractions=[f0], n=24)
    assert row["airframes"] == 24 and row["entered_LIQUID_FULL"] + row["refused_by_trim_check"] == 24
    assert row["R-05_static_pass_pct"] == 100.0                      # the initial setting is the worst-corner one: every airframe complies
    assert 0 <= row["pitch_saturation_trips"] <= row["guard_trips"] <= row["entered_LIQUID_FULL"]
    assert 0.0 <= row["R-02_and_R-03_pass_pct_of_all"] <= 100.0 * row["entered_LIQUID_FULL"] / 24 + 1e-9

