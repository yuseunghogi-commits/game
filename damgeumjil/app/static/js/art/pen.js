// A tiny software rasteriser for 48x48 indexed sprites. Pure code, no DOM.
// Shapes are drawn in "canonical" units: y runs along the weapon from the pommel (-27)
// to the tip (+27), x runs across it. The pen maps them to pixels with a rotation and a scale.
export const SIZE = 48;
const N = SIZE * SIZE;

// Palette layout (16 colours). Every material owns a fixed range, dark to light.
export const MAT = { B: [2, 3, 4, 5], T: [6, 7, 7, 8], G: [9, 10, 10, 11], J: [12, 13, 14, 14], W: [14, 15, 15, 15] };
export const OUTLINE = 1;
const DARKEST = [0, 1, 1, 2, 2, 3, 1, 6, 6, 1, 9, 9, 1, 12, 12, 13];

export class Pen {
  constructor(rot, sx, sy) {
    this.px = new Uint8Array(N);
    this.stamp = new Int32Array(N);
    this.id = 0;
    this.sx = sx;
    this.sy = sy;
    const a = rot * Math.PI / 180;
    this.sin = Math.sin(a);
    this.cos = Math.cos(a);
  }

  toPixel(x, y) {
    const X = x * this.sx, Y = y * this.sy;
    return [23.5 + X * this.cos + Y * this.sin, 23.5 + X * this.sin - Y * this.cos];
  }

  // test(x, y) returns false, or a number used by the "ridge" shading (-1 lit edge .. 1 dark edge).
  fill(test, mat, shade, box) {
    const { px, stamp, sx, sy, sin, cos } = this;
    const id = ++this.id;
    const hits = [], us = [];
    let x0 = 2, x1 = 45, y0 = 2, y1 = 45;
    if (box) {
      const c = [[box[0], box[1]], [box[2], box[1]], [box[0], box[3]], [box[2], box[3]]].map(([x, y]) => this.toPixel(x, y));
      x0 = Math.max(2, Math.floor(Math.min(...c.map(p => p[0]))) - 1);
      x1 = Math.min(45, Math.ceil(Math.max(...c.map(p => p[0]))) + 1);
      y0 = Math.max(2, Math.floor(Math.min(...c.map(p => p[1]))) - 1);
      y1 = Math.min(45, Math.ceil(Math.max(...c.map(p => p[1]))) + 1);
    }
    for (let py = y0; py <= y1; py++) {
      for (let qx = x0; qx <= x1; qx++) {
        const dx = qx - 23.5, dy = py - 23.5;
        const u = test((dx * cos + dy * sin) / sx, (dx * sin - dy * cos) / sy);
        if (u === false) continue;
        const i = py * SIZE + qx;
        stamp[i] = id;
        hits.push(i);
        us.push(u);
      }
    }
    if (mat === null) { for (const i of hits) px[i] = 0; return; }
    const ramp = MAT[mat];
    // Darken what the new part covers at its rim, so that overlapping parts stay readable.
    for (const i of hits) {
      for (const j of [i - 1, i + 1, i - SIZE, i + SIZE]) if (stamp[j] !== id && px[j]) { px[j] = DARKEST[px[j]]; stamp[j] = id - 0.5; }
    }
    for (let k = 0; k < hits.length; k++) {
      const i = hits[k];
      let tone;
      if (shade === "ridge") {
        const u = us[k];
        tone = u < -0.55 ? 3 : u < 0 ? 2 : u < 0.62 ? 1 : 0;
      } else if (typeof shade === "number") {
        tone = shade;
      } else {
        const lit = stamp[i - 1 - SIZE] !== id, dark = stamp[i + 1 + SIZE] !== id;
        tone = lit ? 3 : dark ? 0 : stamp[i + 2 + 2 * SIZE] !== id ? 1 : 2;
      }
      px[i] = ramp[tone];
    }
  }

  // Blade or shaft: half width w(t), centre line c(t), t from 0 at y0 to 1 at y1.
  lathe(y0, y1, w, mat, shade = "ridge", c = null) {
    const wf = typeof w === "function" ? w : () => w;
    const min = 0.72 / this.sx;
    this.fill((x, y) => {
      if (y < y0 || y > y1) return false;
      const t = (y - y0) / (y1 - y0);
      const r = wf(t);
      const [l, rr] = Array.isArray(r) ? r : [r, r];
      const d = x - (c ? c(t) : 0);
      const L = l < 0.15 ? l : Math.max(l, min), R = rr < 0.15 ? rr : Math.max(rr, min);
      return d < -L || d > R ? false : d < 0 ? d / L : d / R;
    }, mat, shade, [-24, y0, 24, y1]);
  }

  ellipse(cx, cy, rx, ry, mat, shade = "round") {
    this.fill((x, y) => ((x - cx) / rx) ** 2 + ((y - cy) / ry) ** 2 <= 1 ? (x - cx) / rx : false,
      mat, shade, [cx - rx, cy - ry, cx + rx, cy + ry]);
  }

  ring(cx, cy, r, w, mat, shade = "round", a0 = 0, a1 = 360) {
    this.fill((x, y) => {
      const d = Math.hypot(x - cx, y - cy);
      if (Math.abs(d - r) > w) return false;
      const a = (Math.atan2(y - cy, x - cx) * 180 / Math.PI + 720) % 360;
      return a1 - a0 >= 360 || (a - a0 + 720) % 360 <= a1 - a0 ? (d - r) / w : false;
    }, mat, shade, [cx - r - w, cy - r - w, cx + r + w, cy + r + w]);
  }

  poly(pts, mat, shade = "round") {
    const xs = pts.map(p => p[0]), ys = pts.map(p => p[1]);
    this.fill((x, y) => {
      let inside = false;
      for (let i = 0, j = pts.length - 1; i < pts.length; j = i++) {
        const [xi, yi] = pts[i], [xj, yj] = pts[j];
        if ((yi > y) !== (yj > y) && x < (xj - xi) * (y - yi) / (yj - yi) + xi) inside = !inside;
      }
      return inside ? 0 : false;
    }, mat, shade, [Math.min(...xs), Math.min(...ys), Math.max(...xs), Math.max(...ys)]);
  }

  rect(x0, y0, x1, y1, mat, shade = "round") {
    this.fill((x, y) => x >= x0 && x <= x1 && y >= y0 && y <= y1 ? 0 : false, mat, shade, [x0, y0, x1, y1]);
  }

  // Thick polyline whose half width goes from w0 to w1.
  stroke(pts, w0, mat, shade = "round", w1 = w0) {
    const seg = [];
    let total = 0;
    for (let i = 1; i < pts.length; i++) {
      const [ax, ay] = pts[i - 1], [bx, by] = pts[i];
      const len = Math.hypot(bx - ax, by - ay);
      seg.push([ax, ay, bx - ax, by - ay, len * len || 1, total, len]);
      total += len;
    }
    const xs = pts.map(p => p[0]), ys = pts.map(p => p[1]), m = Math.max(w0, w1) + 1;
    const min = 0.7 / this.sx;
    this.fill((x, y) => {
      for (const [ax, ay, dx, dy, l2, at, len] of seg) {
        const t = Math.min(1, Math.max(0, ((x - ax) * dx + (y - ay) * dy) / l2));
        const w = Math.max(min, w0 + (w1 - w0) * (at + t * len) / total);
        const ex = x - ax - t * dx, ey = y - ay - t * dy;
        if (ex * ex + ey * ey <= w * w) return ex / w;
      }
      return false;
    }, mat, shade, [Math.min(...xs) - m, Math.min(...ys) - m, Math.max(...xs) + m, Math.max(...ys) + m]);
  }

  // Thin detail line drawn only on top of pixels that already exist.
  mark(pts, mat, tone, only = null) {
    const c = MAT[mat][tone];
    for (let i = 1; i < pts.length; i++) {
      const [ax, ay] = this.toPixel(...pts[i - 1]), [bx, by] = this.toPixel(...pts[i]);
      const n = Math.max(1, Math.round(Math.max(Math.abs(bx - ax), Math.abs(by - ay))));
      for (let k = 0; k <= n; k++) {
        const j = Math.round(ay + (by - ay) * k / n) * SIZE + Math.round(ax + (bx - ax) * k / n);
        if (this.px[j] && (!only || only.includes(this.px[j]))) this.px[j] = c;
      }
    }
  }

  dot(x, y, mat, tone) { this.mark([[x, y], [x, y]], mat, tone); }

  hole(cx, cy, r) { this.ellipse(cx, cy, r, r, null); }

  // Bitmap centred on a canonical point, never rotated. "#" and "+" are two tones.
  stampBitmap(rows, x, y, mat = "J", outline = true) {
    const [cx, cy] = this.toPixel(x, y);
    const w = rows[0].length, h = rows.length;
    const ox = Math.min(45 - w + 1, Math.max(2, Math.round(cx - (w - 1) / 2)));
    const oy = Math.min(45 - h + 1, Math.max(2, Math.round(cy - (h - 1) / 2)));
    const on = (r, c) => r >= 0 && c >= 0 && r < h && c < w && rows[r][c] !== ".";
    for (let r = -1; r <= h; r++) for (let c = -1; c <= w; c++) {
      const i = (oy + r) * SIZE + ox + c;
      if (on(r, c)) this.px[i] = MAT[mat][rows[r][c] === "+" ? 3 : 1];
      else if (outline && oy + r > 1 && oy + r < 46 && ox + c > 1 && ox + c < 46 &&
        (on(r - 1, c) || on(r + 1, c) || on(r, c - 1) || on(r, c + 1))) this.px[i] = OUTLINE;
    }
  }

  outline() {
    const { px } = this, add = [];
    for (let i = SIZE; i < N - SIZE; i++) {
      if (px[i]) continue;
      if (px[i - 1] > 1 || px[i + 1] > 1 || px[i - SIZE] > 1 || px[i + SIZE] > 1) add.push(i);
    }
    for (const i of add) px[i] = OUTLINE;
  }
}
