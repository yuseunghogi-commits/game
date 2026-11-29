"""Renderer tests (need Playwright Chromium): page totals in the footer, answer page, A4 option."""
import re

import pytest

from app.pipeline.merge import merge_pages
from app.pipeline.render import build_html, render_pdf
from app.schemas import ExamHeader
from app.tools.render_fixture import fixture_assets, load_fixture_pages
from tests.conftest import FIXTURES, need_browser

pytestmark = pytest.mark.browser


def _render(cfg, tmp_path, paper="B4", answers=True):
    need_browser()
    doc = merge_pages(load_fixture_pages(FIXTURES / "physics"))
    assets = fixture_assets(doc, FIXTURES / "physics")
    header = ExamHeader(subject="물리학", exam_date="2025-12-10", paper=paper)
    html = build_html(doc, header, cfg, assets, include_answers=answers)
    out = tmp_path / f"out_{paper}.pdf"
    res = render_pdf(html, paper, cfg, out)
    return doc, res, out


def _page_texts(pdf):
    import pymupdf
    with pymupdf.open(pdf) as d:
        return [p.get_text() for p in d], [(p.rect.width, p.rect.height) for p in d]


def test_footer_totals_exclude_answer_page(cfg, tmp_path):
    doc, res, out = _render(cfg, tmp_path)
    texts, sizes = _page_texts(out)
    n = res.layout.n_pages
    assert res.layout.n_answer_pages == 1 and len(texts) == n + 1
    for i in range(n):
        assert f"[{i + 1}/{n}]" in texts[i].replace(" ", "")
    assert "[정답표]" in texts[-1].replace(" ", "") and "정답표" in texts[-1]
    # B4 in points
    assert abs(sizes[0][0] - 257 / 25.4 * 72) < 2 and abs(sizes[0][1] - 364 / 25.4 * 72) < 2
    assert not res.layout.overflow


def test_cover_block_counts_and_text(cfg, tmp_path):
    doc, res, out = _render(cfg, tmp_path, answers=False)
    texts, _ = _page_texts(out)
    first = re.sub(r"\s+", "", texts[0])
    assert "2025학년도2학기2차고사" in first and "1학년물리학" in first
    assert f"선택형:(1)번부터~({doc.counts.mc_count})번까지" in first
    assert "서답형배점(13점)" in first
    allt = re.sub(r"\s+", "", "".join(texts))
    # verbatim text of a stem and an emphasised word survive the round trip
    assert "관성으로설명할수없는것은?" in allt
    assert "확인사항" in allt
    assert res.layout.n_answer_pages == 0


def test_a4_option(cfg, tmp_path):
    _, res, out = _render(cfg, tmp_path, paper="A4", answers=False)
    _, sizes = _page_texts(out)
    assert abs(sizes[0][0] - 210 / 25.4 * 72) < 2 and abs(sizes[0][1] - 297 / 25.4 * 72) < 2
    assert not res.layout.overflow
