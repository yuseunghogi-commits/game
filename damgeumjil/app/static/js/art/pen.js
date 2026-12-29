// A vector brush. Shapes are drawn in "canonical" units: y runs along the weapon from the
// pommel (-27) to the tip (+27), x runs across it. The pen turns every stroke into plain points
// inside a 48x48 box. Pure code, no DOM: paint.js decides how a finished list looks on a canvas.
export const SIZE = 48;
const { sin, cos, PI, hypot, abs, min, max, ceil } = Math;

// A soft line through the given points (Catmull-Rom).
export function smooth(pts, closed = false, n = 8) {
  const k = pts.length, out = [], at = i => closed ? pts[(i + k) % k] : pts[max(0, min(k - 1, i))];
  if (k < 3) return pts;
  for (let i = 0; i < (closed ? k : k - 1); i++) {
    const [a, b, c, d] = [at(i - 1), at(i), at(i + 1), at(i + 2)];
    for (let j = 0; j < n; j++) {
      const t = j / n, q = v => 0.5 * (2 * b[v] + (c[v] - a[v]) * t + (2 * a[v] - 5 * b[v] + 4 * c[v] - d[v]) * t * t + (3 * b[v] - a[v] - 3 * c[v] + d[v]) * t * t * t);
      out.push([q(0), q(1)]);
    }
  }
  if (!closed) out.push(pts[k - 1]);
  return out;
}

// A polygon whose corners are softened by at most r.
export function rounded(pts, r) {
  const k = pts.length, out = [];
  if (!r) return pts;
  for (let i = 0; i < k; i++) {
    const p = pts[i], a = pts[(i + k - 1) % k], b = pts[(i + 1) % k];
    const la = hypot(a[0] - p[0], a[1] - p[1]) || 1, lb = hypot(b[0] - p[0], b[1] - p[1]) || 1, q = min(r, la / 2.2, lb / 2.2);
    const s = [p[0] + (a[0] - p[0]) * q / la, p[1] + (a[1] - p[1]) * q / la], e = [p[0] + (b[0] - p[0]) * q / lb, p[1] + (b[1] - p[1]) * q / lb];
    for (let j = 0; j <= 4; j++) { const t = j / 4, u = 1 - t; out.push([u * u * s[0] + 2 * u * t * p[0] + t * t * e[0], u * u * s[1] + 2 * u * t * p[1] + t * t * e[1]]); }
  }
  return out;
}

const oval = (cx, cy, rx, ry, n = 36) => Array.from({ length: n }, (_, i) => [cx + cos(i / n * 2 * PI) * rx, cy + sin(i / n * 2 * PI) * ry]);

export class Pen {
  constructor(rot, sx, sy) {
    this.ops = [];
    this.sx = sx; this.sy = sy;
    const a = rot * PI / 180;
    this.sin = sin(a); this.cos = cos(a);
  }

  at([x, y]) {
    const X = x * this.sx, Y = y * this.sy;
    return [24 + X * this.cos + Y * this.sin, 24 + X * this.sin - Y * this.cos];
  }
  all(pts) { return pts.map(p => this.at(p)); }
  add(op) { this.ops.push(op); }

  // Any closed outline. kind: "bevel" (raised plate) or "flat" with a tone 0-3. mat null cuts a hole.
  shape(pts, mat, shade = "round", inner = null) {
    const op = { k: mat === null ? "cut" : typeof shade === "number" ? "flat" : "bevel", pts: this.all(pts), mat };
    if (typeof shade === "number") op.tone = shade;
    if (inner) op.inner = this.all(inner);
    this.add(op);
  }
  poly(pts, mat, shade = "round", r = 0.45) { this.shape(rounded(pts, r), mat, shade); }
  curve(pts, mat, shade = "round") { this.shape(smooth(pts, true), mat, shade); }
  rect(x0, y0, x1, y1, mat, shade = "round", r = 0.4) { this.poly([[x0, y0], [x1, y0], [x1, y1], [x0, y1]], mat, shade, r); }

  // An almond from a to b, w wide: feathers, petals, leaves, tongues of fire. bend pushes the belly sideways.
  leaf([ax, ay], [bx, by], w, mat, { bend = 0, rib = true, shade = "round", belly = 0.42 } = {}) {
    const dx = bx - ax, dy = by - ay, l = hypot(dx, dy) || 1, nx = -dy / l, ny = dx / l;
    const p = (t, o) => [ax + dx * t + nx * (o + bend * sin(PI * t)), ay + dy * t + ny * (o + bend * sin(PI * t))];
    const wide = t => w * (t < belly ? sin(PI / 2 * t / belly) ** 0.8 : max(0, cos(PI / 2 * (t - belly) / (1 - belly))) ** 1.15), L = [], R = [];
    for (let i = 0; i <= 14; i++) { const t = i / 14; L.push(p(t, wide(t))); R.unshift(p(t, -wide(t))); }
    this.shape([...L, ...R.slice(1, -1)], mat, shade);
    if (rib) this.mark([p(0.06, 0), p(0.45, 0), p(0.86, 0)], mat, 0, 0.28, 0.55);
  }

  // Blade or shaft: half width w(t), centre line c(t), t from 0 at y0 to 1 at y1.
  // "ridge" gives a blade with a lit and a dark face, "tube" something round.
  lathe(y0, y1, w, mat, shade = mat === "G" || mat === "T" ? "tube" : "ridge", c = null) {
    const wf = typeof w === "function" ? w : () => w, n = max(6, min(64, ceil(abs(y1 - y0) * 1.8))), thin = 0.5 / this.sx;
    const L = [], R = [], S = [];
    for (let i = 0; i <= n; i++) {
      const t = i / n, y = y0 + (y1 - y0) * t, r = wf(t), [l, rr] = Array.isArray(r) ? r : [r, r], x = c ? c(t) : 0;
      const fat = v => abs(v) < 0.15 || v < 0 ? v : max(v, thin);
      L.push([x - fat(l), y]); R.push([x + fat(rr), y]); S.push([l < 0 ? x - l : rr < 0 ? x + rr : x, y]);
    }
    const pts = this.all([...L, ...R.slice().reverse()]);
    if (typeof shade === "number") return this.add({ k: "flat", pts, mat, tone: shade });
    if (shade === "round") return this.add({ k: "bevel", pts, mat });
    if (shade === "tube") {
      let m = 0; for (let i = 0; i <= n; i++) if (R[i][0] - L[i][0] > R[m][0] - L[m][0] + 0.01) m = i;
      return this.add({ k: "tube", pts, mat, a: this.at(L[m]), b: this.at(R[m]) });
    }
    this.add({ k: "ridge", pts, mat, right: this.all([...S, ...R.slice().reverse()]), spine: this.all(S), edge: this.all(L), back: this.all(R) });
  }

  ellipse(cx, cy, rx, ry, mat, shade = "round") {
    const pts = this.all(oval(cx, cy, rx, ry));
    if (mat === null) return this.add({ k: "cut", pts });
    if (typeof shade === "number") return this.add({ k: "flat", pts, mat, tone: shade });
    this.add({ k: "ball", pts, mat, c: this.at([cx, cy]), r: max(rx * this.sx, ry * this.sy) });
  }
  hole(cx, cy, r) { this.ellipse(cx, cy, r, r, null); }

  // Angles in degrees, counter-clockwise from +x.
  ring(cx, cy, r, w, mat, shade = "round", a0 = 0, a1 = 360) {
    const turn = a1 - a0 >= 360 ? 360 : (a1 - a0 + 720) % 360;
    if (turn === 360) return this.shape(oval(cx, cy, r + w, r + w, 56), mat, shade, oval(cx, cy, r - w, r - w, 56));
    const n = max(8, ceil(turn / 7)), out = [], inn = [];
    for (let i = 0; i <= n; i++) { const a = (a0 + turn * i / n) * PI / 180, q = w * min(1, 0.25 + min(i, n - i) * 0.5); out.push([cx + cos(a) * (r + q), cy + sin(a) * (r + q)]); inn.unshift([cx + cos(a) * (r - q), cy + sin(a) * (r - q)]); }
    this.shape([...out, ...inn], mat, shade);
  }

  // A line with body; its half width goes from w0 to w1. Three or more points make a soft curve unless sharp.
  stroke(pts, w0, mat, shade = "round", w1 = w0, sharp = false) {
    const c = pts.length > 2 && !sharp ? smooth(pts, false, 7) : pts, n = c.length, L = [], R = [], at = [0];
    for (let i = 1; i < n; i++) at.push(at[i - 1] + hypot(c[i][0] - c[i - 1][0], c[i][1] - c[i - 1][1]));
    const dir = i => { const [a, b] = [c[max(0, i)], c[min(n - 1, i + 1)]], l = hypot(b[0] - a[0], b[1] - a[1]) || 1; return [(b[0] - a[0]) / l, (b[1] - a[1]) / l]; };
    for (let i = 0; i < n; i++) {
      const [ax, ay] = dir(max(0, i - 1)), [bx, by] = dir(min(n - 2, i)), mx = ax + bx, my = ay + by, l = hypot(mx, my) || 1;
      const nx = -my / l, ny = mx / l, w = max(0.32, w0 + (w1 - w0) * at[i] / at[n - 1]) / max(0.45, nx * -ay + ny * ax);
      L.push([c[i][0] + nx * w, c[i][1] + ny * w]); R.unshift([c[i][0] - nx * w, c[i][1] - ny * w]);
    }
    const cap = (p, [dx, dy], w) => w < 0.35 ? [] : [-0.7, 0, 0.7].map(a => [p[0] + (dx * cos(a) + dy * sin(a)) * w, p[1] + (dy * cos(a) - dx * sin(a)) * w]);
    const s = dir(0);
    this.shape([...L, ...cap(c[n - 1], dir(n - 2), w1), ...R, ...cap(c[0], [-s[0], -s[1]], w0)], mat, shade);
  }

  // Detail lines and dots that only show on top of what is already there.
  mark(pts, mat, tone, w = 0.42, alpha = 0.9) { this.add({ k: "line", pts: this.all(pts), mat, tone, w: w * (this.sx + this.sy) / 2, alpha }); }
  dot(x, y, mat, tone, r = 0.6) { this.add({ k: "spot", pts: this.all(oval(x, y, r, r * this.sx / this.sy, 14)), mat, tone }); }
  // An upright emblem from motifs.js.
  motif(name, x, y, r, seat = true) { this.add({ k: "motif", name, c: this.at([x, y]), r, seat }); }
  // Marks everything drawn since `from` (an index) as shining by itself.
  shine(from = this.ops.length - 1) { for (let i = from; i < this.ops.length; i++) this.ops[i].lit = true; }

  // Centre the picture and shrink it if some part would leave the box.
  finish(room = 44.6) {
    let x0 = 99, y0 = 99, x1 = -99, y1 = -99;
    const see = ([x, y], r = 0) => { x0 = min(x0, x - r); x1 = max(x1, x + r); y0 = min(y0, y - r); y1 = max(y1, y + r); };
    for (const o of this.ops) if (o.k === "motif") see(o.c, o.r * 1.28); else if (o.k !== "cut" && o.k !== "line" && o.k !== "spot") o.pts.forEach(p => see(p));
    const s = min(1, room / max(x1 - x0, y1 - y0)), cx = (x0 + x1) / 2, cy = (y0 + y1) / 2, f = ([x, y]) => [24 + (x - cx) * s, 24 + (y - cy) * s];
    return this.ops.map(o => {
      const q = { ...o };
      for (const k of ["pts", "inner", "right", "spine", "edge", "back"]) if (o[k]) q[k] = o[k].map(f);
      for (const k of ["a", "b", "c"]) if (o[k]) q[k] = f(o[k]);
      for (const k of ["r", "w"]) if (o[k]) q[k] = o[k] * s;
      return q;
    });
  }
}
