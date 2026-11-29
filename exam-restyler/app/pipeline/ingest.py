"""Files → normalised page PNGs (+ the downscaled overview/tiles that Claude reads).

PDF pages are rasterised one at a time (never more than one page image in memory).
Photos get EXIF rotation, page-quadrilateral perspective correction, illumination whitening.
Everything gets deskew (projection-profile search, applied only if |angle| > 0.3°).
"""
from __future__ import annotations

import json
import logging
from dataclasses import asdict, dataclass, field
from pathlib import Path
from typing import Callable

import cv2
import numpy as np
from PIL import Image, ImageOps

from ..config import IngestCfg

log = logging.getLogger(__name__)

IMAGE_EXT = {".jpg", ".jpeg", ".png", ".webp", ".bmp", ".tif", ".tiff", ".heic", ".heif"}
PDF_EXT = {".pdf"}

try:  # optional HEIC support
    from pillow_heif import register_heif_opener  # type: ignore

    register_heif_opener()
    HEIC_OK = True
except Exception:  # noqa: BLE001
    HEIC_OK = False


@dataclass
class Tile:
    path: str
    desc: str
    box: list[int]          # [x0, y0, x1, y1] in page pixels


@dataclass
class PageInfo:
    index: int              # 1-based across the whole job
    file: str               # pages/p001.png (relative to the job dir)
    source_file: str        # original upload name
    source_page: int        # 1-based page within that file
    source_pages: int       # number of pages in that file
    width: int
    height: int
    kind: str               # pdf | image
    deskew_angle: float = 0.0
    perspective: bool = False
    gutter_x: int | None = None
    text_left: int = 0
    text_right: int = 0
    overview: str = ""
    overview_size: list[int] = field(default_factory=list)
    tiles: list[Tile] = field(default_factory=list)

    @property
    def two_columns(self) -> bool:
        return self.gutter_x is not None

    def source_column_width(self) -> float:
        tw = max(1, self.text_right - self.text_left)
        return tw * 0.485 if self.two_columns else tw


def load_pages_meta(job_dir: Path) -> list[PageInfo]:
    data = json.loads((job_dir / "pages" / "pages.json").read_text(encoding="utf-8"))
    out = []
    for d in data:
        d = dict(d)
        d["tiles"] = [Tile(**t) for t in d.get("tiles", [])]
        out.append(PageInfo(**d))
    return out


def save_pages_meta(job_dir: Path, pages: list[PageInfo]) -> None:
    (job_dir / "pages" / "pages.json").write_text(
        json.dumps([asdict(p) for p in pages], ensure_ascii=False, indent=1), encoding="utf-8")


# ---------------------------------------------------------------- image ops

def to_gray(img: np.ndarray) -> np.ndarray:
    return cv2.cvtColor(img, cv2.COLOR_RGB2GRAY) if img.ndim == 3 else img


def _resize_long(img: np.ndarray, long_edge: int) -> tuple[np.ndarray, float]:
    h, w = img.shape[:2]
    s = long_edge / max(h, w)
    if s >= 1:
        return img, 1.0
    return cv2.resize(img, (round(w * s), round(h * s)), interpolation=cv2.INTER_AREA), s


def estimate_skew(gray: np.ndarray) -> float:
    """Angle (degrees, counter-clockwise positive) that makes text lines horizontal."""
    small, _ = _resize_long(gray, 1400)
    _, bw = cv2.threshold(small, 0, 255, cv2.THRESH_BINARY_INV + cv2.THRESH_OTSU)
    if bw.mean() < 0.5:  # (almost) blank
        return 0.0
    h, w = bw.shape
    center = (w / 2, h / 2)

    def score(angle: float) -> float:
        m = cv2.getRotationMatrix2D(center, angle, 1.0)
        rot = cv2.warpAffine(bw, m, (w, h), flags=cv2.INTER_NEAREST, borderValue=0)
        prof = rot.sum(axis=1, dtype=np.float64)
        return float(np.var(prof))

    coarse = np.arange(-5.0, 5.01, 0.25)
    best = max(coarse, key=score)
    fine = np.arange(best - 0.25, best + 0.251, 0.05)
    best = max(fine, key=score)
    return float(round(best, 2))


def rotate(img: np.ndarray, angle: float) -> np.ndarray:
    h, w = img.shape[:2]
    m = cv2.getRotationMatrix2D((w / 2, h / 2), angle, 1.0)
    border = (255, 255, 255) if img.ndim == 3 else 255
    return cv2.warpAffine(img, m, (w, h), flags=cv2.INTER_CUBIC, borderMode=cv2.BORDER_CONSTANT, borderValue=border)


def _order_quad(pts: np.ndarray) -> np.ndarray:
    pts = pts.reshape(4, 2).astype(np.float32)
    s = pts.sum(axis=1)
    d = np.diff(pts, axis=1).ravel()
    return np.array([pts[np.argmin(s)], pts[np.argmin(d)], pts[np.argmax(s)], pts[np.argmax(d)]], dtype=np.float32)


def find_page_quad(img: np.ndarray) -> np.ndarray | None:
    """Detect a clear page quadrilateral in a phone photo (None if not found / already flat)."""
    gray = to_gray(img)
    small, s = _resize_long(gray, 1000)
    blur = cv2.GaussianBlur(small, (5, 5), 0)
    edges = cv2.Canny(blur, 40, 120)
    edges = cv2.dilate(edges, np.ones((3, 3), np.uint8), iterations=2)
    contours, _ = cv2.findContours(edges, cv2.RETR_EXTERNAL, cv2.CHAIN_APPROX_SIMPLE)
    h, w = small.shape
    area_img = h * w
    for c in sorted(contours, key=cv2.contourArea, reverse=True)[:6]:
        peri = cv2.arcLength(c, True)
        approx = cv2.approxPolyDP(c, 0.02 * peri, True)
        if len(approx) != 4 or not cv2.isContourConvex(approx):
            continue
        if cv2.contourArea(approx) < 0.35 * area_img:
            continue
        q = _order_quad(approx)
        corners = np.array([[0, 0], [w, 0], [w, h], [0, h]], dtype=np.float32)
        if np.all(np.linalg.norm(q - corners, axis=1) < 0.03 * max(w, h)):
            return None  # already cropped to the page
        return q / s
    return None


def warp_quad(img: np.ndarray, quad: np.ndarray) -> np.ndarray:
    tl, tr, br, bl = quad
    wa = np.linalg.norm(br - bl)
    wb = np.linalg.norm(tr - tl)
    ha = np.linalg.norm(tr - br)
    hb = np.linalg.norm(tl - bl)
    W, H = int(max(wa, wb)), int(max(ha, hb))
    dst = np.array([[0, 0], [W - 1, 0], [W - 1, H - 1], [0, H - 1]], dtype=np.float32)
    m = cv2.getPerspectiveTransform(quad.astype(np.float32), dst)
    return cv2.warpPerspective(img, m, (W, H), flags=cv2.INTER_CUBIC, borderValue=(255, 255, 255))


def whiten(img: np.ndarray) -> np.ndarray:
    """Remove uneven illumination (phone photos): divide by an estimated background."""
    small, s = _resize_long(img, 900)
    k = max(15, int(min(small.shape[:2]) / 18) | 1)
    bg_small = cv2.morphologyEx(small, cv2.MORPH_CLOSE, cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (k, k)))
    bg_small = cv2.medianBlur(bg_small, 21)
    bg = cv2.resize(bg_small, (img.shape[1], img.shape[0]), interpolation=cv2.INTER_LINEAR).astype(np.float32)
    out = img.astype(np.float32) / np.maximum(bg, 1) * 255.0
    return np.clip(out, 0, 255).astype(np.uint8)


def stretch_contrast(img: np.ndarray, lo_pct: float = 0.5, hi_pct: float = 99.5) -> np.ndarray:
    gray = to_gray(img)
    lo, hi = np.percentile(gray, [lo_pct, hi_pct])
    if hi - lo < 40:
        return img
    lo = min(lo, 60)
    hi = max(hi, 200)
    out = (img.astype(np.float32) - lo) * (255.0 / (hi - lo))
    return np.clip(out, 0, 255).astype(np.uint8)


def analyse_columns(gray: np.ndarray) -> tuple[int | None, int, int]:
    """(gutter_x or None, text_left, text_right) from the vertical ink profile."""
    h, w = gray.shape
    band = gray[int(h * 0.08):int(h * 0.92)] < 150
    prof = band.mean(axis=0)
    ink_cols = np.where(prof > 0.002)[0]
    if ink_cols.size == 0:
        return None, 0, w
    left, right = int(ink_cols[0]), int(ink_cols[-1])
    low = (prof < 0.003).astype(np.uint8)
    # absorb thin vertical divider lines inside a white gutter
    low = cv2.morphologyEx(low.reshape(1, -1), cv2.MORPH_CLOSE, np.ones((1, max(3, w // 300)), np.uint8)).ravel()
    a, b = int(w * 0.35), int(w * 0.65)
    best = None
    x = a
    while x < b:
        if low[x]:
            s = x
            while x < b and low[x]:
                x += 1
            if x - s >= max(8, int(w * 0.008)) and (best is None or x - s > best[1] - best[0]):
                best = (s, x)
        x += 1
    if best is None:
        return None, left, right
    gx = (best[0] + best[1]) // 2
    total = band.sum()
    if total == 0:
        return None, left, right
    lfrac = band[:, :gx].sum() / total
    if not 0.2 < lfrac < 0.8:
        return None, left, right
    return gx, left, right


def fit_vision(img: Image.Image, max_long: int, max_px: int) -> Image.Image:
    w, h = img.size
    s = min(1.0, max_long / max(w, h), (max_px / (w * h)) ** 0.5)
    if s < 1.0:
        img = img.resize((max(1, round(w * s)), max(1, round(h * s))), Image.LANCZOS)
    return img


def make_vision_images(page_png: Path, info: PageInfo, cfg: IngestCfg, job_dir: Path) -> None:
    """Overview + zoomed reading tiles that the extraction prompt points Claude at."""
    stem = page_png.stem
    with Image.open(page_png) as im:
        im = im.convert("RGB")
        ov = fit_vision(im, cfg.vision_max_long_edge, cfg.vision_max_pixels)
        ov_path = page_png.with_name(f"{stem}_view.png")
        ov.save(ov_path, optimize=True)
        info.overview = ov_path.relative_to(job_dir).as_posix()
        info.overview_size = [ov.width, ov.height]
        info.tiles = []
        if not cfg.use_tiles:
            return
        W, H = im.size
        boxes: list[tuple[list[int], str]] = []
        ov_y = int(H * 0.04)
        if info.gutter_x:
            g = info.gutter_x
            cols = [(max(0, info.text_left - 20), min(W, g + 12), "왼쪽 단"), (max(0, g - 12), min(W, info.text_right + 20), "오른쪽 단")]
            for x0, x1, name in cols:
                half = H // 2
                boxes.append(([x0, 0, x1, min(H, half + ov_y)], f"{name} 위쪽"))
                boxes.append(([x0, max(0, half - ov_y), x1, H], f"{name} 아래쪽"))
        else:
            n = 3
            step = H / n
            for i in range(n):
                y0 = int(max(0, i * step - ov_y))
                y1 = int(min(H, (i + 1) * step + ov_y))
                boxes.append(([0, y0, W, y1], f"{['위', '가운데', '아래'][i]} 부분 (전체 폭)"))
        for k, (box, desc) in enumerate(boxes, 1):
            tile = im.crop(tuple(box))
            tile = fit_vision(tile, cfg.vision_max_long_edge, cfg.vision_max_pixels)
            tp = page_png.with_name(f"{stem}_t{k}.png")
            tile.save(tp, optimize=True)
            info.tiles.append(Tile(path=tp.relative_to(job_dir).as_posix(), desc=desc, box=box))


# ---------------------------------------------------------------- main entry

def _process(img: np.ndarray, kind: str, cfg: IngestCfg) -> tuple[np.ndarray, float, bool]:
    persp = False
    if kind == "image":
        quad = find_page_quad(img)
        if quad is not None:
            img = warp_quad(img, quad)
            persp = True
        img = whiten(img)
    img, _ = _resize_long(img, cfg.max_long_edge)
    angle = estimate_skew(to_gray(img))
    if abs(angle) > cfg.deskew_min_angle:
        img = rotate(img, angle)
    else:
        angle = 0.0
    gray = to_gray(img)
    if kind == "image" or float(np.median(gray)) < 245:
        img = stretch_contrast(img)
    return img, angle, persp


def ingest_files(files: list[tuple[Path, str]], job_dir: Path, cfg: IngestCfg,
                 progress: Callable[[int, int, str], None] | None = None) -> list[PageInfo]:
    """files: list of (stored path, original display name) in upload order."""
    import pymupdf

    pages_dir = job_dir / "pages"
    pages_dir.mkdir(parents=True, exist_ok=True)
    # count pages first for progress
    counts = []
    for path, _ in files:
        if path.suffix.lower() in PDF_EXT:
            with pymupdf.open(path) as doc:
                counts.append(doc.page_count)
        else:
            counts.append(1)
    total = sum(counts)
    infos: list[PageInfo] = []
    idx = 0
    for (path, name), npages in zip(files, counts):
        ext = path.suffix.lower()
        for pno in range(npages):
            idx += 1
            if progress:
                progress(idx, total, f"{name} {pno + 1}/{npages}쪽")
            if ext in PDF_EXT:
                with pymupdf.open(path) as doc:
                    page = doc[pno]
                    long_pt = max(page.rect.width, page.rect.height)
                    dpi = min(cfg.dpi, int(cfg.max_long_edge / (long_pt / 72))) if long_pt > 0 else cfg.dpi
                    pix = page.get_pixmap(dpi=max(72, dpi), colorspace=pymupdf.csRGB, alpha=False)
                    img = np.frombuffer(pix.samples, dtype=np.uint8).reshape(pix.height, pix.width, 3).copy()
                    del pix
                kind = "pdf"
            elif ext in IMAGE_EXT:
                if ext in (".heic", ".heif") and not HEIC_OK:
                    raise ValueError(f"{name}: HEIC 사진을 열 수 없습니다 (pillow-heif 미설치). JPG 로 변환해서 올려 주세요.")
                with Image.open(path) as im:
                    im = ImageOps.exif_transpose(im).convert("RGB")
                    img = np.asarray(im).copy()
                kind = "image"
            else:
                raise ValueError(f"{name}: 지원하지 않는 파일 형식입니다 ({ext})")
            img, angle, persp = _process(img, kind, cfg)
            out = pages_dir / f"p{idx:03d}.png"
            Image.fromarray(img).save(out, optimize=False, compress_level=6)
            gutter, tl, tr = analyse_columns(to_gray(img))
            info = PageInfo(index=idx, file=out.relative_to(job_dir).as_posix(), source_file=name,
                            source_page=pno + 1, source_pages=npages, width=img.shape[1], height=img.shape[0],
                            kind=kind, deskew_angle=angle, perspective=persp, gutter_x=gutter,
                            text_left=tl, text_right=tr)
            del img
            make_vision_images(out, info, cfg, job_dir)
            infos.append(info)
    save_pages_meta(job_dir, infos)
    return infos
