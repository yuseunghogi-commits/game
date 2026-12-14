"""Scenario registry, requirement mapping (work order section 5.7), the sizing
and trim-map results the Gate reports rely on, and the regression test on S2."""
from __future__ import annotations

import copy
import importlib
import json
import os
import pathlib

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
