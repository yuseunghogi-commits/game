"""Shared fixtures.

* Session-scoped models are read-only; tests that modify a configuration take
  their own copy (``fresh_cfg`` or ``copy.deepcopy``).
* Scenario output never goes to the project's ``results/`` folder: the results
  root is redirected to a temporary folder for the whole test session
  (``LCG1_RESULTS_DIR``, see sim/config.py:results_dir).
* Nothing outside the lcg1/ folder is read; the only files written inside it
  are the aerodynamic cache (``.cache/``, ignored by git) and pytest's own cache.

Run from inside lcg1/:  ``PYTHONPATH=. python -m pytest -q``
"""
from __future__ import annotations

import copy
import os

import matplotlib

matplotlib.use("Agg")

import pytest  # noqa: E402

os.environ.pop("LCG1_VARIANT", None)  # the tests name their variants explicitly

from sim.aero import aero_model  # noqa: E402
from sim.config import RESULTS_ENV, ROOT, load_config  # noqa: E402
from sim.mass_model import MassModel  # noqa: E402

# R60 design of record (pitch end stops at their initial setting), the same airframe with the stops widened after the
# neutral-point measurement, the work-order record and the R80 comparison variant
VARIANTS = ("baseline", "np_measured", "wo_baseline", "r80")
FLYING = ("baseline", "r80")                    # configurations that carry the launch hardware, fins and capacity rule


@pytest.fixture(scope="session", autouse=True)
def _results_root(tmp_path_factory):
    """Send all scenario output of the session to a temporary folder."""
    root = tmp_path_factory.mktemp("results")
    old = os.environ.get(RESULTS_ENV)
    os.environ[RESULTS_ENV] = str(root)
    yield root
    if old is None:
        os.environ.pop(RESULTS_ENV, None)
    else:
        os.environ[RESULTS_ENV] = old


@pytest.fixture()
def results_tmp(tmp_path, monkeypatch):
    """A fresh results folder for one test."""
    monkeypatch.setenv(RESULTS_ENV, str(tmp_path))
    return tmp_path


@pytest.fixture(scope="session")
def project_results_snapshot():
    """Names and modification times of the project's own results folder (to prove the tests leave it alone)."""
    def snap():
        d = ROOT / "results"
        return {str(p.relative_to(d)): p.stat().st_mtime_ns for p in d.rglob("*") if p.is_file()} if d.exists() else {}
    return snap


@pytest.fixture(scope="session")
def cfg():
    return load_config(variant="baseline")


@pytest.fixture(scope="session")
def cfg_wo():
    return load_config(variant="wo_baseline")


@pytest.fixture(scope="session")
def cfg_r80():
    return load_config(variant="r80")


@pytest.fixture(scope="session")
def cfg_np():
    """Design of record with the pitch end stops widened after the neutral-point measurement (Gate-2 item 10)."""
    return load_config(variant="np_measured")


@pytest.fixture()
def fresh_cfg(cfg):
    return copy.deepcopy(cfg)


@pytest.fixture(scope="session")
def aero(cfg):
    return aero_model(cfg)


@pytest.fixture(scope="session")
def mm(cfg):
    return MassModel(cfg)


@pytest.fixture(params=VARIANTS, scope="session")
def any_cfg(request):
    """Every configuration in the repository: the design of record and its variants."""
    return load_config(variant=request.param)


@pytest.fixture(params=FLYING, scope="session")
def flying_cfg(request):
    """The configurations that carry the Gate-1/Gate-2 decisions (bungee hook and belly skid, tip fins, capacity rule)."""
    return load_config(variant=request.param)


@pytest.fixture(scope="session")
def ctl_params(cfg):
    """Derived controller parameters of the baseline (computed once: they need the stroke simulations)."""
    from sim.control import controller_params

    return controller_params(cfg)
