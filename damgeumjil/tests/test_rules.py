import math
import random
from datetime import datetime

import pytest

from app import constants as C
from app import rules as R

from .conftest import KST

LIVE = """100/0/0 100/0/0 100/0/0 98/0/2 95/0/5 90/0/10 90/0/10 80/10/10 70/20/10 60/30/10
50/40/10 44/46/10 40/50/10 36/54/10 30/60/10 24/66/10 20/70/10 16/74/10 12/78/10 8/81/11""".split()
FEVER = """100/0/0 100/0/0 100/0/0 98/0/2 95/0/5 90/0/10 90/0/10 90/0/10 90/0/10 90/0/10
75/15/10 66/24/10 60/30/10 54/36/10 45/45/10 36/54/10 30/60/10 24/66/10 18/72/10 12/77/11""".split()
BASE = """100/0/0 90/10/0 80/20/0 70/28/2 60/35/5 50/40/10 45/45/10 40/50/10 35/55/10 30/60/10
25/65/10 22/68/10 20/70/10 18/72/10 15/75/10 12/78/10 10/80/10 8/82/10 6/84/10 4/85/11""".split()


def triple(s):
    return tuple(int(x) for x in s.split("/"))


@pytest.mark.parametrize("n", range(20))
def test_odds_tables(n):
    assert C.BASE_ODDS[n] == triple(BASE[n])
    assert R.effective_odds(n) == triple(LIVE[n])
    assert R.effective_odds(n, True) == triple(FEVER[n])
    assert sum(R.effective_odds(n)) == sum(R.effective_odds(n, True)) == 100


def test_constant_tables_are_complete():
    assert len(C.BASE_ODDS) == len(C.ENHANCE_COST) == 20
    assert set(C.SELL_NORMAL) == set(C.BATTLE_REWARD) == set(range(1, 22))
    assert len(C.ADVANCED_COST) == 15
    assert set(C.SYNTH_RATE) == set(range(10, 22))


def test_expected_gold_and_attempts():
    assert round(R.expected_gold(10)) == 31_674
    assert round(R.expected_gold(15)) == 937_977
    assert round(R.expected_gold(20)) == 41_461_986
    assert R.expected_attempts(20) == pytest.approx(1329, abs=1)


def test_win_rates():
    for d, want in ((0, .5), (1, .25), (2, .125), (-1, .75), (-4, .96875)):
        assert R.win_rate(10, 10 + d) == want
    assert R.win_rate(21, 20) == R.win_rate(21, 1) == 1
    assert R.win_rate(20, 21) == R.win_rate(1, 21) == 0
    assert R.win_rate(21, 21) == .5
    rng = random.Random(0)
    assert all(R.roll_battle(21, 20, rng) and not R.roll_battle(20, 21, rng) for _ in range(2000))


@pytest.mark.parametrize("n", [5, 9, 14, 19])
def test_roll_distribution(n):
    rng, trials = random.Random(100 + n), 200_000
    counts = {"success": 0, "keep": 0, "destroy": 0}
    for _ in range(trials):
        counts[R.roll_enhance(n, False, rng)] += 1
    for got, pct in zip(counts.values(), R.effective_odds(n)):
        p = pct / 100
        assert abs(got - trials * p) <= 4 * math.sqrt(trials * p * (1 - p))


@pytest.mark.parametrize("level", range(15))
def test_advanced(level):
    table = R.advanced_table(level)
    assert [t for t, _ in table] == list(range(level + 1, 16))
    assert sum(p for _, p in table) == pytest.approx(100)
    for (_, a), (_, b) in zip(table, table[1:]):
        assert b / a == pytest.approx(0.6)
    rng, trials, seen = random.Random(level), 20_000, {}
    for _ in range(trials):
        t = R.roll_advanced(level, rng)
        seen[t] = seen.get(t, 0) + 1
    assert set(seen) <= {t for t, _ in table}
    for t, pct in table:
        p = pct / 100
        assert abs(seen.get(t, 0) - trials * p) <= 4.5 * math.sqrt(trials * p * (1 - p)) + 1e-9


def test_sell_prices():
    rng = random.Random(3)
    assert R.base_sell_price(9, True) == 125_000
    assert R.base_sell_price(20, True) == 400_000_000
    assert R.base_sell_price(10, True) == 187_500
    assert R.base_sell_price(10, False) == 75_000
    for level in range(1, 22):
        for hidden in (False, True):
            low, high = R.sell_range(level, hidden)
            prices = [R.sell_price(level, hidden, rng) for _ in range(300)]
            assert all(isinstance(p, int) and low <= p <= high and p >= 1 for p in prices)
            assert min(prices) < max(prices)


def test_reward_jitter():
    rng = random.Random(4)
    for level, base in C.BATTLE_REWARD.items():
        for _ in range(300):
            r = R.battle_reward(level, rng)
            assert isinstance(r, int) and max(1, round(base * .9)) <= r <= round(base * 1.1)


def test_break_shards_and_fever():
    rng = random.Random(5)
    assert {R.break_shards(12, 0, rng) for _ in range(100)} == {0, 24}
    assert {R.break_shards(12, 90, rng) for _ in range(100)} == {0, 10}
    assert {R.break_shards(12, 100, rng) for _ in range(100)} == {0}
    assert not any(R.roll_fever(9, False, rng) or R.roll_fever(15, True, rng) for _ in range(500))
    assert 0.15 < sum(R.roll_fever(10, False, rng) for _ in range(5000)) / 5000 < 0.25


def test_pick_family_window_and_rate():
    fams = [{"id": "a", "hidden": False, "weight": 3}, {"id": "b", "hidden": False, "weight": 1},
            {"id": "h", "hidden": True, "weight": 1}, {"id": "old", "hidden": False, "weight": 99, "end_at": 100},
            {"id": "new", "hidden": False, "weight": 99, "start_at": 900}]
    rng, got = random.Random(6), {}
    for _ in range(40_000):
        i = R.pick_family(fams, 500, rng)["id"]
        got[i] = got.get(i, 0) + 1
    assert set(got) == {"a", "b", "h"}
    assert got["h"] / 40_000 == pytest.approx(C.HIDDEN_RATE, abs=0.01)
    assert got["a"] / got["b"] == pytest.approx(3, abs=0.2)


def test_kst_day_and_format():
    t = int(datetime(2026, 3, 10, 23, 59, 59, tzinfo=KST).timestamp())
    assert (R.kst_day(t), R.kst_day(t + 1)) == ("2026-03-10", "2026-03-11")
    assert R.next_reset(t) == t + 1 and R.next_reset(t + 1) == t + 1 + 86400
    assert [R.won(x) for x in (9999, 12_345, 12_340_000, 370_000_000, 100_000_000)] == \
        ["9,999", "1만 2,345", "1,234만", "3억 7,000만", "1억"]
