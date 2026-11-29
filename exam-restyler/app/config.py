"""Configuration: config.toml (+ optional config.local.toml overlay, + env overrides)."""
from __future__ import annotations

import os
import tomllib
from pathlib import Path
from typing import Literal

from pydantic import BaseModel, Field

APP_DIR = Path(__file__).resolve().parent
ROOT_DIR = APP_DIR.parent
TEMPLATES_DIR = APP_DIR / "templates"
STATIC_DIR = APP_DIR / "static"
PROMPTS_DIR = APP_DIR / "prompts"


class ServerCfg(BaseModel):
    port: int = 8765
    open_browser: bool = True


class ClaudeCfg(BaseModel):
    executable: str = "claude"
    concurrency: int = Field(2, ge=1, le=8)
    timeout_seconds: int = 180
    figure_timeout_seconds: int = 300
    retries: int = 2
    max_repairs: int = 2
    model: str = ""
    model_extract: str = ""
    model_figure: str = ""
    model_verify: str = ""
    model_solve: str = ""
    effort: str = ""
    extra_args: list[str] = ["--strict-mcp-config", "--no-session-persistence"]
    rate_limit_max_wait_minutes: int = 300

    def model_for(self, task: str) -> str:
        return getattr(self, f"model_{task}", "") or self.model


class IngestCfg(BaseModel):
    dpi: int = 200
    max_long_edge: int = 3000
    deskew_min_angle: float = 0.3
    vision_max_long_edge: int = 1568
    vision_max_pixels: int = 1_150_000
    use_tiles: bool = True


class FiguresCfg(BaseModel):
    padding: float = 0.04
    max_revisions: int = 2
    verify: bool = True
    min_crop_long_edge: int = 900
    raster_kinds: list[str] = ["illustration", "photo"]


class LayoutCfg(BaseModel):
    paper: Literal["B4", "A4"] = "B4"
    a4_scale: float = 0.817
    column_safety_px: float = 3


class SchoolCfg(BaseModel):
    name: str = "인천포스코고등학교"
    wordmark_small: str = "Incheon"
    wordmark_large: str = "poscoAcademy"
    copyright: str = (
        "이 시험 문제 저작권은 인천포스코고등학교에 있습니다. 저작권법에 의해 보호받는 저작물이므로 "
        "전재와 복제를 금하며, 이를 어길 시 저작권법에 의거 처벌될 수 있습니다."
    )
    final_note: str = "확인사항 : 답안지의 해당란에 필요한 내용을 정확히 기입(표기)했는지 확인하세요."


class RenderCfg(BaseModel):
    chromium_executable: str = ""
    browser_channel: str = ""
    qa_images: bool = True


class AppConfig(BaseModel):
    server: ServerCfg = ServerCfg()
    claude: ClaudeCfg = ClaudeCfg()
    ingest: IngestCfg = IngestCfg()
    figures: FiguresCfg = FiguresCfg()
    layout: LayoutCfg = LayoutCfg()
    school: SchoolCfg = SchoolCfg()
    render: RenderCfg = RenderCfg()
    jobs_dir: Path = ROOT_DIR / "jobs"
    settings_file: Path = ROOT_DIR / "settings.json"


def _deep_merge(base: dict, over: dict) -> dict:
    out = dict(base)
    for k, v in over.items():
        if isinstance(v, dict) and isinstance(out.get(k), dict):
            out[k] = _deep_merge(out[k], v)
        else:
            out[k] = v
    return out


def load_config(root: Path | None = None) -> AppConfig:
    root = root or ROOT_DIR
    data: dict = {}
    for name in ("config.toml", "config.local.toml"):
        p = root / name
        if p.exists():
            with p.open("rb") as f:
                data = _deep_merge(data, tomllib.load(f))
    cfg = AppConfig.model_validate(data)
    # Environment overrides (handy for development/CI)
    if v := os.environ.get("EXAM_RESTYLER_CHROMIUM"):
        cfg.render.chromium_executable = v
    if v := os.environ.get("EXAM_RESTYLER_CLAUDE"):
        cfg.claude.executable = v
    if v := os.environ.get("EXAM_RESTYLER_JOBS_DIR"):
        cfg.jobs_dir = Path(v)
    cfg.jobs_dir.mkdir(parents=True, exist_ok=True)
    return cfg
