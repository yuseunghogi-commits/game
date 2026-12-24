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
/** What a hall like this does with a sound: it stays, and loses its top. */
void Bath(std::vector<double>& v, int rate, double wet, bool round) {
  const size_t n = v.size();
  const std::vector<double> dry = v;
  static const double at[] = {.023, .041, .067, .097, .139, .193, .251, .337, .433, .557, .691, .863};
  for (int e = 0; e < 12; ++e) {
    const size_t off = static_cast<size_t>(at[e] * rate);
    const double soft = .42 / (1 + .35 * e), gain = wet * .72 * std::exp(-at[e] * 3.1);
    double lp = 0;
    for (int pass = round ? 0 : 1; pass < 2; ++pass) for (size_t i = 0; i < n; ++i) {
      const double x = i >= off ? dry[i - off] : round ? dry[(i + n - off) % n] : 0;
      lp += soft * (x - lp);
      if (pass) v[i] += gain * lp;
    }
  }
}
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

// ------------------------------------------------------------------ sounds
Sound PoolLoop() {
  // a hall of tiles, sixteen seconds: air, water that turns over somewhere, and three drops
  const int rate = 24000;
  const size_t n = static_cast<size_t>(16) * rate, fade = static_cast<size_t>(2) * rate;
  std::vector<double> raw(n + fade), v(n);
  Whiten w{9301};
  double a = 0, b = 0, c = 0, d = 0;
  for (size_t i = 0; i < raw.size(); ++i) { const double q = w(), t = 2 * kPi * static_cast<double>(i % n) / n; a += .012 * (q - a); b += .012 * (a - b); c += .16 * (q - c); d += .05 * (c - d); raw[i] = 5.2 * b + (c - d) * (.13 + .05 * std::sin(3 * t) + .04 * std::sin(5 * t + 1)); }
  for (size_t i = 0; i < n; ++i) { double q = raw[i]; if (i < fade) { const double t = static_cast<double>(i) / fade; q = q * std::sqrt(t) + raw[n + i] * std::sqrt(1 - t); } v[i] = q * .30; }
  for (int k = 0; k < 90; ++k) Blip(v, rate, 16 * Hash2(k, 0, 931), 260 + 520 * Hash2(k, 1, 931), .010 + .018 * std::pow(Hash2(k, 2, 931), 3), .022, true); // the overflow
  for (int k = 0; k < 3; ++k) { const double at = 2.3 + 5.1 * k + 1.1 * Hash2(k, 3, 931); Blip(v, rate, at, 900 + 260 * k, .085, .016, true); Blip(v, rate, at + .055, 1400 + 200 * k, .040, .011, true); }
  Bath(v, rate, 1.0, true);
  double mean = 0;
  for (double x : v) mean += x / static_cast<double>(n);
  for (double& x : v) x -= mean;
  Sound s = Shut(v, rate, .42 / Peak(v));
  s.loop = true;
  return s;
}

Sound LapLoop() {
  // small waves against an edge, eight seconds; where the water is still there is none of it
  const int rate = 24000;
  const size_t n = static_cast<size_t>(8) * rate;
  std::vector<double> v(n, 0.0);
  Whiten w{9401};
  for (int k = 0; k < 11; ++k) {
    const double at = 8 * (k + .5 * Hash2(k, 0, 941)) / 11, loud = .4 + .6 * Hash2(k, 1, 941), len = .42 + .30 * Hash2(k, 2, 941);
    Band f;
    for (size_t j = 0, m = static_cast<size_t>(len * rate); j < m; ++j) { const double p = static_cast<double>(j) / m, e = std::pow(std::sin(kPi * std::pow(p, .6)), 2); v[(static_cast<size_t>(at * rate) + j) % n] += loud * .55 * e * f(w(), 520 + 700 * p, .5, rate); }
    for (int c = 0; c < 5; ++c) Blip(v, rate, at + len * (.25 + .6 * Hash2(k, 10 + c, 941)), 330 + 540 * Hash2(k, 20 + c, 941), .10 * loud * Hash2(k, 30 + c, 941), .018, true);
  }
  Bath(v, rate, .5, true);
  double mean = 0;
  for (double x : v) mean += x / static_cast<double>(n);
  for (double& x : v) x -= mean;
  Sound s = Shut(v, rate, .46 / Peak(v));
  s.loop = true;
  return s;
}

namespace {
Sound Wade(uint32_t seed, double deep) {
  // a leg drawn through the water: it opens, it closes, a few drops
  const int rate = 24000, id = static_cast<int>(seed);
  std::vector<double> v(static_cast<size_t>(rate * 14 / 10), 0.0);
  Whiten w{seed * 97 + 11};
  Band f, g;
  const double len = .46 + .10 * Hash2(id, 0, 951);
  for (size_t j = 0, m = static_cast<size_t>(len * rate); j < m; ++j) {
    const double p = static_cast<double>(j) / m, e = std::pow(std::sin(kPi * std::pow(p, .55)), 1.6), q = w();
    v[j] += e * (.62 * f(q, deep * (1 + 1.3 * p), .55, rate) + .30 * p * g(q, 2300 + 900 * p, .8, rate));
  }
  for (int c = 0; c < 9; ++c) Blip(v, rate, len * (.35 + .85 * Hash2(id, 1 + c, 952)), 300 + 620 * Hash2(id, 1 + c, 953), .05 + .16 * std::pow(Hash2(id, 1 + c, 954), 2), .020, false);
  Bath(v, rate, .45, false);
  return Ending(v, rate, .46);
}
} // namespace
Sound WadeA() { return Wade(3, 420); }
Sound WadeB() { return Wade(5, 360); }
Sound WadeC() { return Wade(8, 480); }

Sound PoolDrop() {
  // one drop, a long way up, into deep water; the hall says it again
  const int rate = 24000;
  std::vector<double> v(static_cast<size_t>(rate * 22 / 10), 0.0);
  Blip(v, rate, 0, 1050, .30, .010, false);
  Blip(v, rate, .048, 610, 1.0, .030, false);
  Blip(v, rate, .118, 830, .35, .018, false);
  Bath(v, rate, 1.3, false);
  return Ending(v, rate, .42);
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
