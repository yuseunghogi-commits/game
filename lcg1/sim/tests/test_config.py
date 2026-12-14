"""Single source of truth (ground rule 2) and consistency of the stored CALC values."""
from __future__ import annotations

import copy
import pathlib
import re

import pytest
import yaml

from sim import sizing
from sim.config import RESULTS_DIR, ROOT, VARIANT_DIR, config_hash, deep_merge, get, load_config, nested


def test_baseline_loads_and_is_tagged(cfg):
    assert cfg["meta"]["variant"] == "baseline"
    assert cfg["limits"]["mass_cap_kg"] == pytest.approx(1.950)  # D-02 [FIXED]
    assert cfg["limits"]["elevon_to_liquid_ratio_min"] == pytest.approx(3.0)  # D-09 [FIXED]


def test_variant_overlay_is_merged_without_touching_the_baseline(cfg, cfg_rec):
    assert cfg_rec["meta"]["variant"] == "gate1_recommended"
    assert "variant_meta" not in cfg_rec
    assert cfg_rec["roll_loop"]["displaced_volume_m3"] != cfg["roll_loop"]["displaced_volume_m3"]
    # keys the overlay does not mention are inherited
    assert cfg_rec["roll_loop"]["syringe"] == cfg["roll_loop"]["syringe"]
    assert cfg_rec["limits"] == cfg["limits"]


def test_fixed_safety_limits_are_not_changed_by_any_variant(cfg):
    for path in VARIANT_DIR.glob("*.yaml"):
        overlay = yaml.safe_load(path.read_text(encoding="utf-8"))
        assert "limits" not in overlay, f"{path.name} must not override [FIXED] limits"
        assert "requirements" not in overlay, f"{path.name} must not override requirements"


def test_deep_merge_and_helpers():
    base = {"a": {"b": 1, "c": 2}, "d": [1, 2]}
    out = deep_merge(base, {"a": {"b": 5}, "d": [3]})
    assert out == {"a": {"b": 5, "c": 2}, "d": [3]}
    assert base["a"]["b"] == 1
    assert get(out, "a.b") == 5
    assert get(out, "a.x", default=None) is None
    assert nested("a.b.c", 7) == {"a": {"b": {"c": 7}}}
    assert config_hash({"x": 1, "y": 2}) == config_hash({"y": 2, "x": 1})


def test_overrides_apply_last():
    c = load_config(overrides=nested("wing.span_m", 1.0))
    assert c["wing"]["span_m"] == 1.0


@pytest.mark.parametrize("variant", ["baseline", "gate1_recommended"])
def test_stored_calc_values_match_the_models(variant):
    """balance station, bag station, trimmed C_Lmax and piston-face offset are
    marked CALC in the YAML; they must equal what the models compute."""
    stored = load_config(variant=variant)
    calc = sizing.solve_calc_values(copy.deepcopy(stored))
    assert stored["mass"]["cg_target"]["balance_x_m"] == pytest.approx(calc["balance_x_m"], abs=2e-4)
    assert stored["spray"]["bag"]["pos_m"][0] == pytest.approx(calc["bag_x_m"], abs=2e-4)
    assert stored["aero"]["cl_max_trimmed"] == pytest.approx(calc["cl_max_trimmed"], abs=0.011)
    assert stored["roll_loop"]["unit"]["piston_face_offset_m"] == pytest.approx(calc["roll_piston_face_offset_m"], abs=1e-3)


def test_work_order_budget_is_stored_verbatim(cfg):
    wo = cfg["work_order_baseline"]
    assert sum(wo["mass_budget_g"].values()) == 1872  # section 3 of the work order
    assert wo["takeoff_mass_150_kg"] == pytest.approx(1.872)


def test_recommended_variant_equals_the_trade_study_output():
    src = RESULTS_DIR / "s13_trade_study" / "recommended_overlay.yaml"
    if not src.exists():
        pytest.skip("results/s13_trade_study not generated")
    a = yaml.safe_load(src.read_text(encoding="utf-8"))
    b = yaml.safe_load((VARIANT_DIR / "gate1_recommended.yaml").read_text(encoding="utf-8"))
    a.pop("variant_meta"), b.pop("variant_meta")
    assert a == b


def test_no_design_numbers_duplicated_in_scenarios():
    """Scenario modules take their numbers from the YAML: no literal copies of
    the key design values (span, volumes, cap) in the code."""
    forbidden = [r"\b1\.950\b", r"\b1950\b", r"100e-6", r"\b0\.252\b", r"\b1872\b"]
    for path in sorted((ROOT / "sim").rglob("*.py")):
        if "tests" in path.parts:
            continue
        text = "\n".join(ln.split("#")[0] for ln in path.read_text(encoding="utf-8").splitlines())
        text = re.sub(r'"""(.|\n)*?"""', "", text)
        for pat in forbidden:
            assert not re.search(pat, text), f"{path.relative_to(ROOT)} contains a hard-coded design value {pat}"
