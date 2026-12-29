// The twelve +21 weapons. Each one is a hand-built silhouette, one per month.
const { sin, cos, PI, abs, min } = Math;
const each2 = f => { f(-1); f(1); };
const petals = (p, cx, cy, r, mat = "B") => { for (let i = 0; i < 5; i++) { const a = i * 2 * PI / 5; p.ellipse(cx + sin(a) * r * 0.62, cy + cos(a) * r * 0.62, r * 0.46, r * 0.46, mat); } p.ellipse(cx, cy, r * 0.28, r * 0.28, "J", 3); };

export const MONTHS = {
  moonth01: { rot: 0, draw(p) { // sun climbing out of the sea, a blade rising from it
    for (let i = -4; i <= 4; i++) { const a = i * 0.36; p.stroke([[sin(a) * 11, -4 + cos(a) * 11], [sin(a) * (i % 2 ? 17 : 21), -4 + cos(a) * (i % 2 ? 17 : 21)]], 1.6, "T", "round", 0.5); }
    p.ellipse(0, -4, 10.5, 10.5, "B"); p.lathe(-4, 21, t => 3 * (1 - t) ** 0.6 + 0.3, "W", "ridge");
    p.poly([[-20, -5], [-14, -8.4], [-8, -5], [0, -8.4], [8, -5], [14, -8.4], [20, -5], [18, -12], [-18, -12]], "G"); p.mark([[-16, -10], [-8, -8], [0, -10.6], [8, -8], [16, -10]], "J", 2);
    p.lathe(-21, -11, 1.8, "T"); p.ellipse(0, -20, 2.6, 1.8, "J"); } },
  moonth02: { rot: 38, draw(p) { // crooked plum branch with one long shard of ice
    p.stroke([[-2, -27], [1.6, -16], [-2, -6], [2, 3], [-1, 12]], 2.1, "G", "round", 1.2); p.lathe(6, 28, t => 3 * (1 - t) ** 0.8 + 0.2, "W", "ridge", () => -1);
    p.stroke([[1, -14], [8, -9], [10, -2]], 1.3, "G", "round", 0.7); p.stroke([[-1, -4], [-8, 2], [-9, 9]], 1.3, "G", "round", 0.7); p.stroke([[2, 3], [8, 8], [8, 14]], 1.2, "G", "round", 0.7);
    petals(p, 10, 0, 5); petals(p, -9, 10, 5.4); petals(p, 8, 15, 4.4); petals(p, 0, 3, 5.6); p.ellipse(7, -10, 1.7, 1.7, "T"); p.ellipse(-6, 1, 1.6, 1.6, "T"); } },
  moonth03: { rot: 0, draw(p) { // giant sprout pushing up a clod of earth
    p.stroke([[0, -12], [-1.4, -2], [0.6, 6], [0, 12]], 1.9, "B"); p.poly([[0, 8], [-6, 16], [-15, 18], [-19, 12], [-12, 7.6], [-5, 6.6]], "B"); p.poly([[0, 10], [5, 19], [13, 21], [19, 16], [13, 10.4], [5, 8.4]], "B");
    p.mark([[0, 9], [-8, 12.4], [-17, 13]], "T", 0); p.mark([[1, 11], [8, 15], [17, 17]], "T", 0); p.lathe(11, 21, t => 1.8 * (1 - t) + 0.3, "J");
    p.poly([[-11, -10], [-7, -14], [0, -12.6], [8, -14.4], [12, -9.4], [6, -7], [-5, -6.6]], "G"); p.lathe(-21, -11, t => 1.4 + t * 1.6, "G"); each2(d => p.stroke([[d * 2, -13], [d * 6, -17], [d * 5, -21]], 0.8, "G")); p.dot(-5, -9, "T", 3); p.dot(5, -10, "T", 3); p.ellipse(9.6, 4, 1.7, 2.2, "W", 2); } },
  moonth04: { rot: 45, draw(p) { // crescent sword shedding a spiral of petals
    p.lathe(-8, 28, t => [2.2 * min(1, (1 - t) * 4), 3.4 * min(1, (1 - t) * 2.4)], "B", "ridge", t => 5 * sin(t * PI) - 2); p.lathe(-24, -9, 1.6, "G"); petals(p, 0, -9, 7.4, "T"); p.ellipse(0, -25, 2.2, 2.2, "T");
    [[11, -2, 3], [13, 6, 2.6], [12, 14, 2.2], [-8, 3, 2.8], [-9, 12, 2.4], [-7, 20, 2]].forEach(([x, y, r], i) => { p.ellipse(x, y, r, r * 0.62, i % 2 ? "W" : "B"); }); } },
  moonth05: { rot: 0, draw(p) { // festival pole with five lanterns
    p.lathe(-21, 20, 1.3, "G"); p.stroke([[-15, 11], [-8, 15.6], [0, 17], [8, 15.6], [15, 11]], 1.2, "G"); p.lathe(17, 21, t => 2.4 * (1 - t) + 0.3, "J");
    const lamp = (x, y, r, m) => { p.stroke([[x, y + r + 3], [x, y - r - 3.6]], 0.6, "J"); p.ellipse(x, y, r, r * 0.94, m); p.mark([[x - r, y], [x + r, y]], "J", 3); p.rect(x - r * 0.5, y + r * 0.8, x + r * 0.5, y + r * 1.06, "G"); p.rect(x - r * 0.5, y - r * 1.06, x + r * 0.5, y - r * 0.8, "G"); };
    lamp(-14.6, 4, 4.4, "B"); lamp(14.6, 4, 4.4, "B"); lamp(-7.4, -4, 4.2, "T"); lamp(7.4, -4, 4.2, "T"); lamp(0, 6, 5.2, "B"); p.rect(-4, -21, 4, -18.6, "G"); } },
  moonth06: { rot: 0, draw(p) { // the stopper of the well in the sky: one huge drop on a chain
    p.fill((x, y) => { const Y = (y + 13) / 27; if (Y < 0 || Y > 1) return false; const w = 13 * sin(PI * Y ** 0.62) * (1 - Y * 0.36); return abs(x) <= w ? x / w : false; }, "B", "round");
    p.ring(0, -2.6, 6.4, 1.1, "J", 3, 100, 330); p.ring(0.6, -2.2, 2.8, 1, "J", 3, 280, 170); p.ellipse(-6, 0, 1.4, 2.6, "W", 2); for (let i = 0; i < 3; i++) p.ring(0, 15 + i * 2.6, 1.7, 0.8, "G");
    each2(d => { p.stroke([[d * 11, 10], [d * 16, 13], [d * 18, 7], [d * 14, 5]], 1.5, "T", "round", 0.8); p.ellipse(d * 16, -5, 1.8, 2.8, "J"); p.ellipse(d * 13, -14, 1.5, 2.3, "J"); }); p.lathe(-21, -12, t => 0.5 + t * 2.4, "T"); } },
  moonth07: { rot: 0, draw(p) { // bridge of birds, a bow held between two stars
    p.ring(0, -13, 19.4, 2.2, "B", "round", 14, 166); for (let i = 0; i < 7; i++) { const a = (20 + i * 23.3) * PI / 180, x = cos(a) * 21.6, y = -13 + sin(a) * 21.6; p.poly([[x - 4.4, y + 3.4], [x, y], [x + 4.4, y + 3.4], [x, y - 2.4]], i % 2 ? "T" : "G"); }
    const star = (x, y, r) => { p.poly(Array.from({ length: 8 }, (_, i) => { const a = i * PI / 4, q = i % 2 ? r * 0.36 : r; return [x + sin(a) * q, y + cos(a) * q]; }), "J"); }; star(-15, -11, 6.6); star(15, -11, 6.6); p.stroke([[-11, -12], [0, -15.6], [11, -12]], 0.5, "W", 2); star(0, -4, 4.6); p.lathe(-20, -9, 1, "T"); p.ellipse(0, -19.6, 2, 1.6, "T"); } },
  moonth08: { rot: 45, draw(p) { // cicada: folded wings are the blade, the sun is its heart
    p.lathe(-3, 28, t => [6.4 * sin(PI * (0.16 + t * 0.84)) ** 0.8, 0], "J", "round", () => -0.6); p.lathe(-3, 28, t => [0, 6.4 * sin(PI * (0.16 + t * 0.84)) ** 0.8], "J", "round", () => 0.6);
    each2(d => { p.mark([[d, 0], [d * 5, 10], [d * 3, 20]], "T", 1); p.mark([[d, 4], [d * 2.4, 16], [d, 25]], "T", 1); }); for (let i = 0; i < 8; i++) { const a = i * PI / 4; p.stroke([[sin(a) * 6, -7 + cos(a) * 6], [sin(a) * 10.6, -7 + cos(a) * 10.6]], 1.3, "T", "round", 0.4); }
    p.ellipse(0, -7, 6.4, 6.4, "B"); p.lathe(-26, -12, t => 1.4 + t * 1.2, "G"); p.ellipse(-3.4, -9.6, 1.6, 1.6, "G", 0); p.ellipse(3.4, -9.6, 1.6, 1.6, "G", 0); } },
  moonth09: { rot: 45, draw(p) { // rabbit's pestle in front of the full moon
    p.ellipse(0, 3, 14.6, 14.6, "B"); p.ellipse(-6, 8, 2.4, 2.4, "B", 1); p.ellipse(6, -4, 1.8, 1.8, "B", 1); p.ellipse(7, 9, 1.4, 1.4, "B", 1);
    p.lathe(-28, 28, t => 1.6 + 3.2 * abs(t * 2 - 1) ** 1.2 - (t < 0.03 || t > 0.97 ? 1 : 0), "T"); p.lathe(-6, 6, 2, "G"); each2(d => { p.stroke([[d * 2, -14], [d * 5, -19], [d * 5.4, -26]], 1.8, "W", "round", 1.2); }); p.rect(-4, 14, 4, 16, "J"); p.rect(-4, 19, 4, 21, "J"); } },
  moonth10: { rot: 40, draw(p) { // a mountain-sized maple leaf worn as an axe
    p.poly([[0, 28], [-3, 20], [-8, 22], [-7, 16], [-16, 17], [-13, 11], [-17, 6], [-9, 5], [-8, -1], [0, 3], [8, -1], [9, 5], [17, 6], [13, 11], [16, 17], [7, 16], [8, 22], [3, 20]], "B");
    p.mark([[0, 1], [0, 25]], "T", 2); each2(d => { p.mark([[0, 5], [d * 13, 14]], "T", 2); p.mark([[0, 4], [d * 14, 7]], "T", 2); p.mark([[0, 12], [d * 6.4, 20]], "T", 2); }); p.lathe(-27, 3, t => 1.9 - t * 0.6, "G"); p.stroke([[1, -12], [6, -15], [8, -21], [5, -24]], 1, "T"); p.ellipse(0, -26, 2.4, 2, "T"); p.ellipse(0, 7, 2.2, 2.2, "J"); } },
  moonth11: { rot: 0, draw(p) { // wild geese in a V; the lead bird is the head of the staff
    const goose = (x, y, s, m) => { each2(d => p.poly([[x + d * s * 0.2, y + s * 0.5], [x + d * s * 1.1, y + s * 1.05], [x + d * s * 2.1, y + s * 0.5], [x + d * s * 1.2, y + s * 0.3], [x + d * s * 0.3, y - s * 0.5]], m)); p.ellipse(x, y, s * 0.42, s, "W", "round"); p.poly([[x - s * 0.3, y - s * 0.7], [x + s * 0.3, y - s * 0.7], [x, y - s * 1.6]], m); p.stroke([[x, y + s * 0.8], [x, y + s * 1.6]], s * 0.2, m); };
    p.lathe(-21, 8, 1.6, "G"); p.stroke([[-14, -9], [0, 6], [14, -9]], 1.2, "G"); goose(-14, -10, 3.4, "T"); goose(14, -10, 3.4, "T"); goose(-9.4, 1, 3.6, "B"); goose(9.4, 1, 3.6, "B"); goose(0, 10.4, 6.6, "B"); p.rect(-3, -15, 3, -12.6, "J"); p.ellipse(0, -20, 2.4, 1.8, "J"); } },
  moonth12: { rot: 45, draw(p) { // the longest night: a dark crescent with a lamp in its arms
    p.fill((x, y) => { const a = Math.hypot(x, y - 6), b = Math.hypot(x - 5, y - 10); return a <= 17 && b > 12.6 ? (x + 6) / 14 : false; }, "B", "round"); p.lathe(-27, -9, t => 1.5 + t * 0.5, "G"); p.rect(-4, -11.6, 4, -9, "T");
    p.stroke([[4, 21], [4, 17]], 0.7, "G"); p.rect(-1, 15, 9, 17, "T"); p.rect(0, 5, 8, 15, "J"); p.rect(-1, 3.4, 9, 5.4, "T"); p.ellipse(4, 9.6, 1.6, 3, "W", 2); p.mark([[-11, 0], [-8, -4]], "W", 2); p.dot(-12, 9, "W", 2); p.dot(-7, 15, "W", 2); p.dot(-5, -5, "W", 2); p.ellipse(0, -26, 2, 2, "T"); } },
};
