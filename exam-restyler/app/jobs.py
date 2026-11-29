"""Job store + background workers (one pipeline worker, one render-only worker)."""
from __future__ import annotations

import json
import logging
import os
import queue
import re
import secrets
import threading
import time
from datetime import datetime
from pathlib import Path

from .config import AppConfig
from .pipeline.claude_runner import ClaudeAuthError, ClaudeRunner
from .pipeline.run import describe_exception, format_trace, job_title, run_pipeline
from .schemas import ExamHeader

log = logging.getLogger(__name__)

SAFE_NAME = re.compile(r"[^0-9A-Za-z가-힣._()\- ]+")


def safe_filename(name: str) -> str:
    base = os.path.basename(name or "file")
    base = SAFE_NAME.sub("_", base).strip(" .") or "file"
    return base[:120]


class Job:
    def __init__(self, job_id: str, job_dir: Path, header: ExamHeader, files: list[dict], created_at: str):
        self.id = job_id
        self.dir = job_dir
        self.header = header
        self.files = files
        self.created_at = created_at
        self.status = "queued"
        self.mode = "full"
        self.step = ""
        self.error: str | None = None
        self.inferred_subject: str | None = None
        self.finished_at: str | None = None
        self.events: list[dict] = []
        self.lock = threading.Lock()
        self.last_progress: dict | None = None

    # ------------------------------------------------ events
    def emit(self, ev: dict) -> None:
        with self.lock:
            ev = {**ev, "seq": len(self.events), "ts": round(time.time(), 2)}
            self.events.append(ev)
            if ev["type"] in ("step", "progress"):
                self.step = ev.get("step", self.step)
                self.last_progress = ev
            elif ev["type"] == "inferred":
                self.inferred_subject = ev.get("subject")
        if ev["type"] in ("step", "inferred", "done", "error"):
            self.save()

    def events_since(self, seq: int) -> list[dict]:
        with self.lock:
            return self.events[seq:]

    # ------------------------------------------------ persistence
    @property
    def title(self) -> str:
        return job_title(self.header, self.inferred_subject)

    def to_dict(self) -> dict:
        return {
            "id": self.id, "created_at": self.created_at, "finished_at": self.finished_at, "status": self.status,
            "mode": self.mode, "step": self.step, "error": self.error, "title": self.title,
            "header": self.header.model_dump(), "files": self.files, "inferred_subject": self.inferred_subject,
            "has_pdf": (self.dir / "out.pdf").exists(), "has_report": (self.dir / "report.json").exists(),
        }

    def save(self) -> None:
        d = self.to_dict()
        tmp = self.dir / "job.json.tmp"
        tmp.write_text(json.dumps(d, ensure_ascii=False, indent=1), encoding="utf-8")
        os.replace(tmp, self.dir / "job.json")

    @classmethod
    def load(cls, job_dir: Path) -> "Job | None":
        p = job_dir / "job.json"
        if not p.exists():
            return None
        try:
            d = json.loads(p.read_text(encoding="utf-8"))
        except (OSError, json.JSONDecodeError):
            return None
        job = cls(d["id"], job_dir, ExamHeader.model_validate(d.get("header", {})), d.get("files", []),
                  d.get("created_at", ""))
        job.status = d.get("status", "done")
        job.mode = d.get("mode", "full")
        job.step = d.get("step", "")
        job.error = d.get("error")
        job.finished_at = d.get("finished_at")
        job.inferred_subject = d.get("inferred_subject")
        if job.status in ("queued", "running"):
            job.status = "interrupted"
            job.error = "앱이 종료되어 작업이 중단되었습니다. '이어서 실행'을 누르면 저장된 부분부터 계속합니다."
        return job


class JobManager:
    def __init__(self, cfg: AppConfig, runner: ClaudeRunner | None, start_workers: bool = True):
        self.cfg = cfg
        self.runner = runner
        self.jobs: dict[str, Job] = {}
        self._lock = threading.Lock()
        for d in sorted(cfg.jobs_dir.iterdir()) if cfg.jobs_dir.exists() else []:
            if d.is_dir() and not d.name.startswith("_"):
                j = Job.load(d)
                if j:
                    self.jobs[j.id] = j
        self.q_full: queue.Queue = queue.Queue()
        self.q_render: queue.Queue = queue.Queue()
        if start_workers:
            for q, name in ((self.q_full, "pipeline"), (self.q_render, "render")):
                threading.Thread(target=self._worker, args=(q,), name=f"worker-{name}", daemon=True).start()

    # ------------------------------------------------ create / submit
    def new_id(self) -> str:
        return datetime.now().strftime("%Y%m%d-%H%M%S") + "-" + secrets.token_hex(2)

    def create(self, header: ExamHeader, uploads: list[tuple[str, bytes]]) -> Job:
        jid = self.new_id()
        jd = self.cfg.jobs_dir / jid
        (jd / "input").mkdir(parents=True)
        files = []
        for i, (name, data) in enumerate(uploads, 1):
            safe = safe_filename(name)
            stored = f"input/{i:02d}_{safe}"
            (jd / stored).write_bytes(data)
            files.append({"stored": stored, "name": os.path.basename(name) or safe})
        job = Job(jid, jd, header, files, datetime.now().isoformat(timespec="seconds"))
        job.save()
        with self._lock:
            self.jobs[jid] = job
        return job

    def submit(self, job: Job, mode: str = "full") -> None:
        job.status = "queued"
        job.mode = mode
        job.error = None
        job.save()
        job.emit({"type": "queued", "mode": mode, "message": "대기 중…"})
        (self.q_render if mode == "render" else self.q_full).put((job, mode))

    def get(self, jid: str) -> Job | None:
        return self.jobs.get(jid)

    def list(self) -> list[Job]:
        return sorted(self.jobs.values(), key=lambda j: j.created_at, reverse=True)

    # ------------------------------------------------ worker
    def _worker(self, q: queue.Queue) -> None:
        while True:
            job, mode = q.get()
            try:
                self.execute(job, mode)
            except Exception:  # noqa: BLE001
                log.exception("worker crashed")

    def execute(self, job: Job, mode: str) -> None:
        job.status = "running"
        job.mode = mode
        job.error = None
        job.save()
        job.emit({"type": "started", "mode": mode})
        t0 = time.monotonic()
        try:
            report = run_pipeline(job, self.cfg, self.runner, mode=mode)
            job.status = "done"
            job.finished_at = datetime.now().isoformat(timespec="seconds")
            job.emit({"type": "done", "status": "done", "seconds": round(time.monotonic() - t0, 1),
                      "pages": report.stats.pages_out, "calls": report.stats.claude_calls})
        except ClaudeAuthError as e:
            job.status = "error"
            job.error = str(e)
            job.emit({"type": "error", "message": job.error})
        except Exception as e:  # noqa: BLE001
            log.exception("job %s failed", job.id)
            job.status = "error"
            job.error = describe_exception(e)
            (job.dir / "error.txt").write_text(format_trace(e), encoding="utf-8")
            job.emit({"type": "error", "message": job.error})
        finally:
            job.save()
