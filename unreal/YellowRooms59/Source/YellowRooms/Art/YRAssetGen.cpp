#include "YRAssetGenParts.h"

#include <algorithm>
#include <cmath>
#include <functional>

namespace yrart {

using namespace parts;


// ------------------------------------------------------------------ textures
Image Wallpaper() {
  // The prototype's 0.5 m tile, twice in each direction per 1.0 m texture: stripes, and on every other one a row of pointed
  // ovals. Printed in one ink, a little darker than its ground, on paper with the grain of coarse linen pressed into it.
  const int S = Px(1024), bands = 12;
  constexpr double kBand = 1000 * kWallpaperRepeat / 12, kRow = 1000 * kWallpaperRepeat / 24; // mm
  const double base[3] = {200, 186, 136};
  return Make(S, S, false, [&](int px, int py, double& r, double& g, double& b) {
    const double u = (px + .5) / S, v = (py + .5) / S, texel = 1000.0 / S; // mm
    // never printed quite true: the roller gave a little
    const double x = u * 1000 + .5 * (Fbm(u, v, 30, 2, 16) - .5), y = v * 1000 + .5 * (Fbm(u, v, 30, 2, 17) - .5);
    const int band = static_cast<int>(std::floor(x / kBand) + bands) % bands;
    const double bx = x - std::floor(x / kBand) * kBand, edge = std::min(bx, kBand - bx);
    const auto Ink = [&](double d, double wide) { return std::min(1.0, std::max(0.0, .5 + (wide / 2 - d) / std::max(texel, .35))); }; // a line `wide` across, d from its middle
    double ink = 0, raised = 0, k = band % 2 == 0 ? 1.0 : .975;
    ink += .050 * (1 - Smooth(.3, 1.5, edge));
    if (band % 2 == 0) {
      const double cy = (std::fmod(y + (band % 4 == 0 ? 0 : kRow / 2) + kRow, kRow) / kRow - .5) * kRow, m = std::abs(bx - kBand / 2), n = std::abs(cy), t = n / (.36 * kRow);
      if (t < 1) {
        const double half = .12 * kBand * std::sqrt(1 - t * t) * (1 - .35 * t), in = half - m;
        ink += .050 * Ink(std::abs(in), 1.5);                                          // its outline
        if (in > 0) {
          ink += .014 + .020 * Ink(std::abs(in - 2.3), .5);                            // a finer one inside
          const double rib = (n + .8 * m) / 3.1, off = std::abs(rib - std::floor(rib + .5)) * 3.1 * .78;
          ink += in > 2.6 ? .018 * Ink(m, .5) + .013 * Ink(off, .4) : 0;               // and the ribs of a leaf
        }
        raised = Smooth(-.8, .6, in);
      }
      // a bud between one and the next, on a thread that joins them
      const double dy = std::abs(n - kRow / 2), far = std::hypot(m, dy), way = std::atan2(dy, m), petal = 2.5 * (.62 + .38 * std::abs(std::cos(2 * way)));
      ink += .052 * Ink(far, 2 * petal) - .030 * Ink(far, 1.1);
      if (t >= 1 && far > petal) ink += .016 * Ink(m, .5);
    } else {
      for (double at : {.3, .7}) { const double d = std::abs(bx - at * kBand); ink += .038 * Ink(d, 1.3) + .012 * Ink(std::abs(d - 2.2), .5); }
    }
    // ink on paper: a little uneven in itself
    k *= 1 - ink * (.86 + .28 * Fbm(u, v, 160, 2, 18));
    const double linen = Streak(u, v, 430, 34, 19) + Streak(v, u, 430, 34, 20) - 1;
    const double fib = Fbm(u, v, 128, 3, 11) - .5, blot = Fbm(u, v, 8, 4, 12) - .5, grain = Grain(u, v, S, 15);
    k *= 1 + .045 * fib + .05 * blot + .030 * linen + .035 * grain;
    const double warm = 1 + .03 * blot;
    r = base[0] * k * warm; g = base[1] * k; b = base[2] * k * (2 - warm);
    // paper on old plaster: its print stands a little proud, what lies under it shows, and each length meets the next in a seam
    const double seam = std::min(px, S - px) * texel; // mm; its bottom is the first column
    Lay(.07 * raised + .55 * (Fbm(u, v, 5, 3, 13) - .5) + .16 * (Fbm(u, v, 22, 3, 14) - .5) + .035 * fib + .050 * linen + .02 * grain - .22 * (1 - Smooth(.2, 1.1, seam)) + .12 * (1 - Smooth(1, 9, seam)),
        .66 - .07 * raised + .14 * blot);
  });
}

Image Carpet() {
  // Loop pile, flecked: every loop is a bow of twisted yarn, 5 x 6 mm, that leans its own way and presses against the next.
  // The lines they were stitched in can still be made out, but nothing in them is quite even.
  const int S = Px(1024), lines = 160, stitches = 128;
  constexpr double kAcross = 1000 * kCarpetRepeat / 160, kAlong = 1000 * kCarpetRepeat / 128; // mm
  return Make(S, S, false, [&](int px, int py, double& r, double& g, double& b) {
    const double u = (px + .5) / S, v = (py + .5) / S;
    const double x = (u + .0042 * (Fbm(u, v, 7, 3, 21) - .5) + .0016 * (Fbm(u, v, 40, 2, 22) - .5)) * lines;
    const double y = (v + .0042 * (Fbm(u, v, 7, 3, 23) - .5) + .0022 * (Fbm(u, v, 40, 2, 24) - .5)) * stitches;
    const int ci = static_cast<int>(std::floor(x)), cj = static_cast<int>(std::floor(y));
    double high = 0, p = 0, q = 0, wide = 1;
    int li = 0, lj = 0;
    for (int i = ci - 1; i <= ci + 1; ++i) for (int j = cj - 2; j <= cj + 2; ++j) {
      const int a = (i % lines + lines) % lines, c = (j % stitches + stitches) % stitches;
      const double dx = (x - i - .5 - .36 * (Hash2(a, c, 25) - .5)) * kAcross, dy = (y - j - .5 - .5 * (a & 1) - .50 * (Hash2(a, c, 26) - .5)) * kAlong;
      const double lean = 1.1 * (Hash2(a, c, 27) - .5), along = dy * std::cos(lean) + dx * std::sin(lean), off = dx * std::cos(lean) - dy * std::sin(lean);
      const double half = 4.6 * (.82 + .36 * Hash2(a, c, 28)), w = 3.0 * (.80 + .40 * Hash2(a, c, 29)), e = along * along / (half * half) + off * off / (w * w);
      if (e >= 1) continue;
      const double h = (.66 + .34 * Hash2(a, c, 30)) * std::sqrt(1 - e);
      if (h > high) { high = h; p = along; q = off; wide = w; li = a; lj = c; }
    }
    // two plies laid round each other, and the fibres in them
    const uint32_t own = 1000u + static_cast<uint32_t>(li * stitches + lj);
    const double lay = p / 3.1 + q / 4.2 + Hash2(li, lj, 31), ply = std::abs(std::sin(kPi * lay));
    const double fibre = TileNoise(p * 1.5 + q * 1.1 + 40, (q * 1.5 - p * 1.1) * 3.4 + 90, 4096, own) - .5, stray = Grain(u, v, S, 32);
    const double groove = Smooth(.0, .42, ply), round = 1 - .30 * std::min(1.0, q * q / (wide * wide));
    const double hue = Hash2(li, lj, 33), tone = Hash2(li, lj, 34);
    // most of the yarn is one dull brown; some of it was spun darker, some paler, some of grey wool
    double t = .90 + .22 * tone, grey = .25 * Hash2(li, lj, 35);
    if (hue < .085) t *= .60; else if (hue < .20) t *= .80; else if (hue > .955) t *= 1.32; else if (hue > .87) t *= 1.17; else if (hue > .80) grey = 1;
    const double mottle = Fbm(u, v, 6, 4, 36) - .5;
    const double k = t * (.40 + .66 * std::pow(high, .62)) * (.80 + .20 * groove) * round * (1 + .24 * fibre + .34 * stray) * (1 + .16 * mottle);
    r = (136 - 8 * grey) * k; g = (118 - 3 * grey) * k; b = (85 + 7 * grey) * k;
    Lay(3.0 * high + .30 * groove * high + .22 * fibre + .20 * stray + 1.6 * mottle, .95 - .05 * high);
  });
}

Image CeilingTile() {
  const int S = Px(512), f = S / 512; // the drawing is in 512ths
  std::vector<float> fis(static_cast<size_t>(S) * S, 0.f);
  uint64_t seed = 7;
  auto Rnd = [&]() { seed = (seed * 16807) % 2147483647; return static_cast<double>(seed) / 2147483647.0; };
  for (int n = 0; n < 700; ++n) {
    double x = Rnd() * 512, y = Rnd() * 512, a = Rnd() * kPi * 2;
    const double len = 4 + Rnd() * 12;
    for (int s = 0; s < len; ++s) {
      a += (Rnd() - 0.5) * 0.9;
      const double x0 = x, y0 = y;
      x += std::cos(a); y += std::sin(a);
      const float deep = static_cast<float>(0.5 + Rnd() * 0.5);
      for (int q = 1; q <= f; ++q) {
        const int cx = static_cast<int>(std::lround((x0 + (x - x0) * q / f) * f)), cy = static_cast<int>(std::lround((y0 + (y - y0) * q / f) * f)), wide = f / 2;
        for (int j = -wide; j <= wide; ++j) for (int i = -wide; i <= wide; ++i) {
          if (i * i + j * j > wide * wide) continue;
          float& t = fis[static_cast<size_t>(((cy + j) % S + S) % S) * S + ((cx + i) % S + S) % S];
          t = std::max(t, deep);
        }
      }
    }
  }
  return Make(S, S, false, [&](int x, int y, double& r, double& g, double& b) {
    const double u = static_cast<double>(x) / S, v = static_cast<double>(y) / S;
    const double e = static_cast<double>(std::min(std::min(x, S - 1 - x), std::min(y, S - 1 - y))) / f, open = fis[static_cast<size_t>(y) * S + x];
    double k = 1 - 0.16 * open;
    const bool hole = Hash2(x / f, y / f, 5) < 0.012 && (f == 1 || std::hypot(x % f + .5 - f / 2.0, y % f + .5 - f / 2.0) < f / 2.0);
    k *= hole ? 0.75 : 1;
    k *= 1 + 0.05 * (Fbm(u, v, 32, 3, 31) - 0.5);
    // the panel's bevelled edge, just inside the tee (the tee itself is geometry)
    k *= 0.86 + 0.14 * Smooth(0, 9, e);
    r = 218 * k; g = 208 * k; b = 178 * k;
    Lay(-.9 * open - .9 * hole + .35 * (Fbm(u, v, 48, 3, 32) - .5) + .10 * Grain(u, v, S, 33) - 1.8 * (1 - Smooth(0, 9, e)), .92);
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

/** Trowelled concrete, walked and driven on for decades: the tone of one point of the floor. */
double FloorTone(double u, double v, int size) {
  const double soft = Fbm(u, v, 4, 6, 51) - .5, fine = Fbm(u, v, 260, 2, 56) - .5, grain = Grain(u, v, size, 52);
  const double open = Smooth(.40, .64, Fbm(u, v, 5, 5, 54)); // 0 where the trowel closed it and it still has a dull shine, 1 where the sand shows
  const Plate arm = Packed(u, v, 6, 58); // the trowel went over it in arcs, hardly to be seen any more
  const double arc = TileNoise(400 + 460 * std::hypot(arm.x + .10 * (Hash2(arm.a, arm.b, 59) - .5), arm.y + .10 * (Hash2(arm.a, arm.b, 60) - .5)), 3.7 * arm.a + 11.3 * arm.b, 4096, 61) - .5;
  const Bit sand = Stones(u, v, 340, .55, .44, 62), pit = Pores(u, v, 70, .17, .20, 53), small = Pores(u, v, 210, .20, .30, 63), drop = Drops(u, v, 13, .45, .30, 57);
  // as thin as hairs, and only where it dried too fast
  const Plate skin = Packed(u + .040 * (Fbm(u, v, 13, 5, 64) - .5), v + .040 * (Fbm(u, v, 13, 5, 65) - .5), 13, 66);
  const double craze = Hair(skin.edge, .00022) * Smooth(.52, .66, Fbm(u, v, 4, 3, 67)), scrape = Scratched(u, v, 9, .75, .95, .00035, 68);
  double k = 1 + .20 * soft + .11 * fine + .17 * grain + .05 * open;
  k *= 1 + .05 * arc * (1 - .7 * open);
  k *= 1 + (.25 + .75 * open) * sand.in * .42 * (sand.tone - .48);
  k *= 1 - .34 * pit.in * (.45 + .55 * pit.dome) - .17 * small.in;
  k *= 1 - .10 * Smooth(.56, .70, Fbm(u, v, 9, 6, 69)) + .05 * Smooth(.60, .74, Fbm(u, v, 14, 5, 70)); // what was spilt and trodden in, what was scoured
  k *= 1 - (.05 + .05 * drop.tone) * drop.in * Smooth(0, .25, drop.dome) - .05 * drop.in * (1 - Smooth(.0, .16, drop.dome));
  k *= 1 - .34 * craze + .09 * scrape;
  Lay(1.6 * soft + .10 * arc + .22 * fine + (.10 + .10 * open) * grain + (.15 + .45 * open) * sand.dome * sand.tone - 1.9 * std::sqrt(pit.dome) * std::min(1.0, pit.size * 900) - .5 * small.dome - .5 * craze - .08 * scrape, .62 + .22 * open + .30 * soft + .10 * pit.in + .06 * scrape);
  return k;
}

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
  const int S = Px(1024);
  return Make(S, S, false, [&](int x, int y, double& r, double& g, double& b) {
    const double k = FloorTone(static_cast<double>(x) / S, static_cast<double>(y) / S, S);
    r = 137 * k; g = 135 * k; b = 130 * k;
  });
}

Image RoadPaint() {
  const int S = Px(1024);
  return Make(S, S, false, [&](int x, int y, double& r, double& g, double& b) {
    const double u = static_cast<double>(x) / S, v = static_cast<double>(y) / S, k = FloorTone(u, v, S);
    // worn through where tyres and feet went, off every stone that stood up, and speckled everywhere
    const double wear = .52 * Fbm(u, v, 10, 4, 71) + .24 * Fbm(u, v, 46, 3, 72) + .24 * Fbm(u, v, 230, 2, 73) - .05 * (Here().mm > .35);
    const Plate chip = Packed(u + .012 * (Fbm(u, v, 34, 4, 74) - .5), v + .012 * (Fbm(u, v, 34, 4, 75) - .5), 62, 76);
    const double film = Smooth(.448, .462, wear), rim = film * (1 - Smooth(.462, .492, wear));
    const Bit hole = Pores(u, v, 190, .30, .36, 77);
    const double crack = Hair(chip.edge, .00030) * Smooth(.47, .37, Fbm(u, v, 7, 4, 78)), paint = film * (.93 - .20 * rim) * (1 - .8 * hole.in);
    const double dirt = 1 + .16 * (Fbm(u, v, 12, 5, 79) - .5) - .09 * Smooth(.50, .80, Fbm(u, v, 5, 6, 80)) - .06 * (Fbm(u, v, 90, 3, 122) - .5) - .22 * crack;
    r = 137 * k * (1 - paint) + 190 * (.78 + .22 * k) * dirt * paint;
    g = 135 * k * (1 - paint) + 188 * (.78 + .22 * k) * dirt * paint;
    b = 130 * k * (1 - paint) + 178 * (.78 + .22 * k) * dirt * paint;
    Lay(Here().mm * (1 - .35 * paint) + .42 * paint - .25 * crack * paint, Here().rough * (1 - paint) + (.52 + .10 * rim) * paint);
  });
}

Image ConcreteWall() {
  // two form panels, 1.2 x 2.4 m, with the marks of their ties
  const int S = Px(1024);
  const double metre = kConcreteRepeat;
  return Make(S, S, false, [&](int x, int y, double& r, double& g, double& b) {
    const double u = static_cast<double>(x) / S, v = static_cast<double>(y) / S;
    const int panel = u < 0.5 ? 0 : 1;
    const double soft = Fbm(u, v, 5, 6, 81) - .5, fine = Fbm(u, v, 280, 2, 90) - .5, grain = Grain(u, v, S, 82);
    // the plywood it was poured against left its own face in it
    const double ply = Streak(v, u, 6, 420, 91) * .6 + Streak(v, u, 15, 900, 92) * .4 - .5;
    double k = (panel ? .985 : 1.015) * (1 + .15 * soft + .10 * fine + .13 * grain + .045 * ply);
    // water has run down it for years
    const double run = .45 * Streak(u + .004 * (Fbm(u, v, 6, 3, 93) - .5), v, 9, 1, 83) + .25 * Streak(u, v, 74, 2, 84) + .30 * Fbm(u, v, 4, 5, 86);
    k *= 1 - .12 * Smooth(.50, .78, run) - .035 * Smooth(.70, .92, Streak(u, v, 230, 2, 94)) * Smooth(.45, .60, run);
    // air that could not get out while it set: many small holes, a few large, more of them in some places
    Bit hole = Pores(u, v, 54, .55, .19, 85);
    const Bit small = Pores(u, v, 170, .24, .30, 88);
    const double airy = .20 + 1.3 * Fbm(u, v, 5, 3, 89) - .30;
    if (hole.kind > airy) hole.in = hole.dome = 0;
    k *= 1 - .40 * hole.in * (.55 + .45 * hole.dome) - .22 * small.in;
    const Plate skin = Packed(u + .05 * (Fbm(u, v, 11, 5, 95) - .5), v + .05 * (Fbm(u, v, 11, 5, 96) - .5), 9, 97);
    const double craze = Hair(skin.edge, .00017) * Smooth(.54, .66, Fbm(u, v, 4, 3, 98));
    k *= 1 - .24 * craze;
    const double wob = .0028 * (Fbm(u, v, 50, 4, 99) - .5);
    const double du = std::min(std::fmod(u, 0.5), 0.5 - std::fmod(u, 0.5)) * metre + wob, dv = std::min(v, 1 - v) * metre + wob, joint = std::min(du, dv);
    const double seam = 1 - Smooth(.0014, .0044, joint);
    k *= 1 - .24 * seam - .05 * (1 - Smooth(.004, .05, joint)) + .07 * (1 - Smooth(.0, .0020, std::abs(joint - .0062)));
    double tie = 0, plug = 0;
    int n = 0;
    for (double tu : {0.125, 0.375, 0.625, 0.875})
      for (double tv : {0.18, 0.50, 0.82}) {
        const double m = std::hypot(u - tu, v - tv) * metre + .5 * wob;
        const bool filled = Hash2(++n, 1, 100) < .42; // some were stopped with mortar
        const double in = 1 - Smooth(.0125, .0142, m);
        k *= 1 - (filled ? .10 * (1 - Smooth(.0, .0012, std::abs(m - .0134))) - .06 * in : .46 * in * Smooth(.016, .004, m) + .16 * in) - .05 * (1 - Smooth(.015, .034, m));
        if (filled) plug = std::max(plug, in); else tie = std::max(tie, in);
        const double below = (v - tv) * metre; // rust from the tie
        if (below > .008) k *= 1 - .055 * (filled ? .3 : 1) * (1 - Smooth(.003, .010, std::abs(u - tu) * metre + 2 * wob)) * (1 - Smooth(.05, .34, below));
      }
    r = 171 * k; g = 169 * k; b = 164 * k;
    Lay((panel ? -.4 : .4) + 2.2 * (Fbm(u, v, 3, 3, 87) - .5) + .8 * soft + .16 * ply + .12 * fine + .12 * grain - 3.2 * std::sqrt(hole.dome) * std::min(1.0, hole.size * 500) - .7 * small.dome - 7 * tie - .5 * plug - 1.9 * seam + .5 * (1 - Smooth(0, .0022, std::abs(joint - .0062))) - .3 * craze, .78 + .25 * soft + .10 * fine);
  });
}

Image ConcreteCeiling() {
  // poured on sawn boards: each left its rings and its knots, its own depth, and a thin fin where it met the next
  const int S = Px(512), boards = 12;
  return Make(S, S, false, [&](int x, int y, double& r, double& g, double& b) {
    const double u = static_cast<double>(x) / S, v = static_cast<double>(y) / S;
    const double wide = 1000 * kConcreteRepeat / boards, wu = u + .0012 * (Fbm(u, v, 14, 3, 98) - .5);
    const int board = static_cast<int>(std::floor(wu * boards) + boards) % boards;
    const double e = wu * boards - std::floor(wu * boards), edge = std::min(e, 1 - e) * wide; // mm
    const Sawn w = SawnFace(v, (e - .5) * wide, 1000 * kConcreteRepeat, 560, 910 + 13 * static_cast<uint32_t>(board));
    const double soft = Fbm(u, v, 5, 5, 93) - .5, fine = Fbm(u, v, 260, 2, 94) - .5, grain = Grain(u, v, S, 96);
    Bit hole = Pores(u, v, 70, .30, .22, 97);
    if (hole.kind > .25 + 1.1 * (Fbm(u, v, 4, 3, 99) - .2)) hole.in = hole.dome = 0;
    const double fin = 1 - Smooth(.6, 2.4, edge), lime = Smooth(.60, .82, Fbm(u, v, 5, 6, 90)); // salts that came through with the wet
    double k = (.965 + .07 * Hash2(board, 0, 91)) * (1 + .13 * soft + .10 * fine + .10 * grain);
    k *= 1 - .070 * w.ring + .13 * w.fibre - .06 * w.knot;
    k *= 1 - .16 * (1 - Smooth(1.5, 4.5, edge)) + .20 * fin;
    k *= 1 - .36 * hole.in * (.5 + .5 * hole.dome) + .055 * lime;
    r = 168.5 * k; g = 166.5 * k; b = (160 + 3 * lime) * k;
    Lay(2.2 * (Hash2(board, 0, 95) - .5) + .30 * w.ring + .5 * w.fibre + .5 * w.knot + 1.0 * soft + .12 * grain + .14 * fine - 2.0 * std::sqrt(hole.dome) * std::min(1.0, hole.size * 600) + 2.6 * fin, .88 - .05 * w.ring);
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
  // rolled on long ago and dulled since: a skin like orange peel, scratches, and chips with a rim of rust
  const int S = Px(256);
  return Make(S, S, false, [&](int x, int y, double& r, double& g, double& b) {
    const double u = static_cast<double>(x) / S, v = static_cast<double>(y) / S;
    const double cloud = Fbm(u, v, 6, 5, 101) - .5, peel = Fbm(u, v, 240, 2, 102) - .5, dust = Grain(u, v, S, 107), wiped = Streak(u + .02 * (Fbm(u, v, 5, 3, 108) - .5), v, 60, 4, 109) - .5;
    const double line = Scratched(u, v, 11, .70, .95, .0005, 110), deep = Scratched(u, v, 7, .45, .7, .0007, 111);
    // chips lie together where things were knocked against it
    Bit chip = Pores(u, v, 58, .60, .30, 112);
    const double knocked = Fbm(u, v, 5, 4, 113);
    if (chip.kind > 3.2 * (knocked - .50)) chip.in = chip.dome = 0;
    const double field = Fbm(u, v, 9, 6, 103), off = Smooth(.672, .690, field + .05 * (Fbm(u, v, 70, 3, 114) - .5)), halo = Smooth(.60, .69, field);
    const double bare = std::max(off, chip.in), old = Fbm(u, v, 60, 4, 105);
    double k = 1 + .10 * cloud + .04 * peel + .10 * dust + .05 * wiped + .10 * line - .05 * halo;
    const double kr = (.72 + .62 * (old - .3)) * (1 + .5 * dust);
    r = 178 * k; g = (182 - 5 * halo) * k; b = (180 - 14 * halo) * k;
    r += (142 * kr - r) * .86 * bare; g += (102 * kr - g) * .86 * bare; b += (70 * kr - b) * .86 * bare;
    const double mark = deep * (1 - bare);
    r *= 1 - .24 * mark; g *= 1 - .27 * mark; b *= 1 - .30 * mark;
    Lay(.05 * peel + .25 * cloud + .02 * dust - .05 * line - .10 * deep - .16 * bare + .45 * off * (old - .5), .40 + .20 * (Fbm(u, v, 7, 4, 106) - .5) + .10 * wiped + .46 * bare + .10 * line);
  });
}

Image Timber() {
  const int S = Px(512), boards = 8;
  return Make(S, S, false, [&](int x, int y, double& r, double& g, double& b) {
    const double u = static_cast<double>(x) / S, v = static_cast<double>(y) / S, wide = 1000 * kTimberRepeat / boards;
    const int board = static_cast<int>(v * boards);
    const double e = v * boards - board, edge = std::min(e, 1 - e) * wide + 1.2 * (Fbm(u, v, 40, 3, 118) - .5); // mm
    const Sawn w = SawnFace(u, (e - .5) * wide, 1000 * kTimberRepeat, 900, 1200 + 17 * static_cast<uint32_t>(board));
    const double soft = Fbm(u, v, 6, 5, 114) - .5, grain = Grain(u, v, S, 119), check = Scratched(u, v, 12, .45, .95, .0011, 113, 0, .05);
    const double saw = Streak(u, v, 300, 9, 120) - .5; // across it, the marks of the blade
    double k = .90 + .20 * Hash2(board, 1, 111);
    k *= 1 - .30 * w.ring + .42 * w.fibre + .16 * grain + .05 * saw + .16 * soft;
    k *= 1 - .38 * w.knot;
    k *= 1 - .50 * check;
    k *= .34 + .66 * Smooth(1.2, 5.0, edge);
    const double red = .5 * w.ring + .8 * w.knot + .5 * (Hash2(board, 3, 112) - .5), old = Smooth(.45, .75, Fbm(u, v, 4, 4, 117)); // it greys where hands and weather had it
    r = (172 - 8 * old) * k; g = (148 - 9 * red - 2 * old) * k; b = (115 - 16 * red + 8 * old) * k;
    Lay(1.0 * (Hash2(board, 2, 116) - .5) + .30 * w.ring + .9 * w.fibre + .10 * saw + .16 * grain + .25 * w.knot - 1.5 * check - 5 * (1 - Smooth(.8, 4.5, edge)), .80 - .06 * w.ring);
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
  const int S = Px(1024), across = 4, courses = 8;
  const double metre = kBlockRepeat;
  return Make(S, S, false, [&](int x, int y, double& r, double& g, double& b) {
    const double u = static_cast<double>(x) / S, v = static_cast<double>(y) / S;
    const int row = static_cast<int>(v * courses);
    const double a = u * across + (row % 2 ? 0.5 : 0.0), e = a - std::floor(a), f = v * courses - row;
    const int col = static_cast<int>(std::floor(a)) % across;
    const Bit nick = Stones(u, v, 26, .20, .30, 139); // corners and arrises that were knocked off before it was laid
    const double coarse = Fbm(u, v, 110, 3, 136) - .5, grain = Grain(u, v, S, 133);
    const double du = std::min(e, 1 - e) * metre / across, dv = std::min(f, 1 - f) * metre / courses;
    const double joint = std::min(du, dv) + .0030 * (Fbm(u, v, 60, 4, 138) - .5) - .0050 * nick.dome * (1 - Smooth(.006, .014, std::min(du, dv)));
    const double bed = 1 - Smooth(.0040, .0068, joint); // struck with a round iron
    // open pores that the paint never closed: between the grains, of any shape
    const Bit pore = Pores(u, v, 128, .50, .36, 134), fine = Pores(u, v, 300, .40, .40, 137);
    const double face = 1 - bed;
    double k = .945 + .09 * Hash2(col, row, 131);
    k *= 1 + .12 * (Fbm(u, v, 6, 5, 132) - .5) + .10 * coarse + .12 * grain;
    k *= 1 - face * (.34 * pore.in * (.4 + .6 * pore.dome) + .15 * fine.in);
    k *= 1 - .20 * bed - .16 * (1 - Smooth(.0, .0018, std::abs(joint - .0052))) - .04 * (1 - Smooth(.008, .02, joint));
    const double run = Smooth(.80, .96, Streak(u, v, 210, 5, 140)); // where the coat ran
    k *= 1 + .035 * run;
    r = 186 * k; g = 184 * k; b = 178 * k;
    Lay(.9 * (Hash2(col, row, 135) - .5) + face * (.9 * coarse + .5 * (Fbm(u, v, 40, 3, 141) - .5) - 2.2 * std::sqrt(pore.dome) * std::min(1.0, pore.size * 700) - .7 * fine.dome) + .10 * grain + .15 * run - 3.4 * bed, .60 + .10 * (Fbm(u, v, 6, 5, 132) - .5) + .12 * pore.in * face);
  });
}

Image PeelPaint() {
  // Many coats of gloss on plaster. Damp got behind it: the coat has split into plates, and plate by plate it lets go, its edge
  // standing off the wall before it falls.
  const int S = Px(1024);
  return Make(S, S, false, [&](int x, int y, double& r, double& g, double& b) {
    const double u = static_cast<double>(x) / S, v = static_cast<double>(y) / S;
    const auto Damp = [](double p, double q) { p -= std::floor(p); q -= std::floor(q); return .46 * Fbm(p, q, 7, 3, 141) + .54 * Fbm(p, q, 26, 3, 142); };
    const double at = Damp(u, v);
    const double wu = u + .0120 * (Fbm(u, v, 30, 5, 155) - .5), wv = v + .0120 * (Fbm(u, v, 30, 5, 156) - .5);
    // large plates, each split again where it is worst
    const Plate big = Packed(wu, wv, 62, 143, .9), little = at > .55 ? Packed(wu, wv, 150, 144, .9) : Plate();
    const bool split = at > .575;
    const Plate& p = split ? little : big;
    const auto Fallen = [&](double from, double to) { const double d = Damp(from, to); return d + .05 * (Hash2(static_cast<int>(from * 8192), static_cast<int>(to * 8192), 157) - .5) > .618; };
    const bool gone = Fallen(wu - p.x, wv - p.y), beyond = Fallen(wu - p.nx, wv - p.ny);
    const double mm = p.edge * 1000 * kPeelRepeat; // from the edge of its plate
    const double bare = gone ? (beyond ? 1.0 : std::min(1.0, .5 + p.edge / Texel())) : (beyond ? std::max(0.0, .5 - p.edge / Texel()) : 0.0);
    const double worst = Smooth(.50, .62, at), crack = (1 - bare) * std::max(Hair(big.edge, .00014 + .00016 * worst) * Smooth(.485, .56, at), at > .55 ? Hair(little.edge, .00010 + .00014 * worst) * Smooth(.553, .605, at) : 0.0);
    const double lip = !gone ? (1 - Smooth(0, beyond ? 9 : 5, mm)) * (beyond ? 1 : .55 * worst) : 0, shade = gone && !beyond ? 1 - Smooth(0, 5, mm) : 0;
    double k = 1 + .09 * (Fbm(u, v, 5, 5, 145) - .5) + .04 * Grain(u, v, S, 146) + .025 * (Streak(u, v, 7, 640, 158) - .5); // the brush went along it
    const double run = .6 * Streak(u + .003 * (Fbm(u, v, 7, 3, 159) - .5), v, 14, 1, 147) + .4 * Streak(u, v, 84, 2, 148);
    k *= 1 - .13 * Smooth(.55, .85, run);
    k *= 1 - .52 * crack;
    k *= 1 + .05 * lip;
    const Bit pit = Pores(u, v, 260, .35, .36, 160);
    const double plaster = .62 + .26 * (Fbm(u, v, 9, 6, 149) - .5) + .16 * (Fbm(u, v, 320, 2, 161) - .5) + .16 * Grain(u, v, S, 150) - .14 * pit.in;
    const double t = (1 - bare) * k + bare * plaster * (1 - .42 * shade);
    r = 208 * t; g = (206 - 6 * bare) * t; b = (198 - 18 * bare) * t;
    Lay((1 - bare) * (1.1 + 1.7 * lip - .6 * crack + .05 * (Fbm(u, v, 200, 2, 151) - .5) + .05 * (Streak(u, v, 7, 640, 158) - .5)) + bare * (.5 * (Fbm(u, v, 60, 3, 152) - .5) + .2 * Grain(u, v, S, 150) - .4 * pit.dome) + 1.6 * (Fbm(u, v, 6, 3, 153) - .5),
        (1 - bare) * (.34 + .16 * (Fbm(u, v, 9, 4, 154) - .5) + .25 * crack) + bare * .92);
  });
}

Image BrickWall() {
  // 0.24 x 0.075 m in stretcher bond, the joints struck back and sooty
  const int S = Px(1024), across = 5, courses = 16;
  const double metre = kBrickRepeat;
  return Make(S, S, false, [&](int x, int y, double& r, double& g, double& b) {
    const double u = static_cast<double>(x) / S, v = static_cast<double>(y) / S;
    const double wu = u + .0024 * (Fbm(u, v, 22, 3, 151) - .5), wv = v + .0026 * (Fbm(u, v, 26, 3, 152) - .5);
    const int row = static_cast<int>(std::floor(wv * courses));
    const double a = wu * across + (row & 1 ? 0.5 : 0.0), e = a - std::floor(a), f = wv * courses - row;
    const int col = (static_cast<int>(std::floor(a)) + across) % across, line = (row + courses) % courses;
    // none was ever quite straight, and hardly one kept all its corners
    const double raw = std::min(std::min(e, 1 - e) * metre / across, std::min(f, 1 - f) * metre / courses);
    const Bit nick = Stones(u, v, 34, .42, .34, 165);
    const double joint = raw + .0026 * (Fbm(u, v, 90, 3, 166) - .5) - .0095 * nick.dome * (1 - Smooth(.008, .018, raw));
    const double brick = Smooth(.0044, .0060, joint), tone = Hash2(col, line, 153), hue = Hash2(col, line, 154), burnt = Hash2(col, line, 167);
    const double coarse = Fbm(u, v, 24, 5, 155) - .5, fine = Fbm(u, v, 190, 2, 168) - .5, grain = Grain(u, v, S, 156);
    const Bit pit = Pores(u, v, 74, .30, .34, 157), grit = Stones(u, v, 230, .42, .44, 169);
    const double fold = Smooth(.62, .74, Streak(u + .010 * (Fbm(u, v, 20, 2, 170) - .5), v + .016 * (Fbm(u, v, 14, 3, 171) - .5), 16, 150, 172)); // creases of the clay when it was thrown into its mould
    double k = .78 + .36 * tone;
    k *= 1 + .24 * coarse + .16 * fine + .20 * grain;
    k *= 1 + (burnt < .35 ? .30 : .10) * (e - .5) * (hue > .5 ? 1 : -1); // one end lay nearer to the fire
    k *= 1 - .34 * pit.in * (.4 + .6 * pit.dome) - .14 * fold;
    k *= 1 + grit.in * (grit.kind < .3 ? .34 : -.22) * grit.tone;
    k *= 1 - .14 * (1 - Smooth(.006, .012, joint));
    const Bit sand = Stones(u, v, 300, .60, .46, 173);
    const double m = .80 + .22 * (Fbm(u, v, 40, 4, 158) - .5) + .20 * Grain(u, v, S, 159) + sand.in * .34 * (sand.tone - .45);
    const double lime = Smooth(.64, .82, Fbm(u, v, 5, 6, 160)) * (.30 + .30 * Fbm(u, v, 120, 2, 174)); // salts coming out of the wall
    const double smear = .55 * Smooth(.60, .74, Fbm(u, v, 30, 4, 175)) * (1 - Smooth(.007, .016, joint)); // mortar the trowel left on the face
    const double on = brick * (1 - smear);
    const double br = (133 + 30 * hue) * k, bg = (99 + 12 * hue) * k, bb = (84 + 8 * hue) * k;
    r = on * br + (1 - on) * 104 * m; g = on * bg + (1 - on) * 98 * m; b = on * bb + (1 - on) * 88 * m;
    r += (176 - r) * lime; g += (172 - g) * lime; b += (162 - b) * lime;
    const double body = Smooth(.0032, .0080, joint), lean = (Hash2(col, line, 161) - .5) * (e - .5) + (Hash2(col, line, 162) - .5) * (f - .5);
    Lay(body * (6 + 1.6 * (tone - .5) + 2.2 * lean + 1.7 * coarse + .35 * fine + .16 * grain - 2.4 * std::sqrt(pit.dome) * std::min(1.0, pit.size * 500) - .8 * fold + .4 * grit.dome) + (1 - body) * (1.2 * (Fbm(u, v, 60, 3, 164) - .5) + .30 * Grain(u, v, S, 159) + .6 * sand.dome), .90 - .06 * on * hue);
  });
}

Image PipeWrap() {
  // canvas wound round the pipe and painted over: u along the pipe, the turns 0.1 m wide
  const int S = Px(512), turns = 8;
  return Make(S, S, false, [&](int x, int y, double& r, double& g, double& b) {
    const double u = static_cast<double>(x) / S, v = static_cast<double>(y) / S;
    const double t = u * turns + v + 0.10 * (Fbm(u, v, 6, 3, 161) - 0.5), e = t - std::floor(t);
    const double weave = std::sin(2 * kPi * u * 128) * std::sin(2 * kPi * v * 128);
    double k = 1 + 0.035 * weave + 0.16 * (Fbm(u, v, 6, 5, 162) - 0.5) + 0.10 * Grain(u, v, S, 163);
    k *= 1 - 0.30 * (1 - Smooth(0.0, 0.07, e)) + 0.06 * Smooth(0.86, 0.98, e); // the edge of each turn lies on the last
    const double dirt = Smooth(0.52, 0.80, Fbm(u, v, 5, 5, 164));
    k *= 1 - 0.34 * dirt;
    r = 208 * k; g = (204 - 8 * dirt) * k; b = (192 - 22 * dirt) * k;
    Lay(1.3 * e * Smooth(0, .03, e) + .16 * weave + 1.1 * (Fbm(u, v, 14, 3, 165) - .5) + .10 * Grain(u, v, S, 163), .62 + .22 * dirt);
  });
}

Image RustMetal() {
  // the dark skin it left the mill with, flaking off; brown rust under it, eaten into pits; orange where it is still wet
  const int S = Px(512);
  return Make(S, S, false, [&](int x, int y, double& r, double& g, double& b) {
    const double u = static_cast<double>(x) / S, v = static_cast<double>(y) / S;
    const double fine = Fbm(u, v, 210, 2, 178) - .5, grain = Grain(u, v, S, 175), mid = Fbm(u, v, 40, 4, 174) - .5;
    const double eaten = .6 * Fbm(u, v, 5, 6, 171) + .4 * Fbm(u, v, 30, 4, 172) + .05 * fine, old = Smooth(.452, .478, eaten), lip = Smooth(.415, .452, eaten) * (1 - old);
    const double fresh = Smooth(.58, .72, Fbm(u, v, 12, 6, 173) + .05 * mid);
    const Bit pit = Pores(u, v, 105, .62, .40, 179), flake = Stones(u, v, 190, .50, .46, 180);
    double k = 1 + .30 * mid + .24 * fine + .18 * grain;
    k *= 1 - old * .34 * pit.in * (.4 + .6 * pit.dome) + old * .30 * flake.in * (flake.tone - .40) - .10 * (1 - old) * (Streak(u, v, 260, 12, 181) - .5) + .12 * lip;
    r = ((1 - old) * 88 + old * 122) * k; g = ((1 - old) * 78 + old * 84) * k; b = ((1 - old) * 70 + old * 58) * k;
    const double wet = fresh * (.35 + .65 * old);
    r += (164 * k - r) * .75 * wet; g += (101 * k - g) * .75 * wet; b += (54 * k - b) * .75 * wet;
    Lay(old * (-.45 + .9 * mid + .35 * fine + .16 * grain + .35 * flake.dome - 1.1 * std::sqrt(pit.dome) * std::min(1.0, pit.size * 420)) + .30 * lip + .6 * wet * Fbm(u, v, 60, 3, 176) + .3 * (Fbm(u, v, 5, 3, 177) - .5), .44 + .42 * old + .06 * fresh);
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
  // over the paint of the cars: settled dust, drops that dried in it, runs, the marks of a sleeve
  const int S = Px(512);
  return Make(S, S, false, [&](int x, int y, double& r, double& g, double& b) {
    const double u = static_cast<double>(x) / S, v = static_cast<double>(y) / S;
    const double cloud = Fbm(u, v, 4, 6, 191) - .5, fine = Fbm(u, v, 200, 2, 195) - .5, grain = Grain(u, v, S, 192), run = Smooth(.60, .90, Streak(u + .006 * (Fbm(u, v, 9, 3, 196) - .5), v, 90, 3, 194));
    // a drop takes the dust to its edge and leaves it there
    double ring = 0, clean = 0;
    for (int l = 0; l < 2; ++l) {
      const Bit drop = Drops(u, v, l ? 118 : 52, l ? .34 : .30, .40, 193 + 20 * static_cast<uint32_t>(l));
      ring = std::max(ring, drop.in * (1 - Smooth(.06, .30, drop.dome)) * (.4 + .6 * drop.tone)); clean = std::max(clean, Smooth(.1, .4, drop.dome) * (.4 + .6 * drop.tone));
    }
    const double wipe = Smooth(.60, .74, Fbm(u + .3 * v, v, 4, 3, 197)) * (.6 + .8 * (Streak(u + .5 * v, v, 300, 3, 198) - .5));
    double k = 1 + .15 * cloud + .07 * fine + .09 * grain - .045 * run - .05 * clean + .035 * ring - .03 * wipe;
    r = 231 * k; g = 228 * k; b = 221 * k;
    Lay(.02 * grain + .02 * ring, .46 + .5 * cloud + .10 * run - .10 * clean + .12 * ring - .08 * wipe);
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

} // namespace yrart
