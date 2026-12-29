import { act } from "../actions.js";
import { Stage } from "../art/effects.js";
import { host } from "../art/icons.js";
import { ago, exact, josa, pct, pieces, stageOf, won } from "../fmt.js";
import { play } from "../sound.js";
import { S, now } from "../state.js";
import { feedRow } from "../text.js";
import { announce, ask, button, h, modal, net, num, sword, toast } from "../ui.js";

let line = null, outcome = null, skip = null;

// While a hammer is swinging, any tap jumps to the result. The click that belongs to that tap is swallowed.
let swallow = false;
addEventListener("pointerdown", e => { swallow = false; if (skip && !e.target.closest("dialog")) { skip(); swallow = true; } }, true);
addEventListener("keydown", e => { if (skip && !e.repeat && (e.key === " " || e.key === "Enter")) { skip(); e.preventDefault(); } }, true);
addEventListener("click", e => { if (swallow) { swallow = false; e.preventDefault(); e.stopPropagation(); } }, true);

const waitOrSkip = ms => new Promise(done => { const end = () => { clearTimeout(timer); skip = null; done(); }; const timer = setTimeout(end, ms); skip = end; });

export function feedList(list) {
  return h("ul", { class: "feed" }, list.map(e => {
    const [mark, cls, text] = feedRow(e);
    return h("li", { class: cls }, h("span", { class: "mark", text: mark }), h("span", { text }), h("time", { text: ago(e.at, now()) }));
  }));
}

export function home(root) {
  const canvas = h("canvas", { "aria-hidden": "true" }), stage = new Stage(canvas);
  const level = h("span", { class: "level" }), name = h("h1", { class: "sword-name" }), meta = h("p", { class: "meta" }), talk = h("p");
  const claims = [h("div"), h("div")];
  const box = h("section", { class: "stage", "aria-label": "장착한 검" }, h("div", { class: "host" }, host(), talk),
    canvas, h("div", { class: "rank" }, claims[0], level, claims[1]), name, meta);
  const panel = h("section", { class: "panel", "aria-label": "다음 강화" }), acts = h("div", { class: "acts" });
  const main = h("button", { type: "button", class: "btn hot wide", id: "enhance", onclick: enhance });
  const rest = h("div", { class: "row" }), news = h("section");
  acts.append(main, rest);
  root.append(box, panel, acts, news);

  canvas.addEventListener("click", () => detail());

  // The sword gets whatever height the odds and the buttons leave free, so a tap never needs a scroll.
  function resize() {
    const w = Math.min(480, root.clientWidth || innerWidth), tabs = 60, peek = innerHeight >= 740 ? 48 : 0;
    const rest = document.getElementById("top").offsetHeight + box.offsetHeight - canvas.offsetHeight + panel.offsetHeight + (acts.offsetHeight || main.offsetHeight + 4) + tabs + peek;
    stage.fit(w, Math.max(120, Math.min(w * 0.78, innerHeight - rest)));
  }

  function drawSword() {
    const a = S.me.active;
    box.dataset.stage = stageOf(a.level);
    stage.show(a);
    level.textContent = `+${a.level}`;
    name.textContent = a.name;
    meta.textContent = outcome || `${a.hidden ? "숨은 검 · " : ""}${a.title}`;
    const no = S.me.next.blocked.enhance;
    talk.textContent = (no && no.line) || line || `어서 와요, ${S.me.name}! 저는 대장간 지키는 깍지예요.`;
  }

  function drawPanel() {
    const { next, active } = S.me, o = next.odds;
    const facts = h("div", { class: "facts line" },
      o && h("div", null, "비용", num(next.cost, { suffix: " 골드" })),
      h("div", null, "판매가", next.sell_max ? h("button", { type: "button", class: "num", "aria-label": `${won(Math.round((next.sell_min + next.sell_max) / 2))} ±10%, ${exact(next.sell_min)}에서 ${exact(next.sell_max)} 골드`, onclick: () => toast(`${exact(next.sell_min)} ~ ${exact(next.sell_max)} 골드`) }, h("span", { text: `${won(Math.round((next.sell_min + next.sell_max) / 2))} ±10%` })) : h("strong", { text: "팔 수 없어요" })));
    if (!o) { panel.replaceChildren(h("p", { text: active.level === 21 ? "열두 달 무기예요. 더 오를 곳이 없어요." : S.me.stored && next.fusion.rate ? `보관함의 +${S.me.stored.level} 검을 재료로 +21에 도전해요. 재료 검은 실패해도 사라져요.` : `+21에 도전하려면 +${next.fusion.min_material} 이상 재료 검을 보관함에 넣어 주세요.` }), facts); return; }
    const bar = h("div", { class: "odds", role: "img", "aria-label": `성공 ${pct(o.success)}, 유지 ${pct(o.keep)}, 파괴 ${pct(o.destroy)}` });
    for (const [k, v] of [["s", o.success], ["k", o.keep], ["d", o.destroy]]) if (v) bar.append(h("i", { class: k, style: { width: `${v}%` } }));
    panel.replaceChildren(bar, h("div", { class: "odds-key" },
      h("div", { class: "s" }, "성공 ", h("b", { text: pct(o.success) })), h("div", { class: "k" }, "유지 ", h("b", { text: pct(o.keep) })), h("div", { class: "d" }, "파괴 ", h("b", { text: pct(o.destroy) }))), facts);
  }

  function drawButtons() {
    const { next, active, stored } = S.me, no = next.blocked;
    const max = active.level >= 20;
    if (max && active.level === 20) {
      main.id = "fusion"; main.replaceChildren("합성", h("small", { text: `${next.fusion.rate ? `성공 확률 ${pct(next.fusion.rate)}, ` : ""}${won(next.fusion.gold)} 골드와 별조각 ${pieces(next.fusion.shards)}` }));
    } else {
      main.id = "enhance"; main.replaceChildren("강화", h("small", { text: next.cost ? `${won(next.cost)} 골드` : "최고 단계" }));
    }
    const why = main.id === "fusion" ? no.fusion : no.enhance;
    if (net() || why) main.setAttribute("aria-disabled", "true"); else main.removeAttribute("aria-disabled");
    rest.replaceChildren(
      button("판매", { id: "sell", sub: next.sell_max ? won(Math.round((next.sell_min + next.sell_max) / 2)) : "+1부터", blocked: net() || no.sell, onclick: sell }),
      button("상급강화", { id: "advanced", sub: next.advanced_cost ? `별조각 ${won(next.advanced_cost)}` : "+14까지", blocked: net() || no.advanced, onclick: advanced }),
      button("교체", { id: "swap", sub: stored ? `보관 +${stored.level}` : "빈 보관함", blocked: net() || no.swap, onclick: swap }));
    const d = S.me.daily;
    claims[0].replaceChildren(d.attended ? "" : button("출석", { id: "attend", sub: `${won(d.attend_gold)} 골드`, blocked: net(), onclick: () => claim("/attend", `출석 골드 ${won(d.attend_gold)}을 받았어요.`) }));
    claims[1].replaceChildren(d.gifted ? "" : button("선물", { id: "gift", sub: `별조각 ${pieces(d.gift_shards)}`, blocked: net(), onclick: () => claim("/gift", `별조각 ${pieces(d.gift_shards)}를 받았어요.`) }));
  }

  function drawFeed() {
    const last = S.events.slice(-3).reverse();
    news.replaceChildren(h("div", { class: "head" }, h("h2", { text: "방금 대장간에서" }), h("a", { class: "link", href: "#more/feed" }, "소식 모두 보기")), last.length ? feedList(last) : h("p", { class: "empty", text: "아직 소식이 없어요." }));
  }

  function update(what) {
    if (what === "idle") return drawButtons();
    if (S.busy && what !== "me") return;
    if (what === "sync") { drawPanel(); drawButtons(); drawFeed(); if (!stage.fx) stage.show(S.me.active); return; }
    drawSword(); drawPanel(); drawButtons(); drawFeed();
  }

  const swingTime = lv => lv >= 17 ? 1500 : lv >= 10 ? 1000 : 600;
  const beats = ms => { play("hammer"); const id = setInterval(() => play("hammer"), 340); return () => clearInterval(id); };

  async function enhance() {
    if (main.id === "fusion") return fuse();
    if (S.busy) return;
    if (net()) return toast(net().message);
    if (S.me.next.blocked.enhance) return toast(S.me.next.blocked.enhance.message);
    const from = S.me.active.level;
    outcome = from >= 10 ? "숨을 고르고, 두드려요…" : "두드리는 중…";
    meta.textContent = outcome;
    stage.hammer(1e9);
    const quiet = beats();
    await act("/enhance", null, {
      wait: () => waitOrSkip(swingTime(from)),
      reveal: async ({ result: r }, commit) => {
        quiet();
        line = r.line;
        if (r.outcome === "success") {
          outcome = `성공! +${r.from}에서 +${r.to}`;
          commit(); stage.flash(); play("success", r.to); pop(level, "pop");
          announce(`강화 성공. ${S.me.active.name}, +${r.to}`);
        } else if (r.outcome === "keep") {
          outcome = `유지. +${r.from} 그대로예요`;
          commit(); stage.clear(); play("keep"); pop(canvas, "shake");
          announce(`유지. +${r.from} 그대로예요`);
        } else {
          outcome = r.shards_gained ? `파괴됐어요. 별조각 ${r.shards_gained}개를 주웠어요` : "파괴됐어요. 새 검이 나왔어요";
          play("destroy"); level.textContent = "파괴"; meta.textContent = outcome;
          stage.sp = null; stage.show(r.old_sword); const ms = stage.shatter(r.old_sword);
          announce(`파괴됐어요. +${r.from} ${r.old_sword.name}`);
          await waitOrSkip(ms);
          stage.clear(); commit(); pop(canvas, "fade");
        }
      },
    });
    quiet(); skip = null;
    if (stage.fx && stage.fx.kind === "hammer") { stage.clear(); outcome = null; drawSword(); }
  }

  function pop(el, cls) { el.classList.remove("pop", "shake", "fade"); void el.offsetWidth; el.classList.add(cls); }

  async function sell() {
    const { active, next } = S.me;
    if (next.confirm_sell && !await ask("정말 팔까요?", h("div", null, h("p", { text: `+${active.level} ${josa(active.name, "을/를")} 팔면 되돌릴 수 없어요.` }), h("p", { text: `예상 가격 ${won(next.sell_min)} ~ ${won(next.sell_max)} 골드` })), "팔기", "그만두기", { danger: true })) return;
    await act("/sell", null, { reveal: ({ result: r }, commit) => { line = r.line; outcome = `${won(r.price)} 골드에 팔았어요`; play("coin"); commit(); pop(canvas, "fade"); announce(outcome); } });
  }

  async function advanced() {
    const { next, active } = S.me, table = next.advanced_table, top = Math.max(...table.map(x => x.percent));
    const yes = await ask("상급강화", h("div", null, h("p", { text: `실패하지 않아요. +${active.level}에서 아래 단계 중 하나로 올라가요.` }),
      h("div", { class: "dist" }, table.flatMap(x => [h("b", { text: `+${x.level}` }), h("i", { style: { width: `${x.percent / top * 100}%` } }), h("span", { text: pct(x.percent) })])),
      h("p", { class: "soft", text: "도감에는 도착한 단계만 기록돼요." })), `별조각 ${pieces(next.advanced_cost)}`);
    if (!yes) return;
    stage.hammer(1e9); const quiet = beats();
    await act("/advanced", null, { wait: () => waitOrSkip(700), reveal: ({ result: r }, commit) => { quiet(); line = r.line; outcome = `상급강화! +${r.from}에서 +${r.to}`; commit(); stage.flash(); play("success", r.to); pop(level, "pop"); announce(outcome); } });
    quiet(); skip = null; if (stage.fx && stage.fx.kind === "hammer") { stage.clear(); drawSword(); }
  }

  async function swap() {
    await act("/swap", null, { reveal: ({ result: r }, commit) => { line = r.line; outcome = r.outcome === "issued" ? "새 검을 받고, 쓰던 검은 보관했어요" : "보관함의 검과 바꿨어요"; commit(); pop(canvas, "fade"); announce(`${outcome}. +${r.to}`); } });
  }

  async function fuse() {
    const { next, active, stored } = S.me, f = next.fusion;
    if (S.busy) return;
    if (net()) return toast(net().message);
    if (next.blocked.fusion) return toast(next.blocked.fusion.message);
    const yes = await ask("+21에 도전할까요?", h("div", null, h("div", { class: "duo" }, ...[[active, "지킬 검"], [stored, "재료 검"]].map(([s, t]) => h("div", { data: { stage: stageOf(s.level) } }, t, sword(s, 96), h("b", { text: `+${s.level} ${s.name}` })))),
      h("p", { class: "big", text: `성공 확률 ${pct(f.rate)}` }), h("p", { text: `비용 ${won(f.gold)} 골드, 별조각 ${pieces(f.shards)}` }), h("p", { class: "warn", text: "재료 검은 실패해도 사라져요" })), "합성하기", "그만두기", { danger: true });
    if (!yes) return;
    stage.hammer(1e9); const quiet = beats(); outcome = "두 검을 하나로 두드려요…"; meta.textContent = outcome;
    await act("/fusion", null, { wait: () => waitOrSkip(1800), reveal: ({ result: r }, commit) => {
      quiet(); line = r.line; const ok = r.outcome === "success";
      outcome = ok ? "합성 성공! 열두 달 무기가 깨어났어요" : `합성 실패. +${r.material.level} 재료 검은 사라졌고 +20 검은 그대로예요`;
      commit(); if (ok) { stage.flash(); play("success", 21); pop(level, "pop"); } else { stage.clear(); play("keep"); pop(canvas, "shake"); } announce(outcome); } });
    quiet(); skip = null; if (stage.fx && stage.fx.kind === "hammer") { stage.clear(); drawSword(); }
  }

  async function claim(path, text) { await act(path, null, { reveal: ({ result: r }, commit) => { line = r.line; play("coin"); commit(); toast(text); announce(text); } }); }

  function detail() {
    if (S.busy) return;
    showSword(S.me.active);
  }

  update("me");
  resize();
  stage.start();
  addEventListener("resize", resize);
  return { update, close: () => { stage.stop(); removeEventListener("resize", resize); outcome = null; } };
}

export function showSword(s, extra) {
  return modal(close => h("div", null, h("div", { class: "show", data: { stage: stageOf(s.level) } }, sword(s, 192), h("p", { class: "big", text: `+${s.level} ${s.name}` }), h("p", { text: `${s.hidden ? "숨은 검 · " : ""}${s.month ? `${s.month}월의 무기` : `${s.title} · ${s.group}`}` })),
    h("div", { class: "in" }, h("p", { text: s.story }), extra, h("button", { type: "button", class: "btn wide", style: { marginTop: "14px" }, onclick: () => close() }, "닫기"))), { label: s.name });
}

