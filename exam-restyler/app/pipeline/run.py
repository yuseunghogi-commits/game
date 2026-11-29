"""Job orchestrator: ingest → extract → merge → figures → answers → render → QA → report.

Every step caches its output in the job directory, so re-running a failed/interrupted job resumes
where it stopped, and ``mode="render"`` re-renders from cached JSON/SVG without any Claude call.
"""
from __future__ import annotations

import json
import logging
import time
import traceback
from datetime import datetime
from pathlib import Path
from typing import Callable, Protocol

from ..config import AppConfig
from ..schemas import ExamDocument, ExamHeader, FigureReport, Report, Stats
from .answers import answer_reports, solve_all
from .claude_runner import CallStats, ClaudeRunner
from .extract import extract_all
from .figures import FigureStage, load_assets, prepare_figures
from .ingest import PageInfo, ingest_files, load_pages_meta
from .merge import collect_uncertain, merge_pages
from .qa import make_compare_images
from .render import build_html, render_pdf

log = logging.getLogger(__name__)

STEP_LABELS = {
    "ingest": "파일 읽기·보정",
    "extract": "문제 추출 (Claude)",
    "merge": "문항 정리·번호 매기기",
    "figures": "그림 다시 그리기 (Claude)",
    "answers": "정답 풀기 (Claude)",
    "render": "시험지 조판·PDF 만들기",
    "qa": "검토용 비교 이미지",
}


class JobLike(Protocol):
    id: str
    dir: Path
    header: ExamHeader
    files: list[dict]
    created_at: str

    def emit(self, ev: dict) -> None: ...


def _progress(job: JobLike, step: str) -> Callable[[int, int, str], None]:
    def f(cur: int, total: int, msg: str) -> None:
        job.emit({"type": "progress", "step": step, "step_label": STEP_LABELS.get(step, step),
                  "current": cur, "total": total, "message": msg})
    return f


def _step(job: JobLike, step: str, msg: str = "") -> None:
    job.emit({"type": "step", "step": step, "step_label": STEP_LABELS.get(step, step), "message": msg})


def save_document(job_dir: Path, doc: ExamDocument) -> None:
    (job_dir / "json" / "document.json").write_text(doc.model_dump_json(indent=1, exclude_none=True), encoding="utf-8")


def load_document(job_dir: Path) -> ExamDocument:
    return ExamDocument.model_validate_json((job_dir / "json" / "document.json").read_text(encoding="utf-8"))


def load_figure_reports(job_dir: Path) -> list[FigureReport]:
    out = []
    for p in sorted((job_dir / "svg").glob("f*.json")):
        try:
            out.append(FigureReport.model_validate_json(p.read_text(encoding="utf-8")))
        except Exception:  # noqa: BLE001
            pass
    return out


def run_pipeline(job: JobLike, cfg: AppConfig, runner: ClaudeRunner | None, mode: str = "full") -> Report:
    jd = job.dir
    t_start = time.monotonic()
    steps: dict[str, float] = {}
    stats = CallStats()
    log_path = jd / "claude_log.jsonl"
    header = job.header
    prev_report = None
    if (jd / "report.json").exists():
        try:
            prev_report = Report.model_validate_json((jd / "report.json").read_text(encoding="utf-8"))
        except Exception:  # noqa: BLE001
            prev_report = None

    def timed(name: str):
        class _T:
            def __enter__(self_):
                self_.t = time.monotonic()
                _step(job, name)

            def __exit__(self_, *a):
                steps[name] = round(steps.get(name, 0) + time.monotonic() - self_.t, 1)
        return _T()

    notify = job.emit
    warnings: list[str] = []
    fig_reports: list[FigureReport]

    if mode == "render":
        pages = load_pages_meta(jd)
        doc = load_document(jd)
        fig_reports = load_figure_reports(jd)
    else:
        if runner is None:
            raise RuntimeError("Claude 실행기가 없습니다")
        # 1. ingest (cached)
        with timed("ingest"):
            if (jd / "pages" / "pages.json").exists():
                pages = load_pages_meta(jd)
                job.emit({"type": "log", "level": "info", "message": f"이전에 처리한 페이지 {len(pages)}쪽을 다시 사용합니다"})
            else:
                files = [(jd / f["stored"], f["name"]) for f in job.files]
                pages = ingest_files(files, jd, cfg.ingest, progress=_progress(job, "ingest"))
            for p in pages:
                if p.deskew_angle:
                    warnings.append(f"p{p.index}: {p.deskew_angle:+.2f}° 기울기 보정")
        # 2. extract
        with timed("extract"):
            extracted = extract_all(cfg, runner, jd, pages, stats, notify, log_path, _progress(job, "extract"))
            for ep in extracted:
                if ep.notes:
                    warnings.append(f"p{ep.page_index} 추출 메모: {ep.notes}")
        # 3. merge
        with timed("merge"):
            doc = merge_pages(extracted)
            if not doc.questions():
                raise RuntimeError("문항을 하나도 찾지 못했습니다. 이미지가 시험 문제인지 확인하세요.")
            job.emit({"type": "log", "level": "info",
                      "message": f"선택형 {doc.counts.mc_count}문항, 서답형 {doc.counts.written_count}문항"})
        # 4. figures
        page_map = {p.index: p for p in pages}
        with timed("figures"):
            fjobs = prepare_figures(doc, page_map, jd, cfg)
            stage = FigureStage(cfg, runner, jd, stats, notify, log_path)
            fig_reports = stage.run_all(fjobs, _progress(job, "figures")) if fjobs else []
        # 5. answers
        if header.ai_solve:
            with timed("answers"):
                solve_all(cfg, runner, jd, doc, page_map, stats, notify, log_path, _progress(job, "answers"))
        save_document(jd, doc)

    # subject inferred → shown back to the UI
    if not header.subject.strip() and doc.inferred.subject:
        job.emit({"type": "inferred", "subject": doc.inferred.subject})

    # 6. render
    with timed("render"):
        assets = load_assets(doc, jd)
        has_answers = any(q.marked_answer or (q.ai_answer and q.ai_answer.answer) for q in doc.questions()) or any(
            sp.marked_answer for q in doc.questions() for sp in q.subparts)
        include = header.include_answer_page and has_answers
        html = build_html(doc, header, cfg, assets, include_answers=include)
        out_pdf = jd / "out.pdf"
        outcome = render_pdf(html, header.paper, cfg, out_pdf, job_dir=jd, debug_html=jd / "out.html")
        warnings += outcome.layout.warnings
        for m in outcome.layout.math_errors:
            warnings.append(f"수식 렌더링 오류: {m.get('tex')} — {m.get('error')}")

    # 7. QA images
    if cfg.render.qa_images:
        with timed("qa"):
            try:
                make_compare_images(jd, pages, out_pdf, outcome.layout.n_pages)
            except Exception as e:  # noqa: BLE001
                warnings.append(f"비교 이미지 생성 실패: {e}")

    # report
    total = round(time.monotonic() - t_start, 1)
    if mode == "render" and prev_report is not None:
        st = prev_report.stats
        st.steps = {**st.steps, **steps}
        st.pages_out = outcome.layout.n_pages
    else:
        st = Stats(claude_calls=stats.calls, claude_failures=stats.failures, claude_seconds=round(stats.seconds, 1),
                   total_seconds=total, steps=steps, pages_in=len(pages), pages_out=outcome.layout.n_pages)
    report = Report(
        job_id=job.id, status="done", created_at=job.created_at,
        finished_at=datetime.now().isoformat(timespec="seconds"), header=header, counts=doc.counts,
        renumber_map=doc.renumber_map, uncertain=collect_uncertain(doc), figures=fig_reports,
        missing_points=doc.counts.missing_points, answers=answer_reports(doc),
        warnings=doc.warnings + warnings, stats=st,
    )
    (jd / "report.json").write_text(report.model_dump_json(indent=1), encoding="utf-8")
    return report


def describe_exception(e: BaseException) -> str:
    return f"{type(e).__name__}: {e}"


def format_trace(e: BaseException) -> str:
    return "".join(traceback.format_exception(type(e), e, e.__traceback__))[-4000:]


def job_title(header: ExamHeader, inferred_subject: str | None = None) -> str:
    subj = header.subject.strip() or (inferred_subject or "")
    return " ".join(x for x in [header.grade_label, subj] if x) or "(과목 미정)"


__all__ = ["run_pipeline", "load_document", "save_document", "STEP_LABELS", "describe_exception", "format_trace",
           "job_title", "PageInfo", "json"]
