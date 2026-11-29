from app.pipeline.merge import merge_pages, norm_mc_answer
from app.schemas import ExtractedPage, Instruction, Question
from tests.conftest import load_fixture_page


def page(n, blocks, src="a.pdf", **kw):
    return ExtractedPage.model_validate({"page_index": n, "source_file": src, "blocks": blocks, **kw})


def mc(num, pts=3.0, **kw):
    return {"type": "question", "kind": "mc", "source_number": str(num), "points": pts,
            "stem": [f"문항 {num}"], "choices": [{"label": "①", "text": "가"}], **kw}


def wr(num, pts=5.0, **kw):
    return {"type": "question", "kind": "written", "source_number": f"서답형 {num}", "points": pts,
            "stem": [f"서답 {num}"], **kw}


def test_renumber_mc_first_then_written_and_totals():
    doc = merge_pages([
        page(1, [mc(1), wr(1), mc(2, 4.5)]),
        page(2, [mc(3), wr(2, None, subparts=[{"label": "(1)", "stem": ["a"], "points": 2},
                                              {"label": "(2)", "stem": ["b"], "points": 3}])]),
    ])
    labels = [q.new_label for q in doc.questions()]
    assert labels == ["1", "2", "3", "서답형1", "서답형2"]
    assert doc.counts.mc_count == 3 and doc.counts.mc_points == 10.5
    assert doc.counts.written_count == 2 and doc.counts.written_points == 10
    assert doc.questions()[4].subparts[1].new_label == "2-(2)"
    assert [m.source_number for m in doc.renumber_map] == ["1", "2", "3", "서답형 1", "서답형 2"]


def test_question_split_across_pages_is_joined():
    first = mc(5)
    first["choices"] = None
    cont = {"type": "question", "kind": "mc", "source_number": "", "is_continuation": True,
            "stem": ["(계속)"], "choices": [{"label": "①", "text": "x"}, {"label": "②", "text": "y"}]}
    doc = merge_pages([page(1, [first], continues_on_next=True),
                       page(2, [cont, mc(6)], continues_from_previous=True)])
    qs = doc.questions()
    assert len(qs) == 2
    assert len(qs[0].stem) == 2 and len(qs[0].choices) == 2


def test_no_join_across_files():
    cont = mc(1, is_continuation=True)
    doc = merge_pages([page(1, [mc(1)], src="a.pdf"), page(2, [cont], src="b.pdf")])
    assert len(doc.questions()) == 2
    assert any("이어 붙일" in w for w in doc.warnings)


def test_missing_points_warned_and_skipped():
    doc = merge_pages([page(1, [mc(1, None), mc(2)])])
    assert doc.counts.missing_points == ["1"]
    assert doc.counts.mc_points == 3
    assert any("배점이 없는" in w for w in doc.warnings)


def test_instruction_range_is_renumbered_and_kept_before_its_question():
    ins = {"type": "instruction", "text": "다음 글을 읽고 물음에 답하시오.", "range_first": "7", "range_last": "8",
           "content": [{"type": "passage", "boxed": True, "content": ["지문"]}]}
    doc = merge_pages([page(1, [wr(1), mc(6), ins, mc(7), mc(8)])])
    items = doc.items
    i = next(k for k, it in enumerate(items) if isinstance(it, Instruction))
    assert isinstance(items[i + 1], Question) and items[i + 1].source_number == "7"
    assert items[i].new_range == "2~3"


def test_answer_key_page_maps_answers():
    d1, d2, d3 = (load_fixture_page("physics", n) for n in (1, 2, 3))
    pages = [ExtractedPage.model_validate({**d, "page_index": n, "source_file": "f.pdf"}) for n, d in ((1, d1), (2, d2), (3, d3))]
    doc = merge_pages(pages)
    ans = {q.new_label: q.marked_answer for q in doc.questions()}
    assert ans["1"] == "③" and ans["2"] == "④" and ans["4"] == "①"
    assert doc.has_answers


def test_number_gap_warning():
    doc = merge_pages([page(1, [mc(1), mc(3)])])
    assert any("1 → 3" in w for w in doc.warnings)


def test_norm_mc_answer():
    assert norm_mc_answer("3") == "③" and norm_mc_answer("2, 4") == "②, ④" and norm_mc_answer("⑤") == "⑤"
