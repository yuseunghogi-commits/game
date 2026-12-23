// Level 5, Tansy Cross. All of it original: the shops and their lettering, what stands in their windows, the posters, the
// plants, the four pictures in the floor and the tune over the loudspeakers.
#include "YRAssetGenParts.h"

namespace yrart {

using namespace parts;

namespace {

// ------------------------------------------------------------------ a sheet to paint on, one thing over the other
struct Sheet {
  int w, h;
  std::vector<float> px; // r, g, b, cover
  Sheet(int w_, int h_, Rgb ground, float cover = 1) : w(w_), h(h_), px(static_cast<size_t>(w_) * h_ * 4) { for (size_t k = 0; k < px.size(); k += 4) { px[k] = static_cast<float>(ground.r); px[k + 1] = static_cast<float>(ground.g); px[k + 2] = static_cast<float>(ground.b); px[k + 3] = cover; } }
  /** `fn(x, y, colour)` gives how much of the texel is covered; x0..y1 in texels. */
  void Paint(double x0, double y0, double x1, double y1, const std::function<double(double, double, Rgb&)>& fn) {
    for (int y = std::max(0, static_cast<int>(y0)); y < std::min<double>(h, y1 + 1); ++y) for (int x = std::max(0, static_cast<int>(x0)); x < std::min<double>(w, x1 + 1); ++x) {
      Rgb c{0, 0, 0};
      const double a = std::min(1.0, fn(x + .5, y + .5, c));
      if (a <= 0) continue;
      float* p = &px[(static_cast<size_t>(y) * w + x) * 4];
      p[0] += static_cast<float>((c.r - p[0]) * a); p[1] += static_cast<float>((c.g - p[1]) * a); p[2] += static_cast<float>((c.b - p[2]) * a); p[3] += static_cast<float>((1 - p[3]) * a);
    }
  }
  Image Done(int channels, bool linear = false) const {
    Image i;
    i.w = w; i.h = h; i.channels = channels; i.linear = linear;
    i.px.resize(static_cast<size_t>(w) * h * channels);
    for (size_t k = 0, n = static_cast<size_t>(w) * h; k < n; ++k) for (int c = 0; c < channels; ++c) i.px[k * channels + c] = To8(px[k * 4 + c] * (c == 3 ? 255 : 1));
    return i;
  }
};
/** One cell of a sheet, 0 to 1 across and `tall` down; nothing leaves it. */
struct Cell {
  Sheet& s;
  double x0, y0, k, tall; // texels; k texels for 1
  int xe, ye;
  Cell(Sheet& sheet, int col, int row, int cols, int rows) : s(sheet), x0(static_cast<double>(sheet.w) * col / cols), y0(static_cast<double>(sheet.h) * row / rows), k(static_cast<double>(sheet.w) / cols), tall(static_cast<double>(sheet.h) / rows / k), xe(sheet.w * (col + 1) / cols), ye(sheet.h * (row + 1) / rows) {}
  using Skin = std::function<Rgb(double, double, double)>; // colour at a place, and how deep inside
  /** Everything where `d` (a distance, in cells) is below 0. */
  void Fill(double ax, double ay, double bx, double by, const std::function<double(double, double)>& d, const Skin& c, double soft = 0, double strong = 1) {
    const double e = std::max(soft, .7 / k);
    s.Paint(std::max(x0, x0 + (ax - e) * k), std::max(y0, y0 + (ay - e) * k), std::min<double>(xe - 1, x0 + (bx + e) * k), std::min<double>(ye - 1, y0 + (by + e) * k), [&](double px, double py, Rgb& out) {
      const double x = (px - x0) / k, y = (py - y0) / k, q = d(x, y), a = strong * (1 - Smooth(-e, e, q));
      if (a > 0) out = c(x, y, -q);
      return a;
    });
  }
  static Skin Flat(Rgb c) { return [c](double, double, double) { return c; }; }
  void Box(double ax, double ay, double bx, double by, const Skin& c, double round = 0) { Fill(ax, ay, bx, by, [=](double x, double y) { const double u = std::abs(x - (ax + bx) / 2) - (bx - ax) / 2 + round, v = std::abs(y - (ay + by) / 2) - (by - ay) / 2 + round; return std::hypot(std::max(u, 0.0), std::max(v, 0.0)) + std::min(std::max(u, v), 0.0) - round; }, c); }
  void Oval(double cx, double cy, double rx, double ry, const Skin& c, double soft = 0, double strong = 1) { const double out = 1 + soft / std::min(rx, ry); Fill(cx - rx * out, cy - ry * out, cx + rx * out, cy + ry * out, [=](double x, double y) { return (std::hypot((x - cx) / rx, (y - cy) / ry) - 1) * std::min(rx, ry); }, c, soft, strong); }
  void Stroke(double ax, double ay, double bx, double by, double r, const Skin& c) { Fill(std::min(ax, bx) - r, std::min(ay, by) - r, std::max(ax, bx) + r, std::max(ay, by) + r, [=](double x, double y) { return Segment(x, y, ax, ay, bx, by) - r; }, c); }
  void BowStroke(Pt a, Pt b, Pt c, double r, const Skin& q) { Fill(std::min({a.x, b.x, c.x}) - r, std::min({a.y, b.y, c.y}) - r, std::max({a.x, b.x, c.x}) + r, std::max({a.y, b.y, c.y}) + r, [=](double x, double y) { return ToBow({x, y}, a, b, c) - r; }, q); }
  /** A body of revolution seen from the side: half widths at heights from top to foot, lit from the left. */
  void Body(double cx, double top, double foot, std::vector<double> half, Rgb c, double gloss = 0) {
    const double most = *std::max_element(half.begin(), half.end());
    const auto At = [half](double t) { const double q = std::min(std::max(t, 0.0), 1.0) * (half.size() - 1); const size_t i = std::min(half.size() - 2, static_cast<size_t>(q)); const double f = q - i, e = f * f * (3 - 2 * f); return half[i] + (half[i + 1] - half[i]) * e; };
    Fill(cx - most, top, cx + most, foot, [=](double x, double y) { return std::max(std::abs(x - cx) - At((y - top) / (foot - top)), std::max(top - y, y - foot)); }, [=](double x, double y, double) {
      const double r = std::max(1e-4, At((y - top) / (foot - top))), t = std::min(1.0, std::max(-1.0, (x - cx) / r));
      const double l = .50 + .58 * std::max(0.0, std::sqrt(std::max(0.0, 1 - t * t)) * .72 - t * .52), g = gloss * std::exp(-std::pow((t + .45) / .13, 2));
      return Rgb{c.r * l + 200 * g, c.g * l + 200 * g, c.b * l + 195 * g};
    });
  }
};

// ------------------------------------------------------------------ leaves
struct Plant {
  Cell& c;
  /** A leaf from its foot, `a` its way (0 up, clockwise), `l` long and `w` wide; `droop` bends it over. */
  void Leaf(double x, double y, double a, double l, double w, Rgb t, double droop = 0, int veins = 6) {
    const double dx = std::sin(a), dy = -std::cos(a), reach = l + w + std::abs(droop) * l;
    c.Fill(x - reach, y - reach, x + reach, y + reach, [=](double px, double py) {
      const double u = ((px - x) * dx + (py - y) * dy) / l, v = (-(px - x) * dy + (py - y) * dx) / l - droop * u * u;
      if (u < 0 || u > 1) return .01 + std::abs(u - (u > 1)) * l;
      return (std::abs(v) - w / l * .5 * std::pow(std::sin(kPi * std::pow(u, .72)), .9)) * l;
    }, [=](double px, double py, double in) {
      const double u = ((px - x) * dx + (py - y) * dy) / l, v = (-(px - x) * dy + (py - y) * dx) / l - droop * u * u;
      double k = v < 0 ? .84 : 1.06;
      k *= .80 + .30 * u;
      k += .30 * (1 - Smooth(.004, .012, std::abs(v)));
      const double q = (u - std::abs(v) * 1.1) * veins;
      k += .10 * (1 - Smooth(.04, .16, std::abs(q - std::floor(q) - .5)));
      k *= 1 - .25 * (1 - Smooth(0, .004, in));
      return Rgb{t.r * k, t.g * k, t.b * k};
    });
  }
  void Stem(Pt a, Pt b, Pt e, double r, Rgb t) { c.BowStroke(a, b, e, r, Cell::Flat(t)); }
};

} // namespace

Image Foliage() {
  // 4 x 2 cut-outs; what stands grows from the middle of its cell's lower edge, what hangs starts at the upper one
  Sheet s(2048, 1024, {104, 120, 66}, 0);
  const auto H = [](int a, int b, uint32_t q) { return Hash2(a, b, 700 + q); };
  const auto Green = [&](int k, uint32_t q) { const double t = H(k, 3, q), l = .72 + .5 * H(k, 4, q); return Rgb{(96 + 52 * t) * l, (128 + 24 * t) * l, (62 - 8 * t) * l}; };
  { // broad leaves on arching stems
    Cell c(s, 0, 0, 4, 2);
    Plant p{c};
    for (int k = 0; k < 15; ++k) {
      const double side = (k * .618 - std::floor(k * .618)) * 2 - 1, high = .26 + .58 * (k / 14.0) + .05 * H(k, 1, 1);
      const Pt foot{.5 + .02 * side, 1}, tip{.5 + side * (.30 - .12 * high), 1 - high};
      p.Stem(foot, {.5 + side * .08, 1 - high * .8}, tip, .006, {98, 104, 54});
      p.Leaf(tip.x, tip.y, side * 1.15 + .2 * (H(k, 2, 1) - .5), .18 + .04 * H(k, 5, 1), .105, Green(k, 1), side * .28, 7);
    }
  }
  { // a fan palm
    Cell c(s, 1, 0, 4, 2);
    Plant p{c};
    for (int k = 0; k < 9; ++k) {
      const double side = (k * .618 - std::floor(k * .618)) * 2 - 1, high = .34 + .44 * H(k, 1, 2);
      const Pt foot{.5, 1}, tip{.5 + side * .27, 1 - high};
      p.Stem(foot, {.5 + side * .06, 1 - high * .8}, tip, .006, {110, 112, 60});
      const Rgb g = Green(k, 2);
      for (int f = 0; f < 11; ++f) { const double a = side * .5 + (f / 10.0 - .5) * 3.4; p.Leaf(tip.x, tip.y, a, .21 * (1 - .35 * std::abs(f / 10.0 - .5)), .026, {g.r * (.8 + .04 * f), g.g * (.8 + .04 * f), g.b}, .12 * (f / 10.0 - .5), 1); }
    }
  }
  { // ivy, hanging
    Cell c(s, 2, 0, 4, 2);
    Plant p{c};
    for (int v = 0; v < 11; ++v) {
      const double x = .06 + .088 * v + .03 * (H(v, 1, 3) - .5), l = .42 + .56 * H(v, 2, 3), sway = .10 * (H(v, 3, 3) - .5);
      const Pt a{x, 0}, b{x + sway, l * .5}, e{x + sway * .4, l};
      p.Stem(a, b, e, .0032, {92, 78, 48});
      const int n = static_cast<int>(l * 17);
      for (int k = 0; k < n; ++k) {
        const Pt q = Bow(a, b, e, (k + .6) / n);
        const double side = k & 1 ? 1 : -1, size = (.052 + .030 * H(k, v, 4)) * (1 - .45 * k / n), at = kPi - side * (.75 + .5 * H(k, v, 5));
        const Rgb g = Green(k + v * 40, 3);
        // three lobes
        p.Leaf(q.x, q.y, at + .55, size * .8, size * .5, g, 0, 3); p.Leaf(q.x, q.y, at - .55, size * .8, size * .5, g, 0, 3); p.Leaf(q.x, q.y, at, size * 1.15, size * .62, g, 0, 3);
      }
    }
  }
  { // grass
    Cell c(s, 3, 0, 4, 2);
    Plant p{c};
    for (int k = 0; k < 46; ++k) {
      const double x = .5 + .50 * (H(k, 1, 6) - .5), lean = (x - .5) * 1.2 + .4 * (H(k, 2, 6) - .5), l = (.34 + .60 * H(k, 3, 6)) * (1 - .5 * std::abs(lean));
      Rgb g = Green(k, 6);
      if (H(k, 4, 6) < .25) g = {168, 148, 88};
      p.Leaf(x, 1.0, lean * .55, l, .024, g, lean * .38, 1);
      if (H(k, 5, 6) < .22) for (int e = 0; e < 7; ++e) { const double t = .82 + .025 * e; p.Leaf(x + std::sin(lean * .55) * l * t + lean * .38 * l * t * t * std::cos(lean * .55), 1 - std::cos(lean * .55) * l * t, lean + (e & 1 ? .5 : -.5), .035, .012, {176, 154, 98}, 0, 1); }
    }
  }
  { // a young tree
    Cell c(s, 0, 1, 4, 2);
    Plant p{c};
    const Rgb bark{98, 80, 58};
    c.BowStroke({.5, 1}, {.47, .70}, {.52, .30}, .011, Cell::Flat(bark));
    for (int k = 0; k < 12; ++k) {
      const double t = .22 + .75 * k / 11.0, side = k & 1 ? 1 : -1, l = .36 * (1 - .55 * t);
      const Pt a = Bow({.5, 1}, {.47, .70}, {.52, .30}, t), b{a.x + side * l * .6, a.y - l * .28}, e{a.x + side * l, a.y - l * .72};
      p.Stem(a, b, e, .0045, bark);
      for (int f = 0; f < 9; ++f) { const Pt q = Bow(a, b, e, (f + 1) / 9.0); p.Leaf(q.x, q.y, side * .9 + (f & 1 ? .8 : -.8), .066 + .02 * H(f, k, 7), .034, Green(f + k * 12, 7), 0, 4); }
    }
    for (int f = 0; f < 5; ++f) p.Leaf(.52, .31, (f - 2) * .5, .085, .038, Green(f, 8), 0, 4);
  }
  { // what is left of a plant nobody watered
    Cell c(s, 1, 1, 4, 2);
    Plant p{c};
    static const Rgb dry[] = {{134, 98, 56}, {112, 78, 46}, {150, 118, 70}, {92, 66, 44}};
    for (int k = 0; k < 12; ++k) {
      const double side = (k * .618 - std::floor(k * .618)) * 2 - 1, high = .30 + .46 * H(k, 1, 9);
      const Pt foot{.5, 1}, top{.5 + side * .10, 1 - high * 1.35}, tip{.5 + side * .33, 1 - high * .55};
      p.Stem(foot, top, tip, .0045, {120, 94, 58});
      if (H(k, 2, 9) < .8) p.Leaf(tip.x, tip.y, kPi - side * .4, .17 + .06 * H(k, 3, 9), .045, dry[k % 4], side * .5, 4);
      if (H(k, 4, 9) < .5) { const Pt q = Bow(foot, top, tip, .72); p.Leaf(q.x, q.y, kPi - side * .8, .11, .030, dry[(k + 1) % 4], side * .6, 3); }
    }
  }
  { // fern
    Cell c(s, 2, 1, 4, 2);
    Plant p{c};
    for (int k = 0; k < 11; ++k) {
      const double side = (k - 5) / 5.0, l = .92 - .26 * std::abs(side);
      const Pt a{.5, 1}, b{.5 + side * .16, 1 - l}, e{.5 + side * .47, 1 - l * (.92 - .55 * std::abs(side))};
      const Rgb g = Green(k, 10);
      p.Stem(a, b, e, .0032, {96, 92, 50});
      for (int f = 2; f < 25; ++f) {
        const double t = f / 25.0;
        const Pt q = Bow(a, b, e, t), n = Bow(a, b, e, std::min(1.0, t + .02));
        const double way = std::atan2(n.x - q.x, -(n.y - q.y)), size = .10 * std::sin(kPi * std::pow(t, .7)) + .012;
        for (double m : {-1.0, 1.0}) p.Leaf(q.x, q.y, way + m * 1.15, size, .019, {g.r * (m > 0 ? 1.08 : .9), g.g * (m > 0 ? 1.08 : .9), g.b * .95}, 0, 1);
      }
    }
  }
  { // fallen leaves, seen from above
    Cell c(s, 3, 1, 4, 2);
    Plant p{c};
    for (int k = 0; k < 9; ++k) { const double x = .20 + .6 * H(k, 1, 11), y = .20 + .6 * H(k, 2, 11), a = 6.28 * H(k, 3, 11), l = .15 + .07 * H(k, 4, 11), g = .75 + .4 * H(k, 5, 11); p.Leaf(x - std::sin(a) * l / 2, y + std::cos(a) * l / 2, a, l, .075, {188 * g, 150 * g, 92 * g}, .2 * (H(k, 6, 11) - .5), 6); }
  }
  return s.Done(4);
}

Image Moss() {
  // cushions; the fourth channel says where it grows first
  const int S = 1024;
  Sheet s(S, S, {0, 0, 0}, 1);
  for (int py = 0; py < S; ++py) for (int px = 0; px < S; ++px) {
    const double u = static_cast<double>(px) / S, v = static_cast<double>(py) / S;
    double dome = 0;
    for (int l = 0; l < 2; ++l) {
      const int n = l ? 31 : 17;
      for (int dj = -1; dj <= 1; ++dj) for (int di = -1; di <= 1; ++di) {
        const int i = static_cast<int>(std::floor(u * n)) + di, j = static_cast<int>(std::floor(v * n)) + dj, a = (i + n) % n, b = (j + n) % n;
        const double r = .30 + .62 * Hash2(a, b, 731 + static_cast<uint32_t>(l) * 7), d = std::hypot(u * n - i - .2 - .6 * Hash2(a, b, 732), v * n - j - .2 - .6 * Hash2(a, b, 733)) / r;
        if (d < 1) dome = std::max(dome, std::sqrt(1 - d * d) * (l ? .72 : 1));
      }
    }
    const double tuft = Fbm(u, v, 90, 3, 734), grain = Grain(u, v, S, 735), field = Fbm(u, v, 5, 5, 736);
    const double k = .54 + .26 * dome + .62 * (tuft - .5) + .7 * grain;
    const Rgb c = Mix({140, 146, 98}, {186, 176, 122}, Smooth(.35, .7, Fbm(u, v, 7, 4, 737)));
    float* p = &s.px[(static_cast<size_t>(py) * S + px) * 4];
    p[0] = static_cast<float>(c.r * k * 1.25); p[1] = static_cast<float>(c.g * k * 1.25); p[2] = static_cast<float>(c.b * k * 1.2);
    p[3] = static_cast<float>(std::min(1.0, std::max(0.0, .16 + .42 * dome + 1.1 * (field - .5) + .5 * (tuft - .5) + .22)));
  }
  return s.Done(4);
}

Image Terrazzo() {
  // chips in pale cement, cast in squares of 60 cm between thin strips of brass
  const int S = 1024;
  return Make(S, S, false, [&](int px, int py, double& r, double& g, double& b) {
    const double u = static_cast<double>(px) / S, v = static_cast<double>(py) / S;
    double k = .90 * (1 + .10 * (Fbm(u, v, 4, 5, 741) - .5) + .10 * Grain(u, v, S, 742));
    Rgb c{222, 217, 207};
    static const Rgb chip[] = {{246, 242, 232}, {166, 158, 148}, {204, 178, 152}, {136, 131, 126}, {236, 218, 196}, {184, 187, 181}};
    for (int l = 0; l < 3; ++l) { // the nearest of the scattered points: an angular chip about each
      const int n = l == 0 ? 44 : l == 1 ? 78 : 140;
      const int ci = static_cast<int>(u * n), cj = static_cast<int>(v * n);
      double best = 9, next = 9;
      int bi = 0, bj = 0;
      for (int dj = -1; dj <= 1; ++dj) for (int di = -1; di <= 1; ++di) {
        const int i = ci + di, j = cj + dj, a = (i + n) % n, d = (j + n) % n;
        const double q = std::hypot(u * n - i - .15 - .7 * Hash2(a, d, 743 + static_cast<uint32_t>(l) * 9), v * n - j - .15 - .7 * Hash2(a, d, 744 + static_cast<uint32_t>(l) * 9));
        if (q < best) { next = best; best = q; bi = a; bj = d; } else next = std::min(next, q);
      }
      if (Hash2(bi, bj, 745 + static_cast<uint32_t>(l)) > (l == 0 ? .26 : l == 1 ? .42 : .5)) continue;
      const double in = Smooth(.10, .16, next - best) * Smooth(.52, .46, best);
      const Rgb t = chip[static_cast<int>(Hash2(bi, bj, 746 + static_cast<uint32_t>(l)) * 6) % 6];
      c = Mix(c, {t.r, t.g, t.b}, in * .92);
    }
    const double fu = std::abs(u * 2 - std::round(u * 2)) * .6, fv = std::abs(v * 2 - std::round(v * 2)) * .6, strip = 1 - Smooth(.0012, .0022, std::min(fu, fv)); // m to the nearest strip
    c = Mix(c, {150, 128, 88}, strip);
    k *= 1 - .10 * Smooth(.50, .72, Fbm(u, v, 3, 5, 747)); // feet
    r = c.r * k; g = c.g * k; b = c.b * k;
  });
}

Image Panels() {
  // 2 x 2 panels of the ceiling in their white grid
  const int S = 1024;
  return Make(S, S, false, [&](int px, int py, double& r, double& g, double& b) {
    const double u = static_cast<double>(px) / S, v = static_cast<double>(py) / S;
    const int i = static_cast<int>(u * 2), j = static_cast<int>(v * 2);
    const double x = std::min(u * 2 - i, 1 - u * 2 + i) * .6, y = std::min(v * 2 - j, 1 - v * 2 + j) * .6, d = std::min(x, y); // m from the middle of a rail
    double k = .93 * (.97 + .06 * Hash2(i, j, 751));
    k *= 1 + .06 * (Fbm(u, v, 6, 5, 752) - .5) + .10 * Grain(u, v, S, 753);
    // pin holes and short fissures
    k *= 1 - .50 * Specks(u, v, 128, .42, .30, 754);
    k *= 1 - .42 * Smooth(.735, .80, Fbm(u + .013 * Fbm(u, v, 40, 2, 755), v, 44, 3, 756));
    k *= 1 - .22 * (1 - Smooth(.012, .022, d)); // the shade beside the rail
    if (d < .012) k = .95 - .22 * Smooth(.0095, .012, d);
    r = 236 * k; g = 233 * k; b = 224 * k;
  });
}

Image Goods() {
  // what stood on the shelves: four rows of 30 cm - packets, jars and bottles, boxes, pots and toys - each on the lower edge of its row
  const int S = 1024;
  Sheet s(S, S, {22, 19, 17});
  static const Rgb pack[] = {{176, 58, 42}, {54, 92, 112}, {206, 164, 74}, {88, 118, 78}, {212, 196, 164}, {128, 66, 88}, {216, 122, 62}, {66, 70, 96}, {152, 172, 158}};
  const auto Row = [&](int row, double least, double most, const std::function<void(Cell&, double, double, int)>& put) {
    Cell c(s, 0, row, 1, 4); // 1 = 1.2 m, a row is .25 high
    std::vector<double> w;
    double sum = 0;
    for (int k = 0; sum < 1; ++k) { w.push_back(least + (most - least) * Hash2(k, row, 761)); sum += w.back(); }
    double x = 0;
    for (size_t k = 0; k < w.size(); ++k) { const double l = w[k] / sum; put(c, x, x + l, static_cast<int>(k)); x += l; }
  };
  const auto H = [](int k, uint32_t q) { return Hash2(k, 17, 770 + q); };
  constexpr double foot = .2495;
  Row(0, .055, .10, [&](Cell& c, double a, double b, int k) { // packets: the same twice or three times
    const Rgb t = pack[static_cast<int>(H(k / 2, 1) * 9) % 9], o = pack[static_cast<int>(H(k / 2, 2) * 9) % 9];
    const double top = foot - .13 - .085 * H(k / 2, 3), shade = .85 + .25 * H(k, 4), w = b - a;
    c.Box(a + .001, top, b - .001, foot, [=](double x, double y, double) { const double l = shade * (1.05 - .35 * (x - a) / w); const double q = (y - top) / (foot - top); Rgb z = q < .30 || q > .86 ? t : Mix(t, {226, 214, 184}, .82); if (q > .30 && q < .325) z = o; return Rgb{z.r * l, z.g * l, z.b * l}; }, .003);
    const double m = (a + b) / 2;
    if (k / 2 % 3 == 0) c.Oval(m, top + (foot - top) * .57, w * .26, w * .30, Cell::Flat({o.r * .9, o.g * .9, o.b * .9}));
    else if (k / 2 % 3 == 1) for (int e = 0; e < 3; ++e) c.Stroke(a + w * .24, top + (foot - top) * (.46 + .12 * e), b - w * (.24 + .1 * e), top + (foot - top) * (.46 + .12 * e), .0028, Cell::Flat({o.r * .8, o.g * .8, o.b * .8}));
    else c.Fill(a, top, b, foot, [=](double x, double y) { return std::abs(x - m) + std::abs(y - top - (foot - top) * .57) - w * .28; }, Cell::Flat({o.r * .9, o.g * .9, o.b * .9}));
  });
  Row(1, .045, .078, [&](Cell& c, double a, double b, int k) { // jars and bottles
    const Rgb t = pack[static_cast<int>(H(k / 3, 5) * 9) % 9];
    const double m = (a + b) / 2, w = (b - a) * .46;
    if (H(k / 3, 6) < .5) { // bottle
      const double top = foot - .20 - .03 * H(k / 3, 7);
      c.Body(m, top, foot, {w * .34, w * .34, w * .36, w * .9, w, w, w, w * .96}, {t.r * .6, t.g * .6, t.b * .6}, .5);
      c.Body(m, top - .006, top + .012, {w * .42, w * .42}, {190, 176, 140}, .3);
      c.Body(m, top + (foot - top) * .56, top + (foot - top) * .84, {w, w}, {214, 204, 178});
      c.Oval(m, top + (foot - top) * .70, w * .42, w * .42, Cell::Flat({t.r, t.g, t.b}));
    } else { // jar
      const double top = foot - .10 - .035 * H(k / 3, 8);
      c.Body(m, top, foot, {w * .84, w, w, w, w * .95}, {t.r * .85, t.g * .75, t.b * .6}, .6);
      c.Body(m, top - .014, top + .006, {w * .88, w * .9}, {178, 168, 142}, .2);
      c.Body(m, top + .030, foot - .022, {w, w}, {220, 210, 184});
      c.Stroke(m - w * .4, (top + foot) / 2 + .006, m + w * .35, (top + foot) / 2 + .006, .0026, Cell::Flat({t.r * .7, t.g * .7, t.b * .7}));
      if (H(k / 3, 9) < .55) { const double q = top - .016; c.Body(m, q - .055, q, {w * .84, w * .95, w * .95}, {t.r * .8, t.g * .7, t.b * .6}, .5); c.Body(m, q - .066, q - .050, {w * .88, w * .9}, {178, 168, 142}, .2); }
    }
  });
  Row(2, .13, .20, [&](Cell& c, double a, double b, int k) { // boxes, one on the other
    double y = foot;
    for (int l = 0; l < 3; ++l) {
      const double high = .052 + .022 * H(k * 5 + l, 10), in = .010 * H(k * 5 + l, 11), side = .012 * (H(k * 5 + l, 12) - .5);
      if (y - high < .012) break;
      static const Rgb card[] = {{196, 170, 132}, {214, 206, 188}, {126, 142, 142}, {164, 96, 72}, {178, 158, 126}, {104, 110, 96}};
      const Rgb t = card[static_cast<int>(H(k * 5 + l, 13) * 6) % 6];
      const double x0 = a + .003 + in + side * .5, x1 = b - .003 - in + side * .5, y0 = y - high;
      c.Box(x0, y0, x1, y - .001, [=](double x, double q, double) { const double f = q < y0 + .015 ? 1.12 : .92, g = f * (1.05 - .25 * (x - x0) / (x1 - x0)) * (q > y0 + .015 && q < y0 + .019 ? .6 : 1); return Rgb{t.r * g, t.g * g, t.b * g}; }, .002);
      const double m = x0 + (x1 - x0) * (.3 + .4 * H(k * 5 + l, 14));
      c.Box(m - .020, y0 + .026, m + .020, y - .012, Cell::Flat({226, 220, 200}));
      c.Stroke(m - .013, y0 + .034, m + .009, y0 + .034, .0016, Cell::Flat({90, 80, 70}));
      y = y0;
      if (H(k * 5 + l, 15) < .22) break;
    }
  });
  Row(3, .085, .16, [&](Cell& c, double a, double b, int k) { // pots, balls, blocks, a small house
    const Rgb t = pack[static_cast<int>(H(k, 16) * 9) % 9], o = pack[static_cast<int>(H(k, 17) * 9) % 9];
    const double m = (a + b) / 2, w = (b - a) * .46;
    switch (static_cast<int>(H(k, 18) * 6)) {
      case 0: c.Body(m, foot - w * 1.5, foot, {w * .95, w, w * .98, w * .8, w * .6}, t, .5); c.Body(m, foot - w * 1.5 - .012, foot - w * 1.5 + .004, {w * .3, w, w}, {t.r * .8, t.g * .8, t.b * .8}, .4); c.Oval(m, foot - w * 1.5 - .018, .009, .009, Cell::Flat({40, 34, 30})); break;
      case 1: c.Oval(m, foot - w * .8, w * .8, w * .8, [=](double x, double y, double) { const double u = (x - m) / (w * .8), v = (y - foot + w * .8) / (w * .8), l = .6 + .6 * std::max(0.0, std::sqrt(std::max(0.0, 1 - u * u - v * v)) * .7 - u * .4 - v * .4); const Rgb q = std::abs(v + .15 * std::cos(u * 1.6)) < .24 ? o : t; return Rgb{q.r * l, q.g * l, q.b * l}; }); break;
      case 2: for (int e = 0; e < 5; ++e) { const double x = a + w * (.15 + .62 * (e < 3 ? e : e - 2.5)), y = foot - (e < 3 ? 0 : w * .60); const Rgb q = pack[(k + e * 2) % 9]; c.Box(x, y - w * .58, x + w * .56, y, [=](double px, double py, double in) { const double l = in < .003 ? .75 : 1 - .3 * (py - y + w * .58); (void)px; return Rgb{q.r * l, q.g * l, q.b * l}; }, .002); } break;
      case 3: c.Body(m, foot - .17, foot, {w * .30, w * .34, w * .7, w * .95, w * .9, w * .55}, t, .35); c.Body(m, foot - .10, foot - .085, {w * .86, w * .9}, o); break;
      case 4: { const double y = foot - w * .95; c.Box(m - w * .8, y, m + w * .8, foot, Cell::Flat({t.r * .9, t.g * .9, t.b * .9})); c.Fill(m - w, y - w * .8, m + w, y, [=](double x, double q) { return std::max(q - y, std::abs(x - m) * .75 + (y - q) - w * .75); }, Cell::Flat({o.r * .8, o.g * .8, o.b * .8})); for (double e : {-.4, .4}) c.Box(m + e * w - w * .18, y + w * .25, m + e * w + w * .18, y + w * .60, Cell::Flat({236, 206, 130})); break; }
      default: for (int e = 0; e < 4; ++e) { const double y = foot - .022 * e; c.Body(m, y - .020, y, {w * (.95 - .12 * e), w * (.8 - .12 * e), w * (.5 - .1 * e)}, Mix(t, {230, 220, 196}, .5), .3); } break;
    }
  });
  // dust, and the shade of the board above
  Image i = s.Done(3);
  for (int y = 0; y < S; ++y) for (int x = 0; x < S; ++x) { const double u = static_cast<double>(x) / S, v = static_cast<double>(y) / S, f = v * 4 - std::floor(v * 4), k = (.62 + .38 * Smooth(0, .34, f)) * (1 + .10 * Grain(u, v, S, 781)); for (int c = 0; c < 3; ++c) { uint8_t& q = i.px[(static_cast<size_t>(y) * S + x) * 3 + c]; q = To8(q * k); } }
  return i;
}

// ------------------------------------------------------------------ letters: strokes on a grid 8 high, x and y a digit each
namespace {
struct Glyph { char ch; double w; const char* strokes; }; // "l" a line through its points, "b" bows: a, over b, to c, over d, to e
const Glyph kGlyphs[] = {
    {'A', 6, "l083068 l1555"}, {'B', 5, "l30000838 l0434 b3050525434 b3454565838"}, {'C', 6, "b615030000408385867"}, {'D', 6, "l30000838 b3060646838"}, {'E', 5, "l50000858 l0444"},
    {'F', 5, "l500008 l0444"}, {'G', 6, "b6150300004083868 65 l6535"}, {'H', 6, "l0008 l6068 l0464"}, {'I', 0, "l0008"}, {'J', 4, "l4046 b4648280806"}, {'K', 5, "l0008 l5005 l2358"},
    {'L', 4, "l000848"}, {'M', 6, "l0800356068"}, {'N', 6, "l08006860"}, {'O', 6, "b300004083868646030"}, {'P', 5, "l0800 l0030 b3050525434 l3404"}, {'Q', 6, "b300004083868646030 l4668"},
    {'R', 5, "l0800 l0030 b3050525434 l3404 l3458"}, {'S', 5, "b51402000020434545658381807"}, {'T', 6, "l0060 l3038"}, {'U', 6, "l0005 b0508386865 l6560"}, {'V', 6, "l003860"}, {'W', 8, "l0028416880"},
    {'X', 6, "l0068 l6008"}, {'Y', 6, "l003460 l3438"}, {'Z', 5, "l00500858"}, {'&', 6, "l6812 b1210305042 b423314050608285865"}, {'\'', 0, "l0002"}, {'.', 0, "l0808"}};
constexpr const char* kShops[24] = {"TANSY", "OTHER BREAD", "MOTH & MILK", "HALF PAST", "PLUM LINE", "SOFT SHOES", "NEARLY NEW", "THE BUTTON TREE", "LAMP & LATHE", "SALT WINDOW", "ODD SOCKS", "QUIET TOYS",
                                    "PARASOL", "BLUE KETTLE", "MR. PENNY", "HERON", "ELEVEN CHAIRS", "LITTLE THUNDER", "VELVET HOUR", "CORNER MOON", "SEVEN SPOONS", "GOOD MORNING", "TOMORROW'S", "WREN RECORDS"};
struct Lettering {
  struct Bit { bool bow; Pt a, b, c; };
  std::vector<Bit> bits;
  double wide = 0;
  explicit Lettering(const char* text, double gap = 2.2) {
    double x = 0;
    for (const char* p = text; *p; ++p) {
      if (*p == ' ') { x += 2.6; continue; }
      for (const Glyph& g : kGlyphs) if (g.ch == *p) {
        std::vector<Pt> at;
        char kind = 0;
        const auto End = [&] { if (kind == 'l') for (size_t k = 0; k + 1 < at.size(); ++k) bits.push_back({false, at[k], at[k], at[k + 1]}); if (kind == 'b') for (size_t k = 0; k + 2 < at.size(); k += 2) bits.push_back({true, at[k], at[k + 1], at[k + 2]}); at.clear(); };
        double first = -1;
        for (const char* q = g.strokes; *q; ++q) {
          if (*q == ' ') continue;
          if (*q == 'l' || *q == 'b') { End(); kind = *q; continue; }
          if (first < 0) first = *q - '0'; else { at.push_back({x + first, static_cast<double>(*q - '0')}); first = -1; }
        }
        End();
        x += g.w + gap;
        break;
      }
    }
    wide = x - gap;
  }
  double To(Pt q, double* along = nullptr) const {
    double best = 1e9;
    for (const Bit& b : bits) {
      if (q.x < std::min({b.a.x, b.b.x, b.c.x}) - 2 || q.x > std::max({b.a.x, b.b.x, b.c.x}) + 2) continue;
      double t = 0;
      const double d = b.bow ? ToBow(q, b.a, b.b, b.c, &t) : Segment(q.x, q.y, b.a.x, b.a.y, b.c.x, b.c.y);
      if (d < best) { best = d; if (along) *along = b.bow ? t : 0; }
    }
    return best;
  }
};
} // namespace

const char* ShopName(int k) { return kShops[(k % 24 + 24) % 24]; }

Image SignBoxes() {
  // 2 x 12 names, six times as wide as high; pale, for the colour of the box
  const int S = 1024;
  Sheet s(S, S, {0, 0, 0});
  for (int k = 0; k < 24; ++k) {
    Cell c(s, k % 2, k / 2, 2, 12); // 1 across, 1/6 down
    const int style = k == 0 ? 0 : static_cast<int>(Hash2(k, 1, 791) * 5);
    const bool pale = k == 0 || Hash2(k, 2, 791) < .42;
    const Rgb ground = pale ? Rgb{232, 226, 210} : Rgb{92, 90, 86}, ink = pale ? Rgb{46, 42, 38} : Rgb{252, 246, 232};
    c.Box(-.1, -.1, 1.1, .3, [=](double x, double y, double) { const double f = 1 - .10 * std::abs(y * 6 - .5) * 2 + .03 * (Fbm(x, y, 6, 3, 792) - .5); return Rgb{ground.r * f, ground.g * f, ground.b * f}; });
    const Lettering t(kShops[k], style == 1 ? 3.0 : 2.2);
    double high = style == 3 ? .092 : .080, unit = high / 8, across = unit * (style == 4 ? .86 : 1);
    if (t.wide * across > .86) across = .86 / t.wide;
    if (across < unit * .72) { unit = across / .72; high = unit * 8; }
    const double x0 = .5 - t.wide * across / 2, y0 = 1 / 12.0 - high / 2, lean = style == 2 ? .22 : 0;
    const double bold = style == 1 ? .38 : style == 3 ? .52 : style == 4 ? .62 : .80;
    c.Fill(.02, .01, .98, .16, [&](double x, double y) {
      const double gy = (y - y0) / unit, gx = (x - x0 - lean * (y0 + high - y)) / across;
      double along = 0;
      double d = t.To({gx, gy}, &along) - bold;
      if (style == 4) d = std::max(d, .20 - (d + bold)); // an inline: letters of two thin lines
      return d * unit;
    }, Cell::Flat(ink));
    if (style == 3) for (const Lettering::Bit& b : t.bits) if (!b.bow) for (const Pt q : {b.a, b.c}) if (q.y == 0 || q.y == 8) c.Box(x0 + (q.x - 1.05) * across, y0 + q.y * unit - .36 * unit, x0 + (q.x + 1.05) * across, y0 + q.y * unit + .36 * unit, Cell::Flat(ink)); // serifs
    if (style == 2) c.BowStroke({x0, y0 + high + .020}, {.5, y0 + high + .008}, {x0 + t.wide * across, y0 + high + .022}, .0028, Cell::Flat(ink));
    if (style == 1) for (double e : {-1.0, 1.0}) { const double q = .5 + e * (t.wide * across / 2 + .040); if (q > .03 && q < .97) c.Oval(q, 1 / 12.0, .010, .010, Cell::Flat(ink)); }
  }
  return s.Done(3);
}

Image Inlays() {
  // 4 x 2, linear; how much metal lies there
  Sheet s(1024, 512, {0, 0, 0});
  const Cell::Skin on = Cell::Flat({255, 255, 255}), off = Cell::Flat({0, 0, 0});
  { Cell c(s, 0, 0, 4, 2); // an acorn, its cup up
    c.Fill(.26, .36, .74, .90, [](double x, double y) { return std::hypot((x - .5) / .19, (y - .52) / (y > .52 ? .30 : .2)) * .2 - .2; }, on);
    c.Fill(.44, .80, .56, .92, [](double x, double y) { return std::max(std::abs(x - .5) - .04 * (1 - (y - .80) / .10), std::abs(y - .85) - .05); }, on);
    c.Box(.20, .28, .80, .50, off); c.Fill(.22, .16, .78, .48, [](double x, double y) { return std::max(std::hypot((x - .5) / .25, (y - .46) / .22) * .22 - .22, y - .46); }, on);
    for (int k = -4; k < 5; ++k) for (double e : {-1.0, 1.0}) c.Stroke(.5 + .06 * k - e * .12, .22, .5 + .06 * k + e * .12, .47, .0045, off);
    c.BowStroke({.5, .26}, {.5, .16}, {.57, .11}, .018, on); c.Stroke(.40, .56, .40, .70, .008, off); }
  { Cell c(s, 1, 0, 4, 2); // a sapling
    c.BowStroke({.5, .92}, {.48, .66}, {.51, .30}, .014, on);
    const auto Leaf = [&](double x, double y, double a, double l) { const double dx = std::sin(a), dy = -std::cos(a); c.Fill(x - l, y - l, x + l, y + l, [=](double px, double py) { const double u = ((px - x) * dx + (py - y) * dy) / l, v = (-(px - x) * dy + (py - y) * dx) / l; if (u < 0 || u > 1) return .02; return std::max(std::abs(v) - .24 * std::sin(kPi * std::pow(u, .8)), .022 - std::abs(v)) * l; }, on); };
    Leaf(.51, .32, 0, .22); Leaf(.50, .42, .95, .24); Leaf(.50, .46, -.95, .24); Leaf(.49, .62, 1.1, .20); Leaf(.49, .66, -1.1, .20);
    c.BowStroke({.26, .93}, {.5, .89}, {.74, .93}, .010, on); }
  { Cell c(s, 2, 0, 4, 2); // the tree
    c.Fill(.40, .56, .60, .92, [](double x, double y) { return std::abs(x - .5) - .032 - .05 * std::pow(std::max(0.0, (y - .74) / .18), 2); }, on); c.Box(.38, .905, .62, .96, off);
    for (int k = 0; k < 9; ++k) { const double a = k * 2 * kPi / 9; c.Oval(.5 + .21 * std::cos(a), .37 + .165 * std::sin(a), .115, .105, on); } c.Oval(.5, .37, .20, .17, on);
    for (double e : {-1.0, 1.0}) { c.BowStroke({.5, .62}, {.5 + e * .05, .50}, {.5 + e * .17, .40}, .009, off); c.BowStroke({.5, .56}, {.5 + e * .02, .40}, {.5 + e * .08, .28}, .008, off); }
    for (int k = 0; k < 14; ++k) c.Oval(.5 + .26 * std::cos(k * 2.4) * std::sqrt((k + 1) / 14.0), .37 + .20 * std::sin(k * 2.4) * std::sqrt((k + 1) / 14.0), .012, .016, off);
    c.BowStroke({.22, .925}, {.5, .89}, {.78, .925}, .010, on); }
  { Cell c(s, 3, 0, 4, 2); // the stump
    c.Fill(.22, .42, .78, .88, [](double x, double y) { return std::max(std::abs(x - .5) - .20 - .10 * std::pow(std::max(0.0, (y - .60) / .24), 2), std::max(.46 - y, y - .84 + .03 * std::cos((x - .5) * 24))); }, on);
    c.Oval(.5, .46, .22, .085, off); c.Oval(.5, .46, .205, .072, on);
    for (int k = 1; k < 4; ++k) { const double r = .205 * k / 4; c.Fill(.28, .36, .72, .56, [=](double x, double y) { return std::abs(std::hypot(x - .5, (y - .46) * 2.8) - r) - .006; }, off); }
    for (double x : {.36, .46, .57, .66}) c.Stroke(x, .60, x + (x - .5) * .12, .76, .006, off);
    c.BowStroke({.66, .40}, {.70, .28}, {.78, .24}, .009, on); c.Oval(.80, .22, .036, .020, on); c.Oval(.72, .29, .030, .018, on); }
  { Cell c(s, 0, 1, 4, 2); // a leaf that points the way: its tip up
    c.Fill(.20, .04, .80, .80, [](double x, double y) { const double u = (.78 - y) / .72; if (u < 0 || u > 1) return .02; const double half = .24 * std::pow(std::sin(kPi * std::pow(u, .62)), .8) * (1 + .22 * std::cos(u * 21)); return std::max(std::abs(x - .5) - half, .011 - std::abs(x - .5)); }, on);
    for (int k = 0; k < 4; ++k) for (double e : {-1.0, 1.0}) c.Stroke(.5, .66 - .13 * k, .5 + e * .20, .54 - .13 * k, .006, off);
    c.Stroke(.5, .76, .5, .96, .014, on); }
  { Cell c(s, 1, 1, 4, 2); // a bolt with its knob, and which way it goes
    c.Box(.34, .30, .50, .90, on, .03); c.Stroke(.50, .52, .60, .52, .022, on); c.Oval(.64, .52, .05, .05, on);
    c.Box(.22, .76, .62, .82, off); c.Box(.22, .775, .34, .805, on); c.Box(.50, .775, .62, .805, on);
    c.Stroke(.80, .74, .80, .30, .020, on); c.Stroke(.80, .28, .70, .42, .020, on); c.Stroke(.80, .28, .90, .42, .020, on); }
  { Cell c(s, 2, 1, 4, 2); // a stretch of line, end to end
    c.Box(-.1, .27, 1.1, .73, on); c.Box(-.1, .36, 1.1, .39, off); c.Box(-.1, .61, 1.1, .64, off); }
  { Cell c(s, 3, 1, 4, 2); // the ring about the pictures
    c.Fill(0, 0, 1, 1, [](double x, double y) { const double r = std::hypot(x - .5, y - .5), a = std::atan2(y - .5, x - .5); return std::min(std::abs(r - .478) - .009, std::max(std::abs(r - .445) - .010, .5 * (.45 - std::abs(std::sin(a * 24))) * .1)); }, on); }
  Image i = s.Done(3, true);
  // rubbed, and full of fine scratches
  for (int y = 0; y < i.h; ++y) for (int x = 0; x < i.w; ++x) { const double u = x / 1024.0, v = y / 1024.0, k = .90 + .22 * (Fbm(u, v, 40, 3, 795) - .5); for (int c = 0; c < 3; ++c) { uint8_t& q = i.px[(static_cast<size_t>(y) * i.w + x) * 3 + c]; q = To8(q * k); } }
  return i;
}

namespace {
/** Folds of a curtain that fills a cell. */
Cell::Skin Curtain(Rgb t, double folds, uint32_t seed) {
  return [=](double x, double y, double) { const double q = x * folds + .5 * std::sin(x * 5 + seed) + .06 * std::sin(y * 4 + x * 9), k = .52 + .42 * std::pow(.5 + .5 * std::sin(2 * kPi * q), 1.4) + .06 * (Fbm(std::fabs(x) * .9, std::fabs(y) * .9, 30, 2, seed) - .5); return Rgb{t.r * k, t.g * k, t.b * k}; };
}
/** Where a lamp in the ceiling of a window lights it. */
void Pools(Cell& c, std::initializer_list<double> at, double foot) {
  for (double x : at) c.Fill(x - .3, 0, x + .3, foot, [=](double px, double py) { return std::abs(px - x) - .035 - .24 * py; }, Cell::Flat({255, 240, 206}), .09, .16);
}
void Figure(Cell& c, double x, double foot, double h, Rgb coat, Rgb under, bool skirt) { // a tailor's figure in what was worn: no head
  const double w = h * .105;
  c.Oval(x, foot, w * 1.5, h * .02, Cell::Flat({30, 27, 25}), .02, .6);
  c.Oval(x, foot - h * .012, w * .9, h * .016, Cell::Flat({120, 104, 74}));
  c.Stroke(x, foot - h * .30, x, foot - h * .01, h * .008, Cell::Flat({150, 130, 92}));
  if (skirt) c.Body(x, foot - h * .56, foot - h * .10, {w * .82, w * 1.05, w * 1.35, w * 1.75, w * 2.0}, under);
  else for (double e : {-1.0, 1.0}) c.Body(x + e * w * .46, foot - h * .54, foot - h * .10, {w * .62, w * .60, w * .50, w * .44}, under);
  c.Body(x, foot - h * .93, foot - h * .50, {w * .55, w * 1.32, w * 1.28, w * 1.02, w * .92, w * 1.08, w * 1.2}, coat);
  for (double e : {-1.0, 1.0}) c.BowStroke({x + e * w * 1.18, foot - h * .86}, {x + e * w * 1.62, foot - h * .66}, {x + e * w * 1.30, foot - h * .46}, w * .27, [=](double px, double, double) { const double k = e < 0 ? .95 : .62; (void)px; return Rgb{coat.r * k, coat.g * k, coat.b * k}; });
  c.Fill(x - w, foot - h * .94, x + w, foot - h * .66, [=](double px, double py) { return std::abs(px - x) - w * .42 * (1 - (py - foot + h * .94) / (h * .26)); }, Cell::Flat({under.r * .8 + 40, under.g * .8 + 40, under.b * .8 + 34})); // the opening of the collar
  c.Body(x, foot - h * 1.0, foot - h * .91, {w * .34, w * .36, w * .42}, {206, 190, 160});
  for (int k = 0; k < 3; ++k) c.Oval(x + w * .10, foot - h * (.66 - .055 * k), w * .07, w * .07, Cell::Flat({coat.r * .4, coat.g * .4, coat.b * .4}));
}
} // namespace

Image Displays() {
  // 4 x 2: six shop windows, what a machine sells, and a ticket booth
  Sheet s(2048, 1024, {40, 36, 32});
  const auto Stage = [](Cell& c, const Cell::Skin& back, Rgb floor, double line) {
    c.Box(-.1, -.1, 1.1, line, back);
    c.Box(-.1, line, 1.1, 1.1, [=](double x, double y, double) { const double k = .62 + .50 * (y - line) / (1 - line) - .10 * std::abs(x - .5); return Rgb{floor.r * k, floor.g * k, floor.b * k}; });
    c.Fill(-.1, line - .05, 1.1, line + .05, [=](double, double y) { return std::abs(y - line) - .004; }, Cell::Flat({0, 0, 0}), .03, .4);
  };
  { Cell c(s, 0, 0, 4, 2); Stage(c, Curtain({150, 58, 50}, 13, 801), {150, 128, 96}, .80); Pools(c, {.30, .70}, .95); Figure(c, .29, .93, .80, {54, 70, 92}, {112, 104, 92}, false); Figure(c, .68, .90, .74, {196, 158, 92}, {92, 52, 48}, true); c.Body(.49, .82, .94, {.06, .06}, {180, 170, 150}); c.Body(.49, .765, .82, {.028, .050, .046}, {128, 66, 54}, .4); }
  { // shoes on steps
    Cell c(s, 1, 0, 4, 2);
    Stage(c, [](double x, double y, double) { const double k = .80 + .16 * (1 - y) + .03 * std::sin(x * 60); return Rgb{128 * k, 150 * k, 146 * k}; }, {170, 160, 140}, .84);
    Pools(c, {.2, .5, .8}, .9);
    static const Rgb hide[] = {{104, 56, 34}, {44, 40, 40}, {160, 108, 58}, {130, 40, 44}, {206, 196, 176}, {58, 74, 90}};
    for (int j = 0; j < 4; ++j) {
      const double y = .30 + .185 * j;
      c.Box(.05 + .02 * (3 - j), y, .95 - .02 * (3 - j), y + .185, [=](double, double q, double) { const double k = q < y + .022 ? 1.1 : .66 - .8 * (q - y); return Rgb{214 * k, 202 * k, 178 * k}; });
      for (int k = 0; k < 4; ++k) for (int e = 0; e < 2; ++e) {
        const double x = .15 + .215 * k + .062 * e, f = y + .012 + .004 * e;
        const Rgb t = hide[(k * 2 + j * 5) % 6];
        const bool heel = (k + j) % 3 == 0;
        c.Fill(x - .01, f - .10, x + .13, f + .01, [=](double px, double py) { const double u = (px - x) / .105, top = heel ? .022 + .040 * std::pow(std::max(0.0, 1 - u), 1.6) + .012 * std::exp(-std::pow((u - .85) / .16, 2)) : .026 + .038 * Smooth(.55, .10, u) + .008 * std::exp(-std::pow((u - .82) / .2, 2)); return std::max(std::max(-u, u - 1) * .105, std::max(f - top - py, py - f + (heel ? .018 * Smooth(.0, .5, 1 - u) * (u > .16) : 0))); }, [=](double px, double py, double) { const double l = .75 + .5 * Smooth(f, f - .06, py) - .3 * (px - x) / .105; return Rgb{t.r * l, t.g * l, t.b * l}; });
        c.Box(x, f - .005, x + .105, f, Cell::Flat({40, 30, 24}));
      }
    }
  }
  { // a room for somebody: chair, lamp, table, picture
    Cell c(s, 2, 0, 4, 2);
    Stage(c, [](double x, double y, double) { const double q = std::abs(std::sin(x * 34)), k = .82 + .10 * (q > .86) + .10 * (.6 - y); return Rgb{188 * k, 168 * k, 132 * k}; }, {128, 88, 58}, .78);
    c.Box(.14, .16, .40, .36, Cell::Flat({120, 90, 52})); c.Box(.165, .185, .375, .335, [](double, double y, double) { const double k = Smooth(.27, .29, y); return Rgb{120 - 50 * k, 150 - 40 * k, 156 - 90 * k}; }); c.Oval(.31, .235, .020, .020, Cell::Flat({236, 212, 150}));
    c.Oval(.36, .93, .24, .03, Cell::Flat({24, 18, 14}), .02, .6);
    const Rgb red{146, 62, 52};
    c.Box(.18, .50, .54, .86, [=](double x, double y, double in) { const double k = .86 + .2 * (.7 - y) - .3 * (in < .012) + .05 * std::cos((x - .36) * 40); return Rgb{red.r * k, red.g * k, red.b * k}; }, .06);
    c.Box(.22, .70, .50, .80, [=](double, double y, double) { const double k = 1.12 - 1.5 * (y - .70); return Rgb{red.r * k, red.g * k, red.b * k}; }, .03);
    for (double x : {.14, .49}) c.Box(x, .64, x + .09, .89, [=](double px, double, double) { const double k = 1.0 - 2.4 * (px - x); return Rgb{red.r * k, red.g * k, red.b * k}; }, .035);
    for (double x : {.18, .52}) c.Box(x, .885, x + .024, .925, Cell::Flat({50, 34, 24}));
    c.Stroke(.76, .36, .76, .92, .008, Cell::Flat({150, 120, 66})); c.Oval(.76, .925, .075, .014, Cell::Flat({150, 120, 66}));
    c.Oval(.76, .30, .30, .30, Cell::Flat({255, 224, 160}), .16, .40);
    c.Fill(.62, .20, .90, .38, [](double x, double y) { return std::max(std::abs(x - .76) - .055 - .36 * (y - .20), std::max(.20 - y, y - .37)); }, [](double x, double, double) { const double k = 1 - 2.2 * std::abs(x - .76); return Rgb{255 * k, 226 * k, 168 * k}; });
    c.Oval(.70, .73, .11, .018, Cell::Flat({106, 70, 42})); c.Stroke(.70, .74, .70, .93, .010, Cell::Flat({86, 56, 34})); c.Body(.68, .665, .722, {.012, .030, .034, .024}, {76, 104, 104}, .5);
  }
  { // towers of books, two of them open
    Cell c(s, 3, 0, 4, 2);
    Stage(c, Curtain({70, 84, 66}, 9, 803), {120, 92, 62}, .84);
    Pools(c, {.24, .55, .84}, .92);
    static const Rgb cloth[] = {{124, 48, 42}, {56, 78, 98}, {168, 138, 78}, {68, 86, 62}, {150, 132, 108}, {90, 62, 80}, {48, 50, 54}};
    const int high[] = {9, 14, 6, 11, 17, 8};
    for (int t = 0; t < 6; ++t) {
      const double x = .12 + .155 * t;
      double y = .90 + .02 * (t % 2);
      for (int k = 0; k < high[t]; ++k) {
        const double w = .055 + .018 * Hash2(k, t, 804), h = .020 + .016 * Hash2(k, t, 805), dx = .018 * (Hash2(k, t, 806) - .5);
        const Rgb q = cloth[static_cast<int>(Hash2(k, t, 807) * 7) % 7];
        c.Box(x + dx - w, y - h, x + dx + w, y, [=](double px, double py, double) { const double u = (px - x - dx) / w, l = 1.05 - .35 * std::max(0.0, u) - (py > y - .004 ? .3 : 0); return u > .72 ? Rgb{222 * l, 212 * l, 186 * l} : Rgb{q.r * l, q.g * l, q.b * l}; }, .003);
        y -= h;
      }
      if (t % 2 == 0) for (double e : {-1.0, 1.0}) c.Fill(x - .09, y - .10, x + .09, y, [=](double px, double py) { const double u = (px - x) * e; return std::max(std::max(-u, u - .078), std::abs(py - y + .045 + .018 * std::sin(u * 38)) - .042); }, [=](double px, double, double) { const double k = .82 + 2.0 * std::abs(px - x); return Rgb{236 * k, 228 * k, 206 * k}; });
    }
  }
  { // toys
    Cell c(s, 0, 1, 4, 2);
    Stage(c, [](double x, double y, double) { const double k = .72 + .3 * (1 - y); return Mix({66 * k, 84 * k, 124 * k}, {236, 222, 170}, Specks(std::fabs(x) * .9, std::fabs(y) * .9, 26, .16, .16, 808)); }, {186, 156, 108}, .80);
    c.Oval(.80, .20, .085, .085, [](double x, double y, double) { const double k = .9 + .1 * std::sin(x * 60) * std::sin(y * 50); return Rgb{238 * k, 214 * k, 150 * k}; });
    { const Pt a{.24, .12}, b{.36, .24}, d{.20, .40}, e{.12, .22}; for (int k = 0; k < 2; ++k) { const Pt q = k ? d : a; c.Fill(.08, .08, .40, .44, [=](double x, double y) { const auto Out = [&](Pt m, Pt n) { return ((x - m.x) * (n.y - m.y) - (y - m.y) * (n.x - m.x)) / std::hypot(n.x - m.x, n.y - m.y); }; return k ? std::max({Out(b, q), Out(q, e), Out(e, b)}) : std::max({Out(q, b), Out(b, e), Out(e, q)}); }, Cell::Flat(k ? Rgb{208, 120, 54} : Rgb{184, 58, 48})); } c.BowStroke(d, {.30, .52}, {.22, .66}, .003, Cell::Flat({230, 220, 190})); }
    // an engine and two wagons
    c.Box(.46, .70, .66, .82, Cell::Flat({70, 112, 84}), .01); c.Box(.46, .60, .55, .72, Cell::Flat({184, 58, 48}), .01); c.Box(.485, .625, .525, .67, Cell::Flat({236, 214, 150})); c.Body(.625, .62, .71, {.022, .014, .016}, {52, 50, 50});
    for (double x : {.70, .84}) { c.Box(x, .73, x + .115, .82, Cell::Flat(x < .8 ? Rgb{206, 164, 74} : Rgb{86, 112, 142}), .008); for (int k = 0; k < 3; ++k) c.Oval(x + .022 + .035 * k, .725, .020, .020, Cell::Flat(k == 1 ? Rgb{184, 58, 48} : Rgb{224, 206, 168})); c.Stroke(x - .035, .80, x, .80, .004, Cell::Flat({40, 36, 32})); }
    for (double x : {.49, .555, .62, .725, .79, .865, .93}) { c.Oval(x, .835, .028, .028, Cell::Flat({44, 38, 34})); c.Oval(x, .835, .012, .012, Cell::Flat({196, 160, 90})); }
    // a bear sits and waits
    const Cell::Skin fur = [](double x, double y, double) { const double k = .84 + .5 * (Fbm(x, y, 70, 2, 809) - .5) - .5 * (x - .22); return Rgb{158 * k, 110 * k, 68 * k}; };
    for (double e : {-1.0, 1.0}) { c.Oval(.22 + e * .055, .545, .028, .028, fur); c.Oval(.22 + e * .085, .90, .040, .034, fur); c.BowStroke({.22 + e * .06, .70}, {.22 + e * .13, .74}, {.22 + e * .11, .81}, .024, fur); }
    c.Oval(.22, .79, .088, .105, fur); c.Oval(.22, .605, .078, .070, fur); c.Oval(.22, .628, .032, .024, Cell::Flat({206, 176, 134})); c.Oval(.22, .616, .010, .008, Cell::Flat({34, 26, 22}));
    for (double e : {-1.0, 1.0}) c.Oval(.22 + e * .030, .590, .007, .007, Cell::Flat({24, 20, 18}));
    for (double e : {-1.0, 1.0}) c.Fill(.15, .66, .29, .72, [=](double x, double y) { return std::max((.22 - x) * e, std::abs(y - .688) - .55 * std::abs(x - .22) - .004) + std::max(0.0, std::abs(x - .22) - .045); }, Cell::Flat({180, 52, 46}));
  }
  { // cakes on their stands, loaves below
    Cell c(s, 1, 1, 4, 2);
    Stage(c, [](double x, double y, double) { const int i = static_cast<int>(x * 14), j = static_cast<int>(y * 14); const double fx = x * 14 - i, fy = y * 14 - j, g = std::min(std::min(fx, 1 - fx), std::min(fy, 1 - fy)), k = (.88 + .08 * Hash2(i, j, 811)) * (g < .05 ? .8 : 1); return Rgb{206 * k, 214 * k, 202 * k}; }, {196, 170, 128}, .86);
    Pools(c, {.25, .75}, .9);
    for (int j = 0; j < 2; ++j) { const double y = .42 + .27 * j; c.Box(.05, y, .95, y + .018, Cell::Flat({160, 126, 82})); c.Box(.05, y + .018, .95, y + .05, Cell::Flat({30, 24, 20})); }
    static const Rgb cream[] = {{232, 214, 180}, {120, 70, 46}, {222, 158, 150}, {214, 190, 116}};
    for (int k = 0; k < 4; ++k) { const double x = .17 + .22 * k; for (int j = 0; j < 2; ++j) { const double f = j ? .69 : .42; const Rgb t = cream[(k + j * 3) % 4], o = cream[(k + j * 3 + 1) % 4]; c.Oval(x, f - .055, .085, .010, Cell::Flat({210, 206, 196})); c.Body(x, f - .055, f, {.016, .012, .040}, {196, 192, 182}, .4); c.Body(x, f - .125, f - .058, {.066, .068, .068}, t); c.Body(x, f - .096, f - .086, {.069, .069}, o); c.Oval(x, f - .125, .066, .012, Cell::Flat({std::min(255.0, t.r * 1.1), std::min(255.0, t.g * 1.1), std::min(255.0, t.b * 1.1)})); for (int e = -2; e < 3; ++e) c.Oval(x + .024 * e, f - .132, .009, .009, Cell::Flat({168, 40, 44})); } }
    for (int k = 0; k < 6; ++k) { const double x = .13 + .148 * k; c.Oval(x, .885, .072, .040, [=](double px, double py, double) { const double q = std::abs(std::sin((px - x) * 52 + 1)), l = 1.08 - 3.0 * (py - .85) - (q < .22 ? .28 : 0); return Rgb{196 * l, 138 * l, 74 * l}; }); }
  }
  { // behind the glass of a machine
    Cell c(s, 2, 1, 4, 2);
    c.Box(-.1, -.1, 1.1, 1.1, [](double, double y, double) { const double k = .92 - .12 * y; return Rgb{236 * k, 236 * k, 224 * k}; });
    static const Rgb can[] = {{186, 54, 46}, {58, 100, 132}, {214, 160, 60}, {84, 126, 78}, {150, 84, 118}, {224, 120, 60}};
    for (int j = 0; j < 6; ++j) {
      const double y = .165 + .160 * j;
      c.Box(-.1, y, 1.1, y + .030, Cell::Flat({86, 88, 88}));
      for (int i = 0; i < 9; ++i) {
        const double x = .06 + .11 * i;
        const Rgb t = can[(i / 2 + j * 4) % 6];
        if (j < 3) { c.Body(x, y - .105, y, {.026, .034, .034, .034, .030}, t, .5); c.Fill(x - .04, y - .08, x + .04, y - .03, [=](double px, double py) { return std::abs(px - x) * .8 + std::abs(py - y + .054) - .022; }, Cell::Flat({240, 232, 210})); }
        else { c.Box(x - .040, y - .118, x + .040, y, [=](double px, double py, double) { const double k = 1 - 5 * std::abs(px - x) * std::abs(px - x) * 40 * .3 + .08 * std::sin(py * 260); return py < y - .105 ? Rgb{t.r * .7, t.g * .7, t.b * .7} : Rgb{t.r * k, t.g * k, t.b * k}; }, .008); c.Oval(x, y - .058, .022, .026, Cell::Flat({240, 226, 196})); }
        c.Box(x - .018, y + .006, x + .018, y + .024, Cell::Flat({236, 226, 190}));
      }
    }
  }
  { // a booth that sells tickets
    Cell c(s, 3, 1, 4, 2);
    c.Box(-.1, -.1, 1.1, 1.1, Curtain({122, 34, 40}, 11, 813));
    c.Oval(.5, .20, .5, .35, Cell::Flat({255, 214, 150}), .22, .42);
    c.Box(.20, .62, .80, .70, Cell::Flat({140, 104, 60})); c.Box(-.1, .70, 1.1, 1.1, Cell::Flat({84, 54, 34}));
    c.Box(.56, .52, .70, .62, Cell::Flat({64, 60, 56}), .01); c.Box(.58, .535, .68, .565, Cell::Flat({120, 150, 130}));
    for (int k = 0; k < 6; ++k) c.Box(.26 + .012 * k, .575 + .007 * k, .40 + .012 * k, .60 + .007 * k, Cell::Flat(k & 1 ? Rgb{220, 200, 160} : Rgb{200, 120, 100}));
    c.Fill(.36, .22, .64, .50, [](double x, double y) { return std::abs(std::hypot(x - .5, y - .36) - .10) - .009; }, Cell::Flat({190, 160, 100}), .002);
    for (int j = -3; j <= 3; ++j) for (int i = -3; i <= 3; ++i) if (std::hypot(i, j) < 3.3) c.Oval(.5 + .025 * i, .36 + .025 * j, .006, .006, Cell::Flat({30, 22, 20}));
  }
  // glass: a slanting gleam over the six windows
  Image i = s.Done(3);
  for (int y = 0; y < i.h; ++y) for (int x = 0; x < i.w; ++x) {
    const int cell = y / 512 * 4 + x / 512;
    const double u = (x % 512) / 512.0, v = (y % 512) / 512.0, q = u + .45 * v, g = cell < 6 ? .055 * (Smooth(.38, .40, q) * (1 - Smooth(.52, .54, q)) + Smooth(.57, .58, q) * (1 - Smooth(.60, .61, q))) : 0, k = 1 + .06 * Grain(x / 2048.0, y / 2048.0, 2048, 815);
    for (int c = 0; c < 3; ++c) { uint8_t& p = i.px[(static_cast<size_t>(y) * i.w + x) * 3 + c]; p = To8(p * k * (1 - g) + 235 * g); }
  }
  return i;
}

Image Posters() {
  // 4 x 3, three wide and four high each: films nobody has seen, things nobody sells, and the board with the plan of the place
  Sheet s(1024, 1020, {222, 214, 194});
  const Rgb cream{228, 218, 192}, night{38, 44, 66}, red{182, 62, 46}, teal{64, 116, 116}, gold{212, 164, 76}, ink{42, 38, 40}, rose{204, 142, 132}, green{84, 108, 78};
  const auto Sky = [](Rgb a, Rgb b) { return [a, b](double, double y, double) { return Mix(a, b, y / 1.33); }; };
  const auto Foot = [&](Cell& c, Rgb t) { for (int k = 0; k < 3; ++k) c.Stroke(.5 - .22 + .05 * k, 1.20 + .034 * k, .5 + .22 - .05 * k, 1.20 + .034 * k, .0055, Cell::Flat(t)); }; // lines, not words
  const auto Name = [&](Cell& c, const char* t, double y, double most, Rgb q) { const Lettering l(t); const double unit = std::min(most / 8, .84 / l.wide), x0 = .5 - l.wide * unit / 2; c.Fill(.04, y - .02, .96, y + 8 * unit + .02, [&, unit](double x, double py) { return (l.To({(x - x0) / unit, (py - y) / unit}) - .75) * unit; }, Cell::Flat(q)); };
  const auto Hill = [](double base, double a, double f, double p) { return [=](double x, double y) { return base + a * std::sin(x * f + p) - y; }; };
  { Cell c(s, 0, 0, 4, 3); c.Box(-.1, -.1, 1.1, 1.5, Sky(night, {92, 72, 92})); c.Oval(.5, .42, .27, .27, Cell::Flat(cream)); // a moth before the moon
    for (double e : {-1.0, 1.0}) { c.Fill(.1, .2, .9, .8, [=](double x, double y) { const double u = (x - .5) * e, v = y - .46; return u < 0 ? .02 : std::hypot((u - .13) / .15, (v + .05 + u * .25) / .085) * .085 - .085; }, Cell::Flat({120, 88, 70})); c.Fill(.1, .3, .9, .9, [=](double x, double y) { const double u = (x - .5) * e, v = y - .56; return u < 0 ? .02 : std::hypot((u - .08) / .10, (v - u * .2) / .075) * .075 - .075; }, Cell::Flat({98, 70, 60})); c.Oval(.5 + e * .16, .40, .024, .024, Cell::Flat(gold)); c.BowStroke({.5, .40}, {.5 + e * .03, .32}, {.5 + e * .09, .30}, .005, Cell::Flat({98, 70, 60})); }
    c.Oval(.5, .50, .026, .10, Cell::Flat({70, 50, 46})); Name(c, "THE LAST LAMP", .98, .10, cream); Foot(c, rose); }
  { Cell c(s, 1, 0, 4, 3); c.Box(-.1, -.1, 1.1, 1.5, Sky({206, 120, 72}, {92, 44, 50})); // a house with one window lit
    c.Fill(0, .6, 1, 1.4, Hill(.86, .03, 5, 0), Cell::Flat({44, 30, 34})); c.Box(.36, .56, .62, .86, Cell::Flat({30, 22, 28})); c.Fill(.30, .40, .68, .58, [](double x, double y) { return std::max(y - .57, std::abs(x - .49) * .85 + (.57 - y) - .15); }, Cell::Flat({30, 22, 28})); c.Box(.52, .62, .575, .69, Cell::Flat({250, 212, 120})); c.Stroke(.70, .86, .72, .46, .008, Cell::Flat({30, 22, 28})); for (int k = 0; k < 6; ++k) c.Stroke(.715, .60 - .02 * k, .715 + .16 * std::cos(k * 1.1), .50 - .06 * k, .004, Cell::Flat({30, 22, 28}));
    Name(c, "SOMEBODY HOME", .15, .085, cream); Foot(c, {206, 150, 110}); }
  { Cell c(s, 2, 0, 4, 3); c.Box(-.1, -.1, 1.1, 1.5, Cell::Flat(teal)); // a stair that comes back
    for (int k = 0; k < 9; ++k) c.Box(.12 + .085 * k, .92 - .072 * k, .12 + .085 * (k + 1), .98, Cell::Flat(k & 1 ? cream : Rgb{206, 196, 170}));
    for (int k = 0; k < 9; ++k) c.Box(.12 + .085 * k, .20, .12 + .085 * (k + 1), .20 + .072 * (8 - k) * .55, Cell::Flat(k & 1 ? Rgb{44, 84, 86} : Rgb{52, 94, 96}));
    c.Oval(.80, .26, .012, .02, Cell::Flat(ink)); c.Body(.80, .28, .345, {.012, .020, .012}, ink); Name(c, "DOWN AGAIN", 1.03, .10, cream); Foot(c, cream); }
  { Cell c(s, 3, 0, 4, 3); c.Box(-.1, -.1, 1.1, 1.5, Cell::Flat(cream)); // a hand holds a key
    c.Oval(.5, .52, .36, .36, Cell::Flat(red)); c.Fill(.3, .2, .7, .9, [](double x, double y) { return std::abs(std::hypot(x - .5, y - .38) - .075) - .022; }, Cell::Flat(cream)); c.Stroke(.5, .47, .5, .78, .020, Cell::Flat(cream)); c.Stroke(.5, .76, .58, .76, .016, Cell::Flat(cream)); c.Stroke(.5, .69, .565, .69, .016, Cell::Flat(cream)); Name(c, "NOT YOURS", 1.0, .11, ink); Foot(c, ink); }
  { Cell c(s, 0, 1, 4, 3); c.Box(-.1, -.1, 1.1, 1.5, Sky({232, 196, 128}, {218, 128, 84})); // the sun over fields
    c.Oval(.5, .54, .22, .22, Cell::Flat({246, 232, 196})); c.Fill(0, .5, 1, 1.4, Hill(.66, .05, 6, 1), Cell::Flat({126, 138, 84})); c.Fill(0, .6, 1, 1.4, Hill(.80, .05, 5, 3), Cell::Flat({84, 108, 72})); c.Fill(0, .7, 1, 1.4, Hill(.96, .03, 7, 0), Cell::Flat({52, 76, 60})); for (int k = 0; k < 5; ++k) c.BowStroke({.2 + .1 * k, .30 + .02 * (k % 2)}, {.22 + .1 * k, .27}, {.24 + .1 * k, .30}, .004, Cell::Flat(ink)); }
  { Cell c(s, 1, 1, 4, 3); c.Box(-.1, -.1, 1.1, 1.5, Cell::Flat({74, 98, 98})); // coffee
    c.Oval(.5, .92, .34, .05, Cell::Flat({44, 62, 64})); c.Oval(.5, .90, .30, .042, Cell::Flat(cream)); c.Body(.5, .60, .90, {.21, .205, .18, .10}, {244, 232, 204}, .1); c.Fill(.68, .6, .86, .84, [](double x, double y) { return std::max(std::abs(std::hypot(x - .69, y - .70) - .075) - .016, .69 - x); }, Cell::Flat({226, 214, 186})); c.Oval(.5, .60, .21, .034, Cell::Flat({70, 42, 28})); for (int k = 0; k < 3; ++k) { const double x = .40 + .10 * k; c.BowStroke({x, .54}, {x - .05, .46}, {x, .38}, .009, Cell::Flat({160, 178, 172})); c.BowStroke({x, .38}, {x + .05, .30}, {x, .22}, .009, Cell::Flat({160, 178, 172})); } Name(c, "STAY A LITTLE", 1.06, .09, cream); }
  { Cell c(s, 2, 1, 4, 3); c.Box(-.1, -.1, 1.1, 1.5, Cell::Flat(gold)); // everything must go: circles and squares
    for (int j = 0; j < 5; ++j) for (int i = 0; i < 4; ++i) { const double x = .14 + .24 * i, y = .16 + .24 * j; const Rgb t = (i + j) % 3 == 0 ? red : (i + j) % 3 == 1 ? cream : ink; if ((i * 7 + j * 3) % 4 == 0) c.Oval(x, y, .10, .10, Cell::Flat(t)); else if ((i * 7 + j * 3) % 4 == 1) c.Box(x - .10, y - .10, x + .10, y + .10, Cell::Flat(t)); else if ((i * 7 + j * 3) % 4 == 2) c.Fill(x - .1, y - .1, x + .1, y + .1, [=](double px, double py) { return std::max(py - y - .1, std::abs(px - x) - (py - y + .1) * .5); }, Cell::Flat(t)); else c.Fill(x - .1, y - .1, x + .1, y + .1, [=](double px, double py) { return std::max(std::hypot(px - x + .1, py - y - .1) - .2, std::max(std::abs(px - x), std::abs(py - y)) - .1); }, Cell::Flat(t)); } }
  { Cell c(s, 3, 1, 4, 3); c.Box(-.1, -.1, 1.1, 1.5, Sky(rose, {150, 84, 92})); Figure(c, .5, 1.10, .92, cream, {84, 50, 66}, true); Name(c, "NEW THIS YEAR", 1.16, .075, cream); }
  { Cell c(s, 0, 2, 4, 3); c.Box(-.1, -.1, 1.1, 1.5, Cell::Flat({52, 66, 62})); // a train into a tunnel
    c.Fill(.1, .1, .9, 1.0, [](double x, double y) { return y < .52 ? std::hypot(x - .5, y - .52) - .36 : std::max(std::abs(x - .5) - .36, y - .98); }, Cell::Flat({24, 26, 28})); c.Box(.32, .44, .68, .86, Cell::Flat(red), .05); c.Box(.37, .50, .63, .64, Cell::Flat({246, 222, 150}), .02); c.Oval(.40, .75, .032, .032, Cell::Flat(cream)); c.Oval(.60, .75, .032, .032, Cell::Flat(cream)); for (double e : {-1.0, 1.0}) c.Stroke(.5 + e * .10, .88, .5 + e * .26, .98, .008, Cell::Flat({150, 146, 136})); Name(c, "NO LATER TRAIN", 1.05, .08, cream); Foot(c, gold); }
  { Cell c(s, 1, 2, 4, 3); c.Box(-.1, -.1, 1.1, 1.5, Cell::Flat(cream)); // a plant in a pot
    Plant p{c}; for (int k = 0; k < 11; ++k) { const double q = (k * .618 - std::floor(k * .618)) * 2 - 1, h = .30 + .36 * k / 10.0; p.Stem({.5, .86}, {.5 + q * .05, .86 - h * .7}, {.5 + q * .24, .86 - h}, .006, green); p.Leaf(.5 + q * .24, .86 - h, q * 1.1, .19, .09, {84 + 40.0 * (k % 3), 118 + 20.0 * (k % 2), 78}, q * .2, 5); } c.Body(.5, .84, 1.10, {.17, .165, .15, .13}, {190, 104, 70}); c.Body(.5, .82, .87, {.185, .185}, {204, 116, 80}); }
  { Cell c(s, 2, 2, 4, 3); c.Box(-.1, -.1, 1.1, 1.5, Cell::Flat({216, 202, 172})); // somebody has not come home
    c.Box(.18, .22, .82, .86, Cell::Flat({150, 144, 130})); c.Oval(.5, .92, .22, .24, Cell::Flat({70, 66, 62})); c.Box(.18, .861, .82, 1.2, Cell::Flat({216, 202, 172})); c.Oval(.5, .52, .11, .145, Cell::Flat({176, 166, 148})); c.Fill(.36, .33, .64, .56, [](double x, double y) { return std::max(std::hypot((x - .5) / .125, (y - .50) / .16) * .125 - .125, y - .47 + .03 * std::cos((x - .5) * 14)); }, Cell::Flat({60, 54, 50})); c.Oval(.5, .56, .10, .10, Cell::Flat({176, 166, 148}), .04, .9); // the face is rubbed out
    for (int k = 0; k < 4; ++k) c.Stroke(.20, .96 + .062 * k, .80 - .14 * (k == 3) - .05 * (k & 1), .96 + .062 * k, .008, Cell::Flat({96, 88, 80}));
    c.Stroke(.24, .125, .76, .125, .024, Cell::Flat(ink)); }
  { Cell c(s, 3, 2, 4, 3); c.Box(-.1, -.1, 1.1, 1.5, Cell::Flat({206, 204, 190})); // the plan: ways that lead into each other, and no mark for where one is
    c.Box(.05, .05, .95, .17, Cell::Flat({64, 84, 78})); c.Oval(.12, .11, .035, .035, Cell::Flat(gold)); for (int k = 0; k < 2; ++k) c.Stroke(.20, .09 + .038 * k, .70 - .12 * k, .09 + .038 * k, .007, Cell::Flat({206, 204, 190}));
    static const Rgb lot[] = {{204, 150, 132}, {150, 172, 160}, {214, 190, 130}, {168, 150, 176}, {176, 186, 146}};
    for (int j = 0; j < 9; ++j) for (int i = 0; i < 9; ++i) { const double w = .5 + .45 * Hash2(i, j, 821), h = .5 + .45 * Hash2(i, j, 822), x = .06 + .098 * i, y = .21 + .117 * j; if (std::hypot(x + .05 - .5, y + .05 - .73) < .13) continue; c.Box(x, y, x + .094 * w, y + .108 * h, Cell::Flat(lot[static_cast<int>(Hash2(i, j, 823) * 5) % 5])); }
    c.Fill(.3, .5, .7, .95, [](double x, double y) { return std::abs(std::hypot(x - .5, y - .73) - .115) - .012; }, Cell::Flat({64, 84, 78})); c.Oval(.5, .73, .055, .055, Cell::Flat(gold));
    c.Oval(.72, .47, .030, .030, Cell::Flat({206, 204, 190}), .012); c.Oval(.72, .47, .045, .038, Cell::Flat({226, 224, 214}), .02, .8); } // fingers have worn the place away
  Image i = s.Done(3);
  for (int y = 0; y < i.h; ++y) for (int x = 0; x < i.w; ++x) { const double u = x / 1024.0, v = y / 1024.0, k = (.93 + .12 * (Fbm(u, v, 12, 4, 825) - .5)) * (1 + .05 * Grain(u, v, 1024, 826)), fold = std::abs(v * 3 - std::floor(v * 3) - .5) < .0012 || std::abs(u * 4 - std::floor(u * 4) - .5) < .0012 ? 1.06 : 1; for (int c = 0; c < 3; ++c) { uint8_t& p = i.px[(static_cast<size_t>(y) * i.w + x) * 3 + c]; p = To8(p * k * fold); } }
  return i;
}

Image Water() {
  // still water with a skin of dust: pale, for the colour it is given
  const int S = 512;
  return Make(S, S, false, [&](int px, int py, double& r, double& g, double& b) {
    const double u = static_cast<double>(px) / S, v = static_cast<double>(py) / S;
    const double ring = Fbm(u + .06 * Fbm(u, v, 6, 3, 831), v + .06 * Fbm(u, v, 6, 3, 832), 5, 4, 833);
    double k = .52 + .22 * (ring - .5) + .035 * Smooth(.55, .8, Fbm(u, v, 9, 4, 834));
    k += .10 * Specks(u, v, 60, .05, .18, 835);
    r = 214 * k; g = 226 * k; b = 220 * k;
  });
}

// ------------------------------------------------------------------ sounds
Sound MallMusic() {
  // sixteen easy bars for a vibraphone, an electric piano and a bass, written for this game: pleasant, and gone when one listens
  struct Note { double at; int note; double beats; };
  static const Note tune[] = {
      {0, 78, 1.5}, {1.5, 81, .5}, {2, 85, 1.5}, {3.5, 83, .5}, {4, 81, 2}, {6.5, 78, .5}, {7, 74, 1}, {8, 76, 1.5}, {9.5, 79, .5}, {10, 83, 1}, {11, 81, 1}, {12, 79, 1.5}, {13.5, 76, .5}, {14, 73, 2},
      {16, 78, 1.5}, {17.5, 81, .5}, {18, 86, 1.5}, {19.5, 85, .5}, {20, 81, 2.5}, {23, 80, 1}, {24, 83, 1.5}, {25.5, 81, .5}, {26, 79, 1}, {27, 78, 1}, {28, 76, 3},
      {32, 83, 1}, {33, 83, .5}, {33.5, 81, 1}, {34.5, 79, 1.5}, {36, 81, 1}, {37, 81, .5}, {37.5, 80, 1}, {38.5, 78, 1.5}, {40, 79, 1}, {41, 78, .5}, {41.5, 76, 1}, {42.5, 74, 1.5}, {44, 73, 1}, {45, 76, 1}, {46, 79, 2},
      {48, 78, 1.5}, {49.5, 81, .5}, {50, 85, 1.5}, {51.5, 83, .5}, {52, 86, 2}, {54.5, 83, .5}, {55, 81, 1}, {56, 79, 1}, {57, 76, 1}, {58, 73, 1}, {59, 76, 1}, {60, 74, 3}};
  static const int chord[16][5] = {{38, 61, 64, 66, 69}, {35, 62, 66, 69, 57}, {40, 62, 66, 67, 71}, {33, 61, 64, 67, 71}, {38, 61, 64, 66, 69}, {42, 61, 64, 69, 57}, {43, 62, 66, 69, 71}, {33, 62, 64, 67, 71},
                                   {43, 62, 66, 69, 71}, {42, 61, 64, 69, 57}, {40, 62, 66, 67, 71}, {33, 61, 64, 67, 70}, {38, 61, 64, 66, 69}, {35, 62, 66, 69, 57}, {40, 61, 64, 67, 71}, {38, 59, 62, 66, 69}};
  const int rate = 24000;
  const double beat = 60 / 92.0;
  const size_t n = static_cast<size_t>(std::lround(64 * beat * rate));
  std::vector<double> v(n, 0.0);
  const auto Tone = [&](double at, double len, double hz, double loud, double attack, double hold, std::initializer_list<std::pair<double, double>> partials, double trem) {
    const size_t m = static_cast<size_t>((len + .35) * rate), from = static_cast<size_t>(at * rate);
    for (size_t j = 0; j < m; ++j) {
      const double t = static_cast<double>(j) / rate, edge = std::min(1.0, t / attack) * (t < len ? 1 : std::exp(-(t - len) * 9)) * std::min(1.0, (m - j) / (.03 * rate));
      double x = 0;
      for (const auto& p : partials) if (hz * p.first < 9000) x += p.second * std::sin(2 * kPi * hz * p.first * t) * std::exp(-t * (.6 + .4 * p.first) / hold);
      v[(from + j) % n] += loud * edge * x * (1 - trem + trem * std::sin(2 * kPi * 5.2 * t + 1));
    }
  };
  for (const Note& q : tune) Tone(q.at * beat, q.beats * beat, Hz(q.note), .30, .003, 1.5, {{1, 1}, {4.0, .28}, {10.1, .05}}, .22); // vibraphone
  for (int k = 0; k < 16; ++k) {
    static const double when[] = {0, 1.5, 3};
    for (int h = 0; h < 3; ++h) for (int c = 1; c < 5; ++c) Tone((k * 4 + when[h]) * beat + .009 * c, (h == 1 ? 1.2 : .8) * beat, Hz(chord[k][c]), h ? .060 : .085, .006, .9, {{1, 1}, {2, .35}, {3, .16}, {7, .05}}, .06);
    Tone(k * 4 * beat, 1.3 * beat, Hz(chord[k][0]), .30, .010, .8, {{1, 1}, {2, .30}, {3, .08}}, 0); Tone((k * 4 + 1.5) * beat, .4 * beat, Hz(chord[k][0]), .16, .010, .6, {{1, 1}, {2, .30}}, 0); Tone((k * 4 + 2) * beat, 1.6 * beat, Hz(chord[k][0] + 7), .26, .010, .8, {{1, 1}, {2, .30}, {3, .08}}, 0);
  }
  // a brush on a cymbal
  Whiten w{5501};
  for (int k = 0; k < 128; ++k) { double a = 0; const double loud = k % 4 == 2 ? .10 : k % 2 ? .035 : .055; for (size_t j = 0; j < static_cast<size_t>(rate / 9); ++j) { const double q = w(), t = static_cast<double>(j) / rate; a += .45 * (q - a); v[(static_cast<size_t>(k * .5 * beat * rate) + j) % n] += loud * (q - a) * std::exp(-t * 42) * std::min(1.0, t / .003); } }
  // out of many small loudspeakers in a large hall: no lows, few highs
  std::vector<double> dry = v;
  double lp = 0;
  for (int pass = 0; pass < 2; ++pass) for (size_t i = 0; i < n; ++i) { lp += .030 * (dry[i] - lp); if (pass) v[i] = dry[i] - .75 * lp; }
  Far(v, rate, .42, .30);
  Sound s = Shut(v, rate, .62 / Peak(v));
  s.loop = true;
  return s;
}

Sound MallLoop() {
  // air from many grilles, and far below it the steps that no longer run
  Sound s;
  const int n = s.rate * 8, fade = s.rate;
  Whiten w{977};
  double a = 0, b = 0, c = 0, d = 0;
  std::vector<double> raw(static_cast<size_t>(n + fade));
  for (double& x : raw) { const double q = w(); a += .010 * (q - a); b += .010 * (a - b); c += .11 * (q - c); d += .045 * (c - d); x = 9 * b + .42 * (c - d); }
  std::vector<double> v(static_cast<size_t>(n));
  double sum = 0;
  for (int i = 0; i < n; ++i) {
    double q = raw[static_cast<size_t>(i)];
    if (i < fade) { const double t = static_cast<double>(i) / fade; q = q * std::sqrt(t) + raw[static_cast<size_t>(n + i)] * std::sqrt(1 - t); }
    const double t = static_cast<double>(i) / s.rate;
    v[static_cast<size_t>(i)] = q * (.92 + .08 * std::sin(2 * kPi * .25 * t)) + .020 * std::sin(2 * kPi * 60 * t) + .010 * std::sin(2 * kPi * 120 * t + 1) + .004 * std::sin(2 * kPi * 240 * t);
    sum += v[static_cast<size_t>(i)];
  }
  for (double& x : v) x -= sum / n;
  s = Shut(v, s.rate, .45 / Peak(v));
  s.loop = true;
  return s;
}

Sound MallRuin() {
  // wind through torn roofs, water that finds its way, and two birds that do not mind
  const int rate = 24000;
  const size_t n = static_cast<size_t>(rate) * 16, fade = static_cast<size_t>(rate) * 2;
  Whiten w{31337};
  std::vector<double> raw(n + fade), v(n, 0.0);
  double a = 0, b = 0, c = 0, d = 0;
  for (double& x : raw) { const double q = w(); a += .012 * (q - a); b += .012 * (a - b); c += .20 * (q - c); d += .07 * (c - d); x = 7 * b; const double hiss = c - d; x += .20 * hiss; }
  for (size_t i = 0; i < n; ++i) {
    double q = raw[i];
    if (i < fade) { const double t = static_cast<double>(i) / fade; q = q * std::sqrt(t) + raw[n + i] * std::sqrt(1 - t); }
    const double t = static_cast<double>(i) / n, gust = .55 + .28 * std::sin(2 * kPi * t + .4) + .20 * std::sin(2 * kPi * 3 * t + 2);
    v[i] = q * gust * .55;
  }
  std::vector<double> wet(n, 0.0);
  for (int k = 0; k < 15; ++k) { // drops
    const double at = 16 * (k + .8 * (w() + .5)) / 15, hz = 700 + 1100 * (w() + .5), loud = .10 + .16 * (w() + .5);
    for (size_t j = 0; j < static_cast<size_t>(rate / 7); ++j) { const double t = static_cast<double>(j) / rate; wet[(static_cast<size_t>(at * rate) + j) % n] += loud * std::sin(2 * kPi * hz * (1 + 1.6 * t) * t) * std::exp(-t * 46) * std::min(1.0, t / .002); }
  }
  const auto Call = [&](double at, double f0, double f1, double len, double loud) { double ph = 0; for (size_t j = 0, m = static_cast<size_t>(len * rate); j < m; ++j) { const double t = static_cast<double>(j) / m; ph += (f0 + (f1 - f0) * t + 90 * std::sin(2 * kPi * 26 * t * len)) / rate; wet[(static_cast<size_t>(at * rate) + j) % n] += loud * std::pow(std::sin(kPi * t), .7) * (std::sin(2 * kPi * ph) + .12 * std::sin(4 * kPi * ph)); } };
  for (double at : {2.4, 9.7}) { Call(at, 3100, 2700, .16, .055); Call(at + .24, 2600, 2900, .12, .05); Call(at + .42, 3400, 2500, .26, .055); }
  for (double at : {5.6, 6.1, 13.2, 13.75}) Call(at, 1900, 1500, .30, .06); // the other one, farther off
  Far(wet, rate, .60, .55);
  double mean = 0;
  for (size_t i = 0; i < n; ++i) { v[i] += wet[i]; mean += v[i] / static_cast<double>(n); }
  for (double& x : v) x -= mean;
  Sound s = Shut(v, rate, .55 / Peak(v));
  s.loop = true;
  return s;
}

Sound MallTurn() {
  // every ballast lets go at once, something long goes by underneath, and what still burns strikes again
  const int rate = Sound().rate;
  std::vector<double> v(static_cast<size_t>(rate * 28 / 10), 0.0);
  Knock(v, rate, 0, .9, 210, .06, 1.8, 181);
  Knock(v, rate, .013, .5, 320, .05, .8, 182);
  Whiten w{40404};
  double a = 0, b = 0;
  for (size_t i = 0; i < static_cast<size_t>(1.9 * rate); ++i) { const double t = static_cast<double>(i) / rate / 1.9, f = 2 * kPi * (150 - 90 * std::sin(kPi * t)) / rate; a += f * (w() - .25 * a - b); b += f * a; v[static_cast<size_t>(.08 * rate) + i] += .34 * b * std::pow(std::sin(kPi * t), 1.4); }
  for (int k = 0; k < 5; ++k) Knock(v, rate, 1.42 + .13 * k + .03 * (k % 2), .30 - .03 * k, 1850 + 130 * (k % 3), .03, .15, 183 + static_cast<uint32_t>(k));
  for (size_t i = 0; i < static_cast<size_t>(.7 * rate); ++i) { const double t = static_cast<double>(i) / rate; v[static_cast<size_t>(1.5 * rate) + i] += .06 * std::sin(2 * kPi * 120 * t) * (1 + .5 * std::sin(2 * kPi * 360 * t)) * std::sin(kPi * t / .7); }
  double under = 0;
  for (double& x : v) { under += .003 * (x - under); x -= under; }
  return InHall(v, rate, .7, .46);
}

Sound MallHandle() {
  // the lever goes over, and rods run through the walls, farther and farther
  const int rate = Sound().rate;
  std::vector<double> v(static_cast<size_t>(rate * 23 / 10), 0.0);
  Knock(v, rate, 0, .8, 420, .05, 1.3, 191);
  Knock(v, rate, .21, 1.0, 260, .09, 1.6, 192);
  for (int k = 0; k < 8; ++k) Knock(v, rate, .40 + .105 * k + .006 * k * k, .46 * std::pow(.80, k), 520 - 34 * k, .05, .8, 193 + static_cast<uint32_t>(k));
  double under = 0;
  for (double& x : v) { under += .004 * (x - under); x -= under; }
  return InHall(v, rate, .8, .44);
}

Sound MallStuck() {
  // rust: a dry creak, and nothing gives
  const int rate = Sound().rate;
  std::vector<double> v(static_cast<size_t>(rate * 9 / 10), 0.0);
  Knock(v, rate, 0, .8, 190, .035, 1.7, 201);
  Whiten w{7719};
  double a = 0, b = 0;
  for (size_t i = 0; i < static_cast<size_t>(.34 * rate); ++i) { const double t = static_cast<double>(i) / rate, p = t / .34, f = 2 * kPi * (780 + 240 * p) / rate, grip = std::pow(.5 + .5 * std::sin(2 * kPi * 46 * t), 4); a += f * (w() * grip - .12 * a - b); b += f * a; v[static_cast<size_t>(.03 * rate) + i] += .24 * a * std::sin(kPi * p); }
  Knock(v, rate, .37, .6, 170, .035, 1.5, 202);
  double under = 0;
  for (double& x : v) { under += .004 * (x - under); x -= under; }
  return InHall(v, rate, .6, .44);
}

Sound MallBolt() {
  // a long bolt comes up out of the floor
  const int rate = Sound().rate;
  std::vector<double> v(static_cast<size_t>(rate * 17 / 10), 0.0);
  Knock(v, rate, 0, .7, 340, .05, 1.2, 211);
  Whiten w{8842};
  double a = 0, b = 0;
  for (size_t i = 0; i < static_cast<size_t>(.42 * rate); ++i) { const double t = static_cast<double>(i) / rate, p = t / .42, f = 2 * kPi * (430 + 330 * p) / rate; a += f * (w() * (.4 + .6 * std::pow(.5 + .5 * std::sin(2 * kPi * 31 * t), 2)) - .10 * a - b); b += f * a; v[static_cast<size_t>(.02 * rate) + i] += .17 * a * std::sin(kPi * p); }
  Knock(v, rate, .44, 1.0, 620, .20, 1.1, 212);
  double under = 0;
  for (double& x : v) { under += .004 * (x - under); x -= under; }
  return InHall(v, rate, .9, .42);
}

Sound MallGate() {
  // two leaves of iron that open once
  const int rate = Sound().rate;
  std::vector<double> v(static_cast<size_t>(rate * 34 / 10), 0.0);
  Knock(v, rate, 0, .8, 300, .10, 1.5, 221);
  Whiten w{60221};
  for (int leaf = 0; leaf < 2; ++leaf) {
    double a = 0, b = 0;
    const double from = .12 + .20 * leaf, len = 1.9;
    for (size_t i = 0; i < static_cast<size_t>(len * rate); ++i) { const double t = static_cast<double>(i) / rate, p = t / len, f = 2 * kPi * (leaf ? 300 : 380) * (1 + .5 * std::sin(2.6 * p + leaf) + .04 * std::sin(2 * kPi * 9 * t)) / rate; a += f * (w() * std::pow(.5 + .5 * std::sin(2 * kPi * (17 - 8 * p) * t), 3) - .08 * a - b); b += f * a; v[static_cast<size_t>(from * rate) + i] += .15 * a * std::sin(kPi * p) * (1 - .3 * p); }
  }
  Knock(v, rate, 2.10, .8, 180, .16, 1.7, 222);
  Knock(v, rate, 2.33, .6, 195, .16, 1.3, 223);
  double under = 0;
  for (double& x : v) { under += .004 * (x - under); x -= under; }
  return InHall(v, rate, .9, .40);
}

} // namespace yrart
