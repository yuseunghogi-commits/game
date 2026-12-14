"""Scenario registry, requirement mapping (work order section 5.7) and the
Phase-1 results the Gate-1 report relies on."""
from __future__ import annotations

import copy
import importlib

import pytest

from sim import sizing
from sim.config import load_config
from sim.scenarios import REGISTRY


def _module(name: str):
    return importlib.import_module(f"sim.scenarios.{name}")


def test_registry_modules_have_the_scenario_interface():
    for key, modname in REGISTRY.items():
        mod = _module(modname)
        assert mod.NAME == modname, key
        assert isinstance(mod.ASSERTS, list)
        assert callable(mod.run)


def test_every_requirement_is_mapped_to_a_scenario(cfg):
    req = cfg["requirements"]
    ids = sorted(k for k in req if k.startswith("R-"))
    assert ids == [f"R-0{i}" for i in range(1, 10)]
    assert sorted(req["verified_by"]) == ids
    assert all(len(v) >= 1 for v in req["verified_by"].values())


@pytest.mark.parametrize("rid", [f"R-0{i}" for i in range(1, 10)])
def test_requirement_has_a_scenario_asserting_it(cfg, rid):
    """Section 5.7.  Scenarios of later phases are reported as expected failures
    until they exist, so the list of open requirements stays visible."""
    scenarios = cfg["requirements"]["verified_by"][rid]
    implemented = set(REGISTRY.values())
    missing = [s for s in scenarios if s not in implemented]
    if missing:
        pytest.xfail(f"{rid}: scenario(s) of a later phase not implemented yet: {', '.join(missing)}")
    for s in scenarios:
        assert rid in _module(s).ASSERTS, f"{s} does not assert {rid}"


def test_s0_baseline_reproduces_the_gate1_findings(cfg, results_tmp):
    res = _module("s00_sizing").run(copy.deepcopy(cfg))
    checks = res["result"]["checks"]
    # the work-order baseline is over the [FIXED] mass cap once line liquid is counted
    assert not checks["R-08_mass"]["pass"]
    assert checks["R-08_mass"]["mass_full_kg"] > cfg["limits"]["mass_cap_kg"]
    assert checks["D-09"]["pass"] and checks["D-09"]["ratio_1g"] > 3.0
    assert checks["thrust_to_weight"]["pass"]
    for name in ("sizing_table.csv", "mass_budget.csv", "checks.json", "sizing.md", "mass_budget.png"):
        assert (results_tmp / "s00_sizing" / name).exists(), name
    assert "s00_sizing" in (results_tmp / "summary.md").read_text(encoding="utf-8")


def test_s0_recommended_meets_r08_and_d09(cfg_rec, results_tmp):
    res = _module("s00_sizing").run(copy.deepcopy(cfg_rec))
    checks = res["result"]["checks"]
    assert res["passed"]
    assert checks["R-08_mass"]["pass"] and checks["R-08_mass"]["pass_with_risk"]
    assert checks["R-08_mass"]["mass_full_kg"] <= cfg_rec["limits"]["mass_cap_kg"]
    assert checks["D-09"]["pass"] and checks["D-09"]["ratio_at_n_max"] > 3.0
    assert (results_tmp / "s00_sizing__gate1_recommended" / "sizing.md").exists()


def test_s1_static_margin_window(cfg, cfg_rec, results_tmp):
    """R-05 over all corners; the recommended configuration also holds it with
    every spray-bag position error case (D-04 [FIXED])."""
    base = _module("s01_trim_map").run(copy.deepcopy(cfg))
    rec = _module("s01_trim_map").run(copy.deepcopy(cfg_rec))
    assert base["requirements"]["R-05"] and rec["requirements"]["R-05"]
    lo, hi = cfg["limits"]["static_margin_min"], cfg["limits"]["static_margin_max"]
    for case in rec["r05"]["cases"]:
        assert lo <= case["sm_min"] and case["sm_max"] <= hi, case["bag_error_mm"]
        assert case["lateral_pass"]
    # the baseline does not tolerate the largest bag error: one of the Gate-1 findings
    assert not base["r05"]["cases"][-1]["sm_pass"]
    assert (results_tmp / "s01_trim_map" / "trim_map.csv").exists()


def test_r05_enumerates_all_corners(cfg, aero, mm):
    rows = sizing.enumerate_corners(cfg, aero, mm)
    assert len(rows) == 27  # 3 roll x 3 pitch x 3 spray states
    states = {(r["x_r"], r["x_p"], r["f_s"]) for r in rows}
    assert len(states) == 27
    assert {r["x_r"] for r in rows} == {-1.0, 0.0, 1.0} and {r["f_s"] for r in rows} >= {0.0, 1.0}


def test_s13_reduced_grid(results_tmp):
    """Trade study on a small grid: the baseline is infeasible under the cap, the
    selection rule keeps the span and picks the largest feasible volume."""
    small = {"trade_study": {"span_m": [1.2], "displaced_volume_ml": [60.0, 100.0], "arm_frac": [0.70],
                             "line_id_mm": [8.0], "travel_time_s": [0.7, 1.0], "gust_seeds": 1,
                             "pitch_displaced_volume_ml": [30.0, 25.0], "static_margin_nominal": [0.09, 0.085]}}
    cfg = load_config(overrides=small)
    res = _module("s13_trade_study").run(cfg)
    assert res["n_rows"] == 2 * 2 + 2 * 2  # positional rows + two Variant-B rows per geometry
    assert not res["baseline"]["feasible_200"]
    rec = res["recommended"]
    assert (rec["span_m"], rec["vc_ml"], rec["arm_frac"], rec["line_id_mm"]) == (1.2, 60.0, 0.7, 8.0)
    assert rec["margin_200_g"] >= 0 and rec["d09_ok"] and rec["hyd_ok"]
    # Variant B: slow but usable with feedback, not controllable without it
    assert res["variant_b_ideal_feedback"]["r01_ok"]
    assert not (res["variant_b"]["r01_ok"] and res["variant_b"]["gust_ok"])
    pick = [r for r in res["r05_stage"] if r["selected"]]
    assert len(pick) == 1 and pick[0]["pass_all"]
    for name in ("trade_study.csv", "pareto.csv", "pareto.png", "travel_time.png", "trade_study.md",
                 "recommended.json", "recommended_overlay.yaml", "r05_stage.csv"):
        assert (results_tmp / "s13_trade_study" / name).exists(), name
