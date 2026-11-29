"""Pages → ExamDocument: cross-page joins, renumbering, totals, answer-key mapping."""
from __future__ import annotations

import re
from collections import Counter

from ..richtext import find_uncertain
from ..schemas import (
    AnswerKeyEntry, Counts, ExamDocument, ExtractedPage, FigureRef, Inferred, Instruction, Passage, Question,
    RenumberEntry, SectionHeader, TableData, TextItem, UncertainChar, fmt_points, iter_items,
)

CIRCLED = "①②③④⑤⑥⑦⑧⑨⑩"


def num_key(s: str | None) -> str:
    """'서답형 3' / '[3]' / '3.' → '3'; keeps sub-labels like '3-(1)' as '3-1'."""
    if not s:
        return ""
    digits = re.findall(r"\d+", str(s))
    return "-".join(digits)


def norm_mc_answer(ans: str) -> str:
    a = ans.strip()
    if re.fullmatch(r"[1-9]|10", a):
        return CIRCLED[int(a) - 1]
    parts = re.split(r"[,\s]+", a)
    if len(parts) > 1 and all(re.fullmatch(r"[1-9]", p) for p in parts):
        return ", ".join(CIRCLED[int(p) - 1] for p in parts)
    return a


def _set_figure_pages(items, page_index: int) -> None:
    for it in iter_items(items):
        if isinstance(it, FigureRef) and it.page is None:
            it.page = page_index


def _tag_block(block, page: ExtractedPage) -> None:
    block.source_file = page.source_file
    block.source_page = page.page_index
    if isinstance(block, Question):
        _set_figure_pages(block.stem, page.page_index)
        for sp in block.subparts:
            _set_figure_pages(sp.stem, page.page_index)
        for ch in block.choices or []:
            if ch.figure and ch.figure.page is None:
                ch.figure.page = page.page_index
    elif isinstance(block, Instruction):
        _set_figure_pages(block.content, page.page_index)


def _join_question(prev: Question, cont: Question) -> None:
    prev.stem = list(prev.stem) + list(cont.stem)
    if cont.bogi:
        prev.bogi = (prev.bogi or []) + cont.bogi
    if cont.choices:
        prev.choices = (prev.choices or []) + cont.choices
    if cont.subparts:
        subs = list(cont.subparts)
        if prev.subparts and subs and num_key(subs[0].label) == num_key(prev.subparts[-1].label):
            last = prev.subparts[-1]
            first = subs.pop(0)
            last.stem = list(last.stem) + list(first.stem)
            last.points = last.points if last.points is not None else first.points
            last.answer_template = last.answer_template or first.answer_template
            last.answer_lines = first.answer_lines if first.answer_lines is not None else last.answer_lines
        prev.subparts = list(prev.subparts) + subs
    if prev.points is None:
        prev.points = cont.points
    prev.answer_template = prev.answer_template or cont.answer_template
    if cont.answer_lines is not None:
        prev.answer_lines = cont.answer_lines
    if not prev.marked_answer and cont.marked_answer:
        prev.marked_answer = cont.marked_answer
        prev.marked_answer_source = cont.marked_answer_source


def _join_instruction(prev: Instruction, cont: Instruction) -> None:
    prev.content = list(prev.content) + list(cont.content)
    if cont.text and not prev.text:
        prev.text = cont.text


def _is_continuation(block, bi: int, page: ExtractedPage, prev) -> bool:
    if prev is None or type(block) is not type(prev):
        return False
    if getattr(block, "is_continuation", False):
        return True
    if bi == 0 and page.continues_from_previous:
        if isinstance(block, Question):
            return (not block.source_number.strip()) or num_key(block.source_number) == num_key(prev.source_number)
        return True
    return False


def merge_pages(pages: list[ExtractedPage]) -> ExamDocument:
    warnings: list[str] = []
    raw: list[Question | Instruction] = []
    answer_key: list[tuple[str, AnswerKeyEntry]] = []
    subjects: Counter[str] = Counter()
    grades: Counter[str] = Counter()
    titles: Counter[str] = Counter()
    prev = None
    prev_file = None

    for page in sorted(pages, key=lambda p: p.page_index):
        if page.inferred.subject:
            subjects[page.inferred.subject.strip()] += 1
        if page.inferred.grade:
            grades[page.inferred.grade.strip()] += 1
        if page.inferred.exam_title:
            titles[page.inferred.exam_title.strip()] += 1
        for e in page.answer_key:
            answer_key.append((page.source_file, e))
        if page.source_file != prev_file:
            prev = None          # never join across different uploaded files
            prev_file = page.source_file
        for bi, block in enumerate(page.blocks):
            if isinstance(block, SectionHeader):
                continue
            _tag_block(block, page)
            if _is_continuation(block, bi, page, prev):
                if isinstance(block, Question):
                    _join_question(prev, block)
                else:
                    _join_instruction(prev, block)
                continue
            if getattr(block, "is_continuation", False) and prev is None:
                warnings.append(
                    f"{page.source_file} p{page.page_index}: 앞 쪽에서 이어지는 내용이지만 이어 붙일 문항을 찾지 못해 그대로 둡니다"
                )
            raw.append(block)
            prev = block

    doc = ExamDocument(warnings=warnings)
    renumber(doc, raw)
    apply_answer_key(doc, answer_key)
    compute_counts(doc)
    check_continuity(doc)
    doc.inferred = Inferred(
        subject=subjects.most_common(1)[0][0] if subjects else None,
        grade=grades.most_common(1)[0][0] if grades else None,
        exam_title=titles.most_common(1)[0][0] if titles else None,
    )
    doc.has_answers = any(q.marked_answer for q in doc.questions()) or any(
        sp.marked_answer for q in doc.questions() for sp in q.subparts
    )
    return doc


def renumber(doc: ExamDocument, raw: list[Question | Instruction]) -> None:
    """Output order: all 선택형 (source order) then all 서답형 (source order).
    Shared instructions travel with the first question they apply to."""
    questions = [b for b in raw if isinstance(b, Question)]
    # attach each instruction to its first target question (by range, else the next question)
    attached: dict[int, list[Instruction]] = {}
    orphans: list[Instruction] = []
    for idx, b in enumerate(raw):
        if not isinstance(b, Instruction):
            continue
        target = None
        if b.range_first:
            for q in questions:
                if q.source_file == b.source_file and num_key(q.source_number) == num_key(b.range_first):
                    target = q
                    break
        if target is None:
            target = next((q for q in raw[idx + 1:] if isinstance(q, Question)), None)
        if target is None:
            orphans.append(b)
        else:
            attached.setdefault(id(target), []).append(b)

    mc = [q for q in questions if q.kind == "mc"]
    wr = [q for q in questions if q.kind == "written"]
    items: list[Question | Instruction] = []
    rmap: list[RenumberEntry] = []
    new_num: dict[tuple[str | None, str], Question] = {}
    for kind, group in (("mc", mc), ("written", wr)):
        for i, q in enumerate(group, 1):
            q.number = i
            q.new_label = str(i) if kind == "mc" else f"서답형{i}"
            for k, sp in enumerate(q.subparts, 1):
                m = re.findall(r"\d+", sp.label or "")
                sub_no = m[-1] if m else str(k)
                sp.new_label = f"{i}-({sub_no})"
            items.extend(attached.get(id(q), []))
            items.append(q)
            rmap.append(RenumberEntry(new_label=q.new_label, kind=kind, source_number=q.source_number,
                                      source_file=q.source_file, source_page=q.source_page))
            new_num[(q.source_file, num_key(q.source_number))] = q
    items.extend(orphans)

    for it in items:
        if isinstance(it, Instruction) and it.range_first:
            a = new_num.get((it.source_file, num_key(it.range_first)))
            b = new_num.get((it.source_file, num_key(it.range_last or it.range_first)))
            if a and b:
                if a.kind == b.kind == "mc":
                    it.new_range = f"{a.number}~{b.number}" if a is not b else f"{a.number}"
                elif a.kind == b.kind == "written":
                    it.new_range = f"서답형{a.number}~{b.number}" if a is not b else f"서답형{a.number}"
                else:
                    it.new_range = f"{a.new_label}~{b.new_label}"
            elif a:
                it.new_range = f"{a.number}" if a.kind == "mc" else f"서답형{a.number}"
                doc.warnings.append(
                    f"지시문 [{it.range_first}~{it.range_last}] 의 마지막 문항을 찾지 못해 [{it.new_range}] 로 표시했습니다")
            else:
                doc.warnings.append(f"지시문 [{it.range_first}~{it.range_last}] 의 문항 번호를 찾지 못했습니다")
    doc.items = items
    doc.renumber_map = rmap


def apply_answer_key(doc: ExamDocument, entries: list[tuple[str, AnswerKeyEntry]]) -> None:
    if not entries:
        return
    qs = doc.questions()
    for src_file, e in entries:
        key = num_key(e.source_number)
        cands = [q for q in qs if num_key(q.source_number) == key and (e.kind is None or q.kind == e.kind)]
        same_file = [q for q in cands if q.source_file == src_file]
        if same_file:
            cands = same_file
        if len(cands) != 1:
            if "-" in key:  # sub-part answer, e.g. "3-1"
                qk, sk = key.split("-", 1)
                for q in qs:
                    if q.kind == "written" and num_key(q.source_number) == qk:
                        for sp in q.subparts:
                            if num_key(sp.label).split("-")[-1] == sk.split("-")[-1]:
                                sp.marked_answer = e.answer
                continue
            doc.warnings.append(f"정답표의 {e.source_number}번 정답을 문항에 연결하지 못했습니다")
            continue
        q = cands[0]
        q.marked_answer = norm_mc_answer(e.answer) if q.kind == "mc" else e.answer
        q.marked_answer_source = "printed"


def written_points(q: Question) -> float | None:
    if q.points is not None:
        return q.points
    sub = [sp.points for sp in q.subparts if sp.points is not None]
    return sum(sub) if sub else None


def compute_counts(doc: ExamDocument) -> None:
    c = Counts()
    for q in doc.questions():
        if q.kind == "mc":
            c.mc_count += 1
            if q.points is None:
                c.missing_points.append(q.new_label)
            else:
                c.mc_points += q.points
        else:
            c.written_count += 1
            p = written_points(q)
            if p is None:
                c.missing_points.append(q.new_label)
            else:
                c.written_points += p
    c.mc_points = round(c.mc_points, 2)
    c.written_points = round(c.written_points, 2)
    doc.counts = c
    if c.missing_points:
        doc.warnings.append("배점이 없는 문항: " + ", ".join(c.missing_points) + " — 해당 문항은 [..점] 표시를 생략했습니다")


def check_continuity(doc: ExamDocument) -> None:
    by_file: dict[tuple[str | None, str], list[int]] = {}
    for q in doc.questions():
        k = num_key(q.source_number).split("-")[0]
        if k.isdigit():
            by_file.setdefault((q.source_file, q.kind), []).append(int(k))
    for (f, kind), nums in by_file.items():
        name = "선택형" if kind == "mc" else "서답형"
        for a, b in zip(nums, nums[1:]):
            if b == a:
                doc.warnings.append(f"{f}: {name} {a}번이 두 번 나옵니다 (중복 추출?)")
            elif b != a + 1 and b > a:
                doc.warnings.append(f"{f}: {name} 번호가 {a} → {b} 로 건너뜁니다 (누락 확인)")


# ---------------------------------------------------------------- report helpers

def _rich_fields(q: Question | Instruction):
    if isinstance(q, Question):
        yield from _item_texts(q.stem)
        for b in q.bogi or []:
            yield b.text
        for ch in q.choices or []:
            yield ch.text
        for sp in q.subparts:
            yield from _item_texts(sp.stem)
            yield sp.answer_template
        yield q.answer_template
    else:
        yield q.text
        yield from _item_texts(q.content)


def _item_texts(items):
    for it in iter_items(items):
        if isinstance(it, TextItem):
            yield it.text
        elif isinstance(it, TableData):
            for row in it.rows:
                for cell in row:
                    yield cell.text
        elif isinstance(it, FigureRef):
            yield it.caption
        elif isinstance(it, Passage):
            yield it.title


def collect_uncertain(doc: ExamDocument) -> list[UncertainChar]:
    out: list[UncertainChar] = []
    for it in doc.items:
        label = it.new_label if isinstance(it, Question) else f"지시문[{it.new_range or ''}]"
        for t in _rich_fields(it):
            for ch, ctx in find_uncertain(t):
                out.append(UncertainChar(question=label or "?", char=ch, context=ctx,
                                         source_file=it.source_file, source_page=it.source_page))
    return out


def points_label(q: Question) -> str:
    return fmt_points(q.points)
