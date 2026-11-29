"""Jinja2 → HTML → (measure/pack in Chromium) → PDF."""
from __future__ import annotations

import logging
import mimetypes
import re
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any

from jinja2 import Environment, FileSystemLoader, select_autoescape
from markupsafe import Markup, escape

from ..config import TEMPLATES_DIR, AppConfig
from ..richtext import inline_html, paragraphs, parse_paragraph, spans_to_html
from ..schemas import (
    ExamDocument, ExamHeader, FigureRef, Instruction, Passage, Question, TableData, TextItem, fmt_points,
)
from .layout import LayoutResult, run_layout

log = logging.getLogger(__name__)

BASE = "http://exam-restyler.local"

PAPERS = {"B4": (257.0, 364.0), "A4": (210.0, 297.0)}


@dataclass
class PaperGeom:
    w: float
    h: float
    k: float

    @property
    def col_w(self) -> float:          # mm
        return (self.w * 0.80 - self.w * 0.025) / 2

    @property
    def col_h(self) -> float:          # mm, pages 2+
        return self.h * (1 - 0.055 - 0.08) - (2 * 0.3528 + 3) * self.k

    @property
    def content_w(self) -> float:      # column minus the question-number indent (≈1.95 em of 10 pt)
        return self.col_w - 6.9 * self.k


def paper_geom(paper: str, cfg: AppConfig) -> PaperGeom:
    w, h = PAPERS.get(paper, PAPERS["B4"])
    k = 1.0 if paper == "B4" else cfg.layout.a4_scale
    return PaperGeom(w, h, k)


# ---------------------------------------------------------------- template helpers

def group_items(items: list) -> list[dict]:
    """Group consecutive figures/tables sharing a group_id; every figure becomes a (1-item) group."""
    out: list[dict] = []
    for idx, it in enumerate(items or []):
        if isinstance(it, TextItem):
            out.append({"kind": "text", "item": it, "index": idx})
        elif isinstance(it, Passage):
            out.append({"kind": "passage", "item": it, "index": idx})
        elif isinstance(it, (FigureRef, TableData)):
            gid = it.group_id
            prev = out[-1] if out else None
            if gid and prev and prev["kind"] == "group" and prev.get("gid") == gid:
                prev["members"].append(it)
            elif isinstance(it, TableData) and not gid:
                out.append({"kind": "table", "item": it, "index": idx})
            else:
                out.append({"kind": "group", "members": [it], "gid": gid, "index": idx})
    return out


def last_text_index(items: list) -> int:
    idx = -1
    for i, it in enumerate(items or []):
        if isinstance(it, TextItem):
            idx = i
    return idx


def rt_filter(text: str | None, pts: Any = None, label: str | None = None) -> Markup:
    """RichText → <p> paragraphs; optional points span appended to the last paragraph,
    optional passage label prefixed to the first."""
    paras = paragraphs(text)
    if not paras and (pts or label):
        paras = [""]
    html_parts = []
    for i, p in enumerate(paras):
        inner = spans_to_html(parse_paragraph(p))
        if i == 0 and label:
            inner = f'<span class="plabel">{escape(label)}</span>' + inner
        if i == len(paras) - 1 and pts:
            inner += '<span class="pts-mark"></span> ' + str(pts)
        html_parts.append(f"<p>{inner}</p>")
    return Markup("".join(html_parts))


def rti_filter(text: str | None) -> Markup:
    return Markup(inline_html(text))


def bogi_label(label: str) -> str:
    label = (label or "").strip()
    return label if label.endswith((".", ")")) else label + "."


def note_html(text: str) -> Markup:
    if ":" in text:
        head, tail = text.split(":", 1)
        return Markup(f"<b>{escape(head.strip())}</b> : {escape(tail.strip())}")
    return Markup(escape(text))


# ---------------------------------------------------------------- figures

@dataclass
class FigureAssets:
    """Resolved figure content for the renderer: fig id → inline SVG markup or a PNG path."""
    svgs: dict[str, str] = field(default_factory=dict)
    pngs: dict[str, str] = field(default_factory=dict)   # id → path relative to job dir


def make_fig_html(geom: PaperGeom, assets: FigureAssets):
    def fig_html(fig: FigureRef, in_choice: bool = False) -> Markup:
        default = {"full": 0.62, "half": 0.45, "third": 0.3}.get(fig.layout_hint, 0.6)
        frac = fig.width_frac if fig.width_frac else default
        w_mm = frac * geom.col_w
        if in_choice:
            w_mm = min(w_mm, geom.content_w * 0.48)
        w_mm = min(w_mm, geom.content_w)
        aspect = fig.aspect or 0.7
        max_h = 0.55 * geom.col_h
        if w_mm * aspect > max_h:
            w_mm = max_h / aspect
        w_mm = max(w_mm, 12 * geom.k)
        art: str
        if fig.id and fig.id in assets.svgs:
            art = assets.svgs[fig.id]
        elif fig.id and fig.id in assets.pngs:
            art = f'<img src="{BASE}/job/{escape(assets.pngs[fig.id])}" alt="">'
        else:
            art = f'<div class="fig-missing">[그림 {escape(fig.id or "?")}]</div>'
        cap = f"<figcaption>{inline_html(fig.caption)}</figcaption>" if fig.caption else ""
        return Markup(
            f'<figure class="fig" data-fig="{escape(fig.id or "")}" style="width:{w_mm:.2f}mm;max-width:100%">'
            f'<div class="fig-art">{art}</div>{cap}</figure>'
        )
    return fig_html


def table_width(t: TableData) -> int:
    return {"full": 100, "half": 48, "third": 31}.get(t.layout_hint, 48)


# ---------------------------------------------------------------- context

def guide_lines(doc: ExamDocument) -> list[str]:
    c = doc.counts
    lines = []
    if c.mc_count:
        lines.append(f"○ 선택형 : (1)번부터 ~ ({c.mc_count})번까지")
    if c.written_count:
        lines.append(f"○ 서답형 : (1)번부터 ~ ({c.written_count})번까지")
    if c.mc_count:
        lines.append(f"● 선택형 배점({fmt_points(c.mc_points)}점)")
    if c.written_count:
        lines.append(f"● 서답형 배점({fmt_points(c.written_points)}점)")
    if c.written_count:
        lines.append("⊠ OMR 답안지에 학번, 성명, 과목을 정확히 기입하고, 서답형 답안은 OMR 답안지에 작성하시오.")
    else:
        lines.append("⊠ OMR 답안지에 학번, 성명, 과목을 정확히 기입하시오.")
    return lines


def answer_context(doc: ExamDocument) -> dict | None:
    mc, written = [], []
    any_ai = False
    for q in doc.questions():
        if q.kind == "mc":
            ans, ai = (q.marked_answer, False) if q.marked_answer else ((q.ai_answer.answer, True) if q.ai_answer else (None, False))
            if ans is None:
                ans = ""
            any_ai |= ai and bool(ans)
            mc.append({"label": str(q.number), "answer": ans, "ai": ai and bool(ans), "points": fmt_points(q.points)})
        else:
            if q.subparts:
                for sp in q.subparts:
                    ans, ai = (sp.marked_answer, False) if sp.marked_answer else ((sp.ai_answer.answer, True) if sp.ai_answer else (None, False))
                    if ans:
                        any_ai |= ai
                        written.append({"label": sp.new_label or sp.label, "answer": ans, "ai": ai, "points": fmt_points(sp.points)})
            ans, ai = (q.marked_answer, False) if q.marked_answer else ((q.ai_answer.answer, True) if q.ai_answer else (None, False))
            if ans:
                any_ai |= ai
                written.append({"label": f"서답형{q.number}", "answer": ans, "ai": ai, "points": fmt_points(q.points)})
    if not any(a["answer"] for a in mc) and not written:
        return None
    chunks = [mc[i:i + 10] for i in range(0, len(mc), 10)]
    return {"mc_chunks": chunks, "written": written, "any_ai": any_ai}


def build_html(doc: ExamDocument, header: ExamHeader, cfg: AppConfig, assets: FigureAssets,
               include_answers: bool = True) -> str:
    geom = paper_geom(header.paper, cfg)
    env = Environment(
        loader=FileSystemLoader(str(TEMPLATES_DIR)),
        autoescape=select_autoescape(["html", "j2"]),
        trim_blocks=False,
        lstrip_blocks=False,
    )
    env.filters["rt"] = rt_filter
    env.filters["rti"] = rti_filter
    env.filters["bogi_label"] = bogi_label
    env.filters["note_html"] = note_html
    subject = header.subject.strip() or (doc.inferred.subject or "").strip()
    grade = header.grade_label
    title2 = " ".join(x for x in [grade, subject] if x)
    period = header.period_label
    date_line = header.exam_date_display + (f" ({period})" if period else "")

    def points_html(p, right: bool = False) -> Markup:
        if p is None:
            return Markup("")
        cls = "pts r" if right else "pts"
        return Markup(f'<span class="{cls}">[{fmt_points(p)}점]</span>')

    def default_lines(n):
        return 4 if n is None else n

    def answer_tail_html(a: dict) -> Markup:
        s = '<span class="ai">*</span>' if a.get("ai") else ""
        if a.get("points"):
            s += f' <span class="pts r">[{escape(a["points"])}점]</span>'
        return Markup(s)

    def qnum_html(label: str) -> Markup:
        return Markup(f'<span class="qnum">{escape(label)}</span>')

    block_ids: dict[int, str] = {}

    tpl = env.get_template("exam.html.j2")
    return tpl.render(
        base=BASE,
        paper={"w": geom.w, "h": geom.h, "k": geom.k},
        school=cfg.school,
        title_line1=f"{header.school_year}학년도 {header.exam_name}".strip(),
        title_line2=title2,
        target_line=header.target_classes,
        date_line=date_line,
        footer_left=header.exam_name,
        footer_center=title2,
        guide_lines=guide_lines(doc),
        items=doc.items,
        answers=answer_context(doc) if include_answers else None,
        group_items=group_items,
        last_text_index=last_text_index,
        fig_html=make_fig_html(geom, assets),
        table_width=table_width,
        points_html=points_html,
        default_lines=default_lines,
        qnum_html=qnum_html,
        answer_tail_html=answer_tail_html,
        Markup=Markup,
        block_ids=block_ids,
    )


# ---------------------------------------------------------------- browser

def launch_browser(pw, cfg: AppConfig):
    kw: dict[str, Any] = {}
    if cfg.render.chromium_executable:
        kw["executable_path"] = cfg.render.chromium_executable
    elif cfg.render.browser_channel:
        kw["channel"] = cfg.render.browser_channel
    return pw.chromium.launch(**kw)


def install_routes(page, html: str, job_dir: Path | None) -> None:
    tdir = TEMPLATES_DIR.resolve()
    jdir = job_dir.resolve() if job_dir else None

    def handler(route):
        url = route.request.url.split("?", 1)[0]
        path = url[len(BASE):]
        if path == "/render/index.html":
            return route.fulfill(status=200, body=html.encode("utf-8"), content_type="text/html; charset=utf-8")
        root, rel = None, None
        if path.startswith("/assets/"):
            root, rel = tdir, path[len("/assets/"):]
        elif path.startswith("/job/") and jdir is not None:
            root, rel = jdir, path[len("/job/"):]
        if root is not None:
            from urllib.parse import unquote
            f = (root / unquote(rel)).resolve()
            if f.is_file() and (f == root or root in f.parents):
                ct = mimetypes.guess_type(f.name)[0] or "application/octet-stream"
                if f.suffix == ".woff2":
                    ct = "font/woff2"
                return route.fulfill(status=200, body=f.read_bytes(), content_type=ct)
        return route.fulfill(status=404, body=b"not found")

    page.route(f"{BASE}/**", handler)


@dataclass
class RenderOutcome:
    pdf: Path
    layout: LayoutResult
    html_path: Path | None


def render_pdf(html: str, paper: str, cfg: AppConfig, out_pdf: Path, job_dir: Path | None = None,
               debug_html: Path | None = None) -> RenderOutcome:
    from playwright.sync_api import sync_playwright

    w, h = PAPERS.get(paper, PAPERS["B4"])
    with sync_playwright() as pw:
        browser = launch_browser(pw, cfg)
        try:
            page = browser.new_page(viewport={"width": 1400, "height": 1000})
            install_routes(page, html, job_dir)
            page.emulate_media(media="print")
            page.goto(f"{BASE}/render/index.html", wait_until="load")
            result = run_layout(page, cfg.layout.column_safety_px)
            if debug_html:
                debug_html.write_text(page.content(), encoding="utf-8")
            out_pdf.parent.mkdir(parents=True, exist_ok=True)
            page.pdf(
                path=str(out_pdf),
                width=f"{w}mm",
                height=f"{h}mm",
                print_background=True,
                margin={"top": "0", "right": "0", "bottom": "0", "left": "0"},
                prefer_css_page_size=True,
            )
        finally:
            browser.close()
    return RenderOutcome(out_pdf, result, debug_html)
