"""Admin actions and backups. Every admin action writes a public feed event."""
import hmac
import os
import sqlite3
from pathlib import Path

from werkzeug.security import generate_password_hash

from . import constants as C
from . import rules, services
from .auth import LIMIT_ADMIN, check_throttle, clean_pin, record_failure
from .errors import GameError

KEEP_BACKUPS = 7


# --- backup -------------------------------------------------------------------
def make_backup(db_path, backup_dir, label):
    """Consistent copy through SQLite's own backup API, then keep the newest 7."""
    folder = Path(backup_dir)
    folder.mkdir(parents=True, exist_ok=True)
    target = folder / f"game-{label}.db"
    temp = folder / f".{target.name}.tmp"
    src, dst = sqlite3.connect(db_path, timeout=5), sqlite3.connect(temp)
    try:
        src.backup(dst)
    finally:
        dst.close()
        src.close()
    os.replace(temp, target)
    files = sorted(folder.glob("game-*.db"), key=lambda p: (p.stat().st_mtime_ns, p.name))
    for old in files[:-KEEP_BACKUPS]:
        old.unlink()
    return target


def daily_backup(ctx, db_path, backup_dir):
    if ctx.room["last_backup_day"] == ctx.day:
        return
    make_backup(db_path, backup_dir, ctx.day)
    ctx.run("UPDATE room SET last_backup_day = ? WHERE id = 1", ctx.day)


# --- actions ------------------------------------------------------------------
def require_admin(ctx):
    if not ctx.player()["is_admin"]:
        raise GameError("ADMIN_ONLY")


def check_code(ctx, code, expected):
    """Runs before the action's transaction so that a failure can be recorded."""
    buckets = {f"admin:{ctx.pid}": LIMIT_ADMIN}
    check_throttle(ctx, buckets)
    if not isinstance(code, str) or not hmac.compare_digest(code.strip().encode(), expected.encode()):
        record_failure(ctx, buckets)
        raise GameError("BAD_ADMIN_CODE")


def become_admin(ctx):
    ctx.run("UPDATE players SET is_admin = 1 WHERE id = ?", ctx.pid)
    services.feed(ctx, "admin", action="unlock")
    return {"type": "admin", "outcome": "unlock"}


def reset_pin(ctx, player_id, pin_hash):
    require_admin(ctx)
    target = ctx.player(player_id) if isinstance(player_id, int) and player_id > 0 else None
    if target is None:
        raise GameError("NOT_FOUND")
    ctx.run("UPDATE players SET pin_hash = ?, session_epoch = session_epoch + 1 WHERE id = ?",
            pin_hash, target["id"])
    ctx.run("DELETE FROM login_attempts WHERE bucket = ?", f"name:{target['name'].lower()}")
    services.feed(ctx, "admin", action="reset_pin", target=target["name"])
    return {"type": "admin", "outcome": "reset_pin", "target": target["name"]}


def hash_pin(pin):
    return generate_password_hash(clean_pin(pin))


def start_fever(ctx):
    require_admin(ctx)
    if ctx.fever:
        raise GameError("FEVER_ACTIVE")
    ctx.run("UPDATE room SET fever_until = ? WHERE id = 1", ctx.now + C.FEVER_SECONDS)
    services.feed(ctx, "admin", action="fever", minutes=C.FEVER_SECONDS // 60)
    return {"type": "admin", "outcome": "fever"}


def backup_taken(ctx):
    require_admin(ctx)
    services.feed(ctx, "admin", action="backup")
    return {"type": "admin", "outcome": "backup"}


def check_season(ctx, season):
    require_admin(ctx)
    current = ctx.room["season"]
    if season != current or isinstance(season, bool):
        raise GameError("BAD_SEASON", season=current)


def new_season(ctx, season):
    """Accounts, codex and badges stay. Everything else starts over."""
    check_season(ctx, season)
    for p in ctx.all("SELECT * FROM players"):
        ctx.run("INSERT INTO hall_of_fame (season, player_name, best_level, best_family, wins, codex_cells,"
                " ended_at) VALUES (?, ?, ?, ?, ?, ?, ?)", season, p["name"], p["best_level"], p["best_family"],
                p["wins"], services.codex_cells(ctx, p["id"]), ctx.now)
    ctx.run("UPDATE room SET season = season + 1, season_started_at = ?, fever_until = 0 WHERE id = 1", ctx.now)
    ctx.run("UPDATE players SET gold = 0, shards = 0, active_slot = 1, best_level = 0, best_family = NULL,"
            " wins = 0, losses = 0")
    ctx.run("DELETE FROM swords")
    ctx.run("DELETE FROM daily")
    ctx.run("UPDATE battles SET defender_seen = 1")
    me = ctx.pid
    for p in ctx.all("SELECT id FROM players ORDER BY id"):
        ctx.pid = p["id"]
        services.pay(ctx, C.START_GOLD, 0, "start")
        services.issue_sword(ctx, 1)
    ctx.pid = me
    services.feed(ctx, "admin", action="season", season=season + 1)
    return {"type": "admin", "outcome": "season", "season": season + 1}
