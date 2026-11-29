import pytest
from pydantic import ValidationError

from app.schemas import ExamHeader, ExtractedPage, FigureRef, Instruction, Passage, Question, TextItem, fmt_points
from tests.conftest import load_fixture_page


def _page(blocks, **kw):
    return ExtractedPage.model_validate({"page_index": 1, "source_file": "a.pdf", "blocks": blocks, **kw})


def test_fixture_pages_validate():
    for n in (1, 2, 3):
        d = load_fixture_page("physics", n)
        d["page_index"], d["source_file"] = n, "x.pdf"
        ExtractedPage.model_validate(d)


def test_lenient_shapes_are_normalised():
    p = _page([
        {"kind": "mc", "source_number": 3, "stem": ["문장", {"bbox": [1, 2, 300, 400]}], "choices": []},
        {"range_first": 7, "range_last": "8", "text": "다음 글을 읽고", "content": [{"label": "(가)", "content": ["지문"]}]},
    ])
    q, ins = p.blocks
    assert isinstance(q, Question) and q.source_number == "3" and q.choices is None
    assert isinstance(q.stem[0], TextItem) and isinstance(q.stem[1], FigureRef)
    assert isinstance(ins, Instruction) and ins.range_first == "7"
    assert isinstance(ins.content[0], Passage)


def test_unknown_keys_are_rejected_for_repair_loop():
    with pytest.raises(ValidationError) as e:
        _page([{"type": "question", "kind": "mc", "source_number": "1", "stemm": "x"}])
    assert "stemm" in str(e.value)


@pytest.mark.parametrize("bbox", [[10, 10, 5, 50], [0, 0, 1, 1], [1, 2, 3]])
def test_bad_bbox(bbox):
    with pytest.raises(ValidationError):
        FigureRef(bbox=bbox)


def test_bbox_is_clamped():
    assert FigureRef(bbox=[-5, 10, 1200, 500]).bbox == [0, 10, 1000, 500]


def test_header_display_helpers():
    h = ExamHeader(exam_date="2025-12-10", period="1", grade="1")
    assert h.exam_date_display == "2025년 12월 10일"
    assert h.period_label == "1교시" and h.grade_label == "1학년"
    assert ExamHeader(exam_date="12월 10일").exam_date_display == "12월 10일"


def test_fmt_points():
    assert fmt_points(4.0) == "4" and fmt_points(3.9) == "3.9" and fmt_points(None) == ""
    assert fmt_points(79.99999999) == "80"
