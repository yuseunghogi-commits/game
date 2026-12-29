import threading
import uuid
from datetime import datetime

import pytest

from app import admin
from app import constants as C
from app import rules as R
from app import services as S
from app.db import connect
from app.errors import GameError

from .conftest import KST

SUCCESS, DESTROY = 0.0, 0.9999


def fails(game, code, pid, action, **kw):
    before = game.dump()
    with pytest.raises(GameError) as e:
        game.act(pid, action, **kw)
    assert e.value.code == code
    assert game.dump() == before, "a refused action must not change the database"
    return e.value


def test_new_player(game):
    a = game.join("가람")
    me = game.me(a)
    assert me["gold"] == C.START_GOLD and me["shards"] == 0
    assert me["active"]["level"] == 0 and me["stored"] is None
    game.check_invariants()


def test_enhance_success_keep_destroy(game):
    a = game.join("가람")
    r = game.act(a, S.enhance, SUCCESS)["result"]
    assert (r["outcome"], r["from"], r["to"], r["cost"]) == ("success", 0, 1, 10)
    game.setup(a, level=9)
    r = game.act(a, S.enhance, 0.65)
    assert r["result"]["outcome"] == "keep" and r["me"]["active"]["level"] == 9
    assert r["me"]["gold"] == C.START_GOLD - 10 - 10_000
    r = game.act(a, S.enhance, DESTROY, 0.1)       # destroy, then shards drop
    assert r["result"]["outcome"] == "destroy" and r["result"]["old_sword"]["level"] == 9
    assert r["result"]["shards_gained"] == 18 and r["me"]["active"]["level"] == 0
    assert r["result"]["fever_started"] is False
    game.check_invariants()


def test_enhance_errors(game):
    a = game.join("가람")
    game.setup(a, gold=9)
    e = fails(game, "NOT_ENOUGH_GOLD", a, S.enhance)
    assert e.details == {"required": 10, "owned": 9}
    game.setup(a, level=20)
    fails(game, "MAX_LEVEL", a, S.enhance)
    game.setup(a, level=21)
    fails(game, "MAX_LEVEL", a, S.enhance)


def test_break_shard_cap(game):
    a = game.join("가람")
    game.setup(a, gold=10_000_000)
    got = []
    for _ in range(5):
        game.setup(a, level=15)
        got.append(game.act(a, S.enhance, DESTROY, 0.1, 0.99)["result"]["shards_gained"])
    assert got == [30, 30, 30, 10, 0]
    game.clock.now += 86400
    game.setup(a, level=15)
    assert game.act(a, S.enhance, DESTROY, 0.1, 0.99)["result"]["shards_gained"] == 30


def test_fever(game):
    a, b = game.join("가람"), game.join("나래")
    game.setup(a, level=10, gold=10_000_000)
    game.setup(b, level=10, gold=10_000_000)
    r = game.act(a, S.enhance, DESTROY, 0.9, 0.0)
    assert r["result"]["fever_started"] and not r["result"]["fever_applied"]
    until = game.clock.now + C.FEVER_SECONDS
    assert r["me"]["fever_until"] == until
    assert game.me(b)["next"]["odds"] == {"success": 75, "keep": 15, "destroy": 10}
    game.clock.now += 60                             # no stacking, no extension
    r = game.act(b, S.enhance, DESTROY, 0.9, 0.0)
    assert r["result"]["fever_applied"] and not r["result"]["fever_started"]
    assert r["me"]["fever_until"] == until
    game.setup(b, level=10)
    game.clock.now = until - 1
    assert game.me(b)["next"]["odds"]["success"] == 75
    game.clock.now = until
    assert game.me(b)["next"]["odds"]["success"] == 50


def test_sell(game):
    a = game.join("가람")
    fails(game, "CANNOT_SELL_ZERO", a, S.sell)
    game.setup(a, level=15, family="n0")
    r = game.act(a, S.sell)
    assert 2_700_000 <= r["result"]["price"] <= 3_300_000
    assert r["me"]["active"]["level"] == 0 and r["result"]["old_sword"]["level"] == 15
    assert game.sql("SELECT COUNT(*) FROM events WHERE kind='sell'")[0][0] == 1
    game.setup(a, level=12, family="h0")
    assert game.me(a)["next"]["confirm_sell"]
    assert 1_125_000 <= game.act(a, S.sell)["result"]["price"] <= 1_375_000
    game.check_invariants()


def test_advanced(game):
    a = game.join("가람")
    fails(game, "NOT_ENOUGH_SHARDS", a, S.advanced)
    game.setup(a, shards=10_000, level=5, family="n0")
    r = game.act(a, S.advanced)
    to = r["result"]["to"]
    assert 6 <= to <= 15 and r["me"]["shards"] == 10_000 - 35
    levels = [x["level"] for x in game.sql("SELECT level FROM codex WHERE player_id=?", a)]
    assert levels == [to]                            # only the landing level
    game.setup(a, level=14)
    assert game.act(a, S.advanced)["result"]["to"] == 15
    fails(game, "ADVANCED_LEVEL_TOO_HIGH", a, S.advanced)


def test_swap(game):
    a = game.join("가람")
    game.setup(a, level=7)
    r = game.act(a, S.swap)
    assert r["me"]["active"]["level"] == 0 and r["me"]["stored"]["level"] == 7
    r = game.act(a, S.swap)
    assert r["me"]["active"]["level"] == 7 and r["me"]["stored"]["level"] == 0
    game.act(a, S.swap)
    game.act(a, S.sell) if game.me(a)["active"]["level"] else None
    game.check_invariants()


def test_fusion_errors_in_order(game):
    a = game.join("가람")
    game.setup(a, level=19)
    fails(game, "FUSION_NEEDS_20", a, S.fusion)
    game.setup(a, level=20)
    fails(game, "FUSION_NEEDS_MATERIAL", a, S.fusion)
    game.setup(a, stored=9)
    fails(game, "FUSION_NEEDS_MATERIAL", a, S.fusion)
    game.setup(a, stored=10, gold=999_999)
    fails(game, "NOT_ENOUGH_GOLD", a, S.fusion)
    game.setup(a, gold=1_000_000)
    fails(game, "NOT_ENOUGH_SHARDS", a, S.fusion)


def test_fusion_outcomes(game):
    a = game.join("가람")
    game.setup(a, level=20, stored=21, gold=5_000_000, shards=500, family="n0")
    r = game.act(a, S.fusion, 0.81)
    assert r["result"]["outcome"] == "fail"
    assert r["me"]["active"]["level"] == 20 and r["me"]["active"]["family"] == "n0" and r["me"]["stored"] is None
    game.setup(a, stored=21)
    r = game.act(a, S.fusion, 0.79)
    assert r["result"]["outcome"] == "success" and r["me"]["stored"] is None
    assert r["me"]["active"]["level"] == 21 and r["me"]["active"]["family"].startswith("w")
    assert (r["me"]["gold"], r["me"]["shards"]) == (3_000_000, 300)
    assert "level_21" in r["result"]["new_badges"] and r["me"]["best_level"] == 21
    assert S.codex(game.ctx(a))["weapon_count"] == 1
    game.act(a, S.sell)
    game.check_invariants()


def test_battle_errors(game):
    a, b = game.join("가람"), game.join("나래")
    fails(game, "MY_SWORD_ZERO", a, S.battle, mode="auto")
    game.setup(a, level=5)
    fails(game, "NO_OPPONENT", a, S.battle, mode="auto")
    fails(game, "OPPONENT_ZERO", a, S.battle, mode="choose", opponent_id=b)
    for bad in (a, 99, None):
        fails(game, "BAD_OPPONENT", a, S.battle, mode="choose", opponent_id=bad)
    game.setup(b, level=5)
    for _ in range(10):
        game.act(a, S.battle, mode="auto")
    e = fails(game, "BATTLE_LIMIT", a, S.battle, mode="auto")
    assert e.details["next_reset"] == R.next_reset(game.clock.now)


def test_defender_is_paid_and_told(game):
    a, b = game.join("가람"), game.join("나래")
    game.setup(a, level=10)
    game.setup(b, level=12)
    gold_a, gold_b = game.me(a)["gold"], game.me(b)["gold"]
    r = game.act(a, S.battle, 0.999, mode="choose", opponent_id=b)
    assert r["result"]["outcome"] == "loss" and r["me"]["gold"] == gold_a and r["me"]["active"]["level"] == 10
    b_me = game.me(b)
    assert 18_000 <= b_me["gold"] - gold_b <= 22_000        # paid for the challenger's level
    assert b_me["daily"]["battles_left"] == 10 and r["me"]["daily"]["battles_left"] == 9
    assert (b_me["wins"], r["me"]["losses"]) == (1, 1)
    n = S.notices(game.ctx(b))
    assert len(n) == 1 and n[0]["won"] and n[0]["challenger"] == "가람"
    S.mark_seen(game.ctx(b), n[0]["id"])
    assert S.notices(game.ctx(b)) == []
    game.check_invariants()


def test_upset_badge(game):
    a, b = game.join("가람"), game.join("나래")
    game.setup(a, level=10)
    game.setup(b, level=13)
    r = game.act(a, S.battle, 0.0, mode="choose", opponent_id=b)["result"]
    assert r["upset"] and "upset" in r["new_badges"]


def test_auto_match_prefers_close_and_fresh(game):
    a, b, c = game.join("가람"), game.join("나래"), game.join("다솜")
    game.setup(a, level=10)
    game.setup(b, level=10)
    game.setup(c, level=13)
    picks = [S._auto_opponent(game.ctx(a), 10) for _ in range(2000)]
    assert 0.84 < picks.count(b) / 2000 < 0.94          # 1 : 1/8
    for _ in range(3):
        game.act(a, S.battle, mode="choose", opponent_id=b)
    picks = [S._auto_opponent(game.ctx(a), 10) for _ in range(2000)]
    assert 0.44 < picks.count(b) / 2000 < 0.56          # 1/8 : 1/8


def test_daily_claims_and_midnight(game):
    a = game.join("가람")
    game.clock.now = int(datetime(2026, 3, 10, 23, 59, 59, tzinfo=KST).timestamp())
    r = game.act(a, S.attend)
    assert r["me"]["gold"] == C.START_GOLD + 10_000_000
    game.act(a, S.gift)
    e = fails(game, "ALREADY_CLAIMED", a, S.attend)
    assert e.details["next_reset"] == game.clock.now + 1
    fails(game, "ALREADY_CLAIMED", a, S.gift)
    game.clock.now += 1
    game.act(a, S.attend)
    assert game.act(a, S.gift)["me"]["shards"] == 20_000
    game.check_invariants()


def test_idempotency(game):
    a = game.join("가람")
    rid = str(uuid.uuid4())
    one, two = game.act(a, S.enhance, rid=rid), game.act(a, S.enhance, rid=rid)
    assert one == two and game.me(a)["gold"] == C.START_GOLD - 10
    with pytest.raises(GameError) as e:
        game.act(a, S.enhance, rid=rid, fp="other")
    assert e.value.code == "REQUEST_CONFLICT" and e.value.status == 409
    game.clock.now += 24 * 3600 + 1
    game.act(a, S.enhance)
    assert game.sql("SELECT COUNT(*) FROM requests")[0][0] == 1


def parallel(game, count, job):
    out, gate = [], threading.Barrier(count)

    def work(i):
        conn = connect(game.db)
        gate.wait()
        try:
            out.append(job(i, conn))
        except GameError as e:
            out.append(e.code)
        finally:
            conn.close()
    threads = [threading.Thread(target=work, args=(i,)) for i in range(count)]
    [t.start() for t in threads]
    [t.join() for t in threads]
    return out


def test_same_request_ten_times_in_parallel(game):
    a = game.join("가람")
    rid = str(uuid.uuid4())
    out = parallel(game, 10, lambda i, conn: game.act(a, S.enhance, rid=rid, conn=conn))
    assert len(out) == 10 and all(o == out[0] for o in out)
    assert game.me(a)["gold"] == C.START_GOLD - 10


def test_twenty_parallel_with_gold_for_three(game):
    a = game.join("가람")
    # At +19 one attempt costs 500,000. 0.5 always means keep there, so the level stays.
    game.setup(a, level=19, gold=1_500_000)
    out = parallel(game, 20, lambda i, conn: game.act(a, S.enhance, 0.5, conn=conn))
    assert sum(isinstance(o, dict) for o in out) == 3 and out.count("NOT_ENOUGH_GOLD") == 17
    assert game.me(a)["gold"] == 0
    assert game.sql("SELECT COUNT(*) FROM ledger WHERE reason='enhance'")[0][0] == 3
    game.check_invariants()


def test_lines_do_not_repeat(game):
    a = game.join("가람")
    game.setup(a, level=17, gold=10 ** 9)
    lines = [game.act(a, S.enhance, 0.5, 0.0)["result"]["line"] for _ in range(20)]
    for i in range(1, 20):
        assert lines[i] not in lines[max(0, i - 5):i]
    assert lines[0].startswith("keep-") and lines[5].startswith("keep_streak")


def test_codex_and_family_badges(game):
    a = game.join("가람")
    game.setup(a, gold=10 ** 9, family="n0", level=0)
    seen = set()
    for _ in range(20):
        seen |= set(game.act(a, S.enhance, SUCCESS)["result"]["new_badges"])
    assert {"level_10", "level_15", "level_20", "codex_10", "family_complete"} <= seen
    c = S.codex(game.ctx(a))
    assert c["count"] == 20 and c["families"][0]["names"][19] == "이름0-20"
    assert c["families"][1]["names"] == [None] * 20 and c["families"][3]["title"] == "???"


def test_ranking(game):
    a, b, c = game.join("가람"), game.join("나래"), game.join("다솜")
    for p, lv, at in ((a, 7, 50), (b, 9, 90), (c, 9, 80)):
        game.sql("UPDATE swords SET level=?, level_at=? WHERE player_id=?", lv, at, p)
    r = S.ranking(game.ctx(a))
    assert [x["id"] for x in r["enhance"]] == [c, b, a] and r["battle"] == []
    game.act(a, S.battle, 0.0, mode="choose", opponent_id=b)
    assert [x["id"] for x in S.ranking(game.ctx(a))["battle"]] == [a, b]


def test_profile_hides_friends_money(game):
    a, b = game.join("가람"), game.join("나래")
    assert "gold" in S.profile(game.ctx(a), a)
    other = S.profile(game.ctx(a), b)
    assert "gold" not in other and "shards" not in other


def test_new_season(game):
    a, b = game.join("가람"), game.join("나래")
    game.act(a, admin.become_admin)
    fails(game, "ADMIN_ONLY", b, admin.new_season, season=1)
    game.setup(a, level=9, gold=123_456_789, shards=77, stored=12, family="n0")
    game.act(a, S.enhance, SUCCESS)
    fails(game, "BAD_SEASON", a, admin.new_season, season=2)
    r = game.act(a, admin.new_season, season=1)
    assert r["me"]["gold"] == C.START_GOLD and r["me"]["shards"] == 0 and r["me"]["season"] == 2
    assert r["me"]["active"]["level"] == 0 and r["me"]["stored"] is None
    hall = S.hall(game.ctx(a))
    assert {(h["name"], h["best_level"]) for h in hall} == {("가람", 10), ("나래", 0)}
    assert S.codex(game.ctx(a))["count"] == 1
    assert game.sql("SELECT COUNT(*) FROM badges WHERE player_id=? AND badge='level_10'", a)[0][0] == 1
    game.check_invariants()


def test_chat_does_not_disturb_the_forge(game):
    """Chat messages must not reset the keep streak or the memory of recent host lines."""
    p = game.join("가람")
    pid = p if isinstance(p, int) else 1
    game.setup(pid, level=15, gold=10 ** 9)
    seen = []
    for i in range(4):
        seen.append(game.act(pid, S.enhance, 0.6, 0.0)["result"]["line"])
        for _ in range(3):
            game.clock.now += 5
            game.act(pid, S.chat, text="ㅋㅋ")
    assert seen[-1] in game.content.lines["keep_streak"]


def test_migration_from_version_1(tmp_path):
    from app import db
    path = tmp_path / "old.db"
    conn = db.connect(path)
    with db.transaction(conn):
        db._migration_1(conn)
        conn.execute("PRAGMA user_version=1")
    conn.execute("INSERT INTO players (name, pin_hash, gold, created_at) VALUES ('가람', 'x', 7, 0)")
    db.migrate(path)
    row = conn.execute("SELECT gold, read_id FROM players").fetchone()
    assert tuple(row) == (7, 0) and conn.execute("PRAGMA user_version").fetchone()[0] == 2
