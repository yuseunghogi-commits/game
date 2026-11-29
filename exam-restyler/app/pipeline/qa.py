"""Visual QA: qa/compare_pXX.png — original page on the left, generated page on the right."""
from __future__ import annotations

from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

from ..config import TEMPLATES_DIR
from .ingest import PageInfo

H = 1100


def _font(size: int):
    for cand in ("arial.ttf", "DejaVuSans.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"):
        try:
            return ImageFont.truetype(cand, size)
        except OSError:
            continue
    return ImageFont.load_default()


def _fit(img: Image.Image) -> Image.Image:
    s = H / img.height
    return img.resize((max(1, round(img.width * s)), H), Image.LANCZOS)


def make_compare_images(job_dir: Path, pages: list[PageInfo], pdf_path: Path, n_exam_pages: int) -> list[Path]:
    import pymupdf

    qa = job_dir / "qa"
    qa.mkdir(exist_ok=True)
    for old in qa.glob("compare_p*.png"):
        old.unlink()
    out: list[Path] = []
    font = _font(22)
    with pymupdf.open(pdf_path) as pdf:
        n = max(len(pages), min(n_exam_pages, pdf.page_count))
        for i in range(n):
            left = None
            if i < len(pages):
                with Image.open(job_dir / pages[i].file) as im:
                    left = _fit(im.convert("RGB"))
            right = None
            if i < min(n_exam_pages, pdf.page_count):
                pg = pdf[i]
                zoom = H / pg.rect.height
                pix = pg.get_pixmap(matrix=pymupdf.Matrix(zoom, zoom), alpha=False)
                right = Image.frombytes("RGB", (pix.width, pix.height), pix.samples)
            lw = left.width if left else round(H / 1.414)
            rw = right.width if right else round(H / 1.414)
            canvas = Image.new("RGB", (lw + rw + 60, H + 50), (235, 235, 235))
            if left:
                canvas.paste(left, (20, 40))
            if right:
                canvas.paste(right, (lw + 40, 40))
            d = ImageDraw.Draw(canvas)
            d.text((20, 8), f"source p{i + 1}" + (f"  ({pages[i].source_file})" if i < len(pages) else "  (none)"),
                   fill=(0, 0, 0), font=font)
            d.text((lw + 40, 8), f"output p{i + 1}" if right else "output (none)", fill=(0, 0, 0), font=font)
            p = qa / f"compare_p{i + 1:02d}.png"
            canvas.save(p)
            out.append(p)
    return out


_ = TEMPLATES_DIR  # keep import (fonts dir may be used for labels later)
