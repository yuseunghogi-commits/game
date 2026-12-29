CREATE TABLE players (
  id INTEGER PRIMARY KEY,
  name TEXT NOT NULL UNIQUE COLLATE NOCASE,
  pin_hash TEXT NOT NULL,
  is_admin INTEGER NOT NULL DEFAULT 0 CHECK (is_admin IN (0, 1)),
  gold INTEGER NOT NULL CHECK (gold >= 0),
  shards INTEGER NOT NULL DEFAULT 0 CHECK (shards >= 0),
  active_slot INTEGER NOT NULL DEFAULT 1 CHECK (active_slot IN (1, 2)),
  best_level INTEGER NOT NULL DEFAULT 0,
  best_family TEXT,
  wins INTEGER NOT NULL DEFAULT 0,
  losses INTEGER NOT NULL DEFAULT 0,
  fever_triggers INTEGER NOT NULL DEFAULT 0,
  session_epoch INTEGER NOT NULL DEFAULT 1,
  created_at INTEGER NOT NULL
);
CREATE TABLE swords (
  player_id INTEGER NOT NULL REFERENCES players(id),
  slot INTEGER NOT NULL CHECK (slot IN (1, 2)),
  family_id TEXT NOT NULL,
  level INTEGER NOT NULL DEFAULT 0 CHECK (level BETWEEN 0 AND 21),
  level_at INTEGER NOT NULL,
  PRIMARY KEY (player_id, slot)
);
CREATE TABLE daily (
  player_id INTEGER NOT NULL REFERENCES players(id),
  day TEXT NOT NULL,
  attended INTEGER NOT NULL DEFAULT 0 CHECK (attended IN (0, 1)),
  gifted INTEGER NOT NULL DEFAULT 0 CHECK (gifted IN (0, 1)),
  battles INTEGER NOT NULL DEFAULT 0,
  break_shards INTEGER NOT NULL DEFAULT 0,
  PRIMARY KEY (player_id, day)
);
CREATE TABLE codex (
  player_id INTEGER NOT NULL REFERENCES players(id),
  family_id TEXT NOT NULL,
  level INTEGER NOT NULL,
  first_at INTEGER NOT NULL,
  PRIMARY KEY (player_id, family_id, level)
);
CREATE TABLE badges (
  player_id INTEGER NOT NULL REFERENCES players(id),
  badge TEXT NOT NULL,
  got_at INTEGER NOT NULL,
  PRIMARY KEY (player_id, badge)
);
CREATE TABLE battles (
  id INTEGER PRIMARY KEY,
  season INTEGER NOT NULL,
  day TEXT NOT NULL,
  challenger_id INTEGER NOT NULL REFERENCES players(id),
  defender_id INTEGER NOT NULL REFERENCES players(id),
  challenger_level INTEGER NOT NULL,
  defender_level INTEGER NOT NULL,
  winner_id INTEGER NOT NULL REFERENCES players(id),
  reward INTEGER NOT NULL,
  defender_seen INTEGER NOT NULL DEFAULT 0,
  created_at INTEGER NOT NULL
);
CREATE INDEX idx_battles_day ON battles (challenger_id, day);
CREATE TABLE room (
  id INTEGER PRIMARY KEY CHECK (id = 1),
  season INTEGER NOT NULL DEFAULT 1,
  season_started_at INTEGER NOT NULL,
  fever_until INTEGER NOT NULL DEFAULT 0,
  last_backup_day TEXT
);
CREATE TABLE events (
  id INTEGER PRIMARY KEY,
  season INTEGER NOT NULL,
  player_id INTEGER REFERENCES players(id),
  kind TEXT NOT NULL,
  payload_json TEXT NOT NULL,
  created_at INTEGER NOT NULL
);
CREATE TABLE ledger (
  id INTEGER PRIMARY KEY,
  season INTEGER NOT NULL,
  player_id INTEGER NOT NULL REFERENCES players(id),
  gold_delta INTEGER NOT NULL DEFAULT 0,
  shard_delta INTEGER NOT NULL DEFAULT 0,
  reason TEXT NOT NULL,
  created_at INTEGER NOT NULL
);
CREATE INDEX idx_ledger_player ON ledger (player_id, season);
CREATE TABLE requests (
  player_id INTEGER NOT NULL REFERENCES players(id),
  request_id TEXT NOT NULL,
  fingerprint TEXT NOT NULL,
  response_json TEXT NOT NULL,
  created_at INTEGER NOT NULL,
  PRIMARY KEY (player_id, request_id)
);
CREATE TABLE login_attempts (
  bucket TEXT NOT NULL,
  at INTEGER NOT NULL
);
CREATE TABLE hall_of_fame (
  season INTEGER NOT NULL,
  player_name TEXT NOT NULL,
  best_level INTEGER NOT NULL,
  best_family TEXT,
  wins INTEGER NOT NULL,
  codex_cells INTEGER NOT NULL,
  ended_at INTEGER NOT NULL,
  PRIMARY KEY (season, player_name)
);
