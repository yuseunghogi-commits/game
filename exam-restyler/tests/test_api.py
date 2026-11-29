import io
import json

from fastapi.testclient import TestClient

from app.main import create_app
from tests.conftest import FakeRunner


def client(cfg, runner=None, ok=True):
    status = {"ok": ok, "version": "2.x (test)", "error": None if ok else "missing"}
    app = create_app(cfg, runner, status, start_workers=False)
    return TestClient(app), app


def test_health_and_settings(cfg, monkeypatch):
    monkeypatch.delenv("ANTHROPIC_API_KEY", raising=False)
    c, _ = client(cfg, FakeRunner(cfg))
    h = c.get("/api/health").json()
    assert h["claude"]["ok"] and h["api_key_problem"] is None and h["concurrency"] == cfg.claude.concurrency
    s = c.get("/api/settings").json()
    assert s["paper"] == "B4" and "exam_name" in s
    assert "시험지 변환기" in c.get("/").text


def test_create_job_saves_settings_and_lists(cfg):
    c, app = client(cfg, FakeRunner(cfg))
    header = {"school_year": "2026", "exam_name": "1학기 1차 고사", "grade": "2", "subject": "경제"}
    r = c.post("/api/jobs", data={"header": json.dumps(header, ensure_ascii=False), "start": "false"},
               files=[("files", ("시험.png", io.BytesIO(b"\x89PNG fake"), "image/png"))])
    assert r.status_code == 200, r.text
    jid = r.json()["id"]
    assert json.loads(cfg.settings_file.read_text(encoding="utf-8"))["subject"] == "경제"
    jobs = c.get("/api/jobs").json()
    assert jobs[0]["id"] == jid and jobs[0]["title"] == "2학년 경제"
    d = c.get(f"/api/jobs/{jid}").json()
    assert d["files"][0]["name"] == "시험.png" and d["status"] == "queued"
    assert c.get(f"/api/jobs/{jid}/pdf").status_code == 404
    # cannot re-render before extraction exists
    assert c.post(f"/api/jobs/{jid}/rerender", json={}).status_code == 409


def test_rejects_bad_uploads(cfg):
    c, _ = client(cfg, FakeRunner(cfg))
    r = c.post("/api/jobs", data={"header": "{}"}, files=[("files", ("a.exe", io.BytesIO(b"x"), "application/octet-stream"))])
    assert r.status_code == 400


def test_no_claude_means_no_jobs(cfg):
    c, _ = client(cfg, None, ok=False)
    r = c.post("/api/jobs", data={"header": "{}"}, files=[("files", ("a.pdf", io.BytesIO(b"%PDF"), "application/pdf"))])
    assert r.status_code == 503


def test_file_endpoint_blocks_traversal(cfg):
    c, app = client(cfg, FakeRunner(cfg))
    r = c.post("/api/jobs", data={"header": "{}", "start": "false"},
               files=[("files", ("a.pdf", io.BytesIO(b"%PDF"), "application/pdf"))])
    jid = r.json()["id"]
    assert c.get(f"/api/jobs/{jid}/files/input/01_a.pdf").status_code == 404
    assert c.get(f"/api/jobs/{jid}/files/qa/..%2Fjob.json").status_code == 404
