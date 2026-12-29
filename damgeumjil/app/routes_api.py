"""Thin JSON handlers. No odds, prices or rules in here."""
import hashlib
import hmac
import sqlite3
import uuid
from urllib.parse import urlsplit

from flask import Blueprint, current_app, g, jsonify, request, send_file, session

from . import admin, auth, services
from .db import connect
from .errors import GameError

api = Blueprint("api", __name__, url_prefix="/api")


# --- request plumbing -----------------------------------------------------------
def ctx():
    if "ctx" not in g:
        cfg = current_app.config
        g.ctx = services.Ctx(connect(cfg["DATABASE"]), current_app.extensions["content"],
                             cfg["RNG"], cfg["CLOCK"]())
    return g.ctx


def close_ctx(_exc=None):
    c = g.pop("ctx", None)
    if c is not None:
        c.conn.close()


def client_ip():
    header = current_app.config["CLIENT_IP_HEADER"]
    return (header and request.headers.get(header)) or request.remote_addr or "?"


@api.before_request
def guard():
    if request.method == "POST":
        if urlsplit(request.headers.get("Origin", "")).netloc != request.host:
            raise GameError("BAD_ORIGIN")
        try:
            if uuid.UUID(request.headers.get("X-Request-Id", "")).version != 4:
                raise ValueError
        except ValueError:
            raise GameError("BAD_REQUEST_ID") from None
    # Lazy daily backup. The day is remembered in memory, so this is one string compare.
    c = ctx()
    if current_app.extensions.get("backup_day") != c.day:
        try:
            admin.daily_backup(c, current_app.config["DATABASE"], current_app.config["BACKUP_DIR"])
            current_app.extensions["backup_day"] = c.day
        except (OSError, sqlite3.Error):
            current_app.logger.exception("daily backup failed")   # never block the game


@api.after_request
def no_store(resp):
    resp.headers["Cache-Control"] = "no-store"
    return resp


def body():
    data = request.get_json(silent=True)
    if data is None and not request.get_data():
        return {}
    if not isinstance(data, dict):
        raise GameError("BAD_REQUEST")
    return data


def fingerprint():
    # Keyed, because the body of a PIN reset is easy to guess.
    raw = b"|".join([request.method.encode(), request.path.encode(), request.get_data()])
    return hmac.new(current_app.config["SECRET_KEY"].encode(), raw, hashlib.sha256).hexdigest()


def act(action, **kwargs):
    return jsonify(services.run_action(ctx(), str(uuid.UUID(request.headers["X-Request-Id"])),
                                       fingerprint(), action, **kwargs))


def signed_in():
    c = ctx()
    auth.current_player(c)
    return c


# --- auth -----------------------------------------------------------------------
@api.post("/auth/join")
def join():
    b, cfg = body(), current_app.config
    auth.join(ctx(), b.get("invite_code"), b.get("name"), b.get("pin"), client_ip(),
              cfg["INVITE_CODE"], cfg["MAX_PLAYERS"])
    return jsonify(services.full_state(ctx()))


@api.post("/auth/login")
def login():
    b = body()
    auth.login(ctx(), b.get("name"), b.get("pin"), client_ip())
    return jsonify(services.full_state(ctx()))


@api.post("/auth/logout")
def logout():
    session.clear()
    return jsonify(ok=True)


# --- state ------------------------------------------------------------------------
@api.get("/me")
def me():
    return jsonify(services.full_state(signed_in()))


@api.get("/sync")
def sync():
    c = signed_in()
    seen = request.args.get("seen", type=int)
    if seen:
        services.mark_seen(c, seen)
    read = request.args.get("read", type=int)
    if read:
        services.mark_read(c, read)
    return jsonify(services.full_state(c, request.args.get("after", 0, type=int)))


# --- actions ------------------------------------------------------------------------
def simple(path, action):
    def view():
        signed_in()
        return act(action)
    api.add_url_rule(path, "act_" + path.strip("/"), view, methods=["POST"])


for _path, _action in (("/enhance", services.enhance), ("/sell", services.sell),
                       ("/advanced", services.advanced), ("/swap", services.swap),
                       ("/fusion", services.fusion), ("/attend", services.attend), ("/gift", services.gift)):
    simple(_path, _action)


@api.post("/battle")
def battle():
    signed_in()
    b = body()
    mode, foe = b.get("mode"), b.get("opponent_id")
    if mode not in ("choose", "auto"):
        raise GameError("BAD_REQUEST")
    if mode == "choose" and (not isinstance(foe, int) or isinstance(foe, bool)):
        foe = None      # the service answers in the documented order of checks
    return act(services.battle, mode=mode, opponent_id=foe)


@api.post("/chat")
def chat():
    signed_in()
    return act(services.chat, text=body().get("text"))


# --- views ---------------------------------------------------------------------------
@api.get("/players")
def players():
    return jsonify(ok=True, players=services.players(signed_in()))


@api.get("/players/<int:pid>")
def player(pid):
    return jsonify(ok=True, player=services.profile(signed_in(), pid))


@api.get("/ranking")
def ranking():
    return jsonify(ok=True, **services.ranking(signed_in()))


@api.get("/codex")
def codex():
    return jsonify(ok=True, **services.codex(signed_in()))


@api.get("/odds")
def odds():
    return jsonify(ok=True, **services.odds(signed_in()))


@api.get("/hall")
def hall():
    return jsonify(ok=True, hall=services.hall(signed_in()))


# --- admin -----------------------------------------------------------------------------
@api.post("/admin/unlock")
def admin_unlock():
    c = signed_in()
    admin.check_code(c, body().get("code"), current_app.config["ADMIN_CODE"])
    return act(admin.become_admin)


@api.post("/admin/reset-pin")
def admin_reset_pin():
    c = signed_in()
    admin.require_admin(c)
    b = body()
    resp = act(admin.reset_pin, player_id=b.get("player_id"), pin_hash=admin.hash_pin(b.get("pin")))
    if b.get("player_id") == c.pid:
        session["epoch"] = c.player()["session_epoch"]
    return resp


@api.post("/admin/fever")
def admin_fever():
    signed_in()
    return act(admin.start_fever)


@api.post("/admin/season")
def admin_season():
    c = signed_in()
    season = body().get("season")
    if not c.one("SELECT 1 FROM requests WHERE player_id = ? AND request_id = ?", c.pid,
                 str(uuid.UUID(request.headers["X-Request-Id"]))):
        admin.check_season(c, season)
        cfg = current_app.config
        admin.make_backup(cfg["DATABASE"], cfg["BACKUP_DIR"], f"{c.day}-before-season-{season + 1}")
    return act(admin.new_season, season=season)


@api.post("/admin/backup")
def admin_backup():
    c = signed_in()
    act(admin.backup_taken)
    cfg = current_app.config
    path = admin.make_backup(cfg["DATABASE"], cfg["BACKUP_DIR"], f"{c.day}-manual")
    return send_file(path, as_attachment=True, download_name=path.name, mimetype="application/vnd.sqlite3")
