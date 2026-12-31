"""Builds the version that runs in one browser without a server.

    python tools/make_solo.py [file]        (default: dist/solo/index.html)

The screens, art and texts are the app's own files. solo/js/ adds the rules in JavaScript and replaces
the few modules that talk to a server. Every number comes from app/constants.py at build time.
"""
import json
import posixpath
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT))

from app import constants, errors  # noqa: E402

STATIC, SOLO = ROOT / "app/static", ROOT / "solo"
SKIP = {"sprites-dev.js"}          # the page with every sprite on one sheet
IMPORT = re.compile(r'^import (?:\{([^}]*)\}|(\w+)) from "(\.[^"]+)";', re.M)
EXPORT = re.compile(r"^export ((?:async )?(?:const|function|class) (\w+))", re.M)
GROUP = re.compile(r"^export \{([\w\s,]+)\};", re.M)
PLACE = {"settings.js": "screens/settings.js"}  # everything else in solo/js/ goes to js/


def data(families=ROOT / "app/data/families.json", lines=ROOT / "app/data/lines.json"):
    content = json.loads(Path(families).read_text(encoding="utf-8"))
    return {
        "constants": {k: v for k, v in vars(constants).items() if k.isupper()},
        "messages": {k: v for k, v in errors.MESSAGES.items() if isinstance(v, str)},
        "families": content["families"], "weapons": content["weapons"],
        "lines": json.loads(Path(lines).read_text(encoding="utf-8"))["lines"],
    }


def sources():
    """{path: text} of every script, as the browser would see them on a server."""
    files = {p.relative_to(STATIC / "js").as_posix(): p for p in (STATIC / "js").rglob("*.js") if p.name not in SKIP}
    files |= {PLACE.get(p.name, p.name): p for p in (SOLO / "js").glob("*.js")}
    text = json.dumps(data(), ensure_ascii=False, separators=(",", ":")).replace("<", "\\u003c")
    return {name: p.read_text(encoding="utf-8") for name, p in files.items()} | {"data.js": f"export default {text};\n"}


def bundle(files, first="main.js"):
    """One script out of many: every module becomes a function that hands out its exports."""
    done, out, open_ = {}, [], []

    def add(name):
        if name in done:
            return
        if name in open_:
            sys.exit(f"modules import each other in a circle: {' > '.join([*open_, name])}")
        open_.append(name)
        code, names = files[name], []

        def bring(m):
            path = posixpath.normpath(posixpath.join(posixpath.dirname(name), m[3]))
            add(path)
            wanted = [w.split(" as ") for w in re.split(r"\s*,\s*", (m[1] or "").strip()) if w]
            for w in wanted or [["default"]]:
                if w[0].strip() not in done[path]:
                    sys.exit(f"{name}: {path} has no export {w[0]}")
            return f"const {{ {', '.join(': '.join(w) for w in wanted) if wanted else f'default: {m[2]}'} }} = use[{json.dumps(path)}];"

        def give(m):
            names.append(m[2])
            return m[1]
        code = IMPORT.sub(bring, code)
        code = EXPORT.sub(give, code)
        code = GROUP.sub(lambda m: names.extend(re.split(r"\s*,\s*", m[1].strip())) or "", code)
        code, defaults = re.subn(r"^export default ", "const default_ = ", code, flags=re.M)
        left = re.search(r"^(import|export)\b.*", code, re.M)
        if left:
            sys.exit(f"{name}: cannot read this line: {left[0][:100]}")
        shown = [f"get {n}() {{ return {n}; }}" for n in names] + ["default: default_"] * defaults
        done[name] = set(names) | ({"default"} if defaults else set())
        out.append(f"// {name}\nuse[{json.dumps(name)}] = (() => {{\n{code}\nreturn {{ {', '.join(shown)} }};\n}})();")
        open_.pop()
    add(first)
    text = "const use = {};\n" + "\n".join(out)
    if re.search(r"</script|<!--", text, re.I):
        sys.exit("a script holds </script or <!--, which would end it early")
    return text


def page():
    """The whole game as one file, so that it opens anywhere, also for people who are not signed in."""
    html = (SOLO / "index.html").read_text(encoding="utf-8")
    css = (STATIC / "css/app.css").read_text(encoding="utf-8")
    for tag, text in (('<link rel="stylesheet" href="css/app.css">', f"<style>\n{css}</style>"),
                      ('<script type="module" src="js/main.js"></script>', f'<script type="module">\n{bundle(sources())}\n</script>')):
        if html.count(tag) != 1:
            sys.exit(f"solo/index.html must hold this once: {tag}")
        html = html.replace(tag, text)
    return html


if __name__ == "__main__":
    target = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else ROOT / "dist/solo/index.html"
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_text(page(), encoding="utf-8")
    print(f"{target}: {target.stat().st_size // 1024} KB")
