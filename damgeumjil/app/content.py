"""Sword families and host lines, loaded once at startup."""
import json
from pathlib import Path

DATA = Path(__file__).with_name("data")
STAGE_STARTS = (0, 5, 10, 15, 19)


def stage_of(level):
    """0..4 for +0-4, +5-9, +10-14, +15-18, +19 and up."""
    return sum(level >= s for s in STAGE_STARTS) - 1


class Content:
    def __init__(self, families_path=None, lines_path=None):
        raw = json.loads(Path(families_path or DATA / "families.json").read_text(encoding="utf-8"))
        self.families = raw["families"]
        self.weapons = raw["weapons"]
        self.by_id = {f["id"]: f for f in self.families}
        self.weapon_by_id = {w["id"]: w for w in self.weapons}
        lines = json.loads(Path(lines_path or DATA / "lines.json").read_text(encoding="utf-8"))
        self.host = lines["host"]
        self.lines = lines["lines"]

    def is_hidden(self, family_id):
        f = self.by_id.get(family_id)
        return bool(f and f["hidden"])

    def name(self, family_id, level):
        if family_id in self.weapon_by_id:
            return self.weapon_by_id[family_id]["name"]
        f = self.by_id[family_id]
        return f["base_name"] if level == 0 else f["names"][level - 1]

    def sword(self, family_id, level, level_at=None):
        weapon = self.weapon_by_id.get(family_id)
        f = weapon or self.by_id[family_id]
        return {
            "family": family_id, "level": level, "name": self.name(family_id, level),
            "title": f["title"], "group": f["group"], "hidden": self.is_hidden(family_id),
            "month": f["month"] if weapon else None,
            "story": f["story"] if weapon else f["story"][stage_of(level)],
            "art": f["art"], "level_at": level_at,
        }
