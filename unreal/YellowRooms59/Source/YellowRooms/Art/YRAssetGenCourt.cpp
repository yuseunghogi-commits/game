// Level 13, Bryony Court. All of it original: ground that is nothing but moss, white concrete under old limewash,
// curtains of coarse linen, and what can be heard in a yard where nothing moves until one looks away.
#include "YRAssetGenSheet.h"

namespace yrart {

using namespace parts;

namespace {
double Around(double a) { return a - std::floor(a + .5); } // the shorter way round a tile
/** A room of stone and cloth: it answers once or twice, dully. */
void Yard(std::vector<double>& v, int rate, double wet) {
  const std::vector<double> dry = v;
  static const double at[] = {.047, .083, .121, .176, .239, .318}, gain[] = {.42, .34, .26, .19, .12, .08};
  for (int e = 0; e < 6; ++e) {
    const size_t off = static_cast<size_t>(at[e] * rate);
    double lp = 0;
    for (size_t i = off; i < v.size(); ++i) { lp += .26 / (1 + .3 * e) * (dry[i - off] - lp); v[i] += wet * gain[e] * lp; }
  }
}
Sound Done(std::vector<double> v, int rate, double level) {
  const size_t n = v.size(), tail = static_cast<size_t>(rate / 20);
  double mean = 0;
  for (double x : v) mean += x / static_cast<double>(n);
  for (size_t i = 0; i < n; ++i) v[i] = (v[i] - mean) * std::min(1.0, i / 64.0) * (i + tail > n ? static_cast<double>(n - 1 - i) / tail : 1);
  return Shut(v, rate, level / Peak(v));
}
/** A small ring of brass that slides along a rod and hits the next. */
void RingAt(std::vector<double>& v, int rate, double at, double hz, double loud) {
  const double partial[] = {1, 2.71, 5.15}, share[] = {.6, .3, .16};
  for (size_t i = static_cast<size_t>(at * rate), j = 0; i < v.size() && j < static_cast<size_t>(rate) / 5; ++i, ++j) {
    const double t = static_cast<double>(j) / rate;
    for (int k = 0; k < 3; ++k) v[i] += loud * share[k] * std::sin(2 * kPi * hz * partial[k] * t + k) * std::exp(-t * (38 + 26 * k)) * std::min(1.0, t / .0006);
  }
}
} // namespace

Image MossBed() {
  // Cushions of all sizes that have run together: between two of them there is a dip, not a gap. All of it is made of
  // shoots, each a little star of pointed leaves seen from above, the near ones over those farther down.
  const int S = Px(1024);
  struct Cushion { double x, y, r, high, shade, warm; };
  std::vector<Cushion> all;
  for (int k = 0; k < 760; ++k) all.push_back({Hash2(k, 0, 961), Hash2(k, 1, 961), .018 + .046 * std::pow(Hash2(k, 2, 961), 2.2), .45 + .55 * Hash2(k, 5, 961), Hash2(k, 3, 961), Hash2(k, 4, 961)});
  constexpr int cells = 8;
  std::vector<std::vector<int>> near(cells * cells);
  for (int k = 0; k < static_cast<int>(all.size()); ++k) for (int j = 0; j < cells; ++j) for (int i = 0; i < cells; ++i)
    if (std::abs(Around((i + .5) / cells - all[static_cast<size_t>(k)].x)) < all[static_cast<size_t>(k)].r + .5 / cells && std::abs(Around((j + .5) / cells - all[static_cast<size_t>(k)].y)) < all[static_cast<size_t>(k)].r + .5 / cells) near[static_cast<size_t>(j * cells + i)].push_back(k);
  return Make(S, S, false, [&](int px, int py, double& r, double& g, double& b) {
    const double u = (px + .5) / S, v = (py + .5) / S;
    const double wu = u + .012 * (Fbm(u, v, 14, 3, 962) - .5) + .005 * (Fbm(u, v, 90, 2, 967) - .5), wv = v + .012 * (Fbm(u, v, 14, 3, 963) - .5) + .005 * (Fbm(u, v, 90, 2, 968) - .5);
    double rest = 1, much = .15, shade = .5 * much, warm = .45 * much;
    for (int k : near[static_cast<size_t>(static_cast<int>(v * cells) * cells + static_cast<int>(u * cells))]) {
      const Cushion& c = all[static_cast<size_t>(k)];
      const double dx = Around(wu - c.x) / c.r, dy = Around(wv - c.y) / c.r, d = dx * dx + dy * dy;
      if (d >= 1) continue;
      const double f = (1 - d) * (1 - d);
      rest *= 1 - .62 * f * c.high;
      much += f; shade += f * c.shade; warm += f * c.warm;
    }
    const double high = 1 - rest;
    shade /= much; warm /= much;
    // nothing larger than a cushion: it would be seen again and again from afar
    const Shoot big = Shoots(u, v, 190, .80, 964), small = Shoots(u, v, 310, .82, 984);
    const bool top = big.high > small.high * .74;
    const Shoot& s = top ? big : small;
    const double lift = top ? big.high : small.high * .74, fine = Fbm(u, v, 128, 2, 966);
    // the heart of a shoot is young and light, the tips of its leaves are paler still, and what lies under them is dark
    const double young = 1 - Smooth(0, .45, s.along), tip = Smooth(.55, 1, s.along);
    double k = .40 + .56 * std::pow(lift, .72) + .10 * high + .10 * (fine - .5) + .10 * (shade - .5) + .05 * (s.luck - .5);
    Rgb c = Mix({96, 109, 57}, {149, 150, 85}, std::min(1.0, .62 * warm + .40 * young + .22 * tip * lift));
    if (s.luck > .955) c = Mix(c, {146, 118, 62}, .65); // here and there one has dried up
    const double fleck = Specks(u, v, 66, .10, .13, 969); // spores on their stalks, seen from above
    c = Mix(c, {158, 106, 54}, .7 * fleck);
    r = c.r * k * 1.38; g = c.g * k * 1.38; b = c.b * k * 1.38;
    Lay(17 * high + 4.2 * lift + 1.2 * (fine - .5), .97);
  });
}

Image LimeWall() {
  // concrete, floated by hand and whitewashed more than once: broad strokes, thin places, runs of water, hair cracks
  const int S = Px(1024);
  struct Crack { std::vector<Pt> p; };
  std::vector<Crack> cracks;
  for (int k = 0; k < 3; ++k) {
    Crack c;
    Pt at{Hash2(k, 0, 971), Hash2(k, 1, 971)};
    double turn = 2 * kPi * Hash2(k, 2, 971);
    for (int j = 0; j < 26; ++j) { c.p.push_back(at); turn += 1.3 * (Hash2(k, 10 + j, 972) - .5); at.x += .013 * std::cos(turn); at.y += .013 * std::sin(turn); }
    cracks.push_back(c);
  }
  return Make(S, S, false, [&](int px, int py, double& r, double& g, double& b) {
    const double u = (px + .5) / S, v = (py + .5) / S;
    const double wu = u + .03 * (Fbm(u, v, 5, 3, 973) - .5), wv = v + .03 * (Fbm(u, v, 5, 3, 974) - .5);
    const double sweep = Streak(wu, wv, 9, 60, 975) * .6 + Streak(wv, wu, 7, 48, 976) * .4; // the float, this way and that
    double k = .888 + .055 * (sweep - .5) + .085 * (Fbm(u, v, 3, 4, 977) - .5) + .05 * (Fbm(u, v, 40, 3, 978) - .5) + .055 * Grain(u, v, S, 979);
    const double thin = Smooth(.50, .78, Fbm(wu, wv, 6, 5, 980)); // the concrete comes through
    const double run = Smooth(.62, .92, Streak(wu, v, 34, 3, 981)) * Smooth(.35, .75, Fbm(u, v, 4, 2, 982)); // water ran down here
    k -= .055 * thin + .065 * run;
    const Bit bubble = Pores(u, v, 58, .20, .14, 983), prick = Pores(u, v, 190, .20, .28, 984); // air in it
    k -= .26 * bubble.in * (.5 + .5 * bubble.dome) + .09 * prick.in;
    // here and there a coat has let go of the one below
    const double let = Smooth(.690, .698, Fbm(u + .02 * (Fbm(u, v, 9, 3, 987) - .5), v + .02 * (Fbm(u, v, 9, 3, 988) - .5), 8, 6, 989));
    k -= .060 * let - .035 * (1 - let) * Smooth(.672, .690, Fbm(u + .02 * (Fbm(u, v, 9, 3, 987) - .5), v + .02 * (Fbm(u, v, 9, 3, 988) - .5), 8, 6, 989));
    const double hair = Streak(4 * wu + wv, wv, 130, 11, 998) - .5; // the hairs of the brush, aslant; whole turns, so that it closes
    k += .030 * hair;
    double d = 1;
    for (const Crack& c : cracks) for (size_t j = 0; j + 1 < c.p.size(); ++j) { const double x = Around(u - c.p[j].x), y = Around(v - c.p[j].y); if (std::abs(x) < .03 && std::abs(y) < .03) d = std::min(d, Segment(x, y, 0, 0, c.p[j + 1].x - c.p[j].x, c.p[j + 1].y - c.p[j].y)); }
    k *= 1 - .15 * (1 - Smooth(.0004, .0014, d)) * Smooth(.25, .55, Fbm(u, v, 12, 2, 985)); // fine as hairs, and not all the way
    const double green = .5 * run + .25 * thin;
    r = (247 - 12 * green) * k; g = (247 - 3 * green) * k; b = (240 - 16 * green + 5 * thin) * k;
    Lay(2.0 * (sweep - .5) + 2.4 * (Fbm(u, v, 3, 3, 986) - .5) + .45 * (Fbm(u, v, 40, 3, 978) - .5) + .14 * Grain(u, v, S, 979) - .35 * thin + .12 * hair - .45 * let - 2.6 * std::sqrt(bubble.dome) * std::min(1.0, bubble.size * 500) - .5 * prick.dome - .8 * (1 - Smooth(.0003, .0012, d)) * Smooth(.25, .55, Fbm(u, v, 12, 2, 985)), .90);
  });
}

Image Drape() {
  // coarse linen, thick and thin threads: held against the light it is the thin ones that shine
  const int S = Px(512), n = 96;
  return Make(S, S, false, [&](int px, int py, double& r, double& g, double& b) {
    const double u = (px + .5) / S, v = (py + .5) / S;
    const double x = u * n + .22 * (Fbm(u, v, 24, 2, 991) - .5), y = v * n + .22 * (Fbm(u, v, 24, 2, 992) - .5);
    const int i = static_cast<int>(std::floor(x)), j = static_cast<int>(std::floor(y));
    const double warp = std::sin(kPi * (x - i)), weft = std::sin(kPi * (y - j));
    const double thickX = .75 + .5 * Hash2((i + n) % n, static_cast<int>(v * 6), 993), thickY = .75 + .5 * Hash2(static_cast<int>(u * 6), (j + n) % n, 994);
    const double top = (i + j) & 1 ? warp * thickX : weft * thickY, slub = Smooth(.86, .97, Streak(u, v, 5, 48, 995)) * .06;
    const double k = .74 + .19 * std::pow(std::min(1.0, top), .7) + slub + .06 * (Fbm(u, v, 6, 3, 996) - .5) + .05 * Grain(u, v, S, 997);
    r = 246 * k; g = 246 * k; b = 243 * k;
    Lay(.55 * std::pow(std::min(1.0, top), .7) + .5 * slub, .94);
  });
}

// ------------------------------------------------------------------ sounds
Sound CourtLoop() {
  // a walled yard under a roof, sixteen seconds: hardly anything. Air that stands, one low note of the building, and
  // somewhere behind the windows a floorboard, twice
  const int rate = 24000;
  const size_t n = static_cast<size_t>(16) * rate, fade = static_cast<size_t>(2) * rate;
  std::vector<double> raw(n + fade), v(n);
  Whiten w{9801};
  double a = 0, b = 0, c = 0, d = 0;
  for (size_t i = 0; i < raw.size(); ++i) {
    const double q = w(), t = 2 * kPi * static_cast<double>(i % n) / static_cast<double>(n);
    a += .010 * (q - a); b += .010 * (a - b); c += .09 * (q - c); d += .035 * (c - d);
    raw[i] = 7.0 * b * (1 + .3 * std::sin(t)) + (c - d) * (.16 + .07 * std::sin(2 * t + 1));
  }
  for (size_t i = 0; i < n; ++i) {
    double q = raw[i];
    if (i < fade) { const double t = static_cast<double>(i) / static_cast<double>(fade); q = q * std::sqrt(t) + raw[n + i] * std::sqrt(1 - t); }
    const double s = static_cast<double>(i) / rate;
    v[i] = q + .052 * std::sin(2 * kPi * 49 * s) * (1 + .5 * std::sin(2 * kPi * s / 16)) + .020 * std::sin(2 * kPi * 73.5 * s) * (1 + .6 * std::sin(2 * kPi * s / 8 + 2)); // whole turns in sixteen seconds
  }
  for (int k = 0; k < 2; ++k) { // wood that somebody steps off
    const double at = 4.6 + 7.1 * k;
    double turn = 0;
    for (size_t j = 0, m = static_cast<size_t>(.34 * rate); j < m; ++j) { const double p = static_cast<double>(j) / static_cast<double>(m), hz = 170 + 60 * k + 130 * p + 24 * std::sin(p * 40); turn += hz / rate; const double saw = turn - std::floor(turn) - .5; v[static_cast<size_t>(at * rate) + j] += .055 * saw * std::pow(std::sin(kPi * p), 2) * (.4 + .6 * std::abs(std::sin(p * 27))); }
  }
  double mean = 0;
  for (double x : v) mean += x / static_cast<double>(n);
  for (double& x : v) x -= mean;
  Sound s = Shut(v, rate, .40 / Peak(v));
  s.loop = true;
  return s;
}

Sound CourtClimb() {
  // somebody pushes a curtain aside, puts a knee on the sill and comes down on the other side
  const int rate = 24000;
  std::vector<double> v(static_cast<size_t>(rate * 17 / 10), 0.0);
  Whiten w{9901};
  Band f, g, h;
  for (size_t j = 0, m = static_cast<size_t>(.62 * rate); j < m; ++j) { const double p = static_cast<double>(j) / static_cast<double>(m), e = std::pow(std::sin(kPi * std::pow(p, .7)), 1.5); v[j] += .55 * e * f(w(), 1900 - 700 * p, .9, rate) * (1 + .5 * std::sin(p * 34)); }
  for (int k = 0; k < 4; ++k) RingAt(v, rate, .06 + .085 * k + .02 * Hash2(k, 0, 985), 2300 + 260 * k, .10);
  for (size_t j = 0, m = static_cast<size_t>(.36 * rate); j < m; ++j) { const double p = static_cast<double>(j) / static_cast<double>(m); v[static_cast<size_t>(.55 * rate) + j] += .75 * std::pow(std::sin(kPi * p), 2) * g(w(), 520 + 260 * p, .6, rate); } // cloth on stone
  for (int k = 0; k < 2; ++k) for (size_t i = static_cast<size_t>((.98 + .13 * k) * rate), j = 0; i < v.size(); ++i, ++j) { const double t = static_cast<double>(j) / rate; v[i] += (k ? .55 : .85) * (std::sin(2 * kPi * (78 + 14 * k) * t) * std::exp(-t * 24) + .55 * h(w(), 300, .8, rate) * std::exp(-t * 32)) * std::min(1.0, t / .003); } // two feet
  Yard(v, rate, .7);
  return Done(v, rate, .46);
}

Sound CourtRail() {
  // curtains drawn, or opened, in more than one window, somewhere behind one's back
  const int rate = 24000;
  std::vector<double> v(static_cast<size_t>(rate * 2), 0.0);
  Whiten w{9951};
  for (int c = 0; c < 3; ++c) {
    const double at = .30 * c + (c ? .10 * Hash2(c, 0, 986) : .002), len = .42 + .16 * Hash2(c, 1, 986), loud = 1 - .26 * c;
    Band f;
    for (size_t j = 0, m = static_cast<size_t>(len * rate); j < m; ++j) { const double p = static_cast<double>(j) / static_cast<double>(m), e = std::pow(std::sin(kPi * std::pow(p, .6)), 1.3); v[static_cast<size_t>(at * rate) + j] += loud * .34 * e * f(w(), 1250 + 500 * p, 1.1, rate); }
    for (int k = 0; k < 9; ++k) RingAt(v, rate, at + len * std::pow((k + (k ? .5 * Hash2(k, c, 987) : 0)) / 9, .8), 1700 + 900 * Hash2(k, c, 988), .20 * loud * (.5 + .5 * Hash2(k, c, 989)));
  }
  double lp = 0;
  for (double& x : v) { lp += .30 * (x - lp); x = lp; } // it is not near
  Yard(v, rate, 1.4);
  return Done(v, rate, .40);
}

} // namespace yrart
