"""The version without a server plays by the same rules: same random numbers in, same answers out."""
import json
import random
import subprocess
import sys
from pathlib import Path

from app import services as S
from app.errors import GameError

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import make_solo  # noqa: E402

VIEWS = {"me": lambda c, a: S.full_state(c), "players": lambda c, a: {"ok": True, "players": S.players(c)},
         "player": lambda c, a: {"ok": True, "player": S.profile(c, a["id"])}, "ranking": lambda c, a: {"ok": True, **S.ranking(c)},
         "codex": lambda c, a: {"ok": True, **S.codex(c)}, "odds": lambda c, a: {"ok": True, **S.odds(c)}}


class Tape(random.Random):
    """Remembers what it handed out, so that the other side can be given the same numbers."""
    def __init__(self, seed):
        self.out = []
        super().__init__(seed)

    def random(self):
        self.out.append(super().random())
        return self.out[-1]

    def uniform(self, a, b):
        return a + (b - a) * self.random()

    def take(self):
        out, self.out = self.out, []
        return out


def same(a, b, where=""):
    if isinstance(a, dict) and isinstance(b, dict):
        assert a.keys() == b.keys(), (where, a.keys() ^ b.keys())
        for k in a:
            same(a[k], b[k], f"{where}.{k}")
    elif isinstance(a, list) and isinstance(b, list):
        assert len(a) == len(b), (where, len(a), len(b))
        for i, (x, y) in enumerate(zip(a, b)):
            same(x, y, f"{where}[{i}]")
    elif isinstance(a, float) or isinstance(b, float):
        assert abs(a - b) < 1e-9, (where, a, b)
    else:
        assert a == b and isinstance(a, bool) == isinstance(b, bool), (where, a, b)


def plain(x):
    return json.loads(json.dumps(x))


def test_same_answers_as_the_server(game, tmp_path):
    (tmp_path / "solo/js").mkdir(parents=True)
    for name in ("engine.js", "fmt.js"):
        (tmp_path / "solo/js" / name).write_text(make_solo.sources()[name], encoding="utf-8")
    tape, rng = Tape(7), random.Random(3)
    game.rng = tape
    game.conn.execute("PRAGMA synchronous=OFF")
    players = []
    for name in ("가람", "나래", "다솜"):
        game.join(name)
        players.append({"name": name, "at": game.clock.now, "rolls": tape.take()})
    names = ["enhance"] * 10 + ["sell", "advanced", "advanced", "swap", "fusion", "fusion", "battle", "battle", "attend", "gift", "chat"]
    steps, expected, seen = [], [], set()
    for n in range(4000):
        pid, step = rng.randint(1, 3), {"set": None, "view": None, "args": {}}
        if n % 5 == 4:
            step["view"] = rng.choice(list(VIEWS))
            step["args"] = {"id": rng.randint(1, 4)} if step["view"] == "player" else {}
            call = lambda: VIEWS[step["view"]](game.ctx(pid), step["args"])
        else:
            step["action"] = action = rng.choice(names)
            if action == "battle":
                step["args"] = rng.choice([{"mode": "auto"}, {"mode": "choose", "opponent_id": rng.randint(1, 4)}])
            if action == "chat":
                step["args"] = {"text": rng.choice(["안녕", "  두 줄\r\n이야  ", "", "가" * 301, "\u200b\u0007숨은 글자"])}
            if rng.random() < 0.03:
                step["set"] = {"level": rng.choice([14, 17, 20, 20]), "stored": rng.randint(9, 20), "family": "n1"}
                game.setup(pid, level=step["set"]["level"], stored=step["set"]["stored"])
            call = lambda: game.act(pid, getattr(S, action), **step["args"])
        tape.take()
        try:
            answer = call()
            seen.add((step.get("action") or step["view"], answer.get("result", {}).get("outcome")))
        except GameError as e:
            answer = e.body()["error"]
            seen.add(answer["code"])
        steps.append({**step, "pid": pid, "at": game.clock.now, "rolls": tape.take()})
        expected.append(plain(answer))
        game.clock.now += rng.choice([0, 1, 5, 60, 900])
    data = make_solo.data(tmp_path / "families.json", tmp_path / "lines.json")
    (tmp_path / "steps.json").write_text(json.dumps({"data": data, "players": players, "steps": steps}))
    done = subprocess.run(["node", str(ROOT / "tests/solo_replay.mjs"), str(tmp_path / "solo"), str(tmp_path / "steps.json")],
                          capture_output=True, text=True)
    assert done.returncode == 0, done.stderr[-2000:]
    for i, (a, b) in enumerate(zip(expected, json.loads(done.stdout), strict=True)):
        same(a, b, f"step {i} {steps[i].get('action') or steps[i]['view']}")
    # The comparison means little if the interesting things never happened.
    for must in [("enhance", "destroy"), ("fusion", "success"), ("fusion", "fail"), ("battle", "win"), ("battle", "loss"), ("swap", "issued"),
                 ("swap", "swapped"), ("sell", "sold"), "BATTLE_LIMIT", "NOT_ENOUGH_SHARDS", "ALREADY_CLAIMED", "BAD_MESSAGE", "MAX_LEVEL", "FUSION_NEEDS_20"]:
        assert must in seen, must
