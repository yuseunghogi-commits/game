// Turns the outlines from render.js into a painted picture on a canvas, and caches the result.
import { SIZE } from "./pen.js";
import { hash, renderSword, stageOf } from "./render.js";
import { MOTIFS } from "./motifs.js";
import { scene } from "./scene.js";

const trace = (g, pts, hole) => { g.beginPath(); for (const l of hole ? [pts, hole] : [pts]) { l.forEach(([x, y], i) => i ? g.lineTo(x, y) : g.moveTo(x, y)); g.closePath(); } };
const line = (g, pts) => { g.beginPath(); pts.forEach(([x, y], i) => i ? g.lineTo(x, y) : g.moveTo(x, y)); };
const stops = (q, list) => { for (const [t, c] of list) q.addColorStop(t, c); return q; };
const box = pts => { let x0 = 99, y0 = 99, x1 = -99, y1 = -99; for (const [x, y] of pts) { if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y; } return [x0, y0, x1, y1]; };

function skin(g, op, c, metal) {
  const [x0, y0, x1, y1] = box(op.pts), w = x1 - x0, h = y1 - y0;
  if (op.k === "tube") {
    const [a, b] = op.a[0] + op.a[1] <= op.b[0] + op.b[1] ? [op.a, op.b] : [op.b, op.a];
    return stops(g.createLinearGradient(...a, ...b), metal ? [[0, c[1]], [0.18, c[3]], [0.3, c[3]], [0.46, c[2]], [0.78, c[1]], [0.93, c[0]], [1, c[1]]] : [[0, c[1]], [0.24, c[3]], [0.5, c[2]], [0.85, c[1]], [1, c[0]]]);
  }
  if (op.k === "ball") return stops(g.createRadialGradient(op.c[0] - op.r * 0.34, op.c[1] - op.r * 0.4, op.r * 0.04, op.c[0] - op.r * 0.1, op.c[1] - op.r * 0.12, op.r * 1.18), [[0, c[3]], [0.32, c[2]], [0.72, c[1]], [1, c[0]]]);
  const m = Math.max(w, h) * 0.5, cx = (x0 + x1) / 2, cy = (y0 + y1) / 2, q = Math.min(w, h) * 0.18;
  return stops(g.createLinearGradient(cx - m * 0.8 + q, cy - m * 0.8 + q, cx + m * 0.8 - q, cy + m * 0.8 - q), metal ? [[0, c[3]], [0.3, c[2]], [0.44, c[3]], [0.52, c[2]], [0.8, c[1]], [1, c[0]]] : [[0, c[3]], [0.42, c[2]], [0.8, c[1]], [1, c[0]]]);
}

// A blade: lit face, dark face, a bright cutting edge and light running along the steel.
function ridge(g, op, c, metal) {
  const a = op.spine[0], b = op.spine[op.spine.length - 1], along = l => stops(g.createLinearGradient(...b, ...a), l);
  g.fillStyle = along(metal ? [[0, "#ffffff"], [0.16, c[3]], [0.42, c[2]], [0.55, c[3]], [0.72, c[2]], [1, c[2]]] : [[0, c[3]], [0.5, c[2]], [1, c[2]]]); trace(g, op.pts); g.fill();
  g.fillStyle = along(metal ? [[0, c[2]], [0.3, c[1]], [0.5, c[0]], [0.62, c[1]], [1, c[0]]] : [[0, c[2]], [0.5, c[1]], [1, c[0]]]); trace(g, op.right); g.fill();
}

function surface(g, op, look, c, dark) {
  const [x0, y0, x1, y1] = box(op.pts), l = Math.hypot(x1 - x0, y1 - y0);
  if (look === "wood" && l > 8) {
    g.strokeStyle = c[0]; g.lineWidth = 0.22; g.globalAlpha = 0.32;
    for (let i = -7; i < 8; i++) { g.beginPath(); for (let t = 0; t <= 24; t++) { const u = t / 24 * 60 - 30, v = i * 1.25 + Math.sin(u * 0.3 + i * 1.7) * 0.42, x = 24 + u * dark.cos + v * dark.sin, y = 24 - u * dark.sin + v * dark.cos; t ? g.lineTo(x, y) : g.moveTo(x, y); } g.stroke(); }
  }
  if (look === "glass") { g.globalAlpha = 0.4; g.strokeStyle = "#ffffff"; g.lineWidth = 1.1; trace(g, op.pts, op.inner); g.stroke(); }
  g.globalAlpha = 1;
}

function motif(g, op, tones, s) {
  const [x, y] = op.c, r = op.r, disc = (q, f) => { g.beginPath(); g.arc(x, y, q, 0, 7); g.fillStyle = f; g.fill(); };
  g.save(); g.shadowColor = "rgb(12 4 28 / .6)"; g.shadowBlur = 1.4 * s; g.shadowOffsetY = 0.5 * s; disc(r * 1.28, tones.T[0]); g.restore();
  disc(r * 1.2, stops(g.createLinearGradient(x - r, y - r, x + r, y + r), [[0, tones.T[3]], [0.5, tones.T[2]], [1, tones.T[1]]])); disc(r * 0.98, tones.T[0]);
  disc(r * 0.9, stops(g.createRadialGradient(x, y + r * 0.3, 0, x, y, r), [[0, tones.J[1]], [1, tones.J[0]]]));
  g.save(); g.translate(x, y); g.scale(r * 0.68, r * 0.68); g.shadowColor = tones.J[2]; g.shadowBlur = s * 1.4;
  for (const [pts, light] of MOTIFS[op.name]) { trace(g, pts); g.fillStyle = light ? "#ffffff" : tones.J[3]; g.fill(); g.shadowBlur = 0; if (!light) { g.strokeStyle = tones.J[0]; g.lineWidth = 0.07; g.stroke(); } }
  g.restore();
}

// s: device pixels per unit. Returns a transparent canvas with the finished weapon.
function build(sword, size) {
  const c = document.createElement("canvas"), g = c.getContext("2d"), s = size / SIZE, fine = s >= 2.4, t = sword.tones;
  c.width = c.height = size; g.scale(s, s); g.lineJoin = "round"; g.lineCap = "round";
  const on = (x, y) => Math.hypot(y[0] - x[0], y[1] - x[1]), axis = sword.ops.reduce((m, o) => o.spine && (!m || on(o.spine[0], o.spine[o.spine.length - 1]) > on(m[0], m[m.length - 1])) ? o.spine : m, null);
  const dir = axis ? [axis[axis.length - 1][0] - axis[0][0], axis[0][1] - axis[axis.length - 1][1]] : [1, 1], dl = Math.hypot(...dir) || 1, grain = { cos: dir[0] / dl, sin: dir[1] / dl };
  for (const op of sword.ops) {
    if (op.k === "motif") { motif(g, op, t, s); continue; }
    const tone = t[op.mat];
    if (op.k === "cut") { g.globalCompositeOperation = "destination-out"; trace(g, op.pts); g.fillStyle = "#000"; g.fill(); g.globalCompositeOperation = "source-atop"; g.strokeStyle = t.ink; g.lineWidth = 0.55; g.stroke(); g.globalCompositeOperation = "source-over"; continue; }
    if (op.k === "line" || op.k === "spot") {
      g.save(); g.globalCompositeOperation = "source-atop"; g.globalAlpha = op.alpha ?? 1; if (op.lit) { g.shadowColor = t.J[2]; g.shadowBlur = s * 1.6; }
      if (op.k === "line") { line(g, op.pts); g.strokeStyle = tone[op.tone]; g.lineWidth = Math.max(op.w, 0.9 / s); g.stroke(); } else { trace(g, op.pts); g.fillStyle = tone[op.tone]; g.fill(); }
      g.restore(); continue;
    }
    const look = op.mat === "B" ? sword.look : op.mat === "T" ? "metal" : op.mat === "J" ? "gem" : "soft", metal = look === "metal" && op.k !== "flat";
    // The part throws a soft shadow on whatever lies below it.
    g.save(); g.globalCompositeOperation = "source-atop"; g.shadowColor = "rgb(12 4 28 / .75)"; g.shadowBlur = 1.5 * s; g.shadowOffsetX = 0.3 * s; g.shadowOffsetY = 0.6 * s; g.fillStyle = tone[0]; trace(g, op.pts, op.inner); g.fill("evenodd"); g.restore();
    if (op.k !== "flat") { g.strokeStyle = t.ink; g.lineWidth = Math.max(0.62, 1.1 / s); trace(g, op.pts, op.inner); g.stroke(); }
    if (op.lit) { g.save(); g.shadowColor = tone[2]; g.shadowBlur = 3 * s; g.fillStyle = tone[2]; g.fill("evenodd"); g.restore(); }
    if (op.k === "ridge") ridge(g, op, tone, metal);
    else { g.fillStyle = op.k === "flat" ? tone[op.tone] : op.lit ? skin(g, op, [tone[1], tone[2], tone[2], tone[3]], false) : skin(g, op, tone, metal); trace(g, op.pts, op.inner); g.fill("evenodd"); }
    if (op.k === "flat") continue;
    // Edges: light catches the upper left, the lower right turns away.
    g.save(); trace(g, op.pts, op.inner); g.clip("evenodd");
    if (fine) surface(g, op, look, tone, grain);
    const b = Math.min(0.42, 0.08 * Math.min(...(([x0, y0, x1, y1]) => [x1 - x0, y1 - y0])(box(op.pts))) + 0.1);
    if (op.k === "ridge") {
      g.strokeStyle = "#ffffff"; g.globalAlpha = 0.95; g.lineWidth = 0.75; line(g, op.edge); g.stroke(); g.globalAlpha = 0.55; g.lineWidth = 0.3; line(g, op.spine); g.stroke();
      g.strokeStyle = tone[3]; g.globalAlpha = 0.6; g.lineWidth = 0.55; line(g, op.back); g.stroke();
    } else {
      g.globalAlpha = 0.5; g.strokeStyle = tone[0]; g.lineWidth = b * 2; g.translate(-b, -b); trace(g, op.pts, op.inner); g.stroke();
      g.globalAlpha = look === "cloth" ? 0.45 : 0.85; g.strokeStyle = metal || look === "gem" || look === "glass" ? "#ffffff" : tone[3]; g.lineWidth = b * 1.5; g.translate(b * 1.9, b * 1.9); trace(g, op.pts, op.inner); g.stroke(); g.translate(-b * 0.9, -b * 0.9);
      if (op.k === "ball" && (metal || look === "gem" || look === "glass")) { g.globalAlpha = 0.9; g.fillStyle = "#ffffff"; g.beginPath(); g.ellipse(op.c[0] - op.r * 0.36, op.c[1] - op.r * 0.42, op.r * 0.2, op.r * 0.13, -0.7, 0, 7); g.fill(); }
    }
    g.restore();
  }
  // One light for the whole picture.
  g.globalCompositeOperation = "source-atop"; g.fillStyle = stops(g.createLinearGradient(8, 6, 40, 44), [[0, "rgb(255 250 235 / .2)"], [0.45, "rgb(255 255 255 / 0)"], [1, "rgb(18 6 44 / .34)"]]); g.fillRect(0, 0, SIZE, SIZE);
  return c;
}

// Finished pictures are kept, but never more than about 40 MB of them: phones give canvases little memory.
class Shelf {
  constructor(room) { this.map = new Map(); this.room = room; this.used = 0; }
  get(key, make, cost) {
    let e = this.map.get(key);
    if (e) this.map.delete(key);
    else {
      e = { v: make() }; e.cost = cost(e.v); this.used += e.cost;
      for (const [k, old] of this.map) { if (this.used <= this.room) break; this.map.delete(k); this.used -= old.cost; }
    }
    this.map.set(key, e);
    return e.v;
  }
}
const drawings = new Shelf(400), pictures = new Shelf(1e7), area = c => c.width * c.height;
const drawing = s => drawings.get(`${s.family}:${s.level}`, () => renderSword({ id: s.family, art: s.art }, s.level), () => 1);
export const weapon = (s, size) => pictures.get(`${s.family}:${s.level}:${size}`, () => build(drawing(s), size), area);
export const seedOf = s => hash(s.family);
export const tonesOf = s => drawing(s).tones;
export const pixels = (css, most = 3) => Math.max(1, Math.round(css * Math.min(most, window.devicePixelRatio || 1)));
export { build };

// Only the outline, for things not found yet.
function outline(s, size, colour) {
  const c = document.createElement("canvas"), g = c.getContext("2d"); c.width = c.height = size; g.scale(size / SIZE, size / SIZE); g.fillStyle = g.strokeStyle = colour; g.lineWidth = 0.7; g.lineJoin = "round";
  for (const op of drawing(s).ops) {
    if (op.k === "line" || op.k === "spot") continue;
    if (op.k === "motif") { g.beginPath(); g.arc(...op.c, op.r * 1.28, 0, 7); g.fill(); continue; }
    g.globalCompositeOperation = op.k === "cut" ? "destination-out" : "source-over"; trace(g, op.pts, op.inner); g.fill("evenodd"); if (op.k !== "cut") g.stroke();
  }
  return c;
}

// The light around the outline of a weapon: a thin rim at every level, a real glow from +10.
export function halo(g, pic, s, x, y, size, strength = 1) {
  const u = size / SIZE, st = stageOf(s.level);
  g.save(); g.shadowColor = tonesOf(s).glow; g.shadowBlur = u * (st >= 2 ? 2.6 + (s.level - 10) * 0.42 : 1.1); g.globalAlpha = strength * (st >= 2 ? 0.8 : 0.7);
  g.drawImage(pic, x, y, size, size); g.restore();
}

// Paint a weapon into a canvas of w x h CSS pixels. back: with its scenery. locked: only a dark outline.
export function paint(canvas, s, { w = 48, h = w, back = true, locked = false, fill = 0.96, most = 3 } = {}) {
  const W = pixels(w, most), H = pixels(h, most), size = Math.round(Math.min(W, H) * fill), x = Math.round((W - size) / 2), y = Math.round((H - size) / 2), g = canvas.getContext("2d");
  canvas.width = W; canvas.height = H; canvas.style.width = `${w}px`; canvas.style.height = `${h}px`;
  if (locked) return g.drawImage(outline(s, size, "#4a4160"), x, y);
  const pic = weapon(s, size);
  if (back) g.drawImage(scene(W, H, stageOf(s.level), { month: s.month, seed: seedOf(s), hidden: s.hidden && w >= 90 }), 0, 0);
  halo(g, pic, s, x, y, size); g.drawImage(pic, x, y);
}
