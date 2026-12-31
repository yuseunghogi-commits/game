// Takes the place of app/static/js/api.js: same functions, but the game runs right here instead of on a server.
// The game is kept in this browser and, where the page may do so, in the viewer's own private place on claude.ai.
import { GameError, createGame, emptyState } from "./engine.js";
import { createFriends } from "./friends.js";
import data from "./data.js";
import { S } from "./state.js";

export const SOLO = true;
const KEY = "damgeumjil-solo", ME = 5, NAME = /^[가-힣a-zA-Z0-9]{2,10}$/;
export class ApiError extends Error {
  constructor(error) { super(error.message); this.status = 400; this.code = error.code; this.details = error.details; }
}
export class NetError extends Error {
  constructor() { super("잠시 뒤에 다시 해 주세요."); this.code = "NETWORK"; }
}
export const hooks = { waiting: () => {}, online: () => {}, signedOut: () => {}, restart: () => {} };
const sleep = ms => new Promise(r => setTimeout(r, ms)), clock = () => Math.floor(Date.now() / 1000);
export const uuid = () => crypto.randomUUID ? crypto.randomUUID() : `${Date.now()}-${random()}`;
// 53 random bits from the system's generator.
const random = () => { const [a, b] = crypto.getRandomValues(new Uint32Array(2)); return ((a >>> 5) * 67108864 + (b >>> 6)) / 9007199254740992; };

// The game needs no network once it is loaded.
addEventListener("offline", e => e.stopImmediatePropagation(), true);

// --- saving ---
const read = text => { try { const s = JSON.parse(text); return s && s.v === 1 && s.players.length === ME ? s : null; } catch { return null; } };
const local = { get() { try { return read(localStorage.getItem(KEY)); } catch { return null; } }, set(s) { try { localStorage.setItem(KEY, JSON.stringify(s)); localStorage.setItem(`${KEY}-rev`, s.rev); } catch { /* private window: the cloud copy still works */ } },
  get rev() { try { return Number(localStorage.getItem(`${KEY}-rev`)) || 0; } catch { return 0; } } };

let game = null, friends = null, started = null, draft = "";
const cloud = { doc: null, open: false, wrote: 0, busy: false, timer: 0 };
const forgetTalk = () => { try { localStorage.removeItem(`talk:${ME}:1`); } catch { /* nothing was kept */ } };

// The copy with more actions in it wins; a reset counts as an action.
async function adopt(next) {
  if (!next || (game && next.rev <= game.state.rev)) return;
  while (S.busy) await sleep(300);
  if (!game || next.rev <= game.state.rev) return;
  game.load(next); local.set(next); forgetTalk();
  if (S.me) hooks.restart();
}
async function connect() {
  const { claude } = window;
  if (!claude || !claude.use) return;
  const [db, user] = await Promise.all([claude.use("db"), claude.use("user")]), id = db && user && await user.id();
  if (!id) return;
  cloud.doc = db.doc(`data/users/${id}/save`);
  await new Promise(done => cloud.doc.onSnapshot(async snap => {
    if (snap.metadata.fromCache || snap.metadata.hasPendingWrites) return;      // not the last word yet
    const data = snap.exists ? snap.data() : null;
    cloud.first = data && read(data.json); cloud.open = true; cloud.wrote = data ? data.rev : 0;
    done();
    if (game) { await adopt(cloud.first); push(); }
  }, () => { cloud.open = false; done(); }));
}
// One write at a time, a moment after the last action.
function push(wait = 1500) {
  clearTimeout(cloud.timer);
  if (cloud.open && !cloud.busy && game.state.rev > cloud.wrote) cloud.timer = setTimeout(write, wait);
}
async function write() {
  if (cloud.busy || !cloud.open) return;
  const { rev } = game.state;
  cloud.busy = true;
  try { await cloud.doc.set({ rev, at: clock(), json: JSON.stringify(game.state) }); cloud.wrote = rev; } catch (e) {
    if (e.code === "unavailable" || e.code === "resource_exhausted") await sleep(8000); else cloud.open = false;      // this viewer may not save: the browser copy stays
  }
  cloud.busy = false; push();
}
document.addEventListener("visibilitychange", () => { if (document.hidden && game) push(0); });

async function start() {
  const linked = connect().catch(() => {});
  let saved = local.get();
  if (!saved && window.claude) { await Promise.race([linked, sleep(3000)]); saved = cloud.first; }     // maybe played on another device before
  const g = createGame(data, random, saved || emptyState()), f = createFriends(g, random);
  if (!saved) f.begin("손님", clock());
  game = g; friends = f; local.set(g.state);
  adopt(cloud.first).then(() => push()).catch(() => {});
  const hot = window.claude && window.claude.hot;       // what was typed survives a new version of the page
  if (hot && hot.ready) { hot.snapshot(() => ({ draft: (document.querySelector(".say textarea") || {}).value || "" })); hot.ready(d => { draft = (d && d.draft) || ""; retype(); }); }
}
const restart = async () => { while (S.busy) await sleep(300); hooks.restart(); };
function retype() { const t = document.querySelector(".say textarea"); if (t && draft && !t.value) { t.value = draft; draft = ""; t.dispatchEvent(new Event("input")); } }
async function ready() {
  if (!started) started = start();
  await started;
  // Another tab may have played on.
  if (local.rev > game.state.rev) { const s = local.get(); if (s) { game.load(s); if (S.me) setTimeout(restart); } }
}

// --- the two calls the screens use ---
export async function get(path) {
  await ready();
  hooks.online(true);
  const url = new URL(path, "http://x"), [name, id] = url.pathname.slice(1).split("/"), args = Object.fromEntries([...url.searchParams].map(([k, v]) => [k, Number(v)]));
  if (name === "solo") return { ok: true, cloud: cloud.open };
  if (name === "me" || name === "sync") { friends.tick(clock()); setTimeout(retype, 50); }
  const data = answer(() => game.view(ME, clock(), id ? "player" : name, id ? { id: Number(id) } : args));
  if (name === "me" || name === "sync") local.set(game.state);
  return data;
}
function answer(f) { try { return f(); } catch (e) { if (e instanceof GameError) throw new ApiError(game.errorBody(e)); throw e; } }

export async function post(path, body) {
  await ready(); await sleep(20);
  const data = path.startsWith("/solo/") ? own(path.slice(6), body) : answer(() => game.act(ME, clock(), path.slice(1), body || {}));
  game.state.rev++;
  local.set(game.state); push();
  return data;
}
// Only this version has these two.
function own(what, body) {
  if (what === "name") {
    if (!NAME.test(body.name)) throw new ApiError({ code: "BAD_NAME", message: "이름은 한글, 영문, 숫자로 2~10자까지 쓸 수 있어요." });
    game.state.players.find(p => p.id === ME).name = body.name;
  } else {
    const { rev, players } = game.state, { name } = players.find(p => p.id === ME);
    game.load({ ...emptyState(), rev });
    friends.begin(name, clock()); forgetTalk();
  }
  return game.view(ME, clock(), "me");
}
