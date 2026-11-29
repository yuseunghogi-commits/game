"""Pydantic models — the single source of truth for every JSON artifact in a job.

LLM-facing models (what `claude -p` must return) use ``extra="forbid"`` so that a misspelled key
triggers the repair loop instead of silently dropping content.  A few harmless shapes are
normalised before validation (plain strings in content lists become text items, a missing
``type`` discriminator is inferred from the keys that are present).

RichText is a plain string in a small markup language — see ``app/richtext.py``:
``**bold**``, ``__underline__``, ``$inline LaTeX$``, ``[[box]]``, ``[[blank:4]]``, ``⟦?x⟧`` (uncertain
character), ``\\n`` line break, blank line = new paragraph.
"""
from __future__ import annotations

from datetime import date
from typing import Annotated, Any, Literal, Union

from pydantic import BaseModel, ConfigDict, Field, field_validator, model_validator

RichText = str

FigureKind = Literal[
    "diagram", "graph", "circuit", "optics", "field", "chart", "map",
    "illustration", "photo", "table_image",
]
LayoutHint = Literal["full", "half", "third"]


class _LLM(BaseModel):
    """Base for models Claude produces."""
    model_config = ConfigDict(extra="forbid", populate_by_name=True)


class _Free(BaseModel):
    model_config = ConfigDict(extra="ignore")


# ---------------------------------------------------------------- helpers for lenient parsing

def _infer_item_type(d: dict) -> str | None:
    if "type" in d:
        return d["type"]
    if "bbox" in d:
        return "figure"
    if "rows" in d:
        return "table"
    if "content" in d and ("label" in d or "boxed" in d or "title" in d):
        return "passage"
    if "text" in d:
        return "text"
    return None


def _normalise_items(v: Any) -> Any:
    if v is None:
        return []
    if isinstance(v, str):
        return [{"type": "text", "text": v}] if v.strip() else []
    if isinstance(v, list):
        out = []
        for it in v:
            if isinstance(it, str):
                if it.strip():
                    out.append({"type": "text", "text": it})
            elif isinstance(it, dict):
                t = _infer_item_type(it)
                if t and "type" not in it:
                    it = {"type": t, **it}
                out.append(it)
            else:
                out.append(it)
        return out
    return v


# ---------------------------------------------------------------- content items

class TextItem(_LLM):
    type: Literal["text"] = "text"
    text: RichText


class TableCell(_LLM):
    text: RichText = ""
    rowspan: int = Field(1, ge=1, le=60)
    colspan: int = Field(1, ge=1, le=30)
    header: bool = False
    align: Literal["left", "center", "right"] | None = None
    shade: bool = False

    @model_validator(mode="before")
    @classmethod
    def _cell_from_str(cls, v: Any) -> Any:
        if isinstance(v, (str, int, float)):
            return {"text": str(v)}
        return v


class TableData(_LLM):
    type: Literal["table"] = "table"
    rows: list[list[TableCell]]
    caption: str | None = None
    col_widths: list[float] | None = None
    layout_hint: LayoutHint = "full"
    group_id: str | None = None

    @field_validator("rows")
    @classmethod
    def _non_empty(cls, v: list[list[TableCell]]) -> list[list[TableCell]]:
        if not v or not any(v):
            raise ValueError("table needs at least one row with one cell")
        return v


class FigureRef(_LLM):
    type: Literal["figure"] = "figure"
    # [x0, y0, x1, y1] normalised to 0..1000 of the FULL page image (see docs/architecture.md)
    bbox: list[float]
    kind: FigureKind = "diagram"
    caption: str | None = None
    layout_hint: LayoutHint = "full"
    group_id: str | None = None
    description: str | None = None
    # --- assigned by the pipeline (Claude may leave these out) ---
    id: str | None = None
    page: int | None = None          # 1-based page index the bbox refers to
    bbox_px: list[int] | None = None
    width_frac: float | None = None  # width as a fraction of the output column
    aspect: float | None = None      # height / width of the final crop
    render: Literal["svg", "png"] | None = None
    asset: str | None = None         # path relative to the job dir

    @field_validator("bbox")
    @classmethod
    def _check_bbox(cls, v: list[float]) -> list[float]:
        if len(v) != 4:
            raise ValueError("bbox must be [x0, y0, x1, y1]")
        x0, y0, x1, y1 = (max(0.0, min(1000.0, float(a))) for a in v)
        if x1 - x0 < 2 or y1 - y0 < 2:
            raise ValueError("bbox is empty or inverted (need x0<x1, y0<y1, values 0..1000)")
        return [x0, y0, x1, y1]


class Passage(_LLM):
    type: Literal["passage"] = "passage"
    label: str | None = None        # "(가)", "자료", …
    title: str | None = None        # title drawn on the top border, e.g. "< 자 료 >"
    boxed: bool = True
    content: list[Annotated[Union[TextItem, FigureRef, TableData], Field(discriminator="type")]] = []

    @field_validator("content", mode="before")
    @classmethod
    def _norm(cls, v: Any) -> Any:
        return _normalise_items(v)


StemItem = Annotated[Union[TextItem, FigureRef, TableData, Passage], Field(discriminator="type")]


class BogiItem(_LLM):
    label: str
    text: RichText


class Choice(_LLM):
    label: str
    text: RichText = ""
    figure: FigureRef | None = None


class AIAnswer(_Free):
    answer: str
    explanation: str | None = None
    confidence: Literal["high", "medium", "low"] | None = None


class Subpart(_LLM):
    label: str
    stem: list[StemItem] = []
    points: float | None = None
    answer_template: RichText | None = None
    answer_lines: int | None = Field(None, ge=0, le=40)
    marked_answer: str | None = None
    # pipeline
    new_label: str | None = None
    ai_answer: AIAnswer | None = None

    @field_validator("stem", mode="before")
    @classmethod
    def _norm(cls, v: Any) -> Any:
        return _normalise_items(v)


class Question(_LLM):
    type: Literal["question"] = "question"
    kind: Literal["mc", "written"]
    source_number: str
    points: float | None = None
    stem: list[StemItem] = []
    bogi: list[BogiItem] | None = None
    choices: list[Choice] | None = None
    subparts: list[Subpart] = []
    answer_template: RichText | None = None
    answer_lines: int | None = Field(None, ge=0, le=40)
    marked_answer: str | None = None
    marked_answer_source: Literal["printed", "handwritten"] | None = None
    is_continuation: bool = False
    # --- assigned by the pipeline ---
    new_label: str | None = None      # "1" for 선택형, "서답형1" for 서답형
    number: int | None = None         # 1-based within its kind
    source_file: str | None = None
    source_page: int | None = None
    ai_answer: AIAnswer | None = None

    @field_validator("stem", mode="before")
    @classmethod
    def _norm(cls, v: Any) -> Any:
        return _normalise_items(v)

    @field_validator("source_number", mode="before")
    @classmethod
    def _num_str(cls, v: Any) -> Any:
        return str(v) if isinstance(v, (int, float)) else v

    @field_validator("bogi", "choices", mode="before")
    @classmethod
    def _empty_none(cls, v: Any) -> Any:
        return None if v == [] else v

    def all_figures(self) -> list[FigureRef]:
        figs: list[FigureRef] = []
        for it in iter_items(self.stem):
            if isinstance(it, FigureRef):
                figs.append(it)
        for sp in self.subparts:
            for it in iter_items(sp.stem):
                if isinstance(it, FigureRef):
                    figs.append(it)
        for ch in self.choices or []:
            if ch.figure:
                figs.append(ch.figure)
        return figs


class SectionHeader(_LLM):
    type: Literal["section"] = "section"
    text: str


class Instruction(_LLM):
    """Shared instruction / passage that applies to several questions, e.g. "[7~8] 다음 글을 읽고 …"."""
    type: Literal["instruction"] = "instruction"
    text: RichText = ""
    range_first: str | None = None
    range_last: str | None = None
    content: list[StemItem] = []
    is_continuation: bool = False
    # pipeline
    new_range: str | None = None
    source_file: str | None = None
    source_page: int | None = None

    @field_validator("content", mode="before")
    @classmethod
    def _norm(cls, v: Any) -> Any:
        return _normalise_items(v)

    @field_validator("range_first", "range_last", mode="before")
    @classmethod
    def _num_str(cls, v: Any) -> Any:
        return str(v) if isinstance(v, (int, float)) else v

    def all_figures(self) -> list[FigureRef]:
        return [it for it in iter_items(self.content) if isinstance(it, FigureRef)]


PageBlock = Annotated[Union[Question, SectionHeader, Instruction], Field(discriminator="type")]


class AnswerKeyEntry(_LLM):
    source_number: str
    answer: str
    kind: Literal["mc", "written"] | None = None

    @field_validator("source_number", "answer", mode="before")
    @classmethod
    def _to_str(cls, v: Any) -> Any:
        return str(v) if isinstance(v, (int, float)) else v


class Inferred(_LLM):
    subject: str | None = None
    grade: str | None = None
    exam_title: str | None = None


class ExtractedPage(_LLM):
    page_index: int                       # 1-based, injected by the pipeline
    source_file: str                      # injected by the pipeline
    blocks: list[PageBlock] = []
    continues_from_previous: bool = False
    continues_on_next: bool = False
    is_answer_key_page: bool = False
    answer_key: list[AnswerKeyEntry] = []
    inferred: Inferred = Inferred()
    notes: str | None = None

    @field_validator("blocks", mode="before")
    @classmethod
    def _infer_block_types(cls, v: Any) -> Any:
        if not isinstance(v, list):
            return v
        out = []
        for b in v:
            if isinstance(b, dict) and "type" not in b:
                if "kind" in b and "source_number" in b:
                    b = {"type": "question", **b}
                elif "range_first" in b or "content" in b:
                    b = {"type": "instruction", **b}
                elif set(b) == {"text"}:
                    b = {"type": "section", **b}
            out.append(b)
        return out


def iter_items(items: list) -> Any:
    """Yield stem items recursively (passages yield themselves and their content)."""
    for it in items:
        yield it
        if isinstance(it, Passage):
            yield from it.content


# ---------------------------------------------------------------- merged document

DocItem = Annotated[Union[Question, Instruction], Field(discriminator="type")]


class Counts(_Free):
    mc_count: int = 0
    written_count: int = 0
    mc_points: float = 0
    written_points: float = 0
    missing_points: list[str] = []


class RenumberEntry(_Free):
    new_label: str
    kind: Literal["mc", "written"]
    source_number: str
    source_file: str | None = None
    source_page: int | None = None


class ExamDocument(_Free):
    items: list[DocItem] = []
    counts: Counts = Counts()
    inferred: Inferred = Inferred()
    renumber_map: list[RenumberEntry] = []
    warnings: list[str] = []
    has_answers: bool = False

    def questions(self) -> list[Question]:
        return [it for it in self.items if isinstance(it, Question)]

    def all_figures(self) -> list[tuple[str, FigureRef]]:
        """(owner label, figure) for every figure in output order."""
        out: list[tuple[str, FigureRef]] = []
        for it in self.items:
            label = it.new_label if isinstance(it, Question) else f"지시문 {it.new_range or ''}".strip()
            for f in it.all_figures():
                out.append((label or "?", f))
        return out


# ---------------------------------------------------------------- job header / options

class ExamHeader(_Free):
    school_year: str = "2025"
    exam_name: str = "2학기 2차 고사"
    grade: str = "1"
    subject: str = ""
    target_classes: str = "1학년 1~8반"
    exam_date: str = ""          # ISO "2025-12-10" (from the date picker) or free text
    period: str = "1"
    paper: Literal["B4", "A4"] = "B4"
    ai_solve: bool = False
    include_answer_page: bool = True

    @property
    def exam_date_display(self) -> str:
        s = (self.exam_date or "").strip()
        try:
            d = date.fromisoformat(s)
            return f"{d.year}년 {d.month}월 {d.day}일"
        except ValueError:
            return s

    @property
    def grade_label(self) -> str:
        g = (self.grade or "").strip()
        return g if not g or g.endswith("학년") else f"{g}학년"

    @property
    def period_label(self) -> str:
        p = (self.period or "").strip()
        if not p:
            return ""
        return p if p.endswith("교시") else f"{p}교시"


# ---------------------------------------------------------------- AI verdicts

class SvgVerdict(_Free):
    match: bool
    issues: list[str] = []


# ---------------------------------------------------------------- report

class UncertainChar(_Free):
    question: str
    char: str
    context: str
    source_file: str | None = None
    source_page: int | None = None


class FigureReport(_Free):
    id: str
    question: str
    kind: str
    status: Literal["svg_verified", "svg_unverified", "png_fallback", "png_kind", "missing"]
    rounds: int = 0
    reason: str | None = None
    issues: list[str] = []


class AnswerReport(_Free):
    label: str
    answer: str
    points: float | None = None
    source: Literal["printed", "handwritten", "answer_key", "ai"]


class Stats(_Free):
    claude_calls: int = 0
    claude_failures: int = 0
    claude_seconds: float = 0
    total_seconds: float = 0
    steps: dict[str, float] = {}
    pages_in: int = 0
    pages_out: int = 0


class Report(_Free):
    job_id: str
    status: str = "running"
    created_at: str | None = None
    finished_at: str | None = None
    header: ExamHeader | None = None
    counts: Counts = Counts()
    renumber_map: list[RenumberEntry] = []
    uncertain: list[UncertainChar] = []
    figures: list[FigureReport] = []
    missing_points: list[str] = []
    answers: list[AnswerReport] = []
    warnings: list[str] = []
    stats: Stats = Stats()

    @property
    def fallbacks(self) -> list[FigureReport]:
        return [f for f in self.figures if f.status.startswith("png") or f.status == "missing"]


def fmt_points(p: float | None) -> str:
    if p is None:
        return ""
    r = round(float(p), 2)
    return str(int(r)) if r == int(r) else f"{r:g}"
