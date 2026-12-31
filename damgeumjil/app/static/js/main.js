import { get, hooks } from "./api.js";
import { line } from "./art/line.js";
import { clock, josa, won } from "./fmt.js";
import { forget } from "./log.js";
import { register } from "./pwa.js";
import { S, apply, emit, feverLeft, onChange, reset, ticket, unread } from "./state.js";
import { failed, h, toast } from "./ui.js";
import { codex } from "./screens/codex.js";
import { gate } from "./screens/gate.js";
import { chats, friends } from "./screens/lists.js";
import { more } from "./screens/more.js";
import { ranking } from "./screens/ranking.js";
import { room } from "./screens/room.js";

const $ = id => document.getElementById(id);
const TABS = [["friends", "친구"], ["chats", "채팅"], ["codex", "도감"], ["ranking", "랭킹"], ["more", "더보기"]];
const SCREENS = { room, friends, chats, codex, ranking, more };
let view = null, seen = 0, told = 0, name = "";

// --- frame ----------------------------------------------------------------------------
function drawTabs() {
  const n = unread();
  $("tabs").replaceChildren(...TABS.map(([k, t]) => h("a", { href: `#${k}`, "aria-current": k === name ? "page" : null }, h("span", { class: "ico" }, line(k, 26), k === "chats" && n > 0 && h("span", { class: "badge", "aria-label": `안 읽은 메시지 ${n}개`, text: n > 99 ? "99+" : n })), t)));
}
function drawNet() {
  const n = $("net");
  n.hidden = !(S.offline || S.waiting);
  n.textContent = S.waiting ? "연결 확인 중" : "인터넷이 끊겼어요. 연결되면 자동으로 이어져요.";
  document.body.classList.toggle("netbar", !n.hidden);
}
function setOffline(v) { if (S.offline !== v) { S.offline = v; drawNet(); emit("net"); if (!v) sync(); } }

function route() {
  if (!S.me) return;
  const hash = location.hash.slice(1) || "room", [tab, page, arg] = hash.split(/[-/]/);
  name = SCREENS[tab] ? tab : "room";
  // Going back must shorten the trail, so that a page knows whether there is a way back inside the app.
  if (S.trail[S.trail.length - 2] === hash) S.trail.pop(); else if (S.trail[S.trail.length - 1] !== hash) S.trail.push(hash);
  if (view) view.close();
  document.body.classList.toggle("in-room", name === "room");
  document.querySelector("[name=theme-color]").content = name === "room" ? "#bacee0" : "#ffffff";
  $("tabs").hidden = name === "room" || !!page;
  const root = $("screen");
  root.replaceChildren();
  view = SCREENS[name](root, page, arg);
  drawTabs();
  scrollTo(0, 0);
  if (view.reading) sync();
}

// --- sync --------------------------------------------------------------------------------
let timer = 0, touched = Date.now(), syncing = false;
for (const e of ["pointerdown", "keydown", "scroll"]) addEventListener(e, () => { const idle = Date.now() - touched > 120000; touched = Date.now(); if (idle) sync(); }, { passive: true });

async function sync() {
  let soon = 0;
  clearTimeout(timer);
  if (!S.me || document.hidden) return;
  if (!S.busy && !syncing) {
    syncing = true;
    const no = ticket();
    if (view && view.reading) S.read = Math.max(S.read, S.last);
    try {
      const data = await get(`/sync?after=${S.last}&read=${S.read}${seen ? `&seen=${seen}` : ""}`);
      // An answer that arrives while a hammer is swinging would give the result away: drop it, ask again later.
      if (!S.busy && apply(data, no)) {
        S.stale = false;
        const more = view && view.reading && S.last > S.read;
        emit("sync"); tell(false);
        if (more) soon = 300;                                    // let the others know quickly that it was read
      }
    } catch { /* the offline banner already says it */ }
    syncing = false;
  }
  clearTimeout(timer);
  timer = setTimeout(sync, soon ? soon : S.offline ? 5000 : Date.now() - touched > 120000 ? 20000 : 5000);
}
document.addEventListener("visibilitychange", () => { if (document.hidden) clearTimeout(timer); else sync(); });

// Battles that happened to this player. In the room the messages themselves tell the story.
function tell(first) {
  const fresh = S.notices.filter(n => n.id > told);
  if (!fresh.length) return;
  told = Math.max(told, ...fresh.map(n => n.id));
  const wins = fresh.filter(n => n.won), gold = wins.reduce((a, n) => a + n.reward, 0);
  const summary = `도전 ${fresh.length}번을 받아서 ${wins.length}번 이겼어요.${gold ? ` ${won(gold)} 골드를 벌었어요.` : ""} 져도 검은 그대로예요.`;
  if (view && view.say) { if (first) view.say(`자리를 비운 사이 ${summary}`); }
  else if (first) toast(`자리를 비운 사이 ${summary}`, 5000);
  else fresh.slice(0, 2).forEach(n => toast(`${josa(n.challenger, "이/가")} 도전해서 ${n.won ? `내가 이겼어요. ${won(n.reward)} 골드` : "졌어요. 검은 그대로예요"}`, 4500));
  seen = told;
}

// --- start ----------------------------------------------------------------------------------
function enter(data) {
  reset();
  apply(data, ticket());
  document.body.classList.remove("guest");
  S.trail = [];
  route(); tell(true);
  timer = setTimeout(sync, 5000);
}
function leave() {
  if (view) view.close();
  reset(); forget(); clearTimeout(timer); seen = told = 0;
  document.body.classList.add("guest"); document.body.classList.remove("in-room");
  $("tabs").hidden = true;
  $("screen").replaceChildren();
  view = gate($("screen"), enter);
}
async function boot() {
  drawNet();
  try { enter(await get("/me")); } catch (e) {
    if (e.status === 401) return S.me || view ? null : leave();
    document.body.classList.remove("guest");
    $("screen").replaceChildren(failed(e, boot));
    addEventListener("online", boot, { once: true });
  }
}

hooks.online = v => setOffline(!v);
hooks.waiting = v => { S.waiting = v; drawNet(); };
hooks.signedOut = () => { if (S.me) { leave(); toast("로그인이 풀렸어요. 다시 들어와 주세요."); } };
// Only the version without a server asks for this: another game was loaded underneath.
hooks.restart = () => { forget(); seen = told = 0; boot(); };
addEventListener("offline", () => setOffline(true));
addEventListener("online", () => { if (S.me) sync(); });
addEventListener("hashchange", route);
onChange(what => {
  if (!S.me) return;
  if (view) view.update(what);
  if (what === "sync") drawTabs();
  if (what === "idle" && S.stale) sync();
});

setInterval(() => {
  const el = $("fever-left"), left = feverLeft();
  if (el && left > 0) el.textContent = clock(left);
  else if (el) { el.parentNode.remove(); sync(); }
}, 1000);

boot();
register();
