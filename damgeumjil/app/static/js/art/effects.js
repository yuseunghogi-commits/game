// The animated stage around the big sword. Works on a grid of 72x56 "art pixels".
import { sprite } from "./paint.js";
import { HAMMER, HAMMER_COLOURS } from "./icons.js";
import { calm } from "../state.js";

const W = 72, H = 56, OX = 12, OY = 4, FRAME = 1000 / 12;
const r = n => { const x = Math.sin(n * 127.1) * 43758.5453; return x - Math.floor(x); };

export class Stage {
  constructor(canvas) {
    this.c = canvas;
    this.g = canvas.getContext("2d");
    this.fx = null;
    this.last = 0;
    this.tick = this.tick.bind(this);
  }

  // Largest whole-number scale (in device pixels) that fits the given box.
  fit(cssW, cssH) {
    const dpr = window.devicePixelRatio || 1;
    this.s = Math.max(1, Math.floor(Math.min(cssW * dpr / W, cssH * dpr / H)));
    this.c.width = W * this.s; this.c.height = H * this.s;
    this.c.style.width = `${W * this.s / dpr}px`; this.c.style.height = `${H * this.s / dpr}px`;
    this.draw(performance.now());
  }

  show(sword) { this.sword = sword; this.sp = sprite(sword.family, sword.art, sword.level); this.draw(performance.now()); }
  start() { if (!this.raf) this.raf = requestAnimationFrame(this.tick); }
  stop() { cancelAnimationFrame(this.raf); this.raf = 0; }
  tick(t) {
    this.raf = requestAnimationFrame(this.tick);
    if (!this.c.isConnected) return this.stop();
    if (t - this.last >= FRAME && !document.hidden) { this.last = t; this.draw(t); }
  }

  hammer(ms) { this.fx = { kind: "hammer", at: performance.now(), ms }; }
  // At most one flash per 400 ms, however fast somebody taps.
  flash() { const at = performance.now(), quick = at - (this.flashed || -1e9) < 400; if (!quick) this.flashed = at; this.fx = calm() || quick ? null : { kind: "flash", at: performance.now(), ms: 260 }; }
  shatter(sword) { this.fx = { kind: "shatter", at: performance.now(), ms: calm() ? 400 : 620, sp: sprite(sword.family, sword.art, sword.level) }; return this.fx.ms; }
  clear() { this.fx = null; }

  px(x, y, colour, w = 1, h = 1) { this.g.fillStyle = colour; this.g.fillRect(Math.round(x) * this.s, Math.round(y) * this.s, w * this.s, h * this.s); }

  draw(now) {
    const { g, sp, sword, s } = this;
    if (!sp || !s) return;
    const t = calm() ? 0 : now / 1000, lv = sword.level, gem = sp.palette[13], light = sp.palette[14];
    if (this.fx && now - this.fx.at > this.fx.ms && this.fx.kind !== "hammer") this.fx = null;
    const fx = this.fx, p = fx ? (now - fx.at) / fx.ms : 0;
    g.clearRect(0, 0, this.c.width, this.c.height);
    g.imageSmoothingEnabled = false;
    if (sword.hidden) this.frame(t, light);
    if (lv >= 21) this.month(t, sword.month, gem, light);
    if (!(fx && fx.kind === "shatter")) {
      if (lv >= 10) this.glow(t, lv, light);
      if (lv >= 19) this.aura(t, gem, light, lv);
    }
    if (fx && fx.kind === "shatter") this.pieces(fx.sp, p);
    else {
      const lift = fx && fx.kind === "hammer" ? (((now - fx.at) % 340) < 90 && !calm() ? 1 : 0) : 0;
      g.drawImage(sp.canvas, OX * s, (OY + lift) * s, 48 * s, 48 * s);
      if (lv >= 15) this.sparks(t, lv, light, gem);
    }
    if (fx && fx.kind === "hammer") this.swing(now - fx.at);
    if (fx && fx.kind === "flash" && p < 0.4) { g.globalAlpha = 0.85 - p * 2; g.globalCompositeOperation = "source-atop"; this.px(0, 0, "#ffffff", W, H); g.globalAlpha = 1; g.globalCompositeOperation = "source-over"; }
  }

  // +10: ordered-dither halo that breathes slowly.
  glow(t, lv, colour) {
    const R = 19 + (lv - 10) * 0.5 + Math.sin(t * 1.6) * 1.6;
    this.g.globalAlpha = 0.3 + (lv - 10) * 0.02;
    for (let y = 0; y < H; y += 2) for (let x = 0; x < W; x += 2) {
      const d = Math.hypot(x - 36, y - 28) / R;
      if (d < 1 && (((x >> 1) * 5 + (y >> 1) * 3) % 8) / 8 > d * d * 1.05) this.px(x, y, colour, 2, 2);
    }
    this.g.globalAlpha = 1;
  }

  // +15: sparks drifting upwards.
  sparks(t, lv, light, gem) {
    const n = 5 + (lv - 15) * 2;
    for (let i = 0; i < n; i++) {
      const life = (t * (0.22 + r(i) * 0.2) + r(i + 50)) % 1, x = 10 + r(i + 9) * 52 + Math.sin(t * 2 + i) * 2, y = 52 - life * 48;
      this.px(x, y, i % 3 ? light : gem, life < 0.5 && i % 2 ? 2 : 1, life < 0.5 && i % 2 ? 2 : 1);
    }
  }

  // +19: a turning crown of light behind the sword.
  aura(t, gem, light, lv) {
    const n = lv >= 20 ? 24 : 16;
    for (let i = 0; i < n; i++) {
      const a = i / n * Math.PI * 2 + t * 0.35, R = i % 2 ? 26.5 : 24;
      const x = 36 + Math.cos(a) * R * 1.2, y = 28 + Math.sin(a) * R;
      if (y > 1 && y < H - 3) this.px(x, y, i % 2 ? light : gem, 2, i % 2 ? 2 : 3);
    }
  }

  // Hidden types carry their own frame at every level.
  frame(t, colour) {
    const k = Math.floor(t * 4) % 4;
    for (const [x, y, dx, dy] of [[1, 1, 1, 1], [70, 1, -1, 1], [1, 54, 1, -1], [70, 54, -1, -1]]) {
      for (let i = 0; i < 9; i++) { this.px(x + dx * i, y, colour); this.px(x, y + dy * i, colour); if (i < 5) { this.px(x + dx * (i + 2), y + dy * 2, "#ffffff"); this.px(x + dx * 2, y + dy * (i + 2), "#ffffff"); } }
      this.px(x + dx * (10 + k), y, "#ffffff"); this.px(x, y + dy * (10 + k), "#ffffff");
    }
  }

  // +21: a frame that belongs to the month. Border beads run around while the season falls.
  month(t, m, gem, light) {
    const per = 2 * (W + H) - 8, at = d => { d = ((d % per) + per) % per; if (d < W - 2) return [d, 0]; d -= W - 2; if (d < H - 2) return [W - 2, d]; d -= H - 2; return d < W - 2 ? [W - 2 - d, H - 2] : [0, H - 2 - (d - W + 2)]; };
    for (let d = 0; d < per; d += 4) { const lit = Math.floor(d / 4 + t * 6) % (4 + m % 4) === 0; this.px(...at(d), lit ? "#ffffff" : gem, 2, 2); }
    const shape = [["##", "##"], ["#.#", ".#.", "#.#"], ["#.", "##"], [".#", "##"], ["##", "##", ".#"], ["#", "#", "#"], [".#.", "###", ".#."], [".#.", "#.#", ".#."], ["##.", "###", ".##"], ["#.#", "###", ".#."], ["#...#", ".#.#.", "..#.."], ["#.#", ".#.", "#.#"]][m - 1];
    const up = m === 1 || m === 3 || m === 5 || m === 8;
    for (let i = 0; i < 12; i++) {
      const life = (t * (0.1 + r(i + m) * 0.12) + r(i * 3 + m)) % 1, y = 3 + (up ? 1 - life : life) * 46, x = 4 + r(i + m * 7) * 60 + (m === 6 ? 0 : Math.sin(t + i) * 3);
      shape.forEach((row, ry) => [...row].forEach((ch, rx) => { if (ch === "#") this.px(x + rx, y + ry, i % 3 ? light : gem); }));
    }
  }

  // The sword breaks into its own pixels.
  pieces(sp, p) {
    const { g } = this;
    if (calm()) { g.globalAlpha = Math.max(0, 1 - p); g.drawImage(sp.canvas, OX * this.s, OY * this.s, 48 * this.s, 48 * this.s); g.globalAlpha = 1; return; }
    if (p < 0.16) { g.drawImage(sp.canvas, OX * this.s, OY * this.s, 48 * this.s, 48 * this.s); for (let i = 0; i < 26; i++) this.px(OX + 24 + (i - 13) * 0.9 + (r(i) - 0.5) * 3, OY + 8 + i * 1.3, "#ffffff"); return; }
    const q = (p - 0.16) / 0.84;
    g.globalAlpha = 1 - q * q;
    for (let y = 0; y < 48; y += 2) for (let x = 0; x < 48; x += 2) {
      const v = sp.pixels[y * 48 + x] || sp.pixels[y * 48 + x + 1];
      if (!v) continue;
      const i = y * 48 + x, vx = (x - 24) * 0.9 + (r(i) - 0.5) * 26, vy = -10 - r(i + 7) * 24;
      this.px(OX + x + vx * q, OY + y + vy * q + 54 * q * q, sp.palette[v], 2, 2);
    }
    g.globalAlpha = 1;
  }

  swing(ms) {
    if (calm()) return;
    const beat = ms % 340, hit = beat < 90, up = Math.min(1, Math.max(0, (beat - 90) / 190));
    const bx = hit ? 38 : 38 + up * 11, by = hit ? 14 : 14 - up * 11;
    HAMMER.forEach((row, y) => [...row].forEach((ch, x) => { if (ch !== ".") this.px(bx + x * 1.6, by + y * 1.6, HAMMER_COLOURS[ch], 2, 2); }));
    if (hit) for (let i = 0; i < 9; i++) { const a = r(i + Math.floor(ms / 340) * 11) * 6.28, d = 4 + beat / 9; this.px(39 + Math.cos(a) * d, 28 + Math.sin(a) * d * 0.7, i % 2 ? "#ffcf4a" : "#ffffff", 2, 2); }
  }
}
