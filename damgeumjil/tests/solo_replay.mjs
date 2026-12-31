// Plays the steps of tests/test_solo.py through solo/js/engine.js and prints every answer.
import { readFileSync } from "node:fs";
import { pathToFileURL } from "node:url";

const [folder, input] = process.argv.slice(2);
const { GameError, createGame, emptyState } = await import(pathToFileURL(`${folder}/js/engine.js`));
const { data, players, steps } = JSON.parse(readFileSync(input, "utf8"));
let queue = [];
const random = () => { if (!queue.length) throw new Error("more random numbers than the server used"); return queue.shift(); };
const game = createGame(data, random, emptyState());
const out = [];
const run = f => { try { return f(); } catch (e) { if (e instanceof GameError) return game.errorBody(e); throw e; } };
for (const { name, at, rolls } of players) { queue = rolls; game.join(name, at); }
for (const s of steps) {
  queue = s.rolls;
  if (s.set) { const p = game.state.players[s.pid - 1]; Object.assign(p.swords[p.active_slot], { level: s.set.level }); p.swords[3 - p.active_slot] = { family_id: s.set.family, level: s.set.stored, level_at: 0 }; }
  const answer = s.view ? run(() => game.view(s.pid, s.at, s.view, s.args)) : run(() => game.act(s.pid, s.at, s.action, s.args));
  if (queue.length) throw new Error(`step ${out.length}: ${queue.length} random numbers left over`);
  out.push(answer);
}
process.stdout.write(JSON.stringify(out));
