import pytest

from app.pipeline.layout import MBlock, MPart, decide_choice_layout, pack_exam, pack_section


# ------------------------------------------------------------ choice layout

@pytest.mark.parametrize("widths,avail,expected", [
    ([30, 30, 40, 40, 50], 400, "row"),            # short combos: equal cells
    ([30, 30, 60, 60, 95], 330, "row-flex"),       # fit on a line only with variable widths
    ([90, 90, 90, 90, 90], 330, "grid3"),          # 3 + 2
    ([140, 120, 150, 130, 145], 330, "grid2"),     # 2 + 2 + 1
    ([300, 250, 280, 260, 290], 330, "col"),       # one per line
    ([100, 100, 100, 100], 330, "grid2"),          # four → 2 + 2, never 3 + 1
])
def test_choice_layout(widths, avail, expected):
    assert decide_choice_layout(widths, avail, em=13.3) == expected


def test_choice_layout_requires_one_em_gap():
    # 5×64 = 320 + 4 gaps of 13.3 > 330 → not "row"
    assert decide_choice_layout([64] * 5, 330, em=13.3) != "row"


# ------------------------------------------------------------ packer

def blk(id, *heights, keep=None, kwn=False):
    """Block made of parts with given heights and 10px internal gaps."""
    parts, y = [], 0.0
    for i, h in enumerate(heights):
        if i:
            y += 10
        parts.append(MPart(y, y + h, bool(keep and i in keep)))
        y += h
    return MBlock(id, y, parts, keep_with_next=kwn)


def ids(plan):
    return [[f.id for f in col] for col in plan.columns]


def test_greedy_fill_and_move_to_next_column():
    blocks = [blk("cover", 300), blk("q1", 400), blk("q2", 300), blk("q3", 500)]
    plan = pack_section(blocks, first_cap=1000, cap=1100, gap=40, safety=0)
    assert ids(plan) == [["cover", "q1"], ["q2", "q3"]]
    assert plan.columns[0][1].y == 340          # 300 + gap
    assert plan.n_pages == 1


def test_block_is_not_split_when_it_fits_an_empty_column():
    blocks = [blk("a", 900), blk("b", 300, 300, 300)]  # b = 920 tall, fits a fresh column
    plan = pack_section(blocks, first_cap=1000, cap=1000, gap=40, safety=0)
    assert ids(plan) == [["a"], ["b"]] and plan.columns[1][0].whole


def test_oversized_block_splits_at_part_boundaries_and_continues():
    big = blk("big", 400, 400, 400, 200)  # 1430 tall > 1000
    plan = pack_section([blk("a", 200), big], first_cap=1000, cap=1000, gap=40, safety=0)
    frags = [f for col in plan.columns for f in col if f.id == "big"]
    # starting under "a" would need 3 pieces ([0] [1-2] [3]); a fresh column needs only 2
    assert len(frags) == 2
    assert (frags[0].start, frags[0].end) == (0, 1)
    assert (frags[1].start, frags[1].end) == (2, 3)
    assert ids(plan) == [["a"], ["big"], ["big"]]


def test_oversized_block_uses_remaining_space_when_that_is_not_worse():
    big = blk("big", 300, 300, 300, 300, 300)    # 1540 tall
    plan = pack_section([blk("a", 200), big], first_cap=1000, cap=1000, gap=40, safety=0)
    # here: [0-1] (610 after a) + [2-4] (920) → ends col 1;  fresh: [0-2] + [3-4] → ends col 2
    assert ids(plan) == [["a", "big"], ["big"]]


def test_keep_part_never_starts_a_fragment():
    # choices (part 3) are kept with the 보기 (part 2)
    big = blk("q", 500, 300, 300, 120, keep={3})
    plan = pack_section([big], first_cap=900, cap=900, gap=40, safety=0)
    starts = [f.start for col in plan.columns for f in col]
    assert 3 not in starts


def test_keep_with_next_moves_instruction_with_first_part_of_question():
    plan = pack_section([blk("q1", 700), blk("instr", 150, kwn=True), blk("q2", 100, 200)],
                        first_cap=1000, cap=1000, gap=40, safety=0)
    # instruction alone would fit after q1 (700+40+150=890) but q2's first part would not (890+40+100>1000)
    assert ids(plan) == [["q1"], ["instr", "q2"]]


def test_final_note_bottom_of_right_column_of_last_page():
    # content ends in the left column → note at the bottom of the (empty) right column
    plan = pack_section([blk("q1", 300)], 1000, 1000, 40, note=blk("note", 60), safety=0)
    assert ids(plan) == [["q1"], ["note"]]
    note = plan.columns[1][0]
    assert note.bottom and note.y == 940 and plan.n_pages == 1
    # content ends in the right column with room → same column
    plan2 = pack_section([blk("q1", 900), blk("q2", 300)], 1000, 1000, 40, note=blk("note", 60), safety=0)
    assert ids(plan2) == [["q1"], ["q2", "note"]]
    # right column full → new page, right column
    plan3 = pack_section([blk("q1", 900), blk("q2", 960)], 1000, 1000, 40, note=blk("note", 60), safety=0)
    assert ids(plan3) == [["q1"], ["q2"], [], ["note"]] and plan3.n_pages == 2


def test_pages_and_page_count():
    blocks = [blk(f"q{i}", 600) for i in range(7)]
    plan = pack_section(blocks, 1000, 1000, 40, safety=0)
    assert len(plan.columns) == 7 and plan.n_pages == 4
    pages = plan.pages()
    assert len(pages) == 4 and pages[-1][1] == []


def test_first_page_capacity_used_for_first_two_columns():
    blocks = [blk("a", 800), blk("b", 800), blk("c", 950)]
    plan = pack_section(blocks, first_cap=850, cap=1000, gap=40, safety=0)
    assert ids(plan) == [["a"], ["b"], ["c"]]


def test_note_alone_on_new_page_is_avoided_by_tighter_gaps():
    blocks = [blk("q1", 450), blk("q2", 450), blk("q3", 300), blk("q4", 300), blk("q5", 220)]
    note = blk("note", 60)
    loose = pack_section(blocks, 1000, 1000, 60, note=note, safety=0)
    assert loose.n_pages == 2 and [f.id for col in loose.pages()[-1] for f in col] == ["note"]
    tight = pack_exam(blocks, 1000, 1000, 60, note, safety=0)
    assert tight.n_pages == 1 and tight.columns[1][-1].id == "note"
    assert any("간격" in w for w in tight.warnings)
