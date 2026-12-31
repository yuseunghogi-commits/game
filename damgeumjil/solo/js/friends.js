// Four computer friends for the version without a server. They play by the same rules, with their own gold and luck.
import { GameError } from "./engine.js";

// goal: the level where this one starts to think about selling. start: the sword it holds when the game begins.
const FRIENDS = [{ name: "봇 모루", goal: 12, start: 4 }, { name: "봇 숯불", goal: 15, start: 8 }, { name: "봇 이슬", goal: 17, start: 11 }, { name: "봇 부채", goal: 20, start: 14 }];
const PACE = 90, AWAY = 120, AWAY_PACE = 240, AWAY_MAX = 160;      // seconds between two turns of one friend; what happens while the page is closed

export function createFriends(game, random) {
  const attempt = (p, at, name, args) => { try { return game.act(p.id, at, name, args); } catch (e) { if (e instanceof GameError) return null; throw e; } };
  function turn(p, at) {
    attempt(p, at, "attend"); attempt(p, at, "gift");
    const lv = p.swords[p.active_slot].level, r = random();
    if (r < 0.06 && attempt(p, at, "battle", { mode: "auto" })) return;
    if (lv >= p.bot.goal && random() < 0.1) return attempt(p, at, "sell");
    if (r > 0.96 && attempt(p, at, "advanced")) return;
    return attempt(p, at, "enhance") || (lv < 20 && attempt(p, at, "sell"));
  }
  const bots = () => game.state.players.filter(p => p.bot);
  return {
    // A new game: the friends have been here for a while, the player walks in last.
    begin(name, at) {
      for (const { name: n, goal, start } of FRIENDS) {
        const p = game.join(n, at, { bot: { goal } });
        attempt(p, at, "attend"); attempt(p, at, "gift");
        for (let i = 0; i < 400 && p.swords[p.active_slot].level !== start; i++) attempt(p, at, p.swords[p.active_slot].level > start ? "sell" : "enhance");
        p.recent = [];
      }
      Object.assign(game.state, { events: [], next_event: 1, fever_until: 0, bots_at: at });
      const me = game.join(name, at);
      bots().forEach(p => { p.read_id = game.state.next_event - 1; });
      return me;
    },
    tick(at) {
      const s = game.state, gone = at - s.bots_at;
      if (gone <= 0) { if (gone < -60) s.bots_at = at; return; }
      s.bots_at = at;
      if (gone > AWAY) {
        const n = Math.min(AWAY_MAX, Math.floor(gone / AWAY_PACE)), list = bots();
        for (let i = 1; i <= n; i++) turn(list[Math.floor(random() * list.length)], at - gone + Math.floor(gone * i / (n + 1)));
      } else for (const p of bots()) if (random() < gone / PACE) turn(p, at);
      for (const p of bots()) if (gone > AWAY || random() < 0.6) p.read_id = s.next_event - 1;
    },
  };
}
