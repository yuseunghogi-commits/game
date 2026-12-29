import { act } from "../actions.js";
import { get } from "../api.js";
import { josa, pct, stageOf, won } from "../fmt.js";
import { play } from "../sound.js";
import { S, calm } from "../state.js";
import { announce, ask, button, empty, failed, h, head, loading, modal, net, sword, toast } from "../ui.js";

export function battle(root) {
  const top = h("section", { class: "vs" }), list = h("section");
  root.append(head("배틀"), top, list);
  list.append(loading());
  let players = null;

  function drawTop() {
    const d = S.me.daily, no = net() || S.me.next.blocked.battle;
    top.replaceChildren(h("div", { style: { flex: "1" } }, h("p", { text: "오늘 남은 배틀" }), h("p", { class: "count", text: `${d.battles_left}/${d.battles_max}` }), h("p", { text: `전적 ${S.me.wins}승 ${S.me.losses}패` })),
      button("자동 매칭", { id: "auto", cls: "hot", sub: "비슷한 상대를 찾아요", blocked: no, onclick: () => fight("auto") }));
  }
  function drawList() {
    const foes = players.filter(p => !p.is_me);
    if (!foes.length) { list.replaceChildren(empty("아직 다른 친구가 없어요. 초대 코드를 보내서 불러 보세요.")); return; }
    list.replaceChildren(h("ul", { class: "rows" }, foes.map(p => h("li", null, h("button", { type: "button", class: "item", "aria-disabled": net() || !p.can_battle ? "true" : null, data: { foe: p.id }, onclick: () => choose(p) },
      sword(p.sword, 48), h("div", null, h("b", { text: p.name }), h("small", { text: `+${p.sword.level} ${p.sword.name}` })),
      h("div", { class: "end" }, p.can_battle ? [h("b", { text: `승률 ${pct(p.win_rate)}` }), h("small", { text: `${won(p.reward)} 골드` })] : h("small", { text: p.sword.level ? "내 검이 +0" : "상대 검이 +0" })))))));
  }
  async function refresh() {
    try { players = (await get("/players")).players; if (root.isConnected) drawList(); }
    catch (e) { if (root.isConnected && !players) list.replaceChildren(failed(e, refresh)); }
  }

  async function choose(p) {
    const no = net() || S.me.next.blocked.battle;
    if (no) return toast(no.message);
    if (!p.can_battle) return toast(`${josa(p.name, "이/가")} +0 검을 들고 있어요. 조금 뒤에 다시 도전해 주세요.`);
    const yes = await ask(`${p.name}에게 도전`, h("div", null, h("p", { class: "big", text: `승률 ${pct(p.win_rate)}` }), h("p", { text: `+${S.me.active.level} 대 +${p.sword.level}. 이기면 약 ${won(p.reward)} 골드를 받아요.` }), h("p", { class: "soft", text: "져도 검과 골드는 그대로예요. 이긴 쪽만 상금을 받아요." })), "싸우기");
    if (yes) fight("choose", p.id);
  }

  async function fight(mode, id) {
    await act("/battle", id ? { mode, opponent_id: id } : { mode }, {
      reveal: async ({ result: r }, commit) => {
        await modal(close => scene(r, commit, close), { cls: "fight", label: `${r.opponent.name}와의 배틀` });
      },
    });
    refresh();
  }

  function scene(r, commit, close) {
    const win = r.outcome === "win";
    const side = (cls, s, name) => h("div", { class: `${cls} go`, data: { stage: stageOf(s.level) } }, sword(s, innerWidth < 360 ? 96 : 144), h("b", { text: name }), h("span", { text: `+${s.level}` }));
    const a = side("a", r.my_sword, S.me.name), b = side("b", r.opponent.sword, r.opponent.name);
    const text = h("p", { class: "big", text: "겨루는 중…" }), more = h("p", { text: `승률 ${pct(r.win_rate)}` });
    const ok = h("button", { type: "button", class: "btn wide", onclick: () => finish() }, "결과 보기");
    let done = false;
    const hits = calm() ? 0 : setInterval(() => play("hammer"), 500);
    function finish() {
      if (done) return close();
      done = true; clearTimeout(timer); clearInterval(hits); commit();
      a.classList.remove("go"); b.classList.remove("go"); (win ? b : a).classList.add("lost");
      text.textContent = win ? (r.upset ? "뒤집었어요! 승리" : "승리") : "패배";
      more.textContent = win ? `${won(r.reward)} 골드를 받았어요. ${r.line}` : `${josa(r.opponent.name, "이/가")} ${won(r.foe_reward)} 골드를 받았어요. ${r.line}`;
      ok.textContent = "닫기"; play(win ? "win" : "loss"); announce(`${text.textContent}. ${more.textContent}`);
    }
    const timer = setTimeout(finish, calm() ? 700 : 2000);
    return h("div", { class: "in", onclick: e => { if (!done && e.target.tagName !== "BUTTON") finish(); } }, h("div", { class: "ring" }, a, b), text, more, h("div", { style: { marginTop: "14px", color: "var(--ink)" } }, ok));
  }

  drawTop(); refresh();
  let seen = S.last;
  return { update(what) { drawTop(); if (what === "net" && players) drawList(); if (S.last !== seen || what === "me") { seen = S.last; if (!S.busy) refresh(); } }, close() {} };
}
