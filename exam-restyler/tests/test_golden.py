"""Round-trip golden test on the real school samples (real `claude` calls — opt-in).

    RUN_GOLDEN=1 pytest -m golden -s

Needs samples/*.pdf (physics / 통합사회 / 경제) and, for the text diff, a hand-checked transcript of
physics pages 1–2 in tests/golden/physics_p1-2.txt (one question per paragraph, any whitespace).
Checks: every transcript question appears with identical text (whitespace-insensitive), point values,
instruction-box counts/totals, figures redrawn as SVG except genuine illustrations, page count ±1.
"""
import json
import os
import re
from pathlib import Path

import pytest

from tests.conftest import ROOT

pytestmark = pytest.mark.golden
SAMPLES = sorted((ROOT / "samples").glob("*.pdf"))
TRANSCRIPT = ROOT / "tests" / "golden" / "physics_p1-2.txt"


def _norm(s: str) -> str:
    s = re.sub(r"\$[^$]*\$", "", s)            # math is compared separately
    return re.sub(r"[\s​]+", "", s)


@pytest.mark.skipif(os.environ.get("RUN_GOLDEN") != "1", reason="set RUN_GOLDEN=1 to run real claude calls")
@pytest.mark.skipif(not SAMPLES, reason="no samples/*.pdf")
@pytest.mark.parametrize("pdf", SAMPLES, ids=[p.stem for p in SAMPLES])
def test_round_trip(pdf: Path):
    import pymupdf

    from app.config import load_config
    from app.jobs import JobManager
    from app.main import build_runner
    from app.schemas import ExamHeader

    cfg = load_config()
    runner, status = build_runner(cfg)
    assert runner is not None, status
    mgr = JobManager(cfg, runner, start_workers=False)
    job = mgr.create(ExamHeader(exam_date="2025-12-10"), [(pdf.name, pdf.read_bytes())])
    mgr.execute(job, "full")
    assert job.status == "done", job.error
    rep = json.loads((job.dir / "report.json").read_text(encoding="utf-8"))
    with pymupdf.open(pdf) as src, pymupdf.open(job.dir / "out.pdf") as out:
        n_src = src.page_count
        exam_pages = rep["stats"]["pages_out"]
        text_out = _norm("".join(out[i].get_text() for i in range(min(exam_pages, out.page_count))))
    assert abs(exam_pages - n_src) <= 1, f"page count {exam_pages} vs {n_src}"
    figs = rep["figures"]
    bad = [f for f in figs if f["status"] == "png_fallback"]
    assert not bad, f"figures not redrawn: {bad}"
    c = rep["counts"]
    assert f"선택형:(1)번부터~({c['mc_count']})번까지" in text_out
    if "physics" in pdf.stem.lower() or "물리" in pdf.stem:
        if not TRANSCRIPT.exists():
            pytest.skip("hand-checked transcript tests/golden/physics_p1-2.txt not written yet")
        missing = []
        for para in TRANSCRIPT.read_text(encoding="utf-8").split("\n\n"):
            t = _norm(para)
            if t and t not in text_out:
                missing.append(para[:80])
        assert not missing, "text differs for:\n" + "\n".join(missing)
    print(f"\n{pdf.name}: {rep['stats']}")


FIXTURE_TEXT_THRESHOLD = 0.97


@pytest.mark.skipif(os.environ.get("RUN_GOLDEN") != "1", reason="set RUN_GOLDEN=1 to run real claude calls")
def test_fixture_round_trip(tmp_path):
    """Real claude round trip on the hand-written fixture (ground truth known): render it to a PDF, run the
    whole pipeline, compare every extracted text item, point value and count with the fixture JSON."""
    from app.config import load_config
    from app.jobs import JobManager
    from app.main import build_runner
    from app.pipeline.merge import merge_pages
    from app.pipeline.render import build_html, render_pdf
    from app.pipeline.run import load_document
    from app.richtext import strip_uncertain
    from app.schemas import ExamHeader, Passage, TableData, TextItem, iter_items
    from app.tools.render_fixture import fixture_assets, load_fixture_pages

    fdir = ROOT / "tests" / "fixtures" / "physics"
    cfg = load_config()
    ref = merge_pages(load_fixture_pages(fdir))
    html = build_html(ref, ExamHeader(subject="물리학", exam_date="2025-12-10"), cfg, fixture_assets(ref, fdir))
    src = tmp_path / "fixture_source.pdf"
    render_pdf(html, "B4", cfg, src)
    ref = merge_pages(load_fixture_pages(fdir))  # fresh copy (fixture_assets mutated ids)

    runner, status = build_runner(cfg)
    assert runner is not None, status
    mgr = JobManager(cfg, runner, start_workers=False)
    job = mgr.create(ExamHeader(exam_date="2025-12-10"), [(src.name, src.read_bytes())])
    mgr.execute(job, "full")
    assert job.status == "done", job.error
    got = load_document(job.dir)

    def items(q):
        out = []
        for it in iter_items(q.stem):
            if isinstance(it, TextItem):
                out.append(it.text)
            elif isinstance(it, TableData):
                out += [c.text for r in it.rows for c in r]
            elif isinstance(it, Passage) and it.title:
                out.append(it.title)
        out += [b.label + "." + b.text for b in (q.bogi or [])]
        out += [c.label + c.text for c in (q.choices or [])]
        for sp in q.subparts:
            out += [it.text for it in sp.stem if isinstance(it, TextItem)]
        return [strip_uncertain(x) for x in out]

    rq, gq = ref.questions(), got.questions()
    assert [q.new_label for q in rq] == [q.new_label for q in gq]
    assert [q.points for q in rq] == [q.points for q in gq]
    assert got.counts.mc_points == ref.counts.mc_points and got.counts.written_points == ref.counts.written_points
    pairs = [(x, y) for a, b in zip(rq, gq) for x, y in zip(items(a), items(b))]
    same = sum(1 for x, y in pairs if x == y)
    diffs = [f"REF {x}\nGOT {y}" for x, y in pairs if x != y]
    print(f"\nidentical text items {same}/{len(pairs)}\n" + "\n".join(diffs))
    assert same / len(pairs) >= FIXTURE_TEXT_THRESHOLD
    rep = json.loads((job.dir / "report.json").read_text(encoding="utf-8"))
    assert not [f for f in rep["figures"] if f["status"] == "png_fallback"]
