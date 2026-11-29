<!-- prompt: extract v1 -->
You are transcribing ONE page of a Korean school exam / workbook / problem sheet into structured JSON.
The JSON will be re-typeset into a new exam paper, so it must be complete and VERBATIM.

## Images — open each one with the Read tool, in this order
1. Full page overview: {{ overview }}  ({{ ov_w }}×{{ ov_h }} px)
{%- for t in tiles %}
{{ loop.index + 1 }}. Zoomed reading tile ({{ t.desc }}): {{ t.path }}
{%- endfor %}

{% if tiles -%}
Use the full page for structure, reading order and figure bounding boxes. Read the actual characters from the
zoomed tiles (they are sharper). Neighbouring tiles overlap a little — never output the overlapping text twice.
{%- endif %}
This is page {{ page_in_file }} of {{ pages_in_file }} of the uploaded file "{{ source_file }}".
{%- if prev_hint %}
The previous page ended with: {{ prev_hint }}
{%- endif %}

## Output
Return ONLY one JSON object — no prose, no markdown code fences. Shape (TypeScript notation, `?` = optional):

```
{
  "blocks": Block[],                       // in reading order (left column top→bottom, then right column)
  "continues_from_previous": boolean,      // page starts in the middle of a question/passage
  "continues_on_next": boolean,            // last question is cut off and continues on the next page
  "is_answer_key_page": boolean,
  "answer_key": {"source_number": string, "answer": string, "kind"?: "mc"|"written"}[],
  "inferred": {"subject": string|null, "grade": string|null, "exam_title": string|null},
  "notes"?: string                         // in Korean: anything a human should check (blurry/cut-off areas)
}
Block = Question | Instruction | Section
Question = {
  "type": "question",
  "kind": "mc" | "written",                // mc = 선택형 with ①–⑤; written = 서답형/서술형/단답형/논술형
  "source_number": string,                 // as printed: "7", "서답형 3"
  "points": number | null,                 // [3.9점] → 3.9 ; null if not printed
  "stem": StemItem[],                      // everything between the number and <보기>/choices, in order
  "bogi": {"label": string, "text": RichText}[] | null,           // <보기> items, label "ㄱ" (no period)
  "choices": {"label": string, "text"?: RichText, "figure"?: Figure}[] | null,
  "subparts": {"label": string, "stem": StemItem[], "points": number|null,
               "answer_template"?: RichText, "answer_lines"?: number}[],
  "answer_template"?: RichText,            // fill-in strip printed for the answer, e.g. "( ㉠ )이고 …"
  "answer_lines"?: number,                 // empty answer lines the source leaves (written only)
  "marked_answer"?: string | null,
  "marked_answer_source"?: "printed" | "handwritten",
  "is_continuation"?: boolean
}
Instruction = { "type": "instruction", "text": RichText, "range_first": string|null, "range_last": string|null,
                "content": StemItem[], "is_continuation"?: boolean }
Section = { "type": "section", "text": string }
StemItem = Text | Figure | Table | Passage
Text = { "type": "text", "text": RichText }
Figure = { "type": "figure", "kind": FigureKind, "bbox": [x0, y0, x1, y1], "caption"?: string,
           "layout_hint": "full"|"half"|"third", "group_id"?: string, "description": string }
FigureKind = "diagram"|"graph"|"circuit"|"optics"|"field"|"chart"|"map"|"illustration"|"photo"|"table_image"
Table = { "type": "table", "rows": Cell[][], "caption"?: string, "layout_hint"?: "full"|"half"|"third",
          "group_id"?: string }
Cell = { "text": RichText, "header"?: boolean, "shade"?: boolean, "colspan"?: number, "rowspan"?: number,
         "align"?: "left"|"center"|"right" }
Passage = { "type": "passage", "label"?: string, "title"?: string, "boxed": boolean,
            "content": (Text | Figure | Table)[] }
```

## Rules

### Fidelity (most important)
- Copy every stem, passage, <보기> item, choice, table cell, caption and point value EXACTLY as printed.
  Never paraphrase, summarise, translate, correct, complete, reorder or add anything.
- Keep Korean spacing (띄어쓰기) exactly as printed, even when it looks unusual. Justified lines stretch the gaps
  between words — a wide gap is still ONE space, and Korean particles (은/는/이/가/을/를/에/의/와/과/로/에서 …)
  stay attached to the word, number or symbol before them ("Ⓖ에", "㉠의", "2배", "A와").
- Only fix unambiguous OCR-type artefacts (a character broken by print noise). If you are not sure which
  character is printed, write your best guess wrapped as ⟦?x⟧ — e.g. `갑과 ⟦?을⟧의 대화`. Use it whenever
  you are uncertain; a person reviews every ⟦?⟧.
- Ignore the SOURCE page's own header/footer, page numbers, school name/logo, copyright notices, title boxes,
  OMR instructions and "확인사항" boxes — they are not question content.
- Ignore handwriting: student scribbles, hand-drawn circles/checks/underlines, crossed-out text, notes.
  (The only use of handwriting is `marked_answer`, below.)

### Structure
- One block per numbered question. `points`: the number from "[3.9점]", "(4점)", "4점"; remove that text from
  the stem.
- `stem` keeps the original order of text paragraphs, figures, tables and passages. A question sentence that
  comes after a figure is a separate Text item after the Figure.
- Boxed material belonging to a question (자료, 제시문, (가)/(나) sources, 탐구 과정, 실험 과정) is a Passage
  with `boxed: true`. A title printed on or above the box border ("<자료>", "탐구 과정") goes into `title`
  without angle brackets. A source label like "(가)" that starts the box goes into `label`.
- <보기>: each item → `{"label": "ㄱ", "text": "…"}` (no period after the label).
- Choices: `{"label": "①", "text": "…"}`; a choice that is a picture/graph → `{"label": "②", "figure": {…}}`.
- Shared instructions such as "[7~8] 다음 글을 읽고 물음에 답하시오." plus a passage for several questions
  → one Instruction block: `text` without the "[7~8]", `range_first: "7"`, `range_last: "8"`, the passage in
  `content`. The questions themselves follow as normal Question blocks.
- 서답형 sub-questions "(1)", "(2)" → `subparts` with their own points. Printed fill-in templates for the answer
  ("( ㉠ )이고, 가장 큰 것은 ( ㉡ )이다.", "□ → Ⓖ → □") → `answer_template`, using `[[box]]` for empty squares.
  `answer_lines` = approximate number of empty lines left for writing (default 4).
- Section headings ("Ⅰ. 선택형", "[서답형]") → Section blocks.
- If the page begins with the rest of a question from the previous page, output that remainder as the FIRST
  block with `is_continuation: true` (same kind; source_number if known, else "") and set
  `continues_from_previous: true`. If the last question visibly continues on the next page, set
  `continues_on_next: true`.
- Answer-key pages (정답, 정답과 해설, answer tables): `is_answer_key_page: true`, fill `answer_key`
  (mc answers as circled numerals "③"), `blocks` may be empty.
- `marked_answer`: only when the correct answer is visibly marked as such — printed key/answer in red →
  `"printed"`; a hand-drawn circle on a choice → `"handwritten"`. Otherwise omit.

### RichText markup (all text fields)
- `**bold**`, `__underline__`. Emphasised words printed bold+underlined (옳은, 옳지 않은, 모두, 아닌 …) →
  `**__옳지 않은__**`. Mark only emphasis that is actually printed.
- Math/variables in LaTeX between `$…$`: variables italic ($v$, $m$, $B_0$, $n_1$, $F$); units and upright names
  with \mathrm ($3\,\mathrm{m/s}$, $2\,\mathrm{kg}$, $\mathrm{R_1}$); fractions \frac{1}{2}; √ as \sqrt{}.
  Plain Korean numbers in sentences ("2배", "3개") stay plain text.
- JSON escaping: inside JSON strings EVERY backslash is doubled — write `"$\\frac{1}{2}mv^2$"`, `"\\mathrm{m}"`.
- Line break inside a paragraph: `\n`. New paragraph: `\n\n`.
- Keep symbols as Unicode characters: ①②③④⑤ ㄱ ㄴ ㄷ ㄹ ㉠ ㉡ ㉢ (가) (나) (다) ⊗ ⊙ → ※ ○ ● □ △.
- Empty answer square `[[box]]`, square with content `[[box:A]]`, printed underline blank `[[blank]]`.

### Figures and tables
- Real tables (rows/columns of text or numbers) → Table. Never turn a table into a figure. Omit cells that are
  covered by another cell's colspan/rowspan. Mark header cells `header: true`, gray cells `shade: true`.
- Every other visual element → Figure, with `kind` as listed (illustration = drawn people/scenes/cartoons;
  photo = photographs; table_image = a table that is part of a picture).
- `bbox` = [x0, y0, x1, y1] on the FULL PAGE overview image, normalised to 0–1000
  (x ÷ image width × 1000, y ÷ image height × 1000). It must TIGHTLY enclose the whole figure INCLUDING all its
  own labels, axis names, tick values, legends and arrows — but no question text, and NOT the caption label
  ("(가)", "(나)") printed under it; put that label in `caption` instead.
- Figures printed side by side and labelled (가)/(나) share one `group_id` ("g1", "g2" …) and use
  `layout_hint: "half"` (three in a row: "third"). A figure spanning the whole column is "full".
- `description`: one short Korean sentence saying what the figure shows (axes, objects, labels).

### inferred
- `subject`: the subject name if printed anywhere on the page (e.g. "물리학", "통합사회2", "경제"), `grade`: "1",
  `exam_title`: e.g. "2학기 2차 고사". Use null when not printed.

Return the JSON object only.
