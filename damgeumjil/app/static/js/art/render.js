// renderSword(family, level) -> { size, ops, tones, look, stage, level }. Pure and deterministic.
// `ops` is an ordered list of outlines in a 48x48 box; paint.js gives them light and colour.
import { Pen, SIZE } from "./pen.js";
import { LOOK, ROT, SHAPES } from "./shapes.js";
import { MONTHS } from "./months.js";

export const stageOf = lv => lv >= 21 ? 5 : lv >= 19 ? 4 : lv >= 15 ? 3 : lv >= 10 ? 2 : lv >= 5 ? 1 : 0;

// Length grows a little every level and jumps at each redesign.
const GROW = [0.75, 0.78, 0.81, 0.84, 0.87, 0.88, 0.894, 0.912, 0.924, 0.934, 0.945, 0.95, 0.957, 0.961, 0.966, 0.976, 0.982, 0.988, 0.994, 1, 1];
const GIRTH = [0.96, 0.965, 0.97, 0.975, 0.98, 0.95, 0.952, 0.954, 0.956, 0.958, 0.97, 0.972, 0.974, 0.976, 0.978, 0.985, 0.988, 0.991, 0.994, 1, 1];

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
const INK = [26, 14, 46], WHITE = [255, 255, 255], DUST = [126, 114, 102], WARM = [255, 244, 214];
// Four tones per material, dark to light; shadows lean violet, lights lean warm.
const four = (c, hi) => [mix(c, INK, 0.66), mix(c, INK, 0.33), c, mix(c, hi, 0.62)].map(hex);

// Dark fittings turn to gold as a weapon becomes famous; bright ones keep their colour.
const gild = (c, st) => { const l = c[0] * 0.3 + c[1] * 0.59 + c[2] * 0.11; return mix(c, [232, 178, 74], l < 120 ? [0, 0, 0.3, 0.5, 0.62, 0][st] * Math.min(1, (120 - l) / 50) : 0); };

function tones(art, lv) {
  const st = stageOf(lv), dull = st === 0 ? 0.5 - lv * 0.07 : 0, get = k => mix(rgb(art[k]), DUST, dull), gem = rgb(art.gem);
  return {
    B: four(get("blade"), st >= 3 ? mix(gem, WHITE, 0.6) : WHITE), T: four(gild(get("trim"), st), WARM), G: four(get("grip"), WARM),
    J: [mix(gem, INK, 0.5), mix(gem, INK, 0.1), mix(gem, WHITE, 0.4), mix(gem, WHITE, 0.82)].map(hex),
    W: [hex(mix(gem, [225, 225, 240], 0.72)), "#eef1fa", "#ffffff", "#ffffff"], R: ["#4a2412", "#7d3f1d", "#a65c2c", "#c98a55"],
    ink: hex(mix(INK, get("blade"), 0.1)), glow: hex(mix(gem, WHITE, 0.3)),
  };
}

// --- decorations shared by all shapes ------------------------------------------------------
const turn = (cx, cy, a, r) => [cx + Math.sin(a) * r, cy + Math.cos(a) * r];

function behind(p, k, a) {
  const y = a.halo ?? Math.min(6, a.gem[1] >= 5 ? a.gem[1] : (a.span[0] + a.span[1]) / 2), big = k.lv >= 20;
  if (k.lv >= 19) {
    const s = k.halo, q = (t, r) => turn(0, y, t, r);
    if (s === 0) { p.ring(0, y, 17, 0.55, "T"); p.ring(0, y, 14.8, 0.25, "J"); p.shine(); for (let i = 0; i < 24; i++) { const t = i * Math.PI / 12; p.stroke([q(t, 15.2), q(t, i % 2 ? 16 : 16.8)], 0.2, "T"); } if (big) for (let i = 0; i < 8; i++) p.ellipse(...q(i * Math.PI / 4 + 0.39, 17), 1.5, 1.5, "J"); }
    if (s === 1) { const n = big ? 16 : 10; for (let i = 0; i < n; i++) { const t = i * 2 * Math.PI / n; p.leaf(q(t, 9), q(t, i % 2 ? 15 : 19.6), 1.2, i % 2 ? "J" : "T", { rib: false }); } p.ring(0, y, 12, 0.4, "T"); }
    if (s === 2) for (const [r, w, m] of big ? [[17, 0.8, "T"], [14, 0.4, "J"]] : [[17, 0.8, "T"]]) for (const [f, t] of [[100, 260], [280, 80]]) { p.ring(0, y, r, w, m, "round", f, t); if (m === "J") p.shine(); }
    if (s === 3) { p.ring(0, y, 15, 0.45, "T", "round", 115, 65); const n = big ? 16 : 11; for (let i = 0; i < n; i++) { const t = (0.12 + 0.76 * (i + 0.5) / n) * 2 * Math.PI, d = i < n / 2 ? -1 : 1; p.leaf(q(t, 15), q(t + d * 0.3, 19.4), 1.25, "T", { bend: d * 0.5 }); if (i % 3 === 1) p.leaf(q(t, 15), q(t + d * 0.24, 12), 0.9, "J", { rib: false }); } }
  }
  if (k.lv >= 9 && a.tail) { // a cord that grows, with a tassel at its end
    const [x, y0] = a.tail, n = 5 + Math.min(5, k.lv - 9) * 0.8, d = k.style % 2 ? 1 : -1, m = k.style % 3 ? "J" : "T", e = [x + d * (3 + n * 0.8), y0 + n];
    p.stroke([[x, y0], [x + d * 3, y0 + 1], [x + d * (4 + n * 0.5), y0 + n * 0.5], e], 0.42, m);
    for (const o of [-0.5, 0, 0.5]) p.leaf(e, [e[0] + d * (0.6 + o * 1.6), e[1] + 3.6], 0.55, m, { rib: false }); p.ellipse(...e, 0.9, 0.9, "T");
  }
}

function wings(p, k, a) {
  const [y, w] = a.wing;
  const pair = (h, len, mat, style) => {
    for (const d of [-1, 1]) {
      const x = d * (w - 0.8);
      if (style === 0) for (let i = 0; i < 4; i++) { const t = 0.55 + i * 0.36, l = len * (1.25 - i * 0.17); p.leaf([x, h], [x + d * Math.sin(t) * l, h + Math.cos(t) * l], len * 0.15, mat, { bend: d * -len * 0.08 }); }
      if (style === 1) { p.stroke([[x, h], [x + d * len * 0.75, h + 0.6], [x + d * len * 1.05, h + len * 0.6], [x + d * len * 0.7, h + len * 0.95]], 1.15, mat, "round", 0.3); p.stroke([[x, h], [x + d * len * 0.6, h - len * 0.3], [x + d * len * 0.95, h - len * 0.1]], 0.8, mat, "round", 0.25); }
      if (style === 2) { p.poly([[x, h + 1.8], [x + d * len * 0.6, h + 0.4], [x + d * len * 1.2, h - len * 0.6], [x + d * len * 0.45, h - len * 0.42], [x, h - 2]], mat, "round", 0.25); p.poly([[x, h + 3], [x + d * len * 0.5, h + 2.6], [x + d * len * 1.05, h + len * 0.4], [x + d * len * 0.4, h + 1], [x, h + 0.6]], mat, "round", 0.25); }
      if (style === 3) { p.leaf([x, h], [x + d * len * 1.15, h + len * 0.2], len * 0.24, mat, { bend: d * -0.6 }); p.leaf([x, h], [x + d * len * 0.85, h + len * 0.75], len * 0.2, mat, { bend: d * -0.6 }); p.ellipse(x + d * len * 1.15, h + len * 0.2, 0.8, 0.8, "J"); }
    }
  };
  if (k.lv >= 17) pair(y + 5, 7 + (k.lv >= 19 ? 1 : 0), "J", k.wing);
  if (k.lv >= 14) pair(y, 5 + (k.lv >= 15 ? 3 : 0) + (k.lv >= 19 ? 1.5 : 0), "T", k.wing);
}

function details(p, k, a) {
  const [y0, y1, hw] = a.span, c = a.c || (() => 0), L = y1 - y0, at = t => [c(t), y0 + L * t];
  // +0..+4: rust, nicks and a bandage slowly disappear.
  if (k.lv < 5) {
    for (let i = 0; i < (7 - k.lv) * 2; i++) { const [x, y] = at(k.r(i + 1)), q = x + (k.r(i + 19) - 0.5) * hw * 3, s = 0.5 + k.r(i + 40) * 0.9; p.dot(q, y, "R", 1 + i % 2, s); p.dot(q + s * 0.8, y - s * 0.6, "R", i % 3, s * 0.55); }
    for (let i = 0; i < 3 - k.lv; i++) { const [x, y] = at(0.3 + 0.3 * i + k.r(i + 30) * 0.15), d = i % 2 ? 1 : -1; p.poly([[x + d * (hw + 0.5), y], [x + d * (hw + 4), y + 1.8], [x + d * (hw + 4), y - 1.4]], null, 0, 0.2); }
    if (k.lv <= 1) { const [x, y] = at(0.18), w = hw + 2.2; p.stroke([[x - w, y - 1.3], [x + w, y + 1.1]], 0.75, "W"); p.stroke([[x - w, y + 1.2], [x + w, y - 1]], 0.75, "W"); p.leaf([x + w - 0.6, y], [x + w + 2.6, y + 2.2], 0.6, "W", { rib: false }); }
  }
  // A groove that lengthens from +6 and lights up from +15.
  if (k.lv >= 6 && a.runes !== false) { const f = Math.min(1, 0.3 + (k.lv - 6) * 0.14), pts = []; for (let t = 0; t <= f + 0.001; t += 0.04) pts.push(at(t)); if (k.lv >= 15) { p.mark(pts, "J", 2, 1 + (k.lv - 15) * 0.1, 1); p.shine(); p.mark(pts, "W", 2, 0.4, 1); } else { p.mark(pts, "B", 0, 1, 0.5); p.mark(pts.map(([x, y]) => [x + 0.5, y]), "B", 3, 0.25, 0.8); } }
  // Bands from +8, one more every few levels.
  const bands = k.lv >= 18 ? 4 : k.lv >= 16 ? 3 : k.lv >= 13 ? 2 : k.lv >= 8 ? 1 : 0;
  for (let i = 0; i < bands; i++) { const [x, y] = a.wrap ? [0, a.wrap[i]] : at(0.04 + i * 0.12), w = a.wrapw || hw + 3; p.mark([[x - w, y - 0.75], [x + w, y - 0.75]], "T", 0, 0.45, 0.9); p.mark([[x - w, y], [x + w, y]], "T", 2, 1.05, 1); p.mark([[x - w, y + 0.32], [x + w, y + 0.32]], "T", 3, 0.3, 1); }
  // Runes from +11.
  const runes = a.runes === false ? 0 : k.lv >= 20 ? 5 : k.lv >= 18 ? 4 : k.lv >= 13 ? 3 : k.lv >= 11 ? k.lv - 10 : 0, q = Math.min(1.2, L * 0.05);
  for (let i = 0; i < runes; i++) {
    const [x, y] = at(0.34 + i * 0.15), put = l => { const m = l.map(([u, v]) => [x + u * q, y + v * q]); if (k.lv >= 15) p.mark(m, "J", 0, 0.95, 0.9); p.mark(m, k.lv >= 15 ? "W" : "J", 2, 0.4, 1); if (k.lv < 15) p.shine(); };
    // One family of signs per weapon: rings, chevrons, diamonds or crosses.
    [[Array.from({ length: 13 }, (_, j) => [Math.sin(j * Math.PI / 6), Math.cos(j * Math.PI / 6)])], [[[-1, -0.7], [0, 0.7], [1, -0.7]]], [[[0, 1.1], [0.9, 0], [0, -1.1], [-0.9, 0], [0, 1.1]]], [[[-0.8, 0.8], [0.8, -0.8]], [[-0.8, -0.8], [0.8, 0.8]]]][k.style % 4].forEach(put);
  }
}

function emblem(p, k, a, motif) {
  const [x, y] = a.gem;
  if (k.lv >= 6 && k.lv < 10) { const r = 1.25 + (k.lv - 6) * 0.5; p.ellipse(x, y, r + 0.7, r + 0.7, "T"); p.ellipse(x, y, r, r, "J"); }
  if (k.lv >= 10) { p.motif(motif, x, y, 3 + (k.lv - 10) * 0.12); p.shine(); }
  // Splinters of light that float beside the weapon.
  const spots = [[-13, 13], [14, -4], [-16, -5], [12, 18], [-17, 4], [16, 8]], n = [0, 1, 2, 3, 3, 3, 4, 4, 5, 5, 6][k.lv - 10] || 0;
  for (let i = 0; i < n; i++) { const [u, v] = spots[(i + k.style) % 6], s = 1.6 + (k.lv - 11) * 0.06 - (i % 2) * 0.12; p.poly([[u, v + 2 * s], [u + 1.05 * s, v], [u, v - 2 * s], [u - 1.05 * s, v]], "J", "round", 0.1); p.shine(); }
}

export function renderSword(family, level) {
  const art = family.art, month = MONTHS[art.shape], base = { size: SIZE, stage: stageOf(level), level, tones: tones(art, level) };
  if (month) {
    const p = new Pen(month.rot, 1, 1);
    month.draw(p);
    return { ...base, look: "metal", ops: p.finish() };
  }
  const h = hash(family.id), st = stageOf(level);
  const k = { st, lv: level, style: h % 12, wing: (h >>> 5) % 4, halo: (h >>> 9) % 4, r: n => (hash(family.id + ":" + n) % 1000) / 1000 };
  const p = new Pen(ROT[art.shape] ?? 45, GIRTH[level] * (art.wid || 1), GROW[level] * Math.min(1.04, art.len || 1));
  // Anchors are needed before drawing (halo and tassel go behind), so the shape runs twice.
  const a = SHAPES[art.shape](new Pen(0, 1, 1), k);
  behind(p, k, a);
  wings(p, k, a);
  SHAPES[art.shape](p, k);
  details(p, k, a);
  emblem(p, k, a, art.motif);
  return { ...base, look: LOOK[art.shape] || "metal", ops: p.finish() };
}
