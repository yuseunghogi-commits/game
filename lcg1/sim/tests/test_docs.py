"""The generated documents follow the YAML and the stored results (ground rule 2:
single source of truth; no number in the documents without a source)."""
from __future__ import annotations

import importlib.util
import re

import pytest

from sim.config import RESULTS_DIR, ROOT, load_config


@pytest.fixture(scope="module")
def gate2():
    """tools/make_gate2_report.py as a module (the tools folder is not a package)."""
    spec = importlib.util.spec_from_file_location("lcg1_make_gate2_report", ROOT / "tools" / "make_gate2_report.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


@pytest.fixture(scope="module")
def generated(gate2, tmp_path_factory):
    """The two documents as the generator writes them from the stored results — into a temporary folder."""
    if not (RESULTS_DIR / "s12_monte_carlo" / "result.json").exists():
        pytest.skip("scenario results are not present: run the scenarios first (README)")
    out = tmp_path_factory.mktemp("docs")
    saved = gate2.DOCS
    gate2.DOCS = out
    try:
        assert gate2.main() == 0
    finally:
        gate2.DOCS = saved
    return {p.name: p.read_text(encoding="utf-8") for p in out.iterdir()}


def test_gate2_documents_match_the_stored_results(generated):
    """docs/gate2_보고서.md and docs/verification_matrix.md are exactly what the generator makes of the YAML and
    results/ — nobody edited them by hand and nobody re-ran a scenario without regenerating them."""
    assert set(generated) == {"gate2_보고서.md", "verification_matrix.md"}
    for name, text in generated.items():
        assert text == (ROOT / "docs" / name).read_text(encoding="utf-8"), f"docs/{name} is stale: run tools/make_gate2_report.py"


def test_gate2_report_has_the_sections_the_gate1_decision_asked_for(generated):
    text = generated["gate2_보고서.md"]
    for heading in ("## 3. 요구조건 합격/불합격 표", "## 4. 몬테카를로",          # work order section 10, Gate 2
                    "## 5. R60과 R80 비교",                                      # decision 11 (a)
                    "## 6. 질량 예산 — 착륙장치 포함",                           # decision 11 (b)
                    "## 13. 작업지시서와 달라진 점 전체",                        # decision 11 (c)
                    "## 14. 비행 전에 실물로 재야 하는 값"):                     # decision 11 (d)
        assert heading in text, heading
    assert "실측값이 아닙니다" in text                                           # ground rule 3
    for rid in [f"R-0{i}" for i in range(1, 10)]:
        assert re.search(rf"^\| {rid} ", text, flags=re.M), f"{rid} is missing from the requirement table"
    assert "nan" not in text.lower().replace("finance", "") and "None" not in text


def test_documents_point_at_files_that_exist(generated):
    """Relative links and the image files of the Gate-2 documents and the README resolve inside lcg1/."""
    docs = {ROOT / "docs" / name: text for name, text in generated.items()}
    docs[ROOT / "README.md"] = (ROOT / "README.md").read_text(encoding="utf-8")
    docs[ROOT / "docs" / "open_items.md"] = (ROOT / "docs" / "open_items.md").read_text(encoding="utf-8")
    for path, text in docs.items():
        for link in re.findall(r"\]\(([^)]+)\)", text):
            if link.startswith("http"):
                continue
            assert (path.parent / link).exists(), f"{path.name}: broken link {link}"
            assert ROOT in (path.parent / link).resolve().parents, f"{path.name}: {link} leaves lcg1/"


def test_yaml_keys_named_in_the_documents_exist(generated):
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
    texts["open_items.md"] = (ROOT / "docs" / "open_items.md").read_text(encoding="utf-8")
    tops = set(cfg) | {"*"}
    for name, text in texts.items():
        for key in set(re.findall(r"`([a-z_*]+(?:\.[A-Za-z0-9_*\[\]]+)+)`", text)):
            parts = key.split(".")
            if parts[0] not in tops or parts[-1] in ("py", "md", "yaml", "csv", "json", "png"):
                continue        # a file name or a word that is not a configuration path
            assert exists(cfg, parts), f"docs/{name} names the YAML key {key}, which does not exist"
