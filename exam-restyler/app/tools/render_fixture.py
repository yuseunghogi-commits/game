"""Render the hand-written fixture (tests/fixtures/<name>) straight to PDF — no Claude involved.

    python -m app.tools.render_fixture physics --paper B4 --out out/fixture.pdf --png

Used to perfect the template before AI extraction is wired, and by the visual tests.
"""
from __future__ import annotations

import argparse
import json
from pathlib import Path

from ..config import ROOT_DIR, load_config
from ..schemas import ExamHeader, ExtractedPage


def load_fixture_pages(fixture_dir: Path) -> list[ExtractedPage]:
    pages = []
    for i, f in enumerate(sorted(fixture_dir.glob("page*.json")), 1):
        data = json.loads(f.read_text(encoding="utf-8"))
        data.setdefault("page_index", i)
        data.setdefault("source_file", "fixture.pdf")
        pages.append(ExtractedPage.model_validate(data))
    return pages


def fixture_assets(doc, fixture_dir: Path):
    """Assign figure ids in document order and attach the fixture SVGs in the same order."""
    from ..pipeline.render import FigureAssets
    from ..pipeline.svgtools import inline_svg, sanitize_svg, viewbox_aspect

    order = json.loads((fixture_dir / "figures.json").read_text(encoding="utf-8"))
    assets = FigureAssets()
    for n, (_, fig) in enumerate(doc.all_figures(), 1):
        fig.id = f"f{n:03d}"
        if n - 1 < len(order):
            svg = sanitize_svg((fixture_dir / order[n - 1]).read_text(encoding="utf-8"))
            assets.svgs[fig.id] = inline_svg(svg, fig.id)
            fig.aspect = viewbox_aspect(svg)
            fig.render = "svg"
        # fixture pages are two-column B4-like: a column is ~0.39 of the page width
        x0, _, x1, _ = fig.bbox
        fig.width_frac = min(1.0, (x1 - x0) / 1000 / 0.39)
    return assets


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("name", nargs="?", default="physics")
    ap.add_argument("--paper", default="B4", choices=["B4", "A4"])
    ap.add_argument("--out", default=str(ROOT_DIR / "jobs" / "_fixture" / "fixture.pdf"))
    ap.add_argument("--png", action="store_true", help="also rasterise pages to PNG next to the PDF")
    ap.add_argument("--no-answers", action="store_true")
    args = ap.parse_args()

    from ..pipeline.merge import merge_pages
    from ..pipeline.render import build_html, render_pdf

    cfg = load_config()
    fdir = ROOT_DIR / "tests" / "fixtures" / args.name
    doc = merge_pages(load_fixture_pages(fdir))
    assets = fixture_assets(doc, fdir)
    header = ExamHeader(school_year="2025", exam_name="2학기 2차 고사", grade="1", subject="",
                        target_classes="1학년 1~8반", exam_date="2025-12-10", period="1", paper=args.paper)
    html = build_html(doc, header, cfg, assets, include_answers=not args.no_answers)
    out = Path(args.out)
    out.parent.mkdir(parents=True, exist_ok=True)
    res = render_pdf(html, args.paper, cfg, out, debug_html=out.with_suffix(".html"))
    print(f"pages: {res.layout.n_pages} (+{res.layout.n_answer_pages} answer)  choices: {res.layout.choice_layouts}")
    for w in res.layout.warnings + doc.warnings:
        print("WARN", w)
    if res.layout.math_errors:
        print("MATH", res.layout.math_errors)
    if args.png:
        import pymupdf as fitz
        with fitz.open(out) as pdf:
            for i, pg in enumerate(pdf, 1):
                pg.get_pixmap(dpi=110).save(str(out.with_name(f"{out.stem}_p{i}.png")))
    print(out)


if __name__ == "__main__":
    main()
