// The living picture: scenery, weapon and everything that moves around it.
import { halo, pixels, seedOf, tonesOf, weapon } from "./paint.js";
import { SIZE } from "./pen.js";
import { hammer } from "./icons.js";
import { rnd, scene, twinkle } from "./scene.js";
import { stageOf } from "../fmt.js";
import { calm } from "../state.js";

const TAU = Math.PI * 2, BEAT = 340;

// Pictures that scrolled away give their memory back; a long chat would otherwise hold hundreds of them.
const near = new IntersectionObserver(es => es.forEach(e => e.target.stage.near(e.isIntersecting)));

export class Stage {
  constructor(canvas) { canvas.stage = this; near.observe(canvas); this.c = canvas; this.g = canvas.getContext("2d"); this.fx = null; this.last = 0; this.tick = this.tick.bind(this); }

  // Size in CSS pixels.
  fit(w, h) {
    this.box = [w, h];
    this.c.width = pixels(w); this.c.height = pixels(h); this.c.style.width = `${w}px`; this.c.style.height = `${h}px`;
    this.size = Math.round(Math.min(this.c.width, this.c.height) * 0.96); this.u = this.size / SIZE; this.glow = null;
    this.draw(performance.now());
  }

  near(yes) { if (yes && !this.c.width && this.box) this.fit(...this.box); else if (!yes && !this.raf) { this.c.width = this.c.height = 0; this.glow = this.mask = null; } }

  show(sword) { this.sword = sword; this.glow = null; this.draw(performance.now()); }
  start() { if (!this.raf) this.raf = requestAnimationFrame(this.tick); }
  stop() { cancelAnimationFrame(this.raf); this.raf = 0; }
  tick(t) {
    this.raf = requestAnimationFrame(this.tick);
    if (!this.c.isConnected) return this.stop();
    const lively = this.sword && !calm() && (this.sword.level >= 10 || this.sword.hidden);
    // Full speed while something happens, 24 pictures a second otherwise, none for a sword that just lies there.
    if (document.hidden || !(this.fx || this.dirty || lively) || (!this.fx && t - this.last < 40)) return;
    this.last = t; this.draw(t);
  }

  begin(fx) { this.fx = { at: performance.now(), ...fx }; this.dirty = true; }
  hammer(ms) { this.begin({ kind: "hammer", ms }); }
  // At most one flash per 400 ms, however fast somebody taps.
  flash() { const at = performance.now(), quick = at - (this.flashed || -1e9) < 400; if (!quick) this.flashed = at; if (calm() || quick) this.clear(); else this.begin({ kind: "flash", ms: 520 }); }
  shatter(sword) { const ms = calm() ? 400 : 760; this.begin({ kind: "shatter", ms, shards: calm() ? null : this.cut(sword) }); return ms; }
  clear() { this.fx = null; this.dirty = true; }

  // The weapon's place on the canvas.
  get x() { return Math.round((this.c.width - this.size) / 2); }
  get y() { return Math.round((this.c.height - this.size) / 2); }

  draw(now) {
    const { g, sword, u } = this, W = this.c.width, H = this.c.height;
    if (!sword || !u || !W) return;
    const t = calm() ? 0 : now / 1000, lv = sword.level, st = stageOf(lv), tone = tonesOf(sword), cx = W / 2, cy = H / 2;
    if (this.fx && this.fx.kind !== "hammer" && now - this.fx.at > this.fx.ms) this.fx = null;
    this.dirty = false;
    const fx = this.fx, kind = fx && fx.kind, p = fx ? (now - fx.at) / fx.ms : 0;
    g.globalAlpha = 1; g.globalCompositeOperation = "source-over";
    g.drawImage(scene(W, H, st, { month: sword.month, seed: seedOf(sword), hidden: sword.hidden }), 0, 0);
    if (st >= 3) this.rays(cx, cy, t, tone);
    if (lv >= 21) this.season(t, sword.month, tone, W, H, false);
    if (kind === "shatter") this.pieces(p, sword);
    else {
      if (lv >= 19) this.aura(cx, cy, t, tone, lv);
      const pic = weapon(sword, this.size), beat = kind === "hammer" && !calm() ? (now - fx.at) % BEAT : 999;
      const x = this.x + (beat < 80 ? (beat < 40 ? 1.2 : -0.8) * u : 0), y = this.y + (beat < 80 ? u * 0.9 : lv >= 10 && !kind ? Math.sin(t * 1.7) * u * 0.55 : 0);
      if (!this.glow) { this.glow = document.createElement("canvas"); const m = Math.round(u * 8); this.glow.width = this.glow.height = this.size + m * 2; this.pad = m; halo(this.glow.getContext("2d"), pic, sword, m, m, this.size); }
      g.globalAlpha = lv >= 10 ? 0.8 + 0.2 * Math.sin(t * 2.2) : 1; g.drawImage(this.glow, x - this.pad, y - this.pad); g.globalAlpha = 1;
      g.drawImage(pic, x, y);
      if (lv >= 10) this.gleam(pic, x, y, t);
      if (kind === "hammer" && !calm()) this.heat(pic, x, y, now - fx.at);
      if (lv >= 15) this.sparks(t, lv, tone, W, H);
      if (kind === "flash") this.burst(pic, x, y, cx, cy, p, tone);
    }
    if (lv >= 21) this.season(t, sword.month, tone, W, H, true);
    if (sword.hidden) this.corners(t, W, H, tone);
    if (kind === "hammer" && !calm()) this.swing(now - fx.at, cx, cy);
  }

  // Light that turns slowly behind the famous ones.
  rays(cx, cy, t, tone) {
    const { g } = this, R = Math.hypot(cx, cy);
    g.save(); g.translate(cx, cy); g.rotate(t * 0.12); g.globalCompositeOperation = "lighter"; g.globalAlpha = 0.2; g.fillStyle = tone.glow;
    for (let i = 0; i < 9; i++) { g.rotate(TAU / 9); g.beginPath(); g.moveTo(0, 0); g.lineTo(R, -R * 0.09); g.lineTo(R, R * 0.09); g.fill(); }
    g.restore();
  }

  // +19: two rings of light around the weapon, a second set of beads at +20.
  aura(cx, cy, t, tone, lv) {
    const { g, u } = this, R = u * 23.4;
    g.save(); g.translate(cx, cy); g.globalCompositeOperation = "lighter"; g.lineCap = "round";
    for (let k = 0; k < 2; k++) {
      g.save(); g.rotate(t * (k ? -0.5 : 0.35)); g.strokeStyle = k ? "#ffffff" : tone.J[2]; g.lineWidth = u * (k ? 0.28 : 0.7); g.globalAlpha = 0.55;
      for (let i = 0; i < 6; i++) { g.beginPath(); g.arc(0, 0, R - k * u * 1.7, i * TAU / 6, i * TAU / 6 + (k ? 0.5 : 0.8)); g.stroke(); }
      g.restore();
    }
    g.fillStyle = "#ffffff";
    const n = lv >= 20 ? 10 : 5;
    for (let i = 0; i < n; i++) { const a = t * 0.6 + i / n * TAU; g.globalAlpha = 0.5 + 0.4 * Math.sin(t * 3 + i * 2); twinkle(g, Math.cos(a) * R, Math.sin(a) * R, u * (i % 2 ? 1.2 : 2)); }
    g.restore();
  }

  // A streak of light runs over the weapon every few seconds.
  gleam(pic, x, y, t) {
    const q = t % 3.6 / 0.8;
    if (!t || q > 1) return;
    this.over(pic, x, y, g => { const n = this.size, a = (q * 1.8 - 0.4) * n * 2, f = g.createLinearGradient(a - n * 0.3, 0, a, n * 0.3); f.addColorStop(0, "rgb(255 255 255 / 0)"); f.addColorStop(0.5, "rgb(255 255 255 / .85)"); f.addColorStop(1, "rgb(255 255 255 / 0)"); g.fillStyle = f; });
  }
  // The metal warms up under the hammer.
  heat(pic, x, y, ms) { const h = Math.min(1, ms / 700), beat = ms % BEAT; this.over(pic, x, y, g => { g.fillStyle = `rgb(255 150 50 / ${(0.12 + 0.3 * h) * (beat < 160 ? 1 : 0.6)})`; }); }
  over(pic, x, y, colour) {
    const c = this.mask || (this.mask = document.createElement("canvas")), n = this.size; if (c.width !== n) c.width = c.height = n;
    const g = c.getContext("2d"); g.globalCompositeOperation = "source-over"; g.clearRect(0, 0, n, n); g.drawImage(pic, 0, 0); g.globalCompositeOperation = "source-in"; colour(g); g.fillRect(0, 0, n, n);
    this.g.drawImage(c, x, y);
  }

  // +15: embers drifting upwards.
  sparks(t, lv, tone, W, H) {
    const { g, u } = this;
    g.save(); g.globalCompositeOperation = "lighter";
    for (let i = 0; i < 7 + (lv - 15) * 2; i++) {
      const life = (t * (0.16 + rnd(i) * 0.16) + rnd(i + 50)) % 1, x = W * (0.08 + rnd(i + 9) * 0.84) + Math.sin(t * 1.6 + i) * u * 1.6, y = H * (1.04 - life * 1.05), r = u * (0.35 + rnd(i + 20) * 0.55);
      g.globalAlpha = Math.sin(life * Math.PI) * 0.95; g.fillStyle = i % 3 ? tone.glow : "#ffffff";
      if (i % 4) { g.beginPath(); g.arc(x, y, r, 0, TAU); g.fill(); } else twinkle(g, x, y, r * 3);
    }
    g.restore();
  }

  corners(t, W, H, tone) {
    const { g, u } = this, m = u * 4.6;
    g.save(); g.globalCompositeOperation = "lighter"; g.fillStyle = tone.glow;
    [[m, m], [W - m, m], [W - m, H - m], [m, H - m]].forEach(([x, y], i) => { const a = Math.max(0, Math.sin(t * 1.8 + i * 1.6)); g.globalAlpha = 0.25 + a * 0.75; twinkle(g, x, y, u * (1.4 + a * 2.2)); });
    g.restore();
  }

  // +21: beads of light run around the frame while the month falls, floats or rises through the picture.
  season(t, m, tone, W, H, front) {
    const { g, u } = this, b = u * 1.1;
    g.save();
    if (front) {
      g.strokeStyle = tone.T[0]; g.lineWidth = u * 1.9; g.strokeRect(b, b, W - b * 2, H - b * 2); g.strokeStyle = tone.T[2]; g.lineWidth = u * 0.95; g.strokeRect(b, b, W - b * 2, H - b * 2);
      const w = W - b * 2, h = H - b * 2, per = 2 * (w + h); g.fillStyle = "#ffffff"; g.shadowColor = tone.J[2]; g.shadowBlur = u * 2.4;
      for (let i = 0; i < 12; i++) { let d = (i / 12 * per + t * u * 6) % per, x = b, y = b; if (d < w) x += d; else if ((d -= w) < h) { x += w; y += d; } else if ((d -= h) < w) { x += w - d; y += h; } else y += h - (d - w); twinkle(g, x, y, u * (i % 3 ? 1.1 : 2.1)); }
      g.shadowBlur = 0;
    }
    const up = m === 1 || m === 3 || m === 5 || m === 8;
    for (let i = front ? 0 : 7; i < (front ? 5 : 16); i++) {
      const life = (t * (0.07 + rnd(i + m) * 0.09) + rnd(i * 3 + m)) % 1, y = H * ((up ? 1 - life : life) * 1.1 - 0.05), x = W * rnd(i + m * 7) + (m === 6 ? 0 : Math.sin(t * 0.9 + i) * u * 3), s = u * (front ? 1.7 : 1.1 + rnd(i) * 0.4);
      g.save(); g.translate(x, y); g.globalAlpha = (front ? 0.95 : 0.7) * Math.min(1, Math.sin(life * Math.PI) * 3); if (![6, 5, 9].includes(m)) g.rotate(t * (rnd(i) - 0.5) * 2 + i); g.scale(s, s); this.bit(m, i, tone); g.restore();
    }
    g.restore();
  }
  bit(m, i, tone) {
    const { g } = this, path = (c, l) => { g.fillStyle = c; g.beginPath(); l(); g.fill(); }, leaf = (c, w = 0.7) => path(c, () => { g.moveTo(0, -1.3); g.quadraticCurveTo(w * 1.6, 0, 0, 1.3); g.quadraticCurveTo(-w * 1.6, 0, 0, -1.3); }), dot = (c, r = 0.7) => path(c, () => g.arc(0, 0, r, 0, TAU));
    if (m === 1) twinkle((dot("#ffb84a", 0.4), g), 0, 0, 1.4);
    else if (m === 2 || m === 4) path(m === 2 ? "#ffffff" : i % 2 ? "#ffd0e2" : "#ff9cc2", () => { g.moveTo(0, 1.2); g.bezierCurveTo(-1.5, 0.2, -0.9, -1.4, 0, -0.7); g.bezierCurveTo(0.9, -1.4, 1.5, 0.2, 0, 1.2); });
    else if (m === 3) leaf(i % 2 ? "#a8e063" : "#dcff9e");
    else if (m === 5) { dot("rgb(255 190 90 / .35)", 1.3); dot("#ffe6a0", 0.6); }
    else if (m === 6) path("#bfeaff", () => { g.moveTo(0, -1.8); g.bezierCurveTo(1.2, 0, 0.9, 1, 0, 1); g.bezierCurveTo(-0.9, 1, -1.2, 0, 0, -1.8); });
    else if (m === 7) { g.fillStyle = i % 2 ? "#ffffff" : "#ffe9a0"; twinkle(g, 0, 0, 1.6); }
    else if (m === 8) { dot("#ffe08a", 0.5); g.globalAlpha *= 0.5; leaf("#fff6d0", 0.4); }
    else if (m === 9) { dot("rgb(255 240 190 / .3)", 1.4); dot("#fff6d0", 0.55); }
    else if (m === 10) path(i % 2 ? "#ff8a3a" : "#e2442c", () => { for (let k = 0; k < 10; k++) { const a = k / 10 * TAU, r = k % 2 ? 0.6 : 1.5; g[k ? "lineTo" : "moveTo"](Math.sin(a) * r, -Math.cos(a) * r); } });
    else if (m === 11) leaf("#eef6ff", 0.35);
    else { g.strokeStyle = "#ffffff"; g.lineWidth = 0.32; g.lineCap = "round"; g.beginPath(); for (let k = 0; k < 3; k++) { const a = k * Math.PI / 3; g.moveTo(Math.cos(a) * 1.4, Math.sin(a) * 1.4); g.lineTo(-Math.cos(a) * 1.4, -Math.sin(a) * 1.4); } g.stroke(); }
  }

  // Success: one white flash on the weapon, a ring of light and splinters flying out.
  burst(pic, x, y, cx, cy, p, tone) {
    const { g, u } = this, e = 1 - (1 - p) ** 3;
    if (p < 0.5) this.over(pic, x, y, q => { q.fillStyle = `rgb(255 255 255 / ${0.9 * (1 - p * 2)})`; });
    g.save(); g.globalCompositeOperation = "lighter"; g.globalAlpha = 1 - p; g.strokeStyle = tone.glow; g.lineWidth = u * 2.4 * (1 - p) + 1; g.beginPath(); g.arc(cx, cy, u * (8 + e * 24), 0, TAU); g.stroke();
    for (let i = 0; i < 16; i++) { const a = i / 16 * TAU + rnd(i) * 0.3, d = u * (9 + e * (12 + rnd(i + 4) * 16)); g.fillStyle = i % 2 ? "#ffffff" : tone.glow; twinkle(g, cx + Math.cos(a) * d * 1.2, cy + Math.sin(a) * d, u * (1 + rnd(i + 8) * 2.4) * (1 - p * 0.6)); }
    g.restore();
  }

  // Cut the picture into uneven splinters, ready to fly.
  cut(sword) {
    const n = 7, size = this.size, pic = weapon(sword, size), pt = (i, j) => [(i + (i && i < n ? (rnd(i * 13 + j * 7) - 0.5) * 0.75 : 0)) * size / n, (j + (j && j < n ? (rnd(i * 5 + j * 17 + 3) - 0.5) * 0.75 : 0)) * size / n], out = [];
    for (let i = 0; i < n; i++) for (let j = 0; j < n; j++) {
      const q = [pt(i, j), pt(i + 1, j), pt(i + 1, j + 1), pt(i, j + 1)];
      for (const tri of (i + j) % 2 ? [[q[0], q[1], q[2]], [q[0], q[2], q[3]]] : [[q[0], q[1], q[3]], [q[1], q[2], q[3]]]) {
        const xs = tri.map(a => a[0]), ys = tri.map(a => a[1]), x = Math.floor(Math.min(...xs)), y = Math.floor(Math.min(...ys)), w = Math.ceil(Math.max(...xs)) - x, h = Math.ceil(Math.max(...ys)) - y;
        const c = document.createElement("canvas"); c.width = Math.max(1, w); c.height = Math.max(1, h); const g = c.getContext("2d");
        g.beginPath(); tri.forEach(([a, b], k) => g[k ? "lineTo" : "moveTo"](a - x, b - y)); g.closePath(); g.save(); g.clip(); g.drawImage(pic, -x, -y); g.restore();
        out.push({ c, tri, x: x + w / 2, y: y + h / 2, w, h, i: out.length });
      }
    }
    return out;
  }
  pieces(p, sword) {
    const { g, u, fx, size } = this;
    if (!fx.shards) { g.globalAlpha = Math.max(0, 1 - p); g.drawImage(weapon(sword, size), this.x, this.y); g.globalAlpha = 1; return; }
    g.save(); g.translate(this.x, this.y);
    const q = Math.max(0, (p - 0.24) / 0.76), shake = p < 0.24 ? Math.sin(p * 90) * u * 0.6 : 0;
    for (const s of fx.shards) {
      const dx = s.x - size / 2, dy = s.y - size / 2, vx = dx * 1.5 + (rnd(s.i) - 0.5) * u * 26, vy = dy * 0.7 - u * (8 + rnd(s.i + 7) * 20);
      g.save(); g.globalAlpha = 1 - q ** 2.4; g.translate(s.x + shake + vx * q, s.y + vy * q + u * 46 * q * q); g.rotate((rnd(s.i + 3) - 0.5) * 9 * q); g.drawImage(s.c, -s.w / 2, -s.h / 2); g.restore();
    }
    if (p < 0.34) { // cracks of light before it gives way
      const grown = Math.min(1, p / 0.2); const pic = weapon(sword, size); this.over(pic, shake, 0, m => { m.globalCompositeOperation = "source-over"; m.clearRect(0, 0, size, size); m.strokeStyle = "#ffffff"; m.lineWidth = u * 0.38; m.beginPath(); for (const s of fx.shards) if (Math.hypot(s.x - size / 2, s.y - size / 2) < size * 0.62 * grown) s.tri.forEach(([a, b], k) => m[k ? "lineTo" : "moveTo"](a, b)); m.stroke(); m.globalCompositeOperation = "destination-in"; m.drawImage(pic, 0, 0); m.globalCompositeOperation = "source-over"; m.fillStyle = "rgb(0 0 0 / 0)"; });
    }
    g.restore();
  }

  swing(ms, cx, cy) {
    const { g, u } = this, beat = ms % BEAT, hit = beat < 90, up = hit ? 0 : Math.sin(Math.min(1, (beat - 90) / 200) * Math.PI / 2) * Math.min(1, (BEAT - beat) / 60), n = Math.round(u * 30), pic = hammer(n);
    g.save(); g.translate(cx + u * 19, cy + u * 10); g.rotate(up * 0.95 - 0.12); g.drawImage(pic, -n * 0.92, -n * 0.92); g.restore();
    if (beat < 170) {
      const q = beat / 170, x = cx - u * 1.5, y = cy - u * 6, k = Math.floor(ms / BEAT) * 11;
      g.save(); g.globalCompositeOperation = "lighter"; g.globalAlpha = 1 - q; g.fillStyle = "#fff2c0"; if (hit) twinkle(g, x, y, u * (11 - q * 8));
      g.strokeStyle = "#ffc04a"; g.lineCap = "round"; g.lineWidth = u * 0.6;
      for (let i = 0; i < 14; i++) { const a = rnd(i + k) * TAU, d = u * (4 + q * (9 + rnd(i + k + 5) * 13)), l = u * 2.4 * (1 - q); g.beginPath(); g.moveTo(x + Math.cos(a) * d, y + Math.sin(a) * d * 0.8); g.lineTo(x + Math.cos(a) * (d + l), y + Math.sin(a) * (d + l) * 0.8); g.stroke(); }
      g.restore();
    }
  }
}
