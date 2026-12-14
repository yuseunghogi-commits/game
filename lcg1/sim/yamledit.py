"""Write computed (CALC) values back into a block-style YAML file without
disturbing its comments.

Only what the configuration needs is supported: scalars and flow-style lists
(``key: [a, b, c]``) addressed by a dotted path of mapping keys.  After every
edit the caller should reload the file and compare (see tools/build_config.py).
"""
from __future__ import annotations

import pathlib
import re

_KEY = re.compile(r"^(\s*)([A-Za-z0-9_\-]+):(.*)$")


def _find(lines: list[str], path: str) -> int:
    parts = path.split(".")
    stack: list[tuple[int, str]] = []
    for i, line in enumerate(lines):
        if not line.strip() or line.lstrip().startswith("#") or line.lstrip().startswith("- "):
            continue
        m = _KEY.match(line)
        if not m:
            continue
        indent, key = len(m.group(1)), m.group(2)
        while stack and stack[-1][0] >= indent:
            stack.pop()
        stack.append((indent, key))
        if [k for _, k in stack] == parts:
            return i
    raise KeyError(f"path not found in YAML text: {path}")


def _fmt(value) -> str:
    if isinstance(value, bool):
        return "true" if value else "false"
    if isinstance(value, (list, tuple)):
        return "[" + ", ".join(_fmt(v) for v in value) + "]"
    if isinstance(value, float):
        if value != 0 and abs(value) < 1e-3:
            return f"{value:.6g}".replace("e-0", "e-")
        return repr(round(value, 6))
    return str(value)


def set_values(path: pathlib.Path, values: dict) -> list[str]:
    """Set ``{dotted.path: value}`` in the YAML file.  Returns the changed paths."""
    lines = path.read_text(encoding="utf-8").split("\n")
    changed = []
    for dotted, value in values.items():
        i = _find(lines, dotted)
        m = _KEY.match(lines[i])
        rest = m.group(3)
        body, comment = rest, ""
        # split off a trailing comment (a '#' preceded by whitespace, outside brackets)
        depth = 0
        for j, ch in enumerate(rest):
            if ch in "[{":
                depth += 1
            elif ch in "]}":
                depth -= 1
            elif ch == "#" and depth == 0 and (j == 0 or rest[j - 1].isspace()):
                body, comment = rest[:j], rest[j:]
                break
        new_body = " " + _fmt(value)
        pad = max(1, len(body) - len(new_body))
        new_line = f"{m.group(1)}{m.group(2)}:{new_body}" + (" " * pad + comment if comment else "")
        if new_line != lines[i]:
            lines[i] = new_line
            changed.append(dotted)
    path.write_text("\n".join(lines), encoding="utf-8")
    return changed
