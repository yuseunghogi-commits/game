"""Fixtures for the PC tests of fc/lcg1.lua (work order 6.2)."""
import math
import pathlib
import sys

import pytest

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2]))

try:
    import lupa  # noqa: F401,E402
except ImportError:      # no Lua 5.3 interpreter: the script tests cannot run (pip install lupa)
    HAVE_LUA = False
    collect_ignore_glob = ["test_fc_*.py"]
    ELEVON, LIQUID_ROLL, LIQUID_FULL, FC = 0, 1, 2, None
else:
    HAVE_LUA = True
    from harness import ELEVON, FC, LIQUID_FULL, LIQUID_ROLL  # noqa: E402


def pytest_report_header(config):
    if not HAVE_LUA:
        return "fc/tests: the 'lupa' package is not installed - the flight-controller script tests are NOT collected"
    return None

SETTLE_S = 16.0          # four time constants of the 4 s trim filter


def flying(**kw) -> FC:
    """Armed, flying level in FBWA at the reference speed, 80 m above home, filters settled."""
    fc = FC(**kw)
    fc.fly()
    fc.run(SETTLE_S)
    fc.clear_messages()
    return fc


def enter(fc: FC, state: int) -> FC:
    fc.switch(1)
    fc.step(2)
    assert fc.S.mode == LIQUID_ROLL, fc.messages()
    if state == LIQUID_FULL:
        fc.switch(2)
        fc.run(1.3)
        assert fc.S.mode == LIQUID_FULL, fc.messages()
    return fc


def rad(deg: float) -> float:
    return math.radians(deg)


def said(fc: FC, text: str) -> bool:
    return any(text in m for m in fc.messages())


@pytest.fixture
def fc() -> FC:
    return flying()


@pytest.fixture
def roll(fc) -> FC:
    return enter(fc, LIQUID_ROLL)


@pytest.fixture
def full(fc) -> FC:
    return enter(fc, LIQUID_FULL)


@pytest.fixture(params=[LIQUID_ROLL, LIQUID_FULL], ids=["LIQUID_ROLL", "LIQUID_FULL"])
def liquid(request, fc) -> FC:
    return enter(fc, request.param)
