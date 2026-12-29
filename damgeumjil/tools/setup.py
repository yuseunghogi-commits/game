"""First-time setup on a server: python tools/setup.py

Writes instance/config.py with fresh random secrets, creates the database and prints the codes.
Never overwrites an existing file. Use "show" to print the codes again.
"""
import os
import runpy
import secrets
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from app import config, db  # noqa: E402

LETTERS = "abcdefghjkmnpqrstuvwxyz23456789"    # no look-alikes such as l, 1, o, 0


def code(n):
    return "".join(secrets.choice(LETTERS) for _ in range(n))


def main(args):
    path = config.INSTANCE / "config.py"
    if args not in ([], ["show"]):
        raise SystemExit(__doc__)
    if not path.exists():
        if args:
            raise SystemExit("아직 설정 파일이 없어요. python tools/setup.py 를 먼저 실행해 주세요.")
        path.parent.mkdir(exist_ok=True)
        text = (f'SECRET_KEY = "{secrets.token_hex(32)}"\n'
                f'INVITE_CODE = "{code(8)}"\nADMIN_CODE = "{code(16)}"\n')
        with os.fdopen(os.open(path, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600), "w") as f:
            f.write(text)
        print(f"설정 파일을 만들었어요: {path}")
    cfg = config.load()
    db.migrate(cfg["DATABASE"])
    values = runpy.run_path(str(path))
    print(f"데이터베이스 준비 완료: {cfg['DATABASE']}")
    print(f"초대 코드   {values['INVITE_CODE']}   (친구에게 알려 주세요)")
    print(f"관리자 코드 {values['ADMIN_CODE']}   (나만 알고 있어요)")


if __name__ == "__main__":
    main(sys.argv[1:])
