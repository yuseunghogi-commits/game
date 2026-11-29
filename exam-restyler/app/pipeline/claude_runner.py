"""`claude -p` subprocess wrapper.

* Only the Claude Code CLI is used (Max subscription login) — never an API key.
  ``ANTHROPIC_API_KEY`` / ``ANTHROPIC_AUTH_TOKEN`` are removed from the child environment.
* A process-wide semaphore caps simultaneous calls (config ``claude.concurrency``, default 2).
* Retries with backoff, per-call timeout (process tree is killed), rate-limit detection with a
  global pause so every queued call waits together, JSON repair loop, JSONL call log.
"""
from __future__ import annotations

import hashlib
import json
import logging
import os
import re
import shutil
import signal
import subprocess
import sys
import threading
import time
from dataclasses import dataclass, field, replace
from datetime import datetime, timedelta
from pathlib import Path
from typing import Any, Callable, TypeVar

from pydantic import ValidationError

from ..config import ClaudeCfg

log = logging.getLogger(__name__)
T = TypeVar("T")

API_KEY_VARS = ("ANTHROPIC_API_KEY", "ANTHROPIC_AUTH_TOKEN")

API_KEY_ERROR_KO = (
    "환경 변수 ANTHROPIC_API_KEY 가 설정되어 있습니다.\n"
    "이 상태로 claude 를 실행하면 Max 구독이 아니라 API 사용량으로 과금됩니다.\n"
    "Windows 설정 > 시스템 > 정보 > 고급 시스템 설정 > 환경 변수 에서 ANTHROPIC_API_KEY 를 삭제한 뒤\n"
    "새 명령 프롬프트에서 다시 실행하세요. (일시적으로: set ANTHROPIC_API_KEY=)"
)


class ClaudeError(RuntimeError):
    pass


class ClaudeAuthError(ClaudeError):
    pass


class ClaudeTimeout(ClaudeError):
    pass


class ClaudeRateLimited(ClaudeError):
    def __init__(self, msg: str, wait_seconds: float):
        super().__init__(msg)
        self.wait_seconds = wait_seconds


class ClaudeOutputError(ClaudeError):
    pass


def api_key_problem() -> str | None:
    """Return the Korean abort message when ANTHROPIC_API_KEY is set (startup check)."""
    if os.environ.get("ANTHROPIC_API_KEY", "").strip():
        return API_KEY_ERROR_KO
    return None


def child_env() -> dict[str, str]:
    env = dict(os.environ)
    for k in API_KEY_VARS:
        env.pop(k, None)
    env.setdefault("PYTHONIOENCODING", "utf-8")
    return env


# ---------------------------------------------------------------- JSON helpers

_VALID_ESC = set('"\\/bfnrtu')


def _fix_backslashes(s: str) -> str:
    """Double backslashes that do not start a valid JSON escape (LaTeX like \\alpha, \\underline)."""
    out = []
    i = 0
    n = len(s)
    while i < n:
        ch = s[i]
        if ch == "\\" and i + 1 < n:
            nxt = s[i + 1]
            if nxt == "u" and not re.match(r"[0-9a-fA-F]{4}", s[i + 2:i + 6]):
                out.append("\\\\")
                i += 1
                continue
            if nxt in _VALID_ESC:
                out.append(s[i:i + 2])
                i += 2
                continue
            out.append("\\\\")
            i += 1
            continue
        out.append(ch)
        i += 1
    return "".join(out)


_CTRL_FIX = {"\x0c": "\\f", "\x08": "\\b", "\t": "\\t", "\r": "\\r"}
_MATH_SEG = re.compile(r"\$[^$]*\$")


def _restore_latex(obj: Any) -> Any:
    """Undo JSON escapes that silently ate LaTeX commands (\\frac → form feed + 'rac' …)."""
    if isinstance(obj, str):
        if any(c in obj for c in _CTRL_FIX):
            obj = "".join(_CTRL_FIX.get(c, c) for c in obj)
        if "$" in obj and "\n" in obj:
            obj = _MATH_SEG.sub(lambda m: m.group(0).replace("\n", "\\n"), obj)
        return obj
    if isinstance(obj, list):
        return [_restore_latex(x) for x in obj]
    if isinstance(obj, dict):
        return {k: _restore_latex(v) for k, v in obj.items()}
    return obj


def extract_json(text: str) -> Any:
    """Find and parse the JSON object in a model reply."""
    if text is None:
        raise ValueError("빈 응답")
    t = text.strip()
    fence = re.search(r"```(?:json)?\s*([\s\S]*?)```", t)
    if fence and "{" in fence.group(1):
        t = fence.group(1).strip()
    start = t.find("{")
    end = t.rfind("}")
    if start < 0 or end <= start:
        raise ValueError("응답에서 JSON 객체를 찾지 못했습니다")
    body = t[start:end + 1]
    last_err = None
    for candidate in (body, _fix_backslashes(body)):
        for c in (candidate, re.sub(r",(\s*[}\]])", r"\1", candidate)):
            try:
                return _restore_latex(json.loads(c))
            except json.JSONDecodeError as e:
                last_err = e
    raise ValueError(f"JSON 파싱 실패: {last_err}")


def format_validation_error(e: Exception, limit: int = 30) -> str:
    if isinstance(e, ValidationError):
        lines = []
        for err in e.errors()[:limit]:
            loc = ".".join(str(x) for x in err.get("loc", ()))
            lines.append(f"- {loc}: {err.get('msg')}")
        more = len(e.errors()) - limit
        if more > 0:
            lines.append(f"- … (+{more} more)")
        return "\n".join(lines)
    return f"- {e}"


# ---------------------------------------------------------------- rate limit parsing

_LIMIT_PATTERNS = re.compile(
    r"(usage limit|rate[ _-]?limit|limit reached|hit your limit|too many requests|\b429\b|overloaded|\b529\b|"
    r"resets? (at )?\d|quota|사용량 한도)",
    re.I,
)
_AUTH_PATTERNS = re.compile(
    r"(invalid api key|please run /login|not logged in|authentication[_ ]error|oauth token|"
    r"credit balance is too low|login required|unauthori[sz]ed|\b401\b)",
    re.I,
)


def parse_reset_wait(text: str, now: datetime | None = None, attempt: int = 0) -> float:
    """Seconds to wait before retrying after a rate-limit message."""
    now = now or datetime.now()
    m = re.search(r"\|(\d{10})\b", text)
    if m:
        return max(30.0, float(m.group(1)) - time.time() + 15)
    m = re.search(r"in (\d+)\s*(seconds?|secs?|minutes?|mins?|hours?)", text, re.I)
    if m:
        n = int(m.group(1))
        unit = m.group(2).lower()
        mult = 3600 if unit.startswith("h") else 60 if unit.startswith("m") else 1
        return max(15.0, n * mult + 10)
    m = re.search(r"resets?\s*(?:at\s*)?(\d{1,2})(?::(\d{2}))?\s*(am|pm)?", text, re.I)
    if m:
        h = int(m.group(1))
        mi = int(m.group(2) or 0)
        ap = (m.group(3) or "").lower()
        if ap == "pm" and h < 12:
            h += 12
        if ap == "am" and h == 12:
            h = 0
        target = now.replace(hour=h % 24, minute=mi, second=0, microsecond=0)
        if target <= now:
            target += timedelta(days=1)
        return (target - now).total_seconds() + 30
    return float([60, 120, 300, 600, 900][min(attempt, 4)])


# ---------------------------------------------------------------- call objects

@dataclass
class ClaudeCall:
    prompt: str
    label: str
    cwd: Path
    add_dirs: list[Path] = field(default_factory=list)
    allowed_tools: list[str] = field(default_factory=lambda: ["Read"])
    model: str = ""
    timeout: int = 180
    log_path: Path | None = None
    notify: Callable[[dict], None] | None = None
    stats: "CallStats | None" = None


@dataclass
class ClaudeResult:
    text: str
    duration: float
    cost_usd: float | None = None
    num_turns: int | None = None
    model: str | None = None


class CallStats:
    def __init__(self) -> None:
        self.lock = threading.Lock()
        self.calls = 0
        self.failures = 0
        self.seconds = 0.0

    def add(self, ok: bool, seconds: float) -> None:
        with self.lock:
            self.calls += 1
            self.seconds += seconds
            if not ok:
                self.failures += 1


# ---------------------------------------------------------------- runner

class ClaudeRunner:
    def __init__(self, cfg: ClaudeCfg):
        self.cfg = cfg
        self.sem = threading.BoundedSemaphore(max(1, cfg.concurrency))
        self._pause_lock = threading.Lock()
        self.pause_until = 0.0
        self._help: str | None = None
        self._exe: str | None = None
        self.active: dict[int, str] = {}
        self._active_lock = threading.Lock()
        self._seq = 0

    # -------------------------------------------------- environment checks
    @property
    def exe(self) -> str:
        if self._exe is None:
            found = shutil.which(self.cfg.executable)
            if not found:
                raise ClaudeError(
                    f"claude CLI 를 찾을 수 없습니다 ('{self.cfg.executable}'). Claude Code 를 설치하고 "
                    "터미널에서 `claude` 를 한 번 실행해 로그인하세요."
                )
            self._exe = found
        return self._exe

    def _platform_kwargs(self) -> dict:
        if sys.platform == "win32":
            return {"creationflags": subprocess.CREATE_NEW_PROCESS_GROUP}
        return {"start_new_session": True}

    def version(self) -> str:
        p = subprocess.run([self.exe, "--version"], capture_output=True, timeout=60, env=child_env(),
                           **self._platform_kwargs())
        out = (p.stdout or b"").decode("utf-8", "replace").strip()
        if p.returncode != 0 or not out:
            err = (p.stderr or b"").decode("utf-8", "replace").strip()
            raise ClaudeError(f"`claude --version` 실패: {err or out or p.returncode}")
        return out.splitlines()[0]

    def help_text(self) -> str:
        if self._help is None:
            try:
                p = subprocess.run([self.exe, "--help"], capture_output=True, timeout=60, env=child_env(),
                                   **self._platform_kwargs())
                self._help = (p.stdout or b"").decode("utf-8", "replace")
            except Exception:  # noqa: BLE001
                self._help = ""
        return self._help

    def supports(self, flag: str) -> bool:
        h = self.help_text()
        return bool(h) and re.search(rf"(^|\s|,){re.escape(flag)}\b", h) is not None

    # -------------------------------------------------- command line
    def build_args(self, call: ClaudeCall) -> list[str]:
        args = [self.exe, "-p", "--output-format", "json"]
        if call.allowed_tools:
            args += ["--allowedTools", ",".join(call.allowed_tools)]
            if self.supports("--tools"):
                args += ["--tools", ",".join(call.allowed_tools)]
        for d in call.add_dirs:
            args += ["--add-dir", str(d)]
        if call.model:
            args += ["--model", call.model]
        if self.cfg.effort and self.supports("--effort"):
            args += ["--effort", self.cfg.effort]
        i = 0
        extra = list(self.cfg.extra_args)
        while i < len(extra):
            a = extra[i]
            takes_value = i + 1 < len(extra) and not extra[i + 1].startswith("-")
            if a.startswith("--") and not self.supports(a):
                log.info("claude 가 %s 옵션을 지원하지 않아 생략합니다", a)
                i += 2 if takes_value else 1
                continue
            args.append(a)
            if takes_value:
                args.append(extra[i + 1])
                i += 1
            i += 1
        return args

    # -------------------------------------------------- low level
    def _kill(self, proc: subprocess.Popen) -> None:
        try:
            if sys.platform == "win32":
                subprocess.run(["taskkill", "/F", "/T", "/PID", str(proc.pid)], capture_output=True, timeout=30)
            else:
                os.killpg(proc.pid, signal.SIGKILL)
        except Exception:  # noqa: BLE001
            try:
                proc.kill()
            except Exception:  # noqa: BLE001
                pass

    def _invoke(self, call: ClaudeCall) -> ClaudeResult:
        args = self.build_args(call)
        t0 = time.monotonic()
        proc = subprocess.Popen(
            args, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
            cwd=str(call.cwd), env=child_env(), **self._platform_kwargs(),
        )
        try:
            out_b, err_b = proc.communicate(input=call.prompt.encode("utf-8"), timeout=call.timeout)
        except subprocess.TimeoutExpired:
            self._kill(proc)
            try:
                proc.communicate(timeout=10)
            except Exception:  # noqa: BLE001
                pass
            raise ClaudeTimeout(f"{call.timeout}초 안에 응답이 없어 중단했습니다")
        dur = time.monotonic() - t0
        out = out_b.decode("utf-8", "replace")
        err = err_b.decode("utf-8", "replace")
        data = None
        for line in reversed(out.strip().splitlines()):
            line = line.strip()
            if line.startswith("{"):
                try:
                    data = json.loads(line)
                    break
                except json.JSONDecodeError:
                    continue
        if data is None:
            try:
                data = json.loads(out)
            except json.JSONDecodeError:
                data = None
        if not isinstance(data, dict):
            blob = (err + "\n" + out).strip()[-1500:]
            if _AUTH_PATTERNS.search(blob):
                raise ClaudeAuthError("claude 로그인이 필요합니다. 터미널에서 `claude` 를 실행해 /login 하세요.\n" + blob)
            if _LIMIT_PATTERNS.search(blob):
                raise ClaudeRateLimited(blob, parse_reset_wait(blob))
            raise ClaudeError(f"claude 실행 실패 (코드 {proc.returncode}): {blob or '출력 없음'}")
        result_text = data.get("result")
        if data.get("is_error") or data.get("subtype") not in (None, "success"):
            msg = str(result_text or data.get("subtype") or "알 수 없는 오류")
            status = data.get("api_error_status")
            if _AUTH_PATTERNS.search(msg) or status in (401, 403):
                raise ClaudeAuthError("claude 로그인 상태를 확인하세요 (`claude` 실행 후 /login): " + msg[:500])
            if status in (429, 529) or _LIMIT_PATTERNS.search(msg):
                raise ClaudeRateLimited(msg[:500], parse_reset_wait(msg))
            raise ClaudeError(f"claude 오류: {msg[:800]}")
        model = None
        mu = data.get("modelUsage")
        if isinstance(mu, dict) and mu:
            model = next(iter(mu))
        return ClaudeResult(text=str(result_text or ""), duration=dur, cost_usd=data.get("total_cost_usd"),
                            num_turns=data.get("num_turns"), model=model)

    def _log(self, call: ClaudeCall, attempt: int, ok: bool, dur: float, res: ClaudeResult | None,
             error: str | None) -> None:
        if not call.log_path:
            return
        entry = {
            "ts": datetime.now().isoformat(timespec="seconds"),
            "label": call.label,
            "prompt_sha256": hashlib.sha256(call.prompt.encode("utf-8")).hexdigest()[:16],
            "prompt_chars": len(call.prompt),
            "attempt": attempt,
            "duration_s": round(dur, 2),
            "ok": ok,
            "model": res.model if res else (call.model or None),
            "turns": res.num_turns if res else None,
            "api_equiv_cost_usd": res.cost_usd if res else None,
            "error": error,
        }
        try:
            call.log_path.parent.mkdir(parents=True, exist_ok=True)
            with call.log_path.open("a", encoding="utf-8") as f:
                f.write(json.dumps(entry, ensure_ascii=False) + "\n")
        except OSError:
            pass

    def _emit(self, call: ClaudeCall, ev: dict) -> None:
        if call.notify:
            try:
                call.notify(ev)
            except Exception:  # noqa: BLE001
                log.exception("notify failed")

    def _wait_pause(self, call: ClaudeCall) -> None:
        while True:
            with self._pause_lock:
                remaining = self.pause_until - time.time()
            if remaining <= 0:
                return
            until = datetime.now() + timedelta(seconds=remaining)
            self._emit(call, {"type": "wait", "until": until.isoformat(timespec="seconds"),
                              "message": f"Claude 사용량 한도에 도달했습니다. {until:%H:%M} 까지 기다렸다가 자동으로 다시 시도합니다."})
            time.sleep(min(remaining, 20))

    def _set_pause(self, seconds: float) -> None:
        with self._pause_lock:
            self.pause_until = max(self.pause_until, time.time() + seconds)

    def active_labels(self) -> list[str]:
        with self._active_lock:
            return list(self.active.values())

    # -------------------------------------------------- public API
    def run(self, call: ClaudeCall) -> ClaudeResult:
        retries = max(0, self.cfg.retries)
        attempt = 0
        limit_hits = 0
        waited = 0.0
        max_wait = self.cfg.rate_limit_max_wait_minutes * 60
        backoff = 0.0
        while True:
            if backoff:
                time.sleep(backoff)
                backoff = 0.0
            self._wait_pause(call)
            with self.sem:
                with self._active_lock:
                    self._seq += 1
                    token = self._seq
                    self.active[token] = call.label
                self._emit(call, {"type": "claude", "state": "start", "label": call.label, "active": self.active_labels()})
                t0 = time.monotonic()
                try:
                    res = self._invoke(call)
                except ClaudeRateLimited as e:
                    dur = time.monotonic() - t0
                    self._log(call, attempt, False, dur, None, f"rate-limit: {e}")
                    if call.stats:
                        call.stats.add(False, dur)
                    limit_hits += 1
                    wait = min(e.wait_seconds, max(0.0, max_wait - waited))
                    if wait <= 0:
                        raise ClaudeError("Claude 사용량 한도 대기 시간이 설정값을 넘었습니다: " + str(e)) from e
                    waited += wait
                    self._set_pause(wait)
                    continue
                except ClaudeAuthError as e:
                    dur = time.monotonic() - t0
                    self._log(call, attempt, False, dur, None, str(e)[:300])
                    if call.stats:
                        call.stats.add(False, dur)
                    raise
                except ClaudeError as e:
                    dur = time.monotonic() - t0
                    self._log(call, attempt, False, dur, None, str(e)[:300])
                    if call.stats:
                        call.stats.add(False, dur)
                    if attempt >= retries:
                        raise
                    attempt += 1
                    self._emit(call, {"type": "log", "level": "warn",
                                      "message": f"{call.label}: {str(e)[:160]} — 다시 시도합니다 ({attempt}/{retries})"})
                    backoff = 5.0 * (3 ** (attempt - 1))
                    continue
                finally:
                    with self._active_lock:
                        self.active.pop(token, None)
                    self._emit(call, {"type": "claude", "state": "end", "label": call.label, "active": self.active_labels()})
                self._log(call, attempt, True, res.duration, res, None)
                if call.stats:
                    call.stats.add(True, res.duration)
                return res

    def run_json(self, call: ClaudeCall, parse: Callable[[str], T], max_repairs: int | None = None) -> T:
        """Run a call whose reply must parse/validate; on failure re-ask with the errors appended."""
        repairs = self.cfg.max_repairs if max_repairs is None else max_repairs
        res = self.run(call)
        text = res.text
        for i in range(repairs + 1):
            try:
                return parse(text)
            except (ValueError, ValidationError) as e:
                if i >= repairs:
                    raise ClaudeOutputError(f"{call.label}: 출력 검증 실패 — {format_validation_error(e)[:600]}") from e
                errors = format_validation_error(e)
                self._emit(call, {"type": "log", "level": "warn",
                                  "message": f"{call.label}: JSON 검증 실패, 오류를 알려주고 다시 요청합니다 ({i + 1}/{repairs})"})
                rcall = replace(call, prompt=repair_prompt(call.prompt, text, errors), label=f"{call.label} (수정 {i + 1})")
                text = self.run(rcall).text
        raise ClaudeOutputError(call.label)  # pragma: no cover


def repair_prompt(original_prompt: str, previous_output: str, errors: str) -> str:
    prev = previous_output if len(previous_output) < 60000 else previous_output[:60000] + "\n…(truncated)"
    return (
        "Your previous answer to the task below could not be used because it failed validation.\n\n"
        f"Validation errors:\n{errors}\n\n"
        "Fix exactly these problems. Keep all other content identical (same text, same order). "
        "Re-read the images only if an error requires checking the source. "
        "Return the complete corrected answer only — no explanations, no code fences.\n\n"
        "===== ORIGINAL TASK =====\n"
        f"{original_prompt}\n\n"
        "===== YOUR PREVIOUS ANSWER =====\n"
        f"{prev}\n"
    )
