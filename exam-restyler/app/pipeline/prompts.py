"""Load the versioned prompt files in app/prompts/*.md and fill them (Jinja2, strict)."""
from __future__ import annotations

import re
from functools import lru_cache

from jinja2 import Environment, StrictUndefined

from ..config import PROMPTS_DIR

_env = Environment(undefined=StrictUndefined, keep_trailing_newline=True, autoescape=False)


@lru_cache(maxsize=None)
def _source(name: str) -> str:
    return (PROMPTS_DIR / f"{name}.md").read_text(encoding="utf-8")


def prompt_version(name: str) -> str:
    m = re.search(r"<!--\s*prompt:\s*([^>]+?)\s*-->", _source(name))
    return m.group(1) if m else name


def render_prompt(name: str, **ctx) -> str:
    return _env.from_string(_source(name)).render(**ctx).strip() + "\n"
