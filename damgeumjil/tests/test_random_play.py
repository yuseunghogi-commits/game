"""5 players, 20,000 random actions, then the ledger and state invariants."""
import json
import random

from app import services as S
from app.errors import GameError


def test_random_play(game):
    ids = [game.join(n) for n in ("가람", "나래", "다솜", "라온", "마루")]
    rng = random.Random(2026)
    game.rng.seed(99)
    game.conn.execute("PRAGMA synchronous=OFF")      # speed only, the test database is disposable
    actions = [S.enhance] * 12 + [S.sell, S.advanced, S.advanced, S.swap, S.fusion, S.battle, S.attend, S.gift]
    done = refused = 0
    for step in range(20_000):
        pid, action = rng.choice(ids), rng.choice(actions)
        kw = {}
        if action is S.battle:
            kw = rng.choice([{"mode": "auto"}, {"mode": "choose", "opponent_id": rng.choice(ids + [77])}])
        if rng.random() < 0.002:                     # rare states: make fusion reachable
            game.setup(pid, level=20, stored=rng.randint(9, 21))
        try:
            game.act(pid, action, **kw)
            done += 1
        except GameError:
            refused += 1
        game.clock.now += rng.randint(1, 40)
        if step % 4000 == 0:
            game.check_invariants()
    game.check_invariants()
    kinds = {json.loads(r[0])["result"]["type"] for r in game.sql("SELECT response_json FROM requests")}
    assert kinds == {"enhance", "sell", "advanced", "swap", "fusion", "battle", "attend", "gift"}
    assert done > 10_000 and refused > 100
