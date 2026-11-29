<!-- prompt: revise_svg v1 -->
You redrew an exam figure as SVG, and a check found problems. Fix them.
Open these with the Read tool:
- original figure: {{ crop }}  ({{ w }}×{{ h }} px)
- your current SVG source: {{ svg_path }}
- how your SVG renders: {{ render }}

Problems to fix:
{%- for i in issues %}
- {{ i }}
{%- endfor %}

Keep everything that is already correct. Same rules as before: viewBox="0 0 {{ w }} {{ h }}", monochrome,
main strokes {{ s_main }} / thin {{ s_thin }}, every label as `<text>` (Korean/upright: "Noto Sans KR"; italic
variables: font-family="KaTeX_Math" font-style="italic"), dashed vs solid and arrowheads exactly like the
original, no caption, no images/scripts/external references.
Output ONLY the complete corrected SVG, from `<svg` to `</svg>`.
