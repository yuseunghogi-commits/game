"""Draw the app icons with the game's own painter. Needs playwright (requirements-dev.txt).

Usage: python tools/make_icons.py      (CHROMIUM=/path/to/chrome picks another browser)
"""
import base64
import functools
import http.server
import json
import os
import struct
import threading
import zlib
from pathlib import Path

from playwright.sync_api import sync_playwright

APP = Path(__file__).resolve().parent.parent / "app"
SWORD, LEVEL = "ember", 12
# name, pixels, share of the picture the sword fills (maskable icons lose their edges)
ICONS = [("icon-192", 192, 0.98), ("icon-512", 512, 0.98), ("maskable-512", 512, 0.74)]
DRAW = """async ([sword, size, fill]) => {
  const { paint } = await import('/static/js/art/paint.js');
  const c = document.createElement('canvas');
  paint(c, sword, { w: size, fill, most: 1 });
  const d = c.getContext('2d').getImageData(0, 0, size, size).data;
  let s = ''; for (let i = 0; i < d.length; i += 32768) s += String.fromCharCode(...d.subarray(i, i + 32768));
  return btoa(s);
}"""


def png(size, rgba):
    """Opaque PNG. Five bits per channel are plenty for an icon and pack to a third of the size."""
    raw = bytearray()
    for y in range(size):
        raw.append(1)  # "sub" filter
        left = (0, 0, 0)
        for x in range(size):
            i = (y * size + x) * 4
            now = tuple((v & 0xF8) | v >> 5 for v in rgba[i:i + 3])
            raw += bytes((a - b) & 255 for a, b in zip(now, left))
            left = now
    chunk = lambda kind, data: struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", size, size, 8, 2, 0, 0, 0)) \
        + chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + chunk(b"IEND", b"")


class Quiet(http.server.SimpleHTTPRequestHandler):
    def log_message(self, *args):
        pass


def main():
    families = json.loads((APP / "data" / "families.json").read_text("utf-8"))["families"]
    art = next(f["art"] for f in families if f["id"] == SWORD)
    server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), functools.partial(Quiet, directory=str(APP)))
    threading.Thread(target=server.serve_forever, daemon=True).start()
    with sync_playwright() as p:
        path = os.environ.get("CHROMIUM") or ("/opt/pw-browsers/chromium" if os.path.exists("/opt/pw-browsers/chromium") else None)
        browser = p.chromium.launch(executable_path=path)
        page = browser.new_page()
        page.goto(f"http://127.0.0.1:{server.server_port}/static/icons/")
        for name, size, fill in ICONS:
            data = base64.b64decode(page.evaluate(DRAW, [{"family": SWORD, "art": art, "level": LEVEL}, size, fill]))
            (APP / "static" / "icons" / f"{name}.png").write_bytes(png(size, data))
            print(name, (APP / "static" / "icons" / f"{name}.png").stat().st_size, "bytes")
        browser.close()
    server.shutdown()


if __name__ == "__main__":
    main()
