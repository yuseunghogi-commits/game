// The carpet and the sounds of Level 0.5: floating blocks in mist, where one weighs little.
#include "YRAssetGenParts.h"

namespace yrart {
using namespace parts;

Image PileCarpet() {
  // Cut pile seen from above, trodden this way and that: every tuft is a twisted end of yarn that lies the way its
  // neighbours lie, more or less. Pale and without a colour of its own.
  const int S = Px(1024), n = 196; // 4 mm from one to the next
  constexpr double kPitch = 1000 * kPileRepeat / 196;
  return Make(S, S, false, [&](int px, int py, double& r, double& g, double& b) {
    const double u = (px + .5) / S, v = (py + .5) / S, x = u * n, y = v * n;
    const int ci = static_cast<int>(std::floor(x)), cj = static_cast<int>(std::floor(y));
    const double trodden = Fbm(u, v, 4, 4, 1106), sway = 2.6 * kPi * Fbm(u, v, 5, 3, 1101), cs = std::cos(sway), sn = std::sin(sway); // which way it lies
    double high = 0, p = 0, q = 0, end = 0;
    int ti = 0, tj = 0;
    for (int j = cj - 2; j <= cj + 2; ++j) for (int i = ci - 2; i <= ci + 2; ++i) {
      const int a = (i % n + n) % n, d = (j % n + n) % n;
      const double dx = (x - i - Hash2(a, d, 1103)) * kPitch, dy = (y - j - Hash2(a, d, 1104)) * kPitch;
      if (dx * dx + dy * dy > 36) continue;
      const double turn = 2.2 * (Hash2(a, d, 1105) - .5), c = cs * std::cos(turn) - sn * std::sin(turn), s = sn * std::cos(turn) + cs * std::sin(turn);
      const double along = dx * c + dy * s, off = dy * c - dx * s, half = 4.2 * (.75 + .5 * Hash2(a, d, 1112)), w = 2.05 * (.8 + .4 * Hash2(a, d, 1113)), e = along * along / (half * half) + off * off / (w * w);
      if (e >= 1) continue;
      const double up = .5 + .5 * along / half, h = (.55 + .45 * Hash2(a, d, 1114)) * (.45 + .55 * up) * std::sqrt(1 - e); // from its root to its tip
      if (h > high) { high = h; p = along; q = off; end = up; ti = a; tj = d; }
    }
    const double lay = p / 2.3 + q / 2.9 + Hash2(ti, tj, 1115), ply = Smooth(0, .45, std::abs(std::sin(kPi * lay))), tone = Hash2(ti, tj, 1116);
    const double fibre = TileNoise((p + q * .8) * 1.7 + 40, (q - p * .8) * 5 + 90, 4096, 3000u + static_cast<uint32_t>(ti * n + tj)) - .5, grain = Grain(u, v, S, 1108);
    double k = .74 * (.50 + .60 * std::pow(high, .60)) * (.84 + .30 * tone) * (.86 + .14 * ply) * (1 + .26 * fibre + .34 * grain) * (1 + .06 * end);
    k *= 1 + .07 * (trodden - .5) + .035 * std::sin(sway); // pile that lies another way is another shade
    if (Hash2(static_cast<int>(u * 512), static_cast<int>(v * 512), 1109) < .0010) k *= 1.22; // lint
    r = 246 * k; g = 246 * k; b = 247 * k;
    Lay(3.2 * high + .25 * ply * high + .25 * fibre + .20 * grain + 1.6 * (trodden - .5), .96);
  });
}

// ------------------------------------------------------------------ sounds
namespace {
Sound Closing(std::vector<double> v, int rate, double peak) {
  double mean = 0;
  for (double x : v) mean += x / static_cast<double>(v.size());
  const size_t n = v.size(), tail = static_cast<size_t>(rate / 20);
  for (size_t i = 0; i < n; ++i) v[i] = (v[i] - mean) * (i + tail > n ? static_cast<double>(n - 1 - i) / tail : 1);
  return Shut(v, rate, peak / Peak(v));
}
} // namespace

Sound DriftLoop() {
  // sixteen seconds of nothing much: air in a very large place, and two low notes that never quite meet
  const int rate = 24000;
  const size_t n = static_cast<size_t>(16) * rate, fade = static_cast<size_t>(2) * rate;
  std::vector<double> raw(n + fade), v(n);
  Whiten w{12101};
  double a = 0, b = 0, c = 0, d = 0;
  for (size_t i = 0; i < raw.size(); ++i) {
    const double q = w(), t = 2 * kPi * static_cast<double>(i % n) / n;
    a += .010 * (q - a); b += .010 * (a - b); c += .055 * (q - c); d += .022 * (c - d);
    raw[i] = 6.4 * b * (1 + .30 * std::sin(2 * t + .7)) + (c - d) * (.34 + .16 * std::sin(3 * t) + .10 * std::sin(5 * t + 2));
  }
  for (size_t i = 0; i < n; ++i) {
    double q = raw[i];
    if (i < fade) { const double t = static_cast<double>(i) / fade; q = q * std::sqrt(t) + raw[n + i] * std::sqrt(1 - t); }
    const double t = static_cast<double>(i) / rate, s = 2 * kPi * t / 16;
    // whole turns in sixteen seconds: the end meets the beginning
    q += .150 * std::sin(2 * kPi * 54 * t) * (.65 + .35 * std::sin(s)) + .105 * std::sin(2 * kPi * 81.125 * t) * (.55 + .45 * std::sin(2 * s + 1.1)) + .036 * std::sin(2 * kPi * 161.875 * t + 1) * (.5 + .5 * std::sin(3 * s + 2.4));
    v[i] = q;
  }
  Far(v, rate, .30, .55);
  double mean = 0;
  for (double x : v) mean += x / static_cast<double>(n);
  for (double& x : v) x -= mean;
  Sound s = Shut(v, rate, .40 / Peak(v));
  s.loop = true;
  return s;
}

Sound DriftLeap() {
  // the carpet lets go, and air goes past
  const int rate = 24000;
  const size_t n = static_cast<size_t>(rate * 15 / 10);
  std::vector<double> v(n, 0.0);
  Whiten w{12201};
  Band f, g;
  for (size_t i = 0; i < n; ++i) {
    const double t = static_cast<double>(i) / rate, q = w(), push = std::exp(-t * 26) * std::min(1.0, t * 900), rush = std::pow(std::min(1.0, t / .16), 1.4) * std::exp(-t * 2.6);
    v[i] = .9 * push * f(q, 330, .7, rate) + .42 * push * std::sin(2 * kPi * (84 - 60 * std::min(t, .3)) * t) + .62 * rush * g(q, 460 + 520 * std::exp(-t * 3), .42, rate);
  }
  return Closing(v, rate, .42);
}

Sound DriftLand() {
  // someone light, on both feet, on carpet
  const int rate = 24000;
  const size_t n = static_cast<size_t>(rate * 8 / 10);
  std::vector<double> v(n, 0.0);
  Whiten w{12301};
  Band f;
  for (int foot = 0; foot < 2; ++foot)
    for (size_t i = static_cast<size_t>(foot * .045 * rate), j = 0; i < n; ++i, ++j) {
      const double t = static_cast<double>(j) / rate, e = std::exp(-t * 34) * std::min(1.0, t * 1400), loud = foot ? .62 : 1;
      v[i] += loud * (.75 * std::sin(2 * kPi * (74 - 70 * std::min(t, .12)) * t) * std::exp(-t * 20) * std::min(1.0, t * 1400) + .85 * e * f(w(), 480 - 120 * foot, .6, rate));
    }
  return Closing(v, rate, .46);
}

Sound DriftWhole() {
  // pieces that find their places, one after the other, and a door frame that is suddenly heavy
  const int rate = 24000;
  const size_t n = static_cast<size_t>(rate * 42 / 10);
  std::vector<double> v(n, 0.0);
  Whiten w{12401};
  Band f;
  for (size_t i = 0; i < n; ++i) { // it draws near
    const double t = static_cast<double>(i) / rate, e = std::pow(std::min(1.0, t / 2.7), 2) * (t < 2.75 ? 1 : std::exp(-(t - 2.75) * 9));
    v[i] = .13 * std::min(1.0, t * 40) * std::exp(-t * 3) * f(w(), 700, .5, rate) + e * (.20 * std::sin(2 * kPi * (55 * t + 2.4 * t * t)) + .10 * std::sin(2 * kPi * (110.6 * t + 4.8 * t * t)) + .30 * f(w(), 210 + 90 * t, .4, rate));
  }
  for (int k = 0; k < 17; ++k) Knock(v, rate, .05 + 2.6 * std::pow((k + Hash2(k, 0, 1241)) / 18, .75), .07 + .05 * Hash2(k, 1, 1241), 320 + 420 * Hash2(k, 2, 1241), .020, .5, 1250 + static_cast<uint32_t>(k));
  Knock(v, rate, .004, .16, 470, .030, .8, 1249); // the first of them
  Knock(v, rate, 2.76, .62, 205, .10, 1.5, 1261);
  Knock(v, rate, 2.83, .30, 260, .06, 1.0, 1262);
  const std::vector<double> dry = v;
  const double at[] = {.071, .149, .263, .407}, gain[] = {.30, .22, .15, .09};
  for (int e = 0; e < 4; ++e) { double lp = 0; const size_t off = static_cast<size_t>(at[e] * rate); for (size_t i = off; i < n; ++i) { lp += .22 * (dry[i - off] - lp); v[i] += gain[e] * lp; } }
  return Closing(v, rate, .50);
}

} // namespace yrart
