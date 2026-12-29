"""End-to-end play in a real browser (390x844) against a real server process.

The server runs with APP_ENV=test and TEST_SEED, which production refuses.
"""
import os
import socket
import sqlite3
import subprocess
import sys
import time
import urllib.request
from pathlib import Path

import pytest

from app.constants import ADVANCED_COST

pw = pytest.importorskip("playwright.sync_api")
ROOT = Path(__file__).resolve().parent.parent
PIN = "123456"


class Server:
    def __init__(self, tmp, seed):
        self.db, self.tmp = tmp / "game.db", tmp
        with socket.socket() as s:
            s.bind(("127.0.0.1", 0))
            self.port = s.getsockname()[1]
        self.url = f"http://localhost:{self.port}"
        self.seed, self.proc = seed, None
        self.start()

    def start(self, **env):
        self.stop()
        self.proc = subprocess.Popen(
            [sys.executable, "wsgi.py"], cwd=ROOT, stdout=subprocess.DEVNULL, stderr=open(self.tmp / "server.log", "a"),
            env={**os.environ, "APP_ENV": "test", "TEST_SEED": str(self.seed), "PORT": str(self.port),
                 "DATABASE": str(self.db), "BACKUP_DIR": str(self.tmp / "backups"), **env})
        for _ in range(100):
            try:
                return urllib.request.urlopen(self.url, timeout=1).read()
            except OSError:
                time.sleep(0.1)
        raise RuntimeError((self.tmp / "server.log").read_text())

    def stop(self):
        if self.proc:
            self.proc.terminate()
            self.proc.wait()

    def sql(self, q, *a):
        conn = sqlite3.connect(self.db, timeout=5)
        try:
            with conn:
                return conn.execute(q, a).fetchall()
        finally:
            conn.close()

    def give(self, name, level=None, gold=0, shards=0, stored=None, family="ember"):
        """Puts a player in a state that would take hours to reach. Ledger stays balanced."""
        pid, slot = self.sql("SELECT id, active_slot FROM players WHERE name=?", name)[0]
        self.sql("UPDATE players SET gold=gold+?, shards=shards+? WHERE id=?", gold, shards, pid)
        self.sql("INSERT INTO ledger (season, player_id, gold_delta, shard_delta, reason, created_at) VALUES (1,?,?,?,'test',0)", pid, gold, shards)
        if level is not None:
            self.sql("UPDATE swords SET level=?, family_id=? WHERE player_id=? AND slot=?", level, family, pid, slot)
        if stored is not None:
            self.sql("INSERT OR REPLACE INTO swords VALUES (?,?,'ember',?,0)", pid, 3 - slot, stored)

    def paid(self, name, reason="enhance"):
        return self.sql("SELECT COUNT(*) FROM ledger l JOIN players p ON p.id=l.player_id WHERE p.name=? AND reason=?", name, reason)[0][0]


@pytest.fixture
def server(tmp_path):
    s = Server(tmp_path, seed=7)
    yield s
    s.stop()


@pytest.fixture(scope="module")
def browser():
    with pw.sync_playwright() as p:
        fallback = "/opt/pw-browsers/chromium"
        path = os.environ.get("CHROMIUM_PATH") or (fallback if os.path.exists(fallback) else None)
        b = p.chromium.launch(executable_path=path)
        yield b
        b.close()


class Phone:
    def __init__(self, browser, server, name, workers="block", join=True):
        self.ctx = browser.new_context(viewport={"width": 390, "height": 844}, has_touch=True, is_mobile=True,
                                       locale="ko-KR", service_workers=workers)
        self.page = g = self.ctx.new_page()
        self.server, self.name, self.errors = server, name, []
        g.set_default_timeout(8000)
        g.on("pageerror", lambda e: self.errors.append(str(e)))
        g.goto(server.url)
        if join:
            g.fill("[name=invite_code]", "dev-invite")
            g.fill("[name=name]", name)
            g.fill("[name=pin]", PIN)
            g.click("[type=submit]")
            g.wait_for_selector("#enhance")

    def idle(self):
        self.page.wait_for_selector("body:not(.busy)")

    def me(self):
        return self.page.evaluate("fetch('/api/me').then(r => r.json())")["me"]

    def go(self, where):
        self.page.evaluate("h => { location.hash = h; }", where)

    def tap(self, selector):
        self.page.click(selector)
        self.idle()

    def meta(self):
        return self.page.inner_text(".stage .meta")

    def reload(self):
        self.page.reload()
        self.page.wait_for_selector("#tabs a")


@pytest.fixture
def phone(browser, server):
    made = []

    def make(name, **kw):
        made.append(Phone(browser, server, name, **kw))
        return made[-1]
    yield make
    errors = [e for p in made for e in p.errors]
    for p in made:
        p.ctx.close()
    assert not errors


def test_first_session(phone, server):
    a = phone("하늘")
    g = a.page
    a.tap("#attend")
    a.tap("#gift")
    assert g.locator("#attend, #gift").count() == 0
    assert a.me()["gold"] == 10_050_000 and a.me()["shards"] == 10_000
    assert "1,005만 골드" in g.inner_text("#top")

    seen = set()
    for _ in range(80):
        before = a.me()
        g.click("#enhance")
        if len(seen) < 2:
            # The answer is there long before the hammer stops, but nothing may change yet.
            time.sleep(0.25)
            assert g.inner_text(".stage .level") == f"+{before['active']['level']}"
            assert g.inner_text(".purse .num >> nth=0") != "" and "두드" in a.meta()
        else:
            g.mouse.click(195, 250)                      # skip to the reveal
        a.idle()
        after = a.me()
        assert g.inner_text(".stage .level") == f"+{after['active']['level']}"
        assert g.inner_text(".stage h1") == after["active"]["name"]
        for word in ("성공", "유지", "파괴"):
            if a.meta().startswith(word):
                seen.add(word)
        if {"성공", "파괴"} <= seen and after["active"]["level"] >= 3:
            break
    assert {"성공", "파괴"} <= seen

    before = a.me()
    a.tap("#sell")
    sold = a.me()
    assert sold["active"]["level"] == 0 and sold["gold"] > before["gold"]
    assert "팔았어요" in a.meta()

    a.tap("#enhance")
    first, purse = a.me()["active"], a.me()["shards"]
    a.tap("#swap")
    assert a.me()["stored"] == first and a.me()["active"]["level"] == 0
    a.tap("#swap")
    assert a.me()["active"] == first

    g.click("#advanced")
    assert g.locator("dialog .dist b").count() == 15 - first["level"]
    g.click("dialog [data-yes]")
    g.wait_for_selector("dialog", state="detached")
    a.idle()
    up = a.me()
    assert first["level"] < up["active"]["level"] <= 15
    assert up["shards"] == purse - ADVANCED_COST[first["level"]]
    a.reload()
    assert g.inner_text(".stage .level") == f"+{up['active']['level']}"
    gold, shards = server.sql("SELECT SUM(gold_delta), SUM(shard_delta) FROM ledger")[0]
    assert (gold, shards) == (up["gold"], up["shards"])


def test_two_friends(phone, server):
    a, b = phone("하늘"), phone("바다")
    server.give("하늘", level=11)
    server.give("바다", level=9)
    a.reload(), b.reload()
    a.go("battle")
    a.page.click(".rows .item:has-text('바다')")
    assert "87.5%" in a.page.inner_text("dialog") and "9,000" in a.page.inner_text("dialog")
    a.page.click("dialog [data-yes]")
    a.page.wait_for_selector("dialog.fight .ring .lost", timeout=6000)
    start = time.time()
    a.page.click("dialog.fight .btn")
    a.idle()
    b.go("more/feed")
    b.page.wait_for_selector(".feed li:has-text('+11 하늘이 +9 바다에게 도전')", timeout=10_000)
    assert time.time() - start < 10
    assert a.me()["daily"]["battles_left"] == 9 and b.me()["daily"]["battles_left"] == 10

    a.page.click("#auto")
    a.page.wait_for_selector("dialog.fight")
    a.page.click("dialog.fight .btn")                     # skip
    a.page.click("dialog.fight .btn")                     # close
    a.idle()
    assert a.me()["daily"]["battles_left"] == 8
    won, lost = server.sql("SELECT SUM(wins), SUM(losses) FROM players")[0]
    assert won == lost == 2

    # The defender hears about battles that happened while away.
    b.page.close()
    a.page.click("#auto")
    a.page.wait_for_selector("dialog.fight")
    a.page.click("dialog.fight .btn")
    a.page.click("dialog.fight .btn")
    b.page = b.ctx.new_page()
    b.page.goto(server.url)
    b.page.wait_for_selector("dialog:has-text('자리를 비운 사이')")
    b.page.click("dialog .btn")

    # Admin fever reaches everybody, with the admin's name in the feed.
    a.go("more/settings")
    a.page.click("#admin-unlock")
    a.page.fill("dialog input", "dev-admin")
    a.page.click("dialog [type=submit]")
    a.page.click("#admin-fever")
    a.page.click("dialog [data-yes]")
    b.page.wait_for_selector("#fever-left", timeout=10_000)
    assert "+10" not in b.page.inner_text(".odds-key") and "90%" in b.page.inner_text(".odds-key")
    b.go("ranking")
    b.page.wait_for_selector(".rows li")
    assert b.page.inner_text(".rows li >> nth=0").split("\n")[1] == "하늘"


def test_double_tap_and_bad_network(phone, server):
    a = phone("하늘")
    g = a.page
    box = g.locator("#enhance").bounding_box()
    x, y = box["x"] + 100, box["y"] + 25
    g.touchscreen.tap(x, y)
    g.touchscreen.tap(x, y)
    a.idle()
    time.sleep(0.4)
    assert server.paid("하늘") == 1

    # After a skipped reveal the next attempt is possible within 300 ms.
    gaps = []
    for _ in range(3):
        before = server.paid("하늘")
        g.touchscreen.tap(x, y)
        time.sleep(0.15)
        start = time.time()
        g.touchscreen.tap(x, y)                            # skip
        a.idle()
        gaps.append(time.time() - start)
        assert server.paid("하늘") == before + 1
        time.sleep(0.75)                                   # let a possible shatter finish
        a.idle()
    assert min(gaps) < 0.3

    # The answer gets lost on the way: same id again, charged once.
    ids, count = [], server.paid("하늘")

    def lose_first(route):
        ids.append(route.request.headers["x-request-id"])
        if len(ids) == 1:
            route.fetch()
            return route.abort()
        route.continue_()
    g.route("**/api/enhance", lose_first)
    g.click("#enhance")
    g.wait_for_selector("#net:has-text('연결 확인 중')")
    a.idle()
    assert len(ids) == 2 and ids[0] == ids[1] and server.paid("하늘") == count + 1
    g.unroute("**/api/enhance")

    # Offline: a clear message, no actions. Online again: play goes on.
    a.ctx.set_offline(True)
    g.wait_for_selector("#net:has-text('인터넷이 끊겼어요')")
    assert g.get_attribute("#enhance", "aria-disabled") == "true"
    g.click("#enhance", force=True)
    for button in ("#sell", "#advanced", "#swap", "#attend", "#gift"):
        assert g.get_attribute(button, "aria-disabled") == "true", button
        g.click(button, force=True)
    time.sleep(0.3)
    assert server.paid("하늘") == count + 1
    a.ctx.set_offline(False)
    g.wait_for_selector("#net", state="hidden")
    g.wait_for_selector("#enhance:not([aria-disabled])")
    a.tap("#enhance")
    assert server.paid("하늘") == count + 2


def test_top_levels_and_every_screen(phone, server):
    a = phone("하늘")
    g = a.page
    server.give("하늘", level=20, gold=50_000_000, shards=5_000, stored=20)
    a.reload()
    for _ in range(12):
        me = a.me()
        if me["active"]["level"] == 21:
            break
        if not me["stored"]:
            server.give("하늘", stored=20)
            a.reload()
        g.click("#fusion")
        assert "재료 검은 실패해도 사라져요" in g.inner_text("dialog") and "60%" in g.inner_text("dialog")
        g.click("dialog [data-yes]")
        g.wait_for_selector("dialog", state="detached")
        a.idle()
        after = a.me()
        assert after["stored"] is None and me["gold"] - after["gold"] == 1_000_000 and me["shards"] - after["shards"] == 100
        assert after["active"]["level"] in (20, 21)
    assert g.inner_text(".stage .level") == "+21" and g.locator("#enhance[aria-disabled]").count() == 1

    a.go("codex")
    g.wait_for_selector(".cells button")
    assert "???" in g.inner_text(".cells >> nth=0")
    g.click(".seg button:has-text('+21')")
    assert g.locator(".cells.months button").count() == 12 and g.locator(".cells.months .got").count() == 1
    g.click(".cells.months .got")
    g.click("dialog .btn")
    for tab, text in (("more/odds", "피버 때"), ("more/hall", "첫 시즌이 진행 중"), ("more/players", "하늘"),
                      ("more/player/1", "최고 기록"), ("more/feed", "합성"), ("ranking", "+21"), ("more", "명예의 전당"),
                      ("battle", "아직 다른 친구가 없어요")):
        a.go(tab)
        g.wait_for_selector(f"#screen:has-text('{text}')")
        assert g.evaluate("document.documentElement.scrollWidth <= innerWidth"), tab

    # A new season needs the right number and lands in the hall of fame.
    a.go("more/settings")
    g.click("#admin-unlock")
    g.fill("dialog input", "dev-admin")
    g.click("dialog [type=submit]")
    g.click("#admin-season")
    g.fill("dialog input", "9")
    g.click("dialog [type=submit]")
    g.wait_for_selector("#toasts p")
    assert a.me()["season"] == 1
    a.idle()
    g.click("#admin-season")
    g.fill("dialog input", "1")
    g.click("dialog [type=submit]")
    g.wait_for_selector("#toasts p:has-text('시즌 2')")
    a.go("more/hall")
    g.wait_for_selector("#screen:has-text('+21')")
    assert a.me()["gold"] == 50_000


def test_installable_shell(phone, server):
    a = phone("하늘", workers="allow")
    g = a.page
    m = g.evaluate("fetch('/manifest.webmanifest').then(r => r.json())")
    assert m["display"] == "standalone" and {i["purpose"] for i in m["icons"]} == {"any", "maskable"}
    for icon in m["icons"]:
        size = g.evaluate("s => new Promise((ok, no) => { const i = new Image(); i.onload = () => ok(`${i.naturalWidth}x${i.naturalHeight}`); i.onerror = no; i.src = s; })", icon["src"])
        assert size == icon["sizes"]
    g.evaluate("navigator.serviceWorker.ready.then(() => true)")
    a.reload()
    assert g.evaluate("!!navigator.serviceWorker.controller")
    cached = g.evaluate("caches.keys().then(async k => { const out = []; for (const n of k) for (const r of await (await caches.open(n)).keys()) out.push(new URL(r.url).pathname); return out; })")
    assert "/" in cached and "/static/js/main.js" in cached and not [p for p in cached if p.startswith("/api") or "dev" in p]

    # With no network at all the shell still opens and says what is wrong.
    server.stop()
    a.ctx.set_offline(True)
    g.reload()
    g.wait_for_selector("text=인터넷이 끊겼어요")
    a.ctx.set_offline(False)

    # A new release offers a button; the page never reloads by itself.
    server.start(APP_NAME="새담금질")
    g.goto(server.url)
    g.wait_for_selector("#tabs a")
    g.wait_for_selector(".update")
    assert g.title() == "담금질"
    g.click(".update")
    for _ in range(50):
        if g.title() == "새담금질":
            break
        time.sleep(0.1)
    assert g.title() == "새담금질"
