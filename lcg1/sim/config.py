"""Configuration loader: ``config/lcg1.yaml`` is the single source of truth.

Every model (mass, aero, hydraulics, controllers, parameter generator, CAD,
docs) obtains its numbers through :func:`load_config`.  Design variants are
small overlay files in ``config/variants/`` that are deep-merged on top of the
baseline, so a proposal can be evaluated without touching the design of record.
"""
from __future__ import annotations

import copy
import hashlib
import json
import os
import pathlib
from typing import Any

import yaml

ROOT = pathlib.Path(__file__).resolve().parents[1]
DEFAULT_CONFIG = ROOT / "config" / "lcg1.yaml"
VARIANT_DIR = ROOT / "config" / "variants"
RESULTS_DIR = ROOT / "results"
CACHE_DIR = ROOT / ".cache"
RESULTS_ENV = "LCG1_RESULTS_DIR"


def results_dir() -> pathlib.Path:
    """Folder scenario output is written to.

    ``results/`` inside the project unless the environment variable
    ``LCG1_RESULTS_DIR`` names another folder (tests and trial runs use it so
    that the committed results are only written by a deliberate run).  Read
    at call time, so setting the variable after import works.
    """
    env = os.environ.get(RESULTS_ENV)
    return pathlib.Path(env).expanduser() if env else RESULTS_DIR


def deep_merge(base: dict, overlay: dict) -> dict:
    """Return ``base`` updated recursively with ``overlay`` (new dict)."""
    out = copy.deepcopy(base)
    for key, value in overlay.items():
        if isinstance(value, dict) and isinstance(out.get(key), dict):
            out[key] = deep_merge(out[key], value)
        else:
            out[key] = copy.deepcopy(value)
    return out


def load_config(path: str | os.PathLike | None = None, variant: str | None = None,
                overrides: dict | None = None) -> dict:
    """Load the YAML configuration.

    Parameters
    ----------
    path : optional path to a YAML file (default ``config/lcg1.yaml``).
    variant : name of an overlay in ``config/variants/<name>.yaml``.  If not
        given, the environment variable ``LCG1_VARIANT`` is honoured.
    overrides : nested dict merged last (used by trade studies and tests).
    """
    cfg_path = pathlib.Path(path) if path else DEFAULT_CONFIG
    with open(cfg_path, "r", encoding="utf-8") as fh:
        cfg = yaml.safe_load(fh)
    variant = variant if variant is not None else os.environ.get("LCG1_VARIANT")
    if variant and variant != "baseline":
        vpath = VARIANT_DIR / f"{variant}.yaml"
        with open(vpath, "r", encoding="utf-8") as fh:
            overlay = yaml.safe_load(fh) or {}
        overlay.pop("variant_meta", None)
        cfg = deep_merge(cfg, overlay)
        cfg.setdefault("meta", {})["variant"] = variant
    else:
        cfg.setdefault("meta", {})["variant"] = "baseline"
    if overrides:
        cfg = deep_merge(cfg, overrides)
    return cfg


def get(cfg: dict, dotted: str, default: Any = ...) -> Any:
    """Fetch ``cfg['a']['b']['c']`` with ``get(cfg, 'a.b.c')``."""
    node: Any = cfg
    for part in dotted.split("."):
        if isinstance(node, dict) and part in node:
            node = node[part]
        elif default is not ...:
            return default
        else:
            raise KeyError(f"config key not found: {dotted}")
    return node


def nested(dotted: str, value: Any) -> dict:
    """Build ``{'a': {'b': value}}`` from ``'a.b'`` (for overrides)."""
    out: Any = value
    for part in reversed(dotted.split(".")):
        out = {part: out}
    return out


def config_hash(obj: Any) -> str:
    """Stable short hash of a (sub)configuration, used for caching."""
    blob = json.dumps(obj, sort_keys=True, default=str).encode()
    return hashlib.sha1(blob).hexdigest()[:12]
