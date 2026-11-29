import time
from datetime import datetime
from pathlib import Path

import pytest

from app.pipeline import claude_runner as cr
from app.pipeline.claude_runner import (
    ClaudeCall, ClaudeError, ClaudeOutputError, ClaudeRateLimited, ClaudeResult, ClaudeRunner, api_key_problem,
    child_env, extract_json, parse_reset_wait,
)
from app.schemas import SvgVerdict


def test_api_key_abort_message(monkeypatch):
    monkeypatch.setenv("ANTHROPIC_API_KEY", "sk-test")
    msg = api_key_problem()
    assert msg and "ANTHROPIC_API_KEY" in msg and "Max" in msg
    monkeypatch.delenv("ANTHROPIC_API_KEY")
    assert api_key_problem() is None


def test_child_env_strips_keys(monkeypatch):
    monkeypatch.setenv("ANTHROPIC_API_KEY", "sk-test")
    monkeypatch.setenv("ANTHROPIC_AUTH_TOKEN", "tok")
    env = child_env()
    assert "ANTHROPIC_API_KEY" not in env and "ANTHROPIC_AUTH_TOKEN" not in env


def test_extract_json_handles_fences_and_latex():
    raw = '설명입니다\n```json\n{"a": "$\\frac{1}{2}$ $\\theta$ $\\alpha$", "b": [1,2,],}\n```'
    d = extract_json(raw)
    assert d["a"] == "$\\frac{1}{2}$ $\\theta$ $\\alpha$"
    assert d["b"] == [1, 2]


def test_extract_json_keeps_real_newlines_outside_math():
    d = extract_json('{"t": "첫 줄\\n둘째 줄 $\\\\nu$"}')
    assert d["t"] == "첫 줄\n둘째 줄 $\\nu$"


def test_extract_json_errors():
    with pytest.raises(ValueError):
        extract_json("no json here")


def test_parse_reset_wait_variants():
    now = datetime(2026, 1, 1, 13, 0)
    assert 590 < parse_reset_wait(f"limit reached|{int(time.time()) + 600}") < 640
    assert parse_reset_wait("5-hour limit reached ∙ resets 3pm", now=now) == pytest.approx(2 * 3600 + 30)
    assert parse_reset_wait("try again in 2 minutes") == 130
    assert parse_reset_wait("overloaded", attempt=0) == 60


class ScriptedRunner(ClaudeRunner):
    def __init__(self, cfg, replies):
        super().__init__(cfg.claude)
        self.replies = list(replies)
        self.prompts = []
        self._exe = "claude"
        self._help = "--tools --strict-mcp-config"

    def _invoke(self, call):
        self.prompts.append(call.prompt)
        r = self.replies.pop(0)
        if isinstance(r, Exception):
            raise r
        return ClaudeResult(text=r, duration=0.01)


def _call(tmp_path: Path, **kw) -> ClaudeCall:
    return ClaudeCall(prompt="TASK", label="t", cwd=tmp_path, log_path=tmp_path / "log.jsonl", **kw)


def test_repair_loop_appends_validation_errors(cfg, tmp_path):
    r = ScriptedRunner(cfg, ['{"match": "maybe"}', '{"match": true, "issues": []}'])
    v = r.run_json(_call(tmp_path), lambda t: SvgVerdict.model_validate(extract_json(t)))
    assert v.match is True
    assert "failed validation" in r.prompts[1] and "match" in r.prompts[1] and "TASK" in r.prompts[1]


def test_repair_loop_gives_up(cfg, tmp_path):
    cfg.claude.max_repairs = 2
    r = ScriptedRunner(cfg, ["x", "y", "z"])
    with pytest.raises(ClaudeOutputError):
        r.run_json(_call(tmp_path), lambda t: SvgVerdict.model_validate(extract_json(t)))
    assert len(r.prompts) == 3


def test_retry_with_backoff_then_success(cfg, tmp_path, monkeypatch):
    monkeypatch.setattr(cr.time, "sleep", lambda s: None)
    r = ScriptedRunner(cfg, [ClaudeError("boom"), "ok"])
    assert r.run(_call(tmp_path)).text == "ok"
    lines = (tmp_path / "log.jsonl").read_text(encoding="utf-8").strip().splitlines()
    assert len(lines) == 2 and '"ok": false' in lines[0] and '"ok": true' in lines[1]


def test_rate_limit_pauses_and_resumes(cfg, tmp_path):
    events = []
    r = ScriptedRunner(cfg, [ClaudeRateLimited("limit", 0.2), "ok"])
    t0 = time.time()
    res = r.run(_call(tmp_path, notify=events.append))
    assert res.text == "ok" and time.time() - t0 >= 0.15
    assert any(e["type"] == "wait" for e in events)


def test_build_args_filters_unsupported_flags(cfg, tmp_path):
    cfg.claude.extra_args = ["--strict-mcp-config", "--no-such-flag", "--setting-sources", "user"]
    cfg.claude.model_extract = "sonnet"
    r = ScriptedRunner(cfg, [])
    args = r.build_args(_call(tmp_path, add_dirs=[tmp_path], model="sonnet"))
    assert args[:4] == ["claude", "-p", "--output-format", "json"]
    assert "--allowedTools" in args and "Read" in args and "--tools" in args
    assert "--strict-mcp-config" in args and "--no-such-flag" not in args and "--setting-sources" not in args
    assert args[args.index("--model") + 1] == "sonnet"
    assert args[args.index("--add-dir") + 1] == str(tmp_path)
