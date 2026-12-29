"""Join, login, sessions and throttling."""
import re

from flask import session
from werkzeug.security import check_password_hash, generate_password_hash

from . import services
from .db import transaction
from .errors import GameError

NAME_RE = re.compile(r"[가-힣A-Za-z0-9]{2,10}")
PIN_RE = re.compile(r"[0-9]{6}")
WINDOW = 15 * 60
LIMIT_NAME, LIMIT_IP, LIMIT_ADMIN = 5, 20, 5


def clean_name(value):
    name = value.strip() if isinstance(value, str) else ""
    if not NAME_RE.fullmatch(name):
        raise GameError("BAD_NAME")
    return name


def clean_pin(value):
    if not isinstance(value, str) or not PIN_RE.fullmatch(value):
        raise GameError("BAD_PIN")
    return value


def check_throttle(ctx, buckets):
    """buckets: {bucket name: limit}"""
    for bucket, limit in buckets.items():
        n = ctx.one("SELECT COUNT(*) FROM login_attempts WHERE bucket = ? AND at > ?", bucket, ctx.now - WINDOW)[0]
        if n >= limit:
            raise GameError("TOO_MANY_ATTEMPTS")


def record_failure(ctx, buckets):
    with transaction(ctx.conn):
        ctx.run("DELETE FROM login_attempts WHERE at <= ?", ctx.now - WINDOW)
        for bucket in buckets:
            ctx.run("INSERT INTO login_attempts (bucket, at) VALUES (?, ?)", bucket, ctx.now)


def _buckets(name, ip):
    return {f"name:{name.lower()}": LIMIT_NAME, f"ip:{ip}": LIMIT_IP}


def _start_session(player):
    session.clear()
    session.permanent = True
    session["pid"] = player["id"]
    session["epoch"] = player["session_epoch"]


def current_player(ctx):
    pid = session.get("pid")
    p = ctx.player(pid) if pid else None
    if p is None or p["session_epoch"] != session.get("epoch"):
        raise GameError("AUTH_REQUIRED")
    ctx.pid = p["id"]
    return p


def login(ctx, name, pin, ip):
    name = clean_name(name)
    pin = clean_pin(pin)
    buckets = _buckets(name, ip)
    check_throttle(ctx, buckets)
    p = ctx.one("SELECT * FROM players WHERE name = ?", name)
    if p is None or not check_password_hash(p["pin_hash"], pin):
        record_failure(ctx, buckets)
        raise GameError("LOGIN_FAILED")
    with transaction(ctx.conn):
        ctx.run("DELETE FROM login_attempts WHERE bucket = ?", f"name:{name.lower()}")
    ctx.pid = p["id"]
    _start_session(p)


def join(ctx, invite_code, name, pin, ip, expected_code, max_players):
    ip_only = {f"ip:{ip}": LIMIT_IP}
    check_throttle(ctx, ip_only)
    if not isinstance(invite_code, str) or invite_code.strip() != expected_code:
        record_failure(ctx, ip_only)
        raise GameError("BAD_INVITE")
    name = clean_name(name)
    pin = clean_pin(pin)
    if ctx.one("SELECT 1 FROM players WHERE name = ?", name):
        # A lost response makes the phone ask again. The right PIN proves it is the same person.
        try:
            return login(ctx, name, pin, ip)
        except GameError as e:
            raise GameError("NAME_TAKEN") if e.code == "LOGIN_FAILED" else e
    pin_hash = generate_password_hash(pin)      # slow on purpose, so outside the write lock
    with transaction(ctx.conn):
        if ctx.one("SELECT 1 FROM players WHERE name = ?", name):
            raise GameError("NAME_TAKEN")
        if ctx.one("SELECT COUNT(*) FROM players")[0] >= max_players:
            raise GameError("ROOM_FULL", max=max_players)
        services.create_player(ctx, name, pin_hash)
    _start_session(ctx.player())
