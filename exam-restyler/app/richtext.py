"""RichText mini-markup used in every text field Claude returns.

Syntax (kept tiny so the model can produce it reliably):

    **굵게**            bold
    __밑줄__            underline (exactly two underscores; runs of 3+ "___" stay literal blanks)
    **__옳지 않은__**   bold + underline
    $B_0$               inline LaTeX (rendered with KaTeX); markup is not parsed inside
    $$...$$             display LaTeX
    [[box]]             empty answer box □ drawn as a bordered inline box
    [[box:㉠]]          bordered inline box with content
    [[blank]] / [[blank:6]]   underlined blank, width in em (default 4)
    ⟦?x⟧                character(s) the model was unsure about: rendered as "x", listed in the report
    \\n                  line break;  blank line = new paragraph
    \\$ \\* \\_ \\[ \\]      literal characters
"""
from __future__ import annotations

import html
import re
from dataclasses import dataclass

_TOKEN = re.compile(
    r"""
    (?P<esc>\\[$*_\[\]\\])
   |(?P<dmath>\$\$(?P<dm>.+?)\$\$)
   |(?P<math>\$(?P<m>(?:\\.|[^$\\])+?)\$)
   |(?P<unc>⟦\?(?P<u>[^⟧]*)⟧)
   |(?P<box>\[\[(?P<bk>box|blank)(?::(?P<ba>[^\]]*))?\]\])
   |(?P<under>(?<!_)__(?!_))
   |(?P<bold>\*\*)
   |(?P<nl>\n)
    """,
    re.X | re.S,
)
_PARA_SPLIT = re.compile(r"\n[ \t]*\n+")
_UNC = re.compile(r"⟦\?([^⟧]*)⟧")


@dataclass
class Span:
    kind: str            # text | math | dmath | box | blank | br | unc
    text: str = ""
    bold: bool = False
    underline: bool = False
    arg: str | None = None


def parse_paragraph(src: str) -> list[Span]:
    spans: list[Span] = []
    bold = under = False
    pos = 0

    def add_text(t: str) -> None:
        if not t:
            return
        if spans and spans[-1].kind == "text" and spans[-1].bold == bold and spans[-1].underline == under:
            spans[-1].text += t
        else:
            spans.append(Span("text", t, bold, under))

    for m in _TOKEN.finditer(src):
        add_text(src[pos:m.start()])
        pos = m.end()
        g = m.lastgroup
        if g == "esc":
            add_text(m.group("esc")[1])
        elif g == "dmath":
            spans.append(Span("dmath", m.group("dm").strip(), bold, under))
        elif g == "math":
            spans.append(Span("math", m.group("m").strip(), bold, under))
        elif g == "unc":
            spans.append(Span("unc", m.group("u"), bold, under))
        elif g == "box":
            spans.append(Span(m.group("bk"), m.group("ba") or "", bold, under, m.group("ba")))
        elif g == "under":
            under = not under
        elif g == "bold":
            bold = not bold
        elif g == "nl":
            spans.append(Span("br"))
    add_text(src[pos:])
    return spans


def paragraphs(src: str | None) -> list[str]:
    if not src:
        return []
    src = src.replace("\r\n", "\n").replace("\r", "\n")
    return [p.strip("\n") for p in _PARA_SPLIT.split(src) if p.strip()]


def _wrap(inner: str, bold: bool, under: bool) -> str:
    if under:
        inner = f"<u>{inner}</u>"
    if bold:
        inner = f"<b>{inner}</b>"
    return inner


# "( ㉠ )", "( A )", "(가)" — never break inside a short parenthesised blank
_NOBREAK_PAREN = re.compile(r"\(\s{0,2}[^()\s]{1,3}\s{0,2}\)")


def _text_html(t: str) -> str:
    esc = html.escape(t, quote=False)
    return _NOBREAK_PAREN.sub(lambda m: f'<span class="nw">{m.group(0)}</span>', esc)


def spans_to_html(spans: list[Span]) -> str:
    out: list[str] = []
    for s in spans:
        if s.kind == "text":
            out.append(_wrap(_text_html(s.text), s.bold, s.underline))
        elif s.kind in ("math", "dmath"):
            cls = "m md" if s.kind == "dmath" else "m"
            tex = html.escape(s.text, quote=True)
            out.append(_wrap(f'<span class="{cls}" data-tex="{tex}">{html.escape(s.text, quote=False)}</span>',
                             s.bold, s.underline))
        elif s.kind == "unc":
            out.append(_wrap(f'<span class="unc">{html.escape(s.text, quote=False)}</span>', s.bold, s.underline))
        elif s.kind == "box":
            content = inline_html(s.text) if s.text else "&#8203;"
            cls = "ibox" if s.text else "ibox empty"
            out.append(f'<span class="{cls}">{content}</span>')
        elif s.kind == "blank":
            try:
                w = max(1.0, min(30.0, float(s.arg))) if s.arg else 4.0
            except ValueError:
                w = 4.0
            out.append(f'<span class="blank" style="width:{w:g}em"></span>')
        elif s.kind == "br":
            out.append("<br>")
    return "".join(out)


def inline_html(src: str | None) -> str:
    """Render a single paragraph-ish string (newlines become <br>)."""
    if not src:
        return ""
    src = src.replace("\r\n", "\n")
    return spans_to_html(parse_paragraph(src))


def to_html(src: str | None, p_class: str = "") -> str:
    """Render RichText into one <p> per paragraph."""
    cls = f' class="{p_class}"' if p_class else ""
    return "".join(f"<p{cls}>{spans_to_html(parse_paragraph(p))}</p>" for p in paragraphs(src))


def to_plain(src: str | None) -> str:
    """Plain text (markup removed, LaTeX kept as source) — used for diffs and search."""
    if not src:
        return ""
    parts: list[str] = []
    for p in paragraphs(src):
        for s in parse_paragraph(p):
            if s.kind == "br":
                parts.append("\n")
            elif s.kind == "blank":
                parts.append("____")
            elif s.kind == "box":
                parts.append(f"[{s.text}]" if s.text else "□")
            else:
                parts.append(s.text)
        parts.append("\n\n")
    return "".join(parts).strip()


def find_uncertain(src: str | None, radius: int = 12) -> list[tuple[str, str]]:
    """Return (uncertain_text, context) pairs."""
    if not src:
        return []
    out = []
    for m in _UNC.finditer(src):
        a = max(0, m.start() - radius)
        b = min(len(src), m.end() + radius)
        ctx = _UNC.sub(lambda mm: mm.group(1), src[a:b]).replace("\n", " ")
        out.append((m.group(1), ctx))
    return out


def strip_uncertain(src: str | None) -> str:
    return _UNC.sub(lambda m: m.group(1), src or "")
