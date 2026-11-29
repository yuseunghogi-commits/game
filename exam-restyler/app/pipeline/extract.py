"""Page PNG → ExtractedPage JSON (one `claude -p` call per page, cached in json/page_NNN.json)."""
from __future__ import annotations

import logging
import threading
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from typing import Callable

from ..config import AppConfig
from ..schemas import ExtractedPage
from .claude_runner import CallStats, ClaudeCall, ClaudeRunner, extract_json
from .ingest import PageInfo
from .prompts import render_prompt

log = logging.getLogger(__name__)


def page_json_path(job_dir: Path, page: PageInfo) -> Path:
    return job_dir / "json" / f"page_{page.index:03d}.json"


def parse_page(text: str, page: PageInfo) -> ExtractedPage:
    data = extract_json(text)
    if not isinstance(data, dict):
        raise ValueError("최상위가 JSON 객체가 아닙니다")
    data["page_index"] = page.index
    data["source_file"] = page.source_file
    return ExtractedPage.model_validate(data)


def build_extract_prompt(job_dir: Path, page: PageInfo) -> str:
    ov = (job_dir / page.overview).as_posix()
    tiles = [{"path": (job_dir / t.path).as_posix(), "desc": t.desc} for t in page.tiles]
    w, h = (page.overview_size + [0, 0])[:2]
    return render_prompt(
        "extract", overview=ov, ov_w=w, ov_h=h, tiles=tiles, source_file=page.source_file,
        page_in_file=page.source_page, pages_in_file=page.source_pages, page_index=page.index, prev_hint="",
    )


def load_cached(job_dir: Path, page: PageInfo) -> ExtractedPage | None:
    p = page_json_path(job_dir, page)
    if not p.exists():
        return None
    try:
        return ExtractedPage.model_validate_json(p.read_text(encoding="utf-8"))
    except Exception:  # noqa: BLE001
        return None


def extract_all(cfg: AppConfig, runner: ClaudeRunner, job_dir: Path, pages: list[PageInfo], stats: CallStats,
                notify: Callable[[dict], None] | None = None, log_path: Path | None = None,
                progress: Callable[[int, int, str], None] | None = None) -> list[ExtractedPage]:
    (job_dir / "json").mkdir(exist_ok=True)
    results: list[ExtractedPage | None] = [None] * len(pages)
    done = 0
    lock = threading.Lock()

    def work(i: int) -> None:
        nonlocal done
        page = pages[i]
        cached = load_cached(job_dir, page)
        if cached is not None:
            results[i] = cached
        else:
            call = ClaudeCall(
                prompt=build_extract_prompt(job_dir, page), label=f"p{page.index} 문제 추출", cwd=job_dir,
                add_dirs=[job_dir], model=cfg.claude.model_for("extract"), timeout=cfg.claude.timeout_seconds,
                log_path=log_path, notify=notify, stats=stats,
            )
            ep = runner.run_json(call, lambda t: parse_page(t, page))
            page_json_path(job_dir, page).write_text(ep.model_dump_json(indent=1, exclude_none=True), encoding="utf-8")
            results[i] = ep
        with lock:
            done += 1
            if progress:
                n_q = sum(1 for b in results[i].blocks if getattr(b, "type", "") == "question")
                progress(done, len(pages), f"p{page.index} ({page.source_file} {page.source_page}쪽): 문항 {n_q}개")

    with ThreadPoolExecutor(max_workers=max(1, cfg.claude.concurrency)) as ex:
        futures = [ex.submit(work, i) for i in range(len(pages))]
        for f in futures:
            f.result()
    return [r for r in results if r is not None]
