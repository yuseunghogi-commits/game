"""Checks families.json and lines.json. Exit code 1 on any problem."""
import json
import re
import sys
from collections import Counter
from pathlib import Path

DATA = Path(__file__).resolve().parent.parent / "app" / "data"
MAX_LEN, MAX_ENDING, MAX_GROUP = 14, 60, 8
ART_KEYS = {"shape", "motif", "blade", "trim", "grip", "gem"}
LINE_KEYS = {"keep", "keep_streak", "sell_low", "sell_high", "new_hidden", "fever", "battle_win", "battle_loss",
             "upset", "fusion_success", "fusion_fail", "attendance", "no_gold", "swap",
             *(f"success_{i}" for i in range(5)), *(f"destroy_{i}" for i in range(5))}


def check_art(owner, art, bad):
    missing = ART_KEYS - set(art)
    if missing:
        bad.append(f"{owner}: art fields missing {sorted(missing)}")
    for k in ("blade", "trim", "grip", "gem"):
        if not re.fullmatch(r"#[0-9a-f]{6}", art.get(k, "")):
            bad.append(f"{owner}: art.{k} is not a colour")


def check_names(names, bad):
    seen = {}
    for owner, name in names:
        if not name.strip() or name != name.strip() or "  " in name:
            bad.append(f"{owner}: empty or badly spaced name {name!r}")
        if len(name) > MAX_LEN:
            bad.append(f"{owner}: {len(name)} characters: {name}")
        key = name.replace(" ", "")
        if key in seen:
            bad.append(f"{owner}: duplicate of {seen[key]}: {name}")
        seen[key] = owner


def validate(content, lines):
    bad = []
    fams, weapons = content["families"], content["weapons"]
    hidden = sum(f["hidden"] for f in fams)
    if (len(fams) - hidden, hidden, len(weapons)) != (45, 15, 12):
        bad.append(f"counts: {len(fams) - hidden} normal, {hidden} hidden, {len(weapons)} weapons")
    ids = Counter([f["id"] for f in fams] + [w["id"] for w in weapons])
    bad += [f"duplicate id {i}" for i, n in ids.items() if n > 1]
    for g, n in Counter(f["group"] for f in fams).items():
        if n > MAX_GROUP:
            bad.append(f"group {g} has {n} types")

    names = []
    for f in fams:
        if len(f["names"]) != 20:
            bad.append(f"{f['id']}: {len(f['names'])} names")
        if len(f["story"]) != 5 or not all(s.strip() for s in f["story"]):
            bad.append(f"{f['id']}: needs 5 stories")
        if not (f.get("title") and f.get("theme") and f.get("weight", 0) > 0):
            bad.append(f"{f['id']}: title, theme or weight missing")
        check_art(f["id"], f["art"], bad)
        ladder = [f["base_name"], *f["names"]]
        names += [(f"{f['id']}+{i}", n) for i, n in enumerate(ladder)]
        for i, (a, b) in enumerate(zip(ladder, ladder[1:])):
            shared = set(a.split()) & set(b.split())
            if len(shared) > 1:
                bad.append(f"{f['id']}+{i}: shares {shared} with the next name")
    for w in weapons:
        names.append((w["id"], w["name"]))
        if not w["story"].strip():
            bad.append(f"{w['id']}: story missing")
        check_art(w["id"], w["art"], bad)
    if sorted(w["month"] for w in weapons) != list(range(1, 13)):
        bad.append("weapons must cover months 1 to 12")
    check_names(names, bad)
    for end, n in Counter(n.replace(" ", "")[-2:] for _, n in names).items():
        if n > MAX_ENDING:
            bad.append(f"ending {end!r} used by {n} names")

    for k in LINE_KEYS:
        if len(lines["lines"].get(k, [])) < 6:
            bad.append(f"lines.{k} needs at least 6 lines")
    all_lines = [x for v in lines["lines"].values() for x in v]
    if len(all_lines) < 150:
        bad.append(f"only {len(all_lines)} host lines")
    if len(set(all_lines)) != len(all_lines):
        bad.append(f"duplicate host lines: {[x for x, n in Counter(all_lines).items() if n > 1]}")
    if not all(lines["host"].get(k) for k in ("name", "personality", "speech")):
        bad.append("host description incomplete")
    return bad, len(names), len(all_lines)


def main():
    content = json.loads((DATA / "families.json").read_text(encoding="utf-8"))
    lines = json.loads((DATA / "lines.json").read_text(encoding="utf-8"))
    bad, names, n_lines = validate(content, lines)
    for b in bad:
        print("FAIL", b)
    if not bad:
        print(f"OK {len(content['families'])} types, {names} names, {n_lines} lines")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
