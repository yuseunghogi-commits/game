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
inline int Px(int usual) { return Side() > 0 ? Side() : usual; }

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
