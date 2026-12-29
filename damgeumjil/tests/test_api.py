import sqlite3
import time
import uuid

import pytest

from app import config, create_app
from app import services as S

from .conftest import Script


def code(r):
    return r.status_code, r.get_json()["error"]["code"]


def test_join_login_logout(game, client):
    a = client()
    r = a.join("가람")
    assert r.status_code == 200 and r.get_json()["me"]["name"] == "가람"
    cookie = r.headers["Set-Cookie"]
    assert "HttpOnly" in cookie and "SameSite=Lax" in cookie and "Expires=" in cookie
    assert a.get("/me").status_code == 200
    a.post("/auth/logout")
    assert code(a.get("/me")) == (401, "AUTH_REQUIRED")
    assert a.post("/auth/login", {"name": "가람", "pin": "123456"}).status_code == 200
    assert "123456" not in game.sql("SELECT pin_hash FROM players")[0][0]


def test_join_rules(client):
    a = client()
    assert code(a.join("가람", code="nope")) == (403, "BAD_INVITE")
    for bad in ("가", "가" * 11, "a b", "<b>", "", None, 3):
        assert code(a.join(bad)) == (400, "BAD_NAME")
    for bad in ("12345", "1234567", "abcdef", "１２３４５６", 123456, None):
        assert code(a.join("가람", pin=bad)) == (400, "BAD_PIN")
    assert a.join("Garam").status_code == 200
    b = client(ip="10.0.0.2")
    assert code(b.join("garam", pin="000000")) == (409, "NAME_TAKEN")
    assert b.join("Garam").status_code == 200            # retry after a lost response
    for i in range(4):
        assert client(ip=f"10.0.1.{i}").join(f"친구{i}").status_code == 200
    assert code(client(ip="10.0.2.1").join("여섯째")) == (400, "ROOM_FULL")


def test_login_throttle(game, client):
    client().join("가람")
    b = client(ip="10.0.0.9")
    for _ in range(5):
        assert code(b.post("/auth/login", {"name": "가람", "pin": "000000"})) == (401, "LOGIN_FAILED")
    assert code(b.post("/auth/login", {"name": "가람", "pin": "123456"})) == (429, "TOO_MANY_ATTEMPTS")
    game.clock.now += 15 * 60
    assert b.post("/auth/login", {"name": "가람", "pin": "123456"}).status_code == 200


def test_ip_throttle(client):
    a = client(ip="10.9.9.9")
    for i in range(20):
        assert a.post("/auth/login", {"name": f"없음{i}", "pin": "000000"}).status_code == 401
    assert a.post("/auth/login", {"name": "다른이름", "pin": "000000"}).status_code == 429
    assert client(ip="10.9.9.8").post("/auth/login", {"name": "다른이름", "pin": "000000"}).status_code == 401


def test_csrf_and_request_id(client):
    a = client()
    a.join("가람")
    for origin in ("https://evil.example", "null", ""):
        assert code(a.post("/enhance", origin=origin)) == (403, "BAD_ORIGIN")
    assert code(a.post("/enhance", headers={"X-Request-Id": None})) == (400, "BAD_REQUEST_ID")
    assert code(a.post("/enhance", rid="not-a-uuid")) == (400, "BAD_REQUEST_ID")


def test_security_headers(game):
    r = game.app.test_client().get("/")
    csp = r.headers["Content-Security-Policy"]
    assert "default-src 'self'" in csp and "unsafe" not in csp


def test_all_endpoints_need_login(client):
    a = client()
    for p in ("/me", "/sync", "/players", "/players/1", "/ranking", "/codex", "/odds", "/hall"):
        assert a.get(p).status_code == 401, p
    for p in ("/enhance", "/sell", "/advanced", "/swap", "/fusion", "/battle", "/attend", "/gift",
              "/admin/unlock", "/admin/reset-pin", "/admin/fever", "/admin/season", "/admin/backup"):
        assert a.post(p, {}).status_code == 401, p


def test_action_shape_and_idempotency(client):
    a = client()
    a.join("가람")
    rid = str(uuid.uuid4())
    one = a.post("/enhance", rid=rid).get_json()
    assert set(one) == {"ok", "result", "me", "server_now", "last_event_id", "event_ids"}
    assert one["result"]["type"] == "enhance" and one["me"]["gold"] == 49_990
    assert a.post("/enhance", rid=rid).get_json() == one
    assert a.post("/enhance", rid=rid.upper()).get_json() == one
    assert code(a.post("/sell", rid=rid)) == (409, "REQUEST_CONFLICT")
    assert code(a.post("/battle", {"mode": "auto"}, rid=rid)) == (409, "REQUEST_CONFLICT")
    assert set(one["me"]["next"]["blocked"]) == {"enhance", "sell", "advanced", "swap", "fusion", "battle",
                                                 "attend", "gift"}


def test_errors_are_korean_with_details(game, client):
    a = client()
    a.join("가람")
    game.setup(1, gold=3)
    r = a.post("/enhance").get_json()
    assert r["ok"] is False and r["error"]["details"] == {"required": 10, "owned": 3}
    assert "골드가 7 모자라요" in r["error"]["message"]
    assert code(a.get("/nope")) == (404, "NOT_FOUND")
    assert code(a.get("/enhance")) == (405, "METHOD_NOT_ALLOWED")
    assert code(a.post("/battle", {"mode": "cheat"})) == (400, "BAD_REQUEST")
    assert code(a.post("/battle", [1])) == (400, "BAD_REQUEST")


def test_battle_and_sync_between_two(game, client):
    a, b = client(), client(ip="10.0.0.2")
    a.join("가람")
    b.join("나래")
    game.setup(1, level=9)
    game.setup(2, level=9)
    start = b.get("/me").get_json()["last_event_id"]
    foes = a.get("/players").get_json()["players"]
    assert foes[1]["win_rate"] == 50 and foes[1]["reward"] == 9000
    r = a.post("/battle", {"mode": "choose", "opponent_id": 2}).get_json()
    assert r["ok"]
    s = b.get(f"/sync?after={start}").get_json()
    assert [e["kind"] for e in s["events"]] == ["battle"] and s["events"][0]["name"] == "가람"
    assert len(s["notices"]) == 1
    assert b.get(f"/sync?after={s['last_event_id']}&seen={s['notices'][0]['id']}").get_json()["notices"] == []
    assert "gold" not in a.get("/players/2").get_json()["player"]
    assert a.get("/players/99").status_code == 404


def test_chat_and_unread_counts(game, client):
    a, b = client(), client(ip="10.0.0.2")
    a.join("가람")
    b.join("나래")
    rid = str(uuid.uuid4())
    first = a.post("/chat", {"text": "  다들 뭐 해?\u0000 "}, rid=rid).get_json()
    assert a.post("/chat", {"text": "  다들 뭐 해?\u0000 "}, rid=rid).get_json() == first     # sent once
    s = b.get("/sync?after=0").get_json()
    talk = [e for e in s["events"] if e["kind"] == "chat"]
    assert [(e["name"], e["text"]) for e in talk] == [("가람", "다들 뭐 해?")]
    assert first["event_ids"] == [talk[0]["id"]]

    def read(who):
        return {m["name"]: m["read"] for m in who.get("/me").get_json()["members"]}
    assert read(a) == {"가람": 0, "나래": 0}
    b.get(f"/sync?after={talk[0]['id']}&read={talk[0]['id']}")
    assert read(a) == {"가람": 0, "나래": talk[0]["id"]}
    b.get("/sync?read=999999")                                  # never further than what exists
    b.get("/sync?read=1")                                       # never backwards
    assert read(a)["나래"] == a.get("/me").get_json()["last_event_id"]

    for bad in ("", "   ", "\u0000", "가" * 301, None, 5, ["x"]):
        assert code(a.post("/chat", {"text": bad})) == (400, "BAD_MESSAGE")
    for i in range(7):
        assert a.post("/chat", {"text": f"{i}"}).status_code == 200
    assert code(a.post("/chat", {"text": "8"})) == (429, "TOO_FAST")
    assert b.post("/chat", {"text": "나는 괜찮지"}).status_code == 200
    game.clock.now += 11
    assert a.post("/chat", {"text": "이제 돼"}).status_code == 200
    assert a.get("/me").get_json()["me"]["gold"] == 50_000


def test_events_carry_what_a_phone_needs_to_draw(game, client):
    a, b = client(), client(ip="10.0.0.2")
    a.join("가람")
    b.join("나래")
    game.setup(1, level=12, shards=0)
    game.setup(2, level=3)
    a.post("/sell")
    game.setup(1, level=3)
    r = a.post("/battle", {"mode": "auto"}).get_json()
    events = {e["kind"]: e for e in b.get("/me").get_json()["events"]}
    fight = events["battle"]
    assert fight["id"] in r["event_ids"]
    assert fight["my_card"]["level"] == fight["foe_card"]["level"] == 3 and fight["my_card"]["name"]
    assert "my_family" not in fight


def test_admin(game, client, tmp_path):
    a, b = client(), client(ip="10.0.0.2")
    a.join("가람")
    b.join("나래")
    for p, body in (("/admin/fever", {}), ("/admin/season", {"season": 1}), ("/admin/backup", {}),
                    ("/admin/reset-pin", {"player_id": 2, "pin": "111111"})):
        assert code(a.post(p, body)) == (403, "ADMIN_ONLY")
    assert code(a.post("/admin/unlock", {"code": "x"})) == (403, "BAD_ADMIN_CODE")
    assert a.post("/admin/unlock", {"code": "dev-admin"}).get_json()["me"]["is_admin"]
    # A PIN reset logs out old devices.
    assert a.post("/admin/reset-pin", {"player_id": 2, "pin": "111111"}).status_code == 200
    assert b.get("/me").status_code == 401
    assert b.post("/auth/login", {"name": "나래", "pin": "111111"}).status_code == 200
    assert a.post("/admin/reset-pin", {"player_id": 1, "pin": "222222"}).status_code == 200
    assert a.get("/me").status_code == 200
    assert code(a.post("/admin/reset-pin", {"player_id": 9, "pin": "111111"})) == (404, "NOT_FOUND")
    assert a.post("/admin/fever").get_json()["me"]["fever_until"] == game.clock.now + 600
    assert code(a.post("/admin/fever")) == (400, "FEVER_ACTIVE")
    r = a.post("/admin/backup")
    assert r.data.startswith(b"SQLite format 3")
    rid = str(uuid.uuid4())
    assert code(a.post("/admin/season", {"season": 7})) == (400, "BAD_SEASON")
    r = a.post("/admin/season", {"season": 1}, rid=rid)
    assert r.get_json()["result"]["season"] == 2
    assert a.post("/admin/season", {"season": 1}, rid=rid).get_json() == r.get_json()
    assert a.get("/me").get_json()["me"]["season"] == 2
    assert len(a.get("/hall").get_json()["hall"]) == 2
    assert any("before-season-2" in p.name for p in (tmp_path / "bk").iterdir())
    kinds = [r["payload_json"] for r in game.sql("SELECT payload_json FROM events WHERE kind='admin'")]
    assert len(kinds) == 6 and not any("222222" in k or "111111" in k for k in kinds)
    game.check_invariants()


def test_daily_backup_keeps_seven(game, client, tmp_path):
    a = client()
    a.join("가람")
    for _ in range(10):
        game.clock.now += 86400
        a.get("/me")
        a.get("/me")
    files = sorted((tmp_path / "bk").glob("game-*.db"))
    assert len(files) == 7
    copy = sqlite3.connect(files[-1])
    assert copy.execute("SELECT name FROM players").fetchone()[0] == "가람"
    copy.close()


SECRETS = {"SECRET_KEY": "a" * 32, "INVITE_CODE": "b", "ADMIN_CODE": "c"}


def test_production_config(tmp_path, monkeypatch):
    for k in ("SECRET_KEY", "INVITE_CODE", "ADMIN_CODE", "TEST_SEED", "APP_ENV"):
        monkeypatch.delenv(k, raising=False)
    monkeypatch.setattr(config, "INSTANCE", tmp_path)
    with pytest.raises(config.ConfigError):
        config.load({})                                   # production is the default
    for k in SECRETS:
        with pytest.raises(config.ConfigError):
            config.load({**SECRETS, k: ""})
    with pytest.raises(config.ConfigError):
        config.load({**SECRETS, "SECRET_KEY": "dev-only-key"})
    for hook in ({"TEST_SEED": "1"}, {"RNG": Script()}, {"CLOCK": time.time}):
        for env in ("production", "development"):
            with pytest.raises(config.ConfigError):
                config.load({**SECRETS, "APP_ENV": env, **hook})
    app = create_app({**SECRETS, "DATABASE": str(tmp_path / "p.db"), "BACKUP_DIR": str(tmp_path / "b")})
    assert app.config["SESSION_COOKIE_SECURE"]
    assert app.test_client().get("/dev/sprites").status_code == 404
    monkeypatch.setenv("TEST_SEED", "5")
    with pytest.raises(config.ConfigError):
        config.load(SECRETS)


def test_tests_never_read_the_real_secrets(tmp_path, monkeypatch):
    for k in ("SECRET_KEY", "INVITE_CODE", "ADMIN_CODE", "TEST_SEED", "APP_ENV"):
        monkeypatch.delenv(k, raising=False)
    monkeypatch.setattr(config, "INSTANCE", tmp_path)
    (tmp_path / "config.py").write_text("".join(f"{k} = {v!r}\n" for k, v in SECRETS.items()))
    assert config.load({})["INVITE_CODE"] == SECRETS["INVITE_CODE"]
    assert config.load({"APP_ENV": "test"})["INVITE_CODE"] == "dev-invite"


def test_action_speed(game, client):
    a = client()
    a.join("가람")
    game.setup(1, gold=10 ** 9)
    a.post("/attend")
    times = []
    for _ in range(60):
        t = time.perf_counter()
        a.post("/enhance")
        times.append(time.perf_counter() - t)
    assert sorted(times)[len(times) // 2] < 0.05
    assert S.last_event_id(game.ctx(1)) > 0
