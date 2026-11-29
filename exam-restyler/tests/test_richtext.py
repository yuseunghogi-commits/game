from app.richtext import find_uncertain, inline_html, to_html, to_plain


def test_bold_underline_math():
    h = inline_html("설명으로 **__옳지 않은__** 것은? $B_0$")
    assert "<b><u>옳지 않은</u></b>" in h
    assert 'data-tex="B_0"' in h


def test_math_is_not_parsed_for_markup():
    h = inline_html("$a__b**c$ 뒤 __밑줄__")
    assert 'data-tex="a__b**c"' in h and "<u>밑줄</u>" in h


def test_long_underscore_runs_stay_literal():
    assert "____" in inline_html("빈칸 ____ 을 채우시오")


def test_paragraphs_and_breaks():
    h = to_html("첫 줄\n둘째 줄\n\n새 문단")
    assert h.count("<p>") == 2 and "<br>" in h


def test_boxes_and_blanks():
    h = inline_html("[[box]] → Ⓖ → [[box:㉠]] [[blank:6]]")
    assert 'class="ibox empty"' in h and ">㉠</span>" in h and "width:6em" in h


def test_parenthesised_blank_never_breaks():
    assert '<span class="nw">( ㉡ )</span>' in inline_html("방향으로 ( ㉡ )가 흐른다")


def test_uncertain_rendered_plain_and_reported():
    h = inline_html("갑과 ⟦?을⟧의 대화")
    assert "⟦" not in h and ">을</span>" in h
    assert find_uncertain("갑과 ⟦?을⟧의 대화")[0][0] == "을"


def test_escape_and_html_safety():
    h = inline_html("<script>alert(1)</script> \\$5")
    assert "<script>" not in h and "$5" in h


def test_to_plain():
    assert to_plain("**__옳은__** 것 $v_1$ ⟦?을⟧") == "옳은 것 v_1 을"
