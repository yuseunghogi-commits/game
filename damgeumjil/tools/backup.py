"""Backups by hand.

  python tools/backup.py                 make a backup now
  python tools/backup.py list            show the backups
  python tools/backup.py restore <file>  put a backup back (the current game is saved first)
"""
import sqlite3
import sys
from datetime import datetime
from pathlib import Path
from zoneinfo import ZoneInfo

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from app import config  # noqa: E402


def paths():
    """Same rules as the app, but the secrets are not needed here."""
    try:
        cfg = config.load()
    except config.ConfigError:
        cfg = config.load({k: "backup-tool" for k in config.SECRETS})
    return Path(cfg["DATABASE"]), Path(cfg["BACKUP_DIR"])


def copy(src, dst):
    """SQLite's own backup API: safe even while the game is running."""
    a = sqlite3.connect(f"file:{src}?mode=ro", uri=True)
    b = sqlite3.connect(dst)
    try:
        a.backup(b)
        ok = b.execute("PRAGMA integrity_check").fetchone()[0]
    finally:
        a.close()
        b.close()
    if ok != "ok":
        raise SystemExit(f"파일이 손상됐어요: {ok}")


def make(db, folder, label="manual"):
    if not db.exists():
        raise SystemExit(f"데이터베이스가 없어요: {db}")
    folder.mkdir(parents=True, exist_ok=True)
    out = folder / f"{label}-{datetime.now(ZoneInfo('Asia/Seoul')):%Y-%m-%d-%H%M%S}.db"
    copy(db, out)
    return out


def restore(db, folder, name):
    src = Path(name) if Path(name).exists() else folder / name
    if not src.exists():
        raise SystemExit(f"백업 파일을 못 찾았어요: {name}")
    probe = sqlite3.connect(f"file:{src}?mode=ro", uri=True)
    try:
        players = probe.execute("SELECT COUNT(*) FROM players").fetchone()[0]
    except sqlite3.DatabaseError:
        raise SystemExit("이 파일은 게임 백업이 아니에요.")
    finally:
        probe.close()
    if db.exists():
        print(f"지금 게임을 먼저 저장했어요: {make(db, folder, 'before-restore')}")
    copy(src, db)
    print(f"되돌렸어요: {src.name} (플레이어 {players}명). 이제 Web 탭에서 Reload를 눌러 주세요.")


def main(args):
    db, folder = paths()
    if not args:
        print(f"백업했어요: {make(db, folder)}")
    elif args == ["list"]:
        files = sorted(folder.glob("*.db"), key=lambda p: p.stat().st_mtime, reverse=True)
        print("\n".join(f"{p.name}  {p.stat().st_size // 1024} KB" for p in files) or "아직 백업이 없어요.")
    elif len(args) == 2 and args[0] == "restore":
        restore(db, folder, args[1])
    else:
        raise SystemExit(__doc__)


if __name__ == "__main__":
    main(sys.argv[1:])
