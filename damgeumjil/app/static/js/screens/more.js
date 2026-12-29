import { act } from "../actions.js";
import { get, post } from "../api.js";
import { exact, pct, stageOf, won } from "../fmt.js";
import { installGuide } from "../pwa.js";
import { play } from "../sound.js";
import { S, now, prefs } from "../state.js";
import { BADGES } from "../text.js";
import { line } from "../art/line.js";
import { ask, empty, face, h, head, load, modal, net, num, page, showSword, sword, toast } from "../ui.js";
import { duel } from "./room.js";

const noop = { update() {}, close() {} };

const LIST = [["#more/odds", "odds", "확률표"], ["#more/hall", "hall", "명예의 전당"], ["#ranking", "ranking", "랭킹"], ["#codex", "codex", "도감"], ["#room", "chats", "대장간"], ["#friends", "friends", "친구"], ["#more/settings", "gear", "설정"]];

function menu(root) {
  const purse = h("div", { class: "wallet" });
  const update = () => purse.replaceChildren(h("p", { text: `시즌 ${S.me.season} 지갑` }), h("div", null, num(S.me.gold, { suffix: " 골드" }), num(S.me.shards, { prefix: "별조각 " })));
  update();
  root.append(head("더보기"), h("ul", { class: "rows mine" }, h("li", null, h("a", { class: "item", href: `#more/player/${S.me.id}` }, face(S.me.active, 60), h("div", null, h("b", { text: S.me.name }), h("small", { text: `+${S.me.active.level} ${S.me.active.name}` }))))),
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

function settings(root) {
  const toggle = (label, key) => { const b = h("button", { type: "button", class: "switch", role: "switch", "aria-checked": String(prefs[key]), onclick: () => { prefs[key] = !prefs[key]; b.setAttribute("aria-checked", String(prefs[key])); b.lastChild.textContent = prefs[key] ? "켜짐" : "꺼짐"; if (prefs[key]) play("coin"); } }, h("span", { text: label }), h("span", { text: prefs[key] ? "켜짐" : "꺼짐" })); return h("li", null, b); };
  // Everything here except the install guide talks to the server.
  const row = (label, sub, onclick, id) => h("li", null, h("button", { type: "button", class: "item", id, "aria-disabled": net() && id !== "install" ? "true" : null, onclick: () => net() && id !== "install" ? toast(net().message) : onclick() }, h("div", null, h("b", { text: label }), sub && h("small", { text: sub }))));
  const admin = h("div");
  root.append(page("설정"), h("ul", { class: "rows" }, toggle("소리", "sound"), "vibrate" in navigator ? toggle("진동", "vibrate") : null,
    row("홈 화면에 설치", "앱처럼 바로 열 수 있어요", installGuide, "install"),
    row("로그아웃", `지금 들어온 이름은 ${S.me.name}`, async () => { if (!await ask("로그아웃할까요?", h("p", { text: "다시 들어올 때 이름과 PIN이 필요해요." }), "로그아웃")) return; try { await post("/auth/logout"); location.hash = ""; location.reload(); } catch (e) { toast(e.message); } }, "logout")), admin);

  const prompt = (title, label, attrs, yes, note) => modal(close => h("form", { class: "in", onsubmit: e => { e.preventDefault(); close(new FormData(e.target).get("v")); } }, h("h2", { text: title }), note && h("p", { text: note }), h("label", null, label, h("input", { name: "v", required: true, autocomplete: "off", ...attrs })), h("div", { class: "two" }, h("button", { type: "button", class: "btn", onclick: () => close(null) }, "그만두기"), h("button", { class: "btn hot", type: "submit" }, yes))), { label: title });

  function drawAdmin() {
    if (!S.me.is_admin) {
      admin.replaceChildren(h("ul", { class: "rows" }, row("관리자 되기", "서버를 만든 사람만 쓰는 코드가 필요해요", async () => { const code = await prompt("관리자 코드", "코드", { type: "password" }, "확인"); if (code && await act("/admin/unlock", { code })) { toast("관리자가 됐어요."); drawAdmin(); } }, "admin-unlock")));
      return;
    }
    admin.replaceChildren(h("h2", { class: "part", text: "관리자" }), h("p", { class: "soft", style: { padding: "0 16px 10px" }, text: "여기서 한 일은 모두 단톡방에 올라가요. 골드, 단계, 확률은 바꿀 수 없어요." }), h("ul", { class: "rows" },
      row("친구 PIN 초기화", "새 PIN을 정하면 그 친구의 기기는 모두 로그아웃돼요", resetPin, "admin-pin"),
      row("피버 켜기", "10분 동안 모두의 성공 확률이 1.5배", async () => { if (await ask("피버를 켤까요?", h("p", { text: "단톡방에 관리자 이름이 함께 올라가요." }), "켜기")) if (await act("/admin/fever")) { play("fever"); toast("피버를 켰어요."); } }, "admin-fever"),
      row("백업 내려받기", "데이터베이스 파일을 저장해요", backup, "admin-backup"),
      row("새 시즌 시작", `지금은 시즌 ${S.me.season}이에요`, season, "admin-season")));
  }
  async function resetPin() {
    let list; try { list = (await get("/players")).players; } catch (e) { return toast(e.message); }
    const who = await modal(close => h("div", { class: "in" }, h("h2", { text: "누구의 PIN인가요?" }), h("ul", { class: "rows" }, list.map(p => h("li", null, h("button", { type: "button", class: "item", onclick: () => close(p) }, h("b", { text: p.name }))))), h("button", { type: "button", class: "btn wide", style: { marginTop: "12px" }, onclick: () => close(null) }, "그만두기")), { label: "PIN 초기화할 친구" });
    if (!who) return;
    const pin = await prompt(`${who.name}의 새 PIN`, "숫자 6자리", { inputmode: "numeric", pattern: "[0-9]{6}", maxlength: 6 }, "바꾸기", "바꾼 PIN은 친구에게 직접 알려 주세요.");
    if (pin && await act("/admin/reset-pin", { player_id: who.id, pin })) toast(`${who.name}의 PIN을 바꿨어요.`);
  }
  async function backup() {
    const blob = await act("/admin/backup", null, { raw: true });
    if (!blob) return;
    const a = h("a", { href: URL.createObjectURL(blob), download: `forge-backup-${new Date(now() * 1000).toISOString().slice(0, 10)}.db` });
    a.click(); setTimeout(() => URL.revokeObjectURL(a.href), 5000); toast("백업 파일을 저장했어요.");
  }
  async function season() {
    const v = await prompt("새 시즌 시작", `확인을 위해 지금 시즌 번호 ${S.me.season}을 입력해 주세요`, { inputmode: "numeric", pattern: "[0-9]+" }, "시작하기", "모두의 골드, 별조각, 검, 전적이 처음으로 돌아가요. 계정, 도감, 배지는 남고 이번 기록은 명예의 전당에 올라가요. 먼저 백업을 만들어요.");
    if (v !== null && await act("/admin/season", { season: Number(v) })) { toast(`시즌 ${S.me.season}이 시작됐어요.`); drawAdmin(); }
  }
  drawAdmin();
  return { close() {}, update(what) { if (what === "net") { root.replaceChildren(); settings(root); } } };
}

const PAGES = { player, odds, hall, settings };
export function more(root, page, arg) { return (PAGES[page] || menu)(root, arg); }
