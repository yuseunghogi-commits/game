from __future__ import annotations

import json
import re
import sys
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))

from app.config import AppConfig, load_config  # noqa: E402
from app.pipeline.claude_runner import ClaudeRateLimited, ClaudeResult, ClaudeRunner  # noqa: E402

FIXTURES = ROOT / "tests" / "fixtures"


def browser_available() -> bool:
    try:
        from playwright.sync_api import sync_playwright
        cfg = load_config()
        from app.pipeline.render import launch_browser
        with sync_playwright() as pw:
            b = launch_browser(pw, cfg)
            b.close()
        return True
    except Exception:  # noqa: BLE001
        return False


_BROWSER = None


def need_browser():
    global _BROWSER
    if _BROWSER is None:
        _BROWSER = browser_available()
    if not _BROWSER:
        pytest.skip("Playwright Chromium not available")


@pytest.fixture
def cfg(tmp_path) -> AppConfig:
    c = load_config()
    c.jobs_dir = tmp_path / "jobs"
    c.jobs_dir.mkdir()
    c.settings_file = tmp_path / "settings.json"
    c.claude.retries = 1
    return c


def load_fixture_page(name: str, n: int) -> dict:
    return json.loads((FIXTURES / name / f"page{n}.json").read_text(encoding="utf-8"))


class FakeRunner(ClaudeRunner):
    """Answers `claude -p` calls from fixtures instead of running the CLI.

    * extract prompts → tests/fixtures/<name>/page<N>.json (N = page index in the job)
    * redraw/revise prompts → the fixture SVG for that figure id (figures.json order)
    * verify prompts → match (or mismatch for ids in `mismatch`)
    * solve prompts → "③"
    Hooks: `fail_first` (labels whose first reply is invalid JSON), `rate_limit_once`.
    """

    def __init__(self, cfg, fixture: str = "physics", mismatch: set[str] | None = None,
                 fail_first: set[str] | None = None, rate_limit_once: bool = False):
        super().__init__(cfg.claude)
        self.fixture = fixture
        self.mismatch = mismatch or set()
        self.fail_first = set(fail_first or ())
        self.rate_limit_once = rate_limit_once
        self.calls: list[str] = []
        self._exe = "claude"
        self._help = "--tools --strict-mcp-config --no-session-persistence --effort"
        order = json.loads((FIXTURES / fixture / "figures.json").read_text(encoding="utf-8"))
        self.svgs = [(FIXTURES / fixture / f).read_text(encoding="utf-8") for f in order]

    def _invoke(self, call):  # noqa: D401
        self.calls.append(call.label)
        p = call.prompt
        if self.rate_limit_once:
            self.rate_limit_once = False
            raise ClaudeRateLimited("rate limited (test)", 0.05)
        if call.label in self.fail_first:
            self.fail_first.discard(call.label)
            return ClaudeResult(text="죄송하지만 JSON 이 아닙니다", duration=0.01)
        if "prompt: extract" in p or ("ORIGINAL TASK" in p and "transcribing ONE page" in p):
            m = re.search(r"page (\d+) of (\d+) of the uploaded file", p)
            n = int(m.group(1)) if m else 1
            data = json.loads((FIXTURES / self.fixture / f"page{n}.json").read_text(encoding="utf-8"))
            return ClaudeResult(text=json.dumps(data, ensure_ascii=False), duration=0.01)
        if "prompt: verify_svg" in p:
            fid = re.search(r"crops[/\\](f\d+)_view", p).group(1)
            if fid in self.mismatch:
                return ClaudeResult(text='{"match": false, "issues": ["눈금 4가 빠짐"]}', duration=0.01)
            return ClaudeResult(text='{"match": true, "issues": []}', duration=0.01)
        if "prompt: redraw_svg" in p or "prompt: revise_svg" in p:
            fid = re.search(r"crops[/\\](f\d+)_view", p).group(1)
            k = int(fid[1:]) - 1
            return ClaudeResult(text=self.svgs[k % len(self.svgs)], duration=0.01)
        if "prompt: solve" in p:
            return ClaudeResult(text='{"answer": "3", "explanation": "테스트", "confidence": "low"}', duration=0.01)
        raise AssertionError("unexpected prompt: " + p[:200])


@pytest.fixture
def fake_runner_factory():
    return FakeRunner
