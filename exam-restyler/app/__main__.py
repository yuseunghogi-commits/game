"""`python -m app` — startup checks, then serve the web UI on 127.0.0.1 and open the browser."""
from __future__ import annotations

import argparse
import logging
import socket
import sys
import threading
import webbrowser


def _print_box(msg: str) -> None:
    line = "=" * 72
    print(f"\n{line}\n{msg}\n{line}\n", file=sys.stderr, flush=True)


def main() -> int:
    ap = argparse.ArgumentParser(prog="exam-restyler")
    ap.add_argument("--port", type=int, default=None)
    ap.add_argument("--no-browser", action="store_true")
    args = ap.parse_args()

    logging.basicConfig(level=logging.INFO, format="%(asctime)s %(levelname)s %(name)s: %(message)s")
    for noisy in ("uvicorn.access",):
        logging.getLogger(noisy).setLevel(logging.WARNING)

    from .config import load_config
    from .pipeline.claude_runner import api_key_problem

    # 1) billing safeguard
    problem = api_key_problem()
    if problem:
        _print_box("[중단] " + problem)
        return 1

    cfg = load_config()
    from .main import build_runner, create_app

    # 2) claude CLI present?
    runner, status = build_runner(cfg)
    if runner is None:
        _print_box(
            "[중단] claude CLI 를 실행할 수 없습니다.\n"
            f"  원인: {status['error']}\n"
            "  1) Claude Code 를 설치하세요 (https://claude.ai/download 또는 PowerShell 에서\n"
            "     irm https://claude.ai/install.ps1 | iex)\n"
            "  2) 새 명령 프롬프트에서 `claude` 를 실행해 Max 계정으로 로그인(/login)하세요.\n"
            "  3) 이 창을 닫고 run.bat 을 다시 실행하세요."
        )
        return 1
    print(f"claude CLI: {status['version']}  (동시 호출 {cfg.claude.concurrency}개)", flush=True)

    port = args.port or cfg.server.port
    host = "127.0.0.1"
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
        if s.connect_ex((host, port)) == 0:
            _print_box(f"[알림] 포트 {port} 가 이미 사용 중입니다. 이미 실행 중이면 브라우저에서 http://{host}:{port} 를 여세요.")
            if cfg.server.open_browser and not args.no_browser:
                webbrowser.open(f"http://{host}:{port}")
            return 0

    app = create_app(cfg, runner, status)
    url = f"http://{host}:{port}"
    print(f"\n  Exam Restyler 실행 중: {url}\n  (이 창을 닫으면 종료됩니다)\n", flush=True)
    if cfg.server.open_browser and not args.no_browser:
        threading.Timer(1.5, lambda: webbrowser.open(url)).start()

    import uvicorn
    uvicorn.run(app, host=host, port=port, log_level="warning")
    return 0


if __name__ == "__main__":
    sys.exit(main())
