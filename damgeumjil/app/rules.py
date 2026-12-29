"""Pure game rules. No Flask, no database. Randomness is always passed in."""
from datetime import datetime, timedelta
from zoneinfo import ZoneInfo

from . import constants as C

KST = ZoneInfo("Asia/Seoul")
SUCCESS, KEEP, DESTROY = "success", "keep", "destroy"


# --- time -----------------------------------------------------------------
def kst_day(now):
    return datetime.fromtimestamp(now, KST).strftime("%Y-%m-%d")


def next_reset(now):
    """Unix time of the next 00:00 KST."""
    d = datetime.fromtimestamp(now, KST)
    midnight = d.replace(hour=0, minute=0, second=0, microsecond=0)
    return int((midnight + timedelta(days=1)).timestamp())


# --- enhance --------------------------------------------------------------
def _tidy(x):
    r = round(x, 6)
    return int(r) if r == int(r) else r


def effective_odds(level, fever=False):
    """(success, keep, destroy) percent for the attempt from +level."""
    base_success, _, destroy = C.BASE_ODDS[level]
    mult = C.SUCCESS_MULT * (C.FEVER_MULT if fever else 1)
    success = min(base_success * mult, 100 - destroy)
    return _tidy(success), _tidy(100 - destroy - success), destroy


def roll_enhance(level, fever, rng):
    success, keep, _ = effective_odds(level, fever)
    r = rng.random() * 100
    if r < success:
        return SUCCESS
    if r < success + keep:
        return KEEP
    return DESTROY


def expected_gold(target):
    """Expected gold to first reach +target from +0 at live odds."""
    total = 0.0
    for n in range(target):
        s, _, d = effective_odds(n)
        total = total + (C.ENHANCE_COST[n] + d / 100 * total) / (s / 100)
    return total


def expected_attempts(target):
    total = 0.0
    for n in range(target):
        s, _, d = effective_odds(n)
        total = total + (1 + d / 100 * total) / (s / 100)
    return total


def break_shards(level, already_today, rng):
    """Shards for a destroyed sword, limited by what is left of today's cap."""
    if rng.random() >= C.BREAK_SHARD_CHANCE:
        return 0
    left = max(0, C.BREAK_SHARD_DAILY_CAP - already_today)
    return min(level * C.BREAK_SHARD_PER_LEVEL, left)


def roll_fever(level, fever_active, rng):
    if level < C.FEVER_MIN_BREAK_LEVEL or fever_active:
        return False
    return rng.random() < C.FEVER_CHANCE


# --- sell -----------------------------------------------------------------
def base_sell_price(level, hidden):
    if level < 1:
        return 0
    if hidden:
        if level in C.SELL_HIDDEN:
            return C.SELL_HIDDEN[level]
        return round(C.SELL_NORMAL[level] * C.HIDDEN_SELL_MULT)
    return C.SELL_NORMAL[level]


def _jitter(base, spread, rng):
    return max(1, round(base * rng.uniform(1 - spread, 1 + spread)))


def sell_price(level, hidden, rng):
    return _jitter(base_sell_price(level, hidden), C.SELL_JITTER, rng)


def sell_range(level, hidden):
    base = base_sell_price(level, hidden)
    if base == 0:
        return 0, 0
    return (max(1, round(base * (1 - C.SELL_JITTER))),
            max(1, round(base * (1 + C.SELL_JITTER))))


# --- advanced enhance -----------------------------------------------------
def advanced_table(level):
    """[(target level, percent)] for an advanced enhance from +level."""
    targets = range(level + 1, C.ADVANCED_MAX_LEVEL + 1)
    weights = [C.ADVANCED_WEIGHT_RATIO ** i for i in range(len(targets))]
    total = sum(weights)
    return [(t, w / total * 100) for t, w in zip(targets, weights)]


def pick_weighted(items, weights, rng):
    r = rng.random() * sum(weights)
    for item, w in zip(items, weights):
        r -= w
        if r < 0:
            return item
    return items[-1]


def roll_advanced(level, rng):
    table = advanced_table(level)
    return pick_weighted([t for t, _ in table], [p for _, p in table], rng)


# --- new sword ------------------------------------------------------------
def pick_family(families, now, rng):
    """families: iterable of dicts with hidden, weight, optional start_at/end_at."""
    want_hidden = rng.random() < C.HIDDEN_RATE
    live = [f for f in families
            if (f.get("start_at") is None or now >= f["start_at"])
            and (f.get("end_at") is None or now < f["end_at"])]
    pool = [f for f in live if bool(f["hidden"]) == want_hidden] or live
    return pick_weighted(pool, [f["weight"] for f in pool], rng)


# --- fusion ---------------------------------------------------------------
def fusion_rate(material_level):
    return C.SYNTH_RATE.get(material_level, 0)


def roll_fusion(material_level, rng):
    return rng.random() * 100 < fusion_rate(material_level)


# --- battle ---------------------------------------------------------------
def win_rate(mine, theirs):
    if mine == 21 and theirs == 21:
        return 0.5
    if mine == 21:
        return 1.0
    if theirs == 21:
        return 0.0
    d = theirs - mine
    return 0.5 ** (d + 1) if d >= 0 else 1 - 0.5 ** (1 - d)


def roll_battle(mine, theirs, rng):
    return rng.random() < win_rate(mine, theirs)


def battle_reward(loser_level, rng):
    return _jitter(C.BATTLE_REWARD[loser_level], C.REWARD_JITTER, rng)


def match_weight(my_level, their_level, battles_today):
    return 0.5 ** abs(their_level - my_level) * 0.5 ** battles_today


# --- text helpers shared by server messages --------------------------------
def won(n):
    """Korean unit format: 1,234만 / 3억 7,000만. From 1,000,000 up the last four digits are dropped."""
    if n < 10_000:
        return f"{n:,}"
    eok, rest = divmod(n, 100_000_000)
    man, one = divmod(rest, 10_000)
    parts = []
    if eok:
        parts.append(f"{eok:,}억")
    if man:
        parts.append(f"{man:,}만")
    if one and n < 1_000_000:
        parts.append(f"{one:,}")
    return " ".join(parts)
