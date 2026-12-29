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

    def card(self, part=""):
        """The newest card from the host."""
        return self.page.locator(f".msg.them .card{part}").last

    def level(self):
        return self.page.inner_text(".who .lv")

    def say(self, text):
        self.page.fill(".say textarea", text)
        self.page.press(".say textarea", "Enter")

    def reload(self):
        self.page.reload()
        self.page.wait_for_selector("#enhance, #fusion")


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
    assert "어서 와요, 하늘" in g.inner_text(".msgs")
    a.tap("#attend")
    a.tap("#gift")
    assert g.locator("#attend, #gift").count() == 0
    assert a.me()["gold"] == 10_050_000 and a.me()["shards"] == 10_000
    assert "1,005만 골드" in g.inner_text(".purse")

    seen = set()
    for _ in range(80):
        before = a.me()
        g.click("#enhance")
        if len(seen) < 2:
            # The answer is there long before the hammer stops, but nothing may change yet.
            time.sleep(0.25)
            assert a.level() == f"+{before['active']['level']}"
            assert "두드" in a.card(" .tag").inner_text()
            assert a.card(" .lv").inner_text() == f"+{before['active']['level']}"
        else:
            g.mouse.click(195, 300)                      # skip to the reveal
        a.idle()
        after = a.me()
        assert a.level() == a.card(" .lv").inner_text() == f"+{after['active']['level']}"
        assert a.card(" .nm").inner_text() == after["active"]["name"] == g.inner_text(".who .nm")
        for word in ("성공", "유지", "파괴"):
            if a.card(" .tag").inner_text().startswith(word):
                seen.add(word)
        if {"성공", "파괴"} <= seen and after["active"]["level"] >= 3:
            break
    assert {"성공", "파괴"} <= seen

    before = a.me()
    a.tap("#sell")
    sold = a.me()
    assert sold["active"]["level"] == 0 and sold["gold"] > before["gold"]
    assert "팔았어요" in a.card().inner_text()

    a.say("강화")                                        # a typed command is the same as the button
    a.idle()
    first, purse = a.me()["active"], a.me()["shards"]
    assert first["level"] == 1 and server.sql("SELECT COUNT(*) FROM events WHERE kind='chat'")[0][0] == 0
    a.tap("#swap")
    assert a.me()["stored"] == first and a.me()["active"]["level"] == 0
    a.say("/교체")
    a.idle()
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
    assert a.level() == a.card(" .lv").inner_text() == f"+{up['active']['level']}"
    assert "상급강화" in a.card(" .tag").inner_text()       # the conversation survives a reload
    gold, shards = server.sql("SELECT SUM(gold_delta), SUM(shard_delta) FROM ledger")[0]
    assert (gold, shards) == (up["gold"], up["shards"])


def test_two_friends(phone, server):
    a, b = phone("하늘"), phone("바다")
    server.give("하늘", level=11)
    server.give("바다", level=9)
    a.reload(), b.reload()
    a.page.click("#battle")
    foe = a.page.locator(".foe:has-text('바다')").last
    assert "87.5%" in foe.inner_text() and "9,000" in foe.inner_text()
    foe.locator(".btn").click()
    a.page.wait_for_selector(".ring .lost", timeout=6000)
    a.idle()
    start = time.time()
    b.page.wait_for_selector(".msg .mini:has-text('+11 하늘이 +9 바다에게 도전')", timeout=10_000)
    assert time.time() - start < 10
    assert a.me()["daily"]["battles_left"] == 9 and b.me()["daily"]["battles_left"] == 10

    a.page.click("#battle")
    a.page.locator("#auto").last.click()
    a.page.wait_for_selector(".ring .go")
    a.page.mouse.click(195, 300)                          # skip
    a.idle()
    assert a.me()["daily"]["battles_left"] == 8
    won, lost = server.sql("SELECT SUM(wins), SUM(losses) FROM players")[0]
    assert won == lost == 2

    # The defender hears about battles that happened while away.
    b.page.close()
    a.go("friends")
    a.page.click(".rows .item:has-text('바다')")
    a.page.click("#duel")
    a.page.locator(".foe:has-text('바다') .btn").last.click()
    a.page.wait_for_selector(".ring .go")
    a.page.mouse.click(195, 300)
    a.idle()
    b.page = b.ctx.new_page()
    b.page.goto(server.url)
    b.page.wait_for_selector(".bubble:has-text('자리를 비운 사이')")

    # Admin fever reaches everybody, with the admin's name in the room.
    a.go("more/settings")
    a.page.click("#admin-unlock")
    a.page.fill("dialog input", "dev-admin")
    a.page.click("dialog [type=submit]")
    a.page.click("#admin-fever")
    a.page.click("dialog [data-yes]")
    b.page.wait_for_selector("#fever-left", timeout=10_000)
    assert "90%" in b.page.inner_text(".odds-key")
    b.page.wait_for_selector(".sys:has-text('관리자 하늘이 피버를')")
    b.go("ranking")
    b.page.wait_for_selector(".rows li")
    assert b.page.inner_text(".rows li >> nth=0").split("\n")[1] == "하늘"


def test_group_chat(phone, server):
    a, b = phone("하늘"), phone("바다")
    a.page.wait_for_selector(".count:has-text('2')", timeout=10_000)
    b.go("chats")
    nasty = "<img src=x onerror=alert(1)> 안녕"
    a.say(nasty)
    mine = a.page.locator(".msg.me").last
    a.page.wait_for_selector(".msg.me .n:text-is('1')")       # one friend has not read it
    assert mine.locator(".bubble").inner_text() == nasty
    b.page.wait_for_selector("#tabs .badge:text-is('1')", timeout=10_000)
    assert "안녕" in b.page.inner_text("#open-room")
    b.page.click("#open-room")
    b.page.wait_for_selector(".mark:has-text('여기까지 읽었어요')")
    theirs = b.page.locator(".msg.them:has(.name:text-is('하늘'))").last
    assert theirs.locator(".bubble").inner_text() == nasty and b.page.locator(".msgs img").count() == 0
    a.page.wait_for_selector(".msg.me .n:text-is('1')", state="detached", timeout=10_000)
    b.page.click("[aria-label='채팅 목록으로']")
    assert b.page.locator("#tabs .badge").count() == 0

    # Words inside a sentence are talk, not commands.
    a.say("강화 언제 해?")
    b.page.wait_for_selector("#tabs .badge", timeout=10_000)
    assert server.paid("하늘") == 0

    # A message whose answer got lost is not sent twice.
    ids = []

    def lose_first(route):
        ids.append(route.request.headers["x-request-id"])
        if len(ids) == 1:
            route.fetch()
            return route.abort()
        route.continue_()
    a.page.route("**/api/chat", lose_first)
    a.say("한 번만 가야 해")
    a.page.wait_for_selector(".msg.me:has-text('한 번만 가야 해') .n:text-is('1')")
    assert len(ids) == 2 and ids[0] == ids[1]
    assert server.sql("SELECT COUNT(*) FROM events WHERE payload_json LIKE '%한 번만%'")[0][0] == 1

    # When nothing works the message stays, with a button to send it again.
    a.page.unroute("**/api/chat")
    a.page.route("**/api/chat", lambda route: route.abort())
    a.say("이건 막혔어")
    a.page.wait_for_selector(".retry")
    a.page.unroute("**/api/chat")
    a.page.click(".retry")
    a.page.wait_for_selector(".retry", state="detached")
    a.page.wait_for_selector(".msg.me:has-text('이건 막혔어') .n:text-is('1')")
    assert server.sql("SELECT COUNT(*) FROM events WHERE payload_json LIKE '%막혔어%'")[0][0] == 1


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
    a.say("들려?")
    assert g.input_value(".say textarea") == "들려?"         # nothing typed is lost
    for button in ("#sell", "#advanced", "#swap", "#attend", "#gift"):
        assert g.get_attribute(button, "aria-disabled") == "true", button
        g.dispatch_event(button, "click")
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
    assert a.level() == "+21" and g.locator("#enhance[aria-disabled]").count() == 1

    a.go("codex")
    g.wait_for_selector(".cells button")
    assert "???" in g.inner_text(".cells >> nth=0")
    g.click(".seg button:has-text('+21')")
    assert g.locator(".cells.months button").count() == 12 and g.locator(".cells.months .got").count() == 1
    g.click(".cells.months .got")
    g.click("dialog .btn")
    for tab, text in (("more/odds", "피버 때"), ("more/hall", "첫 시즌이 진행 중"), ("friends", "아직 혼자예요"),
                      ("more/player/1", "최고 기록"), ("room", "합성"), ("ranking", "+21"), ("more", "명예의 전당"),
                      ("chats", "대장간")):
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
    g.wait_for_selector("#enhance")
    g.wait_for_selector(".update")
    assert g.title() == "담금질"
    g.click(".update")
    for _ in range(50):
        if g.title() == "새담금질":
            break
        time.sleep(0.1)
    assert g.title() == "새담금질"
