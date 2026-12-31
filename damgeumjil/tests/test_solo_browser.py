"""The version without a server in a real browser: inside a sandboxed frame, from a sub-folder, like the page it is published on."""
import functools
import http.server
import os
import sys
import threading
from pathlib import Path

import pytest

pw = pytest.importorskip("playwright.sync_api")
ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import make_solo  # noqa: E402

FRAME = """<!doctype html><link rel=icon href="data:,"><meta name=viewport content="width=device-width,initial-scale=1"><style>body{margin:0}iframe{border:0;width:100vw;height:100vh;display:block}</style>
<iframe src="page/index.html" sandbox="allow-scripts%s"></iframe>"""


@pytest.fixture(scope="module")
def site(tmp_path_factory):
    top = tmp_path_factory.mktemp("site")
    (top / "page").mkdir()
    (top / "page/index.html").write_text(make_solo.page(), encoding="utf-8")
    (top / "kept.html").write_text(FRAME % " allow-same-origin")
    (top / "sealed.html").write_text(FRAME % "")            # no storage at all, no forms

    class Quiet(http.server.SimpleHTTPRequestHandler):
        def log_message(self, *a): pass
        def end_headers(self):
            self.send_header("Access-Control-Allow-Origin", "*")      # a sealed frame has no origin of its own
            super().end_headers()
    srv = http.server.ThreadingHTTPServer(("127.0.0.1", 0), functools.partial(Quiet, directory=str(top)))
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    yield f"http://127.0.0.1:{srv.server_port}"
    srv.shutdown()


@pytest.fixture(scope="module")
def browser():
    with pw.sync_playwright() as p:
        fallback = "/opt/pw-browsers/chromium"
        b = p.chromium.launch(executable_path=os.environ.get("CHROMIUM_PATH") or (fallback if os.path.exists(fallback) else None))
        yield b
        b.close()


class Player:
    def __init__(self, browser, url, width=390, height=844):
        self.ctx = browser.new_context(viewport={"width": width, "height": height}, has_touch=True, is_mobile=True, locale="ko-KR")
        self.page, self.errors = self.ctx.new_page(), []
        self.ctx.set_default_timeout(8000)
        self.page.on("pageerror", lambda e: self.errors.append(str(e)))
        self.page.on("console", lambda m: m.type == "error" and self.errors.append(m.text))
        self.page.goto(url)
        self.f = self.page.frame_locator("iframe")
        self.f.locator("#enhance").wait_for()

    def idle(self):
        self.f.locator("body:not(.busy)").wait_for()

    def say(self, text):
        self.f.locator(".say textarea").fill(text)
        self.f.locator(".say .send").click()

    def enhance(self):
        self.idle()
        self.f.locator("#enhance").click()
        self.f.locator("body.busy").wait_for()
        self.f.locator(".talk").tap(position={"x": 60, "y": 60})      # jump to the result
        self.idle()

    def level(self):
        return int(self.f.locator(".pin .lv").first.inner_text()[1:])


def test_play_and_come_back(site, browser):
    a = Player(browser, f"{site}/kept.html")
    f = a.f
    assert "컴퓨터" in f.locator(".talk").inner_text()
    f.locator("#attend").click(); a.idle(); f.locator("#gift").click(); a.idle()
    for _ in range(3):
        a.enhance()                                                   # the first three never fail
    assert a.level() == 3
    a.say("강화"); f.locator("body.busy").wait_for(); a.idle()
    a.say("안녕 봇들")
    f.get_by_text("안녕 봇들").wait_for()
    f.locator("#advanced").click(); f.locator("dialog .btn.hot").click(); f.locator("body.busy").wait_for(); a.idle()
    top = a.level()
    f.locator("#swap").click(); a.idle(); assert a.level() == 0
    f.locator("#swap").click(); a.idle(); assert a.level() == top
    f.locator("#battle").click(); f.locator("#auto").click(); f.locator(".tag", has_text="승리").or_(f.locator(".tag", has_text="패배")).first.wait_for(); a.idle()
    f.locator("[aria-label='채팅방 서랍']").click(); f.locator("dialog a", has_text="설정").click()
    f.locator("#rename").click(); f.locator("dialog input").fill("하늘"); f.locator("dialog .hot").click()
    f.get_by_text("지금 이름은 하늘").wait_for()
    assert "브라우저에만" in f.locator("#screen").inner_text() and not f.locator("#logout, #install, #admin-unlock").count()
    f.locator("[aria-label='뒤로']").click(); f.locator("#enhance").wait_for()
    a.page.reload(); f.locator("#enhance").wait_for()
    assert a.level() == top
    f.get_by_text("안녕 봇들").wait_for()
    for tab, text in (("ranking", "봇 부채"), ("codex", "1,200"), ("friends", "하늘"), ("more", "더보기")):
        f.locator("body").evaluate("(_, t) => { location.hash = t; }", tab)
        f.locator("#screen", has_text=text).wait_for()
    assert not f.get_by_text("명예의 전당").count()
    f.locator("body").evaluate("() => { location.hash = 'more-settings'; }")
    f.locator("#restart").click(); f.locator("dialog .btn").last.click()
    f.locator("#attend").wait_for(); assert a.level() == 0
    assert not f.get_by_text("안녕 봇들").count() and not a.errors
    a.ctx.close()


def test_without_storage_or_forms(site, browser):
    a = Player(browser, f"{site}/sealed.html", 320, 568)
    a.enhance()
    assert a.level() == 1
    a.say("도움말")
    a.f.get_by_text("이렇게 보내면").wait_for()
    assert a.f.locator("body").evaluate("b => b.scrollWidth <= innerWidth") and not a.errors, a.errors
    a.ctx.close()
