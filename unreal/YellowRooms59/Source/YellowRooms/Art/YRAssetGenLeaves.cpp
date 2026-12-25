// What grows: sprays of leaves, needles and bare twigs for trees and hedges, and the plants that stand and hang indoors.
// Every leaf is a thing in space, with a way it grows, an upper side, a fold along its midrib and a tip that hangs; what is
// painted is how it looks from before the sheet, the furthest first. So leaves turn away, overlap, show their undersides and
// keep the light off one another, and the sheet knows how each of them faces. All of it original.
#include "YRAssetGenSheet.h"

namespace yrart {

using namespace parts;

namespace {

/** Across, down the picture and towards the eye. A cell of the sheet is 1 wide. */
struct P3 { double x = 0, y = 0, z = 0; };
P3 operator+(P3 a, P3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
P3 operator-(P3 a, P3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
P3 operator*(P3 a, double k) { return {a.x * k, a.y * k, a.z * k}; }
double Dot(P3 a, P3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
P3 Cross(P3 a, P3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
P3 Unit(P3 a) { const double l = std::sqrt(Dot(a, a)); return l > 1e-12 ? a * (1 / l) : P3{0, 0, 1}; }
P3 Mid(P3 a, P3 b, double t) { return a + (b - a) * t; }
/** `d` turned by `a` in the plane of the sheet, clockwise as one sees it. */
P3 Swing(P3 d, double a) { const double c = std::cos(a), s = std::sin(a); return {d.x * c - d.y * s, d.x * s + d.y * c, d.z}; }

/** One number after another. Never two draws in one expression: compilers differ in which they take first. */
struct Dice {
  uint32_t st;
  explicit Dice(uint32_t seed) : st(seed * 2654435761u + 1013904223u) {}
  double operator()() { st ^= st << 13; st ^= st >> 17; st ^= st << 5; return (st >> 4) / 268435456.0; }
  double In(double a, double b) { const double t = (*this)(); return a + (b - a) * t; }
  double Bell() { const double a = (*this)(), b = (*this)(), c = (*this)(); return (a + b + c) * 2 - 3; } // about 0, mostly within 1
};

// ------------------------------------------------------------------ the sheet
/** What a brush leaves on a texel. */
struct Dab { Rgb c{0, 0, 0}; double nx = 0, ny = 0, open = 1, rough = .6, thin = 0; };

struct Canvas {
  int w, h, cols, rows;
  bool full;               // also how everything faces, not only its colour
  std::vector<float> px;   // r, g, b, cover
  std::vector<float> lay;  // across, down, open, rough, thin
  int x0 = 0, y0 = 0, xe = 0, ye = 0;
  double k = 1;            // texels for 1
  Canvas(int w_, int h_, int cols_, int rows_, bool full_, Rgb ground) : w(w_), h(h_), cols(cols_), rows(rows_), full(full_), px(static_cast<size_t>(w_) * h_ * 4) {
    for (size_t i = 0; i < px.size(); i += 4) { px[i] = static_cast<float>(ground.r); px[i + 1] = static_cast<float>(ground.g); px[i + 2] = static_cast<float>(ground.b); }
    if (!full) return;
    lay.resize(static_cast<size_t>(w) * h * 5);
    for (size_t i = 0; i < lay.size(); i += 5) { lay[i + 2] = 1; lay[i + 3] = .6f; lay[i + 4] = 1; }
  }
  void Enter(int cell) { const int cw = w / cols, ch = h / rows; x0 = cell % cols * cw; y0 = cell / cols * ch; xe = x0 + cw; ye = y0 + ch; k = cw; }
  /** A cell half as wide as it is high, twice as many of them to a row: 1 is its height then, and its middle at .25. */
  void EnterTall(int cell) { const int cw = w / cols / 2, ch = h / rows; x0 = cell % (cols * 2) * cw; y0 = cell / (cols * 2) * ch; xe = x0 + cw; ye = y0 + ch; k = ch; }
  /** `fn(x, y, dab)` gives how much of the texel is covered, in cells. */
  template <class F> void Paint(double ax, double ay, double bx, double by, const F& fn) {
    const int xa = std::max(x0, x0 + static_cast<int>(std::floor(ax * k)) - 1), xb = std::min(xe - 1, x0 + static_cast<int>(std::ceil(bx * k)) + 1);
    const int ya = std::max(y0, y0 + static_cast<int>(std::floor(ay * k)) - 1), yb = std::min(ye - 1, y0 + static_cast<int>(std::ceil(by * k)) + 1);
    for (int y = ya; y <= yb; ++y) for (int x = xa; x <= xb; ++x) {
      Dab d;
      const double a = std::min(1.0, fn((x - x0 + .5) / k, (y - y0 + .5) / k, d));
      if (a <= 0) continue;
      const float s = static_cast<float>(a);
      const size_t at = static_cast<size_t>(y) * w + x;
      float* p = &px[at * 4];
      p[0] += (static_cast<float>(d.c.r) - p[0]) * s; p[1] += (static_cast<float>(d.c.g) - p[1]) * s; p[2] += (static_cast<float>(d.c.b) - p[2]) * s; p[3] += (1 - p[3]) * s;
      if (!full) continue;
      float* q = &lay[at * 5];
      const double all[5] = {d.nx, d.ny, d.open, d.rough, d.thin};
      for (int i = 0; i < 5; ++i) q[i] += (static_cast<float>(all[i]) - q[i]) * s;
    }
  }
  /** Keeps the light off what is there already. */
  template <class F> void Shade(double ax, double ay, double bx, double by, const F& fn) {
    const int xa = std::max(x0, x0 + static_cast<int>(std::floor(ax * k))), xb = std::min(xe - 1, x0 + static_cast<int>(std::ceil(bx * k)));
    const int ya = std::max(y0, y0 + static_cast<int>(std::floor(ay * k))), yb = std::min(ye - 1, y0 + static_cast<int>(std::ceil(by * k)));
    for (int y = ya; y <= yb; ++y) for (int x = xa; x <= xb; ++x) {
      const size_t at = static_cast<size_t>(y) * w + x;
      if (px[at * 4 + 3] <= 0) continue;
      const float a = static_cast<float>(fn((x - x0 + .5) / k, (y - y0 + .5) / k));
      if (a <= 0) continue;
      for (int i = 0; i < 3; ++i) px[at * 4 + i] *= 1 - .62f * a;
      if (full) lay[at * 5 + 2] *= 1 - .75f * a;
    }
  }
  Image Done() const {
    Image i;
    i.w = w; i.h = h; i.channels = 4;
    const size_t n = static_cast<size_t>(w) * h;
    i.px.resize(n * 4);
    for (size_t t = 0; t < n; ++t) for (int c = 0; c < 4; ++c) i.px[t * 4 + c] = To8(px[t * 4 + c] * (c == 3 ? 255 : 1) + .5);
    if (!full) return i;
    i.nrm.resize(n * 3); i.lie.resize(n * 3);
    for (size_t t = 0; t < n; ++t) {
      const float* q = &lay[t * 5];
      const double x = q[0], y = q[1], s = std::max(1.0, std::hypot(x, y) / .92), z = std::sqrt(std::max(0.0, 1 - (x * x + y * y) / (s * s)));
      i.nrm[t * 3] = To8(127.5 + 127.5 * x / s + .5); i.nrm[t * 3 + 1] = To8(127.5 + 127.5 * y / s + .5); i.nrm[t * 3 + 2] = To8(127.5 + 127.5 * z + .5);
      i.lie[t * 3] = To8(255 * q[2] + .5); i.lie[t * 3 + 1] = To8(255 * q[3] + .5); i.lie[t * 3 + 2] = To8(255 * q[4] + .5);
    }
    return i;
  }
};

// ------------------------------------------------------------------ leaves and twigs
enum class Form { Oval, Broad, Maple, Ivy, Lance, Blade, Needle, Pinna, Oak };

struct Leaf {
  P3 foot, d, n;            // its way from its foot, and which way its upper side faces
  double l = .08, half = .02; // how long, and half how wide
  double droop = 0;         // how far its tip hangs below the plane its foot starts in, in lengths
  double fold = .2;         // how far its halves are folded up along the midrib, radians
  Form form = Form::Oval;
  Rgb tone{160, 176, 104};
  double age = 0;           // 0 green and whole, 1 dry
  double gloss = .5;        // its roughness
  uint32_t seed = 0;
  double dim = 1;           // of the light, how much gets as far in as this
};
struct Twig { P3 a, b; double r0 = .003, r1 = .002; Rgb tone{104, 88, 66}; double dim = 1; };

/** From the outline of a leaf 1 long and `half` to each side, below 0 inside: u along it, w off its midrib. */
double Oval(double u, double w, double half, double belly, double tip) {
  if (u <= 0 || u >= 1) return std::max({.004, -u, u - 1}) + w;
  return w - half * std::pow(std::sin(kPi * std::pow(u, belly)), tip);
}
double Lobe(double u, double w, double turn, double l, double half) {
  const double c = std::cos(turn), s = std::sin(turn), a = (u * c + w * s) / l, b = std::abs(-u * s + w * c) / l;
  return Oval(a, b, half / l, .74, .92) * l;
}
double Outline(const Leaf& q, double u, double w) {
  const double half = q.half / q.l;
  switch (q.form) {
    case Form::Oval: { // elm, beech, hornbeam: a pointed oval with teeth that look forward
      const double t = u * 15 + .3 * q.seed, tooth = 1 - (t - std::floor(t));
      return Oval(u, w, half * (1 - .085 * tooth), .80, .86);
    }
    case Form::Broad: return Oval(u, w, half * (1 + .025 * std::sin(u * 23 + q.seed)), .72, .74);
    case Form::Maple: {
      const double t = (u + .8 * w) * 13, tooth = .022 * (t - std::floor(t));
      return std::min({Lobe(u, w, 0, 1, .185), Lobe(u, w, .84, .86, .150), Lobe(u, w, 1.78, .52, .110), std::hypot(u - .22, w) - .24}) + tooth;
    }
    case Form::Oak: {
      const double wave = std::cos(u * 2 * kPi * 3.6 + .4);
      return Oval(u, w, half * (.78 + .24 * wave), 1.20, .62);
    }
    case Form::Ivy: return std::min({Lobe(u, w, 0, 1, .22), Lobe(u, w, 1.02, .74, .185), Lobe(u, w, 2.05, .42, .15), std::hypot(u - .20, w) - .27});
    case Form::Lance: return Oval(u, w, half, .66, .80);
    case Form::Blade: return u <= 0 || u >= 1 ? std::max({.002, -u, u - 1}) + w : w - half * std::pow(1 - u, .55) * (.70 + .30 * Smooth(0, .12, u));
    case Form::Needle: return u <= 0 || u >= 1 ? std::max({.002, -u, u - 1}) + w : w - half * Smooth(1, .86, u);
    case Form::Pinna: { // of a fern: a row of leaflets of its own
      const double t = u * 13 + .2, f = t - std::floor(t);
      return Oval(u, w, half * (.50 + .50 * std::sqrt(std::max(0.0, 1 - 4 * (f - .5) * (f - .5)))), .45, .60);
    }
  }
  return 1;
}

struct Sprig {
  struct Bit { double z; uint32_t at; bool twig; };
  std::vector<Bit> order;
  std::vector<Leaf> leaves;
  std::vector<Twig> twigs;
  double top = .022, foot = 1.02, mid = .5; // how far up and down things may reach, and where the middle of the cell is
  bool Fits(P3 q) const { return std::abs(q.x - mid) < mid - .022 && q.y > top && q.y < foot; }
  void Add(const Leaf& q) {
    if (!Fits(q.foot) || !Fits(q.foot + (q.d - q.n * q.droop) * q.l)) return;
    order.push_back({q.foot.z + (q.d.z - q.droop * q.n.z) * q.l * .5, static_cast<uint32_t>(leaves.size()), false});
    leaves.push_back(q);
  }
  void Add(const Twig& q) {
    if (!Fits(q.b)) return;
    order.push_back({(q.a.z + q.b.z) / 2, static_cast<uint32_t>(twigs.size()), true});
    twigs.push_back(q);
  }

  static void PaintLeaf(Canvas& c, const Leaf& q, double cast) {
    const P3 s = Cross(q.n, q.d);
    const double wide = q.half * (q.form == Form::Maple || q.form == Form::Ivy ? 1.9 : 1.15);
    double ax = 9, ay = 9, bx = -9, by = -9;
    for (int i = 0; i <= 4; ++i) for (double e : {-1.0, 1.0}) {
      const double u = -.35 * (q.form == Form::Maple || q.form == Form::Ivy) + i / 4.0 * (1 + .35 * (q.form == Form::Maple || q.form == Form::Ivy)), w = wide * (i == 0 || i == 4 ? .5 : 1);
      const P3 p = q.foot + (q.d * u - q.n * (q.droop * u * u)) * q.l + s * (e * w * std::cos(q.fold)) + q.n * (w * std::sin(q.fold));
      ax = std::min(ax, p.x); ay = std::min(ay, p.y); bx = std::max(bx, p.x); by = std::max(by, p.y);
    }
    if (cast > 0) { // it keeps the light off what lies behind it
      const P3 tip = q.foot + (q.d - q.n * q.droop) * q.l, m = Mid(q.foot, tip, .5);
      const double r = std::max(q.half * .85, .35 * std::hypot(tip.x - m.x, tip.y - m.y)), soft = r * .9, dx = .16 * r, dy = .42 * r;
      c.Shade(std::min(q.foot.x, tip.x) - r - soft, std::min(q.foot.y, tip.y) - r - soft, std::max(q.foot.x, tip.x) + r + soft + dx, std::max(q.foot.y, tip.y) + r + soft + dy, [&](double x, double y) {
        return .52 * cast * (1 - Smooth(q.half * .25, q.half * .80 + soft, Segment(x - dx, y - dy, q.foot.x, q.foot.y, tip.x, tip.y)));
      });
    }
    const double ground = 1 / c.k, e = 1 / (q.l * c.k);
    const double ux = q.l * q.d.x, uy = q.l * q.d.y, vx = -q.l * q.droop * q.n.x, vy = -q.l * q.droop * q.n.y;
    c.Paint(ax - ground, ay - ground, bx + ground, by + ground, [&](double x, double y, Dab& out) {
      const double rx = x - q.foot.x, ry = y - q.foot.y;
      double best = 0, high = -9;
      for (double side : {1.0, -1.0}) {
        const P3 k = s * (side * std::cos(q.fold)) + q.n * std::sin(q.fold);
        const double kk = k.x * k.x + k.y * k.y;
        if (kk < 1e-4) continue;
        const double a2 = vx * k.y - vy * k.x, a1 = ux * k.y - uy * k.x, a0 = -(rx * k.y - ry * k.x);
        double u = 0;
        if (std::abs(a2) < 1e-9) { if (std::abs(a1) < 1e-9) continue; u = -a0 / a1; }
        else { const double disc = a1 * a1 - 4 * a2 * a0; if (disc < 0) continue; const double den = a1 + (a1 < 0 ? -1 : 1) * std::sqrt(disc); if (std::abs(den) < 1e-12) continue; u = -2 * a0 / den; }
        if (u < -.6 || u > 1.3) continue;
        const double w = ((rx - ux * u - vx * u * u) * k.x + (ry - uy * u - vy * u * u) * k.y) / kk / q.l;
        if (w < -.5 * e) continue;
        const double o = Outline(q, u, std::max(0.0, w)), lean = std::sqrt(kk);
        double a = std::min(1.0, std::max(0.0, .5 - o * std::max(.25, lean) / e));
        if (w < 0) a *= 1 + w / (.5 * e) * .5; // where the halves meet
        if (a <= 0) continue;
        const double z = (q.d.z * u - q.n.z * q.droop * u * u) * q.l + k.z * w * q.l;
        if (z < high) continue;
        // what one sees here
        const P3 tu = q.d - q.n * (2 * q.droop * u);
        P3 n = Unit(Cross(tu, k) * side);
        if (Dot(n, q.n) < 0) n = n * -1;
        const bool under = n.z < 0;
        if (under) n = n * -1;
        const double half = q.half / q.l, t = std::min(1.2, w / half), rim = std::min(1.0, -o / half);
        double tone = 1, vein = 0, thin = 1;
        P3 bump{0, 0, 0};
        if (q.form == Form::Oval || q.form == Form::Broad || q.form == Form::Oak) {
          const double f = (u - .62 * w) * (q.form == Form::Broad ? 9 : 11), g = f - std::floor(f) - .5; // side veins run forward
          vein = std::max(1 - Smooth(.02, .11 + .10 * (1 - t), std::abs(g)), 0.0) * (1 - Smooth(.80, 1.0, t)) * Smooth(.03, .12, u);
          bump = tu * (.24 * std::sin(2 * kPi * g) * (1 - .5 * t));
        } else if (q.form == Form::Maple || q.form == Form::Ivy) {
          double least = 9;
          for (double turn : {.0, q.form == Form::Maple ? .84 : 1.02, q.form == Form::Maple ? 1.78 : 2.05}) if (u * std::cos(turn) + w * std::sin(turn) > 0) least = std::min(least, std::abs(-u * std::sin(turn) + w * std::cos(turn)));
          vein = 1 - Smooth(.006, .020, least);
        }
        const double midrib = 1 - Smooth(.010, .032, w);
        tone += (under ? -.05 : .10) * vein + .12 * midrib - .07 * t * t;
        tone *= .88 + .20 * TileNoise(u * 7 + 32, side * w * 9 + 32, 64, q.seed) + .06 * (u - .3);
        thin = (1 - .55 * std::max(vein * .8, midrib)) * (.80 + .20 * t);
        Rgb col = q.tone;
        if (under) { const double grey = (col.r + col.g + col.b) / 3; col = {col.r * .66 + grey * .46, col.g * .66 + grey * .46, col.b * .62 + grey * .44}; }
        if (q.age > 0) { // it dries from its rim inwards, in blotches
          const double blotch = 1.5 * (TileNoise(u * 6 + 32, side * w * 9 + 32, 64, q.seed + 5) - .5);
          const double dry = Smooth(1 - q.age * 1.5, 1.35 - q.age * 1.5, 1 - rim + .35 * blotch);
          col = Mix(col, Mix({190, 158, 78}, {128, 88, 50}, Smooth(.3, 1, q.age + .4 * blotch)), dry);
        }
        if (q.seed % 11 == 3 && q.form != Form::Needle && q.form != Form::Blade && q.form != Form::Pinna) { // something has eaten of it
          double hole = 9;
          for (int i = 0; i < 3; ++i) { const double hu = .25 + .55 * Hash2(i, 1, q.seed + 9), hw = half * .75 * Hash2(i, 2, q.seed + 9); hole = std::min(hole, std::hypot(u - hu, w - hw) - .022 - .030 * Hash2(i, 3, q.seed + 9)); }
          if (side > 0) { a *= Smooth(-.5 * e, .5 * e, hole); col = Mix({120, 92, 56}, col, Smooth(.0, .022, hole)); }
        }
        if (a <= 0) continue;
        const P3 face = Unit(n + bump * (under ? -1 : 1));
        const double k2 = tone * q.dim;
        out.c = {col.r * k2, col.g * k2, col.b * k2};
        out.nx = face.x; out.ny = face.y;
        out.open = std::min(1.0, .55 + .45 * q.dim);
        out.rough = std::min(.95, (under ? .74 : q.gloss) + .30 * q.age + .06 * t);
        out.thin = thin;
        best = a; high = z;
      }
      return best;
    });
  }
  static void PaintTwig(Canvas& c, const Twig& q, uint32_t seed) {
    const double r = std::max(q.r0, q.r1), dx = q.b.x - q.a.x, dy = q.b.y - q.a.y, ll = std::max(1e-12, dx * dx + dy * dy), l = std::sqrt(ll), m = 1 / c.k;
    c.Shade(std::min(q.a.x, q.b.x) - 3 * r, std::min(q.a.y, q.b.y) - 3 * r, std::max(q.a.x, q.b.x) + 4 * r, std::max(q.a.y, q.b.y) + 5 * r, [&](double x, double y) {
      return .40 * (1 - Smooth(r * .6, r * 3, Segment(x - r * .6, y - r * 1.4, q.a.x, q.a.y, q.b.x, q.b.y)));
    });
    c.Paint(std::min(q.a.x, q.b.x) - r - m, std::min(q.a.y, q.b.y) - r - m, std::max(q.a.x, q.b.x) + r + m, std::max(q.a.y, q.b.y) + r + m, [&](double x, double y, Dab& out) {
      const double t = std::min(1.0, std::max(0.0, ((x - q.a.x) * dx + (y - q.a.y) * dy) / ll)), own = q.r0 + (q.r1 - q.r0) * t;
      const double px = x - q.a.x - dx * t, py = y - q.a.y - dy * t, d = std::hypot(px, py), across = ((x - q.a.x) * dy - (y - q.a.y) * dx) / l / std::max(own, 1e-6);
      const double a = std::min(1.0, std::max(0.0, .5 + (own - d) / m)) * std::min(1.0, .35 + .65 * 2 * own / m);
      if (a <= 0) return 0.0;
      const double k = (.70 + .42 * TileNoise(t * l * 150 + 8, across * 1.6 + 8, 64, seed)) * q.dim, e = std::min(.92, std::max(-.92, across));
      out.c = {q.tone.r * k, q.tone.g * k, q.tone.b * k};
      out.nx = e * dy / l; out.ny = -e * dx / l;
      out.rough = .86;
      return a;
    });
  }
  /** The furthest first. */
  void Paint(Canvas& c, double cast = 1) {
    std::stable_sort(order.begin(), order.end(), [](const Bit& a, const Bit& b) { return a.z < b.z; });
    for (const Bit& b : order) if (b.twig) PaintTwig(c, twigs[b.at], b.at); else PaintLeaf(c, leaves[b.at], cast);
    order.clear(); leaves.clear(); twigs.clear();
  }
};

/** An upper side that faces more or less `to`, square to the way `d` a leaf grows. */
P3 Facing(P3 d, P3 to, double across, double along) {
  const P3 s = Unit(Cross(to, d)), n = Unit(to + s * across + Unit(d) * along);
  return Unit(n - d * Dot(n, d));
}
/** A twig that bends: `each(t, at, way)` at `n` places along it, the first a step from its foot. Returns its tip. */
template <class F> P3 Grow(Sprig& s, Dice& r, P3 at, P3 way, double l, double bend, double sag, double r0, double r1, int steps, Rgb tone, double dim, int n, const F& each) {
  const double step = l / steps;
  double next = 1.0 / (n + .5), gone = 0;
  for (int i = 0; i < steps; ++i) {
    const double zig = r.In(-.10, .10);
    way = Unit(Swing(way, bend / steps + zig) + P3{0, sag / steps, 0});
    const P3 to = at + way * step;
    const double t0 = static_cast<double>(i) / steps, t1 = (i + 1.0) / steps;
    s.Add(Twig{at, to, r0 + (r1 - r0) * t0, r0 + (r1 - r0) * t1, tone, dim});
    while (n > 0 && next <= t1 + 1e-9 && next < 1) { each(next, Mid(at, to, (next - gone) / (t1 - t0)), way); next += 1.0 / (n + .5); }
    gone = t1;
    at = to;
  }
  return at;
}

using Tones = std::function<Rgb(Dice&)>;
/** The green of a tree in summer, no two leaves alike: a few pale and new, a few old and dark. */
Rgb Summer(Dice& r) {
  const double t = r(), l = r.In(.80, 1.16), luck = r();
  if (luck < .05) return {206 * l, 200 * l, 118 * l};
  return {(146 + 44 * t) * l, (170 + 26 * t) * l, (96 + 24 * t) * l};
}

/** Leaves on a twig, left and right in turn, and one at its tip. */
void Leafed(Sprig& s, Dice& r, P3 at, P3 way, double l, double bend, double sag, double thick, Rgb bark, double dim, double size, double apart, double wide, Form form, double share, const Tones& tones) {
  int side = r() < .5 ? 1 : -1;
  const int n = std::max(1, static_cast<int>(l / apart));
  const auto One = [&](P3 q, P3 w, double angle, double big) {
    const double keep = r();
    if (keep > share) return;
    Leaf f;
    const double lift = r.Bell() * .34, a = r.Bell() * .16;
    f.d = Unit(Swing(w, angle + a) + P3{0, 0, lift});
    const double ta = r.Bell() * .62, tb = r.Bell() * .38;
    f.n = Facing(f.d, {0, -.12, 1}, ta, tb);
    const double stem = r.In(.05, .13) * size;
    f.foot = q + f.d * stem;
    f.foot.z += r.In(-.004, .010);
    f.l = size * big * r.In(.84, 1.16);
    f.half = f.l * wide * r.In(.90, 1.10);
    f.droop = r.In(-.04, .30);
    f.fold = r.In(.08, .46);
    f.form = form;
    f.tone = tones(r);
    const double old = r();
    f.age = old < .07 ? .3 + 4 * old : 0;
    const double shine = r();
    f.gloss = .46 + .12 * shine;
    f.seed = r.st >> 8;
    f.dim = dim;
    s.Add(f);
  };
  P3 last = way;
  const P3 tip = Grow(s, r, at, way, l, bend, sag, thick, thick * .4, std::max(4, n), bark, dim, n, [&](double t, P3 q, P3 w) {
    side = -side;
    One(q, w, side * (1.02 - .42 * t), .72 + .34 * std::sin(kPi * std::min(1.0, .18 + .74 * t)));
    last = w;
  });
  One(tip, last, 0, .82);
}

const Rgb kTwigBark{112, 96, 74};

/** A spray as elms and beeches make it: flat, its twigs left and right in turn. */
void Spray(Sprig& s, Dice& r, P3 foot, double lean, double l, double z, double dim, double share, double size) {
  const double sway = r.In(-.30, .30);
  int side = r() < .5 ? 1 : -1;
  Grow(s, r, foot + P3{0, 0, z}, Unit({std::sin(lean), -std::cos(lean), 0}), l, sway, 0, .0062, .0022, 15, kTwigBark, dim, 13, [&](double t, P3 q, P3 w) {
    side = -side;
    const double wide = .43 * std::pow(std::sin(kPi * (.24 + .68 * t)), .8), angle = side * r.In(.86, 1.12) * (1 - .30 * t), slant = r.In(-.16, .16), out = wide * r.In(.80, 1.10);
    Leafed(s, r, q, Unit(Swing(w, angle) + P3{0, 0, slant}), out, -side * r.In(.10, .42), .05, .0030, kTwigBark, dim, size, size * .54, .285, Form::Oval, share, Summer);
  });
}

/** Larger leaves with lobes, on long stalks, two and two. */
void Lobed(Sprig& s, Dice& r, P3 foot, double lean, double z, double dim) {
  const auto Pair = [&](P3 q, P3 w, double big, double spread) {
    for (double e : {-1.0, 1.0}) {
      const double angle = e * (spread + .22 * r.Bell()), lift = r.Bell() * .30, stalk = r.In(.030, .062) * big;
      const P3 out = Unit(Swing(w, angle) + P3{0, 0, lift}), at = q + out * stalk;
      s.Add(Twig{q, at, .0016, .0012, {150, 118, 78}, dim});
      Leaf f;
      f.d = Unit(out + P3{0, .22, 0});
      const double ta = r.Bell() * .55, tb = r.Bell() * .42;
      f.n = Facing(f.d, {0, -.15, 1}, ta, tb);
      f.foot = at + P3{0, 0, r.In(-.006, .012)};
      f.l = .112 * big * r.In(.82, 1.14);
      f.half = f.l * .5;
      f.droop = r.In(.02, .36);
      f.fold = r.In(.05, .34);
      f.form = Form::Maple;
      f.tone = Summer(r);
      const double old = r();
      f.age = old < .10 ? .25 + 3 * old : 0;
      f.seed = r.st >> 8;
      f.dim = dim;
      s.Add(f);
    }
  };
  const double sway = r.In(-.25, .25);
  int k = 0;
  Grow(s, r, foot + P3{0, 0, z}, Unit({std::sin(lean), -std::cos(lean), 0}), .84, sway, 0, .0066, .0026, 14, {124, 100, 80}, dim, 8, [&](double t, P3 q, P3 w) {
    Pair(q, w, .74 + .30 * std::sin(kPi * std::min(1.0, .15 + .8 * t)), 1.05);
    if (++k > 6) return;
    for (double e : {-1.0, 1.0}) {
      const double l = .30 * std::pow(std::sin(kPi * (.30 + .62 * t)), .8) * r.In(.75, 1.1), slant = r.In(-.16, .16);
      const P3 tip = Grow(s, r, q, Unit(Swing(w, e * r.In(.78, 1.02)) + P3{0, 0, slant}), l, -e * .25, .03, .0032, .0016, 6, {124, 100, 80}, dim, 3, [&](double, P3 p, P3 v) { Pair(p, v, .92, .98); });
      Pair(tip, Unit(tip - q), .80, .42);
    }
  });
}

/** A fir's: twigs left and right like a comb, needles on both sides of every one. */
void Needled(Sprig& s, Dice& r, P3 foot, double lean, double z, double dim) {
  const auto Needles = [&](P3 at, P3 way, double l, double thick, double size) {
    const int n = static_cast<int>(l / .0050);
    const Rgb wood{116, 90, 62};
    Grow(s, r, at, way, l, 0, .05, thick, thick * .5, std::max(3, static_cast<int>(l / .04)), wood, dim, n, [&](double t, P3 q, P3 w) {
      for (double e : {-1.0, 1.0}) {
        Leaf f;
        const double a = e * (1.08 - .30 * t + .16 * r.Bell()), lift = .28 + .26 * r.Bell(), roll = .4 * r.Bell();
        f.d = Unit(Swing(w, a) + P3{0, 0, lift});
        f.n = Facing(f.d, {0, 0, 1}, roll, 0);
        f.foot = q;
        f.l = size * r.In(.80, 1.12) * (1 - .45 * Smooth(.80, 1, t));
        f.half = .00155;
        f.droop = r.In(-.10, .12);
        f.fold = 0;
        f.form = Form::Needle;
        const double t2 = r(), k = r.In(.70, 1.18);
        f.tone = {(120 + 30 * t2) * k, (150 + 20 * t2) * k, (104 + 6 * t2) * k};
        f.gloss = .52;
        f.dim = dim * (.72 + .28 * t);
        f.seed = 1;
        s.Add(f);
      }
    });
  };
  int side = 1;
  const double sway = r.In(-.12, .12);
  const P3 way0 = Unit({std::sin(lean), -std::cos(lean), 0});
  Needles(foot + P3{0, 0, z + .004}, way0, .90, .0050, .026);
  Grow(s, r, foot + P3{0, 0, z}, way0, .88, sway, 0, .0056, .0024, 14, {110, 86, 60}, dim, 21, [&](double t, P3 q, P3 w) {
    side = -side;
    const double l = .40 * std::pow(1 - t, .62) * r.In(.84, 1.08) * Smooth(-.10, .16, t) + .035, a = side * r.In(.86, 1.04), slant = r.In(-.10, .10);
    const P3 d = Unit(Swing(w, a) + P3{0, 0, slant});
    Needles(q, d, l, .0026, .028);
    if (l > .16) for (double e : {-1.0, 1.0}) { const double at = r.In(.34, .60); Needles(q + d * (l * at), Unit(Swing(d, e * .72) + P3{0, 0, slant}), l * r.In(.26, .42), .0018, .025); }
  });
}

/** Nothing but wood: a twig that forks, and its twigs fork again. */
void Bare(Sprig& s, Dice& r, P3 at, P3 way, double l, double thick, int left, double dim) {
  const Rgb wood{118, 104, 84};
  int side = r() < .5 ? 1 : -1;
  const double bend = r.In(-.35, .35);
  Grow(s, r, at, way, l, bend, -.10, thick, std::max(.0011, thick * .30), std::max(4, static_cast<int>(l * 22)), wood, dim, left > 0 ? std::max(2, static_cast<int>(l * 15)) : static_cast<int>(l * 34), [&](double t, P3 q, P3 w) {
    side = -side;
    if (left > 0) { const double a = side * r.In(.50, .95), slant = r.In(-.25, .25), k = r.In(.36, .60) * (1 - .55 * t); Bare(s, r, q, Unit(Swing(w, a) + P3{0, 0, slant}), l * k + .03, std::max(.0012, thick * (1 - .7 * t) * .55), left - 1, dim); return; }
    s.Add(Twig{q, q + Unit(Swing(w, side * .5)) * .006, .0013, .0007, {126, 92, 66}, dim}); // buds
  });
}

/** Ivy, flat against what it climbs: its leaves hang over one another like slates. */
void IvyPatch(Canvas& c, Sprig& s, uint32_t seed, const Tones& tones) {
  Dice r(seed);
  for (int k = 0; k < 9; ++k) {
    const double x = r.In(.24, .76), lean = (x - .5) * 1.1 + r.In(-.25, .25), l = r.In(.40, .60);
    Grow(s, r, {.5 + (x - .5) * .9, .86, -.30}, Unit({std::sin(lean), -std::cos(lean), 0}), l, r.In(-.3, .3), 0, .0052, .0018, 14, {96, 78, 58}, .7, 0, [](double, P3, P3) {});
  }
  for (int k = 0; k < 330; ++k) {
    const double a = 2.39996 * k + r.In(-.3, .3), q = std::sqrt((k + .5) / 330), ragged = .92 + .10 * std::sin(3 * a + 1) + .09 * std::sin(7 * a), x = .5 + .41 * q * ragged * std::cos(a), y = .48 + .41 * q * ragged * std::sin(a), z = r.In(-.25, .05);
    Leaf f;
    const double aside = r.Bell() * .55, lift = r.In(.02, .30);
    f.d = Unit({std::sin(aside), 1, lift});
    const double ta = r.Bell() * .50, tb = r.In(-.25, .10);
    f.n = Facing(f.d, {0, -.25, 1}, ta, tb);
    f.l = r.In(.052, .104); f.half = f.l * .5;
    f.foot = {x, y - f.l * .5, z};
    f.droop = r.In(.0, .22); f.fold = r.In(-.05, .28);
    f.form = Form::Ivy;
    f.tone = tones(r);
    const double old = r();
    f.age = old < .06 ? .5 : 0;
    f.gloss = .40;
    f.seed = r.st >> 8;
    f.dim = .62 + .38 * Smooth(-.25, .02, z);
    s.Add(f);
  }
  s.Paint(c);
}

// ------------------------------------------------------------------ single leaves, large
/** One leaf laid out flat, its foot at the bottom of a tall cell. */
struct Large {
  enum class Kind { Broad, Sword, Strap } kind = Kind::Broad;
  double half = .16;       // of its length, to each side
  Rgb deep{66, 104, 42}, pale{150, 172, 98};
  double age = 0;          // 0 whole and green … 1 dry
  bool torn = false;       // split along its veins, as wind and passers-by do it
  bool edged = false;      // a pale margin (swords), a pale middle (straps)
  double gloss = .32;
  uint32_t seed = 1;
};
void PaintLarge(Canvas& c, const Large& q) {
  constexpr double kFoot = .985, kTip = .020, kMid = .25;
  const double l = kFoot - kTip, m = 1 / c.k;
  const auto Noise = [&](double x, double y, uint32_t salt) { return TileNoise(x + 64, y + 64, 1024, q.seed * 31 + salt); };
  const auto Half = [&](double u) {
    if (u <= 0 || u >= 1) return 0.0;
    switch (q.kind) {
      case Large::Kind::Broad: return q.half * std::pow(std::sin(kPi * std::pow(u, .74)), .74);
      case Large::Kind::Sword: return q.half * (.58 + .42 * std::sin(kPi * std::pow(u, .85))) * std::pow(Smooth(1.0, .74, u) * .98 + .02, .75);
      case Large::Kind::Strap: return q.half * (.50 + .50 * Smooth(0, .22, u)) * std::pow(1 - std::pow(u, 2.6), .80);
    }
    return 0.0;
  };
  c.Paint(kMid - q.half * 1.25, 0, kMid + q.half * 1.25, 1, [&](double x, double y, Dab& out) {
    const double u = (kFoot - y) / l;
    if (u <= 0 || u >= 1) return 0.0;
    const double wave = (Noise(u * 5, 0, 1) - .5) * .030 + (Noise(u * 17, 3, 2) - .5) * .008, w = (x - kMid) / l - wave * std::sin(kPi * std::min(1.0, u)) * .5;
    const double e = m / l, side = w < 0 ? -1 : 1, off = std::abs(w);
    double h = Half(u) * (1 + (q.kind == Large::Kind::Broad ? .10 : .03) * (Noise(u * 9, side * 5, 3) - .5));
    const double in = (h - off) / e * (q.kind == Large::Kind::Broad ? .9 : 1), t = h > 1e-6 ? off / h : 1; // texels inside its rim; 0 along its middle, 1 at the rim
    // its veins: the side ones leave the middle at a slant and bend forward
    double vein = 0, slope = 0, split = 1e3;
    if (q.kind == Large::Kind::Broad) {
      const double f = u * 30 - 2.6 * t - 2.2 * t * t + .5 * side * .5, at = std::floor(f), g = f - at;
      vein = 1 - Smooth(.0, .16, std::min(g, 1 - g));
      slope = std::sin(2 * kPi * g);
      if (q.torn) {
        const double luck = Hash2(static_cast<int>(at), static_cast<int>(side + 2), q.seed + 40), deep = .10 + .85 * Hash2(static_cast<int>(at), static_cast<int>(side + 2), q.seed + 41);
        if (luck < .34 && u > .10 && u < .92 && t > deep) split = std::abs(g - .5) / 30 / e - 6 * (t - deep) * (.4 + 2.2 * t) * c.k / 1024; // wider towards the rim
      }
    } else {
      const double f = w / q.half * (q.kind == Large::Kind::Sword ? 9 : 13), g = f - std::floor(f);
      vein = 1 - Smooth(.0, .22, std::min(g, 1 - g));
      slope = std::sin(2 * kPi * g) * .6;
    }
    double a = std::min(1.0, std::max(0.0, .5 + std::min(in, split)));
    if (a <= 0) return 0.0;
    const double rib = q.kind == Large::Kind::Sword ? 0 : 1 - Smooth(.004, .010 + .006 * (1 - u), off), broad = Noise(u * 7, w * 26, 4), fine = Noise(u * 60, w * 120, 5), streak = Noise(u * 6, w * 220, 6);
    Rgb col = q.deep;
    double k = .86 + .24 * broad + .08 * (fine - .5) + .10 * (streak - .5);
    if (q.kind == Large::Kind::Broad) { col = Mix(col, q.pale, .10 + .30 * vein * (1 - .6 * t) + .62 * rib); k *= 1.05 - .10 * t; }
    if (q.kind == Large::Kind::Sword) { // bands across it, ragged ones
      const double band = Noise(u * 62 + 2.4 * Noise(u * 30, w * 60, 7), w * 9, 8) + .26 * (Noise(u * 130, w * 90, 9) - .5) + .10 * (Noise(u * 5, 0, 17) - .5);
      col = Mix(col, q.pale, .80 * Smooth(.42, .68, band));
      if (q.edged) col = Mix(col, {206, 192, 112}, Smooth(.76, .84, t + .05 * (Noise(u * 50, side, 10) - .5)));
    }
    if (q.kind == Large::Kind::Strap) {
      col = Mix(col, q.pale, .10 * vein + .25 * rib);
      if (q.edged) col = Mix(col, {184, 190, 96}, .86 * (1 - Smooth(.26, .46, t + .20 * (streak - .5))) * (.72 + .28 * broad));
    }
    // what lies on it: dust, dried drops, a yellow spot
    const Bit drop = Drops(u, w + .5, 34, .16, .30, q.seed + 60);
    col = Mix(col, {170, 172, 150}, .05 + .06 * broad + .16 * drop.in * Smooth(.55, .1, drop.dome));
    col = Mix(col, {176, 168, 74}, .55 * Smooth(.70, .84, Noise(u * 4, w * 9, 11)) * (q.age > 0 ? 1 : .35));
    double rough = q.gloss + .10 * broad + .14 * drop.in, thin = (1 - .60 * std::max(rib, vein * .5)) * (.62 + .38 * t);
    if (q.age > 0) { // from its tip and rim inwards, with a yellow border before the brown
      const double from = std::max(Smooth(.55, 1.02, u), .92 * t * t) + .42 * (Noise(u * 11, w * 24, 12) - .5) + .12 * (fine - .5), dry = Smooth(1.04 - q.age * 1.1, 1.12 - q.age * 1.1, from), sick = Smooth(.86 - q.age * 1.1, 1.04 - q.age * 1.1, from);
      const Rgb brown = Mix({150, 116, 72}, {98, 72, 46}, Noise(u * 15, w * 34, 13));
      col = Mix(Mix(col, {186, 172, 80}, .75 * sick), Mix(brown, {186, 152, 104}, .45 * vein + .5 * rib), dry);
      rough += .34 * dry; thin *= 1 - .45 * dry;
      slope += dry * 1.6 * (Noise(u * 26, w * 60, 14) - .5);
      if (q.age > .8) { const Bit hole = Pores(u, w + .5, 13, .22, .34, q.seed + 70); a *= 1 - hole.in; }
    }
    const double rim = Smooth(3.0, .6, in) * (q.kind == Large::Kind::Sword ? .1 : .22);
    out.c = Mix({col.r * k, col.g * k, col.b * k}, q.pale, rim);
    // the middle is a groove, and the halves are drawn a little into the side veins
    const double groove = rib * -side * .55, quilt = slope * (q.kind == Large::Kind::Broad ? .16 * (1 - .5 * t) : .10);
    out.nx = groove + (q.kind == Large::Kind::Broad ? 0 : quilt) + .10 * (Noise(u * 12, w * 30, 15) - .5);
    out.ny = (q.kind == Large::Kind::Broad ? quilt : 0) + .16 * (Noise(u * 14, w * 20, 16) - .5);
    out.open = 1 - .22 * rib - .10 * vein;
    out.rough = std::min(.95, rough);
    out.thin = thin;
    return a;
  });
}

/** A frond with leaflets left and right, laid out flat in a tall cell: a palm's, or a fern's whose leaflets have leaflets. */
void Feathered(Canvas& c, Sprig& s, uint32_t seed, bool fern, double age, const Tones& tones) {
  Dice r(seed);
  s.mid = .25;
  const Rgb tone = tones(r), rib = age > .7 ? Rgb{132, 102, 66} : fern ? Rgb{128, 108, 62} : Rgb{134, 142, 72};
  const double r0 = fern ? .0042 : .0074, bend = r.In(-.010, .010);
  const int n = fern ? 34 : 38;
  const auto At = [&](double t) { return P3{.25 + bend * std::sin(kPi * t), .985 - .945 * t, .04 * std::sin(kPi * t)}; };
  for (int i = 0; i < 24; ++i) s.Add(Twig{At(i / 24.0), At((i + 1) / 24.0), r0 * (1 - .84 * i / 24.0), r0 * (1 - .84 * (i + 1) / 24.0), rib, 1});
  const double from = fern ? .10 : .13;
  for (int i = 0; i < n; ++i) for (double e : {-1.0, 1.0}) {
    const double gone = r();
    if (gone < (age > .7 ? .22 : .02)) continue;
    const double t = from + (1 - from) * (i + .5) / n, x = (t - from) / (1 - from), wild = r.Bell(), lift = r.In(.10, .42), roll = r.Bell() * (age > .7 ? .9 : .28);
    const double reach = fern ? .205 * std::pow(1 - x, .70) * Smooth(-.10, .20, x) + .010 : .235 * std::pow(std::sin(kPi * (.17 + .80 * x)), .62);
    Leaf f;
    f.d = Unit({e, -((fern ? .24 : .44) + (fern ? .30 : .95) * x * x + (age > .7 ? .22 : .06) * wild), lift});
    f.n = Facing(f.d, {0, 0, 1}, roll, 0);
    f.foot = At(t);
    f.l = reach * r.In(.93, 1.07);
    f.half = fern ? f.l * .118 + .0016 : .0098 * std::pow(std::sin(kPi * (.25 + .60 * x)), .5);
    f.droop = r.In(.10, .34); f.fold = fern ? 0 : r.In(.15, .55);
    f.form = fern ? Form::Pinna : Form::Lance;
    const double k = r.In(.86, 1.14), old = r();
    f.tone = {tone.r * k, tone.g * k, tone.b * k};
    f.gloss = age > .7 ? .80 : fern ? .60 : .40;
    f.age = age > .7 ? 0 : std::min(1.0, age * (.3 + 1.2 * x) + (old < .06 ? .45 : 0));
    f.seed = fern ? 1 : 1 + 11 * (r.st >> 12); // nothing has eaten of it
    s.Add(f);
  }
  s.Paint(c, fern ? .25 : .5);
  s.mid = .5;
}

} // namespace

/** 4 x 2 cut-outs. A spray, a thin one, a hedge's upper edge, wire netting; a spray of lobed leaves, a fir's, bare twigs, ivy on a wall. What is a branch grows from the middle of its cell's lower edge. */
Image Crown() {
  const int S = Px(256);
  Canvas c(S * 4, S * 2, 4, 2, Side() > 0, {112, 124, 72});
  Sprig s;
  { // two sprays, the one behind in the shade of the other
    c.Enter(0);
    Dice r(9601);
    Spray(s, r, {.47, .985, 0}, -.34, .76, -.30, .62, .92, .072);
    Spray(s, r, {.53, .985, 0}, .30, .76, -.20, .76, .92, .072);
    Spray(s, r, {.50, .985, 0}, .0, .82, 0, 1, .97, .076);
    s.Paint(c);
  }
  { // one that has lost most of what it had
    c.Enter(1);
    Dice r(9617);
    Spray(s, r, {.50, .985, 0}, .04, .80, 0, .96, .55, .070);
    s.Paint(c);
  }
  { // shoots over the edge of a hedge: they rise from the middle of the cell
    c.Enter(2);
    Dice r(9623);
    const auto Privet = [&](double x, double y, double lean, double l, double z, double dim) {
      const double slant = r.In(-.2, .2), bend = r.In(-.3, .3);
      Leafed(s, r, {x, y, z}, Unit({std::sin(lean), -std::cos(lean), slant}), l, bend, 0, .0026, {124, 112, 82}, dim, .050, .0185, .235, Form::Lance, .96, Summer);
    };
    for (int j = 0; j < 7; ++j) for (int i = 0; i < 17; ++i) { const double x = .085 + .83 * (i + .5 + r.In(-.45, .45)) / 17, y = .64 + .29 * (j + r.In(.1, .9)) / 7, lean = r.In(-1.1, 1.1), z = r.In(-.30, -.12), dim = .50 + (z + .30) * 1.6; Privet(x, y, lean, .12, z, dim); }
    for (int k = 0; k < 38; ++k) { const double x = .085 + .83 * (k + .5) / 38, y = r.In(.62, .74), lean = r.In(-.34, .34) * (1 - 1.4 * std::abs(x - .5)), high = r.In(.10, .34) * (.45 + .55 * std::sin(kPi * x)), z = r.In(-.10, .10); Privet(x, y, lean, high, z, .80 + z); }
    for (int k = 0; k < 60; ++k) { const double x = .09 + .82 * (k * .618034 - std::floor(k * .618034)), y = .66 + .27 * (k + .5) / 60, lean = r.In(-1.3, 1.3), z = r.In(.02, .12); Privet(x, y, lean, .080, z, .92); }
    s.Paint(c);
  }
  { // netting: eighteen meshes a side, two wires turned round each other at every crossing
    c.Enter(3);
    const double mesh = 18, t = 512.0 / S;
    c.Paint(0, 0, 1, 1, [&](double x, double y, Dab& d) {
      const double a = (x + y) * mesh, b = (x - y) * mesh + 100, fa = a - std::floor(a) - .5, fb = b - std::floor(b) - .5, da = .5 - std::abs(fa), db = .5 - std::abs(fb);
      const double off = std::min(da, db) / std::sqrt(2.0) / mesh * S, wire = std::max(.62, 1.02 / t), in = std::min(1.0, std::max(0.0, .5 + wire - off));
      const double k = (.66 + .5 * Hash2(static_cast<int>(a), static_cast<int>(b), 990)) * (da < db ? 1.05 : .85), e = std::min(.9, off / std::max(wire, .8)), s2 = da < db ? 1 : -1;
      d.c = {206 * k, 208 * k, 204 * k};
      d.nx = .70 * e * (da < db ? (fa > 0 ? -1 : 1) : (fb > 0 ? -1 : 1)); d.ny = d.nx * s2;
      d.rough = .42;
      return in;
    });
  }
  { // maple
    c.Enter(4);
    Dice r(9641);
    Lobed(s, r, {.48, .985, 0}, -.22, -.30, .62);
    Lobed(s, r, {.51, .985, 0}, .07, 0, 1);
    s.Paint(c);
  }
  { // fir
    c.Enter(5);
    Dice r(9653);
    Needled(s, r, {.50, .985, 0}, .0, 0, 1);
    s.Paint(c, 0);
  }
  { // bare twigs
    c.Enter(6);
    Dice r(9661);
    Bare(s, r, {.50, .985, 0}, {0, -1, 0}, .82, .0085, 2, 1);
    s.Paint(c);
  }
  c.Enter(7);
  IvyPatch(c, s, 9677, [](Dice& r) { const double t = r(), l = r.In(.72, 1.14); return Rgb{(136 + 40 * t) * l, (160 + 26 * t) * l, (92 + 22 * t) * l}; });
  return c.Done();
}

/**
 * Plants indoors and what is low outdoors, cut out. Above two rows of four square cells: hanging ivy, tall grass, a twig with small
 * leaves, weeds, fallen leaves, a heap of them, a twig that has died, ivy on a wall. Below two rows of eight that are half as wide,
 * single leaves and fronds laid out flat: broad ones (whole, torn, turning, dead), palms (two and a dead one), a broad one again;
 * ferns (three and a dead one), swords (two), straps (two). What stands or grows on starts at the middle of its cell's lower edge,
 * what hangs at the upper one.
 */
Image Foliage() {
  const int S = Px(256);
  Canvas c(S * 4, S * 4, 4, 4, Side() > 0, {96, 110, 58});
  Sprig s;
  const Tones Green = [](Dice& r) { const double t = r(), l = r.In(.80, 1.20); return Rgb{(98 + 46 * t) * l, (130 + 26 * t) * l, (62 + 8 * t) * l}; };
  { // ivy, hanging
    c.Enter(0);
    Dice r(7027);
    s.top = -1; s.foot = .985;
    for (int v = 0; v < 22; ++v) {
      const double x = .07 + .86 * (v + .5) / 22 + r.In(-.018, .018), l = r.In(.34, .97), z = r.In(-.16, .10), dim = .70 + .30 * Smooth(-.16, .06, z), sway = r.In(-.30, .30);
      int side = 1;
      Grow(s, r, {x, -.01, z}, Unit({r.In(-.12, .12), 1, 0}), l, sway * .5, .5, .0030, .0014, 18, {104, 86, 58}, dim, static_cast<int>(l * 30), [&](double t, P3 q, P3 w) {
        side = -side;
        Leaf f;
        const double lift = r.In(.05, .55), a = -side * r.In(.35, 1.05);
        f.d = Unit(Swing(w, a) + P3{0, .35, lift});
        const double ta = r.Bell() * .55, tb = r.In(-.3, .1);
        f.n = Facing(f.d, {0, -.35, 1}, ta, tb);
        f.foot = q + f.d * r.In(.006, .020);
        f.l = r.In(.046, .082) * (1 - .42 * t); f.half = f.l * .5;
        f.droop = r.In(0, .25); f.fold = r.In(0, .30);
        f.form = Form::Ivy; f.tone = Green(r); f.gloss = .40; f.seed = r.st >> 8; f.dim = dim;
        const double old = r();
        f.age = old < .05 ? .5 : 0;
        s.Add(f);
      });
    }
    s.Paint(c);
    s.top = .022; s.foot = 1.02;
  }
  { // grass that nobody cuts
    c.Enter(1);
    Dice r(7039);
    for (int k = 0; k < 150; ++k) {
      const double off = r.Bell() * .17, x = .5 + off, near = r.In(-1, 1), lean = off * 2.1 + r.Bell() * .26, z = near * .15;
      Leaf f;
      f.d = Unit({std::sin(lean), -std::cos(lean), near * .30});
      const double ta = r.Bell() * .9;
      f.n = Facing(f.d, Unit({-std::sin(lean) * .8, -.2, 1}), ta, 0);
      if (f.d.x * f.n.x > 0) f.n = f.n * -1; // so that it bends the way it leans
      f.n = f.n * -1;
      f.foot = {x, 1.0, z};
      const double luck = r();
      f.l = (.30 + .62 * luck) * (1 - .35 * std::abs(lean)); f.half = r.In(.0036, .0066);
      f.droop = r.In(.05, .42) * std::min(1.0, .3 + std::abs(lean) * 1.6); f.fold = r.In(.2, .7);
      f.form = Form::Blade;
      const double t = r(), l = r.In(.74, 1.16), dry = r();
      f.tone = dry < .24 ? Rgb{190 * l, 168 * l, 104 * l} : Rgb{(118 + 52 * t) * l, (138 + 26 * t) * l, (58 + 12 * t) * l};
      f.gloss = .55; f.seed = 1; f.dim = .66 + .34 * (near + 1) / 2;
      const P3 end = f.foot + (f.d - f.n * f.droop) * f.l;
      if (std::abs(end.x - .5) > .46) continue;
      s.Add(f);
      if (dry > .93) { // one that has flowered
        const P3 tip = f.foot + (f.d - f.n * f.droop) * f.l, way = Unit(f.d - f.n * (2 * f.droop));
        for (int e = 0; e < 16; ++e) {
          Leaf g;
          const double turn = (e & 1 ? 1 : -1) * r.In(.25, .75), lift = r.In(-.2, .2);
          g.d = Unit(Swing(way, turn) + P3{0, 0, lift});
          g.n = Facing(g.d, {0, 0, 1}, 0, 0);
          g.foot = tip + way * (.0085 * e - .02); g.l = r.In(.016, .030); g.half = .0030; g.fold = 0; g.form = Form::Lance; g.tone = {186, 160, 104}; g.gloss = .8; g.seed = 1;
          s.Add(g);
        }
      }
    }
    s.Paint(c, 0);
  }
  { // a twig of a small tree for indoors
    c.Enter(2);
    Dice r(7043);
    int side = 1;
    const Rgb bark{110, 90, 64};
    const P3 top = Grow(s, r, {.5, 1.0, 0}, {0, -1, 0}, .74, r.In(-.10, .10), 0, .0100, .0040, 16, bark, 1, 15, [&](double t, P3 q, P3 w) {
      if (t < .26) return;
      side = -side;
      const double l = .37 * std::pow(std::sin(kPi * (.34 + .56 * t)), .8), slant = r.In(-.5, .5), dim = .72 + .28 * (slant + .5);
      Leafed(s, r, q, Unit(Swing(w, side * r.In(.75, 1.10)) + P3{0, 0, slant}), l, -side * .45, .10, .0034, bark, dim, .062, .0215, .23, Form::Lance, .95, Green);
    });
    Leafed(s, r, top, {0, -1, 0}, .17, .1, 0, .0034, bark, 1, .062, .0215, .23, Form::Lance, 1, Green);
    s.Paint(c);
  }
  { // what comes up between two slabs: a rosette of toothed leaves, and a few flowers over it
    c.Enter(3);
    Dice r(7045);
    for (int k = 0; k < 70; ++k) {
      const double near = r.In(-1, 1), aside = r.Bell() * .9, lean = std::min(1.45, std::max(-1.45, aside)), z = near * .12;
      Leaf f;
      f.d = Unit({std::sin(lean), -std::cos(lean) * .8 - .1, near * .5});
      const double ta = r.Bell() * .5;
      f.n = Facing(f.d, Unit({-std::sin(lean) * .5, -.8, .8}), ta, 0);
      f.foot = {.5 + .05 * r.Bell(), .995, z};
      f.l = r.In(.20, .42) * (1 - .15 * std::abs(lean)); f.half = f.l * r.In(.085, .125);
      f.droop = r.In(.10, .42); f.fold = r.In(.05, .40);
      f.form = k % 3 ? Form::Oak : Form::Lance; f.tone = Green(r); f.gloss = .5; f.seed = r.st >> 8; f.dim = .62 + .36 * (near + 1) / 2;
      const double old = r();
      f.age = old < .14 ? .45 : 0;
      s.Add(f);
    }
    for (int k = 0; k < 9; ++k) {
      const double lean = r.Bell() * .30, high = r.In(.38, .84), z = r.In(-.05, .14), bend = r.In(-.4, .4), x = .5 + .04 * r.Bell(), luck = r();
      const P3 top = Grow(s, r, {x, .995, z}, Unit({std::sin(lean), -std::cos(lean), 0}), high, bend, 0, .0040, .0030, 14, {138, 146, 84}, .95, 0, [](double, P3, P3) {});
      const double tip = r.In(.35, .80), turn = r.In(-.6, .6);
      const P3 face = Unit({turn, -tip, .7}), side = Unit(Cross(face, {0, 1, .01})), up = Cross(side, face);
      if (luck < .62) { // open: rays in three rings
        for (int ring = 0; ring < 3; ++ring) for (int i = 0; i < 17; ++i) {
          const double a = 2 * kPi * (i + .33 * ring) / 17 + .06 * r.Bell(), lift = .10 + .34 * ring;
          Leaf g;
          g.d = Unit((side * std::cos(a) + up * std::sin(a)) * std::cos(lift) + face * std::sin(lift));
          g.n = Facing(g.d, face, 0, 0);
          g.foot = top + face * (.001 * ring); g.l = (.052 - .011 * ring) * r.In(.88, 1.08); g.half = .0062; g.fold = .1; g.droop = .10; g.form = Form::Blade; g.gloss = .7; g.seed = 1;
          const double t = r();
          g.tone = {226 + 14 * t, 178 + 16 * t, 34 + 10 * t};
          s.Add(g);
        }
      } else { // gone to seed: a ball of fine threads, each with its tuft
        for (int i = 0; i < 80; ++i) {
          const double y = 1 - 2 * (i + .5) / 80, q = std::sqrt(1 - y * y), a = 2.39996 * i;
          const P3 out{q * std::cos(a), y, q * std::sin(a)}, end = top + out * .046;
          s.Add(Twig{top + out * .010, end, .0006, .0005, {196, 194, 180}, .95});
          for (int e = 0; e < 4; ++e) { const double t = kPi / 2 * e + a; s.Add(Twig{end, end + Unit(out + P3{std::cos(t), std::sin(t), 0} * .9) * .010, .0006, .0004, {214, 212, 202}, 1}); }
        }
      }
    }
    s.Paint(c, .45);
  }
  { // leaves on the ground, dry, curled and every which way
    c.Enter(4);
    Dice r(7079);
    for (int k = 0; k < 46; ++k) {
      const double a = k * 2.39996 + r.In(-.4, .4), q = std::sqrt((k + .5) / 46) * .44 * r.In(.86, 1.06), x = .5 + q * std::cos(a), y = .5 + q * std::sin(a), w = r.In(0, 2 * kPi);
      Leaf f;
      const double lift = r.Bell() * .22, over = r();
      f.d = Unit({std::cos(w), std::sin(w), lift});
      const double ta = r.Bell() * .55, tb = r.Bell() * .30;
      f.n = Facing(f.d, {0, 0, over < .38 ? -1.0 : 1.0}, ta, tb);
      const bool lobed = r() < .34;
      f.l = lobed ? r.In(.088, .125) : r.In(.074, .118);
      f.half = f.l * (lobed ? .5 : r.In(.24, .34));
      f.foot = P3{x, y, .001 * k} - f.d * (f.l * .5);
      f.droop = r.In(-.42, .42); f.fold = r.In(-.45, .75);
      f.form = lobed ? Form::Maple : r() < .35 ? Form::Oak : Form::Oval;
      const double hue = r(), l = r.In(.74, 1.20);
      const Rgb tone = hue < .34 ? Rgb{196, 160, 96} : hue < .64 ? Rgb{166, 124, 80} : hue < .76 ? Rgb{176, 108, 66} : hue < .92 ? Rgb{128, 100, 72} : Rgb{160, 156, 92};
      f.tone = {tone.r * l, tone.g * l, tone.b * l};
      const double old = r();
      f.age = old < .30 ? .10 + .6 * old : 0; f.gloss = .66; f.seed = r.st >> 8;
      if (std::max({std::abs(x - .5), std::abs(y - .5)}) + f.l * .62 > .485) continue;
      s.Add(f);
      const P3 stalk = f.foot - f.d * (f.l * .30);
      s.Add(Twig{f.foot, stalk, .0014, .0018, {146, 104, 62}, 1});
    }
    s.Paint(c);
  }
  { // where the wind has left a heap of them
    c.Enter(5);
    Dice r(7083);
    for (int k = 0; k < 330; ++k) {
      const double a = k * 2.39996 + r.In(-.5, .5), q = std::sqrt((k + .5) / 330), ragged = .90 + .10 * std::sin(3 * a + 2) + .10 * std::sin(5 * a + .6), out = .45 * q * ragged, w = r.In(0, 2 * kPi);
      Leaf f;
      const double lift = r.Bell() * .34, over = r();
      f.d = Unit({std::cos(w), std::sin(w), lift});
      const double ta = r.Bell() * .60, tb = r.Bell() * .40;
      f.n = Facing(f.d, {0, 0, over < .40 ? -1.0 : 1.0}, ta, tb);
      const bool lobed = r() < .34;
      f.l = lobed ? r.In(.090, .125) : r.In(.072, .115);
      f.half = f.l * (lobed ? .5 : r.In(.24, .34));
      const double deep = r();
      f.foot = P3{.5 + out * std::cos(a), .5 + out * std::sin(a), -.20 + .20 * deep} - f.d * (f.l * .5);
      f.droop = r.In(-.42, .42); f.fold = r.In(-.45, .75);
      f.form = lobed ? Form::Maple : r() < .35 ? Form::Oak : Form::Oval;
      const double hue = r(), l = r.In(.72, 1.16) * (.62 + .38 * deep);
      const Rgb tone = hue < .30 ? Rgb{188, 150, 90} : hue < .62 ? Rgb{158, 118, 78} : hue < .74 ? Rgb{168, 102, 64} : hue < .95 ? Rgb{122, 96, 70} : Rgb{150, 146, 88};
      f.tone = {tone.r * l, tone.g * l, tone.b * l};
      const double old = r();
      f.age = old < .30 ? .10 + .6 * old : 0; f.gloss = .66; f.seed = r.st >> 8;
      if (std::max({std::abs(f.foot.x - .5), std::abs(f.foot.y - .5)}) + f.l * 1.1 > .485) continue;
      s.Add(f);
    }
    s.Paint(c, .8);
  }
  { // a twig that has died, and what still hangs on it
    c.Enter(6);
    Dice r(7087);
    Bare(s, r, {.5, 1.0, 0}, {0, -1, 0}, .86, .0095, 2, 1);
    const std::vector<Twig> wood = s.twigs;
    for (size_t k = 0; k < wood.size(); k += 5) {
      const double keep = r();
      if (keep > .42 || wood[k].a.y > .80) continue;
      Leaf f;
      const double aside = r.Bell() * .45, near = r.Bell() * .3, ta = r.Bell() * .9;
      f.d = Unit({aside, 1, near});
      f.n = Facing(f.d, {0, -.1, 1}, ta, 0);
      f.foot = wood[k].b; f.l = r.In(.055, .085); f.half = f.l * r.In(.16, .24);
      f.droop = r.In(-.2, .4); f.fold = r.In(.4, 1.1); f.form = Form::Lance;
      const double t = r(), l = r.In(.78, 1.14);
      f.tone = {(150 + 24 * t) * l, (112 + 18 * t) * l, (72 + 6 * t) * l}; f.gloss = .8; f.seed = r.st >> 8;
      s.Add(f);
    }
    s.Paint(c);
  }
  c.Enter(7);
  IvyPatch(c, s, 7093, Green);
  // single leaves
  using K = Large::Kind;
  const Rgb deep{70, 108, 44}, pale{158, 180, 106};
  const auto One = [&](int cell, const Large& q) { c.EnterTall(cell); PaintLarge(c, q); };
  One(16, {K::Broad, .162, deep, pale, 0, false, false, .30, 21});
  One(17, {K::Broad, .176, {62, 100, 42}, pale, 0, true, false, .32, 22});
  One(18, {K::Broad, .150, {92, 122, 48}, {176, 186, 104}, .52, false, false, .40, 23});
  One(19, {K::Broad, .128, {140, 106, 66}, {176, 142, 96}, 1.3, true, false, .74, 24});
  c.EnterTall(20); Feathered(c, s, 7101, false, .10, Green);
  c.EnterTall(21); Feathered(c, s, 7103, false, .34, Green);
  c.EnterTall(22); Feathered(c, s, 7109, false, 1, [](Dice& r) { const double t = r(); return Rgb{158 + 20 * t, 126 + 16 * t, 80 + 8 * t}; });
  One(23, {K::Broad, .134, {78, 116, 50}, pale, .22, false, false, .28, 25});
  c.EnterTall(24); Feathered(c, s, 7121, true, 0, Green);
  c.EnterTall(25); Feathered(c, s, 7127, true, .20, Green);
  c.EnterTall(26); Feathered(c, s, 7129, true, .45, Green);
  c.EnterTall(27); Feathered(c, s, 7151, true, 1, [](Dice& r) { const double t = r(); return Rgb{142 + 24 * t, 106 + 16 * t, 66 + 8 * t}; });
  One(28, {K::Sword, .062, {58, 84, 52}, {146, 160, 118}, 0, false, false, .34, 26});
  One(29, {K::Sword, .056, {60, 88, 50}, {136, 152, 106}, .10, false, true, .34, 27});
  One(30, {K::Strap, .058, {74, 116, 46}, {150, 176, 96}, .16, false, false, .30, 28});
  One(31, {K::Strap, .062, {78, 118, 48}, {160, 180, 98}, .30, false, true, .30, 29});
  return c.Done();
}

/** The tree has grown too thick for it: it stands in ridges that run together and part again, with furrows between them, and each ridge
    is cracked across into scales. */
Image Bark() {
  const int S = Px(1024);
  return Make(S, S, false, [&](int px, int py, double& r, double& g, double& b) {
    const double u = static_cast<double>(px) / S, v = static_cast<double>(py) / S;
    const double wu = u + .016 * (Fbm(u, v, 9, 4, 1201) - .5), wv = v + .020 * (Streak(u, v, 9, 14, 1202) - .5) + .010 * (Fbm(u, v, 34, 4, 1203) - .5);
    struct Ridge { double up = -9, side = 0; int a = 0; };
    /** `n` ridges round it, each going to one neighbour and then to the other, about `m` times along the tile. */
    const auto Net = [&](int n, int m, double swing, double wide, uint32_t seed) {
      Ridge best;
      const double at = wv * n;
      const int c = static_cast<int>(std::floor(at));
      for (int j = c - 1; j <= c + 2; ++j) {
        const int a = (j % n + n) % n;
        const double of = static_cast<double>(a) / n, phase = 2 * kPi * (m * wu + 1.5 * Streak(u, of, 4, 7, seed)), mid = j + .5 + (a % 2 ? 1 : -1) * swing * (.25 + 1.5 * Streak(u, of, 6, 11, seed + 1)) * std::sin(phase);
        const double w = wide * (.52 + .96 * Streak(u, of, 15, n, seed + 2)), up = 1 - std::abs(at - mid) / w;
        if (up > best.up) { best.up = up; best.side = (at - mid) / w; best.a = a; }
      }
      return best;
    };
    const Ridge big = Net(36, 5, .44, .58, 1210), low = Net(90, 11, .42, .56, 1220);
    const double fibre = Streak(wu, wv, 26, 360, 1230) - .5, strand = Streak(wu, wv, 46, 170, 1231) - .5, crumb = Fbm(u, v, 96, 4, 1232) - .5, lie = Fbm(u, v, 5, 3, 1233);
    // the scales of a ridge: where it is cracked across, and how each of them lies. Some cracks are wide, most hardly show
    const double along = wu * 30 + 9 * Hash2(big.a, 3, 1240) + .55 * big.side * (Hash2(big.a, 4, 1240) - .5) + 1.7 * (Streak(u, v, 15, 36, 1241) - .5) + .5 * crumb, f = along - std::floor(along);
    const int nth = static_cast<int>(std::floor(along));
    const auto Luck = [&](int k, int q) { return Hash2(k % 30, big.a * 5 + q, 1242); };
    const auto Gap = [&](int k, double away) { const double l = Luck(k, 0); return l < .30 ? 0.0 : (1 - Smooth(0, .03 + .16 * l * l, away)) * (.25 + .75 * l); };
    const double crack = std::max(Gap(nth, f), Gap(nth + 1, 1 - f));
    const double top = Smooth(.0, .40, big.up), flank = Smooth(.0, .95, big.up), tilt = (Luck(nth, 1) - .5) * (f - .5) * 2, tone = Luck(nth, 2);
    const double hill = top * (6.6 + 3.2 * lie) + 2.6 * flank + top * (1.9 * tilt + 1.5 * (Luck(nth, 3) - .5) - 3.6 * crack);
    const double floor_ = 4.2 * Smooth(.0, .8, low.up) + 1.2 * lie;
    const double body = std::max(hill, floor_), high = body + .9 * fibre + 1.5 * strand * (.5 + .5 * top) + 2.6 * crumb;
    const double out = std::min(1.0, std::max(0.0, (high - .4) / 12.5));
    Rgb c = Mix(Mix({42, 33, 26}, {92, 77, 64}, Smooth(.02, .46, out)), {146, 136, 122}, Smooth(.44, 1.0, out));
    const double k = (.92 + .24 * (tone - .5) * top + .34 * (Fbm(u, v, 14, 3, 1218) - .5) + .34 * fibre + .30 * strand + .55 * crumb) * (1 - .30 * crack * top);
    // lichen on what stands out, and the green that comes with damp in between
    const double spot = Fbm(u, v, 13, 4, 1219), lichen = Smooth(.63, .69, spot + .22 * crumb) * Smooth(.45, .75, out), damp = Smooth(.50, .74, Fbm(u, v, 4, 3, 1221));
    c = Mix(c, {150, 154, 128}, .50 * lichen);
    c = Mix(c, {88, 90, 60}, .26 * damp * (1 - .5 * out));
    r = c.r * k; g = c.g * k; b = c.b * k;
    Lay(high + .4 * lichen, .94 - .05 * lichen);
  });
}

} // namespace yrart
