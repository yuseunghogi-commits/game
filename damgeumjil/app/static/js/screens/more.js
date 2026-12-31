import { SOLO, get } from "../api.js";
import { exact, pct, stageOf, won } from "../fmt.js";
import { S } from "../state.js";
import { BADGES } from "../text.js";
import { line } from "../art/line.js";
import { empty, face, h, head, load, num, page, showSword, sword } from "../ui.js";
import { duel } from "./room.js";
import { settings } from "./settings.js";

const noop = { update() {}, close() {} };

const LIST = [["#more-odds", "odds", "확률표"], ["#more-hall", "hall", "명예의 전당"], ["#ranking", "ranking", "랭킹"], ["#codex", "codex", "도감"], ["#room", "chats", "대장간"], ["#friends", "friends", "친구"], ["#more-settings", "gear", "설정"]].filter(x => !SOLO || x[1] !== "hall");

function menu(root) {
  const purse = h("div", { class: "wallet" });
  const update = () => purse.replaceChildren(h("p", { text: `시즌 ${S.me.season} 지갑` }), h("div", null, num(S.me.gold, { suffix: " 골드" }), num(S.me.shards, { prefix: "별조각 " })));
  update();
  root.append(head("더보기"), h("ul", { class: "rows mine" }, h("li", null, h("a", { class: "item", href: `#more-player-${S.me.id}` }, face(S.me.active, 60), h("div", null, h("b", { text: S.me.name }), h("small", { text: `+${S.me.active.level} ${S.me.active.name}` }))))),
    purse, h("ul", { class: "grid" }, LIST.map(([href, i, t]) => h("li", null, h("a", { href }, line(i, 28), t)))));
  return { update, close() {} };
}

function player(root, id) {
  const box = h("div");
  root.append(page("프로필"), box);
  load(box, () => get(`/players/${id}`), ({ player: p }) => {
    const slot = (s, t) => s ? h("button", { type: "button", data: { stage: stageOf(s.level) }, onclick: () => showSword(s) }, t, sword(s, 170, { h: 118 }), h("b", { text: `+${s.level} ${s.name}` })) : h("div", { class: "none", text: `${t} 없음` });
    const got = new Set(p.badges.map(b => b.badge));
    return [h("section", { class: "cover", data: { stage: stageOf(p.active.level) } }, face(p.active, 96), h("h2", { text: p.name }), h("p", { text: `+${p.active.level} ${p.active.name}` }),
      h("div", { class: "doing" }, p.is_me ? h("a", { href: "#room" }, line("chats"), "대장간 가기") : [h("a", { href: "#room" }, line("chats"), "채팅하기"), h("button", { type: "button", id: "duel", onclick: () => duel(p.id) }, line("fight"), "도전하기")])),
      h("div", { class: "duo" }, slot(p.active, "들고 있는 검"), slot(p.stored, "보관한 검")),
      h("div", { class: "facts" },
        p.gold !== undefined && h("div", null, "골드", num(p.gold)), p.shards !== undefined && h("div", null, "별조각", num(p.shards)),
        h("div", null, "최고 기록", h("strong", { text: p.best ? `+${p.best.level}` : "없음" }), p.best && h("span", { text: p.best.name })), h("div", null, "배틀", h("strong", { text: `${p.wins}승 ${p.losses}패` })),
        h("div", null, "도감", h("strong", { text: `${exact(p.codex_cells)}칸` })), h("div", null, "배지", h("strong", { text: `${got.size}/${Object.keys(BADGES).length}개` }))),
      h("h2", { class: "part", text: "배지" }), h("ul", { class: "badges" }, Object.entries(BADGES).map(([k, [t, d]]) => h("li", { class: got.has(k) ? "" : "no" }, h("b", { text: got.has(k) ? `★ ${t}` : `${t} (아직)` }), d)))];
  });
  return noop;
}

function odds(root) {
  const box = h("div");
  root.append(page("확률표"), box);
  load(box, () => get("/odds"), d => {
    let kind = d.fever ? "fever" : "live";
    const seg = h("div", { class: "seg" }), body = h("tbody");
    const show = () => {
      seg.replaceChildren(...[["live", "평소"], ["fever", "피버 때"]].map(([k, t]) => h("button", { type: "button", "aria-pressed": String(k === kind), onclick: () => { kind = k; show(); } }, t)));
      body.replaceChildren(...d.table.map(r => h("tr", { class: r.from === d.level ? "now" : "" }, h("th", { scope: "row", text: `+${r.to}` }), h("td", { class: "s", text: pct(r[kind].success) }), h("td", { text: pct(r[kind].keep) }), h("td", { class: "d", text: pct(r[kind].destroy) }), h("td", { text: won(r.cost) }), h("td", { text: won(d.hidden ? r.sell_hidden : r.sell) }))));
    };
    show();
    return [h("p", { style: { padding: "0 16px 12px" }, text: "이 방은 성공 확률이 언제나 원래의 2배예요. 피버 때는 1.5배가 더 붙어요. 파괴 확률은 변하지 않아요." }), seg,
      h("div", { class: "scroll", tabindex: "0", role: "region", "aria-label": "강화 확률표" }, h("table", null, h("thead", null, h("tr", null, ["목표", "성공", "유지", "파괴", "비용", "판매가"].map(t => h("th", { scope: "col", text: t })))), body)),
      h("p", { class: "soft", style: { padding: "0 16px 8px" }, text: `색칠된 줄이 지금 내 검의 다음 강화예요. 판매가는 그 단계에 도착한 ${d.hidden ? "숨은 검" : "검"}의 값이고, 팔 때마다 10%까지 오르내려요.` }),
      h("h2", { class: "part", text: "합성 성공 확률" }), h("p", { style: { padding: "0 16px 8px" }, text: "+20 검에 보관함의 재료 검을 더해요. 재료 검은 실패해도 사라져요." }),
      h("div", { class: "scroll" }, h("table", null, h("thead", null, h("tr", null, h("th", { scope: "col", text: "재료 검" }), h("th", { scope: "col", text: "성공" }))), h("tbody", null, d.fusion.map(f => h("tr", null, h("td", { text: `+${f.material}` }), h("td", { text: pct(f.percent) }))))))];
  });
  return noop;
}

function hall(root) {
  const box = h("div");
  root.append(page("명예의 전당"), box);
  load(box, () => get("/hall"), d => {
    if (!d.hall.length) return empty("첫 시즌이 진행 중이에요. 관리자가 새 시즌을 열면 지금 기록이 여기에 남아요.");
    const by = new Map(); for (const r of d.hall) by.set(r.season, [...(by.get(r.season) || []), r]);
    return [...by].flatMap(([s, rows]) => [h("h2", { class: "part", text: `시즌 ${s}` }), h("ol", { class: "rows" }, rows.map(r => h("li", null, h("div", { class: "item" }, h("span", { class: "big", text: `+${r.best_level}` }), h("div", null, h("b", { text: r.name }), h("small", { text: r.best_name || "기록 없음" })), h("div", { class: "end", text: `${r.wins}승 · 도감 ${exact(r.codex_cells)}` })))))]);
  });
  return noop;
}

const PAGES = { player, odds, hall, settings };
export function more(root, page, arg) { return (PAGES[page] || menu)(root, arg); }
