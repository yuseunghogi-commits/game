// renderSword(family, level) -> { size, palette, pixels }. Pure and deterministic.
import { MAT, Pen, SIZE } from "./pen.js";
import { MOTIFS } from "./motifs.js";
import { ROT, SHAPES } from "./shapes.js";
import { MONTHS } from "./months.js";

export const stageOf = lv => lv >= 19 ? 4 : lv >= 15 ? 3 : lv >= 10 ? 2 : lv >= 5 ? 1 : 0;

// Length grows a little every level and jumps at each redesign.
const GROW = [0.66, 0.685, 0.71, 0.735, 0.76, 0.81, 0.825, 0.84, 0.855, 0.87, 0.905, 0.915, 0.925, 0.935, 0.945, 0.97, 0.977, 0.984, 0.99, 1, 1];
const GIRTH = [0.74, 0.76, 0.78, 0.8, 0.82, 0.86, 0.87, 0.88, 0.89, 0.9, 0.93, 0.935, 0.94, 0.945, 0.95, 0.975, 0.98, 0.985, 0.99, 1, 1];

export function hash(text) {
  let h = 2166136261;
  for (let i = 0; i < text.length; i++) h = Math.imul(h ^ text.charCodeAt(i), 16777619);
  h ^= h >>> 13; h = Math.imul(h, 0x5bd1e995); h ^= h >>> 15;
  return h >>> 0;
}

// --- colour --------------------------------------------------------------------------
const rgb = h => [1, 3, 5].map(i => parseInt(h.slice(i, i + 2), 16));
const hex = c => "#" + c.map(v => Math.max(0, Math.min(255, Math.round(v))).toString(16).padStart(2, "0")).join("");
const mix = (a, b, t) => a.map((v, i) => v + (b[i] - v) * t);
const INK = [24, 16, 40], WHITE = [255, 255, 255], DUST = [128, 118, 108];

function ramp4(c, hi) { return [mix(c, INK, 0.62), mix(c, INK, 0.3), c, mix(c, hi, 0.58)]; }

function palette(art, lv) {
  const st = stageOf(lv);
  const dull = st === 0 ? 0.5 - lv * 0.07 : 0;
  const get = k => mix(rgb(art[k]), DUST, dull);
  const gem = rgb(art.gem);
  const blade = get("blade");
  const B = ramp4(blade, st >= 3 ? mix(gem, WHITE, 0.35) : WHITE);
  if (st === 4) B[0] = mix(B[0], mix(gem, INK, 0.45), 0.35);
  const T = ramp4(get("trim"), WHITE), G = ramp4(get("grip"), WHITE);
  const J = [mix(gem, INK, 0.42), mix(gem, INK, 0.08), mix(gem, WHITE, 0.55)];
  const outline = mix(INK, blade, 0.12);
  return [null, outline, ...B, T[0], T[2], T[3], G[0], G[2], G[3], ...J, [255, 255, 255]].map(c => c && hex(c));
}

// --- decorations shared by all shapes ------------------------------------------------------
function behind(p, k, a) {
  const gx = 0, gy = a.halo ?? Math.min(6, a.gem[1] >= 5 ? a.gem[1] : (a.span[0] + a.span[1]) / 2);
  if (k.lv >= 19) {
    const s = k.halo, big = k.lv >= 20;
    if (s === 0) { p.ring(gx, gy, 15.5, 1, "T"); if (big) for (let i = 0; i < 8; i++) { const t = i * Math.PI / 4 + 0.39; p.ellipse(gx + Math.sin(t) * 15.5, gy + Math.cos(t) * 15.5, 1.9, 1.9, "J"); } }
    if (s === 1) for (let i = 0; i < (big ? 12 : 8); i++) { const t = i * 2 * Math.PI / (big ? 12 : 8); p.stroke([[gx + Math.sin(t) * 7, gy + Math.cos(t) * 7], [gx + Math.sin(t) * (i % 2 ? 14 : 18), gy + Math.cos(t) * (i % 2 ? 14 : 18)]], 1.3, "T", "round", 0.4); }
    if (s === 2) { p.ring(gx, gy, 16, 1.2, "T", "round", 100, 260); p.ring(gx, gy, 16, 1.2, "T", "round", 280, 80); if (big) { p.ring(gx, gy, 12.4, 0.8, "J", 1, 100, 260); p.ring(gx, gy, 12.4, 0.8, "J", 1, 280, 80); } }
    if (s === 3) { // laurel wreath: leaves lying along a ring, open at the top
      p.ring(gx, gy, 15, 0.7, "T", "round", 115, 65);
      for (let i = 0; i < (big ? 14 : 10); i++) { const n = big ? 14 : 10, t = (0.13 + 0.74 * (i + 0.5) / n) * 2 * Math.PI, d = i < n / 2 ? -1 : 1, q = t + d * 0.32; p.poly([[gx + Math.sin(t) * 14, gy + Math.cos(t) * 14], [gx + Math.sin(q) * 13.6, gy + Math.cos(q) * 13.6], [gx + Math.sin(q + d * 0.06) * 18.4, gy + Math.cos(q + d * 0.06) * 18.4], [gx + Math.sin(t) * 16.4, gy + Math.cos(t) * 16.4]], i % 3 === 1 ? "J" : "T"); }
    }
  }
  if (k.lv >= 9 && a.tail) {
    const [x, y] = a.tail, n = 5 + Math.min(5, k.lv - 9) * 0.8, d = k.style % 2 ? 1 : -1;
    p.stroke([[x, y], [x + d * 3, y + 2], [x + d * (4 + n * 0.5), y + n * 0.5], [x + d * (3 + n * 0.8), y + n]], 0.9, k.style % 3 ? "J" : "T");
  }
}

function wings(p, k, a) {
  const [y, w] = a.wing;
  const pair = (h, len, mat, style) => {
    for (const d of [-1, 1]) {
      const x = d * (w - 0.6);
      if (style === 0) p.poly([[x, h + 2], [x + d * len, h + len * 0.8], [x + d * len * 0.55, h], [x, h - 2]], mat);
      if (style === 1) p.stroke([[x, h], [x + d * len * 0.7, h + 1], [x + d * len, h + len * 0.75]], 1.2, mat, "round", 0.5);
      if (style === 2) p.poly([[x, h + 1.6], [x + d * len, h - len * 0.5], [x + d * len * 0.4, h - len * 0.5], [x, h - 2]], mat);
      if (style === 3) { p.ellipse(x + d * len * 0.45, h + 1, len * 0.5, 1.5, mat); p.ellipse(x + d * len * 0.85, h + 2.4, 1.4, 1.4, mat); }
    }
  };
  if (k.lv >= 14) pair(y, 4 + (k.lv >= 15 ? 3 : 0) + (k.lv >= 19 ? 1.5 : 0), "T", k.wing);
  if (k.lv >= 17) pair(y + 5, 4.6, "J", k.wing);
}

function details(p, k, a) {
  const [y0, y1, hw] = a.span, c = a.c || (() => 0), L = y1 - y0;
  const at = t => [c(t), y0 + L * t];
  // +0..+4: rust, nicks and a bandage slowly disappear.
  if (k.lv < 5) {
    for (let i = 0; i < 7 - k.lv; i++) { const [x, y] = at(k.r(i + 1)); p.mark([[x + (k.r(i + 9) - 0.5) * hw * 2, y], [x + (k.r(i + 17) - 0.5) * hw * 2, y + 1.6]], "G", i % 2); }
    for (let i = 0; i < 3 - k.lv; i++) { const [x, y] = at(0.3 + 0.3 * i + k.r(i + 30) * 0.15); p.hole(x + (i % 2 ? 1 : -1) * (hw + 1.9), y, 1.5); }
    if (k.lv <= 1) { const [x, y] = at(0.18); p.mark([[x - hw - 2, y - 1], [x + hw + 2, y + 1]], "W", 1); p.mark([[x - hw - 2, y + 1], [x + hw + 2, y - 1]], "W", 1); }
  }
  // Groove that lengthens from +6.
  if (k.lv >= 6) { const f = Math.min(1, 0.3 + (k.lv - 6) * 0.14), pts = []; for (let t = 0; t <= f; t += 0.08) pts.push(at(t)); if (pts.length > 1) p.mark(pts, k.lv >= 15 ? "J" : k.style % 2 ? "T" : "B", k.lv >= 15 ? 1 : 0); }
  // Bands from +8, one more every few levels.
  const bands = k.lv >= 18 ? 4 : k.lv >= 16 ? 3 : k.lv >= 13 ? 2 : k.lv >= 8 ? 1 : 0;
  for (let i = 0; i < bands; i++) { const [x, y] = at(0.04 + i * 0.12); p.mark([[x - hw - 2, y], [x + hw + 2, y]], "T", 2); p.mark([[x - hw - 2, y + 1], [x + hw + 2, y + 1]], "T", 0); }
  // Runes from +11.
  const runes = k.lv >= 20 ? 5 : k.lv >= 18 ? 4 : k.lv >= 13 ? 3 : k.lv >= 11 ? k.lv - 10 : 0;
  for (let i = 0; i < runes; i++) {
    const [x, y] = at(0.34 + i * 0.15), q = 1.5;
    const glyph = [[[[-q, 0], [q, 0]], [[0, -q], [0, q]]], [[[-q, -q], [0, q]], [[0, q], [q, -q]]], [[[0, q], [q, 0]], [[q, 0], [0, -q]], [[0, -q], [-q, 0]], [[-q, 0], [0, q]]], [[[-q, q], [q, q]], [[q, q], [-q, -q]], [[-q, -q], [q, -q]]]][(k.style + i) % 4];
    for (const l of glyph) p.mark(l.map(([u, v]) => [x + u, y + v]), "J", k.lv >= 15 ? 3 : 1);
  }
  // Hard light along the outer edge from +15.
  if (k.lv >= 15) recolour(p, i => p.px[i] === MAT.B[3] && (!p.px[i - 1] || !p.px[i - SIZE] || p.px[i - 1] === 1 || p.px[i - SIZE] === 1), k.lv >= 19 ? 15 : 14);
}

function recolour(p, test, to) { const hits = []; for (let i = SIZE; i < p.px.length - SIZE; i++) if (test(i)) hits.push(i); for (const i of hits) p.px[i] = to; }

function emblem(p, k, a, rows) {
  const [x, y] = a.gem;
  if (k.lv >= 7 && k.lv < 10) { const r = 1.5 + (k.lv - 7) * 0.45; p.ellipse(x, y, r, r, "J"); }
  if (k.lv >= 10) p.stampBitmap(rows, x, y);
  const small = k.style % 2 ? [".#.", "#+#", ".#."] : ["..#..", ".#+#.", "#+++#", ".#+#.", "..#.."], spots = [[-13, 12], [13, -3], [12, 17], [-14, -6]];
  const n = k.lv >= 20 ? 4 : k.lv >= 18 ? 3 : k.lv >= 16 ? 2 : k.lv >= 12 ? 1 : 0;
  for (let i = 0; i < n; i++) p.stampBitmap(small, ...spots[(i + k.style) % 4]);
  if (k.lv >= 20) p.ellipse(x, y - 6.5, 1.6, 1.6, "W", 2);
}

export function renderSword(family, level) {
  const art = family.art;
  const month = MONTHS[art.shape];
  if (month) {
    const p = new Pen(month.rot, 1, 1);
    month.draw(p);
    p.outline();
    return { size: SIZE, palette: palette(art, 21), pixels: p.px };
  }
  const h = hash(family.id), st = stageOf(level);
  const k = { st, lv: level, style: h % 12, wing: (h >>> 5) % 4, halo: (h >>> 9) % 4, r: n => (hash(family.id + ":" + n) % 1000) / 1000 };
  const p = new Pen(ROT[art.shape] ?? 45, GIRTH[level] * (art.wid || 1), GROW[level] * Math.min(1.04, art.len || 1));
  // Anchors are needed before drawing (halo and tassel go behind), so the shape runs twice.
  const a = SHAPES[art.shape](new Pen(0, 0.01, 0.01), k);
  behind(p, k, a);
  wings(p, k, a);
  SHAPES[art.shape](p, k);
  details(p, k, a);
  emblem(p, k, a, MOTIFS[art.motif]);
  p.outline();
  return { size: SIZE, palette: palette(art, level), pixels: p.px };
}
