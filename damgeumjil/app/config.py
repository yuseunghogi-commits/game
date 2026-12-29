"""App settings. Secrets come from the environment or an untracked instance/config.py."""
import os
import random
import runpy
import secrets
import time
from pathlib import Path

APP_NAME = "담금질"            # rename the game here, in one place
MAX_PLAYERS = 5
SESSION_DAYS = 90

ROOT = Path(__file__).resolve().parent.parent
INSTANCE = ROOT / "instance"
SECRETS = ("SECRET_KEY", "INVITE_CODE", "ADMIN_CODE")
DEV_DEFAULTS = {"SECRET_KEY": "dev-only-key", "INVITE_CODE": "dev-invite", "ADMIN_CODE": "dev-admin"}


class ConfigError(RuntimeError):
    pass


def load(overrides=None):
    """Order: overrides > environment > instance/config.py > defaults."""
    overrides = overrides or {}
    # Tests never see the real server's secrets or database.
    testing = (overrides.get("APP_ENV") or os.environ.get("APP_ENV")) == "test"
    file_values = {}
    if not testing and (INSTANCE / "config.py").exists():
        file_values = runpy.run_path(str(INSTANCE / "config.py"))

    def get(key, default=None):
        return overrides.get(key) or os.environ.get(key) or file_values.get(key) or default

    env = get("APP_ENV", "production")
    if env not in ("production", "development", "test"):
        raise ConfigError(f"APP_ENV 값이 이상해요: {env}")
    cfg = {
        "ENV_NAME": env,
        "APP_NAME": get("APP_NAME", APP_NAME),
        "MAX_PLAYERS": int(get("MAX_PLAYERS", MAX_PLAYERS)),
        "DATABASE": str(get("DATABASE", INSTANCE / "game.db")),
        "BACKUP_DIR": str(get("BACKUP_DIR", INSTANCE / "backups")),
        "RNG": secrets.SystemRandom(),
        "CLOCK": lambda: int(time.time()),
        # The host's load balancer hides the visitor address and sends it in this header.
        "CLIENT_IP_HEADER": get("CLIENT_IP_HEADER", "X-Real-IP" if env == "production" else ""),
        "FAMILIES_PATH": get("FAMILIES_PATH"),
        "LINES_PATH": get("LINES_PATH"),
    }
    missing = []
    for key in SECRETS:
        cfg[key] = get(key, None if env == "production" else DEV_DEFAULTS[key])
        if not cfg[key]:
            missing.append(key)
    if missing:
        raise ConfigError("필수 설정이 없어서 시작하지 않아요: " + ", ".join(missing))
    if env == "production" and any(cfg[k] == DEV_DEFAULTS[k] for k in SECRETS):
        raise ConfigError("개발용 비밀값은 실제 서버에서 쓸 수 없어요.")

    # Test hooks. Anything but APP_ENV=test refuses to start when one is present.
    hooks = {k: overrides.get(k) for k in ("RNG", "CLOCK") if overrides.get(k)}
    seed = get("TEST_SEED")
    if (hooks or seed) and env != "test":
        raise ConfigError("TEST_SEED, RNG, CLOCK은 APP_ENV=test에서만 쓸 수 있어요.")
    if seed:
        cfg["RNG"] = random.Random(int(seed))
    cfg.update(hooks)
    return cfg
