"""App shell, manifest, service worker and development-only pages."""
import hashlib
import json
from pathlib import Path

from flask import Blueprint, Response, abort, current_app, render_template

pages = Blueprint("pages", __name__)
STATIC = Path(__file__).with_name("static")
# The big icons are fetched by the phone when it installs the app; the running game never shows them.
SKIP = {"sprites-dev.js", "sprites-dev.css", "icon-512.png", "maskable-512.png"}


def shell_files():
    return sorted(p for p in STATIC.rglob("*")
                  if p.is_file() and p.name not in SKIP and not p.name.startswith(".") and p.suffix != ".txt")


def shell_version(app_name=""):
    h = hashlib.sha256(app_name.encode())
    for p in [*shell_files(), *sorted(Path(__file__).with_name("templates").glob("*"))]:
        h.update(p.relative_to(STATIC.parent).as_posix().encode())
        h.update(p.read_bytes())
    return h.hexdigest()[:12]


@pages.get("/")
def index():
    r = Response(render_template("index.html", app_name=current_app.config["APP_NAME"]))
    r.headers["Cache-Control"] = "no-cache"
    return r


@pages.get("/manifest.webmanifest")
def manifest():
    name = current_app.config["APP_NAME"]
    icons = [{"src": f"/static/icons/icon-{s}.png", "sizes": f"{s}x{s}", "type": "image/png", "purpose": "any"}
             for s in (192, 512)]
    icons.append({"src": "/static/icons/maskable-512.png", "sizes": "512x512", "type": "image/png",
                  "purpose": "maskable"})
    return Response(json.dumps({
        "id": "/", "name": name, "short_name": name, "lang": "ko", "start_url": "/", "scope": "/",
        "display": "standalone", "orientation": "portrait",
        "background_color": "#241a3a", "theme_color": "#ffffff", "icons": icons,
    }, ensure_ascii=False), mimetype="application/manifest+json")


@pages.get("/sw.js")
def service_worker():
    urls = ["/", "/manifest.webmanifest"] + [f"/static/{p.relative_to(STATIC).as_posix()}" for p in shell_files()]
    r = Response(render_template("sw.js", version=json.dumps(current_app.extensions["shell_version"]),
                                 urls=json.dumps(urls)), mimetype="text/javascript")
    r.headers["Cache-Control"] = "no-cache"
    return r


@pages.get("/dev/sprites")
def dev_sprites():
    if current_app.config["ENV_NAME"] == "production":
        abort(404)
    return render_template("sprites.html")


@pages.get("/dev/content.json")
def dev_content():
    if current_app.config["ENV_NAME"] == "production":
        abort(404)
    c = current_app.extensions["content"]
    return {"families": c.families, "weapons": c.weapons}
