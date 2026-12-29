import random
import uuid
from datetime import datetime
from zoneinfo import ZoneInfo

import pytest

from app import create_app
from app import services as S
from app.db import connect, transaction

from . import content_fixture

KST = ZoneInfo("Asia/Seoul")
NOON = int(datetime(2026, 3, 10, 12, 0, 0, tzinfo=KST).timestamp())


class Clock:
    def __init__(self, now=NOON):
        self.now = now

    def __call__(self):
        return self.now


class Script(random.Random):
    """random() returns the queued values first, then seeded values."""
    def __init__(self, *values, seed=1):
        super().__init__(seed)
        self.queue = list(values)

    def random(self):
        return self.queue.pop(0) if getattr(self, "queue", None) else super().random()

    def uniform(self, a, b):
        return a + (b - a) * self.random()


class Game:
    """Direct access to services for a throwaway database."""
    def __init__(self, tmp_path):
        content_fixture.write(tmp_path)
        self.clock = Clock()
        self.rng = Script()
        self.tmp = tmp_path
        self.app = create_app({
            "APP_ENV": "test", "DATABASE": str(tmp_path / "t.db"), "BACKUP_DIR": str(tmp_path / "bk"),
            "FAMILIES_PATH": str(tmp_path / "families.json"), "LINES_PATH": str(tmp_path / "lines.json"),
            "RNG": self.rng, "CLOCK": self.clock})
        self.content = self.app.extensions["content"]
        self.db = tmp_path / "t.db"
        self.conn = connect(self.db)

    def ctx(self, pid=0, rng=None, conn=None):
        return S.Ctx(conn or self.conn, self.content, rng or self.rng, self.clock.now, pid)

    def join(self, name):
        c = self.ctx()
        with transaction(self.conn):
            return S.create_player(c, name, "x")

    def act(self, pid, action, *rolls, rid=None, fp="f", conn=None, **kw):
        rng = Script(*rolls) if rolls else self.rng
        return S.run_action(self.ctx(pid, rng, conn), rid or str(uuid.uuid4()), fp, action, **kw)

    def sql(self, q, *a):
        return self.conn.execute(q, a).fetchall()

    def setup(self, pid, level=None, gold=None, shards=None, stored=None, family=None):
        """Test setup that keeps the ledger honest."""
        p = self.sql("SELECT * FROM players WHERE id=?", pid)[0]
        c = self.ctx(pid)
        S.pay(c, 0 if gold is None else gold - p["gold"], 0 if shards is None else shards - p["shards"], "test")
        if level is not None:
            self.sql("UPDATE swords SET level=? WHERE player_id=? AND slot=?", level, pid, p["active_slot"])
        if family is not None:
            self.sql("UPDATE swords SET family_id=? WHERE player_id=? AND slot=?", family, pid, p["active_slot"])
        if stored is not None:
            self.sql("INSERT OR REPLACE INTO swords VALUES (?,?,?,?,0)", pid,
                     3 - p["active_slot"], "w01" if stored == 21 else "n1", stored)

    def me(self, pid):
        return S.snapshot(self.ctx(pid))

    def dump(self):
        return list(self.conn.iterdump())

    def check_invariants(self):
        season = self.sql("SELECT season FROM room")[0][0]
        for p in self.sql("SELECT * FROM players"):
            g, s = self.sql("SELECT COALESCE(SUM(gold_delta),0), COALESCE(SUM(shard_delta),0) FROM ledger"
                            " WHERE player_id=? AND season=?", p["id"], season)[0]
            assert (g, s) == (p["gold"], p["shards"])
            assert p["gold"] >= 0 and p["shards"] >= 0
            swords = self.sql("SELECT * FROM swords WHERE player_id=?", p["id"])
            assert 1 <= len(swords) <= 2
            assert all(0 <= w["level"] <= 21 for w in swords)
            assert any(w["slot"] == p["active_slot"] for w in swords)
        assert not self.sql("PRAGMA foreign_key_check")


@pytest.fixture
def game(tmp_path):
    g = Game(tmp_path)
    yield g
    g.conn.close()


class Client:
    """Browser-like API client: sends Origin and a fresh request id."""
    def __init__(self, app, ip="10.0.0.1"):
        self.c = app.test_client()
        self.env = {"REMOTE_ADDR": ip}

    def post(self, path, json=None, rid=None, origin="http://localhost", headers=None):
        h = {"X-Request-Id": rid or str(uuid.uuid4()), "Origin": origin, **(headers or {})}
        h = {k: v for k, v in h.items() if v}
        return self.c.post("/api" + path, json=json, headers=h, environ_overrides=self.env)

    def get(self, path):
        return self.c.get("/api" + path, environ_overrides=self.env)

    def join(self, name, pin="123456", code="dev-invite"):
        return self.post("/auth/join", {"invite_code": code, "name": name, "pin": pin})


@pytest.fixture
def client(game):
    return lambda **kw: Client(game.app, **kw)
