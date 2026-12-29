// /dev/sprites?from=0&n=60&levels=0,5,10&css=96&mono=1   (mono: plain silhouettes)
import { paint } from "./art/paint.js";
const q = new URLSearchParams(location.search);
const levels = (q.get("levels") || [...Array(21).keys()].join()).split(",").map(Number);
const css = +(q.get("css") || 48), from = +(q.get("from") || 0), n = +(q.get("n") || 99), mono = q.has("mono");
const { families, weapons } = await (await fetch("/dev/content.json")).json();
const sheet = document.getElementById("sheet"), at = performance.now();
let count = 0;
const row = (label, items) => {
  const r = document.createElement("div"); r.className = "row";
  const b = document.createElement("b"); b.textContent = label; r.append(b);
  for (const s of items) { const c = document.createElement("canvas"); paint(c, s, { w: css, locked: mono }); r.append(c); count++; }
  sheet.append(r);
};
for (const f of families.slice(from, from + n)) row(f.id, levels.map(level => ({ family: f.id, art: f.art, level, hidden: f.hidden })));
if (from + n > 60) for (const half of [weapons.slice(0, 6), weapons.slice(6)]) row("+21", half.map(w => ({ family: w.id, art: w.art, level: 21, month: w.month })));
document.body.dataset.ms = ((performance.now() - at) / count).toFixed(1);
document.body.dataset.ready = "1";
