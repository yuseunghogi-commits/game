// Turns room events and this player's own results into chat messages.
// Small results never reach the shared feed, so they are kept on this phone only.
import { josa, won } from "./fmt.js";
import { S } from "./state.js";
import { BADGES } from "./text.js";

const KEEP = 40, ACTIONS = new Set(["success", "destroy", "hidden", "sell", "battle", "fusion_success", "fusion_fail"]);
let log = [], where = null;

const place = () => `talk:${S.me.id}:${S.me.season}`;
export function entries() {
  if (where !== place()) {
    where = place();
    try { log = JSON.parse(localStorage.getItem(where)) || []; } catch { log = []; }
  }
  return log;
}
const slim = s => s && { family: s.family, level: s.level, name: s.name, hidden: s.hidden, month: s.month, art: s.art, title: s.title, group: s.group, story: s.story };

export function keep(entry) {
  entries().push(entry);
  log = log.slice(-KEEP);
  const saved = log.filter(e => !e.temp).map(e => ({ ...e, sword: slim(e.sword), old: slim(e.old), foe: e.foe && { name: e.foe.name, sword: slim(e.foe.sword) } }));
  try { localStorage.setItem(where, JSON.stringify(saved)); } catch { /* full or private: the room still works */ }
}
// A place after everything that is on the screen now.
export const after = () => Math.max(S.last, ...S.events.slice(-1).map(e => e.id), ...entries().slice(-1).map(e => e.ord - 0.5)) + 0.5;
export const purge = type => { log = entries().filter(e => e.type !== type); };
export const forget = () => { where = null; log = []; };

const command = e => ({ success: e.advanced ? "상급강화" : "강화", destroy: "강화", sell: "판매", battle: `배틀 ${e.opponent}`, fusion_success: "합성", fusion_fail: "합성" })[e.kind];

function story(e) {
  const who = e.name, me = josa(who, "이/가"), it = `+${e.level} ${e.sword}`;
  switch (e.kind) {
    case "success": return ["good", e.advanced ? "상급강화 성공" : "강화 성공", `${me} ${josa(it, "을/를")} 만들었어요.`];
    case "destroy": return ["bad", "파괴", `${who}의 ${josa(it, "이/가")} 부서졌어요.`];
    case "hidden": return ["warm", "숨은 검", `${who}의 숨은 검이 ${it}까지 자랐어요.`];
    case "sell": return ["", "판매", `${me} ${josa(it, "을/를")} ${won(e.price)} 골드에 팔았어요.`];
    case "fusion_success": return ["warm", "합성 성공", `${me} ${josa(it, "을/를")} 깨웠어요!`];
    case "fusion_fail": return ["bad", "합성 실패", `${who}의 +${e.material} 재료 검이 사라졌어요. +20 검은 그대로예요.`];
    case "battle": return [e.won ? "good" : "", `${e.won ? who : e.opponent} 승리`, `+${e.my_level} ${me} +${e.foe_level} ${e.opponent}에게 도전해 ${e.won ? (e.upset ? "뒤집기로 이겼어요!" : "이겼어요.") : "졌어요."} ${e.won ? who : e.opponent}에게 ${won(e.reward)} 골드!`];
  }
}
export function notice(e) {
  const me = josa(e.name || "대장간", "이/가");
  if (e.kind === "join") return `${me} 들어왔어요.`;
  if (e.kind === "badge") return `${me} '${(BADGES[e.badge] || [e.badge])[0]}' 배지를 받았어요.`;
  if (e.kind === "admin") return { unlock: `${me} 관리자가 됐어요.`, reset_pin: `관리자 ${me} ${e.target}의 PIN을 초기화했어요.`, fever: `관리자 ${me} 피버를 ${e.minutes}분 켰어요.`, backup: `관리자 ${me} 백업을 내려받았어요.`, season: `관리자 ${me} 시즌 ${josa(String(e.season), "을/를")} 시작했어요.` }[e.action];
  return "";
}

// One line for the chat list and the "new message" bar.
export function preview(e) {
  if (e.kind === "chat") return e.text.replace(/\s+/g, " ");
  if (e.kind === "fever") return "피버 시작! 모두의 성공 확률이 1.5배예요.";
  return ACTIONS.has(e.kind) ? story(e)[2] : notice(e);
}

// Message: { key, ord, at, who: "me" | "host" | "system" | member id, name, seen: event id or 0, body }
export function messages(pending) {
  const mine = entries(), told = new Set(mine.flatMap(e => e.ids || [])), out = [];
  for (const e of S.events) {
    const me = e.player_id === S.me.id, at = { ord: e.id, at: e.at, seen: e.id, author: e.player_id };
    if (e.kind === "chat") out.push({ ...at, key: `e${e.id}`, who: me ? "me" : e.player_id, name: e.name, body: { type: "text", text: e.text } });
    else if (e.kind === "fever") out.push({ ...at, key: `e${e.id}`, who: "host", body: { type: "text", text: `${e.name}의 부서진 검에서 불이 옮겨 붙었어요!\n${e.minutes}분 동안 모두의 성공 확률이 1.5배예요.` } });
    else if (ACTIONS.has(e.kind)) {
      if (me && told.has(e.id)) continue;
      const cmd = command(e), [cls, title, text] = story(e);
      if (cmd) out.push({ ...at, key: `e${e.id}c`, who: me ? "me" : e.player_id, name: e.name, body: { type: "text", text: cmd } });
      out.push({ ...at, key: `e${e.id}`, who: "host", body: { type: "mini", cls, title, text, card: e.card, pair: e.my_card && [e.my_card, e.foe_card] } });
    } else out.push({ ...at, key: `e${e.id}`, who: "system", body: { type: "text", text: notice(e) } });
  }
  for (const e of [...mine, ...pending]) {
    const at = { ord: e.ord, at: e.at, seen: Math.max(0, ...(e.ids || [])), author: S.me.id };
    if (e.cmd) out.push({ ...at, key: `${e.key}c`, who: "me", body: { type: "text", text: e.cmd, state: e.state, entry: e } });
    if (e.type) out.push({ ...at, seen: 0, key: e.key, who: "host", body: e });
  }
  return out.map((m, i) => [m, i]).sort(([a, i], [b, j]) => a.ord - b.ord || i - j).map(([m]) => m);
}
