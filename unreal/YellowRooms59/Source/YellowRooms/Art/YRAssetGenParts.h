// What the textures and sounds of all levels are made with: noise that tiles, strokes, knocks and echoes.
// Private to the generator.
#pragma once

#include "YRAssetGen.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <utility>

// Windows headers, which the editor brings along, define these two as nothing
#undef near
#undef far

namespace yrart {
namespace parts {

constexpr double kPi = 3.14159265358979323846;

inline double Hash2(int x, int y, uint32_t seed) {
  uint32_t h = static_cast<uint32_t>(x) * 374761393u + static_cast<uint32_t>(y) * 668265263u + seed * 2246822519u;
  h = (h ^ (h >> 13)) * 1274126177u;
  h ^= h >> 16;
  return h / 4294967296.0;
}

/** Tileable value noise on an integer period. */
inline double TileNoise(double x, double y, int period, uint32_t seed) {
  const int xi = static_cast<int>(std::floor(x)), yi = static_cast<int>(std::floor(y));
  const double xf = x - xi, yf = y - yi;
  const double u = xf * xf * (3 - 2 * xf), v = yf * yf * (3 - 2 * yf);
  auto M = [&](int n) { return ((n % period) + period) % period; };
  const double a = Hash2(M(xi), M(yi), seed), b = Hash2(M(xi + 1), M(yi), seed);
  const double c = Hash2(M(xi), M(yi + 1), seed), d = Hash2(M(xi + 1), M(yi + 1), seed);
  return a + (b - a) * u + (c - a) * v + (a - b - c + d) * u * v;
}

/** Tileable fractal noise; x, y in [0, 1) tile space. */
inline double Fbm(double x, double y, int basePeriod, int octaves, uint32_t seed) {
  double sum = 0, amp = 1, norm = 0;
  int p = basePeriod;
  for (int o = 0; o < octaves; ++o) {
    sum += amp * TileNoise(x * p, y * p, p, seed + static_cast<uint32_t>(o) * 17u);
    norm += amp;
    amp *= 0.5;
    p *= 2;
  }
  return sum / norm;
}

/**
 * Even grain, a texel or two wide, about 0 (deviation 0.11). Fbm this fine shows its lattice as a
 * weave, like cloth; this has none. Tiles.
 */
inline double Grain(double u, double v, int size, uint32_t seed) {
  const int x = static_cast<int>(u * size), y = static_cast<int>(v * size);
  double sum = 0;
  for (int j = -1; j <= 1; ++j)
    for (int i = -1; i <= 1; ++i) sum += (i ? 1 : 2) * (j ? 1 : 2) * Hash2((x + i + size) % size, (y + j + size) % size, seed);
  return sum / 16 - 0.5;
}

inline double Smooth(double a, double b, double x) {
  const double t = std::min(1.0, std::max(0.0, (x - a) / (b - a)));
  return t * t * (3 - 2 * t);
}

inline uint8_t To8(double v) { return static_cast<uint8_t>(std::min(255.0, std::max(0.0, v))); }

/**
 * What a texel is besides its colour: how far it stands out of the surface (mm) and how rough it is. A surface says so with
 * Lay() while it works out the colour, from the same joints, threads and grains, so that the two can never come apart.
 */
struct Lie { double mm = 0, rough = -1; };
inline Lie& Here() { static thread_local Lie l; return l; }
inline void Lay(double mm, double rough) { Here() = {mm, std::min(1.0, std::max(.04, rough))}; }

/** Side of a tile in texels: `usual`, or what DrawSurface asked for (0: the usual). */
inline int& Side() { static thread_local int side = 0; return side; }
/** What a texel of the picture in hand measures, the tile being 1. */
inline double& Texel() { static thread_local double texel = 1 / 1024.0; return texel; }
inline int Px(int usual) { const int side = Side() > 0 ? Side() : usual; Texel() = 1.0 / side; return side; }
/** How much of a texel an edge covers that is `d` away (the tile being 1; below 0 one is inside): sharp at any size, never jagged. */
inline double Cover(double d) { return std::min(1.0, std::max(0.0, .5 - d / Texel())); }
/** The same for a line `wide` across whose middle is `d` away: one thinner than a texel fades instead of breaking up. */
inline double Hair(double d, double wide) { return std::min(1.0, std::max(0.0, .5 + (wide / 2 - d) / Texel())) * std::min(1.0, .15 + .85 * wide / Texel()); }

inline Image Make(int w, int h, bool linear, const std::function<void(int, int, double&, double&, double&)>& fn) {
  Image img;
  img.w = w; img.h = h; img.channels = 3; img.linear = linear;
  img.px.resize(static_cast<size_t>(w) * h * 3);
  Here() = Lie();
  if (Side() > 0) { img.mm.resize(static_cast<size_t>(w) * h); img.rough.resize(static_cast<size_t>(w) * h); }
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x) {
      double r = 0, g = 0, b = 0;
      fn(x, y, r, g, b);
      uint8_t* p = &img.px[(static_cast<size_t>(y) * w + x) * 3];
      p[0] = To8(r); p[1] = To8(g); p[2] = To8(b);
      if (!img.mm.empty()) { const size_t i = static_cast<size_t>(y) * w + x; img.mm[i] = static_cast<float>(Here().mm); img.rough[i] = static_cast<float>(Here().rough); }
    }
  if (Here().rough < 0) { img.mm.clear(); img.rough.clear(); } // it said nothing of itself
  return img;
}

/** The same picture with a fourth channel. */
inline Image Keyed(Image img, const std::vector<uint8_t>& key) {
  std::vector<uint8_t> px;
  px.reserve(key.size() * 4);
  for (size_t i = 0; i < key.size(); ++i) { px.insert(px.end(), img.px.begin() + static_cast<std::ptrdiff_t>(i * 3), img.px.begin() + static_cast<std::ptrdiff_t>(i * 3 + 3)); px.push_back(key[i]); }
  img.px = std::move(px);
  img.channels = 4;
  return img;
}

inline void Put32(std::vector<uint8_t>& o, uint32_t v) { o.push_back(v >> 24); o.push_back((v >> 16) & 255); o.push_back((v >> 8) & 255); o.push_back(v & 255); }
inline void Put32le(std::vector<uint8_t>& o, uint32_t v) { o.push_back(v & 255); o.push_back((v >> 8) & 255); o.push_back((v >> 16) & 255); o.push_back(v >> 24); }
inline void Put16le(std::vector<uint8_t>& o, uint16_t v) { o.push_back(v & 255); o.push_back(v >> 8); }
inline uint32_t Get32(const uint8_t* p) { return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3]; }

inline void Chunk(std::vector<uint8_t>& o, const char* type, const std::vector<uint8_t>& data) {
  Put32(o, static_cast<uint32_t>(data.size()));
  std::vector<uint8_t> td(type, type + 4);
  td.insert(td.end(), data.begin(), data.end());
  o.insert(o.end(), td.begin(), td.end());
  Put32(o, Crc32(td.data(), td.size()));
}

/** Tileable value noise with its own period each way: long streaks. */
inline double Streak(double u, double v, int across, int down, uint32_t seed) {
  const double x = u * across, y = v * down;
  const int xi = static_cast<int>(std::floor(x)), yi = static_cast<int>(std::floor(y));
  const double xf = x - xi, yf = y - yi, a = xf * xf * (3 - 2 * xf), b = yf * yf * (3 - 2 * yf);
  auto at = [&](int i, int j) { return Hash2(((i % across) + across) % across, ((j % down) + down) % down, seed); };
  return (at(xi, yi) * (1 - a) + at(xi + 1, yi) * a) * (1 - b) + (at(xi, yi + 1) * (1 - a) + at(xi + 1, yi + 1) * a) * b;
}

/** Pores and grains, one candidate per cell of an n x n grid: 0 away from them, 1 in their middle. */
inline double Specks(double u, double v, int n, double share, double size, uint32_t seed) {
  const int i = static_cast<int>(u * n), j = static_cast<int>(v * n);
  if (Hash2(i, j, seed) > share) return 0;
  const double cx = 0.3 + 0.4 * Hash2(i, j, seed + 1), cy = 0.3 + 0.4 * Hash2(i, j, seed + 2), r = size * (0.5 + 0.5 * Hash2(i, j, seed + 3));
  return 1 - Smooth(r * 0.6, r, std::hypot(u * n - i - cx, v * n - j - cy));
}

/** One of many small things strewn over a tile: a pore, a stone, a grain. */
struct Bit {
  double in = 0;             // how much of the texel it covers
  double dome = 0;           // 0 along its edge, 1 in its middle
  double tone = 0, kind = 0; // two numbers of its own
  double size = 0;           // its radius, the tile being 1
};
/**
 * What of them lies at a point. At most one to a cell of an n x n grid, anywhere in it; `share` of the cells have one, and the
 * largest is `size` cells in radius (below .6), most far smaller. None is round: `Pores` are drawn out and dented, `Stones` have
 * corners. Tiles.
 */
inline Bit Strewn(double u, double v, int n, double share, double size, uint32_t seed, bool corners, double dents = 1) {
  Bit best;
  const double x = u * n, y = v * n, texel = Texel() * n;
  const int ci = static_cast<int>(std::floor(x)), cj = static_cast<int>(std::floor(y));
  for (int j = cj - 1; j <= cj + 1; ++j) for (int i = ci - 1; i <= ci + 1; ++i) {
    const int a = (i % n + n) % n, b = (j % n + n) % n;
    if (Hash2(a, b, seed) > share) continue;
    const double luck = Hash2(a, b, seed + 1), r = size * (.20 + .80 * luck * luck * luck);
    const double dx = x - i - Hash2(a, b, seed + 2), dy = y - j - Hash2(a, b, seed + 3), reach = 1.5 * r + texel;
    if (dx * dx + dy * dy > reach * reach) continue;
    const double turn = 2 * kPi * Hash2(a, b, seed + 4), c = std::cos(turn), s = std::sin(turn), thin = .72 + .28 * Hash2(a, b, seed + 5);
    const double p = (dx * c + dy * s) / r * thin, q = (dy * c - dx * s) / r / thin;
    double t; // how far inside, its radius being 1
    if (corners) {
      t = 9;
      for (int k = 0; k < 6; ++k) { // as many faces as a stone broken small has, no two as far out
        const double way = kPi / 3 * (k + .8 * (Hash2(a * 7 + k, b, seed + 6) - .5)), out = .70 + .34 * Hash2(a * 7 + k, b, seed + 7);
        t = std::min(t, out - p * std::cos(way) - q * std::sin(way));
      }
    } else {
      const double way = std::atan2(q, p);
      t = 1 + dents * (.15 * std::sin(2 * way + 6.28 * Hash2(a, b, seed + 6)) + .12 * std::sin(3 * way + 6.28 * Hash2(a, b, seed + 7)) + .07 * std::sin(5 * way + 6.28 * Hash2(a, b, seed + 8))) - std::sqrt(p * p + q * q);
    }
    const double in = std::min(1.0, std::max(0.0, .5 + t * r / texel));
    if (in > best.in) { best.in = in; best.dome = std::min(1.0, std::max(0.0, t)); best.tone = Hash2(a, b, seed + 9); best.kind = Hash2(a, b, seed + 10); best.size = r / n; }
  }
  return best;
}
inline Bit Pores(double u, double v, int n, double share, double size, uint32_t seed) { return Strewn(u, v, n, share, size, seed, false); }
inline Bit Stones(double u, double v, int n, double share, double size, uint32_t seed) { return Strewn(u, v, n, share, size, seed, true); }
inline Bit Drops(double u, double v, int n, double share, double size, uint32_t seed) { return Strewn(u, v, n, share, size, seed, false, .28); } // what fell there wet

/** The plate of a cracked skin, or the stone among packed ones, that a point lies in; n x n of them to a tile. */
struct Plate {
  double edge = 0;  // how far its nearest edge is, the tile being 1
  double x = 0, y = 0; // from its middle
  double nx = 0, ny = 0; // from the middle of the one beyond that edge
  int a = 0, b = 0;    // which one
};
inline Plate Packed(double u, double v, int n, uint32_t seed, double stray = .8) {
  const double x = u * n, y = v * n;
  const int ci = static_cast<int>(std::floor(x)), cj = static_cast<int>(std::floor(y));
  double px[25], py[25], best = 99;
  int at = 0, k = 0, bi = 0, bj = 0;
  for (int j = cj - 2; j <= cj + 2; ++j) for (int i = ci - 2; i <= ci + 2; ++i, ++k) {
    const int a = (i % n + n) % n, b = (j % n + n) % n;
    px[k] = i + .5 + stray * (Hash2(a, b, seed) - .5) - x; py[k] = j + .5 + stray * (Hash2(a, b, seed + 1) - .5) - y;
    const double d = px[k] * px[k] + py[k] * py[k];
    if (d < best) { best = d; at = k; bi = a; bj = b; }
  }
  double edge = 99, reach = 1e9;
  const double own = std::sqrt(best);
  int next = at;
  for (k = 0; k < 25; ++k) {
    if (k == at || px[k] * px[k] + py[k] * py[k] > reach) continue; // too far off to come nearer than what there is
    const double dx = px[k] - px[at], dy = py[k] - py[at], l = std::sqrt(dx * dx + dy * dy);
    const double d = l > 1e-9 ? ((px[k] + px[at]) * dx + (py[k] + py[at]) * dy) / (2 * l) : 99;
    if (d < edge) { edge = d; next = k; reach = (own + 2 * edge) * (own + 2 * edge); }
  }
  Plate p;
  p.edge = edge / n; p.x = -px[at] / n; p.y = -py[at] / n; p.nx = -px[next] / n; p.ny = -py[next] / n; p.a = bi; p.b = bj;
  return p;
}

/** The face of a sawn board: rings cut at a slant, so that they close to arches here and run straight there, bent round its knots. */
struct Sawn {
  double ring = 0;  // 0 pale early wood … 1 dark late wood
  double knot = 0;  // 1 in a knot
  double fibre = 0; // about 0: the finest threads
};
/** `u` along the board (it closes at 1), `b` across it in mm from its middle, `length` of the tile in mm; `knots` it may have at the most. */
inline Sawn SawnFace(double u, double b, double length, int threads, uint32_t seed, int knots = 2) {
  Sawn s;
  const auto Wave = [&](int n, uint32_t salt) { return TileNoise(u * n, .37 * n, n, seed + salt) - .5; };
  const double heart = 110 * (Hash2(1, 1, seed) - .5) + 26 * Wave(3, 1) + 7 * Wave(9, 2);
  double deep = 16 + 34 * (Wave(3, 3) + .5) + 9 * Wave(8, 4), shift = 0;
  for (int k = 0; k < knots; ++k) {
    if (Hash2(k, 2, seed) > .55) continue;
    double du = u - Hash2(k, 3, seed);
    du -= std::floor(du + .5);
    const double r = 5 + 9 * Hash2(k, 4, seed), x = du * length, y = b - 90 * (Hash2(k, 5, seed) - .5), d = std::sqrt(x * x * .55 + y * y) + 1.6 * (TileNoise(x * .22 + 50, y * .22 + 50, 4096, seed + 9) - .5);
    shift += 2.6 * r * std::exp(-(x * x / (20 * r * r) + y * y / (4.5 * r * r)));
    if (d < r) { s.knot = std::max(s.knot, Smooth(r, r - 1.6, d)); s.ring = std::max(s.ring, .5 + .5 * std::sin(d * 2.4)); }
  }
  const double t = (std::sqrt((b - heart) * (b - heart) + deep * deep) + shift) / 4.6 + .9 * (TileNoise(u * 14, b * .06 + 30, 14, seed + 5) - .5), saw = t - std::floor(t);
  if (s.knot <= 0) s.ring = saw * saw * saw * Smooth(1, .90, saw) * 1.25;
  s.fibre = .6 * (Streak(u, (b + 600) / 1200, 22, threads, seed + 6) - .5) + .4 * (Streak(u, (b + 600) / 1200, 60, threads * 2, seed + 7) - .5);
  return s;
}

/** The topmost shoot of a bed of moss at a point, each a little star of pointed leaves seen from above. */
struct Shoot {
  double high = 0, along = 1; // how high it stands there (0 to 1), and how far out along a leaf that is
  double luck = 0;            // a number of its own
};
inline Shoot Shoots(double u, double v, int n, double wide, uint32_t seed) {
  Shoot best;
  const int i = static_cast<int>(std::floor(u * n)), j = static_cast<int>(std::floor(v * n));
  for (int b = j - 1; b <= j + 1; ++b) for (int a = i - 1; a <= i + 1; ++a) {
    const int ta = (a % n + n) % n, tb = (b % n + n) % n;
    const double dx = u * n - a - .15 - .7 * Hash2(ta, tb, seed), dy = v * n - b - .15 - .7 * Hash2(ta, tb, seed + 1), r = wide * (.7 + .6 * Hash2(ta, tb, seed + 2));
    const double d = std::sqrt(dx * dx + dy * dy) / r;
    if (d >= 1) continue;
    const int leaves = 6 + static_cast<int>(3 * Hash2(ta, tb, seed + 3));
    const double turn = std::atan2(dy, dx) / (2 * kPi) * leaves + Hash2(ta, tb, seed + 4), off = std::abs(turn - std::floor(turn) - .5) * 2; // 0 on a leaf's rib, 1 between two
    const double leaf = std::min(1.0, d / .28) * off; // they grow from one heart, and end in points
    if (leaf > 1.08 * (1 - d) + .10) continue;
    const double high = (.45 + .55 * Hash2(ta, tb, seed + 5)) * (1 - .55 * d) * (1 - .30 * leaf);
    if (high > best.high) best = {high, d, Hash2(ta, tb, seed + 6)};
  }
  return best;
}

/** Scratches, one to a cell at most: how much of one crosses the texel. `size` is the longest, in cells (below 1); `wide` is of the tile. */
inline double Scratched(double u, double v, int n, double share, double size, double wide, uint32_t seed, double way = 0, double spread = kPi) {
  const double x = u * n, y = v * n;
  const int ci = static_cast<int>(std::floor(x)), cj = static_cast<int>(std::floor(y));
  double best = 0;
  for (int j = cj - 1; j <= cj + 1; ++j) for (int i = ci - 1; i <= ci + 1; ++i) {
    const int a = (i % n + n) % n, b = (j % n + n) % n;
    if (Hash2(a, b, seed) > share) continue;
    const double turn = way + spread * (Hash2(a, b, seed + 1) - .5), l = size * (.2 + .8 * Hash2(a, b, seed + 2)) / 2;
    const double dx = x - i - Hash2(a, b, seed + 3), dy = y - j - Hash2(a, b, seed + 4), along = dx * std::cos(turn) + dy * std::sin(turn);
    if (std::abs(along) > l) continue;
    const double off = std::abs(dy * std::cos(turn) - dx * std::sin(turn) + .06 * l * (along * along / (l * l) - .5) * (Hash2(a, b, seed + 5) - .5) * 4) / n; // hardly ever quite straight
    best = std::max(best, Hair(off, wide) * (.35 + .65 * Hash2(a, b, seed + 6)) * std::min(1.0, 4 * (1 - std::abs(along) / l)));
  }
  return best;
}

using Line = std::vector<std::pair<double, double>>;
inline double Segment(double px, double py, double ax, double ay, double bx, double by) {
  const double dx = bx - ax, dy = by - ay, l2 = dx * dx + dy * dy, t = l2 > 0 ? std::min(1.0, std::max(0.0, ((px - ax) * dx + (py - ay) * dy) / l2)) : 0;
  return std::hypot(px - ax - t * dx, py - ay - t * dy);
}
struct Pt { double x, y; };
inline Pt Bow(Pt a, Pt b, Pt c, double t) { const double s = 1 - t; return {s * s * a.x + 2 * s * t * b.x + t * t * c.x, s * s * a.y + 2 * s * t * b.y + t * t * c.y}; }
/** Distance to a bow from a over b to c, and how far along it the nearest point is. */
inline double ToBow(Pt q, Pt a, Pt b, Pt c, double* along = nullptr) {
  double best = 1e9;
  constexpr int n = 14;
  Pt p = a;
  for (int k = 1; k <= n; ++k) {
    const Pt e = Bow(a, b, c, static_cast<double>(k) / n);
    const double dx = e.x - p.x, dy = e.y - p.y, l2 = dx * dx + dy * dy, t = l2 > 0 ? std::min(1.0, std::max(0.0, ((q.x - p.x) * dx + (q.y - p.y) * dy) / l2)) : 0;
    const double d = std::hypot(q.x - p.x - t * dx, q.y - p.y - t * dy);
    if (d < best) { best = d; if (along) *along = (k - 1 + t) / n; }
    p = e;
  }
  return best;
}
struct Rgb { double r, g, b; };
inline Rgb Mix(Rgb a, Rgb b, double t) { return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t}; }
inline double In(double d, double soft = .006) { return 1 - Smooth(-soft, soft, d); } // 1 where d is below 0
inline double Rect(double x, double y, double x0, double y0, double x1, double y1) { return std::max(std::max(x0 - x, x - x1), std::max(y0 - y, y - y1)); }
inline double ToSrgb(double x) { return x <= 0.0031308 ? 12.92 * x : 1.055 * std::pow(x, 1 / 2.4) - 0.055; }

/** One knock on steel: a click, a few ringing partials and a dull body, added at `at` seconds. */
inline void Knock(std::vector<double>& v, int rate, double at, double gain, double pitch, double ring, double body, uint32_t seed) {
  const double partial[] = {1.0, 1.83, 2.94, 4.31}, share[] = {0.42, 0.30, 0.20, 0.12};
  uint32_t st = seed * 2654435761u + 12345u;
  double lp = 0;
  for (size_t i = static_cast<size_t>(at * rate), j = 0; i < v.size(); ++i, ++j) {
    const double t = static_cast<double>(j) / rate;
    if (t > 1.2) break;
    st = st * 1664525u + 1013904223u;
    const double w = (st >> 8) / 16777216.0 - 0.5;
    lp += 0.35 * (w - lp);
    double x = 1.6 * lp * std::exp(-t * 420);
    for (int k = 0; k < 4; ++k) x += share[k] * std::sin(2 * kPi * pitch * partial[k] * t + k) * std::exp(-t * (1 + 0.6 * k) / ring);
    x += body * std::sin(2 * kPi * 92 * t) * std::exp(-t * 26);
    v[i] += gain * x * std::min(1.0, static_cast<double>(j) / 24);
  }
}
/** The same sounds again out of the hall, duller each time; then to samples, ending on silence. */
inline Sound InHall(std::vector<double> v, int rate, double wet, double level) {
  const std::vector<double> dry = v;
  const double at[] = {0.079, 0.167, 0.281, 0.43}, gain[] = {0.5, 0.36, 0.22, 0.12};
  for (int e = 0; e < 4; ++e) {
    double lp = 0;
    const size_t off = static_cast<size_t>(at[e] * rate);
    for (size_t i = off; i < v.size(); ++i) { lp += 0.32 / (1 + e) * (dry[i - off] - lp); v[i] += wet * gain[e] * lp; }
  }
  Sound s;
  s.rate = rate;
  const size_t n = v.size(), tail = 960;
  s.samples.resize(n);
  for (size_t i = 0; i < n; ++i) {
    const double out = i + tail > n ? static_cast<double>(n - 1 - i) / tail : 1;
    s.samples[i] = static_cast<int16_t>(std::lround(std::max(-1.0, std::min(1.0, v[i] * out * level)) * 32767));
  }
  return s;
}
/** A small loudspeaker: a tone with its odd partials, clipped at both ends without a click. */
inline void Beep(std::vector<double>& v, int rate, double at, double len, double hz, double loud) {
  const size_t from = static_cast<size_t>(at * rate), n = static_cast<size_t>(len * rate);
  for (size_t i = 0; i < n && from + i < v.size(); ++i) {
    const double t = static_cast<double>(i) / rate, edge = std::min(1.0, std::min(t, len - t) / 0.004), a = 2 * kPi * hz * t;
    v[from + i] += 0.5 * loud * edge * (std::sin(a) + 0.33 * std::sin(3 * a) + 0.18 * std::sin(5 * a));
  }
}

/** One string or tine: partials that die away, wrapped round the end of a loop. */
inline void Pluck(std::vector<double>& v, int rate, double at, double hz, double loud, double hold) {
  static const double share[] = {1, .42, .22, .10, .05};
  const size_t n = v.size(), len = static_cast<size_t>(hold * 3.2 * rate), from = static_cast<size_t>(at * rate);
  for (size_t j = 0; j < len; ++j) {
    const double t = static_cast<double>(j) / rate;
    double x = 0;
    for (int k = 0; k < 5; ++k) x += share[k] * std::sin(2 * kPi * hz * (k + 1) * (1 + .0004 * k * k) * t) * std::exp(-t * (1 + .7 * k) / hold);
    v[(from + j) % n] += loud * x * std::min(1.0, t / .006) * std::min(1.0, (len - j) / (.02 * rate));
  }
}
inline double Hz(int note) { return 440 * std::pow(2.0, (note - 69) / 12.0); }
inline Sound Shut(std::vector<double> v, int rate, double level) {
  Sound s;
  s.rate = rate;
  s.samples.resize(v.size());
  for (size_t i = 0; i < v.size(); ++i) s.samples[i] = static_cast<int16_t>(std::lround(std::max(-1.0, std::min(1.0, v[i] * level)) * 32767));
  return s;
}

/** What lies round one pitch of a noise; `q` small for a narrow band. */
struct Band { double a = 0, b = 0; double operator()(double x, double hz, double q, int rate) { const double f = 2 * std::sin(kPi * std::min(hz, rate / 6.5) / rate); a += f * (x - q * a - b); b += f * a; return a; } };
struct Whiten { uint32_t st; double operator()() { st = st * 1664525u + 1013904223u; return (st >> 8) / 16777216.0 - .5; } };
/** The same again and again out of a large, far room, round the end of the loop. */
inline void Far(std::vector<double>& v, int rate, double soft, double wet) {
  const size_t n = v.size();
  std::vector<double> dry = v;
  double lp = 0;
  for (int pass = 0; pass < 2; ++pass) for (size_t i = 0; i < n; ++i) { lp += soft * (dry[i] - lp); if (pass) v[i] = lp; }
  dry = v;
  const double at[] = {.061, .113, .187, .271, .389, .523, .701}, gain[] = {.60, .52, .44, .36, .28, .20, .14};
  for (int e = 0; e < 7; ++e) { const size_t off = static_cast<size_t>(at[e] * rate); for (size_t i = 0; i < n; ++i) v[i] += wet * gain[e] * dry[(i + n - off) % n]; }
}
inline double Peak(const std::vector<double>& v) { double m = 1e-9; for (double x : v) m = std::max(m, std::abs(x)); return m; }

/** A bed of noise whose end runs into its beginning. */
inline std::vector<double> Bed(int rate, int seconds, const std::function<double(double, size_t)>& at) {
  const size_t n = static_cast<size_t>(seconds) * static_cast<size_t>(rate), fade = static_cast<size_t>(rate);
  std::vector<double> raw(n + fade), v(n);
  for (size_t i = 0; i < raw.size(); ++i) raw[i] = at(static_cast<double>(i % n) / rate, i);
  for (size_t i = 0; i < n; ++i) {
    const double t = static_cast<double>(i) / static_cast<double>(fade);
    v[i] = i < fade ? raw[i] * std::sqrt(t) + raw[n + i] * std::sqrt(1 - t) : raw[i];
  }
  return v;
}
/** `soft`: how much of the hiss is left, 1 all of it. */
inline Sound Looped(std::vector<double> v, int rate, double peak, double soft = 1) {
  for (int pole = 0; pole < 2 && soft < 1; ++pole) { // twice round, so that the end still meets the beginning
    double lp = 0;
    for (int round = 0; round < 2; ++round) for (size_t i = 0; i < v.size(); ++i) { lp += soft * (v[i] - lp); if (round) v[i] = lp; }
  }
  double mean = 0;
  for (double x : v) mean += x / static_cast<double>(v.size());
  for (double& x : v) x -= mean;
  Sound s = Shut(v, rate, peak / Peak(v));
  s.loop = true;
  return s;
}

} // namespace parts
} // namespace yrart
