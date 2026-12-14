"""Shared fixtures.  Session-scoped models are read-only; tests that modify a
configuration take their own copy from ``fresh_cfg``."""
from __future__ import annotations

import copy

import pytest

from sim.aero import aero_model
from sim.config import load_config
from sim.mass_model import MassModel

VARIANT = "gate1_recommended"


@pytest.fixture(scope="session")
def cfg():
    return load_config(variant="baseline")


@pytest.fixture(scope="session")
def cfg_rec():
    return load_config(variant=VARIANT)


@pytest.fixture()
def fresh_cfg(cfg):
    return copy.deepcopy(cfg)


@pytest.fixture(scope="session")
def aero(cfg):
    return aero_model(cfg)


@pytest.fixture(scope="session")
def mm(cfg):
    return MassModel(cfg)


@pytest.fixture(params=["baseline", VARIANT], scope="session")
def any_cfg(request):
    """Both the work-order baseline and the Gate-1 proposal."""
    return load_config(variant=request.param)


@pytest.fixture()
def results_tmp(tmp_path, monkeypatch):
    """Redirect scenario output so tests never touch the committed results/."""
    import sim.report as report

    monkeypatch.setattr(report, "RESULTS_DIR", tmp_path)
    return tmp_path
