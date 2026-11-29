"""FastAPI app: upload → header fields → generate → live progress (SSE) → download PDF + report."""
from __future__ import annotations

import asyncio
import json
import logging
from pathlib import Path
from urllib.parse import quote

from fastapi import FastAPI, File, Form, HTTPException, Request, UploadFile
from fastapi.responses import FileResponse, HTMLResponse, JSONResponse, StreamingResponse
from fastapi.staticfiles import StaticFiles
from pydantic import ValidationError

from .config import STATIC_DIR, AppConfig, load_config
from .jobs import JobManager
from .pipeline.claude_runner import ClaudeError, ClaudeRunner, api_key_problem
from .schemas import ExamHeader, Report

log = logging.getLogger(__name__)

MAX_UPLOAD_BYTES = 200 * 1024 * 1024
ALLOWED_EXT = {".pdf", ".jpg", ".jpeg", ".png", ".webp", ".heic", ".heif", ".bmp", ".tif", ".tiff"}


def load_settings(cfg: AppConfig) -> dict:
    if cfg.settings_file.exists():
        try:
            return json.loads(cfg.settings_file.read_text(encoding="utf-8"))
        except (OSError, json.JSONDecodeError):
            pass
    return {}


def save_settings(cfg: AppConfig, header: ExamHeader) -> None:
    data = header.model_dump()
    cfg.settings_file.write_text(json.dumps(data, ensure_ascii=False, indent=1), encoding="utf-8")


def pdf_download_name(header: ExamHeader, title: str) -> str:
    parts = [f"{header.school_year}학년도", header.exam_name, title]
    name = "_".join(p.replace(" ", "") for p in parts if p)
    return f"{name}.pdf"


def create_app(cfg: AppConfig | None = None, runner: ClaudeRunner | None = None, claude_status: dict | None = None,
               start_workers: bool = True) -> FastAPI:
    cfg = cfg or load_config()
    manager = JobManager(cfg, runner, start_workers=start_workers)
    status = claude_status or {"ok": runner is not None, "version": None, "error": None}
    app = FastAPI(title="Exam Restyler", docs_url=None, redoc_url=None)
    app.state.cfg = cfg
    app.state.manager = manager
    app.mount("/static", StaticFiles(directory=str(STATIC_DIR)), name="static")

    def get_job(jid: str):
        job = manager.get(jid)
        if not job:
            raise HTTPException(404, "작업을 찾을 수 없습니다")
        return job

    @app.get("/", response_class=HTMLResponse)
    def index() -> HTMLResponse:
        return HTMLResponse((STATIC_DIR / "index.html").read_text(encoding="utf-8"))

    @app.get("/api/health")
    def health() -> dict:
        return {
            "claude": status,
            "api_key_problem": api_key_problem(),
            "concurrency": cfg.claude.concurrency,
            "paper": cfg.layout.paper,
        }

    @app.get("/api/settings")
    def settings() -> dict:
        d = ExamHeader(paper=cfg.layout.paper).model_dump()
        d.update(load_settings(cfg))
        return d

    @app.post("/api/jobs")
    async def create_job(files: list[UploadFile] = File(...), header: str = Form("{}"),
                         start: bool = Form(True)) -> dict:
        try:
            hdr = ExamHeader.model_validate(json.loads(header or "{}"))
        except (json.JSONDecodeError, ValidationError) as e:
            raise HTTPException(400, f"머리말 값이 올바르지 않습니다: {e}") from e
        uploads: list[tuple[str, bytes]] = []
        total = 0
        for f in files:
            name = f.filename or "file"
            ext = Path(name).suffix.lower()
            if ext not in ALLOWED_EXT:
                raise HTTPException(400, f"지원하지 않는 파일 형식입니다: {name}")
            data = await f.read()
            total += len(data)
            if total > MAX_UPLOAD_BYTES:
                raise HTTPException(413, "파일이 너무 큽니다 (합계 200MB 이하)")
            uploads.append((name, data))
        if not uploads:
            raise HTTPException(400, "파일을 하나 이상 올려 주세요")
        if runner is None:
            raise HTTPException(503, "claude CLI 를 사용할 수 없어 작업을 시작할 수 없습니다: " + str(status.get("error")))
        save_settings(cfg, hdr)
        job = manager.create(hdr, uploads)
        if start:
            manager.submit(job, "full")
        return {"id": job.id}

    @app.get("/api/jobs")
    def list_jobs() -> list[dict]:
        out = []
        for j in manager.list():
            d = j.to_dict()
            rp = j.dir / "report.json"
            if rp.exists():
                try:
                    r = json.loads(rp.read_text(encoding="utf-8"))
                    d["pages_out"] = r.get("stats", {}).get("pages_out")
                    d["counts"] = r.get("counts")
                except (OSError, json.JSONDecodeError):
                    pass
            out.append(d)
        return out

    @app.get("/api/jobs/{jid}")
    def job_detail(jid: str) -> dict:
        job = get_job(jid)
        d = job.to_dict()
        rp = job.dir / "report.json"
        d["report"] = json.loads(rp.read_text(encoding="utf-8")) if rp.exists() else None
        qa = sorted((job.dir / "qa").glob("compare_p*.png")) if (job.dir / "qa").exists() else []
        d["qa"] = [f"/api/jobs/{jid}/files/qa/{p.name}" for p in qa]
        d["active_calls"] = runner.active_labels() if runner else []
        return d

    @app.get("/api/jobs/{jid}/events")
    async def job_events(jid: str, request: Request, since: int = 0) -> StreamingResponse:
        job = get_job(jid)
        last = request.headers.get("last-event-id")
        seq = int(last) + 1 if last and last.isdigit() else since

        async def gen():
            nonlocal seq
            idle = 0.0
            yield "retry: 3000\n\n"
            while True:
                if await request.is_disconnected():
                    break
                evs = job.events_since(seq)
                for ev in evs:
                    seq = ev["seq"] + 1
                    yield f"id: {ev['seq']}\ndata: {json.dumps(ev, ensure_ascii=False)}\n\n"
                if evs:
                    idle = 0.0
                else:
                    idle += 0.4
                    if idle >= 15:
                        idle = 0.0
                        yield ": keep-alive\n\n"
                await asyncio.sleep(0.4)

        return StreamingResponse(gen(), media_type="text/event-stream",
                                 headers={"Cache-Control": "no-cache", "X-Accel-Buffering": "no"})

    @app.get("/api/jobs/{jid}/pdf")
    def job_pdf(jid: str, inline: bool = False):
        job = get_job(jid)
        p = job.dir / "out.pdf"
        if not p.exists():
            raise HTTPException(404, "PDF 가 아직 없습니다")
        name = pdf_download_name(job.header, job.title)
        disp = "inline" if inline else "attachment"
        return FileResponse(p, media_type="application/pdf",
                            headers={"Content-Disposition": f"{disp}; filename*=UTF-8''{quote(name)}"})

    @app.get("/api/jobs/{jid}/files/{sub}/{name}")
    def job_file(jid: str, sub: str, name: str):
        job = get_job(jid)
        if sub not in ("qa", "crops", "svg", "pages"):
            raise HTTPException(404)
        p = (job.dir / sub / name).resolve()
        if not p.is_file() or job.dir.resolve() not in p.parents:
            raise HTTPException(404)
        return FileResponse(p)

    @app.post("/api/jobs/{jid}/rerender")
    async def rerender(jid: str, request: Request) -> dict:
        job = get_job(jid)
        if job.status in ("queued", "running"):
            raise HTTPException(409, "작업이 아직 진행 중입니다")
        if not (job.dir / "json" / "document.json").exists():
            raise HTTPException(409, "아직 추출이 끝나지 않아 다시 렌더링할 수 없습니다. '이어서 실행'을 사용하세요.")
        try:
            body = await request.json()
        except Exception:  # noqa: BLE001
            body = {}
        if body.get("header"):
            job.header = ExamHeader.model_validate(body["header"])
            save_settings(cfg, job.header)
        manager.submit(job, "render")
        return {"id": job.id}

    @app.post("/api/jobs/{jid}/resume")
    def resume(jid: str) -> dict:
        job = get_job(jid)
        if job.status in ("queued", "running"):
            raise HTTPException(409, "작업이 아직 진행 중입니다")
        if runner is None:
            raise HTTPException(503, "claude CLI 를 사용할 수 없습니다")
        manager.submit(job, "full")
        return {"id": job.id}

    @app.get("/api/jobs/{jid}/report")
    def report(jid: str) -> JSONResponse:
        job = get_job(jid)
        rp = job.dir / "report.json"
        if not rp.exists():
            raise HTTPException(404)
        return JSONResponse(Report.model_validate_json(rp.read_text(encoding="utf-8")).model_dump())

    return app


def build_runner(cfg: AppConfig) -> tuple[ClaudeRunner | None, dict]:
    runner = ClaudeRunner(cfg.claude)
    try:
        version = runner.version()
        runner.help_text()
        return runner, {"ok": True, "version": version, "error": None}
    except ClaudeError as e:
        return None, {"ok": False, "version": None, "error": str(e)}
