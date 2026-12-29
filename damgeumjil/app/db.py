"""SQLite connection, transaction helper and migrations."""
import sqlite3
import time
from contextlib import contextmanager
from pathlib import Path

SCHEMA = Path(__file__).with_name("schema.sql")


def _migration_1(conn):
    for stmt in SCHEMA.read_text(encoding="utf-8").split(";"):
        if stmt.strip():
            conn.execute(stmt)
    conn.execute("INSERT INTO room (id, season_started_at) VALUES (1, ?)", (int(time.time()),))


def _migration_2(conn):
    """Chat room: the newest event each player has read."""
    conn.execute("ALTER TABLE players ADD COLUMN read_id INTEGER NOT NULL DEFAULT 0")


# Append new functions here. Never edit or reorder a migration that has shipped.
MIGRATIONS = [_migration_1, _migration_2]


def connect(path):
    conn = sqlite3.connect(path, timeout=5, isolation_level=None)
    conn.row_factory = sqlite3.Row
    # DELETE journal, not WAL: the host keeps files on network storage.
    conn.execute("PRAGMA busy_timeout=5000")
    conn.execute("PRAGMA journal_mode=DELETE")
    conn.execute("PRAGMA synchronous=FULL")
    conn.execute("PRAGMA foreign_keys=ON")
    return conn


@contextmanager
def transaction(conn):
    conn.execute("BEGIN IMMEDIATE")
    try:
        yield conn
    except BaseException:
        conn.execute("ROLLBACK")
        raise
    conn.execute("COMMIT")


def migrate(path):
    Path(path).parent.mkdir(parents=True, exist_ok=True)
    conn = connect(path)
    try:
        if conn.execute("PRAGMA user_version").fetchone()[0] >= len(MIGRATIONS):
            return
        with transaction(conn):
            version = conn.execute("PRAGMA user_version").fetchone()[0]
            for number, step in enumerate(MIGRATIONS[version:], start=version + 1):
                step(conn)
                conn.execute(f"PRAGMA user_version={number}")
    finally:
        conn.close()
