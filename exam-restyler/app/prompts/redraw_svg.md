<!-- prompt: redraw_svg v1 -->
Redraw the exam figure in this image as a clean, print-quality SVG. Open it with the Read tool first:
{{ crop }}   ({{ w }}×{{ h }} px)

Context: question {{ question }} — figure kind: {{ kind }}.
{%- if caption %} Its caption "{{ caption }}" is printed separately below the figure: do NOT draw the caption.{% endif %}
{%- if description %}
Transcriber's description: {{ description }}
{%- endif %}
{%- if context %}
Question text, only to help you understand the labels (do not draw it): {{ context }}
{%- endif %}

Requirements
- Output ONLY the SVG markup, starting with `<svg` and ending with `</svg>` — no prose, no code fences.
- Root element: `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {{ w }} {{ h }}">` — the same coordinate
  system as the image, so you can copy positions 1:1.
- Monochrome: black (#000) on white. Grays (#444–#ddd) only where the original has gray fills/shading. No colours.
- Line widths: main lines stroke-width="{{ s_main }}", thin/auxiliary lines (grid, hatching, guides)
  stroke-width="{{ s_thin }}". Keep dashed vs solid exactly (stroke-dasharray). Arrowheads exactly where the
  original has them (define one `<marker>` in `<defs>`). Keep hatching for ground/walls, ⊗/⊙ field symbols,
  filled vs hollow dots, shaded bars.
- Text: EVERY label, letter, number, tick value, axis name, unit and symbol of the original must appear as
  `<text>` at the same position and about the same size (font-size ≈ {{ fs }} unless the original is clearly
  bigger/smaller). Korean and upright labels: font-family="Noto Sans KR". Italic variables (v, m, t, F, B, I, x …):
  font-family="KaTeX_Math" font-style="italic". Subscripts: `<tspan baseline-shift="sub" font-size="70%">`.
  Use text-anchor="middle"/"end" to align like the original.
- Preserve the geometry: relative positions, lengths, angles, spacing, curve shapes, graph values and scales.
  Straighten wobbly scan lines and remove noise, but never add, remove or "improve" content.
- Ignore handwriting, pencil marks, stains, and any question text or neighbouring fragments that happen to be
  inside the crop but are not part of the figure.
- Self-contained: no `<image>`, no external links, no scripts, no `<foreignObject>`, no CSS @import.
