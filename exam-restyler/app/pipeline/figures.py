"""Figure crop → SVG redraw (+ verification loop) or cleaned PNG fallback."""
from __future__ import annotations

import json
import logging
import queue
import threading
import time
from concurrent.futures import Future, ThreadPoolExecutor
from concurrent.futures import TimeoutError as FutureTimeout
from dataclasses import dataclass
from pathlib import Path
from typing import Callable

import cv2
import numpy as np
from PIL import Image, ImageFilter, ImageOps

from ..config import AppConfig
from ..richtext import strip_uncertain, to_plain
from ..schemas import ExamDocument, FigureRef, FigureReport, Question, SvgVerdict, TextItem
from .claude_runner import ClaudeCall, ClaudeError, ClaudeRunner, CallStats, extract_json
from .ingest import PageInfo, fit_vision
from .prompts import render_prompt
from .render import BASE, FigureAssets, install_routes, launch_browser
from .svgtools import SvgError, extract_svg, inline_svg, sanitize_svg, viewbox_aspect

log = logging.getLogger(__name__)


# ---------------------------------------------------------------- crop geometry

def bbox_to_px(bbox: list[float], width: int, height: int) -> list[int]:
    x0, y0, x1, y1 = bbox
    return [int(x0 / 1000 * width), int(y0 / 1000 * height), int(np.ceil(x1 / 1000 * width)), int(np.ceil(y1 / 1000 * height))]


def refine_bbox(gray: np.ndarray, box: list[int]) -> list[int]:
    """Grow a model-estimated box so it includes ink that the box cuts through (labels, ticks).

    Components (after a small dilation that merges glyphs) are added when at least half of their
    area lies inside the box, or when they are small and touch it. Wide text lines that the box only
    grazes are left out.
    """
    H, W = gray.shape
    x0, y0, x1, y1 = box
    mx, my = int(0.04 * W), int(0.03 * H)
    X0, Y0, X1, Y1 = max(0, x0 - mx), max(0, y0 - my), min(W, x1 + mx), min(H, y1 + my)
    win = (gray[Y0:Y1, X0:X1] < 170).astype(np.uint8)
    if win.size == 0 or win.sum() == 0:
        return box
    k = max(3, int(0.004 * W))
    dil = cv2.dilate(win, np.ones((k, k), np.uint8))
    n, _, stats, _ = cv2.connectedComponentsWithStats(dil, connectivity=8)
    ix0, iy0, ix1, iy1 = x0 - X0, y0 - Y0, x1 - X0, y1 - Y0
    nx0, ny0, nx1, ny1 = ix0, iy0, ix1, iy1
    small = 0.0015 * W * H
    for i in range(1, n):
        sx, sy, sw, sh, _area = stats[i]
        ox = max(0, min(sx + sw, ix1) - max(sx, ix0))
        oy = max(0, min(sy + sh, iy1) - max(sy, iy0))
        inter = ox * oy
        if inter == 0:
            continue
        if inter / float(sw * sh) >= 0.5 or sw * sh <= small:
            nx0, ny0 = min(nx0, sx), min(ny0, sy)
            nx1, ny1 = max(nx1, sx + sw), max(ny1, sy + sh)
    return [int(nx0 + X0), int(ny0 + Y0), int(nx1 + X0), int(ny1 + Y0)]


def pad_box(box: list[int], pad: float, W: int, H: int) -> list[int]:
    x0, y0, x1, y1 = box
    px = max(8, int((x1 - x0) * pad))
    py = max(8, int((y1 - y0) * pad))
    return [int(max(0, x0 - px)), int(max(0, y0 - py)), int(min(W, x1 + px)), int(min(H, y1 + py))]


def width_fraction(box_px: list[int], page: PageInfo) -> float:
    w = box_px[2] - box_px[0]
    if page.two_columns:
        frac = w / max(1.0, page.source_column_width())
    else:
        frac = 1.6 * w / max(1.0, page.text_right - page.text_left)
    return float(min(1.0, max(0.18, frac)))


def clean_png(rgb: Image.Image) -> Image.Image:
    """Fallback raster: grayscale, background whitening, unsharp mask, ×2 Lanczos."""
    g = np.asarray(ImageOps.grayscale(rgb)).astype(np.float32)
    k = max(15, (min(g.shape) // 10) | 1)
    bg = cv2.morphologyEx(g, cv2.MORPH_CLOSE, cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (k, k)))
    bg = cv2.GaussianBlur(bg, (0, 0), k / 4)
    norm = np.clip(g / np.maximum(bg, 1) * 255.0, 0, 255)
    lo, hi = np.percentile(norm, [1, 99.5])
    if hi - lo > 30:
        norm = np.clip((norm - lo) * 255.0 / (hi - lo), 0, 255)
    img = Image.fromarray(norm.astype(np.uint8))
    img = img.filter(ImageFilter.UnsharpMask(radius=2, percent=120, threshold=3))
    return img.resize((img.width * 2, img.height * 2), Image.LANCZOS)


# ---------------------------------------------------------------- SVG rasteriser (one browser thread)

class RasterService:
    """Playwright's sync API is single-thread; worker threads submit jobs to this one."""

    def __init__(self, cfg: AppConfig):
        self.cfg = cfg
        self.q: queue.Queue = queue.Queue()
        self.thread = threading.Thread(target=self._run, name="svg-raster", daemon=True)
        self.started = False
        self.failed: BaseException | None = None
        self._start_lock = threading.Lock()

    def _run(self) -> None:
        try:
            try:
                self._serve()
            except Exception:  # noqa: BLE001 — one relaunch (transient Chromium start failures)
                log.warning("SVG rasteriser failed, relaunching once", exc_info=True)
                self._serve()
        except BaseException as e:  # noqa: BLE001 — surface launch errors to every waiting caller
            log.exception("SVG rasteriser stopped")
            self.failed = e
            while True:
                try:
                    item = self.q.get_nowait()
                except queue.Empty:
                    break
                if item is not None:
                    item[3].set_exception(RuntimeError(f"SVG 렌더러를 시작할 수 없습니다: {e}"))

    def _serve(self) -> None:
        from playwright.sync_api import sync_playwright
        with sync_playwright() as pw:
            browser = launch_browser(pw, self.cfg)
            page = browser.new_page(viewport={"width": 1600, "height": 1200})
            install_routes(page, "", None)
            while True:
                item = self.q.get()
                if item is None:
                    break
                svg, width_px, out_png, fut = item
                try:
                    html = (
                        "<!doctype html><html><head><meta charset='utf-8'>"
                        f"<link rel='stylesheet' href='{BASE}/assets/fonts/fonts.css'>"
                        f"<link rel='stylesheet' href='{BASE}/assets/katex/katex.min.css'>"
                        "<style>html,body{margin:0;background:#fff}"
                        f"#f{{width:{width_px}px;padding:6px;font-family:'Noto Sans KR';background:#fff}}"
                        "#f svg{display:block;width:100%;height:auto}</style></head>"
                        f"<body><div id='f'>{svg}</div></body></html>"
                    )
                    page.set_content(html, wait_until="load")
                    page.evaluate("document.fonts.ready")
                    page.wait_for_timeout(50)
                    page.evaluate("document.fonts.ready")
                    page.locator("#f").screenshot(path=str(out_png))
                    fut.set_result(out_png)
                except Exception as e:  # noqa: BLE001
                    fut.set_exception(e)
            browser.close()

    def rasterize(self, svg: str, width_px: int, out_png: Path, timeout: float = 120) -> Path:
        with self._start_lock:
            if not self.started:
                self.thread.start()
                self.started = True
        if self.failed is not None:
            raise RuntimeError(f"SVG 렌더러를 시작할 수 없습니다: {self.failed}")
        fut: Future = Future()
        self.q.put((svg, width_px, out_png, fut))
        deadline = time.monotonic() + timeout
        while True:
            try:
                return fut.result(timeout=1.0)
            except FutureTimeout:
                if self.failed is not None or not self.thread.is_alive():
                    raise RuntimeError(f"SVG 렌더러가 중단되었습니다: {self.failed}") from None
                if time.monotonic() > deadline:
                    raise

    def close(self) -> None:
        if self.started:
            self.q.put(None)
            self.thread.join(timeout=30)


# ---------------------------------------------------------------- main stage

@dataclass
class FigureJob:
    fig: FigureRef
    owner: str
    context: str
    page: PageInfo


def question_context(q) -> str:
    if not isinstance(q, Question):
        return ""
    parts = [to_plain(strip_uncertain(it.text)) for it in q.stem if isinstance(it, TextItem)]
    s = " ".join(parts)
    return s[:600]


def prepare_figures(doc: ExamDocument, pages: dict[int, PageInfo], job_dir: Path, cfg: AppConfig) -> list[FigureJob]:
    """Assign ids, crop (refined + padded), compute width/aspect. Cached crops are reused."""
    crops = job_dir / "crops"
    crops.mkdir(exist_ok=True)
    jobs: list[FigureJob] = []
    owners = {}
    for it in doc.items:
        for f in it.all_figures():
            owners[id(f)] = it
    gray_cache: dict[int, np.ndarray] = {}
    for n, (label, fig) in enumerate(doc.all_figures(), 1):
        fig.id = f"f{n:03d}"
        page = pages.get(fig.page or 0)
        if page is None:
            log.warning("figure %s has no page", fig.id)
            continue
        crop_path = crops / f"{fig.id}.png"
        view_path = crops / f"{fig.id}_view.png"
        meta_path = crops / f"{fig.id}.json"
        if crop_path.exists() and view_path.exists() and meta_path.exists():
            meta = json.loads(meta_path.read_text(encoding="utf-8"))
            fig.bbox_px, fig.width_frac, fig.aspect = meta["bbox_px"], meta["width_frac"], meta["aspect"]
        else:
            if page.index not in gray_cache:
                gray_cache.clear()  # keep at most one page in memory
                with Image.open(job_dir / page.file) as im:
                    gray_cache[page.index] = np.asarray(ImageOps.grayscale(im)).copy()
            gray = gray_cache[page.index]
            H, W = gray.shape
            box = bbox_to_px(fig.bbox, W, H)
            box = refine_bbox(gray, box)
            box = pad_box(box, cfg.figures.padding, W, H)
            with Image.open(job_dir / page.file) as im:
                crop = im.convert("RGB").crop(tuple(box))
            crop.save(crop_path)
            cw, ch = crop.size
            up = 1.0
            if max(cw, ch) < cfg.figures.min_crop_long_edge:
                up = min(3.0, cfg.figures.min_crop_long_edge / max(cw, ch))
            view = crop.resize((round(cw * up), round(ch * up)), Image.LANCZOS) if up > 1 else crop
            view = fit_vision(view, cfg.ingest.vision_max_long_edge, cfg.ingest.vision_max_pixels)
            view.save(view_path)
            fig.bbox_px = box
            fig.width_frac = width_fraction(box, page)
            fig.aspect = round(ch / cw, 4) if cw else 0.7
            meta_path.write_text(json.dumps({"bbox_px": box, "width_frac": fig.width_frac, "aspect": fig.aspect,
                                             "page_h": page.height}), encoding="utf-8")
        jobs.append(FigureJob(fig, label, question_context(owners.get(id(fig))), page))
    return jobs


class FigureStage:
    def __init__(self, cfg: AppConfig, runner: ClaudeRunner, job_dir: Path, stats: CallStats,
                 notify: Callable[[dict], None] | None = None, log_path: Path | None = None):
        self.cfg = cfg
        self.runner = runner
        self.job_dir = job_dir
        self.stats = stats
        self.notify = notify
        self.log_path = log_path
        self.svg_dir = job_dir / "svg"
        self.svg_dir.mkdir(exist_ok=True)
        self.raster = RasterService(cfg)

    # -------------------------------------------------- helpers
    def _call(self, prompt: str, label: str, task: str) -> ClaudeCall:
        timeout = self.cfg.claude.figure_timeout_seconds if task == "figure" else self.cfg.claude.timeout_seconds
        return ClaudeCall(prompt=prompt, label=label, cwd=self.job_dir, add_dirs=[self.job_dir],
                          model=self.cfg.claude.model_for(task), timeout=timeout, log_path=self.log_path,
                          notify=self.notify, stats=self.stats)

    def _geom(self, fj: FigureJob) -> dict:
        view = Image.open(self.job_dir / "crops" / f"{fj.fig.id}_view.png")
        w, h = view.size
        view.close()
        crop_w = (fj.fig.bbox_px[2] - fj.fig.bbox_px[0]) if fj.fig.bbox_px else w
        up = w / max(1, crop_w)
        meta = json.loads((self.job_dir / "crops" / f"{fj.fig.id}.json").read_text(encoding="utf-8"))
        page_h = meta.get("page_h") or fj.page.height
        return {
            "w": w, "h": h,
            "s_main": round(1.6 * up, 2), "s_thin": round(1.0 * up, 2),
            "fs": round(max(10, page_h * 0.0075 * up)),
        }

    def _status_path(self, fid: str) -> Path:
        return self.svg_dir / f"{fid}.json"

    def _parse_svg(self, text: str) -> str:
        try:
            return sanitize_svg(extract_svg(text))
        except SvgError as e:
            raise ValueError(str(e)) from e

    # -------------------------------------------------- one figure
    def process(self, fj: FigureJob) -> FigureReport:
        fig = fj.fig
        fid = fig.id
        status_path = self._status_path(fid)
        if status_path.exists():
            rep = FigureReport.model_validate_json(status_path.read_text(encoding="utf-8"))
            if rep.status.startswith("svg") and (self.svg_dir / f"{fid}.svg").exists():
                fig.render, fig.asset = "svg", f"svg/{fid}.svg"
                return rep
            if rep.status.startswith("png") and (self.job_dir / "crops" / f"{fid}_clean.png").exists():
                fig.render, fig.asset = "png", f"crops/{fid}_clean.png"
                return rep
        if fig.kind in self.cfg.figures.raster_kinds:
            return self._fallback(fj, "png_kind", f"'{fig.kind}' 종류는 원본 이미지를 정리해서 사용", 0, [])
        g = self._geom(fj)
        crop_view = (self.job_dir / "crops" / f"{fid}_view.png").as_posix()
        svg_path = self.svg_dir / f"{fid}.svg"
        render_png = self.svg_dir / f"{fid}_render.png"
        base_ctx = dict(crop=crop_view, question=fj.owner, kind=fig.kind, caption=fig.caption or "",
                        description=fig.description or "", context=fj.context, **g)
        try:
            prompt = render_prompt("redraw_svg", **base_ctx)
            svg = self.runner.run_json(self._call(prompt, f"그림 {fid} 다시 그리기", "figure"), self._parse_svg)
        except ClaudeError as e:
            return self._fallback(fj, "png_fallback", f"SVG 생성 실패: {str(e)[:200]}", 0, [])
        rounds = 0
        issues: list[str] = []
        history: list[str] = []
        while True:
            svg_path.write_text(svg, encoding="utf-8")
            try:
                self.raster.rasterize(svg, max(400, g["w"]), render_png)
            except Exception as e:  # noqa: BLE001
                return self._fallback(fj, "png_fallback", f"SVG 렌더링 실패: {e}", rounds, issues)
            if not self.cfg.figures.verify:
                return self._done(fj, "svg_unverified", rounds, [], None)
            try:
                vprompt = render_prompt("verify_svg", crop=crop_view, render=render_png.as_posix())
                verdict = self.runner.run_json(self._call(vprompt, f"그림 {fid} 검증", "verify"),
                                               lambda t: SvgVerdict.model_validate(extract_json(t)))
            except ClaudeError as e:
                return self._done(fj, "svg_unverified", rounds, [], f"검증 호출 실패: {str(e)[:160]}")
            if verdict.match:
                reason = ("수정 전 지적: " + "; ".join(history))[:400] if history else None
                return self._done(fj, "svg_verified", rounds, verdict.issues, reason)
            issues = verdict.issues or ["원본과 다름 (구체적 설명 없음)"]
            history.extend(issues)
            if rounds >= self.cfg.figures.max_revisions:
                return self._fallback(fj, "png_fallback", f"검증 {rounds + 1}회 불일치: " + "; ".join(issues)[:300],
                                      rounds, issues)
            rounds += 1
            try:
                rprompt = render_prompt("revise_svg", crop=crop_view, svg_path=svg_path.as_posix(),
                                        render=render_png.as_posix(), issues=issues, **g)
                svg = self.runner.run_json(self._call(rprompt, f"그림 {fid} 수정 {rounds}", "figure"), self._parse_svg)
            except ClaudeError as e:
                return self._fallback(fj, "png_fallback", f"SVG 수정 실패: {str(e)[:200]}", rounds, issues)

    def _done(self, fj: FigureJob, status: str, rounds: int, issues: list[str], reason: str | None) -> FigureReport:
        fig = fj.fig
        fig.render, fig.asset = "svg", f"svg/{fig.id}.svg"
        rep = FigureReport(id=fig.id, question=fj.owner, kind=fig.kind, status=status, rounds=rounds,
                           issues=issues, reason=reason)
        self._status_path(fig.id).write_text(rep.model_dump_json(indent=1), encoding="utf-8")
        return rep

    def _fallback(self, fj: FigureJob, status: str, reason: str, rounds: int, issues: list[str]) -> FigureReport:
        fig = fj.fig
        with Image.open(self.job_dir / "crops" / f"{fig.id}.png") as im:
            clean_png(im.convert("RGB")).save(self.job_dir / "crops" / f"{fig.id}_clean.png")
        fig.render, fig.asset = "png", f"crops/{fig.id}_clean.png"
        rep = FigureReport(id=fig.id, question=fj.owner, kind=fig.kind, status=status, rounds=rounds,
                           issues=issues, reason=reason)
        self._status_path(fig.id).write_text(rep.model_dump_json(indent=1), encoding="utf-8")
        return rep

    # -------------------------------------------------- all figures
    def run_all(self, jobs: list[FigureJob], progress: Callable[[int, int, str], None] | None = None) -> list[FigureReport]:
        reports: list[FigureReport | None] = [None] * len(jobs)
        done = 0
        lock = threading.Lock()

        def work(i: int) -> None:
            nonlocal done
            try:
                reports[i] = self.process(jobs[i])
            except Exception as e:  # noqa: BLE001
                log.exception("figure failed")
                reports[i] = self._fallback(jobs[i], "png_fallback", f"오류: {e}", 0, [])
            with lock:
                done += 1
                if progress:
                    progress(done, len(jobs), f"그림 {jobs[i].fig.id} ({jobs[i].owner}) 완료")

        try:
            with ThreadPoolExecutor(max_workers=max(1, self.cfg.claude.concurrency)) as ex:
                list(ex.map(work, range(len(jobs))))
        finally:
            self.raster.close()
        return [r for r in reports if r is not None]


def load_assets(doc: ExamDocument, job_dir: Path) -> FigureAssets:
    """Collect inline SVG / PNG paths for every figure that has a rendered asset."""
    assets = FigureAssets()
    for _, fig in doc.all_figures():
        if not fig.id or not fig.asset:
            continue
        p = job_dir / fig.asset
        if not p.exists():
            continue
        if fig.render == "svg":
            svg = p.read_text(encoding="utf-8")
            assets.svgs[fig.id] = inline_svg(svg, fig.id)
            a = viewbox_aspect(svg)
            if a:
                fig.aspect = a
        else:
            assets.pngs[fig.id] = fig.asset
    return assets
