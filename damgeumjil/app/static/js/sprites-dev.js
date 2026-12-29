// /dev/sprites?from=0&n=60&levels=0,5,10&css=96&mono=1
import { paint } from "./art/paint.js";
const q = new URLSearchParams(location.search);
const levels = (q.get("levels") || [...Array(21).keys()].join()).split(",").map(Number);
const css = +(q.get("css") || 48), from = +(q.get("from") || 0), n = +(q.get("n") || 99);
document.body.classList.toggle("mono", q.has("mono"));
const { families, weapons } = await (await fetch("/dev/content.json")).json();
const sheet = document.getElementById("sheet");
const row = (label, items) => {
  const r = document.createElement("div"); r.className = "row";
  const b = document.createElement("b"); b.textContent = label; r.append(b);
  for (const [id, art, lv] of items) { const c = document.createElement("canvas"); paint(c, id, art, lv, { css }); r.append(c); }
  sheet.append(r);
};
for (const f of families.slice(from, from + n)) row(f.id, levels.map(lv => [f.id, f.art, lv]));
if (from + n > 60) for (const half of [weapons.slice(0, 6), weapons.slice(6)]) row("+21", half.map(w => [w.id, w.art, 21]));
document.body.dataset.ready = "1";
