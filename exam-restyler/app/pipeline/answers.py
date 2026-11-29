"""Answer key: marked answers come from extraction/merge; optional AI solving ("AI 추정")."""
from __future__ import annotations

import json
import logging
import threading
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from typing import Callable

from ..config import AppConfig
from ..schemas import AIAnswer, AnswerReport, ExamDocument, Question
from .claude_runner import CallStats, ClaudeCall, ClaudeError, ClaudeRunner, extract_json
from .ingest import PageInfo
from .merge import norm_mc_answer, written_points
from .prompts import render_prompt

log = logging.getLogger(__name__)

_PIPELINE_FIELDS = {"new_label", "number", "source_file", "source_page", "ai_answer", "marked_answer",
                    "marked_answer_source", "is_continuation", "id", "page", "bbox", "bbox_px", "width_frac",
                    "aspect", "render", "asset", "answer_lines", "layout_hint", "group_id"}


def _strip(obj):
    if isinstance(obj, dict):
        return {k: _strip(v) for k, v in obj.items() if k not in _PIPELINE_FIELDS and v not in (None, [], "")}
    if isinstance(obj, list):
        return [_strip(v) for v in obj]
    return obj


def question_json(q: Question) -> str:
    return json.dumps(_strip(q.model_dump()), ensure_ascii=False, indent=1)


def needs_solving(q: Question) -> bool:
    if q.marked_answer:
        return False
    if q.kind == "written" and q.subparts and all(sp.marked_answer for sp in q.subparts):
        return False
    return True


def cache_key(q: Question) -> str:
    return f"{q.source_file}#{q.source_number}#{q.kind}"


def solve_all(cfg: AppConfig, runner: ClaudeRunner, job_dir: Path, doc: ExamDocument, pages: dict[int, PageInfo],
              stats: CallStats, notify: Callable[[dict], None] | None = None, log_path: Path | None = None,
              progress: Callable[[int, int, str], None] | None = None) -> None:
    cache_path = job_dir / "json" / "ai_answers.json"
    cache: dict[str, dict] = {}
    if cache_path.exists():
        cache = json.loads(cache_path.read_text(encoding="utf-8"))
    targets = [q for q in doc.questions() if needs_solving(q)]
    lock = threading.Lock()
    done = 0

    def work(q: Question) -> None:
        nonlocal done
        key = cache_key(q)
        if key in cache:
            q.ai_answer = AIAnswer.model_validate(cache[key])
        else:
            imgs = []
            pg = pages.get(q.source_page or 0)
            if pg:
                imgs.append((job_dir / pg.overview).as_posix())
            for f in q.all_figures():
                p = job_dir / "crops" / f"{f.id}_view.png"
                if p.exists():
                    imgs.append(p.as_posix())
            prompt = render_prompt("solve", question_json=question_json(q), pages=imgs)
            call = ClaudeCall(prompt=prompt, label=f"{q.new_label}번 풀기", cwd=job_dir, add_dirs=[job_dir],
                              model=cfg.claude.model_for("solve"), timeout=cfg.claude.timeout_seconds,
                              log_path=log_path, notify=notify, stats=stats)
            try:
                ans = runner.run_json(call, lambda t: AIAnswer.model_validate(extract_json(t)))
            except ClaudeError as e:
                log.warning("solve failed: %s", e)
                ans = None
            if ans is not None:
                if q.kind == "mc":
                    ans.answer = norm_mc_answer(ans.answer)
                q.ai_answer = ans
                with lock:
                    cache[key] = ans.model_dump()
                    cache_path.write_text(json.dumps(cache, ensure_ascii=False, indent=1), encoding="utf-8")
        with lock:
            done += 1
            if progress:
                progress(done, len(targets), f"{q.new_label}번")

    with ThreadPoolExecutor(max_workers=max(1, cfg.claude.concurrency)) as ex:
        list(ex.map(work, targets))


def answer_reports(doc: ExamDocument) -> list[AnswerReport]:
    out: list[AnswerReport] = []
    for q in doc.questions():
        label = q.new_label or q.source_number
        pts = q.points if q.kind == "mc" else written_points(q)
        if q.marked_answer:
            src = "answer_key" if q.marked_answer_source in (None, "printed") else "handwritten"
            out.append(AnswerReport(label=label, answer=q.marked_answer, points=pts, source=src))
        elif q.ai_answer and q.ai_answer.answer:
            out.append(AnswerReport(label=label, answer=q.ai_answer.answer, points=pts, source="ai"))
        for sp in q.subparts:
            if sp.marked_answer:
                out.append(AnswerReport(label=sp.new_label or sp.label, answer=sp.marked_answer, points=sp.points,
                                        source="answer_key"))
    return out
