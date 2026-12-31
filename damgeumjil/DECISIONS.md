# Decisions

What the task left open, and what was chosen. Newest topics are not more important; the list follows the task's sections.

## Project
- **Folder.** The repository already held another game, so this app lives in `damgeumjil/` and touches nothing outside it.
- **Tests run side by side.** `tools/check.sh` starts every suite at once. Random play has its own file because it is the slowest.
- **`package.json`** only says `"type": "module"` so that Node can import the renderer in tests. There are no npm packages.

## Rules
- **Fever and the hidden pool** use the same injected generator as everything else, in a fixed draw order, so seeded tests are stable.
- **Admin fever** is refused while a fever is active. It does not stack or extend, like the natural one.
- **The defender can earn win badges** ("10, 50, 100 wins"), because the win counts for both sides. The "3 or more levels higher" badge also goes to a defender who wins that way.
- **First hidden sword** is awarded when the sword is issued, not when it is enhanced.
- **New season.** Every player gets `START_GOLD` again through a ledger row, daily rows are cleared, and wins and losses restart. `fever_triggers` stays, because it only feeds a badge and badges are kept.
- **Auto match** ignores opponents at +0, and halves the weight per battle already started against them today.

## Server
- **Joining with an existing name and the right PIN logs in.** The first answer may have been lost on a bad network.
- **A missing `Origin` header is rejected** on state-changing requests, like a wrong one. Browsers always send it.
- **`GET /api/sync?seen=<battle id>`** marks battle notices as read. This keeps the API at the paths in the task.
- **Recent host lines and keep streaks** are read from the stored responses in `requests`. No extra table or column was needed.
- **Request fingerprints** are keyed with `SECRET_KEY`, because join and login bodies contain a PIN.
- **Admin endpoints** are `/api/admin/unlock`, `reset-pin`, `fever`, `season`, `backup`. Backup is a POST because it writes a feed event.
- **Client address.** In production the login limit per address reads `X-Real-IP`, set by the host's load balancer. `CLIENT_IP_HEADER` changes it. Without the header the direct address is used.
- **`APP_ENV` defaults to production**, so a forgotten setting is the safe one.
- **`tools/setup.py`** writes `instance/config.py` with random secrets, so nobody has to invent a key.

## Content and art
- **`group` is the weapon kind** (no more than 8 types each); being hidden is a separate flag.
- **Host.** Kkakji (깍지), a magpie who keeps the forge's notebook. Cheerful, curious, polite speech, never blames the player.
- **Locked hidden types** show `???` as their title until the first cell is unlocked. Their silhouettes are visible, as the task asks.
- **Font.** The system font everywhere. The first version bundled a pixel font for titles and numbers; it went away together with the pixel art.
- **Illustration instead of pixel art, at the owner's request** ("change everything to the illustration style"). This replaces the 48x48 pixel renderer of the task. Weapons, the host, the hammer, the scenery and the app icons are smooth shaded drawings, still made by code: `renderSword` returns drawing steps in a 48x48 box and the painter draws them at any size. All shapes are new; nothing is taken from another game's pictures.
- **The sprite rules of the task still hold.** The tests fill the outlines on a 48x48 grid: every picture is unique, neighbouring levels differ in at least 16 cells, 6-65 % of the grid is filled, nothing touches the border.
- **+0 to +4 look worn on purpose** (rust, a bandage at +0), so that every early success shows. Trims turn golden from +10.
- **The two 512 px icons are not in the offline cache.** Only the phone's installer reads them.
- **Stage colours** follow the light in the forge as a sword grows: brown workshop, teal, blue, red, violet, and the colour of the month for +21.

## Client
- **Korean units** drop the last four digits from 1,000,000 up (`1,234만`). Tapping shows the exact number.
- **The forge is a group chat, at the owner's request** ("make it just like KakaoTalk"). This replaces the home, battle and feed screens of the task: the layout, bubbles, unread numbers, chat list, friend list and pop-ups follow the messenger the friends already use. Its name, logo, icons, characters and emoticons are **not** used; icons and the host are drawn for this game, and the sign-in page stays in the game's own look.
- **Tabs** are 친구, 채팅, 도감, 랭킹, 더보기. The app opens in the room, where there are no tabs, like in a messenger.
- **What stays visible.** The pinned notice holds the sword, gold, shards, fever and the three odds. Cost and sell price sit on the quick replies. Attendance and gift are the first quick replies until they are claimed. While the keyboard is up only the sword line stays.
- **Typed words are commands only when the whole message is a command**, with or without `/`, `!` or `@깍지`. Everything else is talk.
- **Talk** (`POST /api/chat`): 1 to 300 characters, 8 messages per 10 seconds, plain text. It uses the same request ids as every action, so a retry never posts twice.
- **Unread numbers** count the friends whose `players.read_id` is older than the message. A phone reports it with `GET /api/sync?read=<event id>` only while the room is open on the screen. The number is dark amber, because yellow on the blue ground is not readable (1.3:1).
- **The feed filter stays as in the task.** Small results are visible to their owner only, so the room does not fill up with +2 swords. The last 40 cards are kept on the phone.
- **Results while away** arrive as a message from the host instead of a pop-up.
- **If all four tries fail**, a dialog keeps asking with the same request id. The game never sends a new action before the first result is known.
- **`APP_NAME` is part of the service worker version**, so renaming the game also reaches installed phones.

## Version without a server (`solo/`)
- **Why.** The owner asked for a link that plays at once. The real room needs a server, and only the owner can open that account. This version runs in one browser and starts without a name or PIN.
- **Not a shared room.** Four computer friends, all named "봇 …", play by the same rules so that battles, ranking and the feed have a meaning. They act about every 90 seconds, and up to 160 times in all while the page is closed.
- **One file.** Pages of several files may be refused to visitors who are not signed in, so everything is joined into `index.html`.
- **Saving.** Always in the browser. On claude.ai also in the viewer's own private document, where the copy with more actions wins. A new game is saved there only after the first action.
- **Fairness is up to the player.** Nothing stops someone from editing their own browser's save. Nobody else sees it.
- **Left out:** seasons, administrator, backup, install guide.
- **Addresses** use dashes (`#more-odds`), because the outer page accepts only letters, digits and dashes. Old addresses with slashes still work.

## Known difference from the reference numbers
- The simulation reaches the first +20 on day 2 (reference: 3) and the first +21 on day 4 (reference: 6). Both are inside the allowed 2 days, and the expected-cost golden values match exactly, so no constant was touched.
