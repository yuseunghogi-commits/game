// The twelve +21 weapons. Each one is a hand-built picture, one per month.
import { smooth } from "./pen.js";
import { arc } from "./shapes.js";
const { sin, cos, PI } = Math;
const D = PI / 180, both = f => { f(-1); f(1); };
const bloom = (p, x, y, r, mat = "B", turn = 0) => {
  for (let i = 0; i < 5; i++) { const a = (i * 72 + turn) * D; p.leaf([x, y], [x + sin(a) * r, y + cos(a) * r], r * 0.4, mat, { rib: false, belly: 0.64 }); }
  for (let i = 0; i < 5; i++) { const a = (i * 72 + 36 + turn) * D; p.mark([[x, y], [x + sin(a) * r * 0.42, y + cos(a) * r * 0.42]], "J", 1, 0.3); p.dot(x + sin(a) * r * 0.46, y + cos(a) * r * 0.46, "J", 2, r * 0.07); }
  p.ellipse(x, y, r * 0.17, r * 0.17, "J");
};
const star = (p, x, y, r, mat = "J", n = 4, q = 0.3) => { p.poly(Array.from({ length: n * 2 }, (_, i) => { const a = i * PI / n, l = i % 2 ? r * q : r; return [x + sin(a) * l, y + cos(a) * l]; }), mat, "round", 0.15); p.shine(); };
const wave = (y, h, n, w) => smooth(Array.from({ length: n * 2 + 1 }, (_, i) => [-w + w * i / n, y + (i % 2 ? h : 0)]), false, 5);

export const MONTHS = {
  moonth01: { rot: 0, draw(p) { // sun climbing out of the sea, a blade rising from it
    for (let i = -6; i <= 6; i++) { const a = i * 15 * D, l = i % 2 ? 17.6 : 22; p.leaf([sin(a) * 10, -4 + cos(a) * 10], [sin(a) * l, -4 + cos(a) * l], 1.5, "T", { rib: false }); }
    p.ellipse(0, -4, 11, 11, "B"); p.shine(); p.ring(0, -4, 11, 0.6, "T");
    p.lathe(-6, 23, t => 3.4 * (1 - t) ** 0.62, "W", "ridge"); p.mark([[0, -4], [0, 14]], "J", 1, 0.7, 1); p.shine();
    for (const [y, m, w] of [[-7, "G", 21], [-10.6, "B", 18.6], [-14.2, "G", 15.6]]) { const top = wave(y, 2.6, 6, w); p.shape([...top, [w - 2, y - 5], ...smooth([[w * 0.5, y - 7], [0, y - 7.6], [-w * 0.5, y - 7]]), [-w + 2, y - 5]], m); p.mark(top.map(([a, b]) => [a, b - 0.7]), "W", 1, 0.6, 0.85); }
    p.curve([[-3, -20], [0, -18.6], [3, -20], [0, -25]], "T"); p.ellipse(0, -20.6, 1.3, 1.3, "J"); } },
  moonth02: { rot: 38, draw(p) { // crooked plum branch with one long shard of ice
    p.lathe(4, 28, t => 3.4 * (1 - t) ** 0.75, "W", "ridge", () => -1); p.mark([[-2.4, 8], [-1.2, 22]], "J", 0, 0.4);
    p.stroke([[1, -14], [6, -10], [10, -3], [9.4, 1]], 1.4, "G", "round", 0.4); p.stroke([[-1, -4], [-6, -1], [-9.4, 5], [-9, 11]], 1.4, "G", "round", 0.4); p.stroke([[1.6, 3], [6.4, 7], [8, 13], [6.6, 18]], 1.3, "G", "round", 0.3);
    p.stroke([[-2, -27], [1.6, -16], [-2, -6], [2, 3], [-1, 12]], 2.3, "G", "round", 1.2); for (const [x, y] of [[-0.4, -21], [0.6, -12], [-0.6, -1]]) p.mark([[x - 1.4, y], [x + 0.4, y + 0.7], [x + 1.2, y + 0.2]], "G", 0, 0.5);
    bloom(p, 10, -1, 5.4); bloom(p, -9.4, 9, 6, "B", 20); bloom(p, 8, 15, 4.6, "B", 40); bloom(p, 0.4, 2, 6.4, "B", 10);
    for (const [x, y, r] of [[6.4, -10, 1.6], [-5.4, -1.6, 1.4], [6.4, 19.4, 1.3], [-8.4, 14.6, 1.2]]) p.ellipse(x, y, r, r, "T"); } },
  moonth03: { rot: 0, draw(p) { // giant sprout pushing up a clod of earth
    const blade = (tip, w, bend, n) => { p.leaf([0, 8], tip, w, "B", { bend, rib: false }); const at = (t, o) => { const [x, y] = tip, l = Math.hypot(x, y - 8), nx = -(y - 8) / l, ny = x / l, q = bend * sin(PI * t) + o; return [x * t + nx * q, 8 + (y - 8) * t + ny * q]; }; p.mark(Array.from({ length: 9 }, (_, i) => at(0.1 + i * 0.1, 0)), "J", 2, 0.6, 1); p.shine(); for (let i = 0; i < n; i++) for (const d of [-1, 1]) { p.mark([at(0.2 + i * 0.16, 0), at(0.32 + i * 0.16, d * w * 0.72)], "J", 1, 0.35, 0.8); } };
    blade([-20.6, 17], 5.6, 4.4, 4); blade([20, 20], 5.6, -3, 4); p.leaf([0, 9], [1.6, 27], 2.8, "J", { bend: -0.6 }); p.shine();
    p.stroke([[0, -13], [-1.6, -3], [0.8, 4], [0, 11]], 2, "B", "round", 1.5);
    both(d => p.stroke([[d * 2, -13], [d * 6.6, -16.6], [d * 5.4, -20], [d * 7.4, -23]], 0.9, "G", "round", 0.2)); p.lathe(-25, -11, t => 0.4 + t * 2.2, "G");
    p.curve([[-13, -9.6], [-8, -14.6], [0, -13.2], [8, -15], [13.4, -9.6], [8, -5.8], [2, -6.4], [-5, -5.2]], "G"); for (const [x, y, r] of [[-6, -9, 1.3], [5, -10.6, 1.6], [9, -8.4, 0.9], [-2, -11.4, 0.9], [-10, -10, 0.8]]) { p.poly([[x, y + r * 1.5], [x + r, y], [x, y - r * 1.2], [x - r, y]], "J", "round", 0.15); p.shine(); }
    p.ring(0, -3, 2.6, 0.7, "T"); p.leaf([-6, -6.4], [-8.4, -1.6], 0.8, "B"); p.leaf([7, -6.6], [9.8, -2.4], 0.8, "B"); p.curve([[8.4, 6], [9.8, 3.4], [8.4, 1.8], [7, 3.4]], "W"); p.curve([[-12, 9], [-11, 7], [-12, 5.8], [-13, 7]], "W"); } },
  moonth04: { rot: 45, draw(p) { // crescent sword shedding a spiral of petals
    p.shape([...smooth([[-2, -8], [-6.4, 6], [-3, 20], [6, 29]]), ...smooth([[6, 29], [2.6, 19], [1.6, 6], [3, -8]])], "B"); p.shape([...smooth([[-2, -8], [-6.4, 6], [-3, 20], [6, 29]]), ...smooth([[4.8, 26.6], [-1.4, 18.6], [-4.4, 6], [-0.8, -7]])], "W"); p.mark(smooth([[1, -4], [-0.8, 6], [1, 18]]), "T", 1, 0.4);
    p.lathe(-24, -9, 1.7, "G"); for (let y = -23; y < -11; y += 2.2) p.mark([[-1.9, y], [1.9, y + 1.4]], "T", 2, 0.5); both(d => p.stroke([[0, -9], [d * 5, -8], [d * 8, -4]], 1.2, "T", "round", 0.4)); bloom(p, 0, -9, 6, "T"); p.ellipse(0, -25, 2.2, 2.2, "T");
    [[11, -3, 3.4, 0.6], [14, 5, 3, 2], [13, 14, 2.6, 3.6], [-10, 2, 3, 5], [-11.6, 12, 2.7, 4], [-8, 21, 2.3, 1], [4, 24, 2, 0]].forEach(([x, y, r, a], i) => { p.leaf([x, y], [x + sin(a) * r * 1.5, y + cos(a) * r * 1.5], r * 0.6, "T", { rib: false, belly: 0.6, bend: 0.4, shade: i % 3 ? 3 : 2 }); }); } },
  moonth05: { rot: 0, draw(p) { // festival pole with five lanterns
    p.lathe(-23, 20, 1.35, "G"); p.stroke([[-17, 9.6], [-14.6, 12.4], [-8, 15.6], [0, 17], [8, 15.6], [14.6, 12.4], [17, 9.6]], 1.15, "G", "round", 0.5); p.leaf([0, 17], [0, 24], 2.2, "J", { rib: false }); both(d => p.leaf([0, 18], [d * 5, 21], 1.2, "J", { rib: false }));
    const lamp = (x, y, r, m) => { p.stroke([[x, y + r + 4.4], [x, y + r]], 0.35, "G"); for (const q of [-0.5, 0, 0.5]) p.stroke([[x + q * r * 0.4, y - r], [x + q * r * 0.7, y - r - 3.6]], 0.3, "T"); p.ellipse(x, y, r * 1.06, r * 0.94, m); p.shine(); for (const q of [-0.62, 0, 0.62]) p.mark(arc(x, y, r * 1.06 * q, 0, 180, 16, r * 0.94), m, 0, 0.3, 0.5); p.ellipse(x, y, r * 0.42, r * 0.5, "J"); p.shine(); p.rect(x - r * 0.5, y + r * 0.76, x + r * 0.5, y + r * 1.08, "G"); p.rect(x - r * 0.5, y - r * 1.08, x + r * 0.5, y - r * 0.76, "G"); };
    lamp(-15, 3.4, 4.4, "B"); lamp(15, 3.4, 4.4, "B"); lamp(-8, -4.4, 4.4, "T"); lamp(8, -4.4, 4.4, "T"); lamp(0, 5.6, 5.6, "B");
    p.curve([[-5, -23], [0, -20.4], [5, -23], [0, -25]], "G"); } },
  moonth06: { rot: 0, draw(p) { // the stopper of the well in the sky: one huge drop on a chain
    both(d => { p.stroke([[d * 10, 6], [d * 14, 12], [d * 18, 10], [d * 18.4, 5], [d * 15, 4]], 1.4, "T", "round", 0.4); for (const [x, y, r] of [[17, -4, 1.6], [13.6, -13, 1.3], [19, -13, 0.9]]) p.curve([[d * x, y + r * 2.4], [d * x + r, y], [d * x, y - r], [d * x - r, y]], "J"); });
    p.curve([[0, 16], [3.6, 9], [9.6, 2], [12, -5], [8, -12.4], [0, -15.4], [-8, -12.4], [-12, -5], [-9.6, 2], [-3.6, 9]], "B");
    p.curve([[7, 0], [9.8, -5], [6.6, -10.8], [0, -13.2], [-5, -12], [2, -9.6], [6, -5]], "J", 1); p.curve([[-7.6, 0.4], [-4.4, 4.6], [-3.4, 3], [-6, -1], [-7.4, -4.6], [-8.8, -4]], "W", 1);
    p.ring(0, -4, 6.2, 0.55, "J", "round", 100, 330); p.shine(); p.ring(0.6, -4, 3, 0.5, "J", "round", 280, 170); p.shine();
    p.curve([[-4.4, 13.6], [0, 11.6], [4.4, 13.6], [3, 16.6], [-3, 16.6]], "T"); for (let i = 0; i < 3; i++) p.ring(0, 18.4 + i * 2.6, 1.6, 0.5, "G"); p.lathe(-24, -14, t => 0.2 + t * 2.4, "T", "ridge"); } },
  moonth07: { rot: 0, draw(p) { // bridge of birds, a bow held between two stars
    p.ring(0, -13, 19.4, 1.7, "B", "round", 12, 168); p.mark(arc(0, -13, 19.4, -74, 74, 40), "J", 1, 0.4);
    for (let i = 0; i < 7; i++) { const a = (-70 + i * 23.3) * D, x = sin(a) * 22.4, y = -13 + cos(a) * 22.4, m = i % 2 ? "T" : "G"; both(d => p.leaf([x, y], [x + d * 5.4, y + 3], 1.3, m, { bend: d * -1, rib: false })); p.leaf([x, y + 2.4], [x, y - 3.4], 1.2, m, { rib: false }); p.ellipse(x, y + 2.2, 1, 1, m); }
    p.stroke([[-15, -11.6], [0, -16.4], [15, -11.6]], 0.3, "W", 2); star(p, -15.4, -11, 7); star(p, 15.4, -11, 7); star(p, 0, -3.4, 5); p.lathe(-23, -10, 1.1, "T"); for (let y = -21; y < -11; y += 3) p.ellipse(0, y, 1.5, 0.7, "J"); p.curve([[-3, -22], [0, -20.4], [3, -22], [0, -26]], "T"); for (const [x, y] of [[-8, -2], [8, -2], [-5, 1.6], [5.6, 2]]) star(p, x, y, 1.6); } },
  moonth08: { rot: 45, draw(p) { // cicada: folded wings are the blade, the sun is its heart
    for (let i = 0; i < 12; i++) { const a = i * 30 * D; p.leaf([sin(a) * 5, -7 + cos(a) * 5], [sin(a) * (i % 2 ? 10.4 : 13), -7 + cos(a) * (i % 2 ? 10.4 : 13)], 1.3, "T", { rib: false }); }
    both(d => { p.shape(smooth([[d * 0.4, -3], [d * 6.6, 3], [d * 8, 12], [d * 4.6, 22], [d * 0.6, 29], [d * 0.2, 12]], true), "J"); for (const q of [[[0.8, 0], [4.6, 9], [3.6, 21]], [[0.8, 3], [2.4, 14], [1.4, 26]], [[1.6, 4], [6.4, 8]], [[3.4, 12], [6.6, 14]], [[2.6, 18], [5, 19]]]) p.mark(smooth(q.map(([x, y]) => [d * x, y])), "T", 1, 0.32, 0.9); });
    p.lathe(-27, -11, t => 1 + t * 2.4, "G"); for (let y = -24; y < -13; y += 2.4) p.mark([[-3, y], [0, y - 0.7], [3, y]], "J", 1, 0.5);
    p.ellipse(0, -7, 6.6, 6.6, "B"); p.shine(); p.ellipse(0, -7, 3, 3, "J"); p.shine(); both(d => { p.ellipse(d * 5, -2.2, 1.7, 1.7, "G"); p.stroke([[d * 2, -1], [d * 4, 2.6]], 0.35, "G"); }); } },
  moonth09: { rot: 45, draw(p) { // rabbit's pestle in front of the full moon
    p.ellipse(0, 3, 15, 15, "B"); p.shine(); for (const [x, y, r] of [[-6, 9, 2.8], [7, -4, 2.2], [8, 10, 1.7], [-8, -3, 1.6], [-2.6, 14, 1.1]]) { p.mark(Array.from({ length: 19 }, (_, i) => [x + sin(i * 20 * D) * r, y + cos(i * 20 * D) * r]), "T", 1, 0.5, 0.5); p.mark(Array.from({ length: 9 }, (_, i) => [x + sin((i * 20 + 200) * D) * r * 0.8, y + cos((i * 20 + 200) * D) * r * 0.8]), "T", 1, 0.9, 0.35); }
    both(d => { p.curve([[d * 1.6, -16], [d * 6, -19], [d * 8, -25], [d * 6.4, -29], [d * 3.6, -25], [d * 1, -20]], "W"); p.curve([[d * 3, -18.6], [d * 5.4, -21], [d * 6.4, -26], [d * 4, -23.6]], "G", 3); });
    p.lathe(-27, 29, t => (1.7 + 3.6 * Math.abs(t * 2 - 1) ** 1.3) * Math.min(1, t / 0.05 + 0.3, (1 - t) / 0.05 + 0.3), "T"); p.lathe(-6, 6, 2.1, "G"); for (let y = -5; y < 5.4; y += 2) p.mark([[-2.3, y], [2.3, y + 1.2]], "J", 1, 0.5); for (const y of [14.6, 20]) p.rect(-4.6, y, 4.6, y + 1.8, "J"); } },
  moonth10: { rot: 40, draw(p) { // a mountain-sized maple leaf worn as an axe
    p.lathe(-28, 3, t => 2.1 - t * 0.7, "G"); p.stroke([[1, -13], [5, -14], [8, -19], [5, -23], [7.6, -26]], 0.8, "T", "round", 0.3);
    p.poly([[0, 29], [-2.6, 20], [-7.6, 23], [-6.4, 15.6], [-12, 19], [-17, 18], [-14.4, 12.4], [-19, 6], [-10, 6.4], [-11, 0.4], [-5, 2.4], [0, 1], [5, 2.4], [11, 0.4], [10, 6.4], [19, 6], [14.4, 12.4], [17, 18], [12, 19], [6.4, 15.6], [7.6, 23], [2.6, 20]], "B", "round", 0.5);
    p.mark([[0, 2], [0, 26]], "T", 2, 0.9, 1); both(d => { for (const [a, b] of [[[0, 4], [d * 15, 16.4]], [[0, 3.4], [d * 17, 6.6]], [[0, 13], [d * 6.4, 21]], [[d * 7, 9.6], [d * 11.6, 17]], [[d * 8, 5.2], [d * 13, 10]]]) p.mark([a, b], "T", 2, 0.55, 0.9); });
    p.ellipse(0, 6, 3.4, 3.4, "T"); p.ellipse(0, 6, 2, 2, "J"); p.shine(); p.ellipse(0, -27, 2.4, 2, "T"); for (const [x, y, a] of [[-14, -6, 0.6], [13, -9, 3]]) p.leaf([x, y], [x + sin(a) * 4.6, y + cos(a) * 4.6], 1.5, "T"); } },
  moonth11: { rot: 0, draw(p) { // wild geese in a V; the lead bird is the head of the staff
    const goose = (x, y, s, m) => { const q = (d, l) => l.map(([u, v]) => [x + d * u * s, y + v * s]);
      p.poly(q(1, [[-0.3, -0.9], [-0.55, -1.7], [0, -1.45], [0.55, -1.7], [0.3, -0.9]]), m, "round", 0.3);
      both(d => { p.poly(q(d, [[0.15, 0.55], [0.9, 1], [1.7, 0.75], [2.7, -0.35], [2.15, -0.12], [2.1, -0.75], [1.65, -0.3], [1.5, -0.95], [1.12, -0.42], [0.85, -0.9], [0.62, -0.38], [0.2, -0.5]]), m, "round", s * 0.09); p.poly(q(d, [[0.2, 0.5], [0.9, 0.92], [1.65, 0.68], [2.35, -0.02], [1.5, 0.22], [0.9, 0.3], [0.25, 0.05]]), "T", "round", s * 0.08); });
      p.leaf([x, y - s * 1.2], [x, y + s * 1.1], s * 0.36, "W", { rib: false, belly: 0.55 }); p.stroke([[x, y + s * 0.7], [x + s * 0.1, y + s * 1.3], [x - s * 0.02, y + s * 1.8]], s * 0.15, "G", "round", s * 0.13); p.ellipse(x, y + s * 1.85, s * 0.2, s * 0.26, "G"); p.poly(q(1, [[-0.11, 2.02], [0.11, 2.02], [0, 2.5]]), "J", "round", 0.1); };
    p.lathe(-24, 8, 1.6, "G"); p.stroke([[-15, -11], [-7, -3], [0, 6]], 0.8, "G", "round", 1.2); p.stroke([[15, -11], [7, -3], [0, 6]], 0.8, "G", "round", 1.2);
    goose(-15, -12, 3, "B"); goose(15, -12, 3, "B"); goose(-9.8, -2, 3.3, "B"); goose(9.8, -2, 3.3, "B"); goose(0, 9, 6.4, "B"); p.rect(-3, -16, 3, -13.6, "J"); p.curve([[-3, -22], [0, -20], [3, -22], [0, -26]], "T"); for (const [x, y] of [[-17, 12], [17, 14], [-6, -17], [7, -19]]) star(p, x, y, 1.7, "J", 3, 0.35); } },
  moonth12: { rot: 45, draw(p) { // the longest night: a dark crescent with a lamp in its arms
    p.shape([...arc(0, 6, 18, 38, 300, 48), ...arc(5.4, 10.4, 13.4, 292, 46, 40)], "B"); p.mark(arc(0, 6, 17, 60, 286, 48), "J", 1, 0.4, 0.8);
    for (const [x, y, r] of [[-12.6, 4, 1.3], [-10, 14, 1], [-6, -6, 1.5], [3, -10.4, 1.1], [10, -7, 0.8], [-13.6, 10, 0.6]]) star(p, x, y, r, "W");
    p.lathe(-28, -10, t => 1.6 + t * 0.5, "G"); for (let y = -26; y < -13; y += 2.2) p.mark([[-2, y], [2, y + 1.3]], "T", 2, 0.5); p.curve([[-5, -12], [0, -9.4], [5, -12], [0, -13.6]], "T"); p.ellipse(0, -27.4, 2.2, 2.2, "T");
    p.ring(4.4, 20.4, 1.8, 0.45, "G"); p.poly([[-0.6, 6], [9.4, 6], [8.6, 16], [0.2, 16]], "J", "round", 0.6); p.shine(); p.curve([[4.4, 14.4], [6.4, 10.6], [4.4, 7.4], [2.4, 10.6]], "W"); p.shine(); for (const x of [0.6, 8.2]) p.stroke([[x, 6], [x, 16]], 0.45, "T"); p.curve([[-2, 15.6], [4.4, 19.4], [10.8, 15.6], [4.4, 16.4]], "T"); p.rect(-1.4, 4, 10.2, 6.2, "T"); } },
};
