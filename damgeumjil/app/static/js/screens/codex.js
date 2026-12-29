import { get } from "../api.js";
import { paint } from "../art/paint.js";
import { pct, stageOf } from "../fmt.js";
import { h, head, load, showSword, toast } from "../ui.js";

export function codex(root) {
  let filter = "all", data, seen;
  const body = h("div");
  root.append(body);

  function cell(id, art, lv, name, open, label, more) {
    const c = h("canvas", { "aria-hidden": "true", width: 0, height: 0 }), wide = lv > 20;
    const b = h("button", { type: "button", class: name ? "got" : "", data: { stage: stageOf(lv) }, "aria-label": name ? `+${lv} ${name}` : `${label} 아직 못 찾음`, onclick: () => name ? open() : toast("아직 만들지 못한 검이에요. ???") }, c, h("span", { text: name ? label : "???" }));
    b.draw = () => paint(c, { family: id, art, level: lv, ...more }, { w: wide ? 108 : 66, h: wide ? 90 : 55, most: 2, locked: !name });
    b.drop = () => { c.width = c.height = 0; };
    return b;
  }

  function family(f) {
    const box = h("section", { class: "fam" }, h("h2", null, h("span", { text: `${f.hidden ? "숨은 검 · " : ""}${f.title}` }), h("span", { text: `${f.count}/20` })), h("div", { class: "cells" }));
    let cells;
    // A type far off the screen gives its pictures back: 1,200 cells at once are too much for a phone.
    box.drop = () => { if (cells) cells.forEach(c => c.drop()); cells = null; };
    box.fill = () => {
      if (cells) return;
      const mine = cells = f.names.map((n, i) => { const lv = i + 1, st = stageOf(lv); return cell(f.id, f.art, lv, n, () => showSword({ family: f.id, art: f.art, level: lv, name: n, title: f.title, group: f.group, hidden: f.hidden, story: f.story[st] }), `+${lv}`); });
      box.lastChild.replaceChildren(...mine);
      // Paint for a few milliseconds per frame so that scrolling never stalls.
      let i = 0; const step = () => { const at = performance.now(); while (cells === mine && i < mine.length && performance.now() - at < 9) mine[i++].draw(); if (cells === mine && i < mine.length) requestAnimationFrame(step); }; step();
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
        const cells = data.weapons.map(w => cell(w.id, w.art, 21, w.name, () => showSword({ family: w.id, art: w.art, level: 21, name: w.name, month: w.month, story: w.story }), `${w.month}월`, { month: w.month }));
        list.replaceChildren(h("section", { class: "fam" }, h("h2", null, h("span", { text: "열두 달 무기" }), h("span", { text: `${data.weapon_count}/12` })), h("div", { class: "cells months" }, cells)));
        cells.forEach(c => c.draw());
        return;
      }
      const boxes = data.families.filter(f => filter === "all" || (filter === "got" ? f.count : f.hidden)).map(family);
      list.replaceChildren(...(boxes.length ? boxes : [h("p", { class: "empty", text: "아직 모은 검이 없어요. 한 번만 강화하면 첫 칸이 열려요." })]));
      seen = new IntersectionObserver(es => es.forEach(e => { e.isIntersecting ? e.target.fill() : e.target.drop(); }), { rootMargin: "300px" });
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
