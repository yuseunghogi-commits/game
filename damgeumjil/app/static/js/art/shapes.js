// One hand-designed silhouette per entry. k = { st: stage 0-4, lv, r(n): stable random 0-1, style }.
// Every shape returns anchors that the shared decoration pass uses:
//   span: [y0, y1, halfWidth]  where runes and grooves go      gem: [x, y]  emblem position
//   tail: [x, y] tassel position     wing: [y, halfWidth] side ornaments     c: centre line of the span
const { sin, cos, PI, min, max, abs } = Math;
const taper = (w, tip = 0.15, pow = 1) => t => w * min(1, (1 - t) / tip) ** pow;

function grip(p, k, y0 = -12, y1 = -23, w = 1.5, long = 0) {
  p.lathe(y1 - long, y0, w, "G");
  if (k.lv >= 2) for (let y = y1 + 1.5; y < y0; y += 3) p.mark([[-w, y + 1], [w, y]], "G", 0);
  const r = 1.9 + k.st * 0.35;
  if (k.st >= 1) p.ellipse(0, y1 - long - 1, r, r, "T");
  else if (k.lv >= 3) p.rect(-1.6, y1 - 1, 1.6, y1 + 1, "T");
  return [0, y1 - long - 2];
}

// Six guard families; each grows with the stage.
function guard(p, k, y, w, style = k.style % 6) {
  const g = w + [0.6, 2.6, 4, 5.2, 6.2][k.st];
  if (k.st === 0) { p.rect(-g, y - 0.9, g, y + 0.9, k.lv >= 4 ? "T" : "G"); return; }
  if (style === 0) p.rect(-g, y - 1.2, g, y + 1.2, "T");
  else if (style === 1) p.stroke([[-g, y + 3.4], [-g * 0.5, y], [g * 0.5, y], [g, y + 3.4]], 1.4, "T");
  else if (style === 2) p.stroke([[-g, y - 3], [-g * 0.45, y], [g * 0.45, y], [g, y - 3]], 1.4, "T");
  else if (style === 3) p.ellipse(0, y, g, 2.3, "T");
  else if (style === 4) { p.stroke([[-g, y + 2.6], [0, y], [g, y - 2.6]], 1.4, "T"); }
  else p.poly([[-g, y + 1.5], [-w, y - 1.8], [w, y - 1.8], [g, y + 1.5], [w * 0.6, y + 0.8], [0, y + 2.4], [-w * 0.6, y + 0.8]], "T");
  if (k.st >= 2 && style !== 3) { p.ellipse(-g, y + [0, 3.4, -3, 0, 2.6, 1.5][style], 1.5, 1.5, "T"); p.ellipse(g, y + [0, 3.4, -3, 0, -2.6, 1.5][style], 1.5, 1.5, "T"); }
}


export const SHAPES = {
  // --- swords -------------------------------------------------------------------
  ruler(p, k) {
    p.lathe(-10, 26, 3.2, "B");
    for (let y = -8, i = 0; y < 26; y += 2.4, i++) p.mark([[3.2, y], [i % 3 ? 1.6 : 0, y]], "G", 0);
    const tail = grip(p, k); guard(p, k, -11, 3.4, 0);
    return { span: [-6, 23, 1.4], gem: [0, -11], tail, wing: [-6, 3.4] };
  },
  rapier(p, k) { // three streaks of rain, each one longer
    const g = [3.4, 4, 4.4, 4.8, 5.2][k.st];
    p.lathe(-9, 15 + k.st * 0.6, t => 1.5 * min(1, (1 - t) / 0.3), "B", "ridge", () => -g); p.lathe(-9, 7 + k.st * 0.8, t => 1.5 * min(1, (1 - t) / 0.3), "B", "ridge", () => g);
    p.lathe(-9, 27, t => 2.1 * min(1, (1 - t) / 0.2), "B");
    const tail = grip(p, k, -12, -23, 1.5);
    p.stroke([[-g - 2.4, -7], [-g, -11], [g, -11], [g + 2.4, -7]], 1.6, "T");
    if (k.st >= 1) { p.ellipse(-g, 18 + k.st, 1.5, 2.2, "J"); p.ellipse(g, 11 + k.st, 1.5, 2.2, "J"); }
    return { span: [-5, 20, 0.7], gem: [0, -11], tail, wing: [-9, g + 1.6] };
  },
  bamboo(p, k) {
    const nodes = [-19, -9, 1, 11, 20];
    p.lathe(-26, 26, t => { const y = -26 + 52 * t; return 2.1 + max(0, 0.9 - abs(nodes.reduce((a, n) => abs(y - n) < abs(a) ? y - n : a, 9)) * 0.6); }, "B");
    p.poly([[-3, 27], [3, 27], [3, 18.5]], null);
    for (const n of nodes) p.mark([[-3, n], [3, n]], "T", 0);
    const leaf = (x, y, d, l) => p.poly([[x, y], [x + d * l * 0.45, y + l * 0.6], [x + d * l, y + l * 0.85], [x + d * l * 0.7, y + l * 0.2]], "T");
    leaf(1.5, 11, 1, 7 + k.st); if (k.st >= 1) leaf(-1.5, 1, -1, 7 + k.st); if (k.st >= 2) leaf(1.5, -9, 1, 6 + k.st); if (k.st >= 3) leaf(-1.5, 18, -1, 7);
    p.lathe(-24, -12, 2.4, "G");
    return { span: [-6, 17, 0.8], gem: [0, -9], tail: [0, -26], wing: [-8, 2.6] };
  },
  crescentguard(p, k) {
    p.lathe(-9, 27, t => 2.9 * min(1, (1 - t) / 0.25) ** 0.8, "B");
    const tail = grip(p, k);
    const r = 6.5 + k.st * 1.4;
    p.fill((x, y) => { const a = Math.hypot(x, y + 7), b = Math.hypot(x, y + 7 - r * 0.5); return a <= r && b > r * 0.94 ? x / r : false; }, "T", "round");
    return { span: [-4, 21, 1.2], gem: [0, -11], tail, wing: [-2, 3] };
  },
  flamberge(p, k) {
    p.lathe(-10, 27, t => (3 + sin(t * 31) * 0.5) * min(1, (1 - t) / 0.2), "B", "ridge", t => sin(t * 21) * 1.7 * min(1, (1 - t) * 4));
    const tail = grip(p, k); guard(p, k, -11, 3.4, 1);
    return { span: [-6, 20, 0.8], gem: [0, -11], tail, wing: [-6, 4], c: t => sin((t * 26 + 4) / 37 * 21) * 1.5 };
  },
  icicle(p, k) {
    p.lathe(-11, 27, t => 4.6 * (1 - t) ** 0.75 + 0.2, "B");
    const n = 1 + k.st;
    for (let i = 1; i <= n; i++) { p.poly([[i * 2.3, -9], [i * 2.3 + 2.4, -9], [i * 2.3 + 1.6, 9 - i * 3]], "B"); p.poly([[-i * 2.3, -9], [-i * 2.3 - 2.4, -9], [-i * 2.3 - 1.6, 5 - i * 3]], "B"); }
    p.rect(-3.6 - n * 2, -12, 3.6 + n * 2, -9, "T");
    return { span: [-5, 18, 1], gem: [0, -11], tail: grip(p, k, -13), wing: [-9, 4 + n * 2] };
  },
  leafblade(p, k) {
    p.lathe(-10, 27, t => 1.8 + 3.4 * sin(PI * min(1, t * 0.92 + 0.02) ** 1.3) - (t > 0.9 ? (t - 0.9) * 18 : 0), "B");
    p.mark([[0, -9], [0, 22]], "T", 0);
    const tail = grip(p, k);
    for (const [a, d] of [[-4.5, 2.5], [4.5, 2.5], [-3.2, -1.8], [3.2, -1.8], [0, 3.6]].slice(0, 2 + k.st)) p.ellipse(a * (0.8 + k.st * 0.1), -11 + d, 2.3, 2.3, "J");
    if (k.st < 1) p.rect(-4, -11.8, 4, -10.2, "T");
    return { span: [-3, 18, 1.8], gem: [0, -11], tail, wing: [-5, 3] };
  },
  // --- single-edged blades -----------------------------------------------------------
  cleaver(p, k) {
    p.poly([[-3.4, -9], [6.6, -7], [7.6, 21], [4.5, 24.5], [-3.4, 24.5]], "B");
    p.mark([[4.6, -6], [5.4, 21]], "B", 3); p.mark([[5.8, -6], [6.6, 21]], "W", 1);
    p.hole(-0.4, 20.5, 1.7);
    const tail = grip(p, k, -9, -23, 2); p.rect(-3, -11, 3, -8.6, "T");
    if (k.st >= 2) for (let i = 0; i < 3; i++) p.ring(-5, 4 + i * 5, 1.9, 0.8, "T");
    return { span: [-4, 15, 2], gem: [0, -9.6], tail, wing: [-7, 4] };
  },
  saber(p, k) {
    const c = t => 4 - 13 * (t - 0.32) ** 2 * 1.9;
    p.lathe(-11, 26, taper(2.9, 0.22, 0.8), "B", "ridge", c);
    const tail = grip(p, k, -12, -23, 1.5);
    p.stroke([[-3, -11], [4, -11], [6 + k.st * 0.6, -16], [4, -22], [0, -24]], 1 + k.st * 0.12, "T");
    if (k.st >= 3) p.stroke([[-2, -11], [-7, -8], [-8, -4]], 1.1, "T");
    return { span: [-6, 17, 1], gem: [0, -11], tail, wing: [-5, 4], c: t => c((5 + t * 23) / 37) };
  },
  broadsabre(p, k) {
    const c = t => -1 + 3.4 * t - 7.5 * max(0, t - 0.45) ** 1.4;
    p.lathe(-10, 26, t => [2.4 + 1 * t, (2.4 + 5 * t ** 1.2) * min(1, (1.02 - t) / 0.28) ** 0.7], "B", "ridge", c);
    const n = 1 + k.st;
    for (let i = 0; i < n; i++) p.ring(-4 + i * 0.3, 14 - i * 4.4, 1.9, 0.75, "T");
    const tail = grip(p, k, -12, -23, 1.6); guard(p, k, -11, 3, 3);
    return { span: [-5, 14, 1.6], gem: [0, -11], tail, wing: [-6, 4], c: () => 0.8 };
  },
  katana(p, k) {
    const c = t => 1.5 - 6.5 * (t - 0.3) ** 2;
    p.lathe(-8, 27, taper(2.1, 0.12, 0.9), "B", "ridge", c);
    for (let y = -6; y < 24; y += 3) p.mark([[c((y + 8) / 35) + 0.6 + (y % 2 ? 0.6 : 0), y], [c((y + 9.5) / 35) + 1.1, y + 1.5]], "W", 1);
    p.lathe(-26, -9, 1.6, "G"); for (let y = -24; y < -10; y += 3.4) { p.mark([[-1.6, y], [1.6, y + 1.7]], "T", 1); p.mark([[1.6, y], [-1.6, y + 1.7]], "T", 1); }
    p.ellipse(0, -8.6, 3.4 + k.st * 0.9, 1.8, "T");
    return { span: [-4, 20, 0.8], gem: [0, -9], tail: [0, -26], wing: [-3, 3], c: t => c((4 + t * 24) / 35) };
  },
  sashimi(p, k) { // long single-edged slicer, tip cut at a slant
    p.lathe(-8, 28, t => [1.6 + k.st * 0.12, (2.6 + k.st * 0.2) * min(1, (1.03 - t) / 0.28)], "B");
    p.mark([[1.7, -7], [1.7, 17]], "W", 1); p.mark([[-0.4, -6], [-0.4, 20]], "B", 1);
    p.lathe(-25, -8, 2, "G"); p.rect(-2.3, -10.4, 2.3, -7.4, "T"); p.rect(-2.3, -26, 2.3, -23.6, "T");
    if (k.st >= 1) p.stroke([[1.4, -8], [4.4 + k.st * 0.6, -10], [5 + k.st * 0.8, -14 - k.st]], 1.1, "T", "round", 0.6);
    if (k.st >= 2) p.poly([[-1.6, 24], [-4.6 - k.st * 0.6, 19], [-1.6, 15]], "B");
    return { span: [-4, 19, 0.6], gem: [0, -9], tail: [0, -26], wing: [-5, 2.6] };
  },
  // --- daggers ---------------------------------------------------------------------------
  pencil(p, k) {
    p.lathe(-18, 11, 3.6, "B"); p.mark([[-1.2, -18], [-1.2, 11]], "B", 0); p.mark([[1.4, -18], [1.4, 11]], "B", 0);
    p.lathe(11, 21, t => 3.6 * (1 - t) + 0.3, "W", 1);
    p.poly([[-3.6, 11], [-1.8, 13.5], [0, 11], [1.8, 13.5], [3.6, 11], [3.6, 10], [-3.6, 10]], "B");
    p.lathe(17, 23, t => 1.6 * (1 - t) + 0.2, "G", 0);
    p.rect(-3.8, -21, 3.8, -17, "G"); p.mark([[-3.8, -19], [3.8, -19]], "G", 0); p.ellipse(0, -22.5, 3.6, 2.8, "T");
    if (k.st >= 1) guard(p, k, -10, 3.8, 5);
    return { span: [-7, 9, 1.4], gem: [0, -10], tail: [0, -24], wing: [-8, 4] };
  },
  claw(p, k) {
    const n = k.st >= 3 ? 5 : k.st >= 1 ? 4 : 3;
    for (let i = 0; i < n; i++) { const o = (i - (n - 1) / 2) * 4.4; p.stroke([[o, -10], [o * 1.2 - 1, 4], [o * 1.15 + 1, 14], [o * 0.9 + 6, 23 - abs(o) * 0.5]], 1.9, "B", "round", 0.4); }
    const w = n * 2.3 + 1.6;
    p.ellipse(0, -11, w, 3.4, "T"); p.lathe(-22, -13, 2.6, "G"); p.rect(-4, -24, 4, -21, "T");
    return { span: [-9, 10, 0.6], gem: [0, -11], tail: [0, -24], wing: [-11, w] };
  },
  paring(p, k) {
    p.lathe(-7, 20, t => [2.2 * min(1, (1 - t) / 0.2), (4 - t) * min(1, (1.02 - t) / 0.5) ** 0.6], "B");
    p.lathe(-22, -7, t => 2.2 + sin(t * PI) * 0.8, "G"); p.dot(0, -11, "T", 3); p.dot(0, -17, "T", 3);
    p.rect(-3, -8.4, 4, -6, "T");
    p.stroke([[2, 12], [5, 14], [7, 11], [6, 7]], 0.9 + k.st * 0.15, "J");
    if (k.st >= 1) p.ellipse(6.5, 5, 2 + k.st * 0.6, 2 + k.st * 0.6, "J");
    if (k.st >= 2) guard(p, k, -7, 3, 2);
    return { span: [-3, 12, 1.4], gem: [0, -7], tail: [0, -23], wing: [-5, 4] };
  },
  stiletto(p, k) { // a street lamp turned upside down: the light sits in the guard
    p.lathe(-6, 26, t => 2.9 * (1 - t) ** 0.8 + 0.3, "B");
    p.lathe(-23, -13, 1.4, "G"); p.rect(-2.4, -26, 2.4, -22.6, "T");
    const w = 4.4 + k.st * 0.5;
    p.poly([[-w - 1.6, -13], [w + 1.6, -13], [w - 1, -4.6], [-w + 1, -4.6]], "J"); p.rect(-w - 2.4, -14.6, w + 2.4, -12.4, "T"); p.rect(-w, -5.8, w, -4, "T");
    for (const x of [-w * 0.42, w * 0.42]) p.stroke([[x, -13], [x * 0.8, -5]], 0.6, "T");
    if (k.st >= 1) for (const d of [-1, 1]) p.stroke([[d * (w + 1), -13], [d * (w + 3.6 + k.st * 0.4), -9], [d * (w + 2), -4 + k.st]], 0.9, "T", "round", 0.6);
    return { span: [-2, 16, 0.9], gem: [0, -9], tail: [0, -26], wing: [-2, 2.4] };
  },
  spider(p, k) {
    p.lathe(-4, 24, t => 2.6 * min(1, (1 - t) / 0.6) ** 0.7, "B");
    const legs = 1 + min(3, k.st);
    for (let i = 0; i < legs; i++) for (const d of [-1, 1]) p.stroke([[0, -8 + i], [d * (6 + i * 1.3), -4 + i * 5], [d * (8 + i), 3 + i * 4], [d * (5 + i), 9 + i * 4]], 1, "T", "round", 0.6);
    p.ellipse(0, -8, 4 + k.st * 0.3, 4.4, "T"); p.ellipse(0, -15.5, 3.4 + k.st * 0.4, 4.4 + k.st * 0.3, "G");
    p.lathe(-25, -19, 1.1, "G");
    return { span: [-1, 17, 0.9], gem: [0, -9], tail: [0, -25], wing: [-4, 3] };
  },
  // --- greatswords ----------------------------------------------------------------------------
  slab(p, k) {
    p.rect(-6.5, -9, 6.5, 23, "B"); p.rect(-5, 22, -2.6, 26, "B"); p.rect(2.6, 22, 5, 26, "B");
    p.rect(-4.8, -5, 4.8, 17, "B", 1); for (let y = -4; y < 17; y += 3) { p.mark([[-4.6, y], [4.6, y]], "B", 3); p.mark([[-4.6, y - 1], [4.6, y - 1]], "B", 0); }
    const tail = grip(p, k, -10, -23, 1.8); p.rect(-7.4 - k.st * 0.5, -11.4, 7.4 + k.st * 0.5, -8.4, "T");
    if (k.st >= 2) p.rect(-7.4, 18, 7.4, 20.5, "T");
    return { span: [-2, 15, 2.4], gem: [0, -10], tail, wing: [-6, 7] };
  },
  rock(p, k) {
    const j = i => (k.r(40 + i) - 0.5) * 3;
    const L = [], R = [];
    for (let i = 0; i <= 6; i++) { const y = -9 + i * 5.4, w = [5, 6.6, 6, 7, 6.2, 5.2, 2.4][i]; L.push([-w + j(i), y]); R.unshift([w + j(i + 9), y]); }
    p.poly([...L, [j(20), 27], ...R], "B");
    for (let i = 0; i < 7; i++) p.ellipse((k.r(60 + i) - 0.5) * 8, -5 + i * 4, 0.9 + k.r(70 + i) * 0.6, 0.9, "B", 0);
    const tail = grip(p, k, -9, -23, 1.8); guard(p, k, -10, 5, 0);
    if (k.st >= 2) p.mark([[j(1), -6], [j(2) + 1, 2], [j(3) - 1, 9], [j(4), 18]], "J", 2);
    return { span: [-2, 17, 2], gem: [0, -10], tail, wing: [-6, 6] };
  },
  railblade(p, k) {
    for (let y = -7; y < 21; y += 4.2) p.rect(-6.4, y, 6.4, y + 1.8, "G");
    p.lathe(-10, 23, 1.4, "B", "ridge", () => -4); p.lathe(-10, 23, 1.4, "B", "ridge", () => 4);
    p.poly([[-5.4, 22], [5.4, 22], [0, 28]], "B");
    const tail = grip(p, k, -11, -23, 1.7); p.rect(-7 - k.st * 0.6, -12, 7 + k.st * 0.6, -9, "T");
    if (k.st >= 1) p.ellipse(0, 20.5, 2.4, 2.4, "J");
    if (k.st >= 3) { p.ring(-7.5, -10, 2.8, 1, "T"); p.ring(7.5, -10, 2.8, 1, "T"); }
    return { span: [-5, 17, 0.8], gem: [0, -10.5], tail, wing: [-4, 6] };
  },
  whaleblade(p, k) {
    p.lathe(-10, 26, t => [2.2 + 3.6 * sin(PI * t ** 0.8), 2 + 5.4 * sin(PI * t ** 1.05)], "B");
    p.lathe(-6, 23, t => [-2.4, 1.6 + 4.4 * sin(PI * t ** 1.05)], "T", 3);
    for (let i = 0; i < 4; i++) p.mark([[3 + i * 0.7, 2 + i], [2.6 + i * 0.8, 17 - i]], "T", 0);
    p.ellipse(-1.2, 17, 1.1, 1.1, "G", 0);
    p.poly([[2.5, 4], [9 + k.st, -1], [3.5, -2]], "B");
    p.lathe(-20, -9, 1.7, "B"); p.poly([[0, -19], [-7 - k.st, -26], [-5, -20.5], [0, -17], [5, -20.5], [7 + k.st, -26]], "B");
    if (k.st >= 2) { p.stroke([[-4, 20], [-7, 24], [-10, 22]], 0.9, "J"); p.stroke([[-3, 21], [-4, 26]], 0.9, "J"); }
    return { span: [-4, 13, 1.4], gem: [0, -9], tail: [0, -22], wing: [-7, 4], c: () => -1.6 };
  },
  // --- polearms ---------------------------------------------------------------------------------
  cornspear(p, k) {
    p.lathe(-27, 4, 1.2, "G");
    p.lathe(2, 26, t => 4.4 * min(1, (1 - t) / 0.45) ** 0.6 * min(1, t * 8 + 0.4), "B");
    for (let y = 3; y < 25; y += 2.2) for (let x = -4; x <= 4; x += 2.2) p.dot(x + (round2(y) % 2 ? 1.1 : 0), y, "B", (x + y) % 3 < 1 ? 0 : 1);
    const h = 9 + k.st * 1.6;
    p.poly([[0, -1], [-6.5 - k.st * 0.4, 4 + h], [-4.4, 5], [-1, 3]], "T"); p.poly([[0, -1], [6.5 + k.st * 0.4, 4 + h - 2], [4.4, 5], [1, 3]], "T");
    if (k.st >= 2) p.poly([[0, -3], [-7, -4], [-2, 2]], "T"), p.poly([[0, -3], [7, -5], [2, 2]], "T");
    return { span: [6, 21, 1.6], gem: [0, 0], tail: [0, -26], wing: [-4, 2] };
  },
  zigzag(p, k) {
    p.lathe(-27, -2, 1.2, "G");
    const a = 3.6 + k.st * 0.5;
    p.stroke([[0, -4], [a, 3], [-a, 8], [a, 14], [-a * 0.6, 18], [1, 27]], 2.3, "B", "round", 0.5);
    if (k.st >= 1) p.stroke([[a, 3], [a + 5, 7], [a + 3, 9], [a + 7, 13]], 1.2, "B", "round", 0.4);
    if (k.st >= 2) p.stroke([[-a, 8], [-a - 5, 11], [-a - 3, 14], [-a - 6, 18]], 1.2, "B", "round", 0.4);
    p.ellipse(0, -5, 2.8 + k.st * 0.4, 2.4, "T");
    return { span: [-1, 18, 0.5], gem: [0, -5], tail: [0, -26], wing: [-8, 2] };
  },
  trident(p, k) {
    p.lathe(-27, 8, 1.2, "G");
    const s = 5.4 + k.st * 0.7;
    p.stroke([[0, 6], [-s, 9], [-s, 15], [-s * 0.95, 22]], 1.5, "B", "round", 0.5); p.stroke([[0, 6], [s, 9], [s, 15], [s * 0.95, 22]], 1.5, "B", "round", 0.5);
    p.lathe(6, 28, t => 1.7 * (1 - t) + 0.4, "B");
    for (const [x, y, d] of [[-s, 18, -1], [s, 18, 1], [0, 22, 1], [0, 22, -1]].slice(0, k.st >= 1 ? 4 : 2)) p.poly([[x, y + 3], [x + d * 3, y - 2], [x, y - 0.5]], "B");
    p.ellipse(0, 6, 3 + k.st * 0.3, 2, "T");
    if (k.st >= 2) p.stroke([[0, -6], [3.4, -8], [0, -11], [-3.4, -13], [0, -16]], 0.8, "T");
    return { span: [-14, 3, 0.5], gem: [0, 6], tail: [0, -26], wing: [2, 2] };
  },
  flagspear(p, k) { // banner hung from a crossbar, long swallow tails
    p.lathe(-22, 17, 1.3, "G"); p.lathe(16, 22, t => 2.6 * (1 - t) + 0.2, "T");
    const w = 9 + k.st * 1.1, b = 1 - k.st * 1.3;
    p.rect(-w - 1.6, 13, w + 1.6, 15, "G"); for (const d of [-1, 1]) p.ellipse(d * (w + 2), 14, 1.7, 1.7, "T");
    p.fill((x, y) => { const q = sin(x * 0.55 + y * 0.12) * 1.1; if (abs(x) > w || y > 13) return false; return y > b - 6 * abs(x) / w + q ? sin(x * 0.55 + 0.8) * 0.9 : false; }, "B", "ridge");
    p.rect(-w, 10, w, 13, "T", 2); p.mark([[-w, b - 2.4], [0, b + 3.6], [w, b - 2.4]], "T", 1); p.mark([[-w, b - 1.4], [0, b + 4.6], [w, b - 1.4]], "T", 1);
    if (k.st >= 1) for (const d of [-1, 1]) p.ellipse(d * w, b - 6, 1.4, 1.8, "J");
    return { span: [b + 5, 9, 2], gem: [0, 6], tail: [0, -21], wing: [-11, 1.6], halo: 2 };
  },
  birdpole(p, k) { // carved bird in profile, wings spread wider at every redesign
    p.lathe(-22, 6, 1.5, "G"); p.rect(-4 - k.st * 0.4, 4, 4 + k.st * 0.4, 6.4, "T");
    const s = 6 + k.st * 2.4;
    const wing = d => { p.poly([[d * 1.6, 12.6], [d * (s * 0.6), 16 + k.st * 0.7], [d * (s + 2.6), 15 + k.st], [d * (s + 1), 11], [d * (s * 0.7), 11.6], [d * (s * 0.62), 8.4], [d * (s * 0.36), 9.4], [d * 1.6, 7]], "T"); p.mark([[d * 2, 11.6], [d * s, 13 + k.st * 0.8]], "T", 0); };
    if (k.st >= 1) { wing(-1); wing(1); }
    p.poly([[-2, 8], [-3.4, 1], [0, -1.6], [3.4, 1], [2, 8]], "B"); p.ellipse(0, 11, 3.4, 5, "B"); p.ellipse(1.2, 16.4, 3, 2.9, "B"); p.poly([[3.2, 18], [9, 16], [3.4, 14.8]], "J"); p.dot(2, 17, "G", 0);
    if (k.st >= 3) for (const x of [-1, 1, 3]) p.stroke([[1, 18.6], [x, 21.6]], 0.7, "J");
    return { span: [-19, -3, 0.6], gem: [0, -5], tail: [0, -21], wing: [-9, 1.6], halo: 5 };
  },
  // --- axes ------------------------------------------------------------------------------------------
  axe(p, k) {
    p.lathe(-26, 22, 1.5, "G");
    const s = 9 + k.st * 1.1;
    p.poly([[1, 9], [-3, 9.5], [-s, 3 - k.st * 0.8], [-s - 1.6, 11], [-s, 20 + k.st * 0.8], [-3, 17], [1, 18]], "B");
    p.stroke([[-s, 4 - k.st * 0.8], [-s - 1.2, 11], [-s, 19 + k.st * 0.8]], 0.7, "W", 2);
    p.rect(-2, 8, 2.6, 19, "T"); if (k.st >= 1) p.poly([[2, 16], [6 + k.st, 13.5], [2, 11]], "B");
    if (k.st >= 2) p.lathe(21, 27, t => 2 * (1 - t) + 0.3, "B");
    return { span: [-16, 4, 0.7], gem: [0, 13.5], tail: [0, -26], wing: [2, 2] };
  },
  doubleaxe(p, k) {
    p.lathe(-26, 23, 1.4, "G");
    const s = 8 + k.st * 1.2, e = k.st;
    for (const d of [-1, 1]) { p.poly([[0, 10], [d * 3, 10.5], [d * s, 4 - e], [d * (s + 2), 13], [d * s, 22 + e], [d * 3, 16], [0, 16.5]], "B"); p.stroke([[d * (s - 0.2), 5 - e], [d * (s + 1.4), 13], [d * (s - 0.2), 21 + e]], 0.7, "W", 2); }
    p.ellipse(0, 13, 3, 4, "T"); if (k.st >= 1) p.lathe(20, 27, t => 1.8 * (1 - t) + 0.3, "T");
    return { span: [-16, 5, 0.6], gem: [0, 13], tail: [0, -26], wing: [-1, 2] };
  },
  bardiche(p, k) {
    p.lathe(-26, 20, 1.5, "G");
    const s = 7 + k.st;
    p.poly([[-1, -4], [-4, -6], [-s, 2], [-s - 1.4, 12], [-s + 1, 22], [-1, 27], [1.5, 20], [-3, 14], [-3, 6]], "B");
    p.mark([[-s + 1, 3], [-s, 12], [-s + 2, 20]], "W", 1);
    for (let i = 0; i < 3; i++) p.poly([[1, 16 - i * 5], [5 + k.st * 0.8, 15 - i * 5], [1, 12.5 - i * 5]], k.st >= 1 ? "T" : "G");
    p.rect(-2.4, -5, 2.4, -2, "T"); p.rect(-2.4, 14.5, 2.4, 17, "T");
    return { span: [2, 18, 0.8], gem: [0, -3.5], tail: [0, -26], wing: [-9, 2], c: () => -s * 0.72 };
  },
  // --- hammers ------------------------------------------------------------------------------------------
  mallet(p, k) {
    p.lathe(-26, 20, 1.5, "G");
    const w = 9 + k.st, h = 5.4 + k.st * 0.3;
    p.rect(-w, 13 - h, w, 13 + h, "B"); p.ellipse(-w, 13, 2, h, "B", 3); p.ellipse(-w, 13, 1, h * 0.55, "B", 1);
    p.rect(-w * 0.55, 13 - h - 0.4, -w * 0.3, 13 + h + 0.4, "T"); p.rect(w * 0.4, 13 - h - 0.4, w * 0.65, 13 + h + 0.4, "T");
    if (k.st >= 1) p.ellipse(w * 0.05, 13 + h, 3.4, 1.8, "J", 3);
    return { span: [-17, 3, 0.7], gem: [0.6, 13], tail: [0, -26], wing: [0, 2] };
  },
  bellhammer(p, k) {
    p.lathe(-26, 8, 1.4, "G");
    const w = 7 + k.st * 0.8;
    p.lathe(2, 22, t => t < 0.14 ? w + 1 : 4 + (w - 4.6) * (1 - t) ** 1.4 * (t > 0.86 ? sin((1 - t) / 0.14 * PI / 2) : 1) - (t > 0.86 ? (t - 0.86) * 20 : 0), "B");
    p.mark([[-w, 6], [w, 6]], "B", 0); p.mark([[-6, 16], [6, 16]], "B", 0);
    p.ellipse(0, 1, 2.2, 2.4, "T"); p.ring(0, 24, 2.4, 1, "T");
    if (k.st >= 2) { p.stroke([[-w - 1, 4], [-w - 4, 9], [-w - 2, 14]], 1, "T"); p.stroke([[w + 1, 4], [w + 4, 9], [w + 2, 14]], 1, "T"); }
    return { span: [-18, -2, 0.6], gem: [0, 11], tail: [0, -26], wing: [-3, 2] };
  },
  sledge(p, k) {
    p.lathe(-26, 19, 1.7, "G"); p.rect(-2, -26, 2, -17, "J", 1);
    const w = 7 + k.st * 0.9;
    p.poly([[-w - 2, 7], [-w, 6], [w - 1, 8], [w + 5, 13], [w - 1, 17.5], [-w, 20], [-w - 2, 19]], "B");
    p.rect(-w - 3, 6, -w, 20, "T"); p.rect(-2.6, 6.4, 2.6, 19.4, "T"); p.mark([[-w + 1, 17.5], [w - 1, 16]], "B", 3);
    if (k.st >= 2) p.lathe(19, 25, t => 2.6 * (1 - t) + 0.4, "T");
    if (k.st >= 3) p.rect(w - 2, 7.6, w + 0.4, 18, "J", 2);
    return { span: [-15, 4, 0.8], gem: [0, 13], tail: [0, -26], wing: [0, 2] };
  },
  // --- clubs ----------------------------------------------------------------------------------------------
  bat(p, k) {
    p.lathe(-24, 26, t => 1.5 + 2.9 * min(1, max(0, t - 0.22) * 1.7) - (t > 0.95 ? (t - 0.95) * 40 : 0), "B");
    p.lathe(-24, -9, 1.8, "G"); for (let y = -22; y < -9; y += 2.6) p.mark([[-1.8, y], [1.8, y + 1.2]], "G", 0);
    p.ellipse(0, -25, 3, 1.6, "T");
    p.rect(-4.4, 5, 4.4, 7, "T"); if (k.st >= 1) p.rect(-4.8, 19, 4.8, 21, "T");
    if (k.st >= 2) p.poly([[-3.4, 25], [0, 28.4], [3.4, 25]], "T");
    if (k.st >= 3) for (const d of [-1, 1]) p.stroke([[d * 4, 6], [d * 7.4, 10], [d * 7.4, 17], [d * 4.6, 20]], 1, "T");
    return { span: [-4, 17, 1.4], gem: [0, 13], tail: [0, -26], wing: [-3, 3] };
  },
  spikeclub(p, k) {
    const s = 2.4 + k.st * 0.7;
    for (let i = 0; i < 4; i++) { const y = 1 + i * 6; p.poly([[-3, y + 2.4], [-5 - s - (i % 2), y + 1.4], [-3, y - 1.6]], "T"); p.poly([[3, y + 4.6], [5 + s + (i % 2), y + 3.8], [3, y + 0.8]], "T"); }
    p.lathe(-14, 26, t => 2 + 4 * min(1, t * 1.5) - (t > 0.86 ? (t - 0.86) * 18 : 0), "B");
    for (let i = 0; i < 4; i++) p.ellipse((i % 2 ? 1.6 : -1.8), 1 + i * 6, 1.3, 1.3, "T");
    p.poly([[-2, 25], [-4.4, 29], [0.4, 26]], "J");
    const tail = grip(p, k, -13, -23, 1.8); p.rect(-3.4, -15, 3.4, -12.6, "T");
    return { span: [-8, 20, 1.4], gem: [0, -12], tail, wing: [-8, 3] };
  },
  roller(p, k) {
    p.lathe(-26, 26, 1.6, "G"); p.ellipse(0, -25.5, 2.4, 2, "G"); p.ellipse(0, 25.5, 2.4, 2, "G");
    p.rect(-4.8, -15, 4.8, 15, "B"); p.mark([[-2.4, -14], [-2.4, 14]], "B", 3); p.mark([[1.4, -11], [1.4, 9]], "B", 0);
    p.rect(-5.4, -17, 5.4, -14, "T"); p.rect(-5.4, 14, 5.4, 17, "T");
    if (k.st >= 1) p.stroke([[-6, 10], [6, 4], [-6, -3], [6, -9]], 0.9, "W", 2);
    if (k.st >= 3) { p.rect(-6.4, -1.4, 6.4, 1.4, "T"); }
    return { span: [-10, 10, 1.8], gem: [0, 0], tail: [0, -26], wing: [17, 4] };
  },
  // --- scythes ----------------------------------------------------------------------------------------------
  scythe(p, k) {
    p.stroke([[-1, -27], [1.4, -12], [-1, 4], [0, 23]], 1.4, "G");
    const s = 12 + k.st * 1.2;
    p.poly([[1, 22], [-6, 23.5], [-s, 17], [-s - 3, 6], [-s + 1.5, 13], [-6, 17.5], [1, 17]], "B");
    p.mark([[-1, 18], [-6, 18.6], [-s + 1, 14]], "W", 1);
    p.stroke([[1, -8], [5, -7]], 1.2, "G"); p.rect(-2, 16, 2.4, 23.5, "T");
    if (k.st >= 2) p.poly([[2, 22], [8 + k.st, 24], [2, 18]], "B");
    return { span: [-16, 10, 0.5], gem: [0, 20], tail: [-1, -26], wing: [8, 2] };
  },
  reaper(p, k) {
    p.lathe(-27, 24, 1.3, "G"); for (let y = -20; y < 12; y += 8) p.ellipse(0, y, 2, 1.2, "G");
    const s = 13 + k.st;
    p.poly([[-1, 25], [7, 26], [s, 19], [s + 3, 5], [s - 1, 12], [s - 3, 10.5], [s - 4, 14.5], [s - 6.4, 12.5], [s - 7, 16.5], [4, 15], [3.4, 18], [-1, 17]], "B");
    if (k.st >= 1) p.poly([[-1, 24], [-7 - k.st, 21], [-4, 19.6], [-6 - k.st, 16], [-1, 17]], "B");
    p.ellipse(0, 20.5, 3.4, 3.4, "T"); p.dot(-0.8, 21, "J", 3);
    if (k.st >= 3) for (const y of [-12, -5]) p.poly([[-1, y + 3], [-7, y + 1], [-1, y - 2]], "B");
    return { span: [-15, 12, 0.5], gem: [0, 20.5], tail: [0, -26], wing: [8, 2] };
  },
  // --- fans -------------------------------------------------------------------------------------------------------
  roundfan(p, k) {
    p.lathe(-26, 2, t => 1.5 + (1 - t) * 0.6, "G");
    const r = 11 + k.st * 0.5;
    p.ellipse(0, 12, r, r, "B"); p.ring(0, 12, r - 0.4, 0.9, "T");
    for (let i = -3; i <= 3; i++) p.mark([[0, 0], [sin(i * 0.36) * (r - 2) * 1.05, 12 + cos(i * 0.36) * (r - 2) * 0.9 - abs(i) * 1.2]], "B", 0);
    p.poly([[-3, 0], [3, 0], [1.6, 5], [-1.6, 5]], "T");
    if (k.st >= 2) for (const d of [-1, 1]) p.poly([[d * 8, 4], [d * (13 + k.st), 0], [d * 10.5, 7]], "T");
    return { span: [-20, -4, 0.7], gem: [0, 14], tail: [0, -26], wing: [-3, 2] };
  },
  foldfan(p, k) {
    const r = 27 + k.st * 0.8, a = 0.72 + k.st * 0.09;
    p.fill((x, y) => { const d = Math.hypot(x, y + 17), q = Math.atan2(x, y + 17); const rr = r + (((q + 3) * 9) % 1 > 0.5 ? 0.9 : 0); return d < rr && d > 12 && abs(q) < a ? (((q + 3) * 9) % 1) * 2 - 1 : false; }, "B", "ridge");
    p.fill((x, y) => { const d = Math.hypot(x, y + 17), q = Math.atan2(x, y + 17); return d < r - 3 && d > r - 6 && abs(q) < a ? 0 : false; }, "T", 2);
    for (let i = -3; i <= 3; i++) { const q = i / 3 * a; p.stroke([[0, -17], [sin(q) * 14, -17 + cos(q) * 14]], 0.8, "G"); }
    for (const d of [-1, 1]) p.stroke([[0, -17], [sin(a) * r * d, -17 + cos(a) * r]], 1.1, "G");
    p.ellipse(0, -17, 2.6, 2.6, "T");
    return { span: [-2, 8, 1], gem: [0, 1], tail: [0, -19], wing: [-15, 1] };
  },
  // --- everyday things ----------------------------------------------------------------------------------------------
  umbrella(p, k) {
    p.lathe(-20, 14, 1.1, "G"); p.stroke([[0, -19], [0, -23], [-3, -26], [-6, -23], [-6, -21]], 1.4, "G");
    const r = 13 + k.st * 0.8;
    p.fill((x, y) => { if (y > 24) return false; const d = Math.hypot(x, (y - 6) * 0.82); const e = 6 + abs(sin((x + r) / (r * 2) * PI * 4)) * 3; return d < r && y > e ? x / r : false; }, "B", "ridge");
    for (const q of [-0.5, 0, 0.5]) p.mark([[0, 21], [q * r * 0.7, 16], [q * r, 9]], "B", 0);
    p.lathe(19, 27, t => 1.3 * (1 - t) + 0.4, "T");
    if (k.st >= 1) for (let i = 0; i < 5; i++) p.ellipse((i - 2) * r * 0.48, 7 + abs(i - 2) * 0.2, 1.3, 1.3, "J");
    if (k.st >= 2) for (const d of [-1, 1]) p.stroke([[0, -3], [d * 4, -1], [d * (7 + k.st), 3]], 0.9, "T");
    return { span: [-15, 4, 0.5], gem: [0, 13], tail: [0, -22], wing: [-3, 2] };
  },
  ladle(p, k) {
    p.lathe(-25, 8, 1.4, "B"); p.ring(0, -24, 2.4, 0.9, "B");
    const r = 7.4 + k.st * 0.6;
    p.ellipse(0, 14, r, r + 1.6, "B"); p.ellipse(0.6, 13.6, r - 2.2, r - 1, "B", 0); p.ellipse(1, 12.8, r - 3.2, r - 2.4, "J", "round");
    p.poly([[r - 1.6, 20], [r + 3, 18], [r - 0.4, 14]], "B");
    p.rect(-2.4, -18, 2.4, -9, "G"); p.rect(-2.8, -9, 2.8, -7, "T");
    if (k.st >= 2) { p.stroke([[-2, 24], [-3, 27]], 0.8, "W"); p.stroke([[3, 24], [2, 28]], 0.8, "W"); }
    return { span: [-5, 4, 0.6], gem: [0.6, 14], tail: [0, -25], wing: [-2, 2] };
  },
  rod(p, k) {
    const c = [[-2, -26], [-1, -8], [1, 8], [6, 20], [12, 25]];
    p.stroke(c, 1.7, "B", "round", 0.5);
    p.stroke([[-2, -26], [-1.4, -14]], 2.3, "G"); p.rect(-3.8, -13.6, 1.4, -11.6, "T");
    p.ellipse(3.4, -9.6, 3.2 + k.st * 0.3, 3.2 + k.st * 0.3, "T"); p.dot(3.4, -9.6, "G", 0);
    for (const [x, y] of [[-0.6, 0], [2, 10], [6.6, 20]]) p.ring(x + 2, y, 1.4, 0.7, "T");
    p.stroke([[12, 25], [15, 16], [14.4, 6]], 0.45, "W", 1);
    p.stroke([[14.4, 6], [14.4, 1], [11.4, 0], [11, 3]], 0.8, "B"); p.ellipse(14.4, 8, 2 + k.st * 0.3, 2.6 + k.st * 0.3, "J");
    if (k.st >= 2) p.poly([[13, 1], [8, -4], [7, 2], [12, 4]], "J");
    return { span: [-6, 10, 0.4], gem: [3.4, -9.6], tail: [-2, -26], wing: [-15, 3] };
  },
  keyblade(p, k) {
    p.lathe(-12, 24, 1.7, "B"); const r = 5.4 + k.st * 0.5;
    p.ring(0, -18, r, 1.8, "B"); if (k.st >= 1) { p.ring(-r, -13, 2.4, 1, "T"); p.ring(r, -13, 2.4, 1, "T"); }
    const e = 5 + k.st * 0.9;
    p.poly([[1, 24], [e + 2, 24], [e + 2, 20], [e - 1, 20], [e - 1, 17.5], [e + 1, 17.5], [e + 1, 13], [1, 13]], "B");
    if (k.st >= 2) p.poly([[-1, 23], [-e, 23], [-e, 19], [-1, 17]], "B");
    p.rect(-3, -11.6, 3, -9, "T"); p.rect(-2.6, 8, 2.6, 10, "T"); if (k.st >= 3) p.lathe(24, 28, t => 2 * (1 - t) + 0.3, "J");
    return { span: [-7, 7, 0.7], gem: [0, -18], tail: [0, -24], wing: [-6, 2] };
  },
  brush(p, k) {
    p.lathe(-26, 8, t => 1.5 + sin(t * PI) * 0.4, "G"); p.ring(0, -26, 1.6, 0.7, "T");
    p.lathe(5, 11, 2.6 + k.st * 0.2, "T");
    p.lathe(10, 28, t => (3 + k.st * 0.35 + 2 * sin(min(1, t * 1.6) * PI * 0.8)) * min(1, (1 - t) / 0.75) ** 0.8, "B", "ridge", t => t * t * 2.4);
    p.mark([[-1, 12], [0, 20]], "J", 2);
    if (k.st >= 1) p.stroke([[1.6, 27], [6, 25], [9 + k.st, 19], [7 + k.st, 14]], 1.1, "B", "round", 0.4);
    if (k.st >= 3) p.stroke([[1, 26], [-5, 25], [-9, 19]], 1, "B", "round", 0.4);
    return { span: [-20, 2, 0.6], gem: [0, 8], tail: [0, -26], wing: [2, 2] };
  },
  scissors(p, k) {
    const o = 7 + k.st * 0.7;
    for (const d of [-1, 1]) p.stroke([[d * -o * 0.5, -10], [0, -1], [d * o, 25]], 2.4, "B", "round", 0.7);
    for (const d of [-1, 1]) { p.ring(d * 6, -16, 4.4 + k.st * 0.35, 1.6, "G"); p.stroke([[d * 3.6, -11], [0, -1]], 1.6, "G"); }
    p.ellipse(0, -1, 2.2 + k.st * 0.2, 2.2 + k.st * 0.2, "T");
    if (k.st >= 2) for (const d of [-1, 1]) p.poly([[d * 3, 6], [d * 9, 7], [d * 5, 14]], "T");
    return { span: [2, 9, 0.6], gem: [0, -1], tail: [0, -21], wing: [-14, 10] };
  },
  sock(p, k) {
    p.poly([[-6, 24], [5, 24], [5, 0], [6, -4], [15, -9], [17, -14], [14, -19], [5, -19], [-3, -14], [-6, -7]], "B");
    p.rect(-7, 18.5, 6, 25, "T"); for (const x of [-4.6, -1.6, 1.4, 4.2]) p.mark([[x, 19], [x, 25]], "T", 0);
    p.poly([[10.4, -7], [15, -9], [17, -14], [14, -19], [10, -19]], "G"); p.poly([[-6.4, -4], [-1, -8], [-1.4, -15], [-3, -14.6], [-6, -8]], "G");
    p.rect(-6, 11, 5, 13.6, "J"); if (k.st >= 1) p.rect(-6, 5, 5, 7.6, "J");
    if (k.lv < 4) p.ellipse(13, -14, 1.6, 1.6, "W", 1);
    if (k.st >= 2) { p.poly([[-7, 24], [-13, 27], [-11, 20], [-7, 19]], "T"); p.poly([[6, 24], [12, 27], [10, 20], [6, 19]], "T"); }
    if (k.st >= 3) p.stroke([[1, -20], [6, -23], [13, -22]], 1.2, "J");
    return { span: [-6, 15, 2.6], gem: [-0.4, -0.5], tail: [-5, -9], wing: [8, 6] };
  },
  signpost(p, k) {
    p.lathe(-25, 22, 1.4, "G"); p.ellipse(0, -23.6, 5 + k.st * 0.6, 2.4, "G");
    const r = 8 + k.st * 0.4;
    p.ellipse(0, 15, r, r, "B"); p.ring(0, 15, r - 0.6, 1, "T"); p.rect(-4.6, 11.4, 4.6, 19, "T"); p.rect(-3.2, 15, 3.2, 17.6, "B", 0); p.dot(-3, 12.8, "J", 3); p.dot(3, 12.8, "J", 3);
    p.rect(-6.4 - k.st * 0.6, -3, 6.4 + k.st * 0.6, 4, "T"); for (const y of [1.8, -0.6]) p.mark([[-4.6, y], [4.6 - y, y]], "G", 1);
    if (k.st >= 1) p.poly([[6 + k.st * 0.6, 4.4], [10.4 + k.st, 0.5], [6 + k.st * 0.6, -3.4]], "J");
    if (k.st >= 3) p.rect(-5.4, -11, 5.4, -7, "B");
    return { span: [-19, -6, 0.6], gem: [0, 15], tail: [0, -12], wing: [-13, 2] };
  },
  antenna(p, k) { // a rake of crisp rungs with signal arcs over the top
    p.lathe(-22, 17, 1.4, "B"); p.lathe(-22, -11, 2.4, "G"); p.rect(-4, -12, 4, -7, "T"); p.dot(-2, -9.5, "J", 3); p.dot(1, -9.5, "J", 1);
    const n = 3 + (k.st >= 2 ? 1 : 0), gap = n === 4 ? 5 : 6;
    for (let i = 0; i < n; i++) { const w = (k.st ? 13 + k.st * 0.4 : 10 + k.lv * 0.6) - i * 3, y = -4 + i * gap; p.rect(-w, y - 0.6, w, y + 1, "B"); if (k.st >= 1) for (const d of [-1, 1]) p.rect(d * w - 1.1, y - 1.7, d * w + 1.1, y + 2, "T"); }
    p.ellipse(0, 17, 2.2, 2.2, "J");
    if (k.st >= 2) { p.ring(0, 13, 8.4, 0.8, "J", 2, 40, 140); }
    if (k.st >= 3) for (const d of [-1, 1]) p.stroke([[d * 14, -4], [d * 16, 2], [d * 14.6, 7]], 0.9, "T");
    return { span: [-5, 12, 0.5], gem: [0, -9.6], tail: [0, -21], wing: [-17, 2.6], halo: 2 };
  },
  clockstaff(p, k) {
    p.lathe(-26, 8, 1.4, "G");
    const r = 8.6 + k.st * 0.5;
    p.ellipse(-5.4, 22.4, 3.6, 3, "T"); p.ellipse(5.4, 22.4, 3.6, 3, "T"); p.stroke([[0, 22], [0, 25.6]], 1, "G");
    p.ellipse(0, 13, r + 1.4, r + 1.4, "T"); p.ellipse(0, 13, r - 0.6, r - 0.6, "B", 2);
    for (let i = 0; i < 12; i++) p.dot(sin(i * PI / 6) * (r - 2), 13 + cos(i * PI / 6) * (r - 2), "G", i % 3 ? 2 : 0);
    const a = k.lv * 0.52; p.mark([[0, 13], [sin(a) * (r - 3), 13 + cos(a) * (r - 3)]], "T", 0); p.mark([[0, 13], [sin(a / 12 + 2) * (r - 5), 13 + cos(a / 12 + 2) * (r - 5)]], "G", 0);
    for (const d of [-1, 1]) p.stroke([[d * 5, 4], [d * 7.4, 0.6]], 1.3, "T");
    if (k.st >= 2) for (const d of [-1, 1]) p.poly([[d * 9, 15], [d * (14 + k.st * 0.8), 18], [d * 9.6, 10]], "T");
    return { span: [-20, 0, 0.6], gem: [0, -3], tail: [0, -26], wing: [-8, 2], halo: 6 };
  },
  shadowblade(p, k) { // clean on the lit side, torn into smoke on the other
    p.lathe(-10, 27, t => [2.6 * min(1, (1 - t) / 0.2), 2.4 * min(1, (1 - t) / 0.35)], "B");
    const n = 3 + k.st;
    for (let i = 0; i < n; i++) { const y = -8 + i * 27 / n, l = (4 + k.st * 0.9) * (1 - i / n * 0.5); p.poly([[1.6, y], [2.4 + l * 0.6, y + 2.4], [2.4 + l * 1.5, y + 7.4], [2 + l * 0.4, y + 5.4], [1.6, y + 6]], "B"); }
    const g = 4.4 + k.st * 0.8;
    p.poly([[-g - 2, -6], [-2, -9.4], [2, -9.4], [g, -12], [g + 3, -17], [2, -13], [-2, -13], [-g, -11]], "T");
    const tail = grip(p, k, -13, -23, 1.5);
    p.ellipse(0, -11.2, 2, 1.5, "J", 3);
    return { span: [-5, 19, 0.7], gem: [0, -11.4], tail, wing: [-3, 3] };
  },
  pillow(p, k) {
    const w = 13 + k.st * 0.5, h = 12 + k.st * 0.5;
    p.fill((x, y) => { const X = abs(x) / w, Y = abs(y - 2) / h; const bx = 1 - 0.16 * (1 - Y * Y), by = 1 - 0.16 * (1 - X * X); return X < bx + 0.02 && Y < by + 0.02 ? 0 : false; }, "B", "round");
    for (const [a, b] of [[-1, -1], [1, -1], [-1, 1], [1, 1]]) p.poly([[a * (w - 3), 2 + b * (h - 2)], [a * (w + 2.4), 2 + b * (h + 2.4)], [a * (w - 2), 2 + b * (h - 4)]], "T");
    p.mark([[-w + 4, 2 + h - 4], [0, h - 1.4], [w - 4, 2 + h - 4]], "T", 1); p.mark([[-w + 4, 6 - h], [0, 4.6 - h], [w - 4, 6 - h]], "T", 0);
    for (const x of [-6, 0, 6]) for (const y of [-3, 7]) if (x || k.st >= 1) p.dot(x, y, "T", 1);
    p.stroke([[0, -h + 2], [0, -26]], 2, "G"); p.rect(-3, -h - 1.6, 3, -h + 1, "T");
    if (k.st >= 2) p.stroke([[-w - 1, 14], [-w - 3, 18]], 1.4, "W");
    return { span: [-6, 10, 3], gem: [0, 2], tail: [0, -26], wing: [2, w - 1] };
  },
  fishbread(p, k) {
    p.lathe(-14, 25, t => [2.6 + 4.6 * sin(PI * t ** 0.75), 2.6 + 6 * sin(PI * t ** 0.8)], "B");
    p.poly([[0, -12], [-8 - k.st * 0.6, -24], [-2.6, -20], [0, -23], [2.6, -20], [8 + k.st * 0.6, -24]], "B"); for (const x of [-4.6, 0, 4.6]) p.mark([[x * 0.4, -14], [x, -21]], "T", 0);
    for (let y = -7; y < 12; y += 3.6) for (let x = -5; x <= 6; x += 3.6) p.mark([[x, y], [x + 1.4, y + 1.3], [x + 2.8, y]], "T", 0, [3, 4]);
    p.mark([[-6, 13], [-1, 14.4], [6, 12]], "T", 0); p.ellipse(-1, 18, 1.5, 1.5, "W", 2); p.dot(-0.8, 18, "G", 0); p.mark([[3, 22], [0.8, 23]], "T", 0);
    p.poly([[5.6, 6], [11 + k.st, 3], [6, -2]], "T");
    if (k.st >= 1) p.poly([[-5, 8], [-9 - k.st, 3], [-5, 0]], "T");
    if (k.st >= 2) { p.stroke([[-3, 25], [-5, 28]], 0.9, "W"); }
    return { span: [-8, 11, 1.6], gem: [0.4, 4], tail: [0, -22], wing: [-9, 4] };
  },
  bottle(p, k) {
    p.lathe(-20, 26, t => t < 0.58 ? 7.4 * min(1, t * 9 + 0.6) : t < 0.74 ? 7.4 - (t - 0.58) / 0.16 * 4.8 : 2.6, "B");
    p.lathe(-14, 4, 4.4, "T", 3); for (let y = -11; y < 4; y += 3) p.mark([[-3, y], [2.6, y]], "G", 0);
    p.mark([[-5.6, -14], [-5.6, 4]], "W", 1); p.rect(-3.2, 20, 3.2, 22, "B", 3); p.rect(-2.2, 24, 2.2, 28, "G");
    if (k.st >= 1) p.rect(-7.8, -17.6, 7.8, -15.6, "T"); if (k.st >= 1) p.rect(-3.2, 9.6, 3.2, 12, "J");
    if (k.st >= 2) { p.stroke([[-8, -10], [-11, -4], [-8, 2]], 1.1, "T"); p.stroke([[8, -10], [11, -4], [8, 2]], 1.1, "T"); }
    return { span: [-10, 3, 1.6], gem: [0, -5], tail: [0, 10], wing: [-1, 7] };
  },
  hourglass(p, k) {
    p.lathe(-18, 18, t => 1 + 8.6 * abs(t * 2 - 1) ** 0.75, "B"); p.lathe(-17, -5, t => 6.6 - t * 4.8, "J", 2); p.lathe(3, 11, t => 1 + t * 4.4, "J", 1); p.mark([[0, 4], [0, -10]], "J", 3);
    p.mark([[-6.4, 15], [-2, 4]], "W", 1); p.mark([[-6.6, -15], [-3, -6]], "W", 1);
    const w = 10.6 + k.st * 0.5; p.rect(-w, 17, w, 20.6, "T"); p.rect(-w, -20.6, w, -17, "T");
    for (const d of [-1, 1]) p.lathe(-17, 17, 1.2, "G", "ridge", () => d * (w - 1.6));
    if (k.st >= 1) for (const d of [-1, 1]) for (const y of [21.6, -21.6]) p.ellipse(d * (w - 1.6), y, 1.8, 1.8, "T");
    if (k.st >= 2) p.poly([[-4, 20], [0, 25 + k.st * 0.4], [4, 20]], "J");
    if (k.st >= 3) p.poly([[-4, -20], [0, -25 - k.st * 0.4], [4, -20]], "J");
    return { span: [-14, 14, 0.8], gem: [0, 0], tail: [0, -22], wing: [0, w - 1] };
  },
  snowstaff(p, k) {
    p.lathe(-27, 6, 1.2, "G"); p.stroke([[-3.4, -9], [0, -12], [4, -10]], 1.6, "T"); p.stroke([[3, -11], [6, -17]], 1.4, "T");
    const r = 12 + k.st * 0.8;
    for (let i = 0; i < 6; i++) { const a = i * PI / 3, q = (d, o) => [sin(a) * d + cos(a) * o, 13 + cos(a) * d - sin(a) * o]; p.stroke([[0, 13], q(r, 0)], 1.5, "B"); p.stroke([q(r * 0.5, 0), q(r * 0.82, r * 0.34)], 1.1, "B"); p.stroke([q(r * 0.5, 0), q(r * 0.82, -r * 0.34)], 1.1, "B"); if (k.st >= 2) p.ellipse(...q(r, 0), 1.5, 1.5, "J"); }
    p.ellipse(0, 13, 2.8 + k.st * 0.4, 2.8 + k.st * 0.4, "J");
    return { span: [-23, -13, 0.5], gem: [0, 13], tail: [0, -26], wing: [-3, 2] };
  },
  guitar(p, k) {
    p.lathe(-2, 21, 1.6, "G"); p.poly([[-2.6, 20], [-3.6, 27], [3.6, 27], [2.6, 20]], "G"); for (const y of [22, 25]) { p.dot(-4, y, "T", 3); p.dot(4, y, "T", 3); p.ellipse(-4.6, y, 1.2, 1, "T"); p.ellipse(4.6, y, 1.2, 1, "T"); }
    p.ellipse(0, -15, 9 + k.st * 0.3, 7.6, "B"); p.ellipse(0, -5.6, 6.6 + k.st * 0.3, 5.6, "B");
    if (k.st >= 1) for (const d of [-1, 1]) p.poly([[d * 4, -3], [d * (9 + k.st * 0.8), 5 + k.st], [d * 7, -6]], "B");
    if (k.st >= 3) for (const d of [-1, 1]) p.poly([[d * 7, -13], [d * 14, -22], [d * 5, -21]], "B");
    p.ellipse(0, -8, 2.8, 2.8, "G", 0); p.rect(-3.4, -18, 3.4, -16, "T"); for (const x of [-0.7, 0.7]) p.mark([[x, -17], [x, 23]], "W", 1); for (let y = 0; y < 20; y += 4) p.mark([[-1.6, y], [1.6, y]], "T", 2);
    return { span: [-3, 18, 0.4], gem: [0, -8], tail: [0, -22], wing: [-12, 8] };
  },
  cactus(p, k) {
    p.rect(-3.6, -14, 3.6, 20, "B"); p.ellipse(0, 20, 3.6, 4, "B"); const h = 3 + k.st * 1.1;
    p.stroke([[-3, 1], [-9, 1], [-9.4, 6 + h]], 2.3, "B"); p.stroke([[3, 5], [9, 5], [9.4, 9 + h]], 2.3, "B");
    if (k.st >= 3) p.stroke([[-3, 12], [-7, 13], [-7, 19]], 1.7, "B");
    for (let y = -10; y < 21; y += 3.4) { p.dot(-1.6, y, "W", 2); p.dot(1.8, y + 1.7, "W", 2); }
    p.mark([[0, -12], [0, 20]], "B", 0);
    p.poly([[-8, -11], [8, -11], [6, -25], [-6, -25]], "G"); p.rect(-9, -13.4, 9, -9.6, "G"); p.mark([[-6.6, -18], [6.6, -18]], "T", 1);
    if (k.st >= 1) { p.ellipse(0, 24, 3 + k.st * 0.3, 2.2, "J"); p.dot(0, 24, "W", 2); } if (k.st >= 2) { p.ellipse(-9.4, 9 + h, 2.2, 2, "J"); p.ellipse(9.4, 12 + h, 2.2, 2, "J"); }
    return { span: [-6, 16, 1], gem: [0, -18], tail: [8, -13], wing: [-2, 4] };
  },
  satellite(p, k) {
    const w = 6 + k.st * 0.9;
    for (const d of [-1, 1]) { p.rect(min(d * 5, d * (5 + w * 1.7)), -5, max(d * 5, d * (5 + w * 1.7)), 6, "T"); for (let i = 1; i < 4; i++) p.mark([[d * (5 + i * w * 0.42), -5], [d * (5 + i * w * 0.42), 6]], "T", 0); p.mark([[d * 5, 0.5], [d * (5 + w * 1.7), 0.5]], "T", 0); p.mark([[d * 5, 5], [d * (5 + w * 1.6), 5]], "J", 2); }
    p.lathe(-26, -6, 1.3, "G"); p.rect(-4.4, -8, 4.4, 9, "B"); p.rect(-2.6, -4, 2.6, 0, "J");
    p.fill((x, y) => { const d = Math.hypot(x, y - 24); return d < 10.5 && y < 20 - 0 && y > 10 ? x / 9 : false; }, "B", "ridge"); p.lathe(17, 24, 0.8, "G"); p.ellipse(0, 24.4, 1.9, 1.9, "J");
    if (k.st >= 2) p.poly([[-4, -7], [-8, -13], [-2, -10]], "B"), p.poly([[4, -7], [8, -13], [2, -10]], "B");
    return { span: [-22, -10, 0.5], gem: [0, 3.4], tail: [0, -26], wing: [-12, 2] };
  },
  candle(p, k) {
    p.lathe(-14, 13, 3.6, "B"); for (let y = -13; y < 13; y += 5.4) p.fill((x, q) => abs(x) <= 3.6 && q > y + x * 0.7 && q < y + 2.4 + x * 0.7 && q < 13 && q > -14 ? 0 : false, "T", 2);
    p.lathe(13, 16, 0.6, "G"); const f = 1 + k.st * 0.13;
    p.fill((x, y) => { const Y = (y - 15) / (10.5 * f); if (Y < 0 || Y > 1) return false; const w = 4 * f * sin(PI * Y ** 0.6) * (1 - Y * 0.4); return abs(x) <= w ? x / w : false; }, "J", "round"); p.ellipse(0, 18, 1.4, 2.4, "W", 2);
    p.ellipse(-3, 12, 1.4, 2.6, "B"); p.rect(-9 - k.st * 0.6, -24, 9 + k.st * 0.6, -16, "G"); p.rect(-9 - k.st * 0.6, -18.4, 9 + k.st * 0.6, -15, "T"); for (let x = -7; x <= 7; x += 3.5) p.ellipse(x, -18.6, 1.4, 1.6, "T");
    if (k.st >= 1) for (const d of [-1, 1]) { p.lathe(-15, -5 + k.st, 1.5, "T", "ridge", () => d * 7); p.ellipse(d * 7, -3 + k.st, 1.5, 2.4, "J"); }
    return { span: [-11, 10, 1.4], gem: [0, -21], tail: [8, -20], wing: [-2, 4] };
  },
  mirror(p, k) {
    p.lathe(-26, 0, t => 1.6 + sin(t * PI * 2) ** 2 * 0.9, "G"); p.ellipse(0, -25.6, 2.6, 2.2, "T");
    const r = 9 + k.st * 0.6;
    p.ellipse(0, 12, r, r + 2.4, "T"); p.ellipse(0, 12, r - 2.4, r, "B", 1); p.stroke([[-4, 9], [2, 18]], 1.5, "W", 1); p.stroke([[-0.6, 7], [4, 13]], 0.7, "W", 1);
    for (let i = 0; i < 4 + k.st * 2; i++) { const a = i * 2 * PI / (4 + k.st * 2); p.ellipse(sin(a) * r, 12 + cos(a) * (r + 2.4), 1.5, 1.5, k.st >= 2 && i % 2 ? "J" : "T"); }
    if (k.st >= 3) for (const d of [-1, 1]) p.stroke([[d * 3, 1], [d * 9, -3], [d * 7, -8]], 1.1, "T");
    p.rect(-3, -1, 3, 1.4, "T");
    return { span: [-20, -4, 0.5], gem: [0, 24.6], tail: [0, -26], wing: [-3, 2.4] };
  },
};
function round2(v) { return Math.round(v / 2.2); }

// Shapes that look better standing up than lying on the diagonal.
export const ROT = { foldfan: 0, umbrella: 20, scissors: 25, sock: 15, signpost: 12, pillow: 20, hourglass: 14, cactus: 0, satellite: 35, candle: 0, snowstaff: 30, clockstaff: 25, bottle: 28, roundfan: 30, mirror: 30, antenna: 0, birdpole: 0, claw: 35, flagspear: 0 };
