import { get, hooks } from "./api.js";
import { icon } from "./art/icons.js";
import { ago, clock, josa, won } from "./fmt.js";
import { register } from "./pwa.js";
import { S, apply, emit, feverLeft, now, onChange, reset, ticket } from "./state.js";
import { failed, h, modal, num, toast } from "./ui.js";
import { battle } from "./screens/battle.js";
import { codex } from "./screens/codex.js";
import { gate } from "./screens/gate.js";
import { home } from "./screens/home.js";
import { more } from "./screens/more.js";
import { ranking } from "./screens/ranking.js";

const $ = id => document.getElementById(id);
const TABS = [["home", "대장간", "forge"], ["battle", "배틀", "battle"], ["codex", "도감", "codex"], ["ranking", "랭킹", "rank"], ["more", "더보기", "more"]];
const SCREENS = { home, battle, codex, ranking, more };
let view = null, seen = 0;

// --- frame ----------------------------------------------------------------------------
function drawTop() {
  if (!S.me) return;
  const left = feverLeft();
  $("top").replaceChildren(h("div", { class: "purse" }, num(S.me.gold, { suffix: " 골드" }), num(S.me.shards, { prefix: "별조각 " })),
    left > 0 ? h("div", { class: "fever" }, h("span", { text: "피버! 성공 확률 1.5배" }), h("span", { id: "fever-left", text: clock(left) })) : "");
}
function drawNet() {
  const n = $("net");
  n.hidden = !(S.offline || S.waiting);
  n.textContent = S.waiting ? "연결 확인 중" : "인터넷이 끊겼어요. 연결되면 자동으로 이어져요.";
  document.body.classList.toggle("offline", S.offline);
}
function setOffline(v) { if (S.offline !== v) { S.offline = v; drawNet(); emit("net"); if (!v) sync(); } }

function route() {
  if (!S.me) return;
  const [tab, page, arg] = (location.hash.slice(1) || "home").split("/"), name = SCREENS[tab] ? tab : "home";
  if (view) view.close();
  $("tabs").replaceChildren(...TABS.map(([k, t, i]) => h("a", { href: `#${k}`, "aria-current": k === name ? "page" : null }, icon(i, k === name ? "#ff7a2f" : "#cfc5e6"), t)));
  const root = $("screen");
  root.replaceChildren();
  view = SCREENS[name](root, page, arg);
  scrollTo(0, 0);
}

// --- sync --------------------------------------------------------------------------------
let timer = 0, touched = Date.now(), syncing = false;
for (const e of ["pointerdown", "keydown", "scroll"]) addEventListener(e, () => { const idle = Date.now() - touched > 120000; touched = Date.now(); if (idle) sync(); }, { passive: true });

export async function sync() {
  clearTimeout(timer);
  if (!S.me || document.hidden) return;
  if (!S.busy && !syncing) {
    syncing = true;
    const no = ticket();
    try {
      const data = await get(`/sync?after=${S.last}${seen ? `&seen=${seen}` : ""}`);
      if (!S.busy && apply(data, no)) { emit("sync"); told(false); }
    } catch { /* the offline banner already says it */ }
    syncing = false;
  }
  clearTimeout(timer);
  timer = setTimeout(sync, S.offline ? 5000 : Date.now() - touched > 120000 ? 20000 : 5000);
}
document.addEventListener("visibilitychange", () => { if (document.hidden) clearTimeout(timer); else sync(); });

// Battles that happened to this player.
function told(first) {
  const fresh = S.notices.filter(n => n.id > seen);
  if (!fresh.length) return;
  const words = n => `${josa(n.challenger, "이/가")} 도전해서 ${n.won ? `내가 이겼어요. ${won(n.reward)} 골드` : "졌어요. 검은 그대로예요"}`;
  if (first) {
    const wins = fresh.filter(n => n.won), gold = wins.reduce((a, n) => a + n.reward, 0);
    modal(close => h("div", { class: "in" }, h("h2", { text: "자리를 비운 사이" }), h("p", { text: `도전 ${fresh.length}번, ${wins.length}번 이기고 ${won(gold)} 골드를 벌었어요.` }),
      h("ul", { class: "feed", style: { margin: "8px -16px 12px" } }, fresh.slice(0, 8).map(n => h("li", { class: n.won ? "good" : "lost" }, h("span", { class: "mark", text: n.won ? "승리" : "패배" }), h("span", { text: words(n) }), h("time", { text: ago(n.at, now()) })))),
      h("button", { type: "button", class: "btn hot wide", onclick: () => close() }, "확인")), { label: "자리를 비운 사이" });
  } else fresh.slice(0, 2).forEach(n => toast(words(n), 4500));
  seen = Math.max(seen, ...fresh.map(n => n.id));
}

// --- start ----------------------------------------------------------------------------------
function enter(data) {
  reset();
  apply(data, ticket());
  document.body.classList.remove("guest");
  $("top").hidden = $("tabs").hidden = false;
  drawTop(); route(); told(true);
  timer = setTimeout(sync, 5000);
}
function leave() {
  if (view) view.close();
  reset(); clearTimeout(timer); seen = 0;
  document.body.classList.add("guest");
  $("top").hidden = $("tabs").hidden = true;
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
addEventListener("offline", () => setOffline(true));
addEventListener("online", () => { if (S.me) sync(); });
addEventListener("hashchange", route);
onChange(what => { if (what === "me" || what === "sync") drawTop(); if (view && S.me) view.update(what); });

setInterval(() => {
  const el = $("fever-left"), left = feverLeft();
  if (el && left > 0) el.textContent = clock(left);
  else if (el) { el.parentNode.remove(); sync(); }
}, 1000);

boot();
register();
