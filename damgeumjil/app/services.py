"""One function per action. run_action() owns the transaction, the idempotency
record and the response; the action functions only validate and apply."""
import json
from dataclasses import dataclass, field

from . import constants as C
from . import rules
from .content import stage_of
from .db import transaction
from .errors import GameError

REQUEST_TTL = 24 * 3600
FEED_PAGE = 150
CHAT_MAX, CHAT_BURST, CHAT_WINDOW = 300, 8, 10     # characters; messages per seconds
CHAT_REPLY = '{"ok": true, "result": {"type": "chat"%'      # how a stored answer to a chat message starts


@dataclass
class Ctx:
    conn: object
    content: object
    rng: object
    now: int
    pid: int = 0
    recent: list = field(default_factory=list)
    new_badges: list = field(default_factory=list)
    event_ids: list = field(default_factory=list)

    @property
    def day(self):
        return rules.kst_day(self.now)

    def one(self, sql, *args):
        return self.conn.execute(sql, args).fetchone()

    def all(self, sql, *args):
        return self.conn.execute(sql, args).fetchall()

    def run(self, sql, *args):
        return self.conn.execute(sql, args)

    @property
    def room(self):
        return self.one("SELECT * FROM room WHERE id = 1")

    @property
    def fever(self):
        return self.room["fever_until"] > self.now

    def player(self, pid=None):
        return self.one("SELECT * FROM players WHERE id = ?", pid or self.pid)

    def swords(self, pid=None):
        """(equipped, stored) rows; stored may be None."""
        p = self.player(pid)
        rows = {r["slot"]: r for r in self.all("SELECT * FROM swords WHERE player_id = ?", p["id"])}
        return rows[p["active_slot"]], rows.get(3 - p["active_slot"])

    def daily(self, pid=None):
        pid = pid or self.pid
        row = self.one("SELECT * FROM daily WHERE player_id = ? AND day = ?", pid, self.day)
        return dict(row) if row else {"attended": 0, "gifted": 0, "battles": 0, "break_shards": 0}


# --- write helpers ----------------------------------------------------------
def pay(ctx, gold, shards, reason, pid=None):
    """Every currency change goes through here, so the ledger always adds up."""
    if not gold and not shards:
        return
    pid = pid or ctx.pid
    ctx.run("UPDATE players SET gold = gold + ?, shards = shards + ? WHERE id = ?", gold, shards, pid)
    ctx.run("INSERT INTO ledger (season, player_id, gold_delta, shard_delta, reason, created_at)"
            " VALUES (?, ?, ?, ?, ?, ?)", ctx.room["season"], pid, gold, shards, reason, ctx.now)


def bump_daily(ctx, column, amount=1):
    ctx.run("INSERT OR IGNORE INTO daily (player_id, day) VALUES (?, ?)", ctx.pid, ctx.day)
    ctx.run(f"UPDATE daily SET {column} = {column} + ? WHERE player_id = ? AND day = ?",
            amount, ctx.pid, ctx.day)


def feed(ctx, kind, pid=None, **payload):
    cur = ctx.run("INSERT INTO events (season, player_id, kind, payload_json, created_at) VALUES (?, ?, ?, ?, ?)",
                  ctx.room["season"], pid or ctx.pid, kind, json.dumps(payload, ensure_ascii=False), ctx.now)
    ctx.event_ids.append(cur.lastrowid)


def feed_sword(ctx, kind, family, level, **payload):
    """A feed row about one sword. The family lets every phone draw it."""
    feed(ctx, kind, sword=ctx.content.name(family, level), family=family, level=level, **payload)


def award(ctx, badge, pid=None):
    pid = pid or ctx.pid
    cur = ctx.run("INSERT OR IGNORE INTO badges (player_id, badge, got_at) VALUES (?, ?, ?)",
                  pid, badge, ctx.now)
    if cur.rowcount:
        feed(ctx, "badge", pid, badge=badge)
        if pid == ctx.pid:
            ctx.new_badges.append(badge)


def award_steps(ctx, prefix, value, steps, pid=None):
    for s in steps:
        if value >= s:
            award(ctx, f"{prefix}_{s}", pid)


def issue_sword(ctx, slot):
    family = rules.pick_family(ctx.content.families, ctx.now, ctx.rng)
    ctx.run("INSERT INTO swords (player_id, slot, family_id, level, level_at) VALUES (?, ?, ?, 0, ?)",
            ctx.pid, slot, family["id"], ctx.now)
    if family["hidden"]:
        award(ctx, "first_hidden")
    return ctx.content.sword(family["id"], 0, ctx.now)


def replace_active(ctx, sword):
    ctx.run("DELETE FROM swords WHERE player_id = ? AND slot = ?", ctx.pid, sword["slot"])
    return issue_sword(ctx, sword["slot"])


def reach_level(ctx, sword, level, family_id=None):
    """Move the equipped sword to a new level: record, codex, badges, hidden feed row."""
    fam = family_id or sword["family_id"]
    ctx.run("UPDATE swords SET level = ?, family_id = ?, level_at = ? WHERE player_id = ? AND slot = ?",
            level, fam, ctx.now, ctx.pid, sword["slot"])
    ctx.run("UPDATE players SET best_level = ?, best_family = ? WHERE id = ? AND best_level < ?",
            level, fam, ctx.pid, level)
    ctx.run("INSERT OR IGNORE INTO codex (player_id, family_id, level, first_at) VALUES (?, ?, ?, ?)",
            ctx.pid, fam, level, ctx.now)
    award_steps(ctx, "level", level, (10, 15, 20, 21))
    award_steps(ctx, "codex", codex_cells(ctx, ctx.pid), (10, 100, 300, 600, 1200))
    if level <= 20:
        done = ctx.one("SELECT COUNT(*) FROM codex WHERE player_id = ? AND family_id = ? AND level BETWEEN 1 AND 20",
                       ctx.pid, fam)[0]
        if done == 20:
            award(ctx, "family_complete")
    if ctx.content.is_hidden(fam) and sword["level"] < 5 <= level < 10:
        feed_sword(ctx, "hidden", fam, level)


def say(ctx, *categories):
    """A host line, avoiding the last 5 this player saw."""
    pool = [line for c in categories for line in ctx.content.lines[c]]
    seen = [r["result"].get("line") for r in ctx.recent[:5]]
    fresh = [line for line in pool if line not in seen] or pool
    return rules.pick_weighted(fresh, [1] * len(fresh), ctx.rng)


def need(ctx, gold=0, shards=0):
    p = ctx.player()
    if p["gold"] < gold:
        raise GameError("NOT_ENOUGH_GOLD", required=gold, owned=p["gold"])
    if p["shards"] < shards:
        raise GameError("NOT_ENOUGH_SHARDS", required=shards, owned=p["shards"])


# --- the transaction wrapper --------------------------------------------------
def run_action(ctx, request_id, fingerprint, action, **kwargs):
    with transaction(ctx.conn):
        old = ctx.one("SELECT fingerprint, response_json FROM requests WHERE player_id = ? AND request_id = ?",
                      ctx.pid, request_id)
        if old:
            if old["fingerprint"] != fingerprint:
                raise GameError("REQUEST_CONFLICT")
            return json.loads(old["response_json"])
        # Lazy cleanup: only looks at the oldest rows, so the cost stays constant.
        ctx.run("DELETE FROM requests WHERE rowid IN (SELECT rowid FROM requests ORDER BY rowid LIMIT 20)"
                " AND created_at < ?", ctx.now - REQUEST_TTL)
        rows = ctx.all("SELECT response_json FROM requests WHERE +player_id = ?"
                       " AND response_json NOT LIKE ? ORDER BY rowid DESC LIMIT 12", ctx.pid, CHAT_REPLY)
        ctx.recent = [json.loads(r[0]) for r in rows]
        result = action(ctx, **kwargs)
        result["new_badges"] = ctx.new_badges
        response = {"ok": True, "result": result, "me": snapshot(ctx),
                    "server_now": ctx.now, "last_event_id": last_event_id(ctx),
                    "event_ids": ctx.event_ids}
        ctx.run("INSERT INTO requests (player_id, request_id, fingerprint, response_json, created_at)"
                " VALUES (?, ?, ?, ?, ?)", ctx.pid, request_id, fingerprint,
                json.dumps(response, ensure_ascii=False), ctx.now)
    return response


# --- actions ------------------------------------------------------------------
def create_player(ctx, name, pin_hash):
    """Runs inside a transaction opened by auth.join."""
    cur = ctx.run("INSERT INTO players (name, pin_hash, gold, created_at) VALUES (?, ?, 0, ?)",
                  name, pin_hash, ctx.now)
    ctx.pid = cur.lastrowid
    pay(ctx, C.START_GOLD, 0, "start")
    issue_sword(ctx, 1)
    feed(ctx, "join")
    return ctx.pid


def _keep_streak(ctx):
    n = 0
    for r in ctx.recent:
        res = r["result"]
        if res["type"] != "enhance":
            continue
        if res["outcome"] != rules.KEEP:
            break
        n += 1
    return n


def enhance(ctx):
    sword, _ = ctx.swords()
    level = sword["level"]
    if level >= 20:
        raise GameError("MAX_LEVEL")
    cost = C.ENHANCE_COST[level]
    need(ctx, gold=cost)
    pay(ctx, -cost, 0, "enhance")
    fever = ctx.fever
    outcome = rules.roll_enhance(level, fever, ctx.rng)
    result = {"type": "enhance", "outcome": outcome, "from": level, "to": level, "cost": cost,
              "shards_gained": 0, "fever_started": False, "fever_applied": fever}
    name = ctx.content.name(sword["family_id"], level)
    if outcome == rules.SUCCESS:
        reach_level(ctx, sword, level + 1)
        result["to"] = level + 1
        if level + 1 >= 10:
            feed_sword(ctx, "success", sword["family_id"], level + 1)
        result["line"] = say(ctx, f"success_{stage_of(level + 1)}")
    elif outcome == rules.KEEP:
        result["line"] = say(ctx, "keep_streak" if _keep_streak(ctx) >= 3 else "keep")
    else:
        _destroy(ctx, sword, name, result)
    return result


def _destroy(ctx, sword, name, result):
    level = sword["level"]
    result["to"] = 0
    result["old_sword"] = ctx.content.sword(sword["family_id"], level)
    if level >= 7:
        feed_sword(ctx, "destroy", sword["family_id"], level)
    if level >= 15:
        award(ctx, "broke_15")
    shards = rules.break_shards(level, ctx.daily()["break_shards"], ctx.rng)
    if shards:
        pay(ctx, 0, shards, "break")
        bump_daily(ctx, "break_shards", shards)
        result["shards_gained"] = shards
    if rules.roll_fever(level, ctx.fever, ctx.rng):
        ctx.run("UPDATE room SET fever_until = ? WHERE id = 1", ctx.now + C.FEVER_SECONDS)
        ctx.run("UPDATE players SET fever_triggers = fever_triggers + 1 WHERE id = ?", ctx.pid)
        if ctx.player()["fever_triggers"] >= 5:
            award(ctx, "fever_5")
        feed(ctx, "fever", minutes=C.FEVER_SECONDS // 60)
        result["fever_started"] = True
    result["new_sword"] = replace_active(ctx, sword)
    result["line"] = say(ctx, "fever" if result["fever_started"] else
                         "new_hidden" if result["new_sword"]["hidden"] else
                         f"destroy_{stage_of(level)}")


def sell(ctx):
    sword, _ = ctx.swords()
    level, fam = sword["level"], sword["family_id"]
    if level < 1:
        raise GameError("CANNOT_SELL_ZERO")
    price = rules.sell_price(level, ctx.content.is_hidden(fam), ctx.rng)
    pay(ctx, price, 0, "sell")
    old = ctx.content.sword(fam, level)
    if price > 1_000_000:
        feed_sword(ctx, "sell", fam, level, price=price)
    new = replace_active(ctx, sword)
    line = "new_hidden" if new["hidden"] else "sell_high" if level >= 10 else "sell_low"
    return {"type": "sell", "outcome": "sold", "from": level, "to": 0, "price": price,
            "old_sword": old, "new_sword": new, "line": say(ctx, line)}


def advanced(ctx):
    sword, _ = ctx.swords()
    level = sword["level"]
    if level >= C.ADVANCED_MAX_LEVEL:
        raise GameError("ADVANCED_LEVEL_TOO_HIGH")
    cost = C.ADVANCED_COST[level]
    need(ctx, shards=cost)
    pay(ctx, 0, -cost, "advanced")
    to = rules.roll_advanced(level, ctx.rng)
    reach_level(ctx, sword, to)
    if to >= 10:
        feed_sword(ctx, "success", sword["family_id"], to, advanced=True)
    return {"type": "advanced", "outcome": "success", "from": level, "to": to,
            "shard_cost": cost, "line": say(ctx, f"success_{stage_of(to)}")}


def swap(ctx):
    active, stored = ctx.swords()
    other = 3 - active["slot"]
    issued = None
    if stored is None:
        issued = issue_sword(ctx, other)
    ctx.run("UPDATE players SET active_slot = ? WHERE id = ?", other, ctx.pid)
    return {"type": "swap", "outcome": "issued" if issued else "swapped",
            "from": active["level"], "to": 0 if issued else stored["level"], "new_sword": issued,
            "line": say(ctx, "new_hidden" if issued and issued["hidden"] else "swap")}


def fusion(ctx):
    active, stored = ctx.swords()
    _check_fusion(active, stored)
    need(ctx, C.SYNTH_GOLD, C.SYNTH_SHARDS)
    pay(ctx, -C.SYNTH_GOLD, -C.SYNTH_SHARDS, "fusion")
    material = ctx.content.sword(stored["family_id"], stored["level"])
    old = ctx.content.sword(active["family_id"], active["level"])
    ctx.run("DELETE FROM swords WHERE player_id = ? AND slot = ?", ctx.pid, stored["slot"])
    won = rules.roll_fusion(stored["level"], ctx.rng)
    if won:
        ids = [w["id"] for w in ctx.content.weapons]
        weapon = rules.pick_weighted(ids, [1] * len(ids), ctx.rng)
        reach_level(ctx, active, 21, family_id=weapon)
        feed_sword(ctx, "fusion_success", weapon, 21)
    else:
        feed_sword(ctx, "fusion_fail", active["family_id"], 20, material=stored["level"])
    return {"type": "fusion", "outcome": "success" if won else "fail", "from": 20, "to": 21 if won else 20,
            "cost": C.SYNTH_GOLD, "shard_cost": C.SYNTH_SHARDS, "old_sword": old, "material": material,
            "line": say(ctx, "fusion_success" if won else "fusion_fail")}


def _check_fusion(active, stored):
    if active["level"] != 20:
        raise GameError("FUSION_NEEDS_20")
    if stored is None or stored["level"] < C.SYNTH_MIN_MATERIAL:
        raise GameError("FUSION_NEEDS_MATERIAL")


def _check_battle(ctx):
    if ctx.daily()["battles"] >= C.BATTLES_PER_DAY:
        raise GameError("BATTLE_LIMIT", next_reset=rules.next_reset(ctx.now))
    mine, _ = ctx.swords()
    if mine["level"] < 1:
        raise GameError("MY_SWORD_ZERO")
    return mine


def _auto_opponent(ctx, my_level):
    rows = ctx.all(
        "SELECT p.id, s.level, (SELECT COUNT(*) FROM battles b WHERE b.challenger_id = ? AND b.day = ?"
        "   AND b.season = ? AND b.defender_id = p.id) AS fought"
        " FROM players p JOIN swords s ON s.player_id = p.id AND s.slot = p.active_slot"
        " WHERE p.id != ? AND s.level >= 1 ORDER BY p.id",
        ctx.pid, ctx.day, ctx.room["season"], ctx.pid)
    if not rows:
        raise GameError("NO_OPPONENT")
    weights = [rules.match_weight(my_level, r["level"], r["fought"]) for r in rows]
    return rules.pick_weighted([r["id"] for r in rows], weights, ctx.rng)


def battle(ctx, mode, opponent_id=None):
    mine = _check_battle(ctx)
    if mode == "auto":
        opponent_id = _auto_opponent(ctx, mine["level"])
    foe = ctx.player(opponent_id) if opponent_id and opponent_id != ctx.pid else None
    if foe is None:
        raise GameError("BAD_OPPONENT")
    theirs, _ = ctx.swords(foe["id"])
    if theirs["level"] < 1:
        raise GameError("OPPONENT_ZERO")
    me = ctx.player()
    my_level, foe_level = mine["level"], theirs["level"]
    bump_daily(ctx, "battles")
    i_won = rules.roll_battle(my_level, foe_level, ctx.rng)
    winner, loser = (me, foe) if i_won else (foe, me)
    win_level, lose_level = (my_level, foe_level) if i_won else (foe_level, my_level)
    reward = rules.battle_reward(lose_level, ctx.rng)
    pay(ctx, reward, 0, "battle_win" if i_won else "battle_defense", winner["id"])
    ctx.run("UPDATE players SET wins = wins + 1 WHERE id = ?", winner["id"])
    ctx.run("UPDATE players SET losses = losses + 1 WHERE id = ?", loser["id"])
    ctx.run("INSERT INTO battles (season, day, challenger_id, defender_id, challenger_level, defender_level,"
            " winner_id, reward, created_at) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)",
            ctx.room["season"], ctx.day, me["id"], foe["id"], my_level, foe_level, winner["id"], reward, ctx.now)
    upset = lose_level - win_level >= 3
    feed(ctx, "battle", opponent=foe["name"], won=i_won, my_level=my_level, foe_level=foe_level,
         my_family=mine["family_id"], foe_family=theirs["family_id"], reward=reward, upset=upset)
    award_steps(ctx, "wins", winner["wins"] + 1, (10, 50, 100), winner["id"])
    if upset:
        award(ctx, "upset", winner["id"])
    line = "upset" if i_won and upset else "battle_win" if i_won else "battle_loss"
    return {"type": "battle", "outcome": "win" if i_won else "loss", "mode": mode,
            "opponent": {"id": foe["id"], "name": foe["name"],
                         "sword": ctx.content.sword(theirs["family_id"], foe_level)},
            "my_sword": ctx.content.sword(mine["family_id"], my_level),
            "win_rate": rules.win_rate(my_level, foe_level) * 100, "reward": reward if i_won else 0,
            "foe_reward": 0 if i_won else reward, "upset": upset, "line": say(ctx, line)}


def _claim(ctx, column, gold, shards, kind):
    if ctx.daily()[column]:
        raise GameError("ALREADY_CLAIMED", next_reset=rules.next_reset(ctx.now))
    bump_daily(ctx, column)
    pay(ctx, gold, shards, kind)
    return {"type": kind, "outcome": "claimed", "gold": gold, "shards_gained": shards,
            "line": say(ctx, "attendance")}


def attend(ctx):
    return _claim(ctx, "attended", C.ATTENDANCE_GOLD, 0, "attend")


def gift(ctx):
    return _claim(ctx, "gifted", 0, C.DAILY_GIFT_SHARDS, "gift")


# --- read-only views ------------------------------------------------------------
def chat(ctx, text):
    """A message to everybody in the room. It never touches gold, swords or luck."""
    if not isinstance(text, str):
        raise GameError("BAD_MESSAGE", max=CHAT_MAX)
    text = "".join(ch for ch in text.replace("\r\n", "\n") if ch == "\n" or ch.isprintable()).strip()
    if not 1 <= len(text) <= CHAT_MAX:
        raise GameError("BAD_MESSAGE", max=CHAT_MAX)
    last = ctx.all("SELECT created_at FROM events WHERE id > ? AND player_id = ? AND kind = 'chat'"
                   " ORDER BY id DESC LIMIT ?", last_event_id(ctx) - 200, ctx.pid, CHAT_BURST)
    if len(last) == CHAT_BURST and last[-1]["created_at"] > ctx.now - CHAT_WINDOW:
        raise GameError("TOO_FAST")
    feed(ctx, "chat", text=text)
    return {"type": "chat", "outcome": "sent"}


def last_event_id(ctx):
    return ctx.one("SELECT COALESCE(MAX(id), 0) FROM events")[0]


def codex_cells(ctx, pid):
    return ctx.one("SELECT COUNT(*) FROM codex WHERE player_id = ? AND level BETWEEN 1 AND 20", pid)[0]


def _sword(ctx, row):
    return ctx.content.sword(row["family_id"], row["level"], row["level_at"]) if row else None


def _odds(level, fever):
    s, k, d = rules.effective_odds(level, fever)
    return {"success": s, "keep": k, "destroy": d}


def _blocked(check):
    try:
        check()
    except GameError as e:
        return {"code": e.code, "message": e.message}
    return None


def snapshot(ctx):
    p = ctx.player()
    active, stored = ctx.swords()
    level = active["level"]
    hidden = ctx.content.is_hidden(active["family_id"])
    room, daily = ctx.room, ctx.daily()
    fever = room["fever_until"] > ctx.now
    can_enhance, can_advance = level < 20, level < C.ADVANCED_MAX_LEVEL
    low, high = rules.sell_range(level, hidden)

    def stop(code):
        raise GameError(code)

    checks = {
        "enhance": lambda: need(ctx, gold=C.ENHANCE_COST[level]) if can_enhance else stop("MAX_LEVEL"),
        "sell": lambda: level < 1 and stop("CANNOT_SELL_ZERO"),
        "advanced": lambda: need(ctx, shards=C.ADVANCED_COST[level]) if can_advance
        else stop("ADVANCED_LEVEL_TOO_HIGH"),
        "swap": lambda: None,
        "fusion": lambda: (_check_fusion(active, stored), need(ctx, C.SYNTH_GOLD, C.SYNTH_SHARDS)),
        "battle": lambda: _check_battle(ctx),
        "attend": lambda: daily["attended"] and stop("ALREADY_CLAIMED"),
        "gift": lambda: daily["gifted"] and stop("ALREADY_CLAIMED"),
    }
    blocked = {k: _blocked(f) for k, f in checks.items()}
    if blocked["enhance"] and blocked["enhance"]["code"] == "NOT_ENOUGH_GOLD":
        pool = ctx.content.lines["no_gold"]
        blocked["enhance"]["line"] = pool[ctx.now // 60 % len(pool)]
    return {
        "id": p["id"], "name": p["name"], "is_admin": bool(p["is_admin"]),
        "gold": p["gold"], "shards": p["shards"], "wins": p["wins"], "losses": p["losses"],
        "best_level": p["best_level"],
        "active": _sword(ctx, active), "stored": _sword(ctx, stored),
        "daily": {"attended": bool(daily["attended"]), "gifted": bool(daily["gifted"]),
                  "battles_left": C.BATTLES_PER_DAY - daily["battles"], "battles_max": C.BATTLES_PER_DAY,
                  "break_shards": daily["break_shards"], "break_shards_cap": C.BREAK_SHARD_DAILY_CAP,
                  "attend_gold": C.ATTENDANCE_GOLD, "gift_shards": C.DAILY_GIFT_SHARDS,
                  "next_reset": rules.next_reset(ctx.now)},
        "season": room["season"], "fever_until": room["fever_until"],
        "next": {
            "odds": _odds(level, fever) if can_enhance else None,
            "cost": C.ENHANCE_COST[level] if can_enhance else None,
            "sell_min": low, "sell_max": high,
            "confirm_sell": level >= 15 or (hidden and level >= 10),
            "advanced_cost": C.ADVANCED_COST[level] if can_advance else None,
            "advanced_table": [{"level": t, "percent": round(w, 2)}
                               for t, w in rules.advanced_table(level)] if can_advance else [],
            "fusion": {"gold": C.SYNTH_GOLD, "shards": C.SYNTH_SHARDS, "min_material": C.SYNTH_MIN_MATERIAL,
                       "rate": rules.fusion_rate(stored["level"]) if stored else 0},
            "blocked": blocked,
        },
    }


def events_after(ctx, after=None):
    """Newest page when `after` is None, otherwise everything newer (newest page at most)."""
    rows = ctx.all("SELECT e.*, p.name FROM events e LEFT JOIN players p ON p.id = e.player_id"
                   " WHERE e.season = ? AND e.id > ? ORDER BY e.id DESC LIMIT ?",
                   ctx.room["season"], after or 0, FEED_PAGE)
    out = []
    for r in reversed(rows):
        e = {"id": r["id"], "player_id": r["player_id"], "name": r["name"], "kind": r["kind"],
             "at": r["created_at"], **json.loads(r["payload_json"])}
        for key, level in (("family", "level"), ("my_family", "my_level"), ("foe_family", "foe_level")):
            if key in e:
                e[key.replace("family", "card")] = _card(ctx, e.pop(key), e[level])
        out.append(e)
    return out


def _card(ctx, family, level):
    """Just enough to draw and name a sword."""
    s = ctx.content.sword(family, level)
    return {k: s[k] for k in ("family", "level", "name", "hidden", "month", "art")}


def members(ctx):
    """Everybody in the room: profile picture and how far they have read."""
    rows = ctx.all("SELECT p.id, p.name, p.read_id, s.family_id, s.level FROM players p JOIN swords s"
                   " ON s.player_id = p.id AND s.slot = p.active_slot ORDER BY p.id")
    return [{"id": r["id"], "name": r["name"], "read": r["read_id"],
             "sword": _card(ctx, r["family_id"], r["level"])} for r in rows]


def mark_read(ctx, up_to):
    """Remembers the newest message this player has seen. Writes only when it moves."""
    up_to = min(up_to, last_event_id(ctx))
    if ctx.player()["read_id"] < up_to:
        ctx.run("UPDATE players SET read_id = ? WHERE id = ? AND read_id < ?", up_to, ctx.pid, up_to)


def notices(ctx):
    rows = ctx.all("SELECT b.*, p.name FROM battles b JOIN players p ON p.id = b.challenger_id"
                   " WHERE b.defender_id = ? AND b.defender_seen = 0 ORDER BY b.id DESC LIMIT 30", ctx.pid)
    return [{"id": r["id"], "challenger": r["name"], "won": r["winner_id"] == ctx.pid, "reward": r["reward"],
             "my_level": r["defender_level"], "foe_level": r["challenger_level"], "at": r["created_at"]}
            for r in rows]


def mark_seen(ctx, up_to):
    ctx.run("UPDATE battles SET defender_seen = 1 WHERE defender_id = ? AND defender_seen = 0 AND id <= ?",
            ctx.pid, up_to)


def full_state(ctx, after=None):
    return {"ok": True, "me": snapshot(ctx), "events": events_after(ctx, after), "notices": notices(ctx),
            "members": members(ctx), "fever_until": ctx.room["fever_until"], "server_now": ctx.now, "last_event_id": last_event_id(ctx)}


def players(ctx):
    mine, _ = ctx.swords()
    out = []
    for p in ctx.all("SELECT * FROM players ORDER BY id"):
        active, _ = ctx.swords(p["id"])
        card = {"id": p["id"], "name": p["name"], "is_me": p["id"] == ctx.pid, "is_admin": bool(p["is_admin"]),
                "sword": _sword(ctx, active), "wins": p["wins"], "losses": p["losses"]}
        if p["id"] != ctx.pid:
            card["can_battle"] = active["level"] >= 1 and mine["level"] >= 1
            card["win_rate"] = rules.win_rate(mine["level"], active["level"]) * 100
            card["reward"] = C.BATTLE_REWARD.get(active["level"], 0)
        out.append(card)
    return out


def profile(ctx, pid):
    p = ctx.player(pid)
    if p is None:
        raise GameError("NOT_FOUND")
    active, stored = ctx.swords(pid)
    out = {"id": p["id"], "name": p["name"], "is_me": pid == ctx.pid, "is_admin": bool(p["is_admin"]),
           "active": _sword(ctx, active), "stored": _sword(ctx, stored),
           "best": ctx.content.sword(p["best_family"], p["best_level"]) if p["best_family"] else None,
           "wins": p["wins"], "losses": p["losses"], "codex_cells": codex_cells(ctx, pid),
           "badges": [{"badge": b["badge"], "at": b["got_at"]} for b in
                      ctx.all("SELECT * FROM badges WHERE player_id = ? ORDER BY got_at, rowid", pid)]}
    if pid == ctx.pid:
        out.update(gold=p["gold"], shards=p["shards"])
    return out


def odds(ctx):
    sword, _ = ctx.swords()
    hidden = ctx.content.is_hidden(sword["family_id"])
    fever = ctx.fever
    table = [{"from": n, "to": n + 1, "cost": C.ENHANCE_COST[n], "live": _odds(n, False), "fever": _odds(n, True),
              "sell": rules.base_sell_price(n + 1, False), "sell_hidden": rules.base_sell_price(n + 1, True)}
             for n in range(20)]
    return {"fever": fever, "level": sword["level"], "hidden": hidden, "table": table,
            "sell_21": C.SELL_NORMAL[21],
            "fusion": [{"material": k, "percent": v} for k, v in C.SYNTH_RATE.items()]}


def ranking(ctx):
    rows = ctx.all("SELECT p.id, p.name, p.wins, p.losses, s.family_id, s.level, s.level_at FROM players p"
                   " JOIN swords s ON s.player_id = p.id AND s.slot = p.active_slot")
    by_level = sorted(rows, key=lambda r: (-r["level"], r["level_at"], r["id"]))
    by_wins = sorted((r for r in rows if r["wins"] + r["losses"]),
                     key=lambda r: (-r["wins"], r["losses"], r["id"]))
    return {"enhance": [{"id": r["id"], "name": r["name"], "is_me": r["id"] == ctx.pid,
                         "sword": _sword(ctx, r)} for r in by_level],
            "battle": [{"id": r["id"], "name": r["name"], "is_me": r["id"] == ctx.pid,
                        "wins": r["wins"], "losses": r["losses"]} for r in by_wins]}


def codex(ctx):
    got = {}
    for r in ctx.all("SELECT family_id, level FROM codex WHERE player_id = ?", ctx.pid):
        got.setdefault(r["family_id"], set()).add(r["level"])
    families = []
    for f in ctx.content.families:
        have = got.get(f["id"], set())
        families.append({
            "id": f["id"], "title": f["title"] if have or not f["hidden"] else "???",
            "group": f["group"], "hidden": f["hidden"], "art": f["art"], "count": len(have),
            "names": [f["names"][n - 1] if n in have else None for n in range(1, 21)],
            "story": [s if have & set(range(lo, hi)) else None for s, (lo, hi) in
                      zip(f["story"], ((1, 5), (5, 10), (10, 15), (15, 19), (19, 21)))],
        })
    weapons = [{"id": w["id"], "month": w["month"], "art": w["art"],
                "name": w["name"] if w["id"] in got else None,
                "story": w["story"] if w["id"] in got else None} for w in ctx.content.weapons]
    return {"families": families, "weapons": weapons, "count": sum(f["count"] for f in families),
            "total": len(families) * 20, "weapon_count": sum(1 for w in weapons if w["name"])}


def hall(ctx):
    rows = ctx.all("SELECT * FROM hall_of_fame ORDER BY season DESC, best_level DESC, wins DESC, player_name")
    return [{"season": r["season"], "name": r["player_name"], "best_level": r["best_level"],
             "best_name": ctx.content.name(r["best_family"], r["best_level"]) if r["best_family"] else None,
             "wins": r["wins"], "codex_cells": r["codex_cells"], "ended_at": r["ended_at"]} for r in rows]
