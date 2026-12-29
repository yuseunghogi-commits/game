"""create_app(): config, content, database and error handling."""
import sqlite3
from datetime import timedelta

from flask import Flask, jsonify, request
from werkzeug.exceptions import HTTPException

from . import config
from .content import Content
from .db import migrate
from .errors import GameError

CSP = ("default-src 'self'; object-src 'none'; base-uri 'none'; frame-ancestors 'none'; form-action 'self'")


def create_app(overrides=None):
    app = Flask(__name__)
    cfg = config.load(overrides)
    app.config.update(cfg)
    app.config.update(
        SESSION_COOKIE_NAME="forge",
        SESSION_COOKIE_HTTPONLY=True,
        SESSION_COOKIE_SAMESITE="Lax",
        SESSION_COOKIE_SECURE=cfg["ENV_NAME"] == "production",
        PERMANENT_SESSION_LIFETIME=timedelta(days=config.SESSION_DAYS),
        MAX_CONTENT_LENGTH=16 * 1024,
        SEND_FILE_MAX_AGE_DEFAULT=0,
    )
    app.json.ensure_ascii = False
    app.json.sort_keys = False

    migrate(cfg["DATABASE"])
    app.extensions["content"] = Content(cfg["FAMILIES_PATH"], cfg["LINES_PATH"])

    from .routes_api import api, close_ctx
    from .routes_pages import pages, shell_version
    app.register_blueprint(api)
    app.register_blueprint(pages)
    app.teardown_appcontext(close_ctx)
    app.extensions["shell_version"] = shell_version(cfg["APP_NAME"])

    @app.after_request
    def harden(resp):
        resp.headers["Content-Security-Policy"] = CSP
        resp.headers["X-Content-Type-Options"] = "nosniff"
        resp.headers["Referrer-Policy"] = "same-origin"
        return resp

    def reply(err):
        return jsonify(err.body()), err.status

    @app.errorhandler(GameError)
    def game_error(e):
        return reply(e)

    @app.errorhandler(sqlite3.OperationalError)
    def db_error(e):
        app.logger.exception("database error")
        return reply(GameError("BUSY" if "locked" in str(e) else "SERVER_ERROR"))

    @app.errorhandler(HTTPException)
    def http_error(e):
        if not request.path.startswith("/api/"):
            return e
        return reply(GameError({404: "NOT_FOUND", 405: "METHOD_NOT_ALLOWED"}.get(e.code, "BAD_REQUEST")))

    @app.errorhandler(Exception)
    def crash(e):
        app.logger.exception("unhandled error")
        return reply(GameError("SERVER_ERROR"))

    return app
