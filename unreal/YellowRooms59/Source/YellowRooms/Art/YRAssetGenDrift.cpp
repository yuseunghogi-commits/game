// The carpet and the sounds of Level 0.5: floating blocks in mist, where one weighs little.
#include "YRAssetGenParts.h"

namespace yrart {
using namespace parts;

Image PileCarpet() {
  // cut pile seen from above: tufts in rows, trodden this way and that. Pale and without a colour of its own
  const int S = Px(1024);
  return Make(S, S, false, [&](int px, int py, double& r, double& g, double& b) {
    const double u = static_cast<double>(px) / S, v = static_cast<double>(py) / S;
    const int n = 208; // tufts across: 3.8 mm each
    const double wx = u + .0016 * (Fbm(u, v, 24, 3, 1101) - .5), wy = v + .0016 * (Fbm(u, v, 24, 3, 1102) - .5);
    double best = 9, second = 9, tone = 0;
    const int ci = static_cast<int>(std::floor(wx * n)), cj = static_cast<int>(std::floor(wy * n));
    for (int j = cj - 1; j <= cj + 1; ++j)
      for (int i = ci - 1; i <= ci + 1; ++i) {
        const int ii = (i % n + n) % n, jj = (j % n + n) % n;
        const double x = i + .5 + .5 * (j & 1) - .25 + .80 * (Hash2(ii, jj, 1103) - .5), y = j + .5 + .80 * (Hash2(ii, jj, 1104) - .5);
        const double d = std::hypot(wx * n - x, wy * n - y);
        if (d < best) { second = best; best = d; tone = Hash2(ii, jj, 1105); } else second = std::min(second, d);
      }
    const double edge = Smooth(.02, .36, second - best);           // dark between the tufts
    const double trodden = Fbm(u, v, 4, 4, 1106), lie = Fbm(u, v, 9, 3, 1107); // pile that lies another way is another shade
    // each tuft ends in a brush of cut threads
    const double threads = std::sin(2 * kPi * (u * 330 + 3.1 * tone + 1.6 * Fbm(u, v, 48, 2, 1110))) * std::sin(2 * kPi * (v * 310 + 5.7 * tone + 1.6 * Fbm(u, v, 48, 2, 1111)));
    double k = .66 * (.74 + .26 * edge) * (.84 + .32 * tone) * (1 + .13 * threads);
    k *= 1 + .07 * (trodden - .5) + .035 * (Smooth(.36, .64, lie) - .5) + .62 * Grain(u, v, S, 1108);
    if (Hash2(static_cast<int>(u * 512), static_cast<int>(v * 512), 1109) < .0016) k *= 1.22; // lint
    r = 246 * k; g = 246 * k; b = 247 * k;
    Lay(2.2 * edge + .7 * threads + .8 * (tone - .5) + 1.6 * (lie - .5), .96);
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
