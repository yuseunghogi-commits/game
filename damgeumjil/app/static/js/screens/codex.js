import { get } from "../api.js";
import { paint } from "../art/paint.js";
import { pct, stageOf } from "../fmt.js";
import { h, head, load, toast } from "../ui.js";
import { showSword } from "./home.js";

export function codex(root) {
  let filter = "all", data, seen;
  const body = h("div");
  root.append(body);

  function cell(id, art, lv, name, open, label) {
    const c = h("canvas", { "aria-hidden": "true", width: 48, height: 48 });
    const b = h("button", { type: "button", class: name ? "got" : "", data: { stage: stageOf(lv) }, "aria-label": name ? `+${lv} ${name}` : `${label} 아직 못 찾음`, onclick: () => name ? open() : toast("아직 만들지 못한 검이에요. ???") }, c, h("span", { text: name ? label : "???" }));
    b.draw = () => paint(c, id, art, lv, { css: 48, locked: !name });
    return b;
  }

  function family(f) {
    const box = h("section", { class: "fam" }, h("h2", null, h("span", { text: `${f.hidden ? "숨은 검 · " : ""}${f.title}` }), h("span", { text: `${f.count}/20` })), h("div", { class: "cells" }));
    box.fill = () => {
      const cells = f.names.map((n, i) => { const lv = i + 1, st = stageOf(lv); return cell(f.id, f.art, lv, n, () => showSword({ family: f.id, art: f.art, level: lv, name: n, title: f.title, group: f.group, hidden: f.hidden, story: f.story[st] }), `+${lv}`); });
      box.lastChild.replaceChildren(...cells);
      // Paint a few cells per frame so that scrolling never stalls.
      let i = 0; const step = () => { for (let k = 0; k < 5 && i < cells.length; k++) cells[i++].draw(); if (i < cells.length) requestAnimationFrame(step); }; step();
    };
    return box;
  }

  function draw(d) {
    data = d;
    const list = h("div"), seg = h("div", { class: "seg" });
    const show = () => {
      seg.replaceChildren(...[["all", "전체"], ["got", "모은 것"], ["hidden", "숨은 검"], ["months", "+21"]].map(([k, t]) => h("button", { type: "button", "aria-pressed": String(k === filter), onclick: () => { filter = k; show(); } }, t)));
      if (seen) seen.disconnect();
      if (filter === "months") {
        const cells = data.weapons.map(w => cell(w.id, w.art, 21, w.name, () => showSword({ family: w.id, art: w.art, level: 21, name: w.name, month: w.month, story: w.story }), `${w.month}월`));
        list.replaceChildren(h("section", { class: "fam" }, h("h2", null, h("span", { text: "열두 달 무기" }), h("span", { text: `${data.weapon_count}/12` })), h("div", { class: "cells months" }, cells)));
        cells.forEach(c => c.draw());
        return;
      }
      const boxes = data.families.filter(f => filter === "all" || (filter === "got" ? f.count : f.hidden)).map(family);
      list.replaceChildren(...(boxes.length ? boxes : [h("p", { class: "empty", text: "아직 모은 검이 없어요. 한 번만 강화하면 첫 칸이 열려요." })]));
      seen = new IntersectionObserver(es => es.forEach(e => { if (e.isIntersecting) { e.target.fill(); seen.unobserve(e.target); } }), { rootMargin: "300px" });
      boxes.forEach(b => seen.observe(b));
    };
    show();
    const share = d.count / d.total * 100;
    return [head("도감", h("strong", { text: `${d.count.toLocaleString("ko-KR")}/${d.total.toLocaleString("ko-KR")}칸 · ${pct(Math.round(share * 10) / 10)}` })),
      h("div", { style: { padding: "0 16px 14px" } }, h("div", { class: "meter", role: "img", "aria-label": `완성도 ${pct(Math.round(share * 10) / 10)}` }, h("i", { style: { width: `${share}%` } }))), seg, list];
  }
  load(body, () => get("/codex"), draw);
  return { update() {}, close() { if (seen) seen.disconnect(); } };
}
