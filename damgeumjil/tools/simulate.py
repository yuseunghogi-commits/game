"""Balance check: how many days until the first +15, +20 and +21?

One player, 100 clicks a day, claims both daily rewards, uses advanced enhance whenever it is
allowed and affordable, then normal enhance. After the first +20 it stays safe in storage while
materials are raised and fused.  python tools/simulate.py [players] [seed]
"""
import random
import statistics
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from app import constants as C  # noqa: E402
from app import rules as R      # noqa: E402

CLICKS, MAX_DAYS, MATERIAL_GOAL = 100, 60, 16
REFERENCE = {15: 1, 20: 3, 21: 6}


def play(rng):
    gold, shards, level, have20 = C.START_GOLD, 0, 0, False
    first, fever_left = {}, 0
    for day in range(1, MAX_DAYS + 1):
        gold += C.ATTENDANCE_GOLD
        shards += C.DAILY_GIFT_SHARDS
        broken = 0
        for _ in range(CLICKS):
            fever_left -= 1                       # one click is about 5 seconds: 600 s = 120 clicks
            if have20 and level >= MATERIAL_GOAL or have20 and level >= 15 and gold < 2 * C.SYNTH_GOLD:
                if gold >= C.SYNTH_GOLD and shards >= C.SYNTH_SHARDS:
                    gold, shards = gold - C.SYNTH_GOLD, shards - C.SYNTH_SHARDS
                    if R.roll_fusion(level, rng):
                        first[21] = day
                        return first
                    level = 0
                    continue
            if level < C.ADVANCED_MAX_LEVEL and shards >= C.ADVANCED_COST[level]:
                shards -= C.ADVANCED_COST[level]
                level = R.roll_advanced(level, rng)
            elif level < 20 and gold >= C.ENHANCE_COST[level]:
                gold -= C.ENHANCE_COST[level]
                out = R.roll_enhance(level, fever_left > 0, rng)
                if out == R.SUCCESS:
                    level += 1
                elif out == R.DESTROY:
                    got = R.break_shards(level, broken, rng)
                    broken, shards = broken + got, shards + got
                    if R.roll_fever(level, fever_left > 0, rng):
                        fever_left = 120
                    level = 0
            else:
                break                             # out of gold: wait for tomorrow
            for goal in (15, 20):
                if level >= goal:
                    first.setdefault(goal, day)
            if level == 20 and not have20:
                have20, level = True, 0
    return first


def main(players=4000, seed=1):
    rng = random.Random(seed)
    runs = [play(rng) for _ in range(players)]
    print(f"players={players} seed={seed} clicks/day={CLICKS}")
    print(f"expected gold  +10 {R.expected_gold(10):,.0f}  +15 {R.expected_gold(15):,.0f}  +20 {R.expected_gold(20):,.0f}")
    print(f"expected attempts to +20: {R.expected_attempts(20):,.0f}")
    ok = True
    for goal, want in REFERENCE.items():
        days = sorted(r.get(goal, MAX_DAYS + 1) for r in runs)
        med = statistics.median(days)
        p10, p90 = days[len(days) // 10], days[len(days) * 9 // 10]
        good = abs(med - want) <= 2
        ok &= good
        print(f"first +{goal}: median day {med:g} (10% {p10}, 90% {p90})  reference {want}  {'ok' if good else 'OFF'}")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main(*(int(a) for a in sys.argv[1:])))
