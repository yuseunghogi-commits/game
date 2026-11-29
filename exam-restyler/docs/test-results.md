# Test & acceptance results (2026-11-29, Linux dev container, claude CLI 2.1.332)

## Automated suite — `pytest` (no Claude calls)

`66 passed, 2 skipped` in ~40 s. Skipped = the two opt-in golden tests (`RUN_GOLDEN=1`).

| File | Covers |
|---|---|
| `test_schemas.py` | fixture pages validate, lenient shapes, unknown keys rejected (→ repair loop), bbox checks, header helpers, points formatting |
| `test_richtext.py` | bold/underline/math, literal `___`, paragraphs, boxes/blanks, no break inside "( ㉡ )", ⟦?⟧ report, HTML escaping |
| `test_merge.py` | renumbering (선택형 then 서답형, sub-parts), totals, cross-page join, no join across files, missing points, instruction range, answer-key mapping, number-gap warning |
| `test_layout_pack.py` | choice-layout decision (row / row-flex / 3+2 / 2+2+1 / column, 1 em gap), packer (greedy, move vs split, keep-with-prev parts, keep-with-next instructions, fewer fragments, final note placement, page count) |
| `test_claude_runner.py` | API-key abort + env stripping, JSON/LaTeX parsing, reset-time parsing, repair loop, retry/backoff + log, rate-limit pause, CLI flag filtering |
| `test_render.py` | footer `[n/N]` excludes the answer page, B4/A4 page sizes, cover-box counts/totals, verbatim text in PDF, no overflow |
| `test_api.py` | health/settings, job creation + settings.json, upload validation, no-claude 503, file endpoint traversal |
| `test_pipeline_mock.py` | whole pipeline with a fake `claude`: 12 figures (one forced mismatch → 2 revisions → PNG fallback), repair loop, answer key, ⟦?⟧, inferred subject, QA images, log lines = calls; render-only re-run makes 0 calls and applies header/A4; resume uses cache; AI-solve marks `*`; rate-limit wait |

## Real `claude -p` runs

The three school samples were **not provided**, so the round trip used the hand-written physics fixture
rendered by this app (`app.tools.render_fixture`) as the source document — ground truth is known exactly.

### Fixture page 1 only (5 questions, 4 figures)
* 1 extraction call (30 s, 6 turns: overview + 4 tiles + answer), 13 figure calls.
* 4/4 figures redrawn as SVG and verified (3 needed one revision round). 103 s for figures.

### Full fixture PDF — performance run (4 pages in: 3 exam pages + answer-key page; 10 questions, 12 figures)

| | |
|---|---|
| Claude calls | **30** (0 failures): 4 extraction + 26 figure (redraw / verify / revise) |
| Total time | **213 s (3.6 min)** with concurrency 2 — ingest 4 s, extract 46 s, figures 160 s, render 1.3 s, QA 1.1 s |
| Figures | 12/12 SVG verified (1 revision) |
| Counts / points | 8 선택형 + 2 서답형, 33.6 + 13 points — identical to the source |
| Answer key page | detected, mapped to all 10 questions |
| Output pages | 3 exam pages + 정답표 (source: 3 exam pages + answer page) |
| Text fidelity | **76/78 text items identical** (stems, <보기>, choices, table cells, sub-parts). The 2 differences: one is the fixture's own ⟦?2⟧ test marker (model read "2" correctly); one real error, "검류계 Ⓖ에" → "Ⓖ 에" (space taken from a justified line) → extraction prompt now states that particles attach to the preceding symbol. |

Extrapolation for a 6-page exam with ~20 figures: extraction ≈ 1.5 min + figures ≈ 5–7 min (more if many
revisions) → **≈ 7–9 min**, inside the 15-min target. Every call's duration is in `jobs/<id>/claude_log.jsonl`.

## Visual QA

Reviewed `qa/compare_pXX.png` (source | output) for the fixture runs and the rendered fixtures (physics B4/A4,
social-studies/economics fixture with (가)/(나) passages, titled 자료 box, rowspan/colspan table, dialogue,
answer template). Fixed during review: points spacing, parenthesised blanks breaking across lines, SVG label
fonts overridden by CSS, answer-page points, wasted page for the final note, instruction range fallback,
3-fragment split of oversized blocks, final note in the right column (§5), final note alone on an extra page (found in a real run through the web UI: 1-page source → now 1 page, question gaps squeezed to 85 %).

## Still open (needs the school samples)

* Style calibration against the 18 sample pages (`docs/style-notes.md` checklist, `app.tools.measure_samples`).
* `tests/test_golden.py::test_round_trip` on `samples/*.pdf` and the hand-checked physics p1–2 transcript.
