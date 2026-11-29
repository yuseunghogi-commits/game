"""Run the full pipeline from the command line (no web server) — used for golden/perf runs.

    python -m app.tools.run_job samples/physics.pdf --subject 물리학 [--pages 1-2] [--ai-solve]
    python -m app.tools.run_job --rerender jobs/<id>
"""
from __future__ import annotations

import argparse
import json
import sys
import time
from pathlib import Path

from ..config import load_config
from ..jobs import Job, JobManager
from ..main import build_runner
from ..pipeline.claude_runner import api_key_problem
from ..schemas import ExamHeader


def _subset_pdf(src: Path, pages: str, dst: Path) -> Path:
    import pymupdf
    a, _, b = pages.partition("-")
    first, last = int(a), int(b or a)
    with pymupdf.open(src) as doc, pymupdf.open() as out:
        out.insert_pdf(doc, from_page=first - 1, to_page=last - 1)
        out.save(dst)
    return dst


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("files", nargs="*")
    ap.add_argument("--subject", default="")
    ap.add_argument("--grade", default="1")
    ap.add_argument("--exam-name", default="2학기 2차 고사")
    ap.add_argument("--paper", default="B4")
    ap.add_argument("--pages", default="", help="only these pages of a single PDF, e.g. 1-2")
    ap.add_argument("--ai-solve", action="store_true")
    ap.add_argument("--rerender", default="", help="job dir: re-render only")
    ap.add_argument("--resume", default="", help="job dir: continue a job (uses caches)")
    args = ap.parse_args()

    if (p := api_key_problem()):
        print(p, file=sys.stderr)
        return 1
    cfg = load_config()
    runner, status = build_runner(cfg)
    if runner is None and not args.rerender:
        print("claude unavailable:", status["error"], file=sys.stderr)
        return 1
    mgr = JobManager(cfg, runner, start_workers=False)

    def printer(job: Job):
        orig = job.emit

        def emit(ev: dict) -> None:
            orig(ev)
            t = ev.get("type")
            if t == "progress":
                print(f"  [{ev['step_label']}] {ev['current']}/{ev['total']} {ev.get('message', '')}", flush=True)
            elif t == "step":
                print(f"== {ev['step_label']}", flush=True)
            elif t in ("log", "wait", "error"):
                print(f"  ({t}) {ev.get('message')}", flush=True)
            elif t == "claude" and ev.get("state") == "start":
                print(f"  -> claude: {ev['label']}", flush=True)
        job.emit = emit  # type: ignore[method-assign]

    if args.rerender or args.resume:
        job = Job.load(Path(args.rerender or args.resume))
        if job is None:
            print("no job.json", file=sys.stderr)
            return 1
        mode = "render" if args.rerender else "full"
    else:
        files = [Path(f) for f in args.files]
        if args.pages and len(files) == 1 and files[0].suffix.lower() == ".pdf":
            tmp = cfg.jobs_dir / f"_subset_{files[0].stem}_{args.pages}.pdf"
            files = [_subset_pdf(files[0], args.pages, tmp)]
        header = ExamHeader(subject=args.subject, grade=args.grade, exam_name=args.exam_name, paper=args.paper,
                            exam_date="2025-12-10", ai_solve=args.ai_solve)
        job = mgr.create(header, [(f.name, f.read_bytes()) for f in files])
        mode = "full"
    printer(job)
    t0 = time.time()
    mgr.execute(job, mode)
    dt = time.time() - t0
    print(f"\nstatus: {job.status}  ({dt:.0f}s)  dir: {job.dir}")
    if job.error:
        print("error:", job.error)
    rp = job.dir / "report.json"
    if rp.exists():
        r = json.loads(rp.read_text(encoding="utf-8"))
        st = r["stats"]
        print(f"claude calls: {st['claude_calls']} (failures {st['claude_failures']}), claude time {st['claude_seconds']}s,"
              f" total {st['total_seconds']}s, steps {st['steps']}, pages {st['pages_in']} -> {st['pages_out']}")
        print("counts:", r["counts"])
        figs = r.get("figures", [])
        print("figures:", {s: sum(1 for f in figs if f['status'] == s) for s in {f['status'] for f in figs}})
        for f in figs:
            if f["status"] != "svg_verified":
                print("   ", f["id"], f["status"], f.get("reason") or "", f.get("issues") or "")
        for u in r.get("uncertain", []):
            print("  uncertain:", u)
        for w in r.get("warnings", []):
            print("  warn:", w)
    return 0 if job.status == "done" else 2


if __name__ == "__main__":
    sys.exit(main())
