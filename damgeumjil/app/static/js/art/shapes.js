// One hand-designed weapon per entry. k = { st: stage 0-4, lv, r(n): stable random 0-1, style }.
// Every shape returns anchors that the shared decoration pass uses:
//   span: [y0, y1, halfWidth]  where runes and grooves go      gem: [x, y]  emblem position
//   wrap, wrapw: heights and half width of the bands when the span is a bad place for them
//   runes: false where a groove and signs would not read
//   tail: [x, y] tassel position     wing: [y, halfWidth] side ornaments     c: centre line of the span
import { smooth } from "./pen.js";
const { sin, cos, PI, min, max, abs } = Math;
const taper = (w, tip = 0.15, pow = 1) => t => w * min(1, (1 - t) / tip) ** pow;
const both = f => { f(-1); f(1); };
const D = PI / 180;
// Points on a circle; degrees run clockwise from "up".
export const arc = (cx, cy, r, a0, a1, n = 24, ry = r) => Array.from({ length: n + 1 }, (_, i) => { const a = (a0 + (a1 - a0) * i / n) * D; return [cx + sin(a) * r, cy + cos(a) * ry]; });

function grip(p, k, y0 = -12, y1 = -23, w = 1.5) {
  p.lathe(y1, y0, t => w * (1 + 0.12 * sin(t * PI)), "G");
  if (k.lv >= 2) for (let y = y1 + 1.2; y < y0 - 0.6; y += 2.2) p.mark([[-w * 1.1, y + 1.3], [w * 1.1, y]], k.st >= 2 ? "T" : "G", k.st >= 2 ? 2 : 0, 0.5, 0.85);
  const r = 1.8 + k.st * 0.35;
  if (k.st >= 1) { p.ellipse(0, y1 - 1, r, r, "T"); if (k.st >= 2) p.ellipse(0, y1 - 1, r * 0.52, r * 0.52, "J"); }
  else if (k.lv >= 3) p.rect(-1.9, y1 - 1.2, 1.9, y1 + 0.8, "T");
  return [0, y1 - 2.2];
}

// Six guard families; each grows with the stage.
function guard(p, k, y, w, style = k.style % 6) {
  const g = w + [0.8, 2.8, 4.4, 5.8, 7][k.st];
  if (k.st === 0) { p.rect(-g, y - 1, g, y + 1, k.lv >= 4 ? "T" : "G", "round", 0.7); return; }
  const arm = (dy, w1 = 0.5) => both(d => p.stroke([[0, y], [d * g * 0.55, y + dy * 0.25], [d * g, y + dy]], 1.7, "T", "round", w1));
  if (style === 0) { p.rect(-g, y - 1, g, y + 1, "T", "round", 0.6); both(d => p.rect(d * g - 0.9, y - 1.7, d * g + 0.9, y + 1.7, "T")); }
  else if (style === 1) arm(4.4 + k.st * 0.5);
  else if (style === 2) arm(-4 - k.st * 0.5);
  else if (style === 3) { p.ellipse(0, y, g, 2.2, "T"); p.ellipse(0, y + 0.2, g * 0.62, 1.2, "T", 0); }
  else if (style === 4) { p.stroke([[-g, y + 3.4], [-g * 0.5, y + 0.4], [g * 0.5, y - 0.4], [g, y - 3.4]], 1.5, "T", "round", 1.5); }
  else p.curve([[-g, y + 3], [-g * 0.5, y + 0.2], [0, y - 2.4], [g * 0.5, y + 0.2], [g, y + 3], [g * 0.45, y + 1.8], [0, y + 2.2], [-g * 0.45, y + 1.8]], "T");
  if (k.st >= 2 && (style === 1 || style === 2)) both(d => p.ellipse(d * g, y + (style === 1 ? 4.4 + k.st * 0.5 : -4 - k.st * 0.5), 1.2, 1.2, "J"));
}

export const SHAPES = {
  // --- swords -------------------------------------------------------------------
  ruler(p, k) {
    const w = 3.3, top = k.st >= 2 ? [[-w, 23], [-w * 0.2, 27.4], [w, 22]] : [[-w, 25.5], [w, 25.5]];
    p.poly([[-w, -10], ...top, [w, -10]], "B", "round", 0.3);
    p.poly([[w - 1.1, -10], [w - 1.1, k.st >= 2 ? 23.4 : 25.2], [w, k.st >= 2 ? 22 : 25.2], [w, -10]], "T", 3, 0);
    for (let y = -8, i = 0; y < 22; y += 1.6, i++) p.mark([[w, y], [i % 5 ? w - 1.7 : w - 3.4, y]], "G", 0, 0.3, 0.9);
    if (k.st >= 1) p.rect(-w - 0.3, 17, w + 0.3, 19, "T");
    p.hole(-1.2, 21, 0.8);
    const tail = grip(p, k); guard(p, k, -11, 3.4, 0);
    return { span: [-6, 15, 1.2], gem: [0, -11], tail, wing: [-6, 3.4] };
  },
  rapier(p, k) { // three streaks of rain, each one longer
    const g = [3.6, 4.2, 4.8, 5.4, 6][k.st], streak = t => 1.5 * sin(PI * min(1, 0.25 + t * 0.75)) ** 0.7;
    p.lathe(-9, 14 + k.st * 0.8, streak, "B", "ridge", t => -g + t * 1.1); p.lathe(-9, 6 + k.st, streak, "B", "ridge", t => g - t * 1.1);
    p.lathe(-9, 27, t => 2.2 * min(1, (1 - t) / 0.3) ** 0.9, "B");
    const tail = grip(p, k, -12, -23, 1.5);
    p.stroke([[-g - 3, -5], [-g, -9.6], [0, -11.4], [g, -9.6], [g + 3, -5]], 0.8, "T", "round", 0.8); p.curve([[-g - 1, -9.4], [0, -13.6], [g + 1, -9.4], [0, -8.6]], "T");
    if (k.st >= 1) for (const [x, y] of [[-g + 1.2, 19 + k.st], [g - 1.2, 11 + k.st]]) p.curve([[x, y + 3], [x + 1.5, y - 0.3], [x, y - 1.6], [x - 1.5, y - 0.3]], "J");
    return { span: [-5, 18, 0.7], gem: [0, -11], tail, wing: [-9, g + 1.6] };
  },
  bamboo(p, k) {
    const nodes = [-19, -9, 1, 11, 20];
    p.lathe(-26, 25, t => { const y = -26 + 51 * t; return 2.2 + max(0, 0.75 - abs(nodes.reduce((a, n) => abs(y - n) < abs(a) ? y - n : a, 9))) * 0.7; }, "B", "tube");
    p.poly([[-4, 28], [4, 28], [4, 17.4]], null, 0, 0); p.poly([[-2.2, 24.4], [2.1, 19.5], [1.2, 19.2], [-2.1, 23]], "B", 3, 0.2);
    for (const n of nodes.slice(0, 4)) { p.mark([[-3, n], [0, n - 0.35], [3, n]], "B", 0, 0.6); p.mark([[-3, n + 0.7], [0, n + 0.35], [3, n + 0.7]], "B", 3, 0.3); }
    const spray = (x, y, d, l) => { p.leaf([x, y], [x + d * l, y + l * 0.9], 1.5, "T", { bend: d * -0.7 }); p.leaf([x, y], [x + d * l * 0.95, y + l * 0.25], 1.3, "T", { bend: d * -0.5 }); };
    spray(2, 11, 1, 7 + k.st); if (k.st >= 1) spray(-2, 1, -1, 7 + k.st); if (k.st >= 2) spray(2, -9, 1, 6 + k.st); if (k.st >= 3) spray(-2, 16, -1, 7);
    p.lathe(-24, -12, 2.6, "G"); for (let y = -23; y < -12.5; y += 1.8) p.mark([[-2.6, y], [2.6, y + 0.9]], "G", 0, 0.4);
    if (k.st >= 1) { p.rect(-3, -13, 3, -11.2, "T"); p.rect(-3, -25, 3, -23.4, "T"); }
    return { span: [-6, 15, 0.8], gem: [0, -9], tail: [0, -26], wing: [-7, 2.6] };
  },
  crescentguard(p, k) {
    p.lathe(-9, 27, t => 3 * min(1, (1 - t) / 0.3) ** 0.85, "B");
    const tail = grip(p, k), r = 7 + k.st * 1.5;
    p.shape([...arc(0, -7, r, 65, 295, 40), ...arc(0, -7 + r * 0.42, r * 0.99, 268, 92, 36)], "T");
    if (k.st >= 2) for (const a of [110, 145, 215, 250]) p.ellipse(sin(a * D) * r * 0.86, -7 + cos(a * D) * r * 0.86, 0.75, 0.75, "J");
    return { span: [-3, 19, 1.2], gem: [0, -11], tail, wing: [-1, 3] };
  },
  flamberge(p, k) {
    p.lathe(-10, 27, t => 3.1 * min(1, (1 - t) / 0.25) ** 0.9, "B", "ridge", t => sin(t * 21) * 1.8 * min(1, (1 - t) * 4));
    const tail = grip(p, k);
    if (k.st >= 2) both(d => { p.leaf([d * 2, -10], [d * (6.4 + k.st), -1 + k.st], 1.7, "J", { bend: d * -1.4, rib: false }); });
    guard(p, k, -11, 3.4, 1);
    return { span: [-6, 19, 0.8], gem: [0, -11], tail, wing: [-6, 4], c: t => sin((t * 25 + 4) / 37 * 21) * 1.6 };
  },
  icicle(p, k) {
    const n = 1 + k.st;
    for (let i = n; i >= 1; i--) both(d => p.lathe(-9, (d > 0 ? 9 : 5) + 3 - i * 3, t => 1.7 * (1 - t) ** 0.8, "B", "ridge", t => d * (i * 2.4 + 0.9 + t * 0.6)));
    p.lathe(-11, 27, t => 4.4 * (1 - t) ** 0.72 + 0.35 * sin(t * 26) * (1 - t), "B");
    p.curve([[-4 - n * 2.2, -9], [-2 - n * 1.4, -12.6], [0, -13], [2 + n * 1.4, -12.6], [4 + n * 2.2, -9], [2, -8.2], [-2, -8.6]], "T");
    return { span: [-4, 15, 1], gem: [0, -11], tail: grip(p, k, -13), wing: [-9, 4 + n * 2] };
  },
  leafblade(p, k) {
    p.lathe(-10, 27, t => 1.6 + 3.8 * sin(PI * min(1, t * 0.95 + 0.02) ** 1.25) - (t > 0.86 ? (t - 0.86) * 11 : 0), "B");
    for (let i = 0; i < 6; i++) both(d => p.mark([[0, -4 + i * 4.2], [d * 2, -1.8 + i * 4.2], [d * 4.2, -0.6 + i * 4.2]], "B", 0, 0.24, 0.55));
    const tail = grip(p, k);
    if (k.st < 1) p.rect(-4, -12, 4, -10, "T", "round", 0.8);
    else both(d => { p.leaf([0, -11.4], [d * (6 + k.st * 0.9), -8 + k.st * 0.5], 1.7, "T", { bend: d * 0.8 }); if (k.st >= 3) p.leaf([0, -11.4], [d * 7, -15], 1.5, "T"); });
    const f = (x, y, r) => { for (let i = 0; i < 5; i++) { const a = i * 72 * D; p.leaf([x, y], [x + sin(a) * r, y + cos(a) * r], r * 0.42, "J", { rib: false, belly: 0.62 }); } p.dot(x, y, "W", 2, r * 0.24); };
    if (k.st >= 2) both(d => f(d * (5.4 + k.st * 0.5), -10, 2.6));
    return { span: [-2, 17, 1.8], gem: [0, -11], tail, wing: [-5, 3] };
  },
  // --- single-edged blades -----------------------------------------------------------
  cleaver(p, k) {
    p.poly([[-3.4, -9], [4, -9], [7, -6.4], [8, 20], [5.4, 24.8], [-3.4, 25.2]], "B", "round", 1.2);
    p.shape([...smooth([[4.6, -8], [7, -6.2], [7.6, 6], [8, 20], [5.6, 24.6]]), ...smooth([[4.6, 23], [5.9, 19], [5.4, 6], [4.8, -4]])], "B", 3); p.mark([[5.1, -5], [5.6, 6], [6.1, 19], [4.8, 23]], "B", 0, 0.28, 0.6);
    p.hole(-0.4, 21, 1.5); p.mark(arc(-0.4, 21, 1.9, 0, 360, 20), "B", 0, 0.4, 0.7);
    const tail = grip(p, k, -9, -23, 2); p.rect(-3, -11.2, 3, -8.4, "T");
    if (k.st >= 2) for (let i = 0; i < 2 + (k.st >= 4); i++) p.ring(-4.6, 4 + i * 5.4, 2, 0.55, "T");
    return { span: [-4, 14, 1.7], gem: [0, -9.6], tail, wing: [-7, 4] };
  },
  saber(p, k) {
    const c = t => 4 - 13 * (t - 0.32) ** 2 * 1.9;
    p.lathe(-11, 26, taper(3, 0.3, 0.8), "B", "ridge", c);
    const tail = grip(p, k, -12, -23, 1.5);
    p.stroke([[-3.4, -9.6], [0, -11], [4.6, -11.4], [6.4 + k.st * 0.7, -16], [4.4, -21.6], [0, -24]], 1.1 + k.st * 0.12, "T", "round", 0.7);
    if (k.st >= 2) p.stroke([[-2, -11], [-6, -9.6], [-7.4, -5.6], [-5.4, -4.4]], 1, "T", "round", 0.6);
    if (k.st >= 3) for (let i = 0; i < 3; i++) p.leaf([c(0.2 + i * 0.16) + 1.6, -3.6 + i * 6], [c(0.2 + i * 0.16) + 7, 0.6 + i * 6], 1.5, "B", { bend: 1.4, rib: false });
    return { span: [-6, 15, 1], gem: [0, -11], tail, wing: [-5, 4], c: t => c((5 + t * 21) / 37) };
  },
  broadsabre(p, k) {
    const c = t => -1 + 3.4 * t - 7.5 * max(0, t - 0.45) ** 1.4;
    p.lathe(-10, 26, t => [(2.4 + t) * min(1, (1 - t) / 0.12) ** 0.6, (2.4 + 5.2 * t ** 1.2) * min(1, (1 - t) / 0.32) ** 0.75], "B", "ridge", c);
    for (let i = 0; i < 1 + k.st; i++) p.ring(-4 + i * 0.3, 14 - i * 4.4, 1.9, 0.5, "T");
    if (k.st >= 1) for (let i = 0; i < 3; i++) { const y = 13 - i * 4.6; p.mark(smooth([[1.4, y - 1.6], [4, y], [7.4, y + 0.4]]), "G", 0, 1.5, 0.85); p.mark([[4, y], [7.4, y + 0.4]], "G", 0, 2.2, 0.85); }
    const tail = grip(p, k, -12, -23, 1.6); guard(p, k, -11, 3, 3);
    return { span: [-5, 12, 1.5], gem: [0, -11], tail, wing: [-6, 4], c: () => 0.6 };
  },
  katana(p, k) {
    const c = t => 1.5 - 6.5 * (t - 0.3) ** 2;
    p.lathe(-8, 27, taper(2.15, 0.14, 0.8), "B", "ridge", c);
    p.mark(Array.from({ length: 40 }, (_, i) => { const t = i / 41; return [c(t) + 0.7 + sin(i * 1.7) * 0.42, -8 + t * 35]; }), "W", 1, 0.34, 0.9);
    p.lathe(-26, -9, 1.7, "G"); for (let y = -25; y < -10.6; y += 2.6) { p.mark([[-1.7, y], [1.7, y + 1.9]], "T", 2, 0.55); p.mark([[1.7, y], [-1.7, y + 1.9]], "T", 3, 0.55); }
    p.ellipse(0, -8.6, 3.6 + k.st * 0.9, 1.9, "T"); p.rect(-1.8, -26.8, 1.8, -25, "T");
    if (k.st >= 2) both(d => p.leaf([d * 2, -8.6], [d * (6 + k.st), -4.6], 1.6, "J", { bend: d * -0.8 }));
    return { span: [-4, 19, 0.7], gem: [0, -9], tail: [0, -26.4], wing: [-3, 3], c: t => c((4 + t * 23) / 35) - 0.4 };
  },
  sashimi(p, k) { // long single-edged slicer, tip cut at a slant
    p.lathe(-8, 28, t => [1.6 + k.st * 0.12, (2.6 + k.st * 0.2) * min(1, (1.02 - t) / 0.3)], "B");
    p.mark([[1.4, -7], [1.6, 17]], "W", 1, 0.3); p.mark([[-0.5, -6], [-0.5, 20]], "B", 1, 0.3, 0.7);
    p.lathe(-25, -8, 2, "G"); p.rect(-2.4, -10.6, 2.4, -7.2, "T"); p.rect(-2.4, -26, 2.4, -23.6, "T");
    if (k.st >= 1) p.stroke([[1.4, -8], [4.4 + k.st * 0.6, -9], [5.6 + k.st * 0.8, -12], [4 + k.st * 0.6, -15 - k.st]], 1.1, "T", "round", 0.5);
    if (k.st >= 2) for (let i = 0; i < k.st - 1; i++) p.leaf([-1.4, 8 + i * 6], [-6 - k.st * 0.5, 3 + i * 6], 1.5, "B", { bend: -1, rib: false });
    return { span: [-4, 18, 0.5], gem: [0, -9], tail: [0, -26], wing: [-5, 2.6] };
  },
  // --- daggers ---------------------------------------------------------------------------
  pencil(p, k) {
    p.poly([[-3.7, 12], [3.7, 12], [0.8, 21], [-0.8, 21]], "R", 3, 0.2); p.poly([[-3.7, 12], [-1.2, 12], [-0.3, 21], [-0.8, 21]], "W", 1, 0.1); p.poly([[1.4, 12], [3.7, 12], [0.8, 21], [0.3, 21]], "R", 2, 0.1);
    p.poly([[-1.5, 19.2], [0, 18.6], [1.5, 19.2], [0.2, 24], [-0.2, 24]], "G", "round", 0.2);
    p.lathe(-18, 11, 3.7, "B", 2); p.poly([[-3.7, -18], [-1.3, -18], [-1.3, 12.6], [-2.5, 13.6], [-3.7, 11]], "B", 3, 0); p.poly([[1.3, -18], [3.7, -18], [3.7, 11], [2.5, 13.6], [1.3, 12.6]], "B", 1, 0); p.curve([[-1.3, 11], [0, 14], [1.3, 11], [0, 9]], "B", 2);
    p.rect(-3.9, -21, 3.9, -17, "G"); for (const y of [-20, -19, -18]) p.mark([[-3.9, y], [3.9, y]], "W", 0, 0.3, 0.6); p.poly([[-3.6, -21], [3.6, -21], [3.2, -25.6], [-3.2, -25.6]], "T", "round", 1.4);
    if (k.st >= 1) guard(p, k, -10, 3.8, 5);
    return { span: [-6, 9, 1], gem: [0, -10], tail: [0, -25], wing: [-8, 4] };
  },
  claw(p, k) {
    const n = k.st >= 2 ? 5 : 3, w = n * 2.5 + 2.4, fan = k.st >= 2 ? 4.5 : 6, line = o => [[o, -10], [o * 1.2 - 1, 4], [o * 1.15 + 1, 14], [o * 0.9 + 6, 23 - abs(o) * 0.5]];
    for (let i = 0; i < n; i++) p.stroke(line((i - (n - 1) / 2) * fan), 2.1, "B", "round", 0.2);
    p.curve([[-w, -10], [-w * 0.5, -7.2], [w * 0.5, -7.2], [w, -10], [w * 0.6, -14], [0, -15.6], [-w * 0.6, -14]], "T");
    for (let i = 0; i < n; i++) p.ellipse((i - (n - 1) / 2) * fan, -9.6, 1.2, 1.2, k.st >= 2 ? "J" : "G");
    p.lathe(-22, -14, 2.6, "G"); for (let y = -21; y < -15; y += 1.8) p.mark([[-2.6, y], [2.6, y + 0.8]], "G", 0, 0.4); p.rect(-4, -25, 4, -21.6, "T", "round", 1);
    const mid = smooth(line(0), false, 12);
    return { span: [-9, 15, 0.4], c: t => mid[Math.round(t * 0.72 * (mid.length - 1))][0], wrap: [-16.4, -18.2, -20, -14.8], wrapw: 3.4, gem: [0, -12], tail: [0, -25], wing: [-12, w - 1] };
  },
  paring(p, k) {
    if (k.st >= 1) { // the fruit itself, with a stalk and one leaf
      const x = -7.6 - k.st * 0.3, y = 5, r = 3.6 + k.st * 0.5; p.leaf([x + 0.2, y + r * 0.8], [x + 4, y + r * 1.9], 1.4, "G", { bend: -0.8 }); p.ellipse(x, y, r * 1.08, r, "T"); p.mark(arc(x, y + r * 0.8, r * 0.5, 110, 250, 10, r * 0.24), "T", 0, 0.6, 0.8); p.stroke([[x, y + r * 0.62], [x - 0.5, y + r * 1.6]], 0.45, "G"); p.dot(x - r * 0.42, y + r * 0.36, "W", 2, r * 0.2);
    }
    p.lathe(-7, 21, t => [2.4 * min(1, (1 - t) / 0.2), (4.4 - t) * min(1, (1.01 - t) / 0.55) ** 0.65], "B");
    p.lathe(-22, -7, t => 2.3 + sin(t * PI) * 0.8 - (t < 0.08 ? 0.5 : 0), "G"); for (const y of [-11, -14.5, -18]) p.ellipse(0, y, 0.75, 0.75, "T");
    p.rect(-3, -8.6, 4, -6, "T");
    // A single long peel curling off the edge.
    p.stroke([[3.4, 13], [7, 14.4], [8.8, 11], [6.4, 8], [8.6, 4.6], [6.6, 1.4], [8.4, -1.6], [7.2, -4.4]], 0.95, "T", "round", 0.35); p.mark(smooth([[4.4, 13.4], [7, 13.8], [8.2, 11], [6.2, 8]]), "W", 1, 0.3, 0.7);
    if (k.st >= 2) guard(p, k, -7, 3, 2);
    return { span: [-3, 13, 1.2], wrap: [-9.8, -12.6, -16.2, -19.6], wrapw: 3.3, gem: [0, -7.4], tail: [0, -23], wing: [-9, 3] };
  },
  stiletto(p, k) { // a street lamp turned upside down: the light sits in the guard
    p.lathe(-4, 27, t => 3 * (1 - t) ** 0.75, "B");
    p.lathe(-23, -14, 1.5, "G"); p.poly([[-2, -23], [2, -23], [3, -26.4], [-3, -26.4]], "T"); p.ring(0, -18.6, 1.9, 0.5, "T");
    const w = 5.4 + k.st * 0.6;
    p.poly([[-w - 1, -13], [w + 1, -13], [w - 1.4, -4], [-w + 1.4, -4]], "J"); p.shine();
    p.ellipse(0, -9, 1.9, 3, "W"); p.shine();
    both(d => p.stroke([[d * w * 0.98, -12.6], [d * (w - 1.4), -4]], 0.5, "T")); p.stroke([[0, -12.6], [0, -4]], 0.35, "T");
    p.curve([[-w - 2.8, -12.8], [0, -17], [w + 2.8, -12.8], [0, -12.2]], "T"); p.curve([[-w, -4.6], [0, -1.4], [w, -4.6], [0, -5]], "T");
    if (k.st === 1 || k.st === 2) both(d => p.stroke([[d * (w + 1), -13], [d * (w + 4), -9], [d * (w + 2.4), -3]], 0.9, "T", "round", 0.4));
    if (k.st >= 3) both(d => { p.leaf([d * (w - 1), -4.6], [d * (w + 5), 3], 1.7, "T", { bend: d * 1.2 }); p.leaf([d * (w - 2.6), -4], [d * (w + 0.6), 7], 1.5, "T", { bend: d * 0.8 }); });
    return { span: [0, 17, 0.8], wrap: [-15.2, -20.4, -21.8, -16.6], wrapw: 2.2, gem: [0, -9], tail: [0, -26], wing: [-15, 1.6] };
  },
  spider(p, k) {
    p.lathe(-4, 26, t => 3.1 * min(1, (1 - t) / 0.65) ** 0.75, "B");
    // Two, four, six, eight legs, spread like a fan.
    const legs = 1 + min(3, k.st);
    for (let i = legs - 1; i >= 0; i--) both(d => { const a = (-34 + i * 27) * D, u = d * cos(a), v = sin(a); p.stroke([[d * 1.6, -8], [u * 8.4, -7 + v * 8.4 + 2.6], [u * 12.8, -7 + v * 12.6 + 4], [u * 12.4, -7 + v * 13 + 9.4]], 1.15, "T", "round", 0.2, true); p.ellipse(u * 8.4, -7 + v * 8.4 + 2.6, 0.95, 0.95, "J"); });
    p.ellipse(0, -16.4, 4.2 + k.st * 0.4, 5.4 + k.st * 0.3, "G"); p.curve([[0, -13.4], [1.8, -15.2], [0.4, -16.4], [1.8, -19.2], [-1.8, -19.2], [-0.4, -16.4], [-1.8, -15.2]], "J"); if (k.st >= 2) p.shine();
    p.ellipse(0, -8, 4 + k.st * 0.3, 4.2, "T"); both(d => { p.ellipse(d * 1.3, -5.6, 0.8, 0.8, "J"); p.ellipse(d * 2.6, -6.6, 0.5, 0.5, "J"); });
    p.lathe(-26, -21, 1.1, "G");
    return { span: [-1, 17, 0.8], gem: [0, -9.4], tail: [0, -25.4], wing: [-19, 2] };
  },
  // --- greatswords ----------------------------------------------------------------------------
  slab(p, k) {
    p.poly([[-6.6, -9], [6.6, -9], [6.6, 21], [4.6, 26], [2.4, 26], [2.4, 23.2], [-2.4, 23.2], [-2.4, 26], [-4.6, 26], [-6.6, 21]], "B", "round", 0.8);
    p.rect(-4.9, -5.6, 4.9, 18, "B", 1, 0.8);
    for (let y = -4; y < 17; y += 2.7) p.stroke([[-4.6, y], [0, y - 0.6], [4.6, y]], 0.72, "B", "round", 0.72); if (k.st >= 2) p.poly([[-1.9, -5], [1.9, -5], [1.9, 16], [0, 18.6], [-1.9, 16]], "T", "round", 0.4);
    const tail = grip(p, k, -10, -23, 1.8), g = 7.6 + k.st * 0.6; p.rect(-g, -11.6, g, -8.4, "T", "round", 0.8);
    if (k.st >= 1) both(d => { p.ellipse(d * (g - 1.6), -10, 0.9, 0.9, "J"); });
    if (k.st >= 2) { p.rect(-7.3, 19, 7.3, 21.2, "T"); both(d => p.poly([[d * 6.6, 12], [d * (9 + k.st * 0.6), 17], [d * 6.6, 18.4]], "T")); }
    return { span: [-2, 14, 2.2], gem: [0, -10], tail, wing: [-6, 7] };
  },
  rock(p, k) {
    const j = i => (k.r(40 + i) - 0.5) * 3, L = [], R = [];
    for (let i = 0; i <= 7; i++) { const y = -9 + i * 4.7, w = [5, 6.8, 6, 7.2, 6.2, 6, 4.4, 2][i]; L.push([-w + j(i), y]); R.unshift([w + j(i + 9), y + 1]); }
    p.poly([...L, [j(20), 27], ...R], "B", "round", 0.5);
    const mid = i => [j(30 + i) * 0.6, -8 + i * 5];
    for (let i = 0; i < 6; i++) { p.poly([L[i], mid(i), L[i + 1]], "B", i % 2 ? 3 : 2, 0); p.poly([R[7 - i], mid(i), R[6 - i]], "B", i % 2 ? 0 : 1, 0); }
    for (let i = 0; i < 11; i++) p.dot((k.r(60 + i) - 0.5) * 9, -6 + i * 2.7, "B", 0, 0.35 + k.r(70 + i) * 0.5);
    const tail = grip(p, k, -9, -23, 1.8); guard(p, k, -10, 5, 0);
    if (k.st >= 2) { p.mark([[j(1), -6], [j(2) + 1.4, 1], [j(3) - 1.4, 7], [j(4) + 1, 13], [j(5), 20]], "J", 1, 0.9, 1); p.shine(); p.mark([[j(2) + 1.4, 1], [4.4, 4]], "J", 1, 0.6, 1); p.shine(); p.mark([[j(3) - 1.4, 7], [-4.6, 10.4]], "J", 1, 0.6, 1); p.shine(); }
    return { span: [-2, 16, 1.8], gem: [0, -10], tail, wing: [-6, 6] };
  },
  railblade(p, k) { // two rails on their sleepers, a locomotive's nose for a point
    for (let y = -7; y < 20; y += 4.4) p.rect(-7.4, y, 7.4, y + 2.4, "R", "round", 0.5);
    p.rect(-3.4, -10, 3.4, 21, "G", "round", 0.3); for (let y = -6; y < 20; y += 4.4) p.mark([[-3, y], [3, y]], "G", 3, 0.35, 0.6);
    both(d => { p.rect(d * 4.6 - 1.3, -10, d * 4.6 + 1.3, 22, "B", "round", 0.3); p.mark([[d * 4.6 - 0.3, -9], [d * 4.6 - 0.3, 21]], "W", 2, 0.35, 0.9); });
    p.poly([[-7, 18], [7, 18], [6, 23], [2.6, 27.6], [-2.6, 27.6], [-6, 23]], "T", "round", 1.2); p.rect(-7.6, 17, 7.6, 19.2, "B", "round", 0.5); p.ellipse(0, 22.6, 2.7, 2.7, "B"); p.ellipse(0, 22.6, 1.9, 1.9, "J"); if (k.st >= 1) p.shine();
    const tail = grip(p, k, -11, -23, 1.7), g = 7.2 + k.st * 0.6; p.rect(-g, -12.2, g, -8.8, "T", "round", 0.7);
    if (k.st >= 3) both(d => { const x = d * (g + 1); p.ellipse(x, -10.4, 3.8, 3.8, "B"); p.ellipse(x, -10.4, 2.8, 2.8, "T"); for (let i = 0; i < 3; i++) p.stroke([[x + sin(i * 60 * D) * 2.6, -10.4 + cos(i * 60 * D) * 2.6], [x - sin(i * 60 * D) * 2.6, -10.4 - cos(i * 60 * D) * 2.6]], 0.4, "B"); });
    return { span: [-5, 15, 0.5], gem: [0, -10.5], tail, wing: [-4, 6] };
  },
  whaleblade(p, k) {
    p.lathe(-10, 26, t => [2 + 4 * sin(PI * t ** 0.8), 2 + 5.8 * sin(PI * t ** 1.05)], "B", "tube");
    p.shape([...smooth([[2, -7], [6.6, 2], [7.6, 10], [6, 18], [1.4, 25]]), ...smooth([[1.6, 22], [3, 16], [2.6, 8], [1.6, 0]])], "T", 2);
    for (let i = 0; i < 5; i++) p.mark([[2.7 + i * 0.85, 0.5 + i], [3.3 + i * 0.9, 9], [2.6 + i * 0.75, 18.4 - i * 0.8]], "T", 0, 0.26, 0.6);
    p.mark([[2.8, 17], [0.4, 18.8], [-1.4, 21.4]], "B", 0, 0.45); p.ellipse(-1.6, 16.6, 1, 1, "G"); p.dot(-1.9, 16.9, "W", 2, 0.32);
    p.curve([[2, 5], [8 + k.st, 1], [11 + k.st, -5], [6, -3.4], [2, -1]], "B");
    p.lathe(-20, -8.6, t => 1.5 + t * 0.6, "B", "tube"); both(d => p.curve([[0, -19], [d * 4, -20], [d * (8.4 + k.st), -26.6], [d * 3.4, -25], [0, -22]], "B"));
    if (k.st >= 2) { p.stroke([[-3.4, 23], [-6, 27], [-10, 26], [-10.4, 22.6]], 0.75, "J", "round", 0.4); p.stroke([[-2.4, 24], [-2.6, 28], [1.4, 30], [4, 28]], 0.75, "J", "round", 0.4); }
    return { span: [-4, 12, 1.2], gem: [0, -8.6], tail: [0, -23], wing: [-6, 4], c: () => -1.8 };
  },
  // --- polearms ---------------------------------------------------------------------------------
  cornspear(p, k) {
    p.lathe(-27, 4, 1.25, "G");
    p.lathe(2, 26.6, t => 4.7 * min(1, (1 - t) / 0.5) ** 0.62 * min(1, t * 8 + 0.4), "B", "tube");
    for (let y = 3.4, r = 0; y < 25.4; y += 1.9, r++) { const w = 4.7 * min(1, (26.6 - y) / 12.3) ** 0.62; for (let i = -2; i <= 2; i++) { const x = (i + (r % 2 ? 0.5 : 0)) * w * 0.44; if (abs(x) < w * 0.94) { p.ellipse(x, y, w * 0.21, 0.9, "B", x < 0 ? 3 : 2); p.dot(x - w * 0.05, y + 0.25, "W", 1, 0.22); } } }
    const h = 9 + k.st * 1.6; if (k.st >= 1) for (const x of [-1.6, 0, 1.6]) p.stroke([[x * 0.4, 25], [x, 27.6], [x * 2.4, 29]], 0.3, "J", "round", 0.2);
    p.leaf([0, -2], [-7.4 - k.st * 0.5, 5 + h], 2.8, "T", { bend: 2 }); p.leaf([0, -2], [7.4 + k.st * 0.5, 3 + h], 2.8, "T", { bend: -2 }); p.leaf([0, -2], [1, 5 + h * 0.4], 2.2, "T");
    if (k.st >= 2) { p.leaf([0, -2], [-9, -5], 1.9, "T", { bend: 1.4 }); p.leaf([0, -2], [9, -6], 1.9, "T", { bend: -1.4 }); }
    return { span: [-22, -6, 0.6], gem: [0, -1], tail: [0, -26], wing: [-7, 2] };
  },
  zigzag(p, k) {
    p.lathe(-27, -2, 1.3, "G"); for (let y = -24; y < -8; y += 5) p.rect(-1.6, y, 1.6, y + 1.1, "T");
    const a = 3.8 + k.st * 0.5;
    if (k.st >= 1) p.stroke([[a, 3], [a + 4.6, 7], [a + 3, 9.4], [a + 8, 14]], 1.2, "B", "round", 0.2, true);
    if (k.st >= 2) p.stroke([[-a, 8], [-a - 4.6, 11], [-a - 3, 14], [-a - 7, 19]], 1.2, "B", "round", 0.2, true);
    p.poly([[-1.8, -4], [1.4, -4], [a + 2.6, 5], [0.4, 7.6], [a + 2.2, 15.4], [-0.6, 17.4], [1.4, 28], [-a - 1, 16.2], [-a + 3.4, 14], [-a - 2.4, 7], [-a + 3.6, 4.6]], "B", "round", 0.25);
    if (k.st >= 2) p.shine(); p.mark([[0, -3], [a + 0.4, 5.2], [-1.6, 6.4], [a - 0.4, 15.2], [-a + 1.6, 15.4], [0.8, 26]], "W", 2, 0.9 + k.st * 0.15, 0.95); if (k.st >= 1) p.shine();
    p.ellipse(0, -5, 3 + k.st * 0.4, 2.3, "T"); both(d => p.leaf([0, -5], [d * (4 + k.st), -1.6], 1.2, "T", { rib: false }));
    return { span: [-22, -9, 0.6], gem: [0, -5], tail: [0, -26], wing: [-8, 2] };
  },
  trident(p, k) {
    p.lathe(-27, 8, 1.25, "G");
    const s = 5.6 + k.st * 0.7;
    both(d => p.stroke([[0, 5.6], [d * s * 0.7, 7], [d * s, 11], [d * s, 17], [d * s * 0.9, 24]], 1.6, "B", "round", 0.2));
    p.lathe(6, 28, t => 2 * (1 - t) ** 0.8, "B");
    for (const [x, y, d] of [[-s * 0.98, 18, -1], [s * 0.98, 18, 1], [0, 21, 1], [0, 21, -1]].slice(0, k.st >= 1 ? 4 : 2)) p.poly([[x, y + 3.4], [x + d * 3.4, y - 2.4], [x + d * 0.6, y - 0.6]], "B", "round", 0.2);
    p.ellipse(0, 6, 3.2 + k.st * 0.3, 2.1, "T"); p.rect(-1.9, -2, 1.9, 0, "T");
    if (k.st >= 1) { for (let y = -18; y < -5; y += 2.6) p.stroke([[-1.7, y], [0, y + 0.5], [1.7, y + 1.6]], 0.45, "T"); if (k.st >= 2) { p.stroke([[1.4, -15], [6, -14], [9, -17.6], [6.6, -21], [3.8, -18.6]], 0.55, "T"); p.stroke([[1.4, -16], [5, -18], [9.4, -22]], 0.55, "T"); } }
    return { span: [-14, 3, 0.5], gem: [0, 6], tail: [0, -26], wing: [2, 2] };
  },
  flagspear(p, k) { // banner hung from a crossbar, long swallow tails
    p.lathe(-22, 17, 1.35, "G"); p.leaf([0, 16], [0, 25], 2.4, "T", { rib: false });
    const w = 9 + k.st * 1.1, b = 1 - k.st * 1.3, ripple = x => sin(x * 0.55) * 0.5;
    p.shape([[-w, 13], [w, 13], ...smooth([[w, 6], [w + 0.6, b + 2], [w - 0.4, b - 7]]), ...smooth([[w * 0.45, b - 2.4], [0, b + 2.6], [-w * 0.45, b - 2.4]]), ...smooth([[-w + 0.4, b - 7], [-w - 0.6, b + 2], [-w, 6]])], "B");
    for (const x of [-0.66, -0.2, 0.3, 0.72]) p.mark([[x * w, 12], [x * w + ripple(x * 9), (b + 12) / 2], [x * w * 0.96, b - 3 + 5 * (1 - abs(x))]], "B", x < 0 ? 0 : 1, 1, 0.28);
    p.rect(-w, 9.6, w, 12.8, "T", 2, 0.2); p.mark([[-w, 9.6], [w, 9.6]], "T", 0, 0.3, 0.6); p.mark(smooth([[-w + 0.4, b - 5], [-w * 0.45, b - 0.6], [0, b + 4.2], [w * 0.45, b - 0.6], [w - 0.4, b - 5]]), "T", 2, 0.8, 1);
    p.rect(-w - 1.6, 13, w + 1.6, 14.8, "G", "round", 0.7); both(d => p.ellipse(d * (w + 2), 13.9, 1.6, 1.6, "T"));
    if (k.st >= 1) both(d => { p.ellipse(d * w * 0.97, b - 8, 1.1, 1.5, "J"); });
    return { span: [b + 5, 8, 2], gem: [0, 5.6], tail: [0, -21], wing: [-11, 1.6], halo: 2 };
  },
  birdpole(p, k) { // carved bird in profile, wings spread wider at every redesign
    p.lathe(-22, 6, 1.6, "G"); p.rect(-4.4 - k.st * 0.4, 4, 4.4 + k.st * 0.4, 6, "T", "round", 0.8);
    const s = 6 + k.st * 2.4;
    if (k.st >= 1) both(d => { for (let i = 0; i < 4 + (k.st >= 3); i++) { const a = (52 + i * 17) * D; const f = [d * (1 + sin(a) * (s + 2.6 - i * 1.3)), 9.6 + cos(a) * (s + 2.6 - i * 1.3)]; p.leaf([d * 1, 9.6], f, 1.8, "T", { bend: d * 0.8 }); p.leaf([d * 1, 9.6], [d + (f[0] - d) * 0.6, 9.6 + (f[1] - 9.6) * 0.6], 1.2, i % 2 ? "G" : "W", { bend: d * 0.6, rib: false }); } });
    p.leaf([0, 8], [-4.6, -2.6], 1.9, "B"); p.leaf([0, 8], [0.4, -3.4], 1.9, "B");
    p.curve([[-3.2, 11], [-2.6, 6.4], [1, 5.6], [3.6, 9], [3.6, 13], [4.2, 17], [1.6, 19.4], [-1.2, 17.6], [-1.2, 14]], "B");
    p.poly([[3.6, 17.8], [9.4, 15.4], [3.9, 15]], "J", "round", 0.3); p.ellipse(2, 17, 0.62, 0.62, "G"); p.dot(1.8, 17.2, "W", 2, 0.2);
    p.leaf([-1.4, 12.6], [1.6, 6], 2, "T", { bend: 0.6 });
    if (k.st >= 3) for (const x of [-2.4, 0, 2.4]) p.leaf([1.2, 18.8], [x, 23.4], 0.6, "J", { rib: false });
    return { span: [-19, -3, 0.6], gem: [0, -5], tail: [0, -21], wing: [-9, 1.6], halo: 5 };
  },
  // --- axes ------------------------------------------------------------------------------------------
  axe(p, k) {
    p.lathe(-26, 22, t => 1.5 + 0.35 * sin(t * PI * 2) ** 2, "G");
    const s = 9 + k.st * 1.1, e = k.st * 0.8;
    p.shape([[1, 9], ...smooth([[-2.6, 9.4], [-6, 7], [-s, 2.4 - e]]), ...smooth([[-s, 2.4 - e], [-s - 2.2, 11], [-s, 20.6 + e]]), ...smooth([[-s, 20.6 + e], [-6, 17.6], [-2.6, 17.2]]), [1, 18]], "B");
    p.shape([...smooth([[-s, 2.4 - e], [-s - 2.2, 11], [-s, 20.6 + e]]), ...smooth([[-s + 1.8, 18.6 + e * 0.6], [-s + 0.2, 11], [-s + 1.8, 4 - e * 0.6]])], "B", 3);
    if (k.st >= 1) p.curve([[2, 17], [7 + k.st, 16], [5, 13], [7 + k.st, 10], [2, 10]], "B");
    p.rect(-2.2, 8, 2.6, 19, "T", "round", 0.6); if (k.st >= 2) p.lathe(19, 27.6, t => 2.2 * (1 - t) ** 0.8, "B");
    p.lathe(-26, -17, 1.9, "T"); for (let y = -25; y < -17.6; y += 1.8) p.mark([[-2, y], [2, y + 0.9]], "T", 0, 0.4);
    return { span: [-14, 5, 0.7], gem: [0.2, 13.5], tail: [0, -26], wing: [2, 2] };
  },
  doubleaxe(p, k) {
    p.lathe(-26, 23, 1.45, "G");
    const s = 8 + k.st * 1.2, e = k.st;
    both(d => {
      p.shape([[0, 9.6], ...smooth([[d * 3, 10], [d * 6, 7.6], [d * s, 3.4 - e]]), ...smooth([[d * s, 3.4 - e], [d * (s + 2.8), 13], [d * s, 22.6 + e]]), ...smooth([[d * s, 22.6 + e], [d * 6, 18.4], [d * 3, 16.4]]), [0, 16.8]], "B");
      p.shape([...smooth([[d * s, 3.4 - e], [d * (s + 2.8), 13], [d * s, 22.6 + e]]), ...smooth([[d * (s - 1.6), 20.4 + e * 0.6], [d * (s + 0.6), 13], [d * (s - 1.6), 5.6 - e * 0.6]])], "B", 3);
    });
    p.ellipse(0, 13, 3.1, 4.2, "T"); if (k.st >= 1) p.lathe(18, 27.6, t => 1.9 * (1 - t) ** 0.8, "T");
    p.rect(-1.9, -26, 1.9, -24, "T"); for (const y of [-6, 4]) p.rect(-1.9, y, 1.9, y + 1.2, "T");
    return { span: [-20, 2, 0.6], gem: [0, 13], tail: [0, -26], wing: [-1, 2] };
  },
  bardiche(p, k) {
    p.lathe(-26, 21, 1.55, "G");
    const s = 7 + k.st;
    p.shape([[1.4, 20], ...smooth([[-2.6, 14], [-3.4, 9.6], [-2.6, 5], [-1, -3.4]]), ...smooth([[-1, -3.4], [-s + 1, -1], [-s - 1.6, 9], [-s + 0.6, 20], [-0.6, 28]])], "B");
    p.shape([...smooth([[-1, -3.4], [-s + 1, -1], [-s - 1.6, 9], [-s + 0.6, 20], [-0.6, 28]]), ...smooth([[-1.4, 24.4], [-s + 2.6, 18], [-s + 0.7, 9], [-s + 2.8, 0.8], [-1.6, -2]])], "B", 3);
    for (let i = 0; i < 3 + (k.st >= 3); i++) p.leaf([1, 14 - i * 4.4], [6 + k.st * 0.8, 12 - i * 4.4], 1.3, k.st >= 1 ? "T" : "G", { bend: 0.7, rib: false });
    p.rect(-2.4, -4.8, 2.4, -2, "T"); p.rect(-2.4, 14.6, 2.4, 17.2, "T"); for (let y = -24; y < -10; y += 2.2) p.mark([[-1.6, y], [1.6, y + 1.1]], "G", 0, 0.5);
    return { span: [2, 17, 0.7], gem: [0, -3.5], tail: [0, -26], wing: [-9, 2], c: () => -s * 0.62 };
  },
  // --- hammers ------------------------------------------------------------------------------------------
  mallet(p, k) {
    p.lathe(-26, 20, 1.55, "G");
    const w = 9 + k.st, h = 5.6 + k.st * 0.3;
    p.shape([...smooth([[-w, 13 - h], [0, 13 - h * 1.12], [w, 13 - h]]), ...arc(w, 13, 2, 180, 0, 12, h), ...smooth([[w, 13 + h], [0, 13 + h * 1.12], [-w, 13 + h]])], "B");
    p.ellipse(-w, 13, 2.2, h, "B", 3); for (const q of [0.74, 0.5, 0.26]) p.mark(arc(-w, 13, 2.2 * q, 0, 360, 24, h * q), "B", 0, 0.26, 0.6);
    for (const x of [-0.42, 0.52]) p.rect(x * w - 1.1, 13 - h * 1.12, x * w + 1.1, 13 + h * 1.12, "T", "round", 0.4);
    if (k.st >= 1) { p.curve([[w * 0.05 - 4, 13 + h], [w * 0.05, 14.6 + h * 1.2], [w * 0.05 + 4, 13 + h], [w * 0.05 + 2, 10.4 + h], [w * 0.05, 12 + h], [w * 0.05 - 2, 10.6 + h]], "J"); }
    p.rect(-2, -26, 2, -23, "T");
    return { span: [-20, 3, 0.7], gem: [0.6, 13], tail: [0, -26], wing: [0, 2] };
  },
  bellhammer(p, k) {
    p.lathe(-26, 8, 1.45, "G");
    const w = 7 + k.st * 0.8;
    p.shape([...smooth([[-w - 1.2, 2], [-w + 0.2, 5], [-w + 1.6, 11], [-w + 2.6, 17], [-3, 21.6]]), [3, 21.6], ...smooth([[3, 21.6], [w - 2.6, 17], [w - 1.6, 11], [w - 0.2, 5], [w + 1.2, 2]]), ...smooth([[w + 1.2, 2], [0, 0.6], [-w - 1.2, 2]])], "B");
    
    p.mark(smooth([[-w, 5], [0, 3.8], [w, 5]]), "B", 0, 0.5, 0.8); p.mark(smooth([[-w, 5.8], [0, 4.6], [w, 5.8]]), "B", 3, 0.3); p.mark(smooth([[-w + 2, 16.4], [0, 15.4], [w - 2, 16.4]]), "B", 0, 0.5, 0.8); for (const x of [-0.5, 0, 0.5]) for (const y of [17.6, 19.4]) p.dot(x * w * 0.7, y, "B", 3, 0.5);
    p.ellipse(0, 0.6, 2, 2.4, "T"); p.ring(0, 23.4, 2.4, 0.8, "T");
    if (k.st >= 2) both(d => p.stroke([[d * (w + 0.6), 3], [d * (w + 4.4), 7], [d * (w + 3.4), 13], [d * (w + 1), 13]], 0.9, "T", "round", 0.5));
    return { span: [-20, -3, 0.6], gem: [0, 10.4], tail: [0, -26], wing: [-3, 2] };
  },
  sledge(p, k) {
    p.lathe(-26, 19, 1.75, "G"); p.lathe(-26, -16, 2.1, "J", "tube"); for (let y = -25; y < -16.6; y += 1.7) p.mark([[-2.1, y], [2.1, y]], "J", 0, 0.35, 0.7);
    const w = 7 + k.st * 0.9;
    p.poly([[-w - 2, 6.6], [w - 1, 7.8], [w + 5.6, 12.6], [w + 5.6, 13.6], [w - 1, 18], [-w - 2, 19.6]], "B", "round", 0.6); p.poly([[-w, 16.6], [w - 1, 15.4], [w + 4, 13.4], [w - 1, 17.4], [-w, 19]], "B", 3, 0.2);
    p.rect(-w - 3.2, 5.6, -w, 20.4, "T", "round", 0.8); p.rect(-2.7, 6.2, 2.7, 19.6, "T"); both(d => p.dot(0, 13 + d * 5, "G", 0, 0.7));
    if (k.st >= 1) for (let i = 0; i < 4; i++) p.poly([[-w - 3.2, 7 + i * 3.6], [-w, 8.6 + i * 3.6], [-w, 10.2 + i * 3.6], [-w - 3.2, 8.6 + i * 3.6]], "G", 0, 0);
    if (k.st >= 2) p.lathe(19, 26, t => 2.8 * (1 - t) ** 0.8, "T");
    if (k.st >= 3) { p.rect(w - 2.4, 8, w - 0.6, 17.4, "J"); p.shine(); }
    return { span: [-13, 4, 0.8], gem: [0, 13], tail: [0, -26], wing: [0, 2] };
  },
  // --- clubs ----------------------------------------------------------------------------------------------
  bat(p, k) {
    p.lathe(-25, 27, t => (1.4 + 3.2 * sin(min(1, max(0, t - 0.2) * 1.55) * PI / 2) ** 1.3) * min(1, (1 - t) / 0.05) ** 0.45, "B", "tube");
    p.lathe(-24, -9, 1.85, "G"); for (let y = -23; y < -9.8; y += 1.9) p.mark([[-1.9, y], [1.9, y + 1.2]], "G", 0, 0.45);
    p.ellipse(0, -25, 2.9, 1.5, "T");
    p.rect(-4.5, 4.6, 4.5, 6.6, "T", "round", 0.5); if (k.st >= 1) p.rect(-5, 19, 5, 21, "T", "round", 0.5);
    if (k.st >= 2) p.curve([[-4, 23.4], [0, 29.4], [4, 23.4], [0, 24.6]], "T");
    if (k.st >= 3) both(d => p.stroke([[d * 4.4, 5.6], [d * 8, 9], [d * 8, 16], [d * 4.8, 20]], 0.9, "T"));
    return { span: [-5, 17, 1.4], gem: [0, 12.6], tail: [0, -26], wing: [-3, 3] };
  },
  spikeclub(p, k) {
    const s = 2.6 + k.st * 0.7;
    for (let i = 0; i < 4; i++) { const y = 1 + i * 6; p.poly([[-3, y + 2.4], [-5.4 - s - (i % 2), y + 1.6], [-3, y - 1.6]], "T", "round", 0.25); p.poly([[3, y + 4.6], [5.4 + s + (i % 2), y + 4], [3, y + 0.8]], "T", "round", 0.25); }
    p.lathe(-14, 27, t => (2 + 4 * min(1, t * 1.5) + 0.25 * sin(t * 40)) * min(1, (1 - t) / 0.16) ** 0.6, "B", "tube");
    for (let i = 0; i < 4; i++) { const x = i % 2 ? 1.7 : -1.9, y = 1 + i * 6; p.ellipse(x, y, 1.7, 1.7, "T", 0); p.ellipse(x - 0.15, y + 0.3, 1.1, 1.1, "T"); }
    both(d => p.curve([[d * 1.4, 24.6], [d * 4.6, 25.6], [d * 5, 30], [d * 3, 28], [d * 0.8, 26.4]], "J"));
    const tail = grip(p, k, -13, -23, 1.8); p.rect(-3.6, -15.2, 3.6, -12.6, "T");
    return { span: [-8, 20, 1.2], gem: [0, -12.6], tail, wing: [-8, 3] };
  },
  roller(p, k) {
    if (k.st >= 2) both(d => { p.stroke([[d * -13.6, -16], [d * 11.4, 20]], 1, "T", "round", 0.55); }); // chopsticks crossed behind
    p.lathe(-26, 26, 1.6, "G"); both(d => p.ellipse(0, d * 25, 2.5, 2.3, "G"));
    p.lathe(-15, 15, t => 5.2 * min(1, 0.86 + sin(PI * t) * 0.4), "B", "tube");
    both(d => p.rect(-5.6, d * 15.4 - 1.4, 5.6, d * 15.4 + 1.4, "T", "round", 0.7));
    // Noodles wound around it, one more strand per stage; the last end hangs loose.
    const n = [0, 2, 3, 4, 5][k.st];
    for (let i = 0; i < n; i++) for (let j = 0; j < 3; j++) { const y = -10 + i * 1.25 + j * 7.2; p.stroke([[-6.2, y - 0.6], [-2, y + 1], [2.4, y + 1.6], [6.2, y + 3.4]], 0.62, "W", "round", 0.62); }
    if (n) p.stroke([[6, -6], [9.4, -7], [8.4, -11], [10.6, -14], [9.6, -17]], 0.62, "W", "round", 0.4);
    if (k.st >= 2) both(d => p.ellipse(0, d * 20.4, 2.2, 1, "T"));
    return { span: [-10, 10, 1.6], wrap: [-14.6, 14.6, -16.4, 16.4], wrapw: 5.6, runes: false, gem: [0, 0], tail: [0, -26], wing: [17, 4] };
  },
  // --- scythes ----------------------------------------------------------------------------------------------
  scythe(p, k) {
    p.stroke([[-1, -27], [1.4, -12], [-1, 4], [0, 23]], 1.45, "G", "round", 1.45);
    const s = 12 + k.st * 1.2, back = smooth([[1.4, 23], [-6, 24.4], [-s, 17.4], [-s - 3.4, 5]]), cut = smooth([[-s - 3.4, 5], [-s + 2, 13.4], [-6, 17.8], [1.4, 17]]);
    p.shape([...back, ...cut], "B"); p.shape([...cut, ...smooth([[1.4, 18.2], [-6, 19.2], [-s + 1.2, 14.8], [-s - 3, 6]])], "B", 3);
    p.stroke([[0.6, -8], [3.4, -7], [6, -8]], 1.1, "G", "round", 1.3); p.rect(-2.2, 15.8, 2.6, 24, "T"); p.lathe(-27, -20, 1.9, "T", "tube", () => -0.6);
    if (k.st >= 2) p.leaf([2, 20], [9 + k.st, 24], 1.8, "B", { bend: 1, rib: false });
    return { span: [-16, 9, 0.5], gem: [0, 20], tail: [-1, -26], wing: [8, 2] };
  },
  reaper(p, k) {
    p.lathe(-27, 24, t => 1.25 + 0.3 * abs(sin(t * 20)), "G"); for (let y = -20; y < 12; y += 8) p.ellipse(0, y, 1.9, 1, "T");
    const s = 13 + k.st, back = smooth([[-1, 24.6], [7, 26], [s, 19], [s + 3.4, 4]]);
    p.poly([...back, [s - 0.6, 12], [s - 2.8, 9.8], [s - 3.6, 14.4], [s - 6.4, 12], [s - 6.8, 16.6], [5, 14.4], [4, 17.6], [-1, 17]], "B", "round", 0.2);
    // Feather barbs run from the back of the blade to every notch.
    for (const [a, b] of [[[4, 25], [6.4, 15.4]], [[8.4, 25], [s - 5, 14]], [[s - 2.4, 21.6], [s - 2.8, 11.4]], [[s + 0.6, 17], [s + 0.8, 9]]]) p.mark(smooth([a, [(a[0] + b[0]) / 2 + 0.8, (a[1] + b[1]) / 2], b]), "B", 0, 0.45, 0.6);
    p.mark(back.map(([x, y]) => [x * 0.95, y - 1.3]), "J", 2, 0.75, 0.9); if (k.st >= 2) p.shine();
    if (k.st >= 1) for (let i = 0; i < 2 + (k.st >= 3); i++) p.leaf([0, 21 - i], [-8 - k.st + i * 1.6, 23 - i * 4], 1.5, "B", { bend: -0.8 });
    p.ellipse(0, 20.5, 3.5, 3.5, "T"); p.ellipse(-0.2, 20.7, 1.5, 1.5, "J");
    if (k.st >= 3) for (const y of [-12, -5]) p.leaf([-1, y], [-7.4, y + 2], 1.4, "B", { bend: -0.6 });
    return { span: [-15, 11, 0.5], gem: [0, 20.5], tail: [0, -26], wing: [8, 2] };
  },
  // --- fans -------------------------------------------------------------------------------------------------------
  roundfan(p, k) {
    p.lathe(-26, 2, t => 1.5 + (1 - t) * 0.6, "G"); p.ellipse(0, -26, 2.2, 1.4, "T");
    const r = 11 + k.st * 0.5;
    p.ellipse(0, 12, r, r, "B", 2);
    for (let i = -4; i <= 4; i++) { const a = i * 17 * D; p.mark([[0, 1], [sin(a) * r * 0.97, 12 + cos(a) * r * 0.97 - abs(i) * 0.9]], "B", 0, 0.3, 0.6); }
    p.curve([[-r * 0.72, 9], [-r * 0.3, 11.6], [r * 0.1, 8.6], [r * 0.74, 11], [r * 0.6, 5], [0, 2.4], [-r * 0.6, 5]], "T", 1); p.mark(smooth([[-r * 0.7, 9.4], [-r * 0.3, 12], [r * 0.1, 9], [r * 0.72, 11.4]]), "W", 2, 0.5, 0.8);
    p.ring(0, 12, r - 0.3, 0.85, "T");
    p.curve([[-3.2, 0], [0, -1.6], [3.2, 0], [1.8, 5], [0, 6.4], [-1.8, 5]], "T");
    if (k.st >= 2) both(d => { p.leaf([d * (r - 2), 4], [d * (r + 3.4 + k.st * 0.6), -1], 1.7, "T", { bend: d }); });
    return { span: [-20, -4, 0.7], gem: [0, 14.6], tail: [0, -26], wing: [-3, 2] };
  },
  foldfan(p, k) {
    const r = 27 + k.st * 0.8, a = 41 + k.st * 5, n = 12, o = -17;
    for (let i = 0; i < n; i++) { const a0 = -a + 2 * a * i / n, a1 = -a + 2 * a * (i + 1) / n, am = (a0 + a1) / 2, q = (d, l) => [sin(d * D) * l, o + cos(d * D) * l]; p.poly([q(a0, 12), q(a0, r), q(am, r + 0.7), q(am, 12)], "B", i % 2 ? 2 : 3, 0); p.poly([q(am, 12), q(am, r + 0.7), q(a1, r), q(a1, 12)], "B", 1, 0); }
    p.shape([...arc(0, o, r - 2.4, -a, a), ...arc(0, o, r - 4.8, a, -a)], "T", 2);
    p.mark(arc(0, o, r - 6, -a, a), "J", 1, 0.45, 0.9); p.mark(arc(0, o, 13.4, -a, a), "T", 2, 0.5, 0.9);
    for (let i = -4; i <= 4; i++) { const q = i / 4 * a * D; p.stroke([[0, o], [sin(q) * 13.4, o + cos(q) * 13.4]], 0.45, "G", "round", 0.7); }
    both(d => p.stroke([[0, o], [sin(a * D) * (r + 0.6) * d, o + cos(a * D) * (r + 0.6)]], 0.8, "G", "round", 1.3));
    p.ellipse(0, o, 2.4, 2.4, "T"); p.ellipse(0, o, 1, 1, "J");
    return { span: [-2, 5, 1], gem: [0, 1.4], tail: [0, -19], wing: [-15, 1] };
  },
  // --- everyday things ----------------------------------------------------------------------------------------------
  umbrella(p, k) {
    p.lathe(-20, 14, 1, "G"); p.stroke([[0, -18.6], [0, -23], [-3, -26], [-6, -23.4], [-6, -21]], 1.4, "G", "round", 1.2);
    const r = 13 + k.st * 0.8, y0 = 7, top = 24, ribs = [-1, -0.52, 0, 0.52, 1];
    const rim = ribs.slice(0, 4).map((q, i) => [[q * r, y0 - abs(q) * 1.2 + 0.4], [(q + ribs[i + 1]) / 2 * r, y0 + 2.2], [ribs[i + 1] * r, y0 - abs(ribs[i + 1]) * 1.2 + 0.4]]);
    const side = q => smooth([[0, top], [q * r * 0.66, top - 5], [q * r * 0.95, y0 + 6], [q * r, y0 - abs(q) * 1.2 + 0.4]], false, 6);
    rim.forEach((c, i) => p.shape([...side(ribs[i]), ...smooth(c, false, 6), ...side(ribs[i + 1]).reverse()], "B", [3, 2, 1, 0][i]));
    ribs.slice(1, 4).forEach(q => p.mark(side(q), "B", 0, 0.35, 0.7)); p.mark(side(-1), "W", 1, 0.5, 0.7);
    rim.forEach(c => p.mark(smooth(c, false, 6), "T", 2, 0.7, 0.9));
    p.lathe(22, 28, t => 1.4 * (1 - t) + 0.25, "T");
    if (k.st >= 1) ribs.forEach(q => p.curve([[q * r, y0 - abs(q) * 1.2 + 0.6], [q * r + 1.2, y0 - 2 - abs(q)], [q * r, y0 - 3.4 - abs(q)], [q * r - 1.2, y0 - 2 - abs(q)]], "J"));
    if (k.st >= 2) both(d => p.stroke([[0, -3], [d * 4, -2], [d * (7 + k.st), 3]], 0.9, "T", "round", 0.3));
    return { span: [-16, 3, 0.5], gem: [0, 14], tail: [0, -22], wing: [-3, 2] };
  },
  ladle(p, k) {
    p.lathe(-24, 9, t => 1.2 + 0.5 * t, "B", "tube"); p.ring(0, -24.4, 2.3, 0.7, "B");
    const r = 7.6 + k.st * 0.6;
    p.curve([[r - 2.4, 21], [r + 1.4, 21], [r + 3.6, 17.6], [r - 1, 13]], "B");
    p.ellipse(0, 14, r, r + 1.4, "B"); p.ellipse(0.2, 13.8, r - 1.4, r - 0.2, "B", 0); p.ellipse(0.4, 13, r - 2, r - 1.4, "J"); p.mark(smooth([[-r * 0.5, 15.6], [-r * 0.1, 17], [r * 0.4, 16.2]]), "W", 1, 0.5, 0.7);
    for (const [x, y] of [[-2, 10.6], [2.6, 11.6], [1.4, 15.6]]) p.ellipse(x, y, 0.95, 0.75, "T");
    p.lathe(-18, -8, 2.3, "G"); both(d => p.rect(-2.8, -13 + d * 5 - 0.9, 2.8, -13 + d * 5 + 0.9, "T"));
    if (k.st >= 2) for (const x of [-2.6, 2.6]) p.stroke([[x, 24.4], [x + 1.1, 26.4], [x - 0.6, 28.4], [x + 0.6, 30.4]], 0.55, "W", "round", 0.2);
    return { span: [-6, 5, 0.6], gem: [0.6, 14], tail: [0, -25], wing: [-2, 2] };
  },
  rod(p, k) {
    p.stroke([[-2, -26], [-1, -8], [1, 8], [6, 20], [12, 25.6]], 1.6, "B", "round", 0.35);
    p.stroke([[-2, -26], [-1.7, -20], [-1.3, -14]], 2.2, "G", "round", 2); p.ellipse(-2, -26.4, 2.4, 1.3, "T"); p.stroke([[-3.6, -13.2], [1.2, -12.6]], 0.9, "T", "round", 0.9);
    const q = 3.2 + k.st * 0.35; p.stroke([[3.4, -9.6], [7.4 + k.st * 0.3, -11.6]], 0.55, "T"); p.ellipse(7.6 + k.st * 0.3, -11.6, 1.1, 1.1, "G"); p.ellipse(3.4, -9.6, q, q, "T"); p.ellipse(3.4, -9.6, q * 0.55, q * 0.55, "G"); p.ellipse(3.4, -9.6, 0.7, 0.7, "J");
    for (const [x, y] of [[0.8, 0], [3, 10], [7.6, 20]]) p.ring(x + 0.9, y - 0.4, 1.2, 0.35, "T");
    p.stroke([[12, 25.6], [15, 17], [14.4, 11]], 0.2, "W", 1, 0.2); p.ellipse(14.4, 8.4, 1.9 + k.st * 0.3, 2.7 + k.st * 0.3, "J"); p.rect(12.6 - k.st * 0.2, 7.9, 16.2 + k.st * 0.2, 8.9, "W", 2, 0.1);
    p.stroke([[14.4, 5.4], [14.4, 0.6], [12.4, -0.8], [10.8, 1], [11.2, 3]], 0.6, "B", "round", 0.25);
    if (k.st >= 2) { p.curve([[13.4, 0], [8, 3.4], [3.6, 0], [8, -3.6]], "J"); p.poly([[4.6, 0], [0.8, 3], [1.6, 0], [0.8, -3]], "J", "round", 0.4); p.dot(11, 0.8, "G", 0, 0.5); }
    return { span: [-6, 10, 0.3], gem: [3.4, -9.6], tail: [-2, -26], wing: [-16, 3] };
  },
  keyblade(p, k) {
    p.lathe(-12, 24.6, 1.7, "B", "tube"); const r = 5.4 + k.st * 0.5, e = 5 + k.st * 0.9;
    p.poly([[1, 24.6], [e + 2, 24.6], [e + 2, 20], [e - 1, 20], [e - 1, 17.8], [e + 1.4, 17.8], [e + 1.4, 13], [1, 13]], "B", "round", 0.5); p.ring(e - 1.6, 22.2, 1, 0.3, "B");
    if (k.st >= 2) p.poly([[-1, 23.4], [-e, 23.4], [-e, 19], [-1, 17]], "B", "round", 0.5);
    p.ring(0, -18, r, 1.5, "B"); if (k.st >= 1) both(d => { p.ring(d * r * 0.94, -12.8, 2.5, 0.8, "T"); });
    p.curve([[-3.4, -10], [0, -8.4], [3.4, -10], [2.6, -12.6], [0, -12], [-2.6, -12.6]], "T"); p.rect(-2.6, 8, 2.6, 10, "T"); p.rect(-2.3, 24, 2.3, 26, "T");
    if (k.st >= 3) p.lathe(26, 29.4, t => 2 * (1 - t), "J", "ridge");
    return { span: [-6, 7, 0.7], gem: [0, -18], tail: [0, -24.6], wing: [-5, 2] };
  },
  brush(p, k) {
    // Ink still flying from the last stroke, thicker with every redesign.
    const ink = (pts, w) => { p.stroke(pts, w, "B", "round", 0.2); p.mark(smooth(pts).slice(1, -4).map(([x, y]) => [x - w * 0.3, y + w * 0.3]), "J", 1, 0.45, 0.85); };
    if (k.st >= 1) ink([[0, 25], [6, 27.6], [11, 24], [12.4 + k.st * 0.4, 17], [9.4, 10], [11.6, 3]], 1.7 + k.st * 0.25);
    if (k.st >= 2) ink([[0, 24], [-6, 26.4], [-10.4, 22], [-11.4, 15], [-8.6, 10]], 1.4 + k.st * 0.2);
    if (k.st >= 1) for (const [x, y, r] of [[13.6, 0.4, 1], [14.6, 8, 0.7], [-10.4, 7, 0.9], [-13.4, 11, 0.6]].slice(0, k.st + 1)) p.curve([[x, y + r * 2.2], [x + r, y], [x, y - r], [x - r, y]], "B");
    p.lathe(-26, 8, t => 1.5 + sin(t * PI) * 0.4, "G"); for (const y of [-16, -6]) p.mark([[-2, y], [2, y]], "G", 0, 0.4); p.ring(0, -26.4, 1.5, 0.45, "T");
    p.lathe(10, 28.6, t => (3 + k.st * 0.35 + 2.2 * sin(min(1, t * 1.6) * PI * 0.8)) * min(1, (1 - t) / 0.8) ** 0.9, "B", "tube", t => t * t * 2);
    for (const x of [-0.6, -0.2, 0.25, 0.6]) p.mark([[x * 3, 11], [x * 4.6, 16], [x * 2.4 + 1, 23], [2, 27.6]], "J", 1, 0.26, 0.6);
    p.lathe(5, 11.6, 2.7 + k.st * 0.2, "T"); p.mark([[-3, 7], [3, 7]], "T", 0, 0.4); p.mark([[-3, 10], [3, 10]], "T", 0, 0.4);
    return { span: [-20, 2, 0.6], gem: [0, 8.2], tail: [0, -26.6], wing: [2, 2] };
  },
  scissors(p, k) {
    const o = 7 + k.st * 0.7;
    both(d => p.poly([[d * -o * 0.5 - 1.6, -10], [-2.2, -1], [d * o - 0.2, 26.4], [2.2, -1], [d * -o * 0.5 + 1.6, -10]], "B", "round", 0.5));
    both(d => p.mark([[d * 0.4, 0], [d * o * 0.98, 24]], "B", d < 0 ? 3 : 0, 0.4, 0.8));
    both(d => { p.stroke([[d * 0.6, -1], [d * 3, -7], [d * 4.6, -11.6]], 1.4, "G", "round", 1.5); p.ring(d * 6.2, -16.4, 4.4 + k.st * 0.35, 1.35, "G"); });
    if (k.st >= 2) both(d => p.leaf([d * 1.6, 2], [d * (9 + k.st * 0.6), 6], 1.7, "T", { bend: d * 1.2 }));
    p.ellipse(0, -1, 2.4 + k.st * 0.2, 2.4 + k.st * 0.2, "T"); p.mark([[-1.2, -2], [1.2, 0]], "T", 0, 0.5);
    return { span: [2, 9, 0.4], gem: [0, -1], tail: [0, -21], wing: [-14, 10] };
  },
  sock(p, k) {
    p.curve([[-6, 24], [-0.5, 25], [5, 24], [5.2, 12], [5, 1], [7, -4], [13.4, -7.4], [16.8, -12.4], [14.6, -18], [8, -19.6], [1, -17.4], [-4.4, -11], [-6.2, -2], [-6.2, 12]], "B");
    p.curve([[10.6, -6], [14, -7.8], [16.8, -12.4], [14.6, -18], [10, -19.4], [9.2, -13]], "G"); p.curve([[-6.2, -3], [-3, -5.4], [-0.6, -10], [-1.8, -15], [-4.6, -10.6]], "G");
    for (const [a, b] of [[11, 13.8], ...(k.st >= 1 ? [[5.4, 7.8]] : [])]) p.poly([[-6.2, a], [5.2, a], [5.2, b], [-6.2, b]], "J", "round", 0.3);
    p.curve([[-7, 19], [-0.6, 18], [6.2, 19], [6.4, 25], [-0.4, 26.4], [-7.2, 25]], "T"); for (const x of [-5.2, -3, -0.6, 1.8, 4.2]) p.mark([[x, 18.8], [x, 25.6]], "T", 0, 0.35, 0.7);
    if (k.lv < 4) { p.rect(11, -16, 14.6, -12.6, "W", 1); p.mark([[10.6, -14.4], [15, -14.2]], "G", 0, 0.3); }
    if (k.st >= 2) both(d => { for (let i = 0; i < 3; i++) p.leaf([d * 6, 21], [d * (13 - i * 1.6), 27 - i * 4], 1.6, "T", { bend: d * 0.8 }); });
    if (k.st >= 3) p.stroke([[1, -20.4], [6, -23], [13, -21.6]], 0.8, "J");
    return { span: [-5, 10, 2.4], gem: [-0.4, 0], tail: [-5, -9], wing: [8, 6] };
  },
  signpost(p, k) {
    p.lathe(-25, 22, 1.45, "G"); p.curve([[-5.6 - k.st * 0.6, -24.6], [-3, -21.6], [3, -21.6], [5.6 + k.st * 0.6, -24.6], [0, -26]], "G");
    const r = 8 + k.st * 0.4;
    p.ellipse(0, 15, r, r, "B"); p.ring(0, 15, r - 0.5, 0.9, "T");
    p.rect(-4.6, 11.2, 4.6, 19.2, "T", "round", 1.2); p.rect(-3.6, 14.6, 3.6, 18, "B", 0, 0.6); p.mark([[0, 14.6], [0, 18]], "T", 2, 0.4); both(d => { p.ellipse(d * 3, 12.8, 0.7, 0.7, "J"); p.ellipse(d * 2.8, 10.9, 0.9, 0.7, "G"); }); p.mark([[-1.4, 12.8], [1.4, 12.8]], "G", 0, 0.4);
    p.rect(-6.6 - k.st * 0.6, -3.4, 6.6 + k.st * 0.6, 4.2, "T", "round", 0.8); for (const [y, x] of [[2.4, 4.8], [0.4, 3], [-1.6, 4]]) p.mark([[-4.8, y], [x, y]], "G", 1, 0.6, 0.8);
    if (k.st >= 1) { p.poly([[6 + k.st * 0.6, 4.6], [11 + k.st, 0.4], [6 + k.st * 0.6, -3.8]], "J"); }
    if (k.st >= 3) p.rect(-5.4, -11, 5.4, -6.6, "B", "round", 0.7);
    return { span: [-19, -11, 0.6], gem: [0, -8.4], tail: [0, -13], wing: [-13, 2] };
  },
  antenna(p, k) { // a rake of crisp rungs with signal arcs over the top
    p.lathe(-22, 17, 1.3, "B", "tube");
    const n = 3 + (k.st >= 2 ? 1 : 0), gap = n === 4 ? 5 : 6;
    for (let i = 0; i < n; i++) { const w = (k.st ? 13 + k.st * 0.4 : 10 + k.lv * 0.6) - i * 3, y = -4 + i * gap; p.rect(-w, y - 0.8, w, y + 0.8, "B", "round", 0.6); if (k.st >= 1) both(d => p.ellipse(d * w, y, 1.4, 1.4, "T")); p.rect(-2, y - 1.3, 2, y + 1.3, "T"); }
    p.lathe(-23, -12, 2.4, "G"); p.rect(-4.4, -13, 4.4, -7, "T", "round", 1); for (const [x, m] of [[-2.4, "J"], [0, "J"], [2.4, "G"]]) p.ellipse(x, -9.8, 0.75, 0.75, m);
    p.ellipse(0, 17, 2.2, 2.2, "J"); p.shine();
    for (let i = 0; i < k.st; i++) { p.ring(0, 14, 6.4 + i * 3, 0.5, "J", "round", 48, 132); p.shine(); }
    if (k.st >= 3) both(d => p.stroke([[d * 14.6, -4], [d * 17, 2], [d * 14.6, 8]], 0.8, "T"));
    return { span: [-5, 12, 0.4], gem: [0, -9.8], tail: [0, -22], wing: [-18, 2.6], halo: 2 };
  },
  clockstaff(p, k) {
    p.lathe(-26, 8, 1.45, "G"); p.ellipse(0, -26, 2.2, 1.4, "T");
    const r = 8.6 + k.st * 0.5;
    both(d => p.stroke([[d * 5, 5], [d * 7.6, 0.4]], 1.2, "T", "round", 0.6)); p.stroke([[0, 21], [0, 25.4]], 0.7, "G"); p.ellipse(0, 26, 1.5, 1.1, "G");
    both(d => p.curve([[d * 1.6, 23.4], [d * 4, 26.4], [d * 8, 24.6], [d * 8.6, 20.6]], "T"));
    if (k.st >= 2) both(d => { for (let i = 0; i < 3; i++) p.leaf([d * r, 13 - i], [d * (r + 6.4 + k.st * 0.6 - i * 1.4), 19 - i * 4], 1.6, "T", { bend: d }); });
    p.ellipse(0, 13, r + 1.4, r + 1.4, "T"); p.ellipse(0, 13, r - 0.4, r - 0.4, "B");
    for (let i = 0; i < 12; i++) { const a = i * PI / 6; p.mark([[sin(a) * (r - 1.3), 13 + cos(a) * (r - 1.3)], [sin(a) * (r - (i % 3 ? 2 : 2.9)), 13 + cos(a) * (r - (i % 3 ? 2 : 2.9))]], "G", 0, i % 3 ? 0.4 : 0.8); }
    const a = k.lv * 0.52; p.mark([[0, 13], [sin(a) * (r - 2.4), 13 + cos(a) * (r - 2.4)]], "T", 0, 0.65, 1); p.mark([[0, 13], [sin(a / 12 + 2) * (r - 4.4), 13 + cos(a / 12 + 2) * (r - 4.4)]], "G", 0, 0.95, 1); p.ellipse(0, 13, 0.9, 0.9, "J");
    return { span: [-20, -1, 0.6], gem: [0, -2.6], tail: [0, -26.6], wing: [-9, 2], halo: 6 };
  },
  shadowblade(p, k) { // clean on the lit side, torn into smoke on the other
    const n = 3 + k.st;
    for (let i = 0; i < n; i++) { const y = -8 + i * 27 / n, l = (4 + k.st * 0.9) * (1 - i / n * 0.5); p.leaf([0.6, y], [2.4 + l * 1.7, y + 8.4], 1.7, "B", { bend: -1.6, rib: false }); }
    p.lathe(-10, 27.4, t => [2.6 * min(1, (1 - t) / 0.3) ** 0.9, 2.4 * min(1, (1 - t) / 0.45)], "B");
    const g = 4.4 + k.st * 0.8;
    p.curve([[-g - 3, -4.6], [-g * 0.5, -8.6], [2, -9.2], [g, -11.4], [g + 3.4, -17.4], [g * 0.4, -13.6], [-g * 0.6, -12.6]], "T");
    const tail = grip(p, k, -13, -23, 1.5);
    p.curve([[-2.2, -11], [0, -9.7], [2.2, -11], [0, -12.4]], "J"); p.shine(); p.dot(0, -11, "G", 0, 0.5);
    return { span: [-5, 18, 0.6], gem: [0, -11.2], tail, wing: [-3, 3] };
  },
  pillow(p, k) {
    const w = 13 + k.st * 0.5, h = 12 + k.st * 0.5, edge = [[-w, 2 + h], [0, 2 + h * 0.88], [w, 2 + h], [w * 0.9, 2], [w, 2 - h], [0, 2 - h * 0.88], [-w, 2 - h], [-w * 0.9, 2]];
    p.stroke([[0, -h + 2], [0, -26]], 1.9, "G", "round", 1.6);
    // Lace all around, tassels on the corners.
    if (k.st >= 1) { const rim = smooth(edge, true, 4); for (const [x, y] of rim) p.ellipse(x * 1.04, 2 + (y - 2) * 1.04, 1.7, 1.7, "W"); }
    both(a => both(b => { p.stroke([[a * (w - 2), 2 + b * (h - 2)], [a * (w + 3), 2 + b * (h + 2.6)]], 0.6, "T"); p.ellipse(a * (w + 3), 2 + b * (h + 2.6), 1.6, 1.6, "J"); }));
    p.curve(edge, "B");
    p.mark(smooth([[-w * 0.86, 2 + h * 0.86], [0, 2 + h * 0.74], [w * 0.86, 2 + h * 0.86], [w * 0.77, 2], [w * 0.86, 2 - h * 0.86], [0, 2 - h * 0.74], [-w * 0.86, 2 - h * 0.86], [-w * 0.77, 2], [-w * 0.86, 2 + h * 0.86]]), "T", 1, 0.55, 0.8);
    both(a => both(b => p.mark([[a * w * 0.8, 2 + b * h * 0.8], [a * w * 0.5, 2 + b * h * 0.42]], "B", 0, 1.1, 0.3)));
    // Printed night sky: stars, and a few more every stage.
    [[-7, 8.4], [7.4, -4], [7, 7], [-7.6, -3], [0.6, 9], [-1.4, -5.6], [-9, 2.6], [9.4, 2]].slice(0, 3 + k.st + (k.lv >= 8) - (k.st >= 4 && k.lv < 20)).forEach(([x, y], i) => { const r = i % 2 ? 1.1 : 1.6; p.poly(Array.from({ length: 10 }, (_, j) => [x + sin(j * 36 * D) * (j % 2 ? r * 0.45 : r), y + cos(j * 36 * D) * (j % 2 ? r * 0.45 : r)]), i % 2 ? "J" : "T", i % 2 ? 2 : 1, 0); });
    p.rect(-3, -h - 1.8, 3, -h + 1, "T", "round", 0.8);
    if (k.st >= 2) for (const [x, y, q] of [[-w - 2, 13, 1], [w + 2.6, 6, -1], [w + 1, -5, 1]]) p.leaf([x, y], [x + q * -2, y + 5], 1.1, "W", { bend: q * 0.6, rib: false });
    return { span: [-5, 9, 2.6], wrap: [-17.4, -19.8, -22.2, -24.6], wrapw: 2.6, runes: false, gem: [0, 2], tail: [0, -26], wing: [2, w - 1] };
  },
  fishbread(p, k) {
    const w = t => t < 0.5 ? 2.6 + 5.6 * sin(PI / 2 * t / 0.5) ** 1.3 : 8.2 * max(0, 1 - ((t - 0.5) / 0.5) ** 2.5) ** 0.5, at = y => w((y + 15) / 38);
    both(d => p.curve([[0, -11], [d * 3.4, -15], [d * (9 + k.st * 0.6), -23.4], [d * 3.4, -22.6], [0, -19]], "B")); for (const x of [-5.4, -2.6, 2.6, 5.4]) p.mark([[x * 0.4, -14.6], [x, -20.6]], "T", 0, 0.45, 0.7);
    p.curve([[5, 7], [12.6 + k.st, 5], [10.6, -1], [5, -3]], "T"); if (k.st >= 1) p.curve([[-5, 8], [-11 - k.st, 5], [-9, 0], [-4, -1]], "T");
    p.lathe(-15, 23, w, "B", "tube");
    // The seam of the iron, scales, gill, eye, a mouth full of red beans.
    p.mark(Array.from({ length: 25 }, (_, i) => [-w(i / 24) * 0.86, -15 + i / 24 * 38]), "T", 1, 0.4, 0.6);
    for (let y = -8, r = 0; y < 9; y += 3, r++) for (let x = -7.4 + (r % 2) * 1.8; x <= 7; x += 3.6) if (abs(x) < at(y) - 1.6) p.mark(smooth([[x - 1.6, y + 1.2], [x, y - 0.6], [x + 1.6, y + 1.2]]), "T", 0, 0.5, 0.8);
    p.mark(smooth([[-7.6, 9.6], [-1, 12.4], [7.6, 9.6]]), "T", 0, 0.7, 0.85); p.ellipse(-2.2, 16.4, 2, 2, "W"); p.ellipse(-1.8, 16.8, 1.15, 1.15, "G", 0); p.dot(-2.4, 17.4, "W", 2, 0.4);
    p.curve([[1.6, 23.4], [3, 20.6], [5.4, 19], [6.4, 20.4], [4.6, 22.6]], "J"); for (const [x, y] of [[3, 22.2], [4.6, 21.2]]) p.dot(x, y, "J", 3, 0.36);
    if (k.st >= 2) for (const x of [-5, 1]) p.stroke([[x, 25.4], [x + 0.9, 26.8], [x - 0.2, 28.4], [x + 0.9, 30]], 0.5, "W", "round", 0.2);
    return { span: [-6, 9, 1.4], wrap: [-13.4, -11.8, -10.2, -8.6], wrapw: 5, runes: false, gem: [0.4, 3], tail: [0, -21], wing: [-9, 4] };
  },
  bottle(p, k) {
    p.lathe(-20, 26, t => t < 0.56 ? 7.4 * min(1, t * 14 + 0.45) ** 0.5 : t < 0.76 ? 2.7 + 4.7 * (1 + cos((t - 0.56) / 0.2 * PI)) / 2 : 2.7, "B", "tube");
    p.lathe(-15, 4.6, t => 3.5 + 0.5 * cos(t * 6.3), "T", "tube"); for (let y = -12; y < 3; y += 2.4) p.mark([[-2.4, y], [1.4 + sin(y * 5), y + 0.2]], "G", 0, 0.38, 0.8); p.rect(-4.4, -6.2, 4.4, -4.4, "J");
    p.mark(smooth([[-5.8, -15], [-6, -4], [-5.6, 5]]), "W", 1, 1.1, 0.75); p.mark([[-1.6, 14], [-1.6, 21]], "W", 1, 0.7, 0.7); p.mark([[5.8, -14], [6, 0]], "W", 1, 0.45, 0.5);
    p.rect(-3.4, 20, 3.4, 22, "B", "round", 0.8); p.poly([[-2.1, 24], [2.1, 24], [2.6, 29], [-2.6, 29]], "G", "round", 0.6);
    if (k.st >= 1) { p.rect(-7.9, -18.4, 7.9, -16.4, "T", "round", 0.8); p.rect(-3.3, 12.4, 3.3, 14.4, "J"); }
    if (k.st >= 2) both(d => p.stroke([[d * 7.2, -10], [d * 11.6, -5], [d * 11, 1], [d * 7.4, 3]], 0.95, "T", "round", 0.6));
    return { span: [-12, 2, 1.4], gem: [0, -5.2], tail: [0, 10], wing: [-1, 7] };
  },
  hourglass(p, k) {
    const w = 11 + k.st * 0.5;
    both(d => p.lathe(-17, 17, t => 1.1 + 0.5 * sin(t * PI * 4) ** 2, "G", "tube", () => d * (w - 1.8)));
    p.lathe(-18, 18, t => 1.1 + 7.4 * sin(PI / 2 * min(1, abs(t * 2 - 1) * 1.25)) ** 1.3, "W", "tube");
    // Golden sand: some above, a hill below, a thread between them.
    p.curve([[-7.4, -16.8], [7.4, -16.8], [5, -11.4], [0, -7.4], [-5, -11.4]], "B"); p.shape([...smooth([[-6.8, 11], [0, 9.6], [6.8, 11]]), ...smooth([[6.8, 11], [3.6, 5], [0, 1.2]]), ...smooth([[0, 1.2], [-3.6, 5], [-6.8, 11]])], "B"); p.stroke([[0, 2], [0, -9]], 0.45, "B");
    for (let i = 0; i < 6 + k.st * 2; i++) { p.dot((k.r(80 + i) - 0.5) * 9, i % 2 ? -14 + k.r(90 + i) * 4 : 6 + k.r(90 + i) * 4, k.st >= 2 && i % 3 === 0 ? "J" : "W", 3, 0.35); if (k.st >= 2 && i % 3 === 0) p.shine(); }
    p.mark(smooth([[-6.4, 15.6], [-5.2, 9], [-2, 4]]), "W", 2, 1, 0.95); p.mark(smooth([[-6.4, -15.6], [-5.2, -9], [-2, -4]]), "W", 2, 1, 0.95); p.mark(smooth([[6.6, 14], [5.6, 9.6]]), "W", 2, 0.5, 0.8);
    both(d => { p.rect(-w, d * 18.8 - 2, w, d * 18.8 + 2, "T", "round", 0.9); if (k.st >= 1) both(q => p.ellipse(q * (w - 1.8), d * 21.8, 1.7, 1.7, "T")); });
    if (k.st >= 2) p.poly([[-3.6, 20.6], [0, 26 + k.st * 0.4], [3.6, 20.6]], "J", "round", 0.4); if (k.st >= 3) p.poly([[-3.6, -20.6], [0, -26 - k.st * 0.4], [3.6, -20.6]], "J", "round", 0.4);
    return { span: [-14, 14, 7], wrap: [19.6, -18, 17.8, -19.8], wrapw: 13, runes: false, gem: [0, 0], tail: [0, -22], wing: [0, w - 1] };
  },
  snowstaff(p, k) {
    p.lathe(-27, 6, 1.25, "G"); p.stroke([[-3.4, -9], [0, -11.6], [4, -10]], 1.4, "T"); p.stroke([[1.4, -11], [4.4, -13], [6.4, -18]], 1.3, "T", "round", 1.6);
    const r = 12 + k.st * 0.8;
    for (let i = 0; i < 6; i++) {
      const a = i * PI / 3, q = (d, o) => [sin(a) * d + cos(a) * o, 13 + cos(a) * d - sin(a) * o];
      both(d => { p.poly([q(r * 0.42, 0), q(r * 0.72, d * r * 0.34), q(r * 0.86, d * r * 0.36), q(r * 0.6, 0)], "B", "round", 0.2); if (k.st >= 3) p.poly([q(r * 0.66, 0), q(r * 0.86, d * r * 0.18), q(r * 0.96, d * r * 0.18), q(r * 0.8, 0)], "B", "round", 0.2); });
      p.poly([q(0, -1), q(r * 0.8, -0.95), q(r * 1.04, 0), q(r * 0.8, 0.95), q(0, 1)], "B", "round", 0.2); if (k.st >= 2) p.poly([q(r * 0.98, 0), q(r * 1.08, 1.3), q(r * 1.22, 0), q(r * 1.08, -1.3)], "J", "round", 0.2);
    }
    p.poly(arc(0, 13, 3.4 + k.st * 0.4, 0, 300, 5), "J", "round", 0.4);
    return { span: [-24, -14, 0.5], gem: [0, 13], tail: [0, -26], wing: [-3, 2] };
  },
  guitar(p, k) {
    const b = 9 + k.st * 0.3;
    if (k.st >= 3) both(d => p.leaf([d * 5, -14], [d * 15, -23], 2.6, "B", { bend: d * -1.6, rib: false }));
    if (k.st >= 1) both(d => p.curve([[d * 3, -5], [d * 7, -2], [d * (10 + k.st * 0.8), 6 + k.st], [d * 8.6, -6], [d * 6, -10]], "B"));
    p.curve([[0, -0.4], [5.4, -1.4], [6.8, -5.6], [5.8, -9.4], [8.4, -12.4], [b, -17], [5.6, -22], [0, -22.8], [-5.6, -22], [-b, -17], [-8.4, -12.4], [-5.8, -9.4], [-6.8, -5.6], [-5.4, -1.4]], "B");
    p.curve([[3, -5], [6.6, -13], [5.4, -19.6], [1.4, -14]], "T");
    p.lathe(-4, 21, 1.6, "G"); for (let y = 0; y < 20; y += 2.8) p.mark([[-1.6, y], [1.6, y]], "T", 2, 0.35);
    p.poly([[-1.8, 20.4], [-3.8, 25], [-2.6, 28], [3.8, 27], [3, 23], [1.8, 20.4]], "G", "round", 0.6); for (const y of [22.6, 24.4, 26.2]) both(d => p.ellipse(d * 4.4, y, 1.1, 0.75, "T"));
    p.ellipse(0, -8.4, 2.8, 2.8, "G", 0); p.mark(arc(0, -8.4, 3.3, 0, 360, 24), "T", 2, 0.45); p.rect(-3.6, -18, 3.6, -16.2, "T"); for (const x of [-0.9, -0.3, 0.3, 0.9]) p.mark([[x, -17], [x, 23]], "W", 1, 0.18, 0.9);
    return { span: [2, 17, 0.3], gem: [0, -8.4], tail: [0, -23], wing: [-12, 8] };
  },
  cactus(p, k) {
    const h = 3 + k.st * 1.1;
    p.stroke([[-2, 0.4], [-7.4, 0.6], [-9.4, 3], [-9.4, 7 + h]], 2.4, "B", "round", 2.4); p.stroke([[2, 4.4], [7.4, 4.6], [9.4, 7], [9.4, 10 + h]], 2.4, "B", "round", 2.4); if (k.st >= 3) p.stroke([[-2, 12], [-6, 13], [-7, 15], [-7, 20]], 1.8, "B", "round", 1.8);
    p.lathe(-14, 23.6, t => 4 * min(1, (1 - t) / 0.12) ** 0.5, "B", "tube");
    for (const x of [-2.2, 0, 2.2]) p.mark(smooth([[x, -12], [x * 1.12, 6], [x * 0.7, 22]]), "B", 0, 0.45, 0.6);
    for (let y = -10, i = 0; y < 21; y += 2.8, i++) for (const x of i % 2 ? [-1.1, 1.1] : [-3.1, 3.1]) { p.mark([[x - 0.7, y + 0.7], [x, y], [x + 0.7, y + 0.7]], "W", 2, 0.26, 0.95); }
    p.poly([[-7.6, -11], [7.6, -11], [6, -25.4], [-6, -25.4]], "G", "round", 0.9); p.rect(-9, -14, 9, -9.8, "G", "round", 0.9); p.mark([[-6.8, -17], [-3.4, -19], [0, -17], [3.4, -19], [6.8, -17]], "T", 2, 0.8);
    const f = (x, y, r) => { for (let i = 0; i < 6; i++) { const a = (i * 60 - 90) * D; p.leaf([x, y], [x + sin(a) * r * 1.2, y + max(-0.3, cos(a)) * r], r * 0.4, "J", { rib: false, belly: 0.6 }); } p.dot(x, y, "W", 2, r * 0.24); };
    if (k.st >= 1) f(0, 24, 3.4 + k.st * 0.3); if (k.st >= 2) { f(-9.4, 9.4 + h, 2.5); f(9.4, 12.4 + h, 2.5); }
    return { span: [-6, 15, 0.9], gem: [0, -19.6], tail: [8, -13], wing: [-2, 4] };
  },
  satellite(p, k) {
    const w = 6 + k.st * 0.9, e = 5 + w * 1.7;
    p.lathe(-26, -6, 1.35, "G"); both(d => p.stroke([[0, 0.5], [d * 6, 0.5]], 0.7, "G"));
    both(d => { p.rect(min(d * 5.4, d * e), -5.4, max(d * 5.4, d * e), 6.4, "T", "round", 0.5); for (let i = 0; i < 4; i++) for (const [a, b] of [[-4.6, 0], [1, 5.6]]) { const q = (e - 5.4) / 4, x0 = 5.4 + i * q + 0.4, x1 = 5.4 + (i + 1) * q - 0.4; p.rect(min(d * x0, d * x1), a, max(d * x0, d * x1), b, "G", (i + (a > 0)) % 2 ? 2 : 3, 0.2); } });
    p.rect(-4.6, -8, 4.6, 9.4, "B", "round", 1); p.mark([[-4.6, -5.4], [4.6, -5.4]], "B", 0, 0.35, 0.7); both(d => p.ellipse(d * 2, -4, 0.7, 0.7, "J"));
    p.shape([...arc(0, 23, 10.4, 112, 248, 24), ...smooth([[-9.6, 19], [0, 16.6], [9.6, 19]])], "B"); p.shape(smooth([[-9.6, 19], [0, 21], [9.6, 19], [0, 16.6]], true), "B", 0); p.stroke([[0, 17], [0, 24]], 0.5, "G"); p.ellipse(0, 24.6, 1.8, 1.8, "J"); p.shine();
    if (k.st >= 2) both(d => p.poly([[d * 4, -7], [d * 8.6, -13.6], [d * 2, -10]], "B"));
    if (k.st >= 3) { p.ring(0, 24.6, 4.4, 0.4, "J", "round", 30, 150); p.shine(); }
    return { span: [-23, -11, 0.5], gem: [0, 3], tail: [0, -26], wing: [-12, 2] };
  },
  candle(p, k) {
    p.stroke([[0, 13], [0.4, 15.4], [0, 17]], 0.45, "G"); const f = 1 + k.st * 0.13, fire = (x, y, s, m) => { p.shape(smooth([[x, y], [x + 3 * s, y + 1.6 * s], [x + 3.6 * s, y + 5 * s], [x + 1.4 * s, y + 8 * s], [x + 0.6 * s, y + 12 * s], [x - 1.6 * s, y + 8.4 * s], [x - 3.6 * s, y + 5 * s], [x - 3 * s, y + 1.6 * s]], true), m); p.shine(); };
    fire(0, 14.6, f, "J"); fire(0, 15.4, f * 0.55, "W");
    if (k.st >= 1) both(d => { p.lathe(-15, -4.6 + k.st, 1.5, "T", "tube", () => d * 7); fire(d * 7, -4.4 + k.st, 0.42, "J"); });
    p.lathe(-14, 13, 3.6, "B", "tube"); for (let y = -13; y < 9; y += 5.4) p.poly([[-3.6, y], [3.6, y + 3], [3.6, y + 5.2], [-3.6, y + 2.2]], "T", 2, 0);
    p.curve([[-3.8, 13.4], [0, 14.4], [3.8, 13.4], [3.8, 11], [2.6, 8], [1.6, 11.4], [0, 11.8], [-1.4, 7], [-2.8, 6.6], [-3.8, 10]], "B");
    const w = 9.4 + k.st * 0.6; p.rect(-w, -25, w, -15.6, "G", "round", 1.2);
    p.shape([[-w - 0.2, -15.2], [w + 0.2, -15.2], ...smooth([[w + 0.2, -17], [w * 0.78, -20.4], [w * 0.52, -17.6], [w * 0.24, -20.8], [0, -17.8], [-w * 0.26, -21], [-w * 0.52, -17.6], [-w * 0.78, -20.2], [-w - 0.2, -17]])], "T");
    for (let i = -3; i <= 3; i++) p.ellipse(i * w * 0.29, -15, 1.25, 1.1, i % 2 ? "J" : "T");
    return { span: [-10, 5, 1.2], gem: [0, -22], tail: [8, -20], wing: [-2, 4] };
  },
  mirror(p, k) {
    p.lathe(-26, 0, t => 1.6 + sin(t * PI * 2) ** 2 * 0.9, "G"); p.ellipse(0, -25.8, 2.6, 2.2, "T"); p.ellipse(0, -13, 2, 0.9, "T");
    const r = 9 + k.st * 0.6;
    if (k.st >= 3) both(d => p.stroke([[d * 2, 1], [d * 8, -1.6], [d * 9.4, -6], [d * 6.4, -7.4]], 1, "T", "round", 0.5));
    p.ellipse(0, 12, r + 0.4, r + 2.8, "T"); p.ellipse(0, 12, r - 1.8, r + 0.4, "T", 0); p.ellipse(0, 12, r - 2.2, r, "B");
    p.poly([[-r * 0.62, 10], [r * 0.1, 12 + r * 0.9], [r * 0.38, 12 + r * 0.78], [-r * 0.5, 6.4]], "W", 1, 0.3); p.poly([[-r * 0.2, 4.6], [r * 0.55, 15.6], [r * 0.62, 14], [-r * 0.06, 4]], "W", 1, 0.2);
    const n = 4 + k.st * 2; for (let i = 0; i < n; i++) { const a = i * 2 * PI / n; p.ellipse(sin(a) * r, 12 + cos(a) * (r + 2.4), 1.4, 1.4, k.st >= 2 && i % 2 ? "J" : "T"); }
    p.curve([[-3.4, 1.4], [0, 2.6], [3.4, 1.4], [2, -1.4], [-2, -1.4]], "T");
    return { span: [-20, -4, 0.5], gem: [0, 24.6], tail: [0, -26], wing: [-3, 2.4] };
  },
};

// Shapes that look better standing up than lying on the diagonal.
export const ROT = { foldfan: 0, umbrella: 20, scissors: 25, sock: 15, signpost: 12, pillow: 20, hourglass: 14, cactus: 0, satellite: 35, candle: 0, snowstaff: 30, clockstaff: 25, bottle: 28, roundfan: 30, mirror: 30, antenna: 0, birdpole: 0, claw: 35, flagspear: 0 };

// What the main part is made of; the painter adds the matching surface.
export const LOOK = {
  ruler: "wood", slab: "wood", mallet: "wood", bat: "wood", roller: "wood", birdpole: "wood", guitar: "wood",
  rock: "stone", bamboo: "soft", cactus: "soft", cornspear: "soft", fishbread: "soft", candle: "soft", spikeclub: "stone",
  sock: "cloth", pillow: "cloth", flagspear: "cloth", umbrella: "cloth", roundfan: "cloth", foldfan: "cloth", brush: "soft",
  icicle: "glass", bottle: "glass", hourglass: "glass", mirror: "glass", snowstaff: "glass", rapier: "glass", pencil: "soft", whaleblade: "soft",
};
