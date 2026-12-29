"""Tiny content set so that rule and service tests do not depend on the real names."""
import json

CATS = (["keep", "keep_streak", "sell_low", "sell_high", "new_hidden", "fever", "battle_win", "battle_loss",
         "upset", "fusion_success", "fusion_fail", "attendance", "no_gold", "swap"]
        + [f"success_{i}" for i in range(5)] + [f"destroy_{i}" for i in range(5)])


def write(folder):
    def fam(i, hidden):
        return {"id": f"{'h' if hidden else 'n'}{i}", "group": "검", "title": f"유형{i}", "theme": "t",
                "weight": 1, "hidden": hidden, "base_name": f"기본{i}", "names": [f"이름{i}-{n}" for n in range(1, 21)],
                "story": ["가", "나", "다", "라", "마"], "art": {}}
    families = [fam(i, False) for i in range(3)] + [fam(i, True) for i in range(2)]
    weapons = [{"id": f"w{m:02}", "group": "달", "month": m, "title": f"{m}월", "name": f"달무기{m}",
                "story": "이야기", "art": {}} for m in range(1, 13)]
    (folder / "families.json").write_text(json.dumps({"families": families, "weapons": weapons}))
    (folder / "lines.json").write_text(json.dumps(
        {"host": {"name": "T"}, "lines": {c: [f"{c}-{i}" for i in range(8)] for c in CATS}}))
