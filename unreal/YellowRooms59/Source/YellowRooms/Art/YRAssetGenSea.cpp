// The mud, the waves and the sounds of Level 9.
#include "YRAssetGenParts.h"

namespace yrart {
using namespace parts;

namespace {
/** How high the mud stands: small ripples left by the last water, casts of worms, holes, grit. No large thing in it: it would be seen again and again. */
double MudHigh(double u, double v) {
  const double wu = u + .030 * (Fbm(u, v, 5, 3, 9101) - .5), wv = v + .045 * (Fbm(u, v, 6, 3, 9102) - .5);
  const double ripple = .5 + .5 * std::sin(2 * kPi * (26 * wv + .55 * std::sin(2 * kPi * (2 * wu + .2)) + .8 * (Fbm(u, v, 4, 2, 9103) - .5)));
  const double strong = Smooth(.40, .62, Fbm(u, v, 4, 3, 9104)); // not everywhere
  double h = .42 + .20 * strong * (std::pow(ripple, 1.4) - .4) + .30 * (Fbm(u, v, 9, 5, 9105) - .5) + .10 * (Fbm(u, v, 64, 3, 9106) - .5);
  const Bit cast = Pores(u, v, 34, .26, .42, 9107), hole = Pores(u, v, 46, .30, .16, 9109);
  h += .17 * std::sqrt(cast.dome) * (.35 + 1.3 * Fbm(u, v, 170, 2, 9108)); // casts: a heap of threads of mud
  h -= .30 * std::sqrt(hole.dome);                                                                                  // holes
  return h;
}
} // namespace

Image Mud() {
  const int S = Px(1024);
  return Make(S, S, false, [&](int px, int py, double& r, double& g, double& b) {
    const double u = (px + .5) / S, v = (py + .5) / S, h = MudHigh(u, v), grain = Grain(u, v, S, 9111), fine = Fbm(u, v, 96, 3, 9112), tone = Fbm(u, v, 7, 4, 9113);
    double k = .66 + .34 * (h - .42) + .16 * (tone - .5) + .20 * (fine - .5) + .22 * grain;
    Rgb c = Mix({184, 176, 160}, {166, 160, 148}, tone);
    c = Mix(c, {150, 152, 132}, .35 * Smooth(.55, .75, Fbm(u, v, 12, 3, 9114)));
    // broken shells, and the grit that came with them
    const Bit shell = Strewn(u, v, 64, .060, .20, 9115, false, .7), grit = Stones(u, v, 300, .30, .42, 9116);
    const double rib = .5 + .5 * std::sin(26 * shell.dome + 9 * shell.tone);
    c = Mix(c, shell.kind < .6 ? Rgb{228, 224, 210} : Rgb{206, 186, 170}, .70 * shell.in);
    k += shell.in * (.10 + .06 * rib) + grit.in * .30 * (grit.tone - .55) - .24 * Pores(u, v, 46, .30, .16, 9109).in;
    r = c.r * k * 1.28; g = c.g * k * 1.28; b = c.b * k * 1.28;
    Lay(15 * h + .4 * grain + 1.5 * std::sqrt(shell.dome) + .15 * rib * shell.in + .6 * grit.dome, .74 + .30 * (h - .42) - .25 * shell.in);
  });
}

Image MudBump() {
  const int S = 1024;
  std::vector<double> h(static_cast<size_t>(S) * S);
  for (int y = 0; y < S; ++y) for (int x = 0; x < S; ++x) h[static_cast<size_t>(y) * S + static_cast<size_t>(x)] = MudHigh((x + .5) / S, (y + .5) / S);
  const auto at = [&](int x, int y) { return h[static_cast<size_t>((y + S) % S) * S + static_cast<size_t>((x + S) % S)]; };
  constexpr double kHigh = .015 * S / kMudRepeat; // texels from the lowest to the highest
  return Make(S, S, true, [&](int x, int y, double& r, double& g, double& b) {
    r = 127.5 + 127.5 * std::max(-1.0, std::min(1.0, (at(x + 1, y) - at(x - 1, y)) / 2 * kHigh));
    g = 127.5 + 127.5 * std::max(-1.0, std::min(1.0, (at(x, y + 1) - at(x, y - 1)) / 2 * kHigh));
    b = 255 * std::max(0.0, std::min(1.0, at(x, y)));
  });
}

Image SeaBump() {
  const int S = 1024;
  struct Wave { int x, y; double high, at; };
  std::vector<Wave> waves;
  for (int k = 0; k < 44; ++k) {
    const double a = 2 * kPi * Hash2(k, 0, 9121), l = 2.2 + 30 * std::pow(Hash2(k, 1, 9121), 1.8);
    const int x = static_cast<int>(std::lround(l * std::cos(a))), y = static_cast<int>(std::lround(l * std::sin(a)));
    if (x || y) waves.push_back({x, y, .075 * std::pow(std::hypot(x, y), -.32), 2 * kPi * Hash2(k, 2, 9121)});
  }
  return Make(S, S, true, [&](int px, int py, double& r, double& g, double& b) {
    const double u = (px + .5) / S, v = (py + .5) / S;
    double dx = 0, dy = 0, h = 0;
    for (const Wave& w : waves) { const double l = std::hypot(w.x, w.y), p = 2 * kPi * (w.x * u + w.y * v) + w.at, c = w.high * std::cos(p); dx += c * w.x / l; dy += c * w.y / l; h += w.high * std::sin(p); }
    r = 127.5 + 127.5 * std::max(-1.0, std::min(1.0, dx));
    g = 127.5 + 127.5 * std::max(-1.0, std::min(1.0, dy));
    b = 255 * std::max(0.0, std::min(1.0, .5 + h));
  });
}

// ---------------------------------------------------------------------------------------------------- sounds

Sound SeaLoop() {
  // wind over wet ground, and a very quiet crackle: mud that breathes
  const int rate = 24000;
  Whiten w{9201};
  Band f, g;
  std::vector<double> v = Bed(rate, 16, [&](double t, size_t) {
    const double q = w(), s = 2 * kPi * t / 16, gust = .5 + .2 * std::sin(s) + .15 * std::sin(2 * s + 1.1);
    return .8 * f(q, 150 + 120 * gust, .7, rate) * (.5 + gust) + .16 * g(q, 1300 + 300 * gust, .6, rate) * gust;
  });
  for (int k = 0; k < 420; ++k) { // bubbles that burst
    const double hz = 1500 + 3800 * Hash2(k, 1, 9203), loud = .030 * std::pow(Hash2(k, 2, 9203), 3) + .002, hold = .0012 + .003 * Hash2(k, 3, 9203);
    const size_t from = static_cast<size_t>(Hash2(k, 0, 9203) * static_cast<double>(v.size()));
    for (size_t j = 0; j < static_cast<size_t>(hold * 8 * rate); ++j) { const double t = static_cast<double>(j) / rate; v[(from + j) % v.size()] += loud * std::sin(2 * kPi * hz * (1 + 9 * t) * t) * std::exp(-t / hold); }
  }
  for (int k = 0; k < 2; ++k) { // a gull, once near nothing and once farther
    const double at = 3.7 + 7.6 * k, loud = k ? .010 : .018;
    for (int c = 0; c < 3 + k; ++c) {
      const size_t from = static_cast<size_t>((at + .42 * c) * rate), len = static_cast<size_t>(.30 * rate);
      double p = 0;
      for (size_t j = 0; j < len; ++j) { const double t = static_cast<double>(j) / static_cast<double>(len), hz = 1080 + 420 * std::sin(kPi * std::min(1.0, t * 1.5)) - 260 * t; p += 2 * kPi * hz / rate; v[(from + j) % v.size()] += loud * std::sin(kPi * t) * (std::sin(p) + .5 * std::sin(2 * p) + .25 * std::sin(3 * p)); }
    }
  }
  Far(v, rate, .55, .22);
  return Looped(v, rate, .40, .55);
}

Sound TideLoop() {
  // much water in no hurry: a broad rush, and gurgling where it goes round things
  const int rate = 24000;
  Whiten w{9301}, z{9302};
  Band f, g, h;
  std::vector<double> v = Bed(rate, 8, [&](double t, size_t) {
    const double q = w(), s = 2 * kPi * t / 8;
    return .75 * f(q, 420 + 90 * std::sin(s), .9, rate) + .30 * g(q, 1650 + 350 * std::sin(2 * s + 1), .8, rate) * (.7 + .3 * std::sin(3 * s)) + .25 * h(z(), 130, .6, rate);
  });
  for (int k = 0; k < 150; ++k) {
    const double hz = 240 + 620 * Hash2(k, 1, 9303), loud = .06 * std::pow(Hash2(k, 2, 9303), 2), hold = .02 + .03 * Hash2(k, 3, 9303);
    const size_t from = static_cast<size_t>(Hash2(k, 0, 9303) * static_cast<double>(v.size()));
    for (size_t j = 0; j < static_cast<size_t>(hold * 6 * rate); ++j) { const double t = static_cast<double>(j) / rate; v[(from + j) % v.size()] += loud * std::sin(2 * kPi * hz * (1 + 5 * t) * t) * std::exp(-t / hold) * std::min(1.0, t / .004); }
  }
  return Looped(v, rate, .46, .60);
}

Sound UnderLoop() {
  // a fan somewhere down there, tubes that hum, and once a train that does not come here
  const int rate = 24000;
  Whiten w{9401};
  Band f, g, r1;
  std::vector<double> v = Bed(rate, 16, [&](double t, size_t) {
    const double q = w(), s = 2 * kPi * t / 16, near = std::exp(-std::pow((t - 8.5) / 2.4, 2));
    return .55 * f(q, 96, .30, rate) + .22 * g(q, 310, .25, rate) + .05 * std::sin(2 * kPi * 100 * t) + .02 * std::sin(2 * kPi * 200 * t + .4) + .014 * std::sin(2 * kPi * 400 * t + 1) * (.8 + .2 * std::sin(5 * s))
           + 1.1 * near * r1(q, 62 + 20 * near, .5, rate) * (.75 + .25 * std::sin(2 * kPi * 3.5 * t));
  });
  Far(v, rate, .45, .60);
  return Looped(v, rate, .46, .40);
}

Sound HornFar() {
  // two notes of a horn that do not quite agree, over kilometres of nothing
  const int rate = 24000;
  std::vector<double> v(static_cast<size_t>(rate * 9), 0.0);
  Whiten w{9501};
  double lp = 0;
  for (size_t i = 0; i < static_cast<size_t>(rate * 5); ++i) {
    const double t = static_cast<double>(i) / rate, swell = std::min(1.0, t / .5) * std::min(1.0, (5 - t) / .9), bend = 1 - .012 * std::exp(-t * 3) - .02 * std::max(0.0, t - 4.2);
    double x = 0;
    for (int k = 1; k <= 9; ++k) x += std::pow(k, -.9) * (std::sin(2 * kPi * 73.4 * bend * k * t + .3 * k) + .8 * std::sin(2 * kPi * 87.6 * bend * k * t + .9 * k));
    lp += .10 * (w() - lp);
    v[i] += swell * (.22 * x + .5 * lp);
  }
  double a = 0, b = 0;
  for (double& x : v) { a += .11 * (x - a); b += .11 * (a - b); x = b; } // the air keeps what is high
  const std::vector<double> dry = v;
  for (int e = 0; e < 12; ++e) { const size_t off = static_cast<size_t>((.21 + .27 * e + .05 * Hash2(e, 0, 9502)) * rate); for (size_t i = off; i < v.size(); ++i) v[i] += .5 * std::pow(.74, e) * dry[i - off]; }
  for (size_t i = 0; i < v.size(); ++i) v[i] *= std::min(1.0, static_cast<double>(v.size() - 1 - i) / (1.2 * rate));
  return Shut(v, rate, .60 / Peak(v));
}

Sound HullCreak() {
  // plates that carry weight again: a slow groan in jerks, and a dull thump of water under them
  const int rate = 24000;
  std::vector<double> v(static_cast<size_t>(rate * 3), 0.0);
  Whiten w{9601};
  Band f, g, h;
  double at = 0, next = .05, kick = 0;
  for (size_t i = 0; i < v.size(); ++i) {
    const double t = static_cast<double>(i) / rate, slow = .5 + .5 * std::sin(2 * kPi * .55 * t - 1), loud = std::pow(std::sin(kPi * std::min(1.0, t / 2.5)), 1.5);
    if (t >= next) { kick = .6 + .8 * Hash2(static_cast<int>(i), 1, 9602); next = t + (.010 + .016 * (1 - slow)) * (.7 + .6 * Hash2(static_cast<int>(i), 2, 9602)); at = t; }
    const double x = kick * std::exp(-(t - at) * 420) * loud + .01 * w() * loud;
    v[i] = f(x, 210 + 70 * slow, .05, rate) + .7 * g(x, 520 + 130 * slow, .05, rate) + .35 * h(x, 1130 + 90 * slow, .06, rate);
  }
  Knock(v, rate, 2.05, .05, 84, .25, 1.2, 9603);
  return InHall(v, rate, .7, .62 / Peak(v));
}

Sound Splash() {
  const int rate = 24000;
  std::vector<double> v(static_cast<size_t>(rate), 0.0);
  Whiten w{9701};
  Band f, g;
  for (size_t i = 0; i < v.size(); ++i) {
    const double t = static_cast<double>(i) / rate, q = w();
    v[i] = .9 * f(q, 520 + 900 * std::exp(-t * 14), .8, rate) * std::min(1.0, t / .012) * std::exp(-t * 7) + .4 * g(q, 2600, .7, rate) * std::min(1.0, t / .03) * std::exp(-t * 11);
  }
  for (int k = 0; k < 16; ++k) {
    const double hz = 320 + 900 * Hash2(k, 1, 9702), hold = .012 + .02 * Hash2(k, 2, 9702);
    for (size_t i = static_cast<size_t>((.05 + .55 * Hash2(k, 0, 9702)) * rate), j = 0; i < v.size() && j < static_cast<size_t>(hold * 6 * rate); ++i, ++j) { const double t = static_cast<double>(j) / rate; v[i] += .10 * std::sin(2 * kPi * hz * (1 + 7 * t) * t) * std::exp(-t / hold) * std::min(1.0, t / .002); }
  }
  return InHall(v, rate, .10, .62 / Peak(v));
}

namespace {
/** The sole goes in, the mud gives, and it holds on a little when the foot leaves. */
Sound MudStep(uint32_t seed, double pitch) {
  const int rate = 24000;
  std::vector<double> v(static_cast<size_t>(rate * 6 / 10), 0.0);
  Whiten w{seed};
  Band f, g, h;
  for (size_t i = 0; i < v.size(); ++i) {
    const double t = static_cast<double>(i) / rate, q = w(), in = std::min(1.0, t / .014) * std::exp(-t * 17), out = std::exp(-std::pow((t - .30) / .050, 2));
    v[i] = 1.0 * f(q, pitch * (150 + 90 * std::exp(-t * 20)), .7, rate) * in + .42 * g(q, pitch * 780, .5, rate) * in + .50 * h(q, pitch * (620 + 2600 * std::max(0.0, t - .22)), .32, rate) * out * (.5 + .5 * std::sin(2 * kPi * (38 + 60 * t) * t));
  }
  for (int k = 0; k < 7; ++k) {
    const double hz = pitch * (380 + 700 * Hash2(k, 1, seed)), hold = .006 + .010 * Hash2(k, 2, seed);
    for (size_t i = static_cast<size_t>((.02 + .33 * Hash2(k, 0, seed)) * rate), j = 0; i < v.size() && j < static_cast<size_t>(hold * 6 * rate); ++i, ++j) { const double t = static_cast<double>(j) / rate; v[i] += .09 * std::sin(2 * kPi * hz * (1 + 12 * t) * t) * std::exp(-t / hold) * std::min(1.0, t / .001); }
  }
  return InHall(v, rate, .04, .55 / Peak(v));
}
} // namespace
Sound MudStepA() { return MudStep(9801, 1.0); }
Sound MudStepB() { return MudStep(9802, 1.13); }

Sound PlankStep() {
  const int rate = 24000;
  std::vector<double> v(static_cast<size_t>(rate * 6 / 10), 0.0);
  Whiten w{9811};
  double lp = 0;
  for (size_t i = 0; i < v.size(); ++i) {
    const double t = static_cast<double>(i) / rate;
    lp += .30 * (w() - lp);
    static const double part[] = {1, 1.62, 2.71, 3.93}, share[] = {.5, .32, .18, .10};
    double x = 1.3 * lp * std::exp(-t * 150);
    for (int k = 0; k < 4; ++k) x += share[k] * std::sin(2 * kPi * 138 * part[k] * t + k) * std::exp(-t * (24 + 16 * k));
    v[i] = x * std::min(1.0, t / .002) + (t > .16 ? .05 * std::sin(2 * kPi * (300 + 160 * (t - .16)) * t) * std::exp(-std::pow((t - .24) / .05, 2)) : 0);
  }
  return InHall(v, rate, .10, .55 / Peak(v));
}
Sound HullStep() {
  const int rate = 24000;
  std::vector<double> v(static_cast<size_t>(rate * 14 / 10), 0.0);
  Knock(v, rate, .0, .30, 116, .22, 1.1, 9821);
  Knock(v, rate, .055, .12, 171, .16, .5, 9822);
  double lp = 0;
  for (double& x : v) { lp += .33 * (x - lp); x = lp; } // full of nothing
  return InHall(v, rate, .85, .58 / Peak(v));
}

} // namespace yrart
