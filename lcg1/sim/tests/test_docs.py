"""The generated documents follow the YAML and the stored results (ground rule 2:
single source of truth; no number in the documents without a source), and what
they name — files, YAML keys, script parameters, open items — exists."""
from __future__ import annotations

import importlib.util
import re
import sys

import pytest

from sim.config import RESULTS_DIR, ROOT, load_config

REPORT, MATRIX = "gate3_보고서.md", "verification_matrix.md"


@pytest.fixture(scope="module")
def gate3():
    """tools/make_gate3_report.py as a module (the tools folder is not a package)."""
    spec = importlib.util.spec_from_file_location("lcg1_make_gate3_report", ROOT / "tools" / "make_gate3_report.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


@pytest.fixture(scope="module")
def generated(gate3, tmp_path_factory):
    """The two documents as the generator writes them from the stored results — into a temporary folder."""
    needed = [RESULTS_DIR / "s12_monte_carlo" / "result.json", RESULTS_DIR / "s19_turn_vs_stops" / "result.json",
              RESULTS_DIR / "fc_tests" / "test_report.json", RESULTS_DIR / "lua_in_loop__np_measured" / "turn.csv"]
    if not all(p.exists() for p in needed):
        pytest.skip("scenario results are not present: run the scenarios first (README)")
    out = tmp_path_factory.mktemp("docs")
    saved = gate3.DOCS
    gate3.DOCS = out
    try:
        assert gate3.main() == 0
    finally:
        gate3.DOCS = saved
    return {p.name: p.read_text(encoding="utf-8") for p in out.iterdir()}


@pytest.fixture(scope="module")
def open_items():
    return (ROOT / "docs" / "open_items.md").read_text(encoding="utf-8")


def test_gate3_documents_match_the_stored_results(generated):
    """docs/gate3_보고서.md and docs/verification_matrix.md are exactly what the generator makes of the YAML and
    results/ — nobody edited them by hand and nobody re-ran a scenario without regenerating them."""
    assert set(generated) == {REPORT, MATRIX}
    for name, text in generated.items():
        assert text == (ROOT / "docs" / name).read_text(encoding="utf-8"), f"docs/{name} is stale: run tools/make_gate3_report.py"


def test_gate3_report_has_what_the_gate_asks_for(generated):
    text = generated[REPORT]
    for heading in ("## 2. Gate 2 결정 처리 결과",
                    "## 3. 요구조건 합격/불합격 표",                              # Gate-2 item 5: updated requirement table
                    "## 4. 질량 예산",                                            # items 1-3
                    "## 5. 번지 발사와 동체 착륙",                                # item 4
                    "## 6. 포화 가드의 지속 시간과 운용 한계",                    # item 9
                    "## 8. R-05를 설계로 보장하기",                               # item 10
                    "## 9. 중립점 측정 절차",                                     # item 10 (docs/open_items.md cites this chapter)
                    "## 10. LIQUID_FULL 진입 트림 점검의 허용오차",               # item 11
                    "## 11. 살포",                                                # items 7, 8
                    "## 13. 상태 기계 시험 보고서",                               # work order section 10, Gate 3
                    "## 15. 비행 컨트롤러 보드",                                  # item 13
                    "## 16. 확인하지 못한 API와 동작",                            # work order section 10, Gate 3
                    "## 17. 결정이 필요한 사항",                                  # docs/open_items.md cites this chapter
                    "## 18. 작업지시서와 달라진 점 전체",                         # item 14
                    "## 19. 비행 전에 실물로 재야 하는 값"):                      # item 14
        assert heading in text, heading
    assert "실측값이 아닙니다" in text                                           # ground rule 3
    assert "실행한 적이 없습니다" in text                                        # the script has not run on a board or in SITL
    for rid in [f"R-0{i}" for i in range(1, 10)]:
        assert re.search(rf"^\| {rid} ", text, flags=re.M), f"{rid} is missing from the requirement table"
    for name, doc in generated.items():
        assert not re.search(r"\bnan\b", doc) and "None" not in doc, f"{name} prints a missing value"
        assert "{" not in doc.replace("{run_id}", ""), f"{name} contains an unformatted placeholder"


def test_tables_of_the_report_are_well_formed(generated):
    """Every table row has as many cells as its header, and a table starts after a blank line (else it does not render)."""
    for name, doc in generated.items():
        lines = doc.splitlines()
        for i, ln in enumerate(lines):
            if not re.fullmatch(r"\|(---\|)+", ln):
                continue
            cols = ln.count("|") - 1
            assert lines[i - 1].count("|") - 1 == cols, f"{name}:{i}: header and rule differ"
            assert i < 2 or lines[i - 2].strip() == "", f"{name}:{i}: table does not start after a blank line"
            j = i + 1
            while j < len(lines) and lines[j].startswith("|"):
                cells = len(re.split(r"(?<!\\)\|", lines[j])) - 2
                assert cells == cols, f"{name}:{j + 1}: {cells} cells in a table of {cols} columns: {lines[j][:80]}"
                j += 1


def test_documents_point_at_files_that_exist(generated, open_items):
    """Relative links, and repository paths written as `code`, resolve inside lcg1/."""
    docs = {ROOT / "docs" / name: text for name, text in generated.items()}
    docs[ROOT / "README.md"] = (ROOT / "README.md").read_text(encoding="utf-8")
    docs[ROOT / "docs" / "open_items.md"] = open_items
    for path, text in docs.items():
        for link in re.findall(r"\]\(([^)]+)\)", text):
            if link.startswith("http"):
                continue
            assert (path.parent / link).exists(), f"{path.name}: broken link {link}"
            assert ROOT in (path.parent / link).resolve().parents, f"{path.name}: {link} leaves lcg1/"
        for ref in set(re.findall(r"`((?:fc|tools|results|docs|sim|config)/[^`\s]*)`", text)):
            ref = ref.split("::")[0]
            if "<" in ref or ref.endswith("make_gate2_report.py"):      # a pattern such as results/<scenario>/; a retired tool
                continue
            assert list(ROOT.glob(ref.rstrip("/"))), f"{path.name}: `{ref}` does not exist"


def test_yaml_keys_named_in_the_documents_exist(generated, open_items):
    """A YAML key written as `a.b.c` in the documents is a key of config/lcg1.yaml (`*` = any name, `[]` = list)."""
    cfg = load_config()

    def exists(node, parts) -> bool:
        if not parts:
            return True
        head, rest = parts[0], parts[1:]
        if isinstance(node, list):
            return any(exists(item, parts) for item in node)
        if not isinstance(node, dict):
            return False
        if head == "*":
            return not rest or any(exists(v, rest) for v in node.values())
        if "*" in head:
            pat = re.compile("^" + re.escape(head).replace(r"\*", ".*") + "$")
            return any(pat.match(k) and exists(v, rest) for k, v in node.items())
        head = head.replace("[]", "")
        return head in node and exists(node[head], rest)

    texts = dict(generated)
    texts["open_items.md"] = open_items
    tops = set(cfg) | {"*"}
    for name, text in texts.items():
        for key in set(re.findall(r"`([a-z_*]+(?:\.[A-Za-z0-9_*\[\]]+)+)`", text)):
            parts = key.split(".")
            if parts[0] not in tops or parts[-1] in ("py", "md", "yaml", "csv", "json", "png", "lua", "param", "bin"):
                continue        # a file name or a word that is not a configuration path
            assert exists(cfg, parts), f"docs/{name} names the YAML key {key}, which does not exist"


def test_script_parameters_named_in_the_documents_exist(generated, open_items):
    """`LCG_...`, `LCGR_...`, `LCGP_...`, `LCGT_...` and `SPR_...` names in the documents are parameters of fc/lcg1.lua
    (`LCG_FB_*` = any parameter with that prefix).  The work order's own names that the script does not use are listed."""
    sys.path.insert(0, str(ROOT / "tools"))
    import gen_fc_params as fcgen
    names = {t["prefix"] + q.name for t in fcgen.script_tables(load_config()) for q in t["params"]}
    lua = (ROOT / "fc" / "lcg1.lua").read_text(encoding="utf-8")
    assert all(n.split("_", 1)[1] in lua for n in names)                         # the generator and the script agree
    texts = dict(generated)
    texts["open_items.md"] = open_items
    for name, text in texts.items():
        for word in set(re.findall(r"`((?:LCG[RPT]?|SPR)_[A-Z0-9_*]+)`", text)):
            if word.endswith("*"):
                assert any(n.startswith(word[:-1]) for n in names), f"docs/{name}: no script parameter starts with {word[:-1]}"
            else:
                assert word in names, f"docs/{name} names the script parameter {word}, which fc/lcg1.lua does not have"


def test_open_items_and_questions_cited_by_the_report_exist(generated, open_items):
    text = generated[REPORT]
    listed = set(re.findall(r"^\| ((?:OI|Q)-\d+) ", open_items, flags=re.M))
    for ref in set(re.findall(r"\b((?:OI|Q)-\d+)\b", text)):
        assert ref in listed, f"the report cites {ref}, which docs/open_items.md does not list"
    # every question put to the user at this gate is in chapter 17 of the report, and nothing else is
    sec_a = open_items.split("## A.")[1].split("### ")[0]
    asked = set(re.findall(r"^\| (Q-\d+) ", sec_a, flags=re.M))
    ch17 = text.split("\n## 17.")[1].split("\n## 18.")[0]
    assert set(re.findall(r"\b(Q-\d+)\b", ch17)) == asked
    # chapters that docs/open_items.md points at
    known = {"17": "결정이 필요한 사항", "9": "중립점 측정 절차"}
    cited = set(re.findall(r"`docs/gate3_보고서\.md` (\d+)장", open_items))
    assert cited and cited <= set(known), cited
    for chapter in cited:
        assert re.search(rf"^## {chapter}\. .*{known[chapter]}", text, flags=re.M), f"chapter {chapter} is not '{known[chapter]}'"
    # the open API items of section E are quoted in full
    sec_e = [ln for ln in open_items.split("\n## E.")[1].split("\n## F.")[0].splitlines() if ln.startswith("| OI-")]
    assert sec_e and all(ln in text for ln in sec_e)


def test_gate3_report_states_the_numbers_of_the_results(generated):
    """Spot checks of numbers against the result files they come from (the generator, not hand-typed text)."""
    import json
    text = generated[REPORT]
    s0 = json.loads((RESULTS_DIR / "s00_sizing" / "result.json").read_text())["result"]["checks"]["R-08_mass"]
    assert f"이륙 질량 {1e3 * s0['mass_full_kg']:.0f} g" in text and f"여유 {1e3 * s0['margin_kg']:.1f} g" in text
    fct = json.loads((RESULTS_DIR / "fc_tests" / "test_report.json").read_text())
    assert f"**{fct['passed']}/{fct['total']} 통과**" in text
    s17 = json.loads((RESULTS_DIR / "s17_r05_end_stops" / "result.json").read_text())
    full = s17["full_compliance_up_to"]
    assert f"{full['sample']['airframes']:,}대 표본으로는 {100 * full['sample']['fraction']:.0f} %" in text
    assert f"{full['large_sample']['airframes']:,}대 표본으로는 {100 * full['large_sample']['fraction']:.0f} %" in text
    s14 = json.loads((RESULTS_DIR / "s14_launch_landing" / "result.json").read_text())
    assert s14["launch_marginal"] is False and "레일을 쓰면 아닙니다" in text
    assert s14["other_method_meets_rules"] is False and "손으로 놓는 방식은 설계 규칙을 만족하지 못합니다" in text
