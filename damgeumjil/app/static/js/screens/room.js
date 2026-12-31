// The forge as a group chat. Commands go out as yellow bubbles, the host answers with cards.
import { act, noSkip, waitOrSkip } from "../actions.js";
import { NetError, SOLO, get, post, uuid } from "../api.js";
import { Stage } from "../art/effects.js";
import { host } from "../art/icons.js";
import { line } from "../art/line.js";
import { clock, dayOf, josa, pct, pieces, stageOf, timeOf, won } from "../fmt.js";
import { after, entries, keep, messages, preview, purge } from "../log.js";
import { play } from "../sound.js";
import { S, addEvents, calm, emit, feverLeft, now } from "../state.js";
import { announce, ask, button, face, h, modal, net, num, showSword, sword, toast } from "../ui.js";

const swingTime = lv => lv >= 17 ? 1500 : lv >= 10 ? 1000 : 600;
const beats = () => { play("hammer"); const id = setInterval(() => play("hammer"), 340); return () => clearInterval(id); };
const HELP = "이렇게 보내면 제가 알아들어요.\n강화 · 상급강화 · 합성\n판매 · 교체 · 내 검\n배틀 · 배틀 (친구 이름)\n출석 · 선물 · 확률 · 랭킹\n" + (SOLO ? "다른 말은 채팅으로 남아요." : "다른 말은 친구들에게 그대로 전해져요.");
const WORDS = { 강화: "enhance", 판매: "sell", 팔기: "sell", 상급강화: "advanced", 상강: "advanced", 교체: "swap", 합성: "fusion", 배틀: "battle", 대결: "battle", 출석: "attend", 선물: "gift", 내검: "mine", 프로필: "mine", 확률: "odds", 랭킹: "ranking", 도감: "codex", 도움말: "help", 명령어: "help" };

let wanted = null;                                     // a duel asked for from another screen
export const duel = id => { wanted = id; location.hash = "room"; };

export function room(root) {
  const nodes = new Map(), pending = [];
  let stage = null, stageKey = null, tray = false, low = true, newest = S.last;
  const unreadFrom = S.read && S.events.find(e => e.id > S.read && e.player_id !== S.me.id);
  const mark = unreadFrom ? unreadFrom.id : 0;

  // --- frame ---
  const count = h("span", { class: "count" }), pin = h("section", { class: "pin", "aria-label": "내 검과 다음 강화" });
  const list = h("ul", { class: "msgs" }), talk = h("div", { class: "talk", tabindex: "0", role: "log", "aria-live": "off", "aria-label": "대화 내용" }, list);
  const peek = h("button", { type: "button", class: "peek", hidden: true, onclick: () => bottom(true) });
  const main = h("button", { type: "button", class: "chip main", id: "enhance", onclick: () => run(main.id) }), chips = h("div", { class: "chips" });
  const input = h("textarea", { rows: 1, maxlength: 300, "aria-label": "메시지 입력", placeholder: "메시지 입력", enterkeyhint: "send" });
  const go = h("button", { type: "button", class: "round send", "aria-label": "보내기", hidden: true, onclick: () => submit() }, line("send", 22));
  const more = h("button", { type: "button", class: "round", "aria-label": "메뉴 펼치기", "aria-expanded": "false", onclick: () => openTray(!tray) }, line("plus"));
  const form = h("div", { class: "say" }, more, input, go), grid = h("div", { class: "tray", hidden: true });
  const box = h("section", { class: "room" },
    h("header", { class: "bar" }, h("a", { class: "round", href: "#chats", "aria-label": "채팅 목록으로" }, line("back")), h("h1", null, "대장간 ", count), h("button", { type: "button", class: "round", "aria-label": "채팅방 서랍", onclick: drawer }, line("menu"))),
    pin, talk, peek, h("div", { class: "quick" }, main, chips), form, grid);
  root.append(box);

  // The on-screen keyboard must not cover the input.
  const vv = window.visualViewport;
  const fit = () => { box.classList.toggle("typing", document.activeElement === input && innerHeight > 0 && (vv ? vv.height : innerHeight) < 480); box.style.height = vv ? `${Math.round(vv.height)}px` : ""; box.style.top = vv ? `${Math.round(vv.offsetTop)}px` : ""; if (low) bottom(); };
  if (vv) { vv.addEventListener("resize", fit); vv.addEventListener("scroll", fit); }

  const atBottom = () => talk.scrollHeight - talk.scrollTop - talk.clientHeight < 90;
  function bottom(smooth) { peek.hidden = true; talk.scrollTo({ top: talk.scrollHeight, behavior: smooth && !calm() ? "smooth" : "instant" }); }
  talk.addEventListener("scroll", () => { low = atBottom(); if (low) peek.hidden = true; }, { passive: true });

  // --- pinned notice: what the next attempt needs ---
  function drawPin() {
    const { active: a, next, gold, shards } = S.me, o = next.odds, left = feverLeft();
    const odds = o ? h("div", { class: "next" }, bar(o), key(o)) : h("p", { class: "next", text: a.level === 21 ? "열두 달 무기예요. 더 오를 곳이 없어요." : S.me.stored && next.fusion.rate ? `보관함의 +${S.me.stored.level} 검을 재료로 +21에 도전해요. 재료 검은 실패해도 사라져요.` : `+21에 도전하려면 +${next.fusion.min_material} 이상 재료 검을 보관함에 넣어 주세요.` });
    pin.replaceChildren(...[
      left > 0 && h("div", { class: "fever" }, h("span", { text: "피버! 모두의 성공 확률 1.5배" }), h("span", { id: "fever-left", text: clock(left) })),
      h("div", { class: "own" }, h("button", { type: "button", class: "who", "aria-label": `+${a.level} ${a.name} 자세히 보기`, onclick: () => showSword(a) }, face(a, 40), h("b", null, h("span", { class: "lv", text: `+${a.level}` }), " ", h("span", { class: "nm", text: a.name }))),
        h("div", { class: "purse" }, num(gold, { suffix: " 골드" }), num(shards, { prefix: "별조각 " }))),
      odds].filter(Boolean));
  }
  const bar = o => { const b = h("div", { class: "odds", role: "img", "aria-label": `성공 ${pct(o.success)}, 유지 ${pct(o.keep)}, 파괴 ${pct(o.destroy)}` }); for (const [k, v] of [["s", o.success], ["k", o.keep], ["d", o.destroy]]) if (v) b.append(h("i", { class: k, style: { width: `${v}%` } })); return b; };
  const key = o => h("div", { class: "odds-key" }, h("span", { class: "s" }, "성공 ", h("b", { text: pct(o.success) })), h("span", { class: "k" }, "유지 ", h("b", { text: pct(o.keep) })), h("span", { class: "d" }, "파괴 ", h("b", { text: pct(o.destroy) })));

  // --- quick replies ---
  function drawChips() {
    const { next, active, stored, daily: d } = S.me, no = next.blocked, max = active.level === 20;
    main.id = max ? "fusion" : "enhance";
    main.replaceChildren(max ? "합성" : "강화", h("small", { text: max ? (next.fusion.rate ? `성공 ${pct(next.fusion.rate)}` : "재료 필요") : next.cost ? `${won(next.cost)} 골드` : "최고 단계" }));
    if (net() || no[main.id]) main.setAttribute("aria-disabled", "true"); else main.removeAttribute("aria-disabled");
    const chip = (id, label, sub) => { const b = button(label, { id, cls: "chip", sub, blocked: net() || no[id], onclick: () => run(id) }); b.classList.remove("btn"); return b; };
    const was = chips.scrollLeft;
    chips.replaceChildren(...[!d.attended && chip("attend", "출석", won(d.attend_gold)), !d.gifted && chip("gift", "선물", pieces(d.gift_shards)),
      chip("sell", "판매", next.sell_max ? won(Math.round((next.sell_min + next.sell_max) / 2)) : "+1부터"), chip("battle", "배틀", `${d.battles_left}번 남음`),
      chip("advanced", "상급강화", next.advanced_cost ? `별조각 ${won(next.advanced_cost)}` : "+14까지"), chip("swap", "교체", stored ? `보관 +${stored.level}` : "빈 보관함")].filter(Boolean));
    chips.scrollLeft = was;
    go.toggleAttribute("disabled", S.offline);
  }

  function openTray(on) {
    tray = on; grid.hidden = !on; more.setAttribute("aria-expanded", String(on)); more.classList.toggle("open", on);
    if (!on) return;
    const items = [["advanced", "상급강화", "up"], ["swap", "교체", "swap"], ["fusion", "합성", "fuse"], ["battle", "배틀", "fight"], ["mine", "내 검", "sword"], ["odds", "확률", "odds"], ["ranking", "랭킹", "ranking"], ["help", "도움말", "help"]];
    grid.replaceChildren(...items.map(([id, t, i]) => h("button", { type: "button", data: { do: id }, onclick: () => { openTray(false); run(id); } }, h("span", null, line(i)), t)));
    input.blur(); bottom();
  }

  function drawer() {
    const link = (href, icon, text) => h("li", null, h("a", { class: "item", href, onclick: e => e.target.closest("dialog").querySelector(".shut").click() }, line(icon), h("b", { text })));
    modal(close => h("div", { class: "in" }, h("header", null, h("h2", { text: "대장간" }), h("button", { type: "button", class: "round shut", "aria-label": "닫기", onclick: () => close() }, line("close"))),
      h("ul", { class: "rows" }, link("#codex", "codex", "도감"), link("#ranking", "ranking", "랭킹"), link("#more-odds", "odds", "확률표"), SOLO ? null : link("#more-hall", "hall", "명예의 전당"), link("#more-settings", "gear", "설정")),
      h("h3", { text: `대화상대 ${S.members.length}` }), h("ul", { class: "rows" }, S.members.map(m => h("li", null, h("a", { class: "item", href: `#more-player-${m.id}`, onclick: () => close() }, face(m.sword, 40), h("b", null, m.id === S.me.id && h("span", { class: "metag", text: "나" }), m.name), h("span", { class: "end", text: `+${m.sword.level}` })))))), { cls: "drawer", label: "채팅방 서랍" });
  }

  // --- messages ---
  const picture = m => {
    if (m.who === "host") return h("span", { class: "face host", "aria-hidden": "true" }, host(40, { head: true }));
    const member = S.members.find(x => x.id === m.who);
    return member ? h("button", { type: "button", "aria-label": `${m.name} 프로필`, onclick: () => { location.hash = `more-player-${m.who}`; } }, face(member.sword, 40)) : h("span", { class: "face", style: { width: "40px", height: "40px" } });
  };

  function body(m) {
    const b = m.body;
    if (b.type === "text") return h("div", { class: "bubble", text: b.text });
    if (b.type === "mini") return h("div", { class: `bubble mini ${b.cls}` }, b.pair ? h("div", { class: "pair" }, sword(b.pair[0], 48), sword(b.pair[1], 48)) : b.card && sword(b.card, 48), h("div", null, h("b", { class: "tag", text: b.title }), h("p", { text: b.text })));
    if (b.type === "foes") return foes(b);
    if (b.type === "fight") return versus(b);
    if (b.type === "note") return h("div", { class: "bubble" }, h("p", { text: b.text }), b.href && h("a", { class: "btn wide", href: b.href }, b.link));
    return card(b, m.key);
  }

  // The big picture card. Only the newest one is alive; older ones keep their last frame.
  const room = () => [innerWidth < 360 ? 208 : 240, innerHeight < 620 ? 112 : 184];
  function card(b, id) {
    const canvas = h("canvas", { "aria-hidden": "true" }), hid = h("span", { class: "hid", text: "숨은 검" }), lv = h("span", { class: "lv", text: `+${b.sword.level}` });
    const art = h("button", { type: "button", class: "art", "aria-label": `+${b.sword.level} ${b.sword.name} 자세히 보기`, data: { stage: stageOf(b.sword.level) }, onclick: () => showSword(b.sword) }, canvas, hid, lv);
    const tag = h("b", { class: "tag" }), name = h("p", { class: "nm" }), text = h("p", { class: "soft" });
    const el = h("div", { class: "card" }, art, h("div", { class: "txt" }, tag, name, text));
    el.set = x => {
      art.dataset.stage = stageOf(x.sword.level); hid.hidden = !x.sword.hidden; lv.textContent = `+${x.sword.level}`;
      el.className = `card ${x.cls || ""}`; tag.textContent = x.title; name.textContent = x.sword.name; text.textContent = x.text || "";
      art.setAttribute("aria-label", `+${x.sword.level} ${x.sword.name} 자세히 보기`);
    };
    el.set(b);
    el.stage = new Stage(canvas);
    el.stage.fit(...room());
    el.stage.show(b.sword);
    if (id === stageKey || b.live) alive(el.stage, id);
    return el;
  }
  function alive(s, id) { if (stage && stage !== s) { stage.stop(); stage.clear(); } stage = s; stageKey = id; s.start(); }

  function versus(b) {
    const side = (cls, s, name) => h("div", { class: `${cls} ${b.running ? "go" : ""}` }, sword(s, 104, { back: false }), h("b", { text: name }), h("span", { text: `+${s.level}` }));
    const ring = h("div", { class: "ring" }, side("a", b.sword, S.me.name), side("b", b.foe.sword, b.foe.name)), tag = h("b", { class: "tag" }), text = h("p", { class: "soft" });
    const el = h("div", { class: "card" }, ring, h("div", { class: "txt" }, tag, text));
    el.set = x => { el.className = `card ${x.cls || ""}`; tag.textContent = x.title; text.textContent = x.text; if (!x.running) { ring.children[0].classList.remove("go"); ring.children[1].classList.remove("go"); ring.children[x.won ? 1 : 0].classList.add("lost"); } };
    el.set(b);
    return el;
  }

  function foes(b) {
    const el = h("div", { class: "cards" });
    const auto = h("div", { class: "card foe" }, h("div", { class: "art q", "aria-hidden": "true" }, line("fight", 56)), h("div", { class: "txt" }, h("b", { text: "자동 매칭" }), h("p", { class: "soft", text: "단계가 비슷한 친구를 골라 드려요." })), button("도전", { id: "auto", cls: "wide", blocked: net() || S.me.next.blocked.battle, onclick: () => fight("auto") }));
    el.append(...[!b.only && auto, ...b.list.map(p => h("div", { class: "card foe", data: { foe: p.id } }, h("div", { class: "art", data: { stage: stageOf(p.sword.level) } }, sword(p.sword, 172, { h: 116 }), h("span", { class: "lv", text: `+${p.sword.level}` })),
      h("div", { class: "txt" }, h("b", { text: p.name }), h("p", { class: "soft", text: p.can_battle ? `승률 ${pct(p.win_rate)}` : p.sword.level ? "내 검이 +0이에요" : "+0 검이라 못 싸워요" }), h("p", { class: "soft", text: p.can_battle ? `이기면 약 ${won(p.reward)} 골드` : "강화한 뒤에 만나요" })),
      button("도전", { cls: "wide", blocked: net() || S.me.next.blocked.battle || (p.can_battle ? null : { message: p.sword.level ? "먼저 한 번 강화해 주세요." : "상대가 +0 검을 들고 있어요. 조금 뒤에 다시 도전해 주세요." }), onclick: () => challenge(p, b) })))].filter(Boolean));
    return el;
  }

  function shell(m) {
    if (m.who === "system") return h("li", { class: "sys" }, h("span", { text: m.body.text }));
    const li = h("li", { class: `msg ${m.who === "me" ? "me" : "them"}` });
    const side = h("span", { class: "side" }, h("span", { class: "n" }), h("time"));
    const b = body(m);
    if (m.who === "me") li.append(side, b);
    else li.append(h("div", { class: "pic" }), h("div", { class: "col" }, h("span", { class: "name", text: m.who === "host" ? "깍지" : m.name }), h("div", { class: "line" }, b, side)));
    li.body = b; li.side = side;
    return li;
  }
  function pill(id, cls, text) { let el = nodes.get(id); if (!el) nodes.set(id, el = h("li", { class: cls }, h("span", { text }))); return el; }

  function drawTalk({ force } = {}) {
    const stay = force || atBottom(), all = messages(pending).slice(-160), rows = [], used = new Set();
    const use = (id, el) => { used.add(id); rows.push(el); };
    let day = "", prev = null, marked = false;
    all.forEach((m, i) => {
      const d = dayOf(m.at), t = timeOf(m.at), next = all[i + 1];
      if (d !== day) { day = d; use(`d${d}`, pill(`d${d}`, "sys day", d)); prev = null; }
      if (mark && !marked && m.seen >= mark && m.who !== "me") { marked = true; use("mark", pill("mark", "mark", "여기까지 읽었어요")); prev = null; }
      let el = nodes.get(m.key);
      if (!el) nodes.set(m.key, el = shell(m));
      use(m.key, el);
      if (m.who === "system") { prev = null; return; }
      const first = !prev || prev.who !== m.who || prev.t !== t;
      const last = !next || next.who !== m.who || timeOf(next.at) !== t || dayOf(next.at) !== d;
      el.classList.toggle("first", first);
      if (m.who !== "me") {
        const pic = el.firstChild, look = first ? (m.who === "host" ? "host" : JSON.stringify((S.members.find(x => x.id === m.who) || {}).sword || 0).slice(0, 60)) : "";
        if (pic.dataset.look !== look) { pic.dataset.look = look; pic.replaceChildren(...(first ? [picture(m)] : [])); }
      }
      const [n, time] = el.side.children, left = m.seen ? S.members.filter(x => x.id !== m.author && x.read < m.seen).length : 0;
      n.textContent = left || ""; if (left) n.setAttribute("aria-label", `안 읽은 사람 ${left}명`); else n.removeAttribute("aria-label");
      time.textContent = m.body.state === "sending" ? "보내는 중" : last && m.at ? t : "";
      prev = { who: m.who, t };
      if (m.body.state === "failed" && !el.retry) { el.retry = h("button", { type: "button", class: "retry", onclick: () => deliver(m.body.entry) }, "다시 보내기"); el.side.before(el.retry); }
      if (m.body.state !== "failed" && el.retry) { el.retry.remove(); el.retry = null; }
    });
    for (const k of [...nodes.keys()]) if (!used.has(k)) nodes.delete(k);
    // Move only what changed, so that running animations and scroll stay untouched.
    rows.forEach((el, i) => { if (list.children[i] !== el) list.insertBefore(el, list.children[i] || null); });
    while (list.children.length > rows.length) list.lastChild.remove();
    if (stay) bottom();
  }

  // --- talking ---
  // A command and its answer. ord: Infinity keeps it last until the server has placed it.
  function begin(cmd, extra) { const e = { key: `a${uuid()}`, ord: Infinity, at: now(), cmd, ...extra }; pending.push(e); if (extra && extra.live) stageKey = e.key; drawTalk({ force: true }); return e; }
  function drop(e) { const i = pending.indexOf(e); if (i >= 0) pending.splice(i, 1); }
  function settle(e, data, patch) { drop(e); delete e.live; delete e.running; Object.assign(e, patch, { ord: data.event_ids.length ? Math.min(...data.event_ids) - 0.5 : data.last_event_id + 0.5, at: data.server_now, ids: data.event_ids }); keep(e); }
  function tell(patch, cmd) { keep({ key: `a${uuid()}`, ord: after(), at: now(), cmd, ...patch }); drawTalk({ force: true }); }
  const node = e => nodes.get(e.key) && nodes.get(e.key).body;
  const refuse = id => { const why = net() || S.me.next.blocked[id]; if (why) toast(why.message); return !!why; };

  const DO = { enhance, sell, advanced, swap, fusion, battle, attend: () => claim("attend", "출석"), gift: () => claim("gift", "선물"),
    mine: () => { const a = S.me.active; tell({ type: "card", temp: true, sword: a, title: "지금 들고 있는 검", text: `골드 ${won(S.me.gold)}, 별조각 ${pieces(S.me.shards)}. 배틀 ${S.me.wins}승 ${S.me.losses}패.` }, "내 검"); },
    odds: () => tell({ type: "note", temp: true, text: S.me.next.odds ? `지금 +${S.me.active.level}에서 한 번 더 강화하면\n성공 ${pct(S.me.next.odds.success)}, 유지 ${pct(S.me.next.odds.keep)}, 파괴 ${pct(S.me.next.odds.destroy)}예요.` : "이 검은 강화로 더 오를 수 없어요.", href: "#more-odds", link: "확률표 전체 보기" }, "확률"),
    ranking: async () => { try { const d = await get("/ranking"); tell({ type: "note", temp: true, text: d.enhance.map((r, i) => `${i + 1}위 ${r.name} +${r.sword.level}`).join("\n"), href: "#ranking", link: "랭킹 자세히 보기" }, "랭킹"); } catch (e) { toast(e.message); } },
    codex: () => { location.hash = "codex"; }, help: () => tell({ type: "note", temp: true, text: HELP }, "도움말") };
  function run(id) { if (!S.busy) DO[id](); }

  // Hammer, wait, reveal. `show(data)` returns what the finished card says.
  async function forge(cmd, path, ms, show, start = "두드리는 중…") {
    const e = begin(cmd, { type: "card", live: true, sword: S.me.active, title: start, text: "화면을 누르면 바로 결과를 볼 수 있어요." });
    const el = node(e), quiet = beats();
    el.stage.hammer();
    const data = await act(path, null, { wait: () => waitOrSkip(ms), reveal: async (data, commit) => {
      quiet();
      const r = data.result, x = show(r, data);
      if (r.outcome === "destroy") {
        el.set({ ...x, sword: r.old_sword }); el.querySelector(".lv").textContent = "파괴"; play("destroy");
        el.stage.show(r.old_sword); announce(`${x.title}. ${x.text}`); bottom();
        await waitOrSkip(el.stage.shatter(r.old_sword));
      }
      el.set(x); el.stage.clear(); el.stage.show(x.sword);
      if (r.outcome === "success") { el.stage.flash(); play("success", r.to); pop(el.querySelector(".lv"), "pop"); }
      else if (r.outcome === "destroy") pop(el.querySelector("canvas"), "fade");
      else { play("keep"); pop(el.querySelector("canvas"), "shake"); }
      if (r.outcome !== "destroy") announce(`${x.title}. +${x.sword.level} ${x.sword.name}`);
      if (r.fever_started) play("fever");
      settle(e, data, { ...x, live: undefined }); commit();
    } });
    quiet(); noSkip();
    if (!data) { drop(e); stage = null; drawTalk(); }
  }
  function pop(el, cls) { el.classList.remove("pop", "shake", "fade"); void el.offsetWidth; el.classList.add(cls); }

  function enhance() {
    if (refuse("enhance")) return;
    const from = S.me.active.level;
    return forge("강화", "/enhance", swingTime(from), (r, d) => r.outcome === "success" ? { cls: "good", title: `성공! +${r.from}에서 +${r.to}`, sword: d.me.active, text: r.line }
      : r.outcome === "keep" ? { cls: "", title: `유지. +${r.from} 그대로예요`, sword: d.me.active, text: r.line }
        : { cls: "bad", title: `파괴. +${r.from} ${josa(r.old_sword.name, "이/가")} 부서졌어요`, sword: r.new_sword, text: `${r.shards_gained ? `별조각 ${pieces(r.shards_gained)}를 주웠어요. ` : ""}${r.line}` }, from >= 10 ? "숨을 고르고, 두드려요…" : "두드리는 중…");
  }

  async function advanced() {
    if (refuse("advanced")) return;
    const { next, active } = S.me, table = next.advanced_table, top = Math.max(...table.map(x => x.percent));
    const yes = await ask("상급강화", h("div", null, h("p", { text: `실패하지 않아요. +${active.level}에서 아래 단계 중 하나로 올라가요.` }),
      h("div", { class: "dist" }, table.flatMap(x => [h("b", { text: `+${x.level}` }), h("i", { style: { width: `${x.percent / top * 100}%` } }), h("span", { text: pct(x.percent) })])),
      h("p", { class: "soft", text: "도감에는 도착한 단계만 기록돼요." })), `별조각 ${pieces(next.advanced_cost)}`);
    if (yes) return forge("상급강화", "/advanced", 700, (r, d) => ({ cls: "good", title: `상급강화! +${r.from}에서 +${r.to}`, sword: d.me.active, text: r.line }));
  }

  async function fusion() {
    if (refuse("fusion")) return;
    const { next, active, stored } = S.me, f = next.fusion;
    const yes = await ask("+21에 도전할까요?", h("div", null, h("div", { class: "duo" }, ...[[active, "지킬 검"], [stored, "재료 검"]].map(([s, t]) => h("div", { data: { stage: stageOf(s.level) } }, t, sword(s, 150, { h: 104 }), h("b", { text: `+${s.level} ${s.name}` })))),
      h("p", { class: "big", text: `성공 확률 ${pct(f.rate)}` }), h("p", { text: `비용 ${won(f.gold)} 골드, 별조각 ${pieces(f.shards)}` }), h("p", { class: "warn", text: "재료 검은 실패해도 사라져요" })), "합성하기", "그만두기", { danger: true });
    if (yes) return forge("합성", "/fusion", 1800, (r, d) => r.outcome === "success" ? { cls: "warm", title: "합성 성공! 열두 달 무기가 깨어났어요", sword: d.me.active, text: r.line }
      : { cls: "bad", title: "합성 실패. +20 검은 그대로예요", sword: d.me.active, text: `+${r.material.level} ${josa(r.material.name, "은/는")} 사라졌어요. ${r.line}` }, "두 검을 하나로 두드려요…");
  }

  // Answers that need no hammer.
  async function quick(cmd, path, show, sound = "coin") {
    const e = begin(cmd);
    const data = await act(path, null, { reveal: (data, commit) => { const x = show(data.result, data); if (x.type === "card") stageKey = e.key; play(sound); settle(e, data, x); commit(); drawTalk({ force: true }); announce(`${x.title || ""} ${x.text}`); } });
    if (!data) { drop(e); drawTalk(); }
  }
  async function sell() {
    if (refuse("sell")) return;
    const { active, next } = S.me;
    if (next.confirm_sell && !await ask("정말 팔까요?", h("div", null, h("p", { text: `+${active.level} ${josa(active.name, "을/를")} 팔면 되돌릴 수 없어요.` }), h("p", { text: `예상 가격 ${won(next.sell_min)} ~ ${won(next.sell_max)} 골드` })), "팔기", "그만두기", { danger: true })) return;
    return quick("판매", "/sell", r => ({ type: "card", cls: "warm", title: `${won(r.price)} 골드에 팔았어요`, sword: r.new_sword, text: `+${r.from} ${josa(r.old_sword.name, "을/를")} 보냈어요. ${r.line}` }));
  }
  function swap() { return refuse("swap") || quick("교체", "/swap", (r, d) => ({ type: "card", title: r.outcome === "issued" ? "새 검을 받았어요. 쓰던 검은 보관했어요" : "보관함의 검과 바꿨어요", sword: d.me.active, text: r.line }), "hammer"); }
  const claim = (id, cmd) => refuse(id) || quick(cmd, `/${id}`, r => ({ type: "text", text: `${id === "attend" ? `출석 골드 ${won(S.me.daily.attend_gold)}을` : `별조각 ${pieces(S.me.daily.gift_shards)}를`} 받았어요!\n${r.line}` }));

  // --- battle ---
  async function battle(only) {
    if (refuse("battle")) return;
    let list;
    try { list = (await get("/players")).players.filter(p => !p.is_me && (!only || p.id === only)); } catch (e) { return toast(e.message); }
    const d = S.me.daily;
    if (!list.length) return tell({ type: "note", temp: true, text: "아직 다른 친구가 없어요. 초대 코드를 보내서 불러 보세요." }, "배틀");
    purge("foes");
    tell({ type: "note", temp: true, text: `${only ? `${list[0].name}에게 도전할까요?` : "누구랑 겨룰까요?"} 오늘 ${d.battles_left}번 남았어요. 져도 검과 골드는 그대로예요.` }, only ? `배틀 ${list[0].name}` : "배틀");
    tell({ type: "foes", temp: true, list, only: !!only });
  }
  // The friend may have changed swords since the card was drawn: never fight at odds the player has not seen.
  async function challenge(p, b) {
    if (S.busy || refuse("battle")) return;
    let fresh;
    try { fresh = (await get("/players")).players.find(x => x.id === p.id); } catch (e) { return toast(e.message); }
    if (!fresh) return;
    if (fresh.win_rate !== p.win_rate || fresh.reward !== p.reward || fresh.can_battle !== p.can_battle) { toast(`${josa(p.name, "이/가")} 그사이 검을 바꿨어요. 승률을 다시 확인해 주세요.`); return battle(b.only ? p.id : undefined); }
    return fight("choose", p);
  }
  async function fight(mode, p) {
    if (S.busy || refuse("battle")) return;
    let e = begin(p ? `${p.name}에게 도전!` : "아무나 덤벼!");
    const data = await act("/battle", p ? { mode, opponent_id: p.id } : { mode }, { reveal: async (data, commit) => {
      const r = data.result, win = r.outcome === "win", base = { type: "fight", sword: r.my_sword, foe: r.opponent };
      Object.assign(e, base, { running: true, title: "겨루는 중…", text: `승률 ${pct(r.win_rate)}. 화면을 누르면 바로 결과를 볼 수 있어요.` });
      drawTalk({ force: true });
      const hits = calm() ? 0 : setInterval(() => play("hammer"), 500);
      await waitOrSkip(calm() ? 700 : 2000);
      clearInterval(hits);
      const x = { ...base, won: win, cls: win ? "good" : "bad", title: win ? (r.upset ? "뒤집었어요! 승리" : "승리") : "패배", text: `${win ? `${won(r.reward)} 골드를 받았어요.` : `${josa(r.opponent.name, "이/가")} ${won(r.foe_reward)} 골드를 받았어요.`} ${r.line}` };
      node(e).set(x); play(win ? "win" : "loss"); announce(`${x.title}. ${x.text}`); settle(e, data, x); commit(); bottom();
    } });
    noSkip();
    if (!data) { drop(e); drawTalk(); }
  }

  // --- chat ---
  async function submit() {
    const text = input.value.trim();
    if (!text) return;
    if (net()) return toast(net().message);
    const word = text.replace(/^[/!]\s*/, "").replace(/^@깍지\s+/, ""), id = WORDS[word.replace(/\s+/g, "")], foe = /^(배틀|대결)\s+(.+)$/.exec(word), rival = foe && S.members.find(m => m.name.toLowerCase() === foe[2].toLowerCase() && m.id !== S.me.id);
    input.value = ""; grow();
    if (id) return S.busy ? toast("지금 두드리는 중이에요. 잠깐만요!") : run(id);
    if (rival) return S.busy ? toast("지금 두드리는 중이에요. 잠깐만요!") : battle(rival.id);
    const e = begin(text, { chat: true });
    deliver(e);
  }
  async function deliver(e) {
    const send = e.again || (() => post("/chat", { text: e.cmd }));
    e.state = "sending"; refreshState(e);
    try {
      const data = await send();
      drop(e); nodes.delete(`${e.key}c`);
      addEvents([{ id: data.event_ids[0], player_id: S.me.id, name: S.me.name, kind: "chat", text: e.cmd, at: data.server_now }]);
      drawTalk({ force: true });
      emit("sent");
    } catch (err) {
      if (err instanceof NetError) { e.again = err.again; e.state = "failed"; refreshState(e); return; }
      drop(e); drawTalk(); toast(err.message || "보내지 못했어요."); if (!input.value) { input.value = e.cmd; grow(); }
    }
  }
  const refreshState = () => drawTalk();
  function grow() { go.hidden = !input.value.trim(); input.style.height = "auto"; input.style.height = `${Math.min(108, input.scrollHeight)}px`; }
  input.addEventListener("input", grow);
  input.addEventListener("focus", () => { if (tray) openTray(false); fit(); setTimeout(() => bottom(), 60); });
  input.addEventListener("blur", () => fit());
  input.addEventListener("keydown", e => { if (e.key === "Enter" && !e.shiftKey && !e.isComposing) { e.preventDefault(); submit(); } });

  // --- start ---
  function welcome() {
    const last = entries().filter(e => e.type === "card").pop(), a = S.me.active;
    if (last && last.sword.family === a.family && last.sword.level === a.level) { stageKey = last.key; return; }
    if (!entries().length) keep({ key: `a${uuid()}`, ord: after(), at: now(), type: "text", text: `어서 와요, ${S.me.name}! 저는 대장간 지키는 깍지예요.\n아래 강화를 누르거나 "강화"라고 보내면 제가 두드릴게요. ${SOLO ? "여기는 혼자 하는 방이라, 이름에 '봇'이 붙은 넷은 컴퓨터예요." : "다른 말은 친구들에게 전해져요."}` });
    const e = { key: `a${uuid()}`, ord: after(), at: now(), type: "card", temp: true, sword: a, title: "지금 들고 있는 검", text: S.me.stored ? `보관함에는 +${S.me.stored.level} ${josa(S.me.stored.name, "이/가")} 있어요.` : "보관함은 비어 있어요." };
    keep(e); stageKey = e.key;
  }
  function update(what) {
    if (S.busy && what !== "me") return;
    if (what === "sent") return drawTalk();
    count.textContent = S.members.length;
    drawPin(); drawChips();
    if (what === "net" || what === "idle") return;
    const stay = atBottom(), fresh = S.events.filter(e => e.id > newest && e.player_id !== S.me.id), last = fresh[fresh.length - 1];
    newest = Math.max(newest, S.last);
    drawTalk();
    if (last && !stay) { peek.replaceChildren(h("b", { text: last.name }), h("span", { text: preview(last) }), line("down", 18)); peek.hidden = false; }
    if (last) announce(fresh.map(e => `${e.kind === "chat" ? `${e.name}: ` : ""}${preview(e)}`).slice(-3).join(". "));
  }

  welcome(); fit(); count.textContent = S.members.length; drawPin(); drawChips(); drawTalk({ force: true });
  requestAnimationFrame(() => { const m = nodes.get("mark"); if (m && talk.scrollHeight > talk.clientHeight) talk.scrollTop = Math.max(0, m.offsetTop - 60); else bottom(); });
  if (wanted) { const id = wanted; wanted = null; battle(id); }
  return { update, reading: true, say: text => { keep({ key: `a${uuid()}`, ord: after(), at: now(), type: "text", text }); drawTalk({ force: true }); },
    close() { if (stage) stage.stop(); if (vv) { vv.removeEventListener("resize", fit); vv.removeEventListener("scroll", fit); } } };
}
