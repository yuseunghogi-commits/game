"""SVG utilities: extract from model output, sanitise, normalise fonts, prepare for inlining."""
from __future__ import annotations

import re
import xml.etree.ElementTree as ET

SVG_NS = "http://www.w3.org/2000/svg"
XLINK_NS = "http://www.w3.org/1999/xlink"
ET.register_namespace("", SVG_NS)
ET.register_namespace("xlink", XLINK_NS)

_SVG_BLOCK = re.compile(r"<svg\b[\s\S]*</svg\s*>", re.I)

ALLOWED_TAGS = {
    "svg", "g", "defs", "marker", "path", "line", "polyline", "polygon", "rect", "circle", "ellipse",
    "text", "tspan", "title", "desc", "pattern", "clipPath", "mask", "use", "symbol", "linearGradient",
    "radialGradient", "stop", "style",
}

FONT_SANS = "'Noto Sans KR', sans-serif"
FONT_SERIF = "'Noto Serif KR', 'KaTeX_Main', serif"
FONT_VAR = "'KaTeX_Math', 'Noto Serif KR', serif"


class SvgError(ValueError):
    pass


def extract_svg(text: str) -> str:
    """Pull the <svg>…</svg> element out of a model reply (code fences, prose…)."""
    if not text:
        raise SvgError("빈 응답")
    m = _SVG_BLOCK.search(text)
    if not m:
        raise SvgError("응답에 <svg> 요소가 없습니다")
    return m.group(0)


def _local(tag: str) -> str:
    return tag.split("}", 1)[1] if tag.startswith("{") else tag


def _font_for(value: str, italic: bool) -> str:
    v = value.lower()
    if any(k in v for k in ("sans", "gothic", "고딕", "malgun", "dotum", "돋움", "arial", "helvetica")):
        return FONT_SANS
    if italic or "math" in v:
        return FONT_VAR
    if any(k in v for k in ("serif", "times", "batang", "바탕", "명조", "myeongjo", "katex")):
        return FONT_SERIF
    return FONT_SANS


def sanitize_svg(svg_text: str) -> str:
    """Parse, strip anything active/external, normalise fonts. Returns serialised SVG.

    Raises SvgError when the markup is not well-formed or has no drawable content.
    """
    s = svg_text.strip()
    s = re.sub(r"<\?xml[^>]*\?>", "", s)
    s = re.sub(r"<!DOCTYPE[^>]*>", "", s, flags=re.I)
    # tolerate a missing namespace declaration
    if "xmlns=" not in s[:400]:
        s = s.replace("<svg", f'<svg xmlns="{SVG_NS}"', 1)
    if "xlink:" in s and "xmlns:xlink" not in s[:600]:
        s = s.replace("<svg", f'<svg xmlns:xlink="{XLINK_NS}"', 1)
    try:
        root = ET.fromstring(s)
    except ET.ParseError as e:
        raise SvgError(f"SVG 문법 오류: {e}") from e
    if _local(root.tag) != "svg":
        raise SvgError("최상위 요소가 <svg> 가 아닙니다")

    drawable = 0

    def clean(el: ET.Element) -> None:
        nonlocal drawable
        for child in list(el):
            name = _local(child.tag)
            if name not in ALLOWED_TAGS:
                el.remove(child)
                continue
            if name == "style":
                txt = child.text or ""
                txt = re.sub(r"@import[^;]*;?", "", txt)
                txt = re.sub(r"url\(\s*['\"]?(?!#)[^)]*\)", "none", txt)
                child.text = txt
            if name in ("path", "line", "polyline", "polygon", "rect", "circle", "ellipse", "text", "use"):
                drawable += 1
            clean(child)
        for attr in list(el.attrib):
            a = _local(attr).lower()
            val = el.attrib[attr]
            if a.startswith("on"):
                del el.attrib[attr]
            elif a == "href" and not val.startswith("#"):
                del el.attrib[attr]
            elif "url(" in val and not re.fullmatch(r"\s*url\(\s*#[^)]+\)\s*", val) and a not in ("style",):
                del el.attrib[attr]
        # fonts
        italic = el.attrib.get("font-style", "") == "italic"
        if "font-family" in el.attrib:
            el.attrib["font-family"] = _font_for(el.attrib["font-family"], italic)
        if "style" in el.attrib:
            st = el.attrib["style"]
            st = re.sub(r"url\(\s*['\"]?(?!#)[^)]*\)", "none", st)
            it = "italic" in st
            st = re.sub(r"font-family\s*:\s*([^;]+)", lambda m: "font-family:" + _font_for(m.group(1), it or italic), st)
            el.attrib["style"] = st

    clean(root)
    if drawable == 0:
        raise SvgError("그릴 내용이 없는 SVG")
    if "viewBox" not in root.attrib:
        w = _num(root.attrib.get("width"))
        h = _num(root.attrib.get("height"))
        if w and h:
            root.attrib["viewBox"] = f"0 0 {w:g} {h:g}"
        else:
            raise SvgError("viewBox 가 없습니다")
    return ET.tostring(root, encoding="unicode")


def _num(v: str | None) -> float | None:
    if not v:
        return None
    m = re.match(r"\s*([0-9.]+)", v)
    return float(m.group(1)) if m else None


def viewbox_aspect(svg_text: str) -> float | None:
    m = re.search(r'viewBox="\s*([-0-9.eE]+)[ ,]+([-0-9.eE]+)[ ,]+([0-9.eE]+)[ ,]+([0-9.eE]+)\s*"', svg_text)
    if not m:
        return None
    w, h = float(m.group(3)), float(m.group(4))
    return h / w if w > 0 else None


_ID_RE = re.compile(r'\bid="([^"]+)"')


def prefix_ids(svg: str, prefix: str) -> str:
    ids = set(_ID_RE.findall(svg))
    for i in sorted(ids, key=len, reverse=True):
        new = f"{prefix}-{i}"
        svg = re.sub(rf'\bid="{re.escape(i)}"', f'id="{new}"', svg)
        svg = re.sub(rf"url\(\s*#{re.escape(i)}\s*\)", f"url(#{new})", svg)
        svg = re.sub(rf'((?:xlink:)?href)="#{re.escape(i)}"', rf'\1="#{new}"', svg)
    return svg


def inline_svg(svg_text: str, fig_id: str) -> str:
    """Prepare a sanitised SVG for inlining in the exam HTML."""
    s = prefix_ids(svg_text, f"fig{fig_id}")
    # size is controlled by the wrapping <figure>; keep the intrinsic aspect ratio from viewBox
    s = re.sub(r'(<svg\b[^>]*?)\s(width|height)="[^"]*"', r"\1", s, count=1)
    s = re.sub(r'(<svg\b[^>]*?)\s(width|height)="[^"]*"', r"\1", s, count=1)
    s = s.replace("<svg", '<svg preserveAspectRatio="xMidYMid meet"', 1) if "preserveAspectRatio" not in s[:300] else s
    # ElementTree writes the default namespace as ns0 sometimes — normalise
    s = re.sub(r"<(/?)ns0:", r"<\1", s).replace("xmlns:ns0=", "xmlns=")
    return s
