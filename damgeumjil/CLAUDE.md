# 담금질: guide for maintainers and coding agents

A private mobile web game for five friends: Flask + SQLite on the server, plain ES modules on the client, no build step.
The forge itself is a group chat (`#room`): commands are my bubbles, the host answers with cards, friends can talk.

## The one rule that matters most

**`app/constants.py` changes only when the owner asks for it.** Odds, costs, prices, rewards and every `TUNABLE`
value are the owner's decisions. Never edit them to make a test or a simulation pass; look for the bug instead.

## Commands

```bash
python -m venv .venv && . .venv/bin/activate && pip install -r requirements-dev.txt
APP_ENV=development python wsgi.py            # http://127.0.0.1:5000, invite code "dev-invite", admin "dev-admin"
sh tools/check.sh                             # every test suite, side by side (about 30 s)
python -m pytest tests/test_services.py       # one suite
node --test tests/sprites.test.mjs            # sprite tests, needs Node 20+
python tools/validate_content.py              # names, stories, lines, art fields
python tools/simulate.py                      # days to +15, +20, +21
python tools/backup.py [list | restore FILE]
python tools/make_solo.py                     # the version without a server, one file: dist/solo/index.html
python tools/make_icons.py                    # redraw the PWA icons with the game's own painter
```

Browser tests need Chromium: `python -m playwright install chromium`, or set `CHROMIUM_PATH`.
`/dev/sprites` shows every type at every level; it does not exist in production.

## Where things live

| File | Job | Must not |
|---|---|---|
| `app/constants.py` | every number of the game | be edited without the owner |
| `app/rules.py` | pure functions: odds, rolls, prices | import Flask or sqlite3 |
| `app/services.py` | one function per action, `run_action` owns the transaction | contain odds or prices |
| `app/admin.py` | backups, PIN reset, fever, new season | change gold, levels or odds |
| `app/auth.py` | join, login, throttling | |
| `app/routes_api.py` | thin JSON handlers, CSRF check | contain game logic |
| `app/content.py`, `app/data/*.json` | names, stories, art fields, host lines | |
| `app/static/js/art/` | `renderSword` turns a type and a level into a list of drawing steps (pure); `paint.js` and `scene.js` paint them, `effects.js` moves them | use the DOM in `render.js`, `pen.js`, `shapes.js`, `motifs.js`, `months.js` |
| `app/static/js/actions.js` | lock, send, wait, reveal, unlock | |
| `app/static/js/state.js` | last server snapshot, request tickets | compute costs or odds |
| `app/static/js/log.js` | turns server events and this phone's own results into messages | send anything |
| `app/static/js/screens/room.js` | the group chat: pinned odds, messages, commands, animations | show a result before its reveal |
| `app/static/js/screens/` | `lists` (friends, chat list), `codex`, `ranking`, `more` (profile, odds, hall), `settings`, `gate` | |
| `solo/js/engine.js` | `rules.py` and `services.py` in JavaScript, for the version without a server | hold a number of its own: they come from `constants.py` at build time |
| `solo/js/` | `api.js`, `pwa.js` and `settings.js` replace the app's files of the same name; `friends.js` plays the four computer friends | |

## Invariants

- A change to `rules.py`, `services.py` or an answer's shape also goes into `solo/js/engine.js`. `tests/test_solo.py` feeds both the same random numbers and compares 4,000 answers.
- `tools/make_solo.py` joins the modules into one script: keep imports and exports at the start of a line, one per line, and never let two modules import each other.
- The client sends intent only. `me.next` tells it the odds, costs and which buttons are allowed.
- Every state change is one `BEGIN IMMEDIATE` transaction that also stores the idempotent response.
- Sum of a player's `ledger` rows in the current season equals `gold` and `shards`. Any new way to earn or pay goes through `pay()`.
- Randomness comes from the injected generator (`secrets.SystemRandom()` in production). `TEST_SEED`, `RNG` and `CLOCK` are refused unless `APP_ENV=test`.
- One web worker: no threads, sockets, long polling or scheduled jobs. Lazy work runs inside normal requests.
- SQLite stays on `journal_mode=DELETE`; the host's disk is network storage, so WAL is unsafe.
- Text from players goes through `textContent`. The CSP forbids inline scripts and styles in HTML.
- Small results (below the feed limits) are kept only in this phone's `localStorage`; the server never sends them to friends.
- A result's feed rows are hidden from their owner through `event_ids`, because the owner already has the card.
- `/api/*` is never cached. The service worker version is a hash of the shell files, so any change offers "새 버전".
- Family ids are stored in the database. Never rename or remove one that players may own; names can change freely.
- New art must pass `tests/sprites.test.mjs`; look at `/dev/sprites` as well.
- Schema changes are new steps in `app/db.py` (`PRAGMA user_version`), never edits of an old step.
- Secrets live in `instance/config.py` or the environment. `instance/` is never committed.
