"""Single source of truth (ground rule 2), the variants, consistency of the
stored CALC values and the results-root override."""
from __future__ import annotations

import importlib.util
import re
import shutil

import pytest
import yaml

from sim import report, yamledit
from sim.config import DEFAULT_CONFIG, RESULTS_DIR, RESULTS_ENV, ROOT, VARIANT_DIR, config_hash, deep_merge, get, load_config, \
    nested, results_dir
from sim.mass_model import MassModel


@pytest.fixture(scope="module")
def build_config():
    """tools/build_config.py as a module (the tools folder is not a package)."""
    spec = importlib.util.spec_from_file_location("lcg1_build_config", ROOT / "tools" / "build_config.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def test_baseline_loads_and_is_tagged(cfg):
    assert cfg["meta"]["variant"] == "baseline"
    assert cfg["limits"]["mass_cap_kg"] == pytest.approx(1.950)  # D-02 [FIXED]
    assert cfg["limits"]["elevon_to_liquid_ratio_min"] == pytest.approx(3.0)  # D-09 [FIXED]


def test_baseline_is_the_configuration_approved_at_gate_1(cfg):
    """Gate-1 decision 1: span 1.2 m, cells at 70 % semi-span, roll loop 60 mL, pitch loop 25 mL, SM 8.5 %."""
    assert cfg["wing"]["span_m"] == pytest.approx(1.2)
    assert cfg["roll_loop"]["cells"]["arm_frac"] == pytest.approx(0.70)
    assert cfg["roll_loop"]["displaced_volume_m3"] == pytest.approx(60e-6)
    assert cfg["pitch_loop"]["displaced_volume_m3"] == pytest.approx(25e-6)
    assert cfg["mass"]["cg_target"]["static_margin_nominal"] == pytest.approx(0.085)
    assert 17.0 <= cfg["flight"]["v_ref"] <= 18.0                 # Gate-1 decision 5
    assert cfg["spray"]["tank_min_m3"] == pytest.approx(100e-6)   # decision 2(b): never below 100 mL
    assert cfg["printer"]["build_volume_mm"] == [180, 180, 180]   # decision 9


def test_variant_overlays_are_merged_without_touching_the_baseline(cfg, cfg_r80, cfg_wo):
    for variant, name in ((cfg_r80, "r80"), (cfg_wo, "wo_baseline")):
        assert variant["meta"]["variant"] == name
        assert "variant_meta" not in variant
        assert variant["roll_loop"]["displaced_volume_m3"] != cfg["roll_loop"]["displaced_volume_m3"]
        # keys the overlay does not mention are inherited
        assert variant["roll_loop"]["syringe"] == cfg["roll_loop"]["syringe"]
        assert variant["limits"] == cfg["limits"]
        assert variant["requirements"] == cfg["requirements"]
    assert cfg_r80["roll_loop"]["displaced_volume_m3"] == pytest.approx(80e-6)
    assert cfg_wo["roll_loop"]["displaced_volume_m3"] == pytest.approx(100e-6)
    assert sorted(p.stem for p in VARIANT_DIR.glob("*.yaml")) == ["np_measured", "r80", "wo_baseline"]


def test_fixed_safety_limits_are_not_changed_by_any_variant():
    for path in VARIANT_DIR.glob("*.yaml"):
        overlay = yaml.safe_load(path.read_text(encoding="utf-8"))
        assert "limits" not in overlay, f"{path.name} must not override [FIXED] limits"
        assert "requirements" not in overlay, f"{path.name} must not override requirements"


def test_work_order_record_keeps_the_gate1_starting_point(cfg_wo):
    """``wo_baseline`` is the frozen Gate-1 record: no added launch hardware, no fins, the sizes as written in the work order."""
    assert cfg_wo["spray"]["tank_max_m3"] == pytest.approx(200e-6) and cfg_wo["spray"]["tank_nominal_m3"] == pytest.approx(150e-6)
    assert cfg_wo["spray"]["capacity_rule"] is False and cfg_wo["propulsion"]["thrust_through_cg"] is False
    assert cfg_wo["roll_loop"]["lines"]["id_candidates_m"] == []
    assert not cfg_wo["launch_landing"]["enabled"]
    groups = MassModel(cfg_wo).properties(0, 0, 1.0).group_masses()
    assert groups.get("launch_landing", 0.0) == 0.0 and groups.get("tip_fins", 0.0) == 0.0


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


def test_keys_with_a_code_default_are_written_in_the_yaml(any_cfg):
    """Switches the code reads with ``.get(key, default)`` are spelled out in the single source of truth."""
    assert isinstance(any_cfg["control"]["trim_check"]["enabled"], bool)
    assert isinstance(any_cfg["propulsion"]["thrust_through_cg"], bool)
    assert isinstance(any_cfg["spray"]["capacity_rule"], bool)
    assert any_cfg["control"]["trim_check"]["filter_tau_s"] > 0


# ---------------------------------------------------------------------------
# CALC values
# ---------------------------------------------------------------------------
def test_build_config_is_idempotent(build_config, tmp_path):
    """Running the derivation on the current YAML proposes no change, and writing its result back leaves the
    file byte for byte as it is."""
    cfg = load_config()
    stored, new, calc = build_config.calc_report(cfg)
    assert set(stored) == set(build_config.CALC_PATHS)
    assert new == stored, {k: (stored[k], new[k]) for k in stored if stored[k] != new[k]}
    # a second pass on the updated configuration does not move either (the rule has a fixed point)
    again, newer, _ = build_config.calc_report(cfg)
    assert newer == again == stored
    # the write-back of --apply, on a copy of the file
    copy_path = tmp_path / "lcg1.yaml"
    shutil.copyfile(DEFAULT_CONFIG, copy_path)
    before = copy_path.read_bytes()
    assert yamledit.set_values(copy_path, new) == []
    assert copy_path.read_bytes() == before
    # what the capacity rule reports for the design of record (Gate-1 decision 3)
    cap = calc["spray_capacity"]
    assert cap["feasible"] and cap["margin_at_capacity_kg"] >= cap["required_margin_kg"] - 1e-9


def test_r80_overlay_is_what_build_config_generates(build_config):
    """config/variants/r80.yaml is generated, not edited by hand: regenerating it gives the same overlay."""
    base = load_config()
    overlay, calc = build_config.build_variant(base, "r80")
    on_disk = yaml.safe_load((VARIANT_DIR / "r80.yaml").read_text(encoding="utf-8"))
    assert overlay == on_disk
    # Gate-1 decision 2: within the cap, spray tank not below 100 mL
    cap = calc["spray_capacity"]
    assert calc["tank_max_m3"] >= float(base["spray"]["tank_min_m3"]) - 1e-12
    assert cap["margin_at_capacity_kg"] >= 0.0
    # ... but it does not meet the 75 g margin rule of the Gate-2 decision (Phase-2b rule 1), so R60 stays the baseline
    assert not cap["feasible"] and cap["margin_at_capacity_kg"] < cap["required_margin_kg"]


def test_build_config_tool_runs_from_the_command_line(build_config, capsys, monkeypatch):
    monkeypatch.setattr("sys.argv", ["build_config.py"])
    assert build_config.main() == 0
    out = capsys.readouterr().out
    assert "<-- differs" not in out
    assert "meets the 75 g margin rule" in out
    assert "variant r80" in out and "(within the cap) -> does not meet the 75 g margin rule" in out
    assert "eligible" not in out


def test_work_order_budget_is_stored_verbatim(cfg):
    wo = cfg["work_order_baseline"]
    assert sum(wo["mass_budget_g"].values()) == 1872  # section 3 of the work order
    assert wo["takeoff_mass_150_kg"] == pytest.approx(1.872)


def test_every_mass_group_is_a_budget_line(any_cfg):
    """sizing.budget_table lists the groups of ``mass.budget_lines``; nothing may fall outside that list."""
    lines = any_cfg["mass"]["budget_lines"]
    assert len(lines) == len(set(lines))
    mm = MassModel(any_cfg)
    for state in ((0, 0, 1.0), (1, -1, 0.0)):
        assert set(mm.properties(*state).group_masses()) <= set(lines)
    assert {"line_fill_liquid", "launch_landing", "position_sensors", "tip_fins"} <= set(lines)
    assert "landing_gear" not in lines                      # Gate-2 decision A: the wheeled gear is removed completely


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


def test_obsolete_files_of_earlier_gates_are_gone():
    """The generators of the frozen Gate-1 and Gate-2 reports are in the git history only: the results they read have
    been recomputed since, so running them again would rewrite a record with numbers it never had."""
    for rel in ("config/variants/gate1_recommended.yaml", "tools/adopt_recommended.py", "tools/make_gate1_report.py",
                "tools/balance_writeback.py", "tools/make_gate2_report.py"):
        assert not (ROOT / rel).exists(), rel
    for path in list((ROOT / "sim").rglob("*.py")) + list((ROOT / "tools").glob("*.py")):
        if "tests" in path.parts:
            continue
        text = path.read_text(encoding="utf-8")
        for word in ("gate1_recommended", "adopt_recommended", "make_gate1_report", "balance_writeback", "make_gate2_report"):
            assert word not in text, f"{path.relative_to(ROOT)} still refers to {word}"


# ---------------------------------------------------------------------------
# results root
# ---------------------------------------------------------------------------
def test_results_root_default_and_override(monkeypatch, tmp_path):
    monkeypatch.delenv(RESULTS_ENV, raising=False)
    assert results_dir() == RESULTS_DIR == ROOT / "results"
    monkeypatch.setenv(RESULTS_ENV, str(tmp_path / "out"))
    assert results_dir() == tmp_path / "out"
    d = report.scenario_dir("s99_demo", {"meta": {"variant": "baseline"}})
    assert d == tmp_path / "out" / "s99_demo" and d.is_dir()
    assert report.scenario_dir("s99_demo", {"meta": {"variant": "r80"}}) == tmp_path / "out" / "s99_demo__r80"


def test_the_test_session_does_not_write_into_the_project_results(_results_root):
    """conftest redirects the results root for the whole session (scenario runs in the tests go to a temp folder)."""
    assert results_dir() != RESULTS_DIR
    assert ROOT not in results_dir().parents


def test_reference_speed_hook_reads_the_monte_carlo_selection(build_config, tmp_path, monkeypatch):
    """Gate-1 decision 5: tools/build_config.py adopts the reference speed that S12 selected.  Gate-2 decision C: the
    user confirmed 17.5 m/s, so while ``flight.v_ref_confirmed`` is set the selection is no longer adopted."""
    import copy
    import json

    monkeypatch.setenv(RESULTS_ENV, str(tmp_path))
    assert build_config.selected_v_ref() is None and build_config.selected_v_ref("r80") is None
    base = load_config()
    v_base = float(base["flight"]["v_ref"])
    assert base["flight"]["v_ref_confirmed"] is True and v_base == pytest.approx(17.5)

    def write(folder, **content):
        (tmp_path / folder).mkdir(exist_ok=True)
        (tmp_path / folder / "selection.json").write_text(json.dumps(content), encoding="utf-8")

    # confirmed speed: an S12 selection changes nothing, for the baseline and for a variant
    write("s12_monte_carlo", v_ref_selected=v_base - 0.5, a_candidate_qualifies=True)
    write("s12_monte_carlo__r80", v_ref_selected=v_base + 0.5, a_candidate_qualifies=True)
    assert build_config.selected_v_ref() is None and build_config.selected_v_ref("r80") is None
    overlay, _ = build_config.build_variant(base, "r80")
    assert "flight" not in overlay

    # not confirmed (the state before Gate 2): the selection is adopted
    open_cfg = copy.deepcopy(base)
    open_cfg["flight"]["v_ref_confirmed"] = False
    monkeypatch.setattr(build_config, "load_config", lambda *a, **k: open_cfg)
    assert build_config.selected_v_ref() == pytest.approx(v_base - 0.5)
    assert build_config.selected_v_ref("r80") == pytest.approx(v_base + 0.5)
    overlay, _ = build_config.build_variant(base, "r80")
    assert overlay["flight"] == {"v_ref": pytest.approx(v_base + 0.5)}
    assert float(base["flight"]["v_ref"]) == pytest.approx(v_base)
    # no candidate qualified, or the result says the user confirmed the speed: nothing is adopted
    write("s12_monte_carlo__r80", v_ref_selected=v_base + 0.5, a_candidate_qualifies=False)
    assert build_config.selected_v_ref("r80") is None
    write("s12_monte_carlo", v_ref_selected=v_base - 0.5, a_candidate_qualifies=True, confirmed_by_user=True)
    assert build_config.selected_v_ref() is None
