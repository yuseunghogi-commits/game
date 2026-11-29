<!-- prompt: verify_svg v1 -->
Compare two images of the same exam figure. Open both with the Read tool:
A — original (scan/photo crop): {{ crop }}
B — redrawn vector version, rendered: {{ render }}

Is B a faithful redraw of A for use in an exam paper? B must contain every label, letter, number, tick value,
symbol, arrow and line of A with the same meaning: dashed vs solid, arrow directions, which label belongs to
which element, relative positions/proportions, graph shapes and the values they pass through.

Ignore (these are NOT problems): different fonts or line thickness, cleaner/straighter lines, small shifts
(< about 3 % of the figure size), removed handwriting/noise/stains, a missing caption such as "(가)" below the
figure, and fragments of question text in A that are not part of the figure.

Return ONLY JSON, no prose:
{"match": true|false, "issues": ["concrete, fixable problem in B — what is wrong and where", …]}
Write the issues in Korean. If match is true, issues may be empty.
