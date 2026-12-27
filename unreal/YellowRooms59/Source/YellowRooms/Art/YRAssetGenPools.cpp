// Level 7, Marram Baths. All of it original: its tiles, the light its water throws at walls and ceilings, and what
// can be heard in halls where every surface is hard and nobody swims.
#include "YRAssetGenSheet.h"

namespace yrart {

using namespace parts;

namespace {
/** A square tile of a wall: 1 on it and 0 in the joint, and how its rounded edge takes the light. */
struct Square {
  int i, j;
  double on, edge;
  Square(double u, double v, int n, double metres, double joint, double round) {
    i = static_cast<int>(u * n); j = static_cast<int>(v * n);
    const double fx = u * n - i, fy = v * n - j, m = metres / n, d = std::min(std::min(fx, 1 - fx), std::min(fy, 1 - fy)) * m;
    on = Smooth(joint * .7, joint * 1.25, d);
    edge = (1 - Smooth(joint, joint + round, fy * m)) - 1.4 * (1 - Smooth(joint, joint + round, (1 - fy) * m)) + .4 * (1 - Smooth(joint, joint + round, fx * m)) - .5 * (1 - Smooth(joint, joint + round, (1 - fx) * m));
  }
};
/** One round drop of air under water: a tone that climbs as it goes. */
void Blip(std::vector<double>& v, int rate, double at, double hz, double loud, double len, bool round) {
  const size_t from = static_cast<size_t>(at * rate), m = static_cast<size_t>(len * 6 * rate);
  double turn = 0;
  for (size_t j = 0; j < m; ++j) {
    const double t = static_cast<double>(j) / rate;
    turn += 2 * kPi * hz * (1 + .9 * t / len * .25) / rate;
    const size_t i = from + j;
    if (i >= v.size() && !round) break;
    v[i % v.size()] += loud * std::sin(turn) * std::exp(-t / len) * std::min(1.0, t / .0015);
  }
}
Sound Ending(std::vector<double> v, int rate, double level) {
  const size_t n = v.size(), tail = static_cast<size_t>(rate / 20);
  double mean = 0;
  for (double x : v) mean += x / static_cast<double>(n);
  for (size_t i = 0; i < n; ++i) v[i] = (v[i] - mean) * std::min(1.0, i / 64.0) * (i + tail > n ? static_cast<double>(n - 1 - i) / tail : 1);
  return Shut(v, rate, level / Peak(v));
}
} // namespace

Image PoolTile() {
  // glazed and without a flaw, one like the other: twelve by twelve
  const int S = Px(1024), n = 12;
  return Make(S, S, false, [&](int px, int py, double& r, double& g, double& b) {
    const double u = (px + .5) / S, v = (py + .5) / S;
    const Square q(u, v, n, kPoolTileRepeat, .0016, .0032);
    const double k = .945 + .030 * Hash2(q.i, q.j, 901) + .035 * (Fbm(u, v, 24, 2, 902) - .5) + .050 * q.edge;
    const double joint = .60 + .10 * (Fbm(u, v, 20, 3, 903) - .5) + .10 * Grain(u, v, S, 904), t = k * q.on + joint * (1 - q.on);
    r = 246 * t; g = 245 * t; b = (242 - 12 * (1 - q.on)) * t;
    // each was pressed into its bed by hand: what it mirrors is a little beside what its neighbour mirrors
    const double fx = u * n - q.i, fy = v * n - q.j, m = kPoolTileRepeat / n, d = std::min(std::min(fx, 1 - fx), std::min(fy, 1 - fy)) * m;
    Lay(Smooth(.0011, .0045, d) * (1.2 + .42 * ((Hash2(q.i, q.j, 905) - .5) * (fx - .5) + (Hash2(q.i, q.j, 906) - .5) * (fy - .5)) + .06 * (Fbm(u, v, 30, 2, 907) - .5)) + .2 * (1 - q.on) * Grain(u, v, S, 904), .08 + .05 * Hash2(q.i, q.j, 908) + .78 * (1 - q.on));
  });
}

Image Mosaic() {
  // little ones, twenty-four by twenty-four, of more than one firing
  const int S = Px(1024), n = 24;
  return Make(S, S, false, [&](int px, int py, double& r, double& g, double& b) {
    const double u = (px + .5) / S, v = (py + .5) / S;
    const Square q(u, v, n, kMosaicRepeat, .0011, .0020);
    const double fire = Hash2(q.i, q.j, 911), k = .84 + .13 * fire + .04 * (Fbm(u, v, 48, 2, 912) - .5) + .06 * q.edge;
    const double joint = .66 + .08 * (Fbm(u, v, 24, 3, 913) - .5) + .08 * Grain(u, v, S, 914), t = k * q.on + joint * (1 - q.on), warm = (Hash2(q.i, q.j, 915) - .5) * q.on;
    r = (243 + 9 * warm) * t; g = 243 * t; b = (243 - 10 * warm) * t;
    const double fx = u * n - q.i, fy = v * n - q.j, m = kMosaicRepeat / n, d = std::min(std::min(fx, 1 - fx), std::min(fy, 1 - fy)) * m;
    Lay(Smooth(.0008, .0030, d) * (.9 + .30 * ((Hash2(q.i, q.j, 916) - .5) * (fx - .5) + (Hash2(q.i, q.j, 917) - .5) * (fy - .5)) + .20 * (Hash2(q.i, q.j, 918) - .5)) + .15 * (1 - q.on) * Grain(u, v, S, 914), .14 + .08 * fire + .68 * (1 - q.on));
  });
}

Image WaterLight() {
  // what a rippled surface does with the sun: every point of the water sends its light a little aside, and here is where it lands
  const int S = 512, fine = 3;
  struct Wave { int x, y; double high, at; };
  std::vector<Wave> waves;
  for (int k = 0; k < 26; ++k) {
    const double a = 2 * kPi * Hash2(k, 0, 921), l = 2.0 + 7.5 * std::pow(Hash2(k, 1, 921), 1.4);
    const int x = static_cast<int>(std::lround(l * std::cos(a))), y = static_cast<int>(std::lround(l * std::sin(a)));
    if (x || y) waves.push_back({x, y, .0105 * std::pow(std::hypot(x, y), -1.25), 2 * kPi * Hash2(k, 2, 921)});
  }
  std::vector<double> lit(static_cast<size_t>(S) * S, 0.0);
  const int m = S * fine;
  for (int j = 0; j < m; ++j) for (int i = 0; i < m; ++i) {
    const double u = (i + .5) / m, v = (j + .5) / m;
    double dx = 0, dy = 0;
    for (const Wave& w : waves) { const double c = w.high * std::cos(2 * kPi * (w.x * u + w.y * v) + w.at); dx += c * w.x; dy += c * w.y; }
    const double x = (u + dx) * S - .5, y = (v + dy) * S - .5, fx = x - std::floor(x), fy = y - std::floor(y);
    const int x0 = static_cast<int>(std::floor(x)), y0 = static_cast<int>(std::floor(y));
    for (int b = 0; b < 2; ++b) for (int a = 0; a < 2; ++a) lit[static_cast<size_t>(((y0 + b) % S + S) % S) * S + ((x0 + a) % S + S) % S] += (a ? fx : 1 - fx) * (b ? fy : 1 - fy) / (fine * fine);
  }
  std::vector<double> soft(lit.size(), 0.0);
  for (int py = 0; py < S; ++py) for (int px = 0; px < S; ++px) for (int y = -1; y < 2; ++y) for (int x = -1; x < 2; ++x)
    soft[static_cast<size_t>(py) * S + px] += lit[static_cast<size_t>((py + y + S) % S) * S + (px + x + S) % S] * (x ? 1 : 2) * (y ? 1 : 2) / 16;
  double by = .25; // a quarter is just as much light as without the water; what the brightest lines lose is made up for
  for (int k = 0; k < 12; ++k) { double mean = 0; for (double t : soft) mean += std::min(1.0, t * by) / static_cast<double>(soft.size()); by *= .25 / mean; }
  return Make(S, S, true, [&](int px, int py, double& r, double& g, double& b) { r = g = b = 255 * std::min(1.0, soft[static_cast<size_t>(py) * S + px] * by); });
}

Sound PoolUnder() {
  // the steps lead on: the water closes over the ears, and all of the hall is gone but for its lowest note
  const int rate = 24000;
  const size_t n = static_cast<size_t>(rate * 28 / 10);
  std::vector<double> v(n, 0.0);
  Whiten w{9501};
  Band f;
  double a = 0, b = 0;
  for (size_t i = 0; i < n; ++i) {
    const double t = static_cast<double>(i) / rate, q = w(), rush = std::exp(-std::pow((t - .28) / .20, 2));
    a += (.30 * std::exp(-t * 3.2) + .006) * (q - a);
    b += (.30 * std::exp(-t * 3.2) + .006) * (a - b);
    v[i] = .55 * rush * f(q, 700 - 380 * std::min(1.0, t), .6, rate) + 3.0 * b * std::min(1.0, t * 5) * std::min(1.0, (2.8 - t) / 1.2) + .26 * std::sin(2 * kPi * 52 * t) * std::min(1.0, t * 2) * std::exp(-t * .9);
  }
  for (int c = 0; c < 26; ++c) Blip(v, rate, .30 + 1.5 * std::pow(Hash2(c, 0, 961), 1.6), 170 + 420 * Hash2(c, 1, 961), .05 + .14 * Hash2(c, 2, 961), .030, false);
  return Ending(v, rate, .50);
}

} // namespace yrart
