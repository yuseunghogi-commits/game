# Architecture & decisions

Local-only FastAPI app. Every AI step is a `claude -p` subprocess using the Claude Code login
(Max subscription). No API key is ever used: the app aborts at startup when `ANTHROPIC_API_KEY` is set and
strips `ANTHROPIC_API_KEY`/`ANTHROPIC_AUTH_TOKEN` from the child environment as a second safeguard.

```
browser ── HTTP/SSE ──> app/main.py (FastAPI, 127.0.0.1 only)
                          │
                          ├─ app/jobs.py      JobManager: job.json persistence, 2 worker threads
                          │                    (full pipeline queue, render-only queue), event log for SSE
                          └─ app/pipeline/run.py  orchestrator (sync code, runs in the worker thread)
                               ingest ─> extract ─> merge ─> figures ─> answers ─> render ─> qa ─> report
```

## Job directory

```
jobs/<id>/
  job.json               status, header, uploaded file names
  input/01_<name>.pdf    uploads (upload order = page order)
  pages/p001.png         normalised page (≈200 dpi); p001_view.png + p001_t1..t4.png are what Claude reads
  pages/pages.json       PageInfo: source file/page, deskew angle, perspective flag, gutter, text box, tiles
  json/page_001.json     ExtractedPage (validated)          ← cache: extraction is skipped if valid
  json/document.json     merged ExamDocument incl. figure ids/assets ← render-only re-runs start here
  json/ai_answers.json   AI answers cache
  crops/f001.png         figure crop (page px), f001_view.png (sent to Claude), f001.json (bbox/width/aspect),
                         f001_clean.png (raster fallback)
  svg/f001.svg           sanitised SVG, f001_render.png (verification render), f001.json (FigureReport) ← cache
  out.pdf, out.html      result + the final DOM (debugging)
  report.json            Report (renumber map, ⟦?⟧ chars, figures, missing points, answers, warnings, stats)
  qa/compare_pNN.png     original page | generated page
  claude_log.jsonl       one line per claude call (label, prompt hash, duration, ok, error, turns)
```

Because every step writes its result before the next starts, **resume = run again**: finished pages and
figures are reused. "다시 렌더링" (render-only) never calls Claude.

## Claude calls (`app/pipeline/claude_runner.py`)

* Command: `claude -p --output-format json --allowedTools Read --tools Read --add-dir <job> [--model …]
  [--strict-mcp-config --no-session-persistence]`, prompt on **stdin** (no Windows command-line limit/quoting
  issues), cwd = job dir. Optional flags are kept only if `claude --help` lists them, so older/newer CLI versions
  keep working.
* Global `BoundedSemaphore(concurrency)` (default 2) shared by all jobs and threads.
* Errors: timeout (process tree killed: `taskkill /T` on Windows, process group on POSIX) and generic failures
  → retry with 5 s / 15 s backoff. Auth errors → stop with a Korean "claude 에 로그인하세요" message.
  Rate limits (`is_error` + 429/529/"usage limit"/"resets 3pm"/`|epoch`) → a **global pause**: every queued call
  waits until the reset time (parsed when present, otherwise 1/2/5/10/15 min), UI shows a banner with the time.
  Capped by `rate_limit_max_wait_minutes`.
* `run_json`: parse + Pydantic-validate the reply; on failure re-ask with the validation errors, the original
  task and the previous answer (max `max_repairs` = 2).
* LaTeX in JSON: models sometimes write `\frac` inside JSON strings, which JSON silently decodes as form-feed +
  "rac". `extract_json` doubles invalid escapes before parsing and restores `\f \b \t \r` (and newlines inside
  `$…$`) afterwards.

## Extraction

* Vision resolution is the main fidelity risk: a whole B4 page downscaled to the model's ~1.15 MP limit makes
  10 pt Hangul only ~12 px tall. So each page is sent as an **overview** (for structure + bounding boxes) plus
  **zoomed tiles**: two-column pages → each column top/bottom half (≈7 px/mm), single-column pages → three
  full-width bands; tiles overlap a little and come in reading order. All images are pre-scaled to
  ≤1568 px / ≤1.15 MP so the API does not rescale them again.
* **Schema refinement** (spec §4.2 says "refine as needed"):
  * Question `stem` is an **ordered list** of text / figure / table / passage items instead of separate
    `passages`/`figures`/`tables` lists — real exams interleave them ("그림은 … [figure] 이에 대한 설명으로 …?").
  * `choices[].figure` + `choices[].text` instead of a `RichText | FigureRef` union.
  * Shared passages ("[7~8] 다음 글을 읽고…") are `Instruction` blocks with `range_first/last`; merge renumbers
    the range and keeps the instruction in front of its first question.
  * `answer_key` + `is_answer_key_page` for printed answer pages; `marked_answer_source` printed/handwritten.
  * `inferred` subject/grade/title; free-text `notes`.
* **RichText** is a string with a tiny markup (`**bold**`, `__underline__`, `$LaTeX$`, `[[box]]`, `[[blank:n]]`,
  `⟦?x⟧`) — far more reliable for the model than nested span objects; parsed by `app/richtext.py`.
* **bbox** is normalised 0–1000 on the overview image (models are much better at relative coordinates than at
  pixels of an image they see rescaled); the pipeline converts to page pixels (`bbox_px`), then **refines** it
  with connected components so labels the model's box cut through are included, and pads by 4 %.
* LLM-facing models use `extra="forbid"`: a misspelt key goes to the repair loop instead of silently losing
  content. Harmless shapes (plain strings in content lists, missing `type`) are normalised.

## Figures

crop → `redraw_svg` (viewBox = crop px so coordinates copy 1:1; stroke widths/font size given in those units)
→ sanitise (no scripts/foreignObject/external refs; fonts normalised to the bundled families) → render in
Chromium → `verify_svg` (original vs render, JSON verdict) → `revise_svg` with the issues (≤ `max_revisions` = 2)
→ still failing: cleaned PNG fallback (grayscale, background whitening, unsharp mask, ×2 Lanczos). Kinds
`illustration`/`photo` go straight to the fallback. Each outcome is a `FigureReport` in the report.

Rendering SVGs needs Playwright, whose sync API is single-threaded, so figure workers (2 threads) send render
jobs to one `RasterService` thread that owns the browser.

Output size: `width_frac` = crop width ÷ source column width (two-column sources) or 1.6 × crop width ÷ text
width (single-column sources, whose text is ~1.6× wider than our column); the renderer converts it to mm and
caps the height at 55 % of a column. SVGs are inlined (ids prefixed per figure to avoid marker/gradient clashes)
so they use the page's @font-face fonts.

## Merge

Join split questions (`is_continuation`, or `continues_from_previous` + same/empty number) — never across files.
Renumber: all 선택형 in source order (1..N), then all 서답형 (서답형1..M, sub-parts "k-(n)"). Totals per kind;
questions without points are listed and their `[..점]` omitted. Number gaps/duplicates per file → warnings.

## Layout engine (no CSS multi-column)

1. One HTML document (Jinja) contains every block in a hidden measuring column of the exact column width,
   with the same fonts/CSS. KaTeX renders client-side (bundled; no Node needed on the laptop), then the script
   waits until every unicode-range font slice has loaded.
2. Choice rows: natural widths are measured → `decide_choice_layout` (Python, unit-tested) picks
   row (equal cells) / row-flex / 3+2 / 2+2+1 / one per line → applied, then labels are fixed (written-question
   hanging indent from the measured label width; points that wrapped go to their own right-aligned line).
3. Block + part boxes are measured and packed by `pack_section` (Python, unit-tested): greedy left→right
   columns, a block moves to the next column if it does not fit, splits only if taller than a whole column and
   only at part boundaries (`data-keep` parts — choices, answer templates — never start a fragment),
   instructions keep-with-next, final "확인사항" note pinned to the bottom of the last column.
4. The plan goes back to the page; blocks/fragments are moved into absolutely positioned column boxes, page
   numbers `[n/N]` filled, overflow checked, then `page.pdf()` with the exact paper size.
5. The answer key ("정답표") is packed as a separate section with its own footer `[정답표]`, so it is not
   counted in N.

## Fonts / offline

`app/templates/fonts/` holds the woff2 unicode-range slices of Noto Serif KR 400/700 and Noto Sans KR
500/700/900 from @fontsource (OFL), ~17 MB; Chromium only loads the slices a document uses. `⊠` is missing from
Noto and falls back to the bundled KaTeX_AMS font. KaTeX 0.16.22 (MIT) is in `app/templates/katex/`. Everything
the render page loads is served from a fake origin through Playwright request interception — no network, no
file:// CORS problems.

## Decisions taken without asking

* The three sample PDFs were not provided, so style values come from §5 of the work order (marked unverified
  in `docs/style-notes.md`, with a checklist + `app.tools.measure_samples` for when they arrive). The golden
  test (`tests/test_golden.py`) is written and skips until `samples/*.pdf` and a transcript exist.
* `samples/*.pdf` are git-ignored: they are real school exams under copyright.
* A4 = the B4 layout scaled by 210/257 (like a reduced print), so pagination is identical.
* Points: placed inline at the end of the last text paragraph of the stem (sub-parts: right-aligned).
* Answer pages: mc answers in tables of 10 rows; written answers as a list; AI answers marked `*`.
* Python `playwright==1.63.0` is pinned so `run.bat` installs the matching Chromium (`config.toml` can switch to
  `browser_channel = "msedge"`).
* Windows: `run.bat` messages are ASCII (cmd code pages); all Korean messages come from Python.
