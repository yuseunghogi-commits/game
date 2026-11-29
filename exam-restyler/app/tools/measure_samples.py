"""Rasterise samples/*.pdf and measure the page frame, to calibrate app/templates/exam.css.

    python -m app.tools.measure_samples            # all samples, 100 dpi PNGs in samples/_pages/
    python -m app.tools.measure_samples --dpi 150

For every page it prints (as % of page width/height, the same units as the CSS variables):
ink bounding box → margins, the column gutter (if two columns), thick horizontal rules (top rule /
footer rule), and the median text-line pitch → an estimate of the body font size in pt.
"""
from __future__ import annotations

import argparse
from pathlib import Path

import cv2
import numpy as np

from ..config import ROOT_DIR
from ..pipeline.ingest import analyse_columns


def horizontal_rules(gray: np.ndarray) -> list[tuple[float, float]]:
    """(y %, thickness px) of long horizontal lines (≥ 60 % of the page width)."""
    h, w = gray.shape
    bw = (gray < 110).astype(np.uint8)
    rows = bw.sum(axis=1) / w
    out = []
    y = 0
    while y < h:
        if rows[y] > 0.6:
            s = y
            while y < h and rows[y] > 0.6:
                y += 1
            out.append((round(100 * (s + y) / 2 / h, 2), y - s))
        y += 1
    return out


def line_pitch(gray: np.ndarray, x0: int, x1: int) -> float | None:
    """Median distance between text-line centres inside a column."""
    band = (gray[:, x0:x1] < 150).astype(np.uint8)
    prof = band.sum(axis=1)
    on = prof > max(3, 0.02 * (x1 - x0))
    centres = []
    y = 0
    n = len(on)
    while y < n:
        if on[y]:
            s = y
            while y < n and on[y]:
                y += 1
            if 4 <= y - s <= 80:
                centres.append((s + y) / 2)
        y += 1
    if len(centres) < 6:
        return None
    d = np.diff(centres)
    d = d[(d > 8) & (d < 120)]
    return float(np.median(d)) if d.size else None


def main() -> None:
    import pymupdf

    ap = argparse.ArgumentParser()
    ap.add_argument("--dpi", type=int, default=100)
    args = ap.parse_args()
    samples = sorted((ROOT_DIR / "samples").glob("*.pdf"))
    if not samples:
        print("samples/*.pdf 가 없습니다. 학교 시험지 PDF 3개를 samples/ 폴더에 넣으세요.")
        return
    out_dir = ROOT_DIR / "samples" / "_pages"
    out_dir.mkdir(exist_ok=True)
    for pdf in samples:
        with pymupdf.open(pdf) as doc:
            for i, page in enumerate(doc, 1):
                pix = page.get_pixmap(dpi=args.dpi, colorspace=pymupdf.csGRAY, alpha=False)
                gray = np.frombuffer(pix.samples, dtype=np.uint8).reshape(pix.height, pix.width).copy()
                png = out_dir / f"{pdf.stem}_p{i}.png"
                cv2.imwrite(str(png), gray)
                h, w = gray.shape
                ink = np.where(gray < 150)
                if ink[0].size == 0:
                    print(f"{pdf.name} p{i}: blank")
                    continue
                top, bottom = ink[0].min(), ink[0].max()
                gutter, left, right = analyse_columns(gray)
                rules = horizontal_rules(gray)
                pitch = line_pitch(gray, left, gutter or right)
                pt = None
                if pitch:
                    page_h_pt = page.rect.height
                    pt = pitch / h * page_h_pt / 1.55 * (364 / (page_h_pt / 72 * 25.4))  # → B4 scale
                print(
                    f"{pdf.name} p{i}: size {page.rect.width:.0f}×{page.rect.height:.0f}pt | "
                    f"margins L {100 * left / w:.1f}% R {100 * (w - right) / w:.1f}% "
                    f"T {100 * top / h:.1f}% B {100 * (h - bottom) / h:.1f}% | "
                    f"gutter {('%.1f%%' % (100 * gutter / w)) if gutter else '—'} | "
                    f"rules {rules} | line pitch {pitch and round(pitch, 1)}px ≈ body {pt and round(pt, 1)}pt (B4)"
                )
    print(f"\nPNG: {out_dir}")


if __name__ == "__main__":
    main()
