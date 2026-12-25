#include "YRShelved.h"
#include "YRMeshParts.h"

#include <algorithm>
#include <cmath>

namespace yr {
namespace mesh {
namespace parts {
namespace {

/** The painter's dice (Hash2 in Art/YRAssetGenParts.h). */
double Dice(int x, int y, uint32_t seed) {
  uint32_t h = static_cast<uint32_t>(x) * 374761393u + static_cast<uint32_t>(y) * 668265263u + seed * 2246822519u;
  h = (h ^ (h >> 13)) * 1274126177u;
  h ^= h >> 16;
  return h / 4294967296.0;
}
constexpr double kLong = 1.2, kTall = .3; // of a row of either picture (m)
constexpr double kEye = 1.50;             // nobody sees what is on top of something higher than this

/** One of the painter's bodies: half widths at even heights from its top to its foot (parts of the picture's width), run into each other. */
void Outline(std::vector<plan::P2>& line, double top, double foot, std::initializer_list<double> half) {
  const std::vector<double> h(half);
  const auto n = static_cast<int>(h.size()) - 1;
  for (int i = n; i > 0; --i) { // from its foot up
    const double a = h[static_cast<size_t>(i)], b = h[static_cast<size_t>(i - 1)], y0 = top + (foot - top) * i / n, y1 = top + (foot - top) * (i - 1) / n;
    if (i == n) line.push_back({a, y0});
    const double bend = std::abs(a - b); // how far a straight line would be off: a tenth of it
    const int steps = bend > .020 ? 3 : bend > .007 ? 2 : 1;
    for (int k = 1; k <= steps; ++k) {
      const double t = static_cast<double>(k) / steps;
      const plan::P2 to{a + (b - a) * t * t * (3 - 2 * t), y0 + (y1 - y0) * t};
      // straight on: the last point moves up
      if (line.size() > 1 && std::abs(line.back().x - to.x) < 1e-9 && std::abs(line[line.size() - 2].x - to.x) < 1e-9) line.back() = to;
      else line.push_back(to);
    }
  }
}

std::vector<Good> Painted(int row) {
  std::vector<Good> out;
  const double least[4] = {.055, .045, .13, .085}, most[4] = {.10, .078, .20, .16};
  std::vector<double> wide;
  double sum = 0;
  for (int k = 0; sum < 1; ++k) { wide.push_back(least[row] + (most[row] - least[row]) * Dice(k, row, 761)); sum += wide.back(); }
  const auto H = [](int k, uint32_t q) { return Dice(k, 17, 770 + q); };
  // everything in parts of the picture's width, heights over the foot; made metres at the end
  const auto Put = [&](Good::Kind kind, double x, double half, double y0, double y1, int stand) -> Good& { Good g; g.kind = kind; g.x = x; g.half = half; g.y0 = y0; g.y1 = y1; g.stand = stand; out.push_back(g); return out.back(); };
  const auto Round = [&](Good& g, double top, double foot, std::initializer_list<double> half) { // from the foot of the picture down: heights are negative there
    std::vector<plan::P2> l;
    Outline(l, top, foot, half);
    for (plan::P2 q : l) g.line.push_back({q.x, -q.z});
  };
  double x = 0;
  for (size_t i = 0; i < wide.size(); ++i) {
    const double a = x, b = x + wide[i] / sum, m = (a + b) / 2, w = (b - a) * .46;
    const auto k = static_cast<int>(i);
    x = b;
    if (row == 0) Put(Good::Packet, m, (b - a) / 2 - .001, 0, .13 + .085 * H(k / 2, 3), k);
    else if (row == 1) {
      if (H(k / 3, 6) < .5) {
        const double high = .20 + .03 * H(k / 3, 7);
        Good& g = Put(Good::Turned, m, w, 0, high + .006, k);
        Round(g, -high, 0, {w * .34, w * .34, w * .36, w * .9, w, w, w, w * .96});
        g.line.back().z = high - .012; // its cap goes over it
        Round(g, -high - .006, -high + .012, {w * .42, w * .42});
      } else {
        const double high = .10 + .035 * H(k / 3, 8);
        Good& g = Put(Good::Turned, m, w, 0, high + .014, k);
        Round(g, -high, 0, {w * .84, w, w, w, w * .95});
        g.line.back().z = high - .006;
        Round(g, -high - .014, -high + .006, {w * .88, w * .9});
        if (H(k / 3, 9) < .55) { // another stands on it
          const double q = high + .016;
          Good& o = Put(Good::Turned, m, w * .95, q, q + .066, k);
          Round(o, -q - .055, -q, {w * .84, w * .95, w * .95});
          o.line.back().z = q + .050;
          Round(o, -q - .066, -q - .050, {w * .88, w * .9});
        }
      }
    } else if (row == 2) {
      double y = 0;
      for (int l = 0; l < 3; ++l) {
        const double high = .052 + .022 * H(k * 5 + l, 10), in = .010 * H(k * 5 + l, 11), side = .012 * (H(k * 5 + l, 12) - .5);
        if (y + high > .2495 - .012) break;
        const double c0 = a + .003 + in + side * .5, c1 = b - .003 - in + side * .5;
        Put(Good::Box, (c0 + c1) / 2, (c1 - c0) / 2, y + .001, y + high, k);
        y += high;
        if (H(k * 5 + l, 15) < .22) break;
      }
    } else switch (static_cast<int>(H(k, 18) * 6)) {
      case 0: { Good& g = Put(Good::Turned, m, w, 0, w * 1.5 + .012, k); Round(g, -w * 1.5, 0, {w * .95, w, w * .98, w * .8, w * .6}); g.line.back().z = w * 1.5 - .004; Round(g, -w * 1.5 - .012, -w * 1.5 + .004, {w * .3, w, w}); Put(Good::Globe, m, .009, w * 1.5 + .009, w * 1.5 + .027, k); break; }
      case 1: Put(Good::Globe, m, w * .8, 0, w * 1.6, k); break;
      case 2: for (int e = 0; e < 5; ++e) { const double c = a + w * (.15 + .62 * (e < 3 ? e : e - 2.5)), y = e < 3 ? 0 : w * .60; Put(Good::Box, c + w * .28, w * .28, y, y + w * .58, k); } break;
      case 3: { Good& g = Put(Good::Turned, m, w * .95, 0, .17, k); Round(g, -.17, 0, {w * .30, w * .34, w * .7, w * .95, w * .9, w * .55}); break; }
      case 4: Put(Good::House, m, w, 0, w * 1.7, k); break;
      default: for (int e = 0; e < 4; ++e) { Good& g = Put(Good::Turned, m, w * (.95 - .12 * e), .022 * e, .022 * e + .020, k); Round(g, -.022 * e - .020, -.022 * e, {w * (.95 - .12 * e), w * (.8 - .12 * e), w * (.5 - .1 * e)}); g.hollow = true; } break;
    }
  }
  for (Good& g : out) if (g.kind == Good::Box && g.y0 > .01) for (const Good& o : out) if (o.kind == Good::Box && o.stand == g.stand && o.y1 < g.y0 && g.y0 - o.y1 < .004) g.y0 = o.y1; // each stands on the next
  for (Good& g : out) { g.x *= kLong; g.half *= kLong; g.y0 *= kLong; g.y1 *= kLong; for (plan::P2& q : g.line) q = q * kLong; }
  return out;
}

/** Books and goods as they are put down; `foot`: where the board lies in the picture. */
struct Standing_ {
  Writer& w;
  double foot;
  /** A turned thing whose picture is thrown onto it from the front; `round`: it is seen from behind as well. */
  void Turned(const Base& q, const Good& g, double least, int sides, bool round) {
    const std::vector<plan::P2>& l = g.line;
    std::vector<plan::P2> out; // the way out of each length
    for (size_t j = 0; j + 1 < l.size(); ++j) out.push_back(plan::Unit(plan::P2{l[j + 1].z - l[j].z, l[j].x - l[j + 1].x}));
    // nobody sees the back of what stands on a shelf
    const double from = round ? -kPi : -kPi * .60, step = round ? 2 * kPi / sides : -2 * from / std::max(3, static_cast<int>(sides * .60 + .5));
    const int n = static_cast<int>(-2 * from / step + .5);
    const auto Row = [&](plan::P2 r, plan::P2 m, float shade) {
      for (int k = 0; k <= n; ++k) { const double t = from + k * step, s = std::sin(t), c = std::cos(t); w.Push(q.At(r.x * s, r.z, r.x * c), q.Dir(m.x * s, m.z, m.x * c), g.x + r.x * s * .96, foot - r.z, shade); }
    };
    const auto Meet = [&](size_t i, size_t k) { return plan::Dot(out[i], out[k]) > .75; };
    size_t rows = 0;
    for (size_t j = 0; j + 1 < l.size(); ++j) {
      if (l[j + 1].z < least || plan::Length(l[j + 1] - l[j]) < 1e-6) continue;
      if (!rows) { Row(l[j], j && Meet(j, j - 1) ? plan::Unit(out[j] + out[j - 1]) : out[j], l[j].z < .01 ? .8f : 1); rows = 1; }
      const bool on = j + 1 < out.size() && Meet(j, j + 1); // into the next without an edge
      Row(l[j + 1], on ? plan::Unit(out[j] + out[j + 1]) : out[j], 1);
      ++rows;
      if (!on) { w.Net(static_cast<size_t>(n) + 1, rows); rows = 0; }
    }
    if (rows > 1) w.Net(static_cast<size_t>(n) + 1, rows);
    const plan::P2 top = l.back();
    const auto On = [&](double r, double y, double t) { return q.At(r * std::sin(t), y, r * std::cos(t)); };
    if (g.hollow) { // its rim, and down inside
      const plan::P2 in[4] = {top, {top.x - .0028, top.z + .0006}, {top.x * .80, top.z - .010}, {top.x * .42, top.z - .019}};
      const plan::P2 up[4] = {{.3, 1}, {-.2, 1}, {-.8, .6}, {-.4, 1}};
      const float dark[4] = {1, .96f, .62f, .46f};
      const int all = round ? n : sides, last = 4;
      for (int j = 0; j < last; ++j) for (int k = 0; k <= all; ++k) { const double t = 2 * kPi * k / all, s = std::sin(t), c = std::cos(t); w.Push(On(in[j].x, in[j].z, t), q.Dir(up[j].x * s, up[j].z, up[j].x * c), g.x + in[j].x * s * .9, foot - top.z + .0025 + .010 * (1 - in[j].x / top.x), dark[j]); }
      w.Net(static_cast<size_t>(all) + 1, static_cast<size_t>(last));
      return;
    }
    if (q.o.y + top.z > kEye) return;
    const int lid = top.x < .02 ? 6 : sides & ~1;
    for (int k = 0; k + 2 < lid; k += 2) {
      const int c[4] = {0, k + 1, k + 2, std::min(k + 3, lid)};
      for (int i : c) { const double t = 2 * kPi * i / lid; w.Push(On(top.x, top.z, t), q.y, g.x + top.x * std::sin(t) * .96, foot - top.z, 1); }
      w.Close(On(top.x, top.z, 0), On(top.x, top.z, 2 * kPi * c[1] / lid), On(top.x, top.z, 2 * kPi * c[2] / lid), q.y);
    }
  }
  /** A box with the picture on its front, its sides in the colours of that front's edge; `q` below its middle. */
  void Cuboid(const Base& q, const Good& g, double d, bool top, bool left = true, bool right = true) {
    const double h = g.half, e = .0014, y0 = g.y0, y1 = g.y1, v0 = foot - y0 - .0006, v1 = foot - y1 + .0012, z = d / 2;
    const float low = y0 < .01 ? .82f : 1;
    Face(w, {q.At(-h, y0, z), q.At(h, y0, z), q.At(h, y1, z), q.At(-h, y1, z)}, q.z, {g.x - h + e, v0, g.x + h - e, v0, g.x + h - e, v1, g.x - h + e, v1}, {low, low, 1, 1});
    for (double s : {-1.0, 1.0}) if (s < 0 ? left : right) Face(w, {q.At(s * h, y0, z), q.At(s * h, y0, -z), q.At(s * h, y1, -z), q.At(s * h, y1, z)}, q.Dir(s, 0, 0), {g.x + s * (h - e), v0, g.x + s * (h - .010), v0, g.x + s * (h - .010), v1, g.x + s * (h - e), v1}, {low, low, 1, 1});
    if (top) Face(w, {q.At(-h, y1, z), q.At(h, y1, z), q.At(h, y1, -z), q.At(-h, y1, -z)}, q.y, {g.x - h + e, v1, g.x + h - e, v1, g.x + h - e, v1 + .009, g.x - h + e, v1 + .009}, {1, 1, 1, 1});
  }
  void Sphere(const Base& q, const Good& g, int sides, bool round) {
    const double r = g.half, y = g.y0 + r, from = round ? -kPi : -kPi * .60;
    const int up = sides / 2, n = round ? sides : static_cast<int>(sides * .60 + .5);
    for (int j = 0; j <= up; ++j) for (int k = 0; k <= n; ++k) {
      const double a = kPi * j / up, t = from - 2 * from * k / n;
      const V3 m{std::sin(a) * std::sin(t), -std::cos(a), std::sin(a) * std::cos(t)};
      w.Push(q.At(m.x * r, y + m.y * r, m.z * r), q.Dir(m.x, m.y, m.z), g.x + m.x * r * .96, foot - y - m.y * r * .96, static_cast<float>(.86 + .14 * std::min(1.0, 1 + m.y)));
    }
    w.Net(static_cast<size_t>(n) + 1, static_cast<size_t>(up) + 1);
  }
  /** Four walls and a roof with its ridge from front to back. */
  void House(const Base& q, const Good& g, double d) {
    Good walls = g;
    walls.half = g.half * .8;
    walls.y1 = g.half * .95;
    Cuboid(q, walls, d, false);
    const double y = walls.y1, top = y + g.half * .75, z = d / 2 + .006, m = foot - y - g.half * .30;
    for (double s : {-1.0, 1.0}) {
      const V3 a = q.At(-g.half, y, s * z), b = q.At(g.half, y, s * z), c = q.At(0, top, s * z), n = q.Dir(0, 0, s);
      for (const auto& k : {std::pair<V3, plan::P2>{a, {-g.half * .97, y + .002}}, {b, {g.half * .97, y + .002}}, {c, {0, top - .003}}, {c, {0, top - .003}}}) w.Push(k.first, n, g.x + k.second.x, foot - k.second.z, 1);
      w.Close(a, b, c, n);
      const double l = std::hypot(g.half, top - y);
      Face(w, {q.At(s * g.half, y, z), q.At(s * g.half, y, -z), q.At(0, top, -z), q.At(0, top, z)}, q.Dir(s * (top - y) / l, g.half / l, 0), {g.x - .01, m, g.x + .01, m, g.x + .01, m - .012, g.x - .01, m - .012}, {1, 1, 1, 1});
    }
    Face(w, {q.At(-g.half, y, z), q.At(g.half, y, z), q.At(g.half, y, -z), q.At(-g.half, y, -z)}, q.Dir(0, -1, 0), {g.x - .01, m, g.x + .01, m, g.x + .01, m - .01, g.x - .01, m - .01}, {.6f, .6f, .6f, .6f});
  }
};

} // namespace

const std::array<BookSpine, kBooksInARow>& SpinesOf(int row) {
  static const std::array<std::array<BookSpine, kBooksInARow>, kBookRows> all = [] {
    std::array<std::array<BookSpine, kBooksInARow>, kBookRows> q{};
    for (int j = 0; j < kBookRows; ++j) {
      double at[kBooksInARow + 1], x = 0;
      for (int i = 0; i <= kBooksInARow; ++i) { at[i] = x; x += .5 + 1.1 * Dice(i, j, 621); }
      const double k = kLong / at[kBooksInARow];
      for (int i = 0; i < kBooksInARow; ++i) q[static_cast<size_t>(j)][static_cast<size_t>(i)] = {at[i] * k, at[i + 1] * k, .185 + .085 * Dice(i, j, 622)};
    }
    return q;
  }();
  return all[static_cast<size_t>(row & 3)];
}

const std::vector<Good>& GoodsOf(int row) {
  static const std::array<std::vector<Good>, 4> all = {Painted(0), Painted(1), Painted(2), Painted(3)};
  return all[static_cast<size_t>(row & 3)];
}

void BookRow(Piece& p, const Base& q, double x0, double x1, double room, double deep, double there, Rng& r, Tint tint, double tone) {
  Writer w = W(p, Surface::Books), g = W(p, Surface::Plaster);
  Paint(w, tint);
  if (room < .10 || deep < .06) return;
  struct One { double x, wide, high, in, deep, lean; const BookSpine* s; double foot; float k, paper; };
  /** The cloth of its cover on four corners, the first two below. */
  const auto Cover = [&](const One& o, const V3 (&c)[4], V3 n, float k0, float k1) {
    const double m = (o.s->x0 + o.s->x1) / 2, a = (o.s->x1 - o.s->x0) * .22, lo = o.foot - o.s->high * .26, hi = o.foot - o.s->high * .50;
    Face(w, c, n, {m - a, lo, m + a, lo, m + a, hi, m - a, hi}, {o.k * k0, o.k * k0, o.k * k1, o.k * k1});
  };
  constexpr double kBoard = .0022, kBack = .0035; // how thick a cover is, and a spine
  /** A box of a book: its spine at z = 0 from corner a (its foot, on the left) along `across` and `up`. */
  const auto Spine_ = [&](const One& o, const Base& b, bool lying) {
    const double e = .0014, u0 = o.s->x0 + e, u1 = o.s->x1 - e, v0 = o.foot - .0004, v1 = o.foot - o.s->high + .0012;
    const V3 l = b.Dir(-.34, 0, .94), k = b.Dir(.34, 0, .94), lo = b.Dir(0, -.34, .94), hi = b.Dir(0, .34, .94);
    if (!lying) {
      w.Push(b.At(0, 0, 0), l, u0, v0, o.k * .86f); w.Push(b.At(o.wide, 0, 0), k, u1, v0, o.k * .86f); w.Push(b.At(o.wide, o.high, 0), k, u1, v1, o.k); w.Push(b.At(0, o.high, 0), l, u0, v1, o.k);
      w.Close(b.At(0, 0, 0), b.At(o.wide, 0, 0), b.At(o.wide, o.high, 0), b.z);
    } else {
      w.Push(b.At(0, 0, 0), lo, u0, v0, o.k * .92f); w.Push(b.At(o.high, 0, 0), lo, u0, v1, o.k * .92f); w.Push(b.At(o.high, o.wide, 0), hi, u1, v1, o.k); w.Push(b.At(0, o.wide, 0), hi, u1, v0, o.k);
      w.Close(b.At(0, 0, 0), b.At(o.high, 0, 0), b.At(o.high, o.wide, 0), b.z);
    }
  };
  /** One that stands; how high and how far forward its neighbours are on either side (-1: nothing there). */
  const auto Stands = [&](const One& o, const One* left, const One* right) {
    const Base b = q.On(o.x, 0, -o.in).Roll(o.lean);
    Spine_(o, b, false);
    const double h = o.high, z = -o.deep;
    if (q.o.y + h < kEye) { // its pages between the covers
      Cover(o, {b.At(0, h, 0), b.At(kBoard, h, 0), b.At(kBoard, h, z), b.At(0, h, z)}, b.y, 1, .8f);
      Cover(o, {b.At(o.wide - kBoard, h, 0), b.At(o.wide, h, 0), b.At(o.wide, h, z), b.At(o.wide - kBoard, h, z)}, b.y, 1, .8f);
      Cover(o, {b.At(kBoard, h, 0), b.At(o.wide - kBoard, h, 0), b.At(o.wide - kBoard, h, -kBack), b.At(kBoard, h, -kBack)}, b.y, 1, 1);
      Paint(g, {.70f * tint.r, .63f * tint.g, .50f * tint.b}, o.paper * tone);
      Face(g, {b.At(kBoard, h, -kBack), b.At(o.wide - kBoard, h, -kBack), b.At(o.wide - kBoard, h, z), b.At(kBoard, h, z)}, b.y, {o.x, 0, o.x + o.wide, 0, o.x + o.wide, o.deep, o.x, o.deep}, {1, 1, .75f, .75f});
    }
    for (int e = 0; e < 2; ++e) { // of its sides only what stands out over the next
      const One* n = e ? right : left;
      const double x = e ? o.wide : 0, over = n ? std::min(n->high, h) : 0;
      const V3 out = b.Dir(e ? 1 : -1, 0, 0);
      if (h > over + .0005) Cover(o, {b.At(x, over, 0), b.At(x, over, z), b.At(x, h, z), b.At(x, h, 0)}, out, .78f, 1);
      if (over > 0 && n->in > o.in + .0005) Cover(o, {b.At(x, 0, 0), b.At(x, 0, o.in - n->in), b.At(x, over, o.in - n->in), b.At(x, over, 0)}, out, .8f, .9f);
    }
  };
  /** One that lies, its spine out; `y` over the board. */
  const auto Lies = [&](const One& o, double y) {
    const Base b = q.On(o.x, y, -o.in);
    Spine_(o, b, true);
    const double t = o.wide, z = -o.deep;
    Cover(o, {b.At(0, t, 0), b.At(o.high, t, 0), b.At(o.high, t, z), b.At(0, t, z)}, b.y, 1, .8f);
    Paint(g, {.70f * tint.r, .63f * tint.g, .50f * tint.b}, o.paper * tone);
    for (double e : {0.0, 1.0}) {
      const double x = e * o.high;
      const V3 out = b.Dir(e > 0 ? 1 : -1, 0, 0);
      for (int k = 0; k < 2; ++k) { const double y0 = k ? t - kBoard : 0, y1 = k ? t : kBoard; Cover(o, {b.At(x, y0, 0), b.At(x, y0, z), b.At(x, y1, z), b.At(x, y1, 0)}, out, 1, 1); }
      Face(g, {b.At(x, kBoard, 0), b.At(x, kBoard, z), b.At(x, t - kBoard, z), b.At(x, t - kBoard, 0)}, out, {0, y, o.deep, y, o.deep, y + t, 0, y + t}, {.9f, .7f, .7f, .9f});
    }
  };

  int row = r.Int(kBookRows), k = r.Int(kBooksInARow);
  std::vector<One> run;
  for (double x = x0; x < x1 - .03;) { // runs of books with air between them
    double to = x + r.Range(.18, .75);
    if (to > x1 - .05) to = x1;
    const bool here = r.Chance(there), lying = r.Chance(.11), gap = r.Chance(.3);
    const double air = r.Range(.04, .18);
    Rng own(static_cast<uint32_t>(r() * 4294967295.0)); // what is gone does not move what is left
    const auto Take = [&](double at) {
      One o{};
      o.s = &SpinesOf(row)[static_cast<size_t>(k)];
      o.foot = (row + 1) * kTall;
      if (++k == kBooksInARow) { k = 0; row = (row + 1) % kBookRows; }
      o.x = at;
      o.wide = o.s->x1 - o.s->x0;
      o.high = std::min(o.s->high, room - .012);
      o.in = own.Range(0, .009);
      if (own.Chance(.05)) o.in += .02;
      o.deep = std::min(deep - o.in - .004, own.Range(.11, .185));
      o.k = static_cast<float>(std::min(1.0, tone * own.Range(.86, 1.03)));
      o.paper = static_cast<float>(own.Range(.72, 1.05));
      return o;
    };
    if (lying && to - x > .20) {
      const int n = 2 + own.Int(4);
      double y = 0, end = x;
      for (int i = 0; i < n; ++i) {
        One o = Take(x + own.Range(0, .015));
        if (o.x + o.high > to || y + o.wide > room - .03) break;
        if (here) Lies(o, y);
        y += o.wide;
        end = std::max(end, o.x + o.high);
      }
      x = end + .012;
      continue;
    }
    run.clear();
    for (double at = x;;) {
      const One o = Take(at);
      if (at + o.wide > to) break;
      run.push_back(o);
      at += o.wide;
    }
    double end = run.empty() ? to : run.back().x + run.back().wide;
    if (!run.empty() && own.Chance(.45)) { // the next one has fallen against it
      One o = Take(0);
      const double a = own.Range(.12, .34);
      o.lean = a;
      o.x = end + o.high * std::sin(a) + .001;
      if (o.x + o.wide < x1 && run.back().high > o.high * std::cos(a) - .012) { if (here) Stands(o, nullptr, nullptr); end = o.x + o.wide; }
    }
    if (here) for (size_t i = 0; i < run.size(); ++i) Stands(run[i], i ? &run[i - 1] : nullptr, i + 1 < run.size() ? &run[i + 1] : nullptr);
    x = std::max(end, here ? end : to) + (gap ? air : .004);
  }
}

void GoodsRow(Piece& p, const Base& q, double x0, double x1, double room, double deep, int row, double there, Rng& r, Tint tint, double tone, bool round) {
  const std::vector<Good>& all = GoodsOf(row);
  Writer w = W(p, Surface::Goods);
  Standing_ s{w, ((row & 3) + 1) * kTall - .0006};
  size_t k = static_cast<size_t>(r.Int(static_cast<int>(all.size())));
  while (k && all[k].stand == all[k - 1].stand) --k;
  struct Put { size_t first, end; double x, z, d, top, wide, turn, dust; bool behind, seen; };
  std::vector<Put> here;
  double x = x0 + r.Range(0, .03);
  for (size_t missed = 0; missed < all.size();) {
    double a = 1e9, b = -1e9, top = 0, back = 0;
    size_t end = k;
    for (; end < all.size() && all[end].stand == all[k].stand; ++end) {
      const Good& g = all[end];
      a = std::min(a, g.x - g.half);
      b = std::max(b, g.x + g.half);
      top = std::max(top, g.y1);
      back = std::max(back, g.kind == Good::Packet ? std::min(.075, std::max(.042, g.half * 1.1)) : g.kind == Good::Box ? (g.half < .045 ? 2 * g.half : .17) : g.kind == Good::House ? 2.2 * g.half * .8 : 2 * g.half);
    }
    const size_t first = k;
    k = end < all.size() ? end : 0;
    if (top > room - .008) { missed += end - first; continue; } // too high for this board
    if (x + (b - a) > x1) break;
    missed = 0;
    const double luck = r(), other = r(), in = r.Range(.003, .020), dust = r.Range(.88, 1.06), turn = r.Range(-.028, .028), d = std::min(back, deep - in);
    const bool front = luck < there;
    if (d > .03) for (int behind = 0; behind < 2; ++behind) {
      const double z = -in - d * (.5 + behind) - .012 * behind;
      if (behind ? z - d / 2 < -deep || other > (front ? .75 : .45) * there : !front) continue;
      if (behind && front && q.o.y > 1.15) continue; // the first one hides it
      here.push_back({first, end, x - a, z, d, top, b - a, turn, dust, behind > 0, behind > 0 && front});
    }
    x += b - a + (row > 1 ? .018 : .003);
  }
  const auto Beside = [&](const Put& o, double at) { // does something as high and as far forward stand against this side?
    for (const Put& e : here) { const double l = e.x + all[e.first].x - all[e.first].half; if (&e != &o && (at < l + e.wide / 2 ? l - at : at - l - e.wide) < .006 && std::abs(at - l - e.wide / 2) < e.wide / 2 + .006 && e.top >= o.top - .0005 && e.z + e.d / 2 > o.z + o.d / 2 - .004 && e.z - e.d / 2 < o.z - o.d / 2 + .02) return true; }
    return false;
  };
  for (const Put& o : here) {
    Paint(w, tint, o.dust * tone);
    const bool flat = all[o.first].kind == Good::Packet;
    const double l = o.x + all[o.first].x - all[o.first].half;
    const bool left = !flat || !Beside(o, l), right = !flat || !Beside(o, l + o.wide);
    for (size_t i = o.first; i < o.end; ++i) {
      const Good& g = all[i];
      const Base at = q.On(o.x + g.x, 0, o.z).Turned(g.kind == Good::Packet || g.kind == Good::Box ? o.turn : 0);
      const bool lid = q.o.y + g.y1 < kEye;
      const int sides = std::max(o.behind ? 6 : 8, static_cast<int>(RoundEnough(g.half, 8) * (o.behind ? .5 : .72)));
      switch (g.kind) {
        case Good::Packet: case Good::Box: s.Cuboid(at, g, o.d, lid, left, right); break;
        case Good::Turned: s.Turned(at, g, o.seen ? g.y1 * .45 : -1, sides, round); break;
        case Good::Globe: s.Sphere(at, g, std::max(sides, 8), round); break;
        default: s.House(at, g, o.d); break;
      }
    }
  }
}

} // namespace parts
} // namespace mesh
} // namespace yr
