#include "YRAssetGen.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>

namespace yrart {

namespace {

constexpr double kPi = 3.14159265358979323846;

double Hash2(int x, int y, uint32_t seed) {
  uint32_t h = static_cast<uint32_t>(x) * 374761393u + static_cast<uint32_t>(y) * 668265263u + seed * 2246822519u;
  h = (h ^ (h >> 13)) * 1274126177u;
  h ^= h >> 16;
  return h / 4294967296.0;
}

/** Tileable value noise on an integer period. */
double TileNoise(double x, double y, int period, uint32_t seed) {
  const int xi = static_cast<int>(std::floor(x)), yi = static_cast<int>(std::floor(y));
  const double xf = x - xi, yf = y - yi;
  const double u = xf * xf * (3 - 2 * xf), v = yf * yf * (3 - 2 * yf);
  auto M = [&](int n) { return ((n % period) + period) % period; };
  const double a = Hash2(M(xi), M(yi), seed), b = Hash2(M(xi + 1), M(yi), seed);
  const double c = Hash2(M(xi), M(yi + 1), seed), d = Hash2(M(xi + 1), M(yi + 1), seed);
  return a + (b - a) * u + (c - a) * v + (a - b - c + d) * u * v;
}

/** Tileable fractal noise; x, y in [0, 1) tile space. */
double Fbm(double x, double y, int basePeriod, int octaves, uint32_t seed) {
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
double Grain(double u, double v, int size, uint32_t seed) {
  const int x = static_cast<int>(u * size), y = static_cast<int>(v * size);
  double sum = 0;
  for (int j = -1; j <= 1; ++j)
    for (int i = -1; i <= 1; ++i) sum += (i ? 1 : 2) * (j ? 1 : 2) * Hash2((x + i + size) % size, (y + j + size) % size, seed);
  return sum / 16 - 0.5;
}

double Smooth(double a, double b, double x) {
  const double t = std::min(1.0, std::max(0.0, (x - a) / (b - a)));
  return t * t * (3 - 2 * t);
}

uint8_t To8(double v) { return static_cast<uint8_t>(std::min(255.0, std::max(0.0, v))); }

Image Make(int w, int h, bool linear, const std::function<void(int, int, double&, double&, double&)>& fn) {
  Image img;
  img.w = w; img.h = h; img.channels = 3; img.linear = linear;
  img.px.resize(static_cast<size_t>(w) * h * 3);
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x) {
      double r = 0, g = 0, b = 0;
      fn(x, y, r, g, b);
      uint8_t* p = &img.px[(static_cast<size_t>(y) * w + x) * 3];
      p[0] = To8(r); p[1] = To8(g); p[2] = To8(b);
    }
  return img;
}

void Put32(std::vector<uint8_t>& o, uint32_t v) { o.push_back(v >> 24); o.push_back((v >> 16) & 255); o.push_back((v >> 8) & 255); o.push_back(v & 255); }
void Put32le(std::vector<uint8_t>& o, uint32_t v) { o.push_back(v & 255); o.push_back((v >> 8) & 255); o.push_back((v >> 16) & 255); o.push_back(v >> 24); }
void Put16le(std::vector<uint8_t>& o, uint16_t v) { o.push_back(v & 255); o.push_back(v >> 8); }
uint32_t Get32(const uint8_t* p) { return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3]; }

void Chunk(std::vector<uint8_t>& o, const char* type, const std::vector<uint8_t>& data) {
  Put32(o, static_cast<uint32_t>(data.size()));
  std::vector<uint8_t> td(type, type + 4);
  td.insert(td.end(), data.begin(), data.end());
  o.insert(o.end(), td.begin(), td.end());
  Put32(o, Crc32(td.data(), td.size()));
}

} // namespace

// ------------------------------------------------------------------ textures
Image Wallpaper() {
  // the prototype's 0.5 m tile, twice in each direction per 1.0 m texture
  const int S = 1024, bands = 12;
  const double bw = static_cast<double>(S) / bands;
  const double base[3] = {200, 186, 136};
  return Make(S, S, false, [&](int x, int y, double& r, double& g, double& b) {
    const double u = static_cast<double>(x) / S, v = static_cast<double>(y) / S;
    const int band = static_cast<int>(x / bw);
    const double bx = std::fmod(x, bw) / bw;
    double k = band % 2 == 0 ? 1.0 : 0.975;
    const double edge = std::min(bx, 1 - bx) * bw;
    k *= 1 - 0.05 * (1 - Smooth(0.6, 2.2, edge));
    if (band % 2 == 0) {
      const double rep = S / 24.0; // ~4 cm per motif
      const double cy = std::fmod(y + (band % 4 == 0 ? 0 : rep / 2), rep) / rep - 0.5;
      const double cx = bx - 0.5;
      const double halfH = 0.36, t = std::abs(cy) / halfH;
      if (t < 1) {
        const double wv = 0.12 * std::sqrt(1 - t * t) * (1 - 0.35 * t);
        const double dd = std::abs(cx) - wv;
        const double outline = 1 - Smooth(0.0, 0.035, std::abs(dd));
        k *= 1 - 0.045 * outline - 0.015 * (dd < 0 ? 1 : 0);
      }
      const double dy = std::abs(std::abs(cy) - 0.5) * rep, dx = std::abs(cx) * bw;
      k *= 1 - 0.05 * (1 - Smooth(1.2, 2.6, std::hypot(dx, dy)));
    } else {
      const double s1 = 1 - Smooth(0.4, 1.4, std::abs(bx - 0.3) * bw);
      const double s2 = 1 - Smooth(0.4, 1.4, std::abs(bx - 0.7) * bw);
      k *= 1 - 0.035 * (s1 + s2);
    }
    const double fib = Fbm(u, v, 128, 3, 11) - 0.5;
    const double blot = Fbm(u, v, 8, 3, 12) - 0.5;
    k *= 1 + 0.05 * fib + 0.05 * blot;
    const double warm = 1 + 0.03 * blot;
    r = base[0] * k * warm; g = base[1] * k; b = base[2] * k * (2 - warm);
  });
}

Image Carpet() {
  // the prototype's loop pile (64 x 80 loops per 0.4 m), at 0.8 m per texture
  const int S = 1024, rows = 128, cols = 160;
  return Make(S, S, false, [&](int x, int y, double& r, double& g, double& b) {
    const double u = static_cast<double>(x) / S, v = static_cast<double>(y) / S;
    const double ry = v * rows;
    const int row = static_cast<int>(std::floor(ry));
    const double rx = u * cols + (row % 2 == 0 ? 0 : 0.5);
    const int col = static_cast<int>(std::floor(rx));
    const double fx = rx - col - 0.5, fy = ry - row - 0.5;
    const double loop = 1 - Smooth(0.25, 0.62, std::hypot(fx * 1.25, fy * 1.6));
    const double h = Hash2(((col % cols) + cols) % cols, row % rows, 3);
    const double fleck = h < 0.08 ? 0.78 : h > 0.93 ? 1.18 : 1.0;
    const double fiber = Fbm(u, v, 256, 2, 21) - 0.5;
    const double mottle = Fbm(u, v, 8, 3, 22) - 0.5;
    const double k = (0.62 + 0.48 * loop) * fleck * (1 + 0.22 * fiber + 0.12 * mottle);
    const double grey = h > 0.5 && h < 0.56 ? 1 : 0;
    r = (138 - grey * 10) * k; g = (120 - grey * 4) * k; b = (88 + grey * 6) * k;
  });
}

Image CeilingTile() {
  const int S = 512;
  std::vector<float> fis(static_cast<size_t>(S) * S, 0.f);
  uint64_t seed = 7;
  auto Rnd = [&]() { seed = (seed * 16807) % 2147483647; return static_cast<double>(seed) / 2147483647.0; };
  for (int n = 0; n < 700; ++n) {
    double x = Rnd() * S, y = Rnd() * S, a = Rnd() * kPi * 2;
    const double len = 4 + Rnd() * 12;
    for (int s = 0; s < len; ++s) {
      a += (Rnd() - 0.5) * 0.9;
      x += std::cos(a); y += std::sin(a);
      const int xi = ((static_cast<int>(std::lround(x)) % S) + S) % S, yi = ((static_cast<int>(std::lround(y)) % S) + S) % S;
      float& f = fis[static_cast<size_t>(yi) * S + xi];
      f = std::max(f, static_cast<float>(0.5 + Rnd() * 0.5));
    }
  }
  return Make(S, S, false, [&](int x, int y, double& r, double& g, double& b) {
    const double u = static_cast<double>(x) / S, v = static_cast<double>(y) / S;
    const double e = std::min(std::min(x, S - 1 - x), std::min(y, S - 1 - y));
    double k = 1 - 0.16 * fis[static_cast<size_t>(y) * S + x];
    k *= Hash2(x, y, 5) < 0.012 ? 0.75 : 1;
    k *= 1 + 0.05 * (Fbm(u, v, 32, 3, 31) - 0.5);
    // the panel's bevelled edge, just inside the tee (the tee itself is geometry)
    k *= 0.86 + 0.14 * Smooth(0, 9, e);
    r = 218 * k; g = 208 * k; b = 178 * k;
  });
}

Image Lens() {
  const int W = 128, H = 256;
  return Make(W, H, false, [&](int x, int y, double& r, double& g, double& b) {
    const double u = (x + 0.5) / W, v = (y + 0.5) / H;
    const double l1 = std::exp(-std::pow((u - 0.33) / 0.09, 2)), l2 = std::exp(-std::pow((u - 0.67) / 0.09, 2));
    const double ends = Smooth(0.0, 0.12, std::min(v, 1 - v));
    const double prism = (((x + y) % 4 < 2) != ((x - y + 400) % 4 < 2)) ? 0.96 : 1.0;
    const double k = (0.86 + 0.14 * (l1 + l2) * ends) * prism * (0.9 + 0.1 * ends);
    r = 255 * k; g = 252 * k; b = 236 * k;
  });
}

Image Macro() {
  const int S = 256;
  return Make(S, S, true, [&](int x, int y, double& r, double& g, double& b) {
    const double u = static_cast<double>(x) / S, v = static_cast<double>(y) / S;
    r = Fbm(u, v, 4, 4, 41) * 255;
    g = Fbm(u, v, 6, 4, 42) * 255;
    b = (0.5 + 0.5 * (TileNoise(u * 24, v * 24, 24, 43) - 0.5) + 0.5 * (Fbm(u, v, 3, 3, 44) - 0.5)) * 255;
  });
}

// ------------------------------------------------------------------ textures, Level 1
namespace {

/** Tileable value noise with its own period each way: long streaks. */
double Streak(double u, double v, int across, int down, uint32_t seed) {
  const double x = u * across, y = v * down;
  const int xi = static_cast<int>(std::floor(x)), yi = static_cast<int>(std::floor(y));
  const double xf = x - xi, yf = y - yi, a = xf * xf * (3 - 2 * xf), b = yf * yf * (3 - 2 * yf);
  auto at = [&](int i, int j) { return Hash2(((i % across) + across) % across, ((j % down) + down) % down, seed); };
  return (at(xi, yi) * (1 - a) + at(xi + 1, yi) * a) * (1 - b) + (at(xi, yi + 1) * (1 - a) + at(xi + 1, yi + 1) * a) * b;
}

/** Pores and grains, one candidate per cell of an n x n grid: 0 away from them, 1 in their middle. */
double Specks(double u, double v, int n, double share, double size, uint32_t seed) {
  const int i = static_cast<int>(u * n), j = static_cast<int>(v * n);
  if (Hash2(i, j, seed) > share) return 0;
  const double cx = 0.3 + 0.4 * Hash2(i, j, seed + 1), cy = 0.3 + 0.4 * Hash2(i, j, seed + 2), r = size * (0.5 + 0.5 * Hash2(i, j, seed + 3));
  return 1 - Smooth(r * 0.6, r, std::hypot(u * n - i - cx, v * n - j - cy));
}

/** Trowelled concrete, worn matt: the tone of one point of the floor. */
double FloorTone(double u, double v) {
  const double soft = Fbm(u, v, 4, 6, 51) - 0.5, fine = Grain(u, v, 1024, 52);
  double k = 1 + 0.24 * soft + 0.26 * fine;
  k *= 1 - 0.28 * Specks(u, v, 110, 0.10, 0.34, 53);
  k *= 1 + 0.16 * Specks(u, v, 150, 0.12, 0.40, 57);
  return k;
}

using Line = std::vector<std::pair<double, double>>;
/** The characters as strokes in a unit box (y down), corners cut as on lettering made with tape. */
std::vector<Line> Character(int c) {
  constexpr double e = 0.30, d = 0.12, H = 0.5;
  const Line ring{{e, 0}, {1 - e, 0}, {1, d}, {1, 1 - d}, {1 - e, 1}, {e, 1}, {0, 1 - d}, {0, d}, {e, 0}};
  switch (c) {
    case 0: return {{{0, 1}, {0, d}, {e, 0}, {1 - e, 0}, {1, d}, {1, 1}}, {{0, 0.56}, {1, 0.56}}};
    case 1: return {{{0, H}, {1 - e, H}, {1, H - d}, {1, d}, {1 - e, 0}, {0, 0}, {0, 1}, {1 - e, 1}, {1, 1 - d}, {1, H + d}, {1 - e, H}}};
    case 2: return {{{1, 0.22}, {1, d}, {1 - e, 0}, {e, 0}, {0, d}, {0, 1 - d}, {e, 1}, {1 - e, 1}, {1, 1 - d}, {1, 0.78}}};
    case 3: return {{{0, 0}, {1 - e, 0}, {1, d}, {1, 1 - d}, {1 - e, 1}, {0, 1}, {0, 0}}};
    case 4: return {{{1, 0}, {0, 0}, {0, 1}, {1, 1}}, {{0, H}, {0.8, H}}};
    case 5: return {{{1, 0}, {0, 0}, {0, 1}}, {{0, H}, {0.8, H}}};
    case 6: return {{{1, 0.22}, {1, d}, {1 - e, 0}, {e, 0}, {0, d}, {0, 1 - d}, {e, 1}, {1 - e, 1}, {1, 1 - d}, {1, H}, {0.55, H}}};
    case 7: return {{{0, 0}, {0, 1}}, {{1, 0}, {1, 1}}, {{0, H}, {1, H}}};
    case 8: return {{{0.5, 0}, {0.5, 1}}, {{0.2, 0}, {0.8, 0}}, {{0.2, 1}, {0.8, 1}}};
    case 9: return {{{1, 0}, {1, 1 - d}, {1 - e, 1}, {e, 1}, {0, 1 - d}, {0, 0.74}}};
    case 10: return {{{0, 0}, {0, 1}}, {{1, 0}, {0, 0.60}}, {{0.32, 0.42}, {1, 1}}};
    case 11: return {{{0, 0}, {0, 1}, {1, 1}}};
    case 12: return {ring};
    case 13: return {{{0.12, 0.17}, {0.55, 0}, {0.55, 1}}, {{0.18, 1}, {0.92, 1}}};
    case 14: return {{{0, 0.2}, {0, d}, {e, 0}, {1 - e, 0}, {1, d}, {1, 0.38}, {0, 1}, {1, 1}}};
    case 15: return {{{0, d}, {e, 0}, {1 - e, 0}, {1, d}, {1, H - d}, {1 - e, H}, {0.35, H}}, {{1 - e, H}, {1, H + d}, {1, 1 - d}, {1 - e, 1}, {e, 1}, {0, 1 - d}}};
    case 16: return {{{0.74, 1}, {0.74, 0}, {0, 0.68}, {1, 0.68}}};
    case 17: return {{{1, 0}, {0, 0}, {0, 0.44}, {1 - e, 0.44}, {1, 0.44 + d}, {1, 1 - d}, {1 - e, 1}, {e, 1}, {0, 1 - d}}};
    case 18: return {{{1, d}, {1 - e, 0}, {e, 0}, {0, d}, {0, 1 - d}, {e, 1}, {1 - e, 1}, {1, 1 - d}, {1, H + d}, {1 - e, H}, {0, H}}};
    case 19: return {{{0, 0}, {1, 0}, {0.36, 1}}};
    case 20: return {ring, {{0, H}, {1, H}}};
    case 21: return {{{0, 1 - d}, {e, 1}, {1 - e, 1}, {1, 1 - d}, {1, d}, {1 - e, 0}, {e, 0}, {0, d}, {0, H - d}, {e, H}, {1, H}}};
    // for the keypad: clear, enter
    case 23: return {{{0.04, 0.32}, {0.96, 0.68}}, {{0.96, 0.32}, {0.04, 0.68}}};
    case 24: return {{{0.96, 0.30}, {0.96, 0.58}, {0.06, 0.58}}, {{0.40, 0.45}, {0.06, 0.58}, {0.40, 0.71}}};
    default: return {};
  }
}
constexpr int kSolidCell = 25; // all paint: a lamp

double Segment(double px, double py, double ax, double ay, double bx, double by) {
  const double dx = bx - ax, dy = by - ay, l2 = dx * dx + dy * dy, t = l2 > 0 ? std::min(1.0, std::max(0.0, ((px - ax) * dx + (py - ay) * dy) / l2)) : 0;
  return std::hypot(px - ax - t * dx, py - ay - t * dy);
}
double ToSrgb(double x) { return x <= 0.0031308 ? 12.92 * x : 1.055 * std::pow(x, 1 / 2.4) - 0.055; }

/** A crack: a line that wanders across its cell and splits twice. */
struct Crack {
  std::vector<double> x0, y0, x1, y1, w;
  explicit Crack(uint32_t seed) {
    const auto walk = [&](double x, double y, double way, double len, double wide, uint32_t salt) {
      constexpr int n = 26;
      for (int k = 0; k < n; ++k) {
        way += (Hash2(k, static_cast<int>(salt), seed) - 0.5) * 1.1;
        const double nx = x + std::cos(way) * len / n, ny = y + std::sin(way) * len / n;
        x0.push_back(x); y0.push_back(y); x1.push_back(nx); y1.push_back(ny); w.push_back(wide * (1 - 0.75 * k / n) * (0.7 + 0.6 * Hash2(k, static_cast<int>(salt) + 9, seed)));
        x = nx; y = ny;
        way = way * 0.86; // it comes back to its course
        if (salt == 0 && (k == 8 || k == 15)) { from[k == 15][0] = x; from[k == 15][1] = y; }
      }
    };
    walk(0.06, 0.52, 0, 0.90, 0.0052, 0);
    walk(from[0][0], from[0][1], 0, 0.50, 0.0036, 1);
    for (size_t k = 26; k < 52; ++k) Turn(k, from[0][0], from[0][1], 0.8);
    walk(from[1][0], from[1][1], 0, 0.42, 0.0032, 2);
    for (size_t k = 52; k < 78; ++k) Turn(k, from[1][0], from[1][1], -0.9);
  }
  double At(double u, double v) const {
    double best = 0;
    for (size_t k = 0; k < w.size(); ++k) { const double d = Segment(u, v, x0[k], y0[k], x1[k], y1[k]); best = std::max(best, 1 - Smooth(w[k] * 0.5, w[k] * 1.3, d)); best = std::max(best, 0.16 * (1 - Smooth(0, 0.035, d))); }
    return best;
  }
private:
  double from[2][2] = {{0, 0}, {0, 0}};
  void Turn(size_t k, double ox, double oy, double a) {
    const double c = std::cos(a), q = std::sin(a);
    for (auto* p : {&x0, &x1}) { auto& X = (*p)[k]; auto& Y = (p == &x0 ? y0 : y1)[k]; const double dx = X - ox, dy = Y - oy; X = ox + c * dx - q * dy; Y = oy + q * dx + c * dy; }
  }
};

} // namespace

Image ConcreteFloor() {
  const int S = 1024;
  return Make(S, S, false, [&](int x, int y, double& r, double& g, double& b) {
    const double k = FloorTone(static_cast<double>(x) / S, static_cast<double>(y) / S);
    r = 137 * k; g = 135 * k; b = 130 * k;
  });
}

Image RoadPaint() {
  const int S = 1024;
  return Make(S, S, false, [&](int x, int y, double& r, double& g, double& b) {
    const double u = static_cast<double>(x) / S, v = static_cast<double>(y) / S, k = FloorTone(u, v);
    // worn through where tyres and feet went, and speckled everywhere
    const double wear = 0.62 * Fbm(u, v, 10, 4, 71) + 0.38 * Fbm(u, v, 90, 2, 72);
    const double paint = 0.86 * Smooth(0.40, 0.50, wear);
    r = 137 * k * (1 - paint) + 186 * (0.75 + 0.25 * k) * paint;
    g = 135 * k * (1 - paint) + 184 * (0.75 + 0.25 * k) * paint;
    b = 130 * k * (1 - paint) + 174 * (0.75 + 0.25 * k) * paint;
  });
}

Image ConcreteWall() {
  // two form panels, 1.2 x 2.4 m, with the marks of their ties
  const int S = 1024;
  const double metre = kConcreteRepeat;
  return Make(S, S, false, [&](int x, int y, double& r, double& g, double& b) {
    const double u = static_cast<double>(x) / S, v = static_cast<double>(y) / S;
    const int panel = u < 0.5 ? 0 : 1;
    double k = (panel ? 0.985 : 1.015) * (1 + 0.18 * (Fbm(u, v, 5, 6, 81) - 0.5) + 0.18 * Grain(u, v, S, 82));
    // water has run down it for years
    const double run = 0.45 * Streak(u, v, 9, 1, 83) + 0.25 * Streak(u, v, 64, 2, 84) + 0.30 * Fbm(u, v, 4, 4, 86);
    k *= 1 - 0.12 * Smooth(0.50, 0.78, run);
    k *= 1 - 0.22 * Specks(u, v, 130, 0.05, 0.30, 85); // blowholes
    const double du = std::min(std::fmod(u, 0.5), 0.5 - std::fmod(u, 0.5)) * metre, dv = std::min(v, 1 - v) * metre;
    k *= 1 - 0.20 * (1 - Smooth(0.003, 0.008, std::min(du, dv))) - 0.03 * (1 - Smooth(0.01, 0.06, std::min(du, dv)));
    for (double tu : {0.125, 0.375, 0.625, 0.875})
      for (double tv : {0.18, 0.50, 0.82}) {
        const double m = std::hypot(u - tu, v - tv) * metre;
        k *= 1 - 0.34 * (1 - Smooth(0.011, 0.016, m)) - 0.05 * (1 - Smooth(0.016, 0.035, m));
      }
    r = 171 * k; g = 169 * k; b = 164 * k;
  });
}

Image ConcreteCeiling() {
  const int S = 512, boards = 4;
  return Make(S, S, false, [&](int x, int y, double& r, double& g, double& b) {
    const double u = static_cast<double>(x) / S, v = static_cast<double>(y) / S;
    const int board = static_cast<int>(u * boards);
    const double e = u * boards - board, edge = std::min(e, 1 - e) * kConcreteRepeat / boards;
    double k = (0.975 + 0.05 * Hash2(board, 0, 91)) * (1 + 0.05 * (Streak(u, v, 160, 6, 92) - 0.5));
    k *= 1 + 0.14 * (Fbm(u, v, 5, 4, 93) - 0.5) + 0.10 * (Fbm(u, v, 96, 2, 94) - 0.5);
    k *= 1 - 0.11 * (1 - Smooth(0.003, 0.009, edge));
    r = 166 * k; g = 164 * k; b = 158 * k;
  });
}

Image ColumnMarks() {
  // a character fills 0.145 x 0.38 m of its 0.2 x 0.6 m cell (yr::mesh: kCharW by the band's height)
  const int S = 1024, cols = 8, rows = 4;
  const double cw = 0.2, ch = 0.6, w = 0.145, h = 0.38, half = 0.017;
  std::vector<std::vector<Line>> all;
  for (int c = 0; c < cols * rows; ++c) all.push_back(Character(c));
  return Make(S, S, true, [&](int x, int y, double& r, double& g, double& b) {
    const int c = x * cols / S, q = y * rows / S;
    const double px = ((x + 0.5) * cols / S - c) * cw - (cw - w) / 2, py = ((y + 0.5) * rows / S - q) * ch - (ch - h) / 2;
    double best = 1;
    for (const Line& l : all[static_cast<size_t>(q * cols + c)])
      for (size_t i = 0; i + 1 < l.size(); ++i) {
        const double ax = l[i].first * w, ay = l[i].second * h, dx = l[i + 1].first * w - ax, dy = l[i + 1].second * h - ay;
        const double t = std::min(1.0, std::max(0.0, ((px - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy)));
        best = std::min(best, std::hypot(px - ax - t * dx, py - ay - t * dy));
      }
    r = g = b = 255 * (1 - Smooth(half - 0.0012, half + 0.0012, best));
    if (q * cols + c == kSolidCell) r = g = b = std::min(x * cols % S, S - 1 - x * cols % S) > 8 * cols && std::min(y * rows % S, S - 1 - y * rows % S) > 8 * rows ? 255 : 0;
  });
}

Image Metal() {
  // painted long ago, dull, with the first rust showing through
  const int S = 256;
  return Make(S, S, false, [&](int x, int y, double& r, double& g, double& b) {
    const double u = static_cast<double>(x) / S, v = static_cast<double>(y) / S;
    const double k = 1 + 0.14 * (Fbm(u, v, 6, 4, 101) - 0.5) + 0.08 * (Fbm(u, v, 64, 2, 102) - 0.5);
    const double rust = 0.6 * Smooth(0.69, 0.80, Fbm(u, v, 9, 4, 103));
    r = 176 * k * (1 - rust) + 132 * k * rust; g = 178 * k * (1 - rust) + 104 * k * rust; b = 175 * k * (1 - rust) + 78 * k * rust;
  });
}

Image Timber() {
  const int S = 512, boards = 8;
  return Make(S, S, false, [&](int x, int y, double& r, double& g, double& b) {
    const double u = static_cast<double>(x) / S, v = static_cast<double>(y) / S;
    const int board = static_cast<int>(v * boards);
    const double e = v * boards - board, edge = std::min(e, 1 - e) * kTimberRepeat / boards;
    double k = 0.86 + 0.22 * Hash2(board, 1, 111);
    k *= 1 + 0.26 * (Streak(u, v, 5, 220, 112) - 0.5) + 0.16 * (Streak(u, v, 14, 110, 113) - 0.5);
    k *= 1 + 0.10 * (Fbm(u, v, 8, 3, 114) - 0.5);
    k *= 1 - 0.40 * Specks(u, v, 16, 0.05, 0.26, 115); // knots
    k *= 0.42 + 0.58 * Smooth(0.0015, 0.0060, edge);
    r = 166 * k; g = 143 * k; b = 112 * k;
  });
}

Image Wet() {
  const int S = 512;
  return Make(S, S, true, [&](int x, int y, double& r, double& g, double& b) {
    r = g = b = 255 * Fbm(static_cast<double>(x) / S, static_cast<double>(y) / S, 8, 6, 121);
  });
}

Image BlockWall() {
  // hollow blocks, 0.4 x 0.2 m, in running bond, under many coats of paint
  const int S = 1024, across = 4, courses = 8;
  const double metre = kBlockRepeat;
  return Make(S, S, false, [&](int x, int y, double& r, double& g, double& b) {
    const double u = static_cast<double>(x) / S, v = static_cast<double>(y) / S;
    const int row = static_cast<int>(v * courses);
    const double a = u * across + (row % 2 ? 0.5 : 0.0), e = a - std::floor(a), f = v * courses - row;
    const int col = static_cast<int>(std::floor(a)) % across;
    const double du = std::min(e, 1 - e) * metre / across, dv = std::min(f, 1 - f) * metre / courses, joint = std::min(du, dv);
    double k = 0.94 + 0.10 * Hash2(col, row, 131);
    k *= 1 + 0.12 * (Fbm(u, v, 6, 5, 132) - 0.5) + 0.20 * Grain(u, v, S, 133);
    k *= 1 - 0.20 * Specks(u, v, 200, 0.16, 0.36, 134); // open pores that the paint never closed
    k *= 1 - 0.30 * (1 - Smooth(0.004, 0.0075, joint)) - 0.05 * (1 - Smooth(0.008, 0.02, joint));
    if (f < 0.5) k *= 1 + 0.05 * (1 - Smooth(0.0065, 0.011, dv)); // light catches the upper edges
    r = 186 * k; g = 184 * k; b = 178 * k;
  });
}

Image PeelPaint() {
  // Many coats of gloss on plaster. Where damp got behind it the paint has gone, in scales with a lifted,
  // shadowed edge; around those it is crazed.
  const int S = 1024;
  return Make(S, S, false, [&](int x, int y, double& r, double& g, double& b) {
    const double u = static_cast<double>(x) / S, v = static_cast<double>(y) / S;
    auto Gone = [&](double p, double q) { return 0.40 * Fbm(p, q, 7, 3, 141) + 0.60 * Fbm(p, q, 30, 3, 142); };
    const double at = Gone(u, v), below = Gone(u, v - 0.0024 + (v < 0.0024 ? 1 : 0));
    const double bare = Smooth(0.634, 0.644, at), lip = Smooth(0.612, 0.634, at) * (1 - bare), shade = std::max(0.0, Smooth(0.634, 0.644, below) - bare);
    // cracks: where two fields of cells meet
    const int n = 70;
    double d1 = 9, d2 = 9;
    const int ci = static_cast<int>(u * n), cj = static_cast<int>(v * n);
    for (int j = -1; j <= 1; ++j)
      for (int i = -1; i <= 1; ++i) {
        const int hi = (ci + i + n) % n, hj = (cj + j + n) % n;
        const double d = std::hypot(ci + i + Hash2(hi, hj, 143) - u * n, cj + j + Hash2(hi, hj, 144) - v * n);
        if (d < d1) { d2 = d1; d1 = d; } else d2 = std::min(d2, d);
      }
    const double crack = (1 - Smooth(0.015, 0.06, d2 - d1)) * Smooth(0.52, 0.62, at);
    double k = 1 + 0.10 * (Fbm(u, v, 5, 5, 145) - 0.5) + 0.05 * Grain(u, v, S, 146);
    const double run = 0.6 * Streak(u, v, 12, 1, 147) + 0.4 * Streak(u, v, 70, 2, 148);
    k *= 1 - 0.13 * Smooth(0.55, 0.85, run);
    k *= 1 - 0.38 * crack;
    k *= 1 + 0.07 * lip;
    const double plaster = 0.62 + 0.30 * (Fbm(u, v, 9, 5, 149) - 0.5) + 0.22 * Grain(u, v, S, 150);
    const double t = (1 - bare) * k + bare * plaster * (1 - 0.35 * shade);
    r = 206 * t; g = (204 - 6 * bare) * t; b = (196 - 18 * bare) * t;
    if (shade > 0) { r *= 1 - 0.45 * shade; g *= 1 - 0.45 * shade; b *= 1 - 0.45 * shade; }
  });
}

Image BrickWall() {
  // 0.24 x 0.075 m in stretcher bond, the joints struck back and sooty
  const int S = 1024, across = 5, courses = 16;
  const double metre = kBrickRepeat;
  return Make(S, S, false, [&](int x, int y, double& r, double& g, double& b) {
    const double u = static_cast<double>(x) / S, v = static_cast<double>(y) / S;
    const double wu = u + 0.0016 * (Fbm(u, v, 30, 2, 151) - 0.5), wv = v + 0.0020 * (Fbm(u, v, 34, 2, 152) - 0.5);
    const int row = static_cast<int>(std::floor(wv * courses));
    const double a = wu * across + (row & 1 ? 0.5 : 0.0), e = a - std::floor(a), f = wv * courses - row;
    const int col = (static_cast<int>(std::floor(a)) + across) % across, line = (row + courses) % courses;
    const double joint = std::min(std::min(e, 1 - e) * metre / across, std::min(f, 1 - f) * metre / courses);
    const double brick = Smooth(0.0042, 0.0072, joint), tone = Hash2(col, line, 153), hue = Hash2(col, line, 154);
    double k = 0.74 + 0.40 * tone;
    k *= 1 + 0.26 * (Fbm(u, v, 24, 4, 155) - 0.5) + 0.30 * Grain(u, v, S, 156);
    k *= 1 - 0.30 * Specks(u, v, 150, 0.10, 0.40, 157);
    k *= 1 - 0.16 * (1 - Smooth(0.007, 0.012, joint));
    const double m = 0.80 + 0.24 * (Fbm(u, v, 40, 3, 158) - 0.5) + 0.26 * Grain(u, v, S, 159);
    const double lime = Smooth(0.66, 0.80, Fbm(u, v, 5, 5, 160)) * 0.45; // salts coming out of the wall
    const double br = (131 + 30 * hue) * k, bg = (98 + 12 * hue) * k, bb = (84 + 8 * hue) * k;
    r = brick * br + (1 - brick) * 104 * m; g = brick * bg + (1 - brick) * 98 * m; b = brick * bb + (1 - brick) * 88 * m;
    r += (176 - r) * lime; g += (172 - g) * lime; b += (162 - b) * lime;
  });
}

Image PipeWrap() {
  // canvas wound round the pipe and painted over: u along the pipe, the turns 0.1 m wide
  const int S = 512, turns = 8;
  return Make(S, S, false, [&](int x, int y, double& r, double& g, double& b) {
    const double u = static_cast<double>(x) / S, v = static_cast<double>(y) / S;
    const double t = u * turns + v + 0.10 * (Fbm(u, v, 6, 3, 161) - 0.5), e = t - std::floor(t);
    const double weave = std::sin(2 * kPi * u * 128) * std::sin(2 * kPi * v * 128);
    double k = 1 + 0.035 * weave + 0.16 * (Fbm(u, v, 6, 5, 162) - 0.5) + 0.10 * Grain(u, v, S, 163);
    k *= 1 - 0.30 * (1 - Smooth(0.0, 0.07, e)) + 0.06 * Smooth(0.86, 0.98, e); // the edge of each turn lies on the last
    const double dirt = Smooth(0.52, 0.80, Fbm(u, v, 5, 5, 164));
    k *= 1 - 0.34 * dirt;
    r = 208 * k; g = (204 - 8 * dirt) * k; b = (192 - 22 * dirt) * k;
  });
}

Image RustMetal() {
  const int S = 512;
  return Make(S, S, false, [&](int x, int y, double& r, double& g, double& b) {
    const double u = static_cast<double>(x) / S, v = static_cast<double>(y) / S;
    const double old = Smooth(0.36, 0.62, 0.6 * Fbm(u, v, 5, 5, 171) + 0.4 * Fbm(u, v, 30, 3, 172)), fresh = Smooth(0.60, 0.76, Fbm(u, v, 12, 5, 173));
    const double k = 1 + 0.30 * (Fbm(u, v, 40, 3, 174) - 0.5) + 0.30 * Grain(u, v, S, 175);
    // dark mill skin, brown rust, and orange where it still runs
    r = ((1 - old) * 88 + old * 122) * k; g = ((1 - old) * 78 + old * 84) * k; b = ((1 - old) * 70 + old * 58) * k;
    r += (164 * k - r) * 0.7 * fresh; g += (101 * k - g) * 0.7 * fresh; b += (54 * k - b) * 0.7 * fresh;
  });
}

Image Stains() {
  // what multiplies the surface behind it: white leaves it as it is
  const int S = 1024, cells = 4;
  const Crack crack[2] = {Crack(151), Crack(163)};
  return Make(S, S, false, [&](int x, int y, double& r, double& g, double& b) {
    const int c = x * cells / S, q = y * cells / S, cell = q * cells + c;
    const double u = (x + 0.5) * cells / S - c, v = (y + 0.5) * cells / S - q, du = u - 0.5, dv = v - 0.5;
    const uint32_t seed = 170 + 11 * static_cast<uint32_t>(cell);
    const double soft = Fbm(u, v, 3, 5, seed), fine = Fbm(u, v, 24, 3, seed + 5), rim = std::min(std::min(u, 1 - u), std::min(v, 1 - v));
    double m = 0, cr = 0.1, cg = 0.1, cb = 0.1;
    if (cell < 3) { // oil: a pool, its halo, and drops beside it
      const double d = std::hypot(du * (1 + 0.25 * cell), dv) / (0.40 - 0.04 * cell) + 1.5 * (soft - 0.5);
      m = 0.85 * (1 - Smooth(0.25, 0.62, d)) + 0.35 * (1 - Smooth(0.45, 1.0, d));
      m = std::min(0.95, m * (0.75 + 0.5 * fine) + 0.8 * Specks(u, v, 11, 0.22, 0.30, seed + 7) * (1 - Smooth(0.30, 0.45, std::hypot(du, dv))));
      cr = 0.10; cg = 0.088; cb = 0.075;
    } else if (cell == 3) {
      const double d = std::hypot(du, dv) / 0.44 + 0.7 * (soft - 0.5);
      m = 0.85 * (1 - Smooth(0.15, 1.0, d)) * (0.7 + 0.6 * fine); cr = 0.42; cg = 0.20; cb = 0.09;
    } else if (cell == 4 || cell == 5) { m = 0.92 * crack[cell - 4].At(u, v); }
    else if (cell == 6) { // two tyres
      const double d = std::min(std::abs(v - 0.11), std::abs(v - 0.89)), ends = Smooth(0.02, 0.30, u) * (1 - Smooth(0.55, 0.98, u));
      m = 0.80 * (1 - Smooth(0.030, 0.055, d + 0.010 * (fine - 0.5))) * ends * (0.35 + 1.0 * Fbm(u, v, 7, 4, seed + 2)); cr = cg = cb = 0.14;
    } else if (cell == 7 || cell == 8) { // runs: narrow, each as long as it likes
      const double s = Streak(u, v, cell == 7 ? 22 : 9, 1, seed), long_ = 0.25 + 0.75 * Streak(u, v, cell == 7 ? 22 : 9, 1, seed + 3);
      m = Smooth(cell == 7 ? 0.42 : 0.55, 0.92, s) * (1 - Smooth(0.35 * long_, long_, v)) * (0.65 + 0.7 * Fbm(u, v, 16, 3, seed + 4));
      m = 0.85 * m * Smooth(0, 0.16, std::min(u, 1 - u));
      if (cell == 7) { cr = 0.20; cg = 0.185; cb = 0.16; } else { cr = 0.36; cg = 0.155; cb = 0.06; }
    } else if (cell == 9) { // dirt thrown up from the floor
      m = 0.75 * Smooth(0.25, 1.0, v + 0.9 * (soft - 0.5)) * Smooth(0, 0.25, std::min(u, 1 - u)) * (0.7 + 0.6 * fine); cr = 0.22; cg = 0.20; cb = 0.17;
    } else if (cell == 10) { // hardly any light under a car
      m = 0.93 * Smooth(0.01, 0.13, std::min(u, 1 - u)) * Smooth(0.03, 0.26, std::min(v, 1 - v)); cr = cg = cb = 0.02;
    } else if (cell == 11) { // a filled trench: its own tone, and the saw cuts round it
      const double d = rim - 0.05 - 0.006 * (fine - 0.5);
      m = Smooth(0, 0.006, d) * (0.36 + 0.25 * fine) + 0.55 * (1 - Smooth(0.004, 0.012, std::abs(d))); cr = cg = 0.14; cb = 0.15;
    } else if (cell == 12) { // where a puddle dried
      const double d = std::hypot(du, dv) / 0.40 + 1.1 * (soft - 0.5);
      m = 0.50 * (1 - Smooth(0.0, 0.10, std::abs(d - 0.85))) + 0.20 * (1 - Smooth(0.80, 0.90, d)) * (0.6 + 0.8 * fine); cr = 0.22; cg = 0.20; cb = 0.165;
    } else if (cell == 13) { // things dragged along
      for (int k = 0; k < 9; ++k) {
        const double ay = 0.18 + 0.64 * Hash2(k, 1, seed), ax = 0.10 + 0.4 * Hash2(k, 2, seed), l = 0.15 + 0.35 * Hash2(k, 3, seed), slope = 0.16 * (Hash2(k, 4, seed) - 0.5), wide = 0.004 + 0.010 * Hash2(k, 5, seed);
        m = std::max(m, (0.35 + 0.4 * Hash2(k, 6, seed)) * (1 - Smooth(0.4 * wide, wide, Segment(u, v, ax, ay, ax + l, ay + slope))) * (0.4 + 1.1 * Fbm(u, v, 40, 2, seed + 8)));
      }
      cr = cg = cb = 0.13;
    }
    m = std::min(1.0, std::max(0.0, m)) * Smooth(0.012, 0.045, cell == 9 ? std::min(u, std::min(1 - u, v)) + (1 - v < 0.012 ? -1 : 0) : cell == 7 || cell == 8 ? std::min(std::min(u, 1 - u), std::min(1 - v, v * 3)) : rim);
    r = 255 * ToSrgb(1 - m * (1 - cr)); g = 255 * ToSrgb(1 - m * (1 - cg)); b = 255 * ToSrgb(1 - m * (1 - cb));
  });
}

Image CarDust() {
  // over the paint of the cars: settled dust, dried drops, the marks of a sleeve
  const int S = 512;
  return Make(S, S, false, [&](int x, int y, double& r, double& g, double& b) {
    const double u = static_cast<double>(x) / S, v = static_cast<double>(y) / S;
    double k = 1 + 0.16 * (Fbm(u, v, 4, 5, 191) - 0.5) + 0.12 * Grain(u, v, S, 192);
    k *= 1 - 0.06 * Specks(u, v, 46, 0.16, 0.45, 193) - 0.07 * Smooth(0.55, 0.85, Streak(u, v, 40, 3, 194));
    r = 232 * k; g = 229 * k; b = 222 * k;
  });
}

// ------------------------------------------------------------------ sounds
Sound HumLoop() {
  // every partial completes whole cycles in 4 s, so the loop point is seamless; the noise bed is
  // made periodic by crossfading its tail into its head
  Sound s;
  s.loop = true;
  const int n = s.rate * 4;
  std::vector<double> noise(static_cast<size_t>(n));
  uint32_t st = 12345;
  double lp = 0;
  std::vector<double> raw(static_cast<size_t>(n + s.rate / 2));
  for (double& x : raw) {
    st = st * 1664525u + 1013904223u;
    const double w = (st >> 8) / 16777216.0 - 0.5;
    lp += 0.04 * (w - lp); // soft low-pass: the ballast's hiss, not a whistle
    x = lp;
  }
  const int fade = s.rate / 2;
  for (int i = 0; i < n; ++i) {
    double v = raw[static_cast<size_t>(i)];
    if (i < fade) {
      const double t = static_cast<double>(i) / fade;
      v = v * t + raw[static_cast<size_t>(n + i)] * (1 - t);
    }
    noise[static_cast<size_t>(i)] = v;
  }
  s.samples.resize(static_cast<size_t>(n));
  for (int i = 0; i < n; ++i) {
    const double t = static_cast<double>(i) / s.rate;
    double v = 0.50 * std::sin(2 * kPi * 120 * t) + 0.22 * std::sin(2 * kPi * 240 * t + 0.7) + 0.12 * std::sin(2 * kPi * 360 * t + 1.9);
    v += 0.05 * std::sin(2 * kPi * 480 * t + 0.3) + 0.03 * std::sin(2 * kPi * 600 * t);
    v *= 1 + 0.06 * std::sin(2 * kPi * 0.5 * t); // a slow beat, two per loop
    v += 1.4 * noise[static_cast<size_t>(i)];
    s.samples[static_cast<size_t>(i)] = static_cast<int16_t>(std::lround(std::max(-1.0, std::min(1.0, v * 0.35)) * 32767));
  }
  return s;
}

Sound FlickerBuzz() {
  Sound s;
  const int n = s.rate * 3 / 10;
  s.samples.resize(static_cast<size_t>(n));
  uint32_t st = 99;
  for (int i = 0; i < n; ++i) {
    const double t = static_cast<double>(i) / s.rate;
    // a few short stutters of a harsh 120 Hz buzz, each with a click at its start
    const double gate = std::fmod(t, 0.075) < 0.045 ? 1.0 : 0.15;
    const double env = std::exp(-t * 6) * gate * std::min(1.0, i / 48.0);
    st = st * 1664525u + 1013904223u;
    const double w = (st >> 8) / 16777216.0 - 0.5;
    double v = std::sin(2 * kPi * 120 * t);
    v = v > 0.3 ? 1 : v < -0.3 ? -1 : v / 0.3; // clipped: the rasp of a failing starter
    v = 0.5 * v + 0.3 * w;
    if (std::fmod(t, 0.075) < 0.002) v += 0.6 * w * 4;
    s.samples[static_cast<size_t>(i)] = static_cast<int16_t>(std::lround(std::max(-1.0, std::min(1.0, v * env * 0.5)) * 32767));
  }
  // end on silence
  for (int i = std::max(0, n - 240); i < n; ++i) s.samples[static_cast<size_t>(i)] = static_cast<int16_t>(s.samples[static_cast<size_t>(i)] * (n - i) / 240);
  return s;
}

Sound GarageLoop() {
  // fans somewhere behind the walls: a low rumble with two faint tones that fit the loop exactly
  Sound s;
  s.loop = true;
  const int n = s.rate * 8, fade = s.rate;
  uint32_t st = 777;
  double a = 0, b = 0, air = 0;
  std::vector<double> raw(static_cast<size_t>(n + fade));
  for (double& x : raw) {
    st = st * 1664525u + 1013904223u;
    const double w = (st >> 8) / 16777216.0 - 0.5;
    a += 0.011 * (w - a); b += 0.011 * (a - b); // about 85 Hz, twice
    air += 0.06 * (w - air);
    x = 16 * b + 0.10 * air;
  }
  s.samples.resize(static_cast<size_t>(n));
  for (int i = 0; i < n; ++i) {
    const double t = static_cast<double>(i) / s.rate;
    double v = raw[static_cast<size_t>(i)];
    if (i < fade) {
      const double q = static_cast<double>(i) / fade;
      v = v * std::sqrt(q) + raw[static_cast<size_t>(n + i)] * std::sqrt(1 - q); // two unrelated noises: keep their power
    }
    v *= 1 + 0.18 * std::sin(2 * kPi * 0.25 * t);
    v += 0.10 * std::sin(2 * kPi * 47.5 * t) + 0.05 * std::sin(2 * kPi * 95 * t + 0.6) * (1 + 0.3 * std::sin(2 * kPi * 0.375 * t));
    s.samples[static_cast<size_t>(i)] = static_cast<int16_t>(std::lround(std::max(-1.0, std::min(1.0, v * 0.55)) * 32767));
  }
  return s;
}

Sound Drip() {
  Sound s;
  const int n = s.rate * 14 / 10;
  std::vector<double> v(static_cast<size_t>(n), 0.0);
  // the drop, then the hall: the same sound later, duller and quieter
  const double at[] = {0, 0.083, 0.171, 0.262, 0.391, 0.55}, gain[] = {1, 0.34, 0.25, 0.17, 0.11, 0.06};
  for (int e = 0; e < 6; ++e) {
    double phase = 0, lp = 0;
    const double dull = 1.0 / (1 + e);
    for (int i = static_cast<int>(at[e] * s.rate), j = 0; i < n; ++i, ++j) {
      const double t = static_cast<double>(j) / s.rate;
      phase += 2 * kPi * (880 + 640 * (1 - std::exp(-t * 60))) / s.rate; // the bubble closing
      const double x = std::sin(phase) * std::exp(-t * 34) * std::min(1.0, j / 60.0);
      lp += dull * (x - lp);
      v[static_cast<size_t>(i)] += gain[e] * lp;
    }
  }
  s.samples.resize(static_cast<size_t>(n));
  for (int i = 0; i < n; ++i) {
    const double out = i > n - 480 ? (n - 1 - i) / 480.0 : 1; // end on silence
    s.samples[static_cast<size_t>(i)] = static_cast<int16_t>(std::lround(std::max(-1.0, std::min(1.0, v[static_cast<size_t>(i)] * out * 0.6)) * 32767));
  }
  return s;
}

namespace {
/** One knock on steel: a click, a few ringing partials and a dull body, added at `at` seconds. */
void Knock(std::vector<double>& v, int rate, double at, double gain, double pitch, double ring, double body, uint32_t seed) {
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
Sound InHall(std::vector<double> v, int rate, double wet, double level) {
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
void Beep(std::vector<double>& v, int rate, double at, double len, double hz, double loud) {
  const size_t from = static_cast<size_t>(at * rate), n = static_cast<size_t>(len * rate);
  for (size_t i = 0; i < n && from + i < v.size(); ++i) {
    const double t = static_cast<double>(i) / rate, edge = std::min(1.0, std::min(t, len - t) / 0.004), a = 2 * kPi * hz * t;
    v[from + i] += 0.5 * loud * edge * (std::sin(a) + 0.33 * std::sin(3 * a) + 0.18 * std::sin(5 * a));
  }
}

} // namespace

Sound ExitKey() {
  const int rate = Sound().rate;
  std::vector<double> v(static_cast<size_t>(rate * 3 / 10), 0.0);
  Knock(v, rate, 0, 0.35, 1900, 0.008, 0.4, 3); // a rubber key going down
  Beep(v, rate, 0.012, 0.070, 1480, 0.55);
  return InHall(v, rate, 0.18, 0.34);
}

Sound ExitDenied() {
  const int rate = Sound().rate;
  std::vector<double> v(static_cast<size_t>(rate * 11 / 10), 0.0);
  Beep(v, rate, 0, 0.16, 233, 1.0);
  Beep(v, rate, 0.24, 0.34, 196, 1.0);
  return InHall(v, rate, 0.4, 0.38);
}

Sound ExitOpen() {
  const int rate = Sound().rate;
  std::vector<double> v(static_cast<size_t>(rate * 3), 0.0);
  Beep(v, rate, 0, 0.07, 1480, 0.45);
  Beep(v, rate, 0.09, 0.11, 1980, 0.45);
  Knock(v, rate, 0.22, 1.0, 260, 0.075, 1.5, 41); // the bolt goes back
  Knock(v, rate, 0.34, 0.7, 205, 0.090, 1.2, 42);
  // hinges that have not moved for years: sticking and slipping, slower towards the end
  double phase = 0, a = 0, b = 0;
  uint32_t st = 4711;
  for (size_t i = static_cast<size_t>(0.42 * rate); i < v.size(); ++i) {
    const double t = static_cast<double>(i) / rate - 0.42;
    if (t > 1.7) break;
    st = st * 1664525u + 1013904223u;
    const double w = (st >> 8) / 16777216.0 - 0.5, swell = std::sin(kPi * std::min(1.0, t / 1.7)), rough = 1 + 0.5 * std::sin(2 * kPi * 3.1 * t) + 0.3 * std::sin(2 * kPi * 7.3 * t + 1);
    phase += (58 - 22 * t / 1.7) * rough / rate;
    const double saw = 2 * (phase - std::floor(phase)) - 1;
    // two resonances of the leaf
    const double x = saw * 0.5 + w * 0.5;
    a += 2 * kPi * 520 / rate * (x - a - b); b += 2 * kPi * 520 / rate * a;
    v[i] += 0.34 * swell * a;
  }
  Knock(v, rate, 2.08, 0.5, 170, 0.060, 1.6, 43); // against the wall
  return InHall(v, rate, 0.8, 0.40);
}

Sound PipeLoop() {
  // a pump that turns over somewhere, its bearings worn, and steam or water passing in the pipes overhead
  Sound s;
  s.loop = true;
  const int n = s.rate * 8, fade = s.rate;
  uint32_t st = 4242;
  double low = 0, low2 = 0, band = 0, slow = 0;
  std::vector<double> raw(static_cast<size_t>(n + fade));
  for (double& x : raw) {
    st = st * 1664525u + 1013904223u;
    const double w = (st >> 8) / 16777216.0 - 0.5;
    low += 0.014 * (w - low); low2 += 0.014 * (low - low2);
    const double f = 2 * kPi * 740 / s.rate; // what rushes along inside, about 740 Hz and soft
    slow += f * (w - slow * 0.9 - band); band += f * slow;
    x = 11 * low2 + 0.055 * slow;
  }
  double sum = 0;
  for (int i = 0; i < n; ++i) {
    double& v = raw[static_cast<size_t>(i)];
    if (i < fade) { const double q = static_cast<double>(i) / fade; v = v * std::sqrt(q) + raw[static_cast<size_t>(n + i)] * std::sqrt(1 - q); }
    sum += v;
  }
  s.samples.resize(static_cast<size_t>(n));
  for (int i = 0; i < n; ++i) {
    const double t = static_cast<double>(i) / s.rate;
    double v = raw[static_cast<size_t>(i)] - sum / n;
    v *= 1 + 0.22 * std::sin(2 * kPi * 0.125 * t);
    // 49 Hz and its partials; every turn of the shaft (6.125 a second, 49 in the loop) it labours a little
    const double turn = 2 * kPi * 6.125 * t, load = 1 + 0.35 * std::pow(0.5 + 0.5 * std::sin(turn), 6);
    v += load * (0.13 * std::sin(2 * kPi * 49 * t) + 0.09 * std::sin(2 * kPi * 98 * t + 0.4) + 0.035 * std::sin(2 * kPi * 147 * t + 1.1) + 0.018 * std::sin(2 * kPi * 294 * t + 0.2));
    s.samples[static_cast<size_t>(i)] = static_cast<int16_t>(std::lround(std::max(-1.0, std::min(1.0, v * 0.55)) * 32767));
  }
  return s;
}

Sound MagnetLoop() {
  // mains hum with a loose plate buzzing on it
  Sound s;
  s.loop = true;
  const int n = s.rate * 4;
  s.samples.resize(static_cast<size_t>(n));
  for (int i = 0; i < n; ++i) {
    const double t = static_cast<double>(i) / s.rate, a = 2 * kPi * 120 * t;
    double v = 0.40 * std::sin(a) + 0.20 * std::sin(2 * a + 0.5) + 0.10 * std::sin(3 * a + 1.2);
    const double plate = std::sin(a + 0.8), rattle = plate > 0.55 ? (plate - 0.55) * 2.2 : 0;
    v += rattle * (0.45 + 0.25 * std::sin(2 * kPi * 1.25 * t) + 0.18 * std::sin(2 * kPi * 3.5 * t + 1)) * std::sin(2 * kPi * 1320 * t);
    s.samples[static_cast<size_t>(i)] = static_cast<int16_t>(std::lround(std::max(-1.0, std::min(1.0, v * 0.36)) * 32767));
  }
  return s;
}

Sound PipeKnock() {
  const int rate = Sound().rate;
  std::vector<double> v(static_cast<size_t>(rate * 26 / 10), 0.0);
  const double at[] = {0, 0.31, 0.55}, gain[] = {1.0, 0.7, 0.42};
  for (int k = 0; k < 3; ++k) Knock(v, rate, at[k], gain[k], 236 - 4 * k, 0.24, 1.3, 61 + static_cast<uint32_t>(k));
  double lp = 0;
  double sum = 0;
  for (double& x : v) { lp += 0.16 * (x - lp); x = lp; sum += x; } // through walls
  for (double& x : v) x -= sum / static_cast<double>(v.size());
  return InHall(v, rate, 1.1, 0.50);
}

Sound TubeTurn() {
  const int rate = Sound().rate;
  std::vector<double> v(static_cast<size_t>(rate * 12 / 10), 0.0);
  uint32_t st = 815;
  for (int k = 0; k < 7; ++k) { // the pins scrape round in the holder
    const double t0 = 0.02 + 0.030 * k;
    for (size_t i = static_cast<size_t>(t0 * rate), j = 0; j < static_cast<size_t>(rate / 45); ++i, ++j) {
      st = st * 1664525u + 1013904223u;
      const double t = static_cast<double>(j) / rate;
      v[i] += 0.30 * ((st >> 8) / 16777216.0 - 0.5) * std::exp(-t * 260);
    }
  }
  Knock(v, rate, 0, 0.30, 1450, 0.012, 0.2, 71);
  Knock(v, rate, 0.27, 0.50, 2350, 0.050, 0.15, 72); // glass against tin
  Knock(v, rate, 0.36, 0.26, 2710, 0.070, 0.05, 73);
  return InHall(v, rate, 0.55, 0.60);
}

Sound IronDoor() {
  const int rate = Sound().rate;
  std::vector<double> v(static_cast<size_t>(rate * 34 / 10), 0.0);
  for (size_t i = 0; i < static_cast<size_t>(rate * 12 / 100); ++i) { // the hum dies away
    const double t = static_cast<double>(i) / rate, a = 2 * kPi * (120 - 260 * t) * t;
    v[i] += 0.45 * (1 - t / 0.12) * (std::sin(a) + 0.5 * std::sin(2 * a));
  }
  Knock(v, rate, 0.10, 1.2, 148, 0.16, 2.0, 81); // the plate falls off the magnet
  Knock(v, rate, 0.17, 0.6, 121, 0.20, 1.4, 82);
  double phase = 0, a = 0, b = 0;
  uint32_t st = 9001;
  for (size_t i = static_cast<size_t>(0.35 * rate); i < v.size(); ++i) { // rust on rust
    const double t = static_cast<double>(i) / rate - 0.35, all = 2.1;
    if (t > all) break;
    st = st * 1664525u + 1013904223u;
    const double w = (st >> 8) / 16777216.0 - 0.5, rough = 1 + 0.55 * std::sin(2 * kPi * 1.9 * t) + 0.35 * std::sin(2 * kPi * 5.3 * t + 0.6);
    phase += (41 - 16 * t / all) * rough / rate;
    const double saw = 2 * (phase - std::floor(phase)) - 1, f = 2 * kPi * 330 / rate, x = 0.55 * saw + 0.6 * w;
    a += f * (x - a * 0.7 - b); b += f * a;
    v[i] += 0.32 * std::sin(kPi * std::min(1.0, t / all)) * a;
  }
  Knock(v, rate, 2.42, 0.8, 104, 0.22, 2.2, 83);
  return InHall(v, rate, 1.0, 0.36);
}

// ------------------------------------------------------------------ encoders
uint32_t Crc32(const uint8_t* p, size_t n, uint32_t crc) {
  static uint32_t table[256];
  static bool init = false;
  if (!init) {
    for (uint32_t i = 0; i < 256; ++i) {
      uint32_t c = i;
      for (int k = 0; k < 8; ++k) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
      table[i] = c;
    }
    init = true;
  }
  crc = ~crc;
  for (size_t i = 0; i < n; ++i) crc = table[(crc ^ p[i]) & 255] ^ (crc >> 8);
  return ~crc;
}

uint32_t Adler32(const uint8_t* p, size_t n) {
  uint32_t a = 1, b = 0;
  for (size_t i = 0; i < n; ++i) { a = (a + p[i]) % 65521; b = (b + a) % 65521; }
  return (b << 16) | a;
}

std::vector<uint8_t> EncodePng(const Image& img) {
  std::vector<uint8_t> raw;
  const size_t stride = static_cast<size_t>(img.w) * img.channels;
  raw.reserve((stride + 1) * img.h);
  for (int y = 0; y < img.h; ++y) {
    raw.push_back(0); // filter: none
    raw.insert(raw.end(), img.px.begin() + static_cast<long>(y * stride), img.px.begin() + static_cast<long>((y + 1) * stride));
  }
  // zlib stream of stored (uncompressed) deflate blocks: simple and exact; the engine recompresses
  std::vector<uint8_t> z = {0x78, 0x01};
  size_t pos = 0;
  do {
    const size_t len = std::min<size_t>(65535, raw.size() - pos);
    const bool last = pos + len == raw.size();
    z.push_back(last ? 1 : 0);
    Put16le(z, static_cast<uint16_t>(len));
    Put16le(z, static_cast<uint16_t>(~len & 0xFFFF));
    z.insert(z.end(), raw.begin() + static_cast<long>(pos), raw.begin() + static_cast<long>(pos + len));
    pos += len;
  } while (pos < raw.size());
  Put32(z, Adler32(raw.data(), raw.size()));

  std::vector<uint8_t> o = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
  std::vector<uint8_t> ihdr;
  Put32(ihdr, static_cast<uint32_t>(img.w));
  Put32(ihdr, static_cast<uint32_t>(img.h));
  ihdr.push_back(8);
  ihdr.push_back(img.channels == 4 ? 6 : img.channels == 1 ? 0 : 2);
  ihdr.push_back(0); ihdr.push_back(0); ihdr.push_back(0);
  Chunk(o, "IHDR", ihdr);
  if (!img.linear) Chunk(o, "sRGB", {0});
  Chunk(o, "IDAT", z);
  Chunk(o, "IEND", {});
  return o;
}

bool DecodeOwnPng(const std::vector<uint8_t>& b, Image& out) {
  if (b.size() < 8 + 25 || b[1] != 'P' || b[2] != 'N' || b[3] != 'G') return false;
  size_t p = 8;
  std::vector<uint8_t> z;
  out = Image();
  out.linear = true;
  while (p + 12 <= b.size()) {
    const uint32_t len = Get32(&b[p]);
    if (p + 12 + len > b.size()) return false;
    const std::string type(reinterpret_cast<const char*>(&b[p + 4]), 4);
    if (Crc32(&b[p + 4], len + 4) != Get32(&b[p + 8 + len])) return false;
    const uint8_t* d = &b[p + 8];
    if (type == "IHDR") {
      out.w = static_cast<int>(Get32(d)); out.h = static_cast<int>(Get32(d + 4));
      out.channels = d[9] == 6 ? 4 : d[9] == 0 ? 1 : 3;
      if (d[8] != 8) return false;
    } else if (type == "sRGB") out.linear = false;
    else if (type == "IDAT") z.insert(z.end(), d, d + len);
    p += 12 + len;
  }
  if (z.size() < 6) return false;
  std::vector<uint8_t> raw;
  size_t q = 2;
  for (;;) {
    if (q + 5 > z.size()) return false;
    const bool last = z[q] & 1;
    if ((z[q] >> 1) != 0) return false; // only stored blocks
    const uint16_t len = static_cast<uint16_t>(z[q + 1] | (z[q + 2] << 8));
    const uint16_t nlen = static_cast<uint16_t>(z[q + 3] | (z[q + 4] << 8));
    if (static_cast<uint16_t>(~len) != nlen || q + 5 + len > z.size()) return false;
    raw.insert(raw.end(), z.begin() + static_cast<long>(q + 5), z.begin() + static_cast<long>(q + 5 + len));
    q += 5 + len;
    if (last) break;
  }
  if (q + 4 > z.size() || Get32(&z[q]) != Adler32(raw.data(), raw.size())) return false;
  const size_t stride = static_cast<size_t>(out.w) * out.channels;
  if (raw.size() != (stride + 1) * out.h) return false;
  out.px.clear();
  for (int y = 0; y < out.h; ++y) {
    if (raw[y * (stride + 1)] != 0) return false;
    out.px.insert(out.px.end(), raw.begin() + static_cast<long>(y * (stride + 1) + 1), raw.begin() + static_cast<long>((y + 1) * (stride + 1)));
  }
  return true;
}

std::vector<uint8_t> EncodeWav(const Sound& s) {
  std::vector<uint8_t> o;
  const uint32_t data = static_cast<uint32_t>(s.samples.size() * 2);
  o.insert(o.end(), {'R', 'I', 'F', 'F'});
  Put32le(o, 36 + data);
  o.insert(o.end(), {'W', 'A', 'V', 'E', 'f', 'm', 't', ' '});
  Put32le(o, 16);
  Put16le(o, 1);  // PCM
  Put16le(o, 1);  // mono
  Put32le(o, static_cast<uint32_t>(s.rate));
  Put32le(o, static_cast<uint32_t>(s.rate * 2));
  Put16le(o, 2);
  Put16le(o, 16);
  o.insert(o.end(), {'d', 'a', 't', 'a'});
  Put32le(o, data);
  for (int16_t v : s.samples) Put16le(o, static_cast<uint16_t>(v));
  return o;
}

bool WriteFile(const std::string& path, const std::vector<uint8_t>& bytes) {
  FILE* f = std::fopen(path.c_str(), "wb");
  if (!f) return false;
  const bool ok = std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size();
  return std::fclose(f) == 0 && ok;
}

} // namespace yrart
