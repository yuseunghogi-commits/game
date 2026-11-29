"""Layout engine: measure every block in Chromium, pack greedily into columns/pages in Python,
then hand the plan back to the page (app/templates/layout.js) which moves the DOM nodes.

Pure functions (``decide_choice_layout``, ``pack_section``) are unit-tested with synthetic
heights; ``LayoutEngine`` drives a Playwright page.
"""
from __future__ import annotations

import logging
from dataclasses import asdict, dataclass, field

log = logging.getLogger(__name__)


# ---------------------------------------------------------------- choice layout

def decide_choice_layout(widths: list[float], avail: float, em: float, gap_em: float = 1.0) -> str:
    """Pick how ①–⑤ are arranged from their natural (single-line) widths.

    row       all on one line in equal cells (tab-stop look) — needs n×max + gaps ≤ width
    row-flex  all on one line, evenly spaced (space-between) — needs sum + gaps ≤ width
    grid3     3 + 2   (five choices only)
    grid2     2 + 2 (+1)
    col       one per line with hanging indent
    """
    n = len(widths)
    if n == 0:
        return "col"
    gap = gap_em * em
    tol = 0.5
    mx = max(widths)
    if n * mx + (n - 1) * gap <= avail + tol:
        return "row"
    if sum(widths) + (n - 1) * gap <= avail + tol:
        return "row-flex"
    if n == 5 and 3 * mx + 2 * gap <= avail + tol:
        return "grid3"
    if n >= 4 and 2 * mx + gap <= avail + tol:
        return "grid2"
    return "col"


# ---------------------------------------------------------------- packing

@dataclass
class MPart:
    top: float
    bottom: float
    keep: bool = False          # keep with the previous part (no break allowed before it)


@dataclass
class MBlock:
    id: str
    height: float
    parts: list[MPart]
    keep_with_next: bool = False
    section: str = "exam"

    @property
    def whole_height(self) -> float:
        if not self.parts:
            return self.height
        return max(self.height, self.parts[-1].bottom)

    def frag_height(self, start: int, end: int) -> float:
        if start == 0 and end == len(self.parts) - 1:
            return self.whole_height
        top = 0.0 if start == 0 else self.parts[start].top
        return self.parts[end].bottom - top

    def units(self) -> list[tuple[int, int]]:
        """Maximal runs of parts that must stay together."""
        if not self.parts:
            return [(0, -1)]
        out: list[tuple[int, int]] = []
        s = 0
        for k in range(1, len(self.parts)):
            if not self.parts[k].keep:
                out.append((s, k - 1))
                s = k
        out.append((s, len(self.parts) - 1))
        return out


@dataclass
class Frag:
    id: str
    start: int
    end: int
    y: float
    height: float
    whole: bool
    bottom: bool = False


@dataclass
class SectionPlan:
    columns: list[list[Frag]] = field(default_factory=list)
    warnings: list[str] = field(default_factory=list)
    cols_per_page: int = 2

    @property
    def n_pages(self) -> int:
        return max(1, -(-len(self.columns) // self.cols_per_page))

    def pages(self) -> list[list[list[Frag]]]:
        cols = list(self.columns)
        while len(cols) % self.cols_per_page:
            cols.append([])
        if not cols:
            cols = [[] for _ in range(self.cols_per_page)]
        return [cols[i:i + self.cols_per_page] for i in range(0, len(cols), self.cols_per_page)]

    def to_js(self, tpl_first: str, tpl_rest: str, total: int | None = None) -> dict:
        return {
            "tpl_first": tpl_first,
            "tpl_rest": tpl_rest,
            "total": total if total is not None else self.n_pages,
            "pages": [{"cols": [[asdict(f) for f in col] for col in pg]} for pg in self.pages()],
        }


def simulate_split(b: MBlock, c: int, y: float, capacity, gap: float):
    """Split block ``b`` starting at column ``c``/offset ``y``. Returns (frags, end_col, end_y, warnings)."""
    units = b.units()
    last = len(b.parts) - 1
    frags: list[tuple[int, Frag]] = []
    warns: list[str] = []
    s = 0
    while s < len(units):
        g = gap if y > 0 else 0.0
        avail = capacity(c) - (y + g)
        e = s - 1
        while e + 1 < len(units) and b.frag_height(units[s][0], units[e + 1][1]) <= avail:
            e += 1
        if e < s:
            if y > 0:
                c, y = c + 1, 0.0
                continue
            e = s
            warns.append(f"'{b.id}' 의 일부가 한 단보다 길어 단 아래로 넘칠 수 있습니다 "
                         f"({b.frag_height(units[s][0], units[s][1]):.0f}px > {capacity(c):.0f}px)")
        start, end = units[s][0], units[e][1]
        fh = b.frag_height(start, end)
        frags.append((c, Frag(b.id, start, end, y + g, fh, start == 0 and end == last)))
        y += g + fh
        s = e + 1
        if s < len(units):
            c, y = c + 1, 0.0
    return frags, c, y, warns


def pack_section(
    blocks: list[MBlock],
    first_cap: float,
    cap: float,
    gap: float,
    note: MBlock | None = None,
    safety: float = 3.0,
    cols_per_page: int = 2,
    note_gap: float | None = None,
) -> SectionPlan:
    """Greedy column packing.

    * Blocks are placed top-to-bottom, left column then right column, page by page.
    * A block that does not fit in the remaining space moves to the next column (whitespace at the
      bottom of a column is normal).  It is split only if it is taller than a whole column, and only
      at allowed part boundaries (a part with ``keep`` never starts a fragment).
    * ``keep_with_next`` blocks (shared instructions) need room for the first unit of the next block.
    * ``note`` (the final "확인사항" box) is pinned to the bottom of the last column, or of the next
      column / a new page when it does not fit.
    """
    plan = SectionPlan(columns=[[]], cols_per_page=cols_per_page)
    c = 0
    y = 0.0

    def capacity(ci: int) -> float:
        return (first_cap if ci < cols_per_page else cap) - safety

    def new_col() -> None:
        nonlocal c, y
        c += 1
        y = 0.0
        while len(plan.columns) <= c:
            plan.columns.append([])

    def gap_at(yy: float) -> float:
        return gap if yy > 0 else 0.0

    for i, b in enumerate(blocks):
        h = b.whole_height
        last = len(b.parts) - 1
        tail = 0.0
        if b.keep_with_next and i + 1 < len(blocks):
            nb = blocks[i + 1]
            u0 = nb.units()[0]
            tail = gap + nb.frag_height(u0[0], u0[1])

        if y + gap_at(y) + h + tail <= capacity(c):
            plan.columns[c].append(Frag(b.id, 0, last, y + gap_at(y), h, True))
            y += gap_at(y) + h
            continue
        if y > 0 and h + tail <= capacity(c + 1):
            new_col()
            plan.columns[c].append(Frag(b.id, 0, last, 0.0, h, True))
            y = h
            continue
        if y > 0 and h <= capacity(c + 1):
            new_col()
            plan.columns[c].append(Frag(b.id, 0, last, 0.0, h, True))
            y = h
            continue
        if y == 0 and h <= capacity(c):
            plan.columns[c].append(Frag(b.id, 0, last, 0.0, h, True))
            y = h
            continue

        # --- taller than a column: split at allowed boundaries.  Try starting here and starting on a
        # fresh column; keep whichever ends earlier / uses fewer fragments.
        options = [simulate_split(b, c, y, capacity, gap)]
        if y > 0:
            options.append(simulate_split(b, c + 1, 0.0, capacity, gap))
        frags, c_end, y_end, warns = min(options, key=lambda o: (o[1], len(o[0]), o[2]))
        for ci, fr in frags:
            while len(plan.columns) <= ci:
                plan.columns.append([])
            plan.columns[ci].append(fr)
        plan.warnings.extend(warns)
        c, y = c_end, y_end

    if note is not None:
        # §5: final page, bottom of the RIGHT column (last column of the page); a new page if it does not fit.
        nh = note.whole_height
        last = len(note.parts) - 1
        right = cols_per_page - 1
        if c % cols_per_page != right:
            while c % cols_per_page != right:
                new_col()
        elif y + (note_gap if note_gap is not None else gap * 0.4 if y > 0 else 0.0) + nh > capacity(c):
            new_col()
            while c % cols_per_page != right:
                new_col()
        plan.columns[c].append(Frag(note.id, 0, last, max(0.0, capacity(c) + safety - nh), nh, True, bottom=True))

    while plan.columns and not plan.columns[-1] and len(plan.columns) > 1:
        plan.columns.pop()
    return plan


def note_only_last_page(plan: SectionPlan, note_id: str) -> bool:
    pages = plan.pages()
    if len(pages) < 2:
        return False
    frags = [f for col in pages[-1] for f in col]
    return bool(frags) and all(f.id == note_id for f in frags)


def pack_exam(blocks: list[MBlock], first_cap: float, cap: float, gap: float, note: MBlock | None,
              safety: float = 3.0, squeeze: tuple[float, ...] = (0.85, 0.7)) -> SectionPlan:
    """pack_section, but if the final note would sit alone on an extra page, retry with tighter
    question gaps (never below 0.7×) so the note fits on the last page with the questions."""
    plan = pack_section(blocks, first_cap, cap, gap, note=note, safety=safety)
    if note is None or not note_only_last_page(plan, note.id):
        return plan
    for f in squeeze:
        alt = pack_section(blocks, first_cap, cap, gap * f, note=note, safety=safety)
        if alt.n_pages < plan.n_pages:
            alt.warnings.append(f"확인사항이 혼자 새 쪽으로 넘어가지 않도록 문항 간격을 {round(f * 100)}% 로 줄였습니다")
            return alt
    return plan


# ---------------------------------------------------------------- Playwright driver

@dataclass
class LayoutResult:
    n_pages: int
    n_answer_pages: int
    warnings: list[str]
    math_errors: list[dict]
    choice_layouts: dict[str, str]
    overflow: list[dict]


def run_layout(page, cfg_safety: float = 3.0) -> LayoutResult:
    """Run the full measure → pack → apply cycle on a loaded render page (sync Playwright Page)."""
    warnings: list[str] = []
    math_errors = page.evaluate("ER.renderMath()")
    page.evaluate("ER.settle()")
    choices = page.evaluate("ER.measureChoices()")
    decisions = {c["id"]: decide_choice_layout(c["widths"], c["avail"], c["em"]) for c in choices}
    page.evaluate("d => ER.applyChoices(d)", decisions)
    page.evaluate("ER.settle()")
    page.evaluate("ER.fixLabels()")
    page.evaluate("ER.settle()")
    page.evaluate("ER.fixLabels()")
    geo = page.evaluate("ER.geometry()")
    raw = page.evaluate("ER.measure()")

    def to_block(d: dict) -> MBlock:
        return MBlock(
            id=d["id"],
            height=float(d["height"]),
            parts=[MPart(float(p["top"]), float(p["bottom"]), bool(p["keep"])) for p in d["parts"]],
            keep_with_next=bool(d.get("keep_with_next")),
            section=d.get("section", "exam"),
        )

    blocks = [to_block(d) for d in raw]
    exam = [b for b in blocks if b.section == "exam" and b.id != "final-note"]
    note = next((b for b in blocks if b.id == "final-note"), None)
    answers = [b for b in blocks if b.section == "answers"]

    plan = pack_exam(exam, geo["first_col_h"], geo["col_h"], geo["q_gap"], note=note, safety=cfg_safety)
    warnings += plan.warnings
    sections = [plan.to_js("tpl-exam-first", "tpl-exam-rest")]
    n_ans = 0
    if answers:
        aplan = pack_section(answers, geo["col_h"], geo["col_h"], geo["q_gap"] * 0.6, safety=cfg_safety)
        warnings += aplan.warnings
        sections.append(aplan.to_js("tpl-ans", "tpl-ans"))
        n_ans = aplan.n_pages
    page.evaluate("p => ER.applyPlan(p)", sections)
    page.evaluate("ER.settle()")
    overflow = page.evaluate("ER.checkOverflow()")
    for o in overflow:
        warnings.append(f"단 넘침: '{o['id']}' 가 {o['over']:.1f}px 넘쳤습니다")
    return LayoutResult(plan.n_pages, n_ans, warnings, math_errors, decisions, overflow)
