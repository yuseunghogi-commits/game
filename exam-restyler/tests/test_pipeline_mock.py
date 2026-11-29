"""Whole pipeline with a fake `claude` (fixtures) — runs in CI without the CLI.

Input: the hand-written fixture rendered to a PDF (so the ingest step has real pages to crop).
"""
import json

import pytest

from app.jobs import JobManager
from app.pipeline.merge import merge_pages
from app.pipeline.render import build_html, render_pdf
from app.schemas import ExamHeader
from app.tools.render_fixture import fixture_assets, load_fixture_pages
from tests.conftest import FIXTURES, FakeRunner, need_browser

pytestmark = pytest.mark.browser


@pytest.fixture(scope="module")
def source_pdf(tmp_path_factory):
    need_browser()
    from app.config import load_config
    cfg = load_config()
    doc = merge_pages(load_fixture_pages(FIXTURES / "physics"))
    html = build_html(doc, ExamHeader(subject="물리학", exam_date="2025-12-10"), cfg,
                      fixture_assets(doc, FIXTURES / "physics"), include_answers=True)
    out = tmp_path_factory.mktemp("src") / "source.pdf"
    render_pdf(html, "B4", cfg, out)
    return out


def _run(cfg, source_pdf, runner, header=None, pages=3):
    import pymupdf
    # the fixture has 3 JSON pages (2 exam pages + answer key); feed the first `pages` PDF pages
    src = pymupdf.open(source_pdf)
    sub = pymupdf.open()
    sub.insert_pdf(src, from_page=0, to_page=pages - 1)
    data = sub.tobytes()
    mgr = JobManager(cfg, runner, start_workers=False)
    job = mgr.create(header or ExamHeader(exam_date="2025-12-10"), [("물리.pdf", data)])
    mgr.execute(job, "full")
    return mgr, job


def test_full_pipeline_with_fake_claude(cfg, source_pdf):
    runner = FakeRunner(cfg, mismatch={"f004"}, fail_first={"p2 문제 추출"})
    mgr, job = _run(cfg, source_pdf, runner)
    assert job.status == "done", job.error
    rep = json.loads((job.dir / "report.json").read_text(encoding="utf-8"))
    # counts from fixture: 8 선택형 + 2 서답형
    assert rep["counts"]["mc_count"] == 8 and rep["counts"]["written_count"] == 2
    figs = {f["id"]: f for f in rep["figures"]}
    assert len(figs) == 12
    assert figs["f004"]["status"] == "png_fallback" and figs["f004"]["rounds"] == cfg.figures.max_revisions
    assert all(f["status"] == "svg_verified" for k, f in figs.items() if k != "f004")
    assert (job.dir / "crops" / "f004_clean.png").exists()
    # repair loop was used for page 2, answers came from the answer-key page
    assert "p2 문제 추출 (수정 1)" in runner.calls
    assert {a["label"]: a["answer"] for a in rep["answers"]}["1"] == "③"
    assert rep["uncertain"] and rep["uncertain"][0]["char"] == "2"
    # subject inferred from the pages, PDF + QA images written
    assert job.inferred_subject == "물리학"
    assert (job.dir / "out.pdf").exists() and list((job.dir / "qa").glob("compare_p*.png"))
    log_lines = (job.dir / "claude_log.jsonl").read_text(encoding="utf-8").strip().splitlines()
    assert len(log_lines) == rep["stats"]["claude_calls"]

    # re-render only: no new Claude calls, header change is applied
    n_calls = len(runner.calls)
    job.header = ExamHeader(subject="물리학Ⅰ", exam_date="2025-12-11", paper="A4")
    mgr.execute(job, "render")
    assert job.status == "done" and len(runner.calls) == n_calls
    import pymupdf
    with pymupdf.open(job.dir / "out.pdf") as d:
        assert abs(d[0].rect.width - 210 / 25.4 * 72) < 2
        assert "물리학Ⅰ" in d[0].get_text()


def test_resume_uses_cache(cfg, source_pdf):
    runner = FakeRunner(cfg)
    mgr, job = _run(cfg, source_pdf, runner, pages=2)
    assert job.status == "done"
    n = len(runner.calls)
    mgr.execute(job, "full")          # everything cached → no new calls
    assert job.status == "done" and len(runner.calls) == n


def test_ai_solve_marks_estimates(cfg, source_pdf):
    runner = FakeRunner(cfg)
    mgr, job = _run(cfg, source_pdf, runner, header=ExamHeader(ai_solve=True), pages=2)
    assert job.status == "done", job.error
    rep = json.loads((job.dir / "report.json").read_text(encoding="utf-8"))
    assert rep["answers"] and all(a["source"] == "ai" for a in rep["answers"])
    import pymupdf
    with pymupdf.open(job.dir / "out.pdf") as d:
        last = d[-1].get_text()
    assert "AI가 풀어 추정한 정답" in last and "③" in last


def test_rate_limit_is_waited_out(cfg, source_pdf):
    runner = FakeRunner(cfg, rate_limit_once=True)
    _, job = _run(cfg, source_pdf, runner, pages=1)
    assert job.status == "done"
    assert any(e["type"] == "wait" for e in job.events)
