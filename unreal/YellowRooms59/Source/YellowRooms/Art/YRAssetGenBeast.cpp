// What the creatures are covered with, and what is heard of them.
#include "YRAssetGenParts.h"

namespace yrart {
using namespace parts;

/** Skin, close to: small plates between fine lines, pores in the corners where they meet, blotches. Pale, for it takes the colour it is given. */
Image Skin() {
  const int S = Px(1024);
  return Make(S, S, false, [&](int px, int py, double& r, double& g, double& b) {
    const double u = (px + .5) / S, v = (py + .5) / S, grain = Grain(u, v, S, 11001), tone = Fbm(u, v, 4, 5, 11002), blood = Fbm(u, v, 9, 4, 11003);
    const double wu = u + .010 * (Fbm(u, v, 12, 3, 11004) - .5), wv = v + .010 * (Fbm(u, v, 12, 3, 11005) - .5);
    const Plate big = Packed(wu, wv, 74, 11006, .85), small = Packed(wu, wv, 190, 11007, .95);
    const double line = 1 - Smooth(.0002, .0024, big.edge), fine = 1 - Smooth(.0001, .0011, small.edge);
    const Bit pore = Pores(u, v, 66, .60, .19, 11008), mole = Drops(u, v, 7, .16, .10, 11009);
    double k = .955 + .07 * (tone - .5) - .050 * line - .022 * fine + .05 * grain - .20 * pore.in * pore.dome;
    Rgb c = Mix({250, 240, 234}, {250, 231, 223}, Smooth(.40, .66, blood));
    c = Mix(c, {238, 228, 200}, .22 * Smooth(.52, .72, Fbm(u, v, 6, 4, 11010)));
    c = Mix(c, {150, 108, 88}, .55 * mole.in * Smooth(0, .4, mole.dome));
    r = c.r * k; g = c.g * k; b = c.b * k;
    Lay(.10 * (1 - line) + .035 * (1 - fine) - .11 * std::sqrt(pore.dome) + .16 * (Fbm(u, v, 20, 3, 11011) - .5) + .10 * std::sqrt(mole.dome), .50 + .10 * (tone - .5) + .08 * line + .10 * pore.in - .06 * Smooth(.5, .7, blood));
  });
}

/** Hair: single hairs lying along v, in locks, greasy in places. Pale, for it takes the colour it is given. */
Image Mane() {
  const int S = Px(512);
  return Make(S, S, false, [&](int px, int py, double& r, double& g, double& b) {
    const double u = (px + .5) / S, v = (py + .5) / S, wu = u + .018 * (Fbm(u, v, 3, 3, 11021) - .5);
    // where one strand passes into the next lies at another height in each layer
    const double lock = Streak(wu, v + .13, 13, 2, 11022), hair = Streak(wu, v + .29, 88, 3, 11023), thin = Streak(wu, v + .08, 230, 4, 11024);
    const double k = .86 + .16 * (lock - .5) + .26 * (hair - .5) + .16 * (thin - .5);
    r = 246 * k; g = 242 * k; b = 236 * k;
    Lay(.30 * (lock - .5) + .16 * (hair - .5) + .05 * (thin - .5), .46 + .14 * (hair - .5) + .12 * (lock - .5));
  });
}

namespace {

constexpr int kRate = 24000;
/** Goes up and down between -1 and 1, about once a unit. */
double Noise1(double x, int salt) { const int k = static_cast<int>(std::floor(x)); const double f = Smooth(0, 1, x - k), a = Hash2(k, 1, salt), b = Hash2(k + 1, 1, salt); return 2 * (a + (b - a) * f) - 1; }
inline size_t Long(double s) { return static_cast<size_t>(s * kRate); }

/** Folds that open and shut in a throat: rich, uneven, with breath through them. */
struct Throat {
  Whiten w;
  double at = 0, jolt = 0, lp = 0;
  int beat = 0;
  /** `rough`: how much one beat differs from the next; `air`: how much is only breath. */
  double operator()(double hz, double rough, double air) {
    at += hz * (1 + rough * jolt) / kRate;
    if (at >= 1) { at -= 1; ++beat; jolt = 2 * w(); }
    const double open = at < .62 ? std::pow(std::sin(kPi * at / .62), 2) * (1 - .8 * at) : 0;
    const double tooth = (at < .62 ? open : -.35 * std::exp(-(at - .62) * 14)) * (beat % 2 ? 1 : 1 - .6 * rough);
    lp += .5 * (w() - lp);
    return (1 - air) * tooth + air * lp * (.35 + open);
  }
};

/** A mouth: what of a throat's sound it lets out. */
struct Mouth {
  Band a, b, c, d;
  double operator()(double x, double f1, double f2, double f3, double tight = .16) {
    return a(x, f1, tight, kRate) + .62 * b(x, f2, tight, kRate) + .34 * c(x, f3, tight * 1.2, kRate) + .12 * d(x, f3 * 1.45, .3, kRate);
  }
};

/** Out in a corridor: a few early walls and a short tail, and shut softly at the end. */
Sound InPassage(std::vector<double> v, double wet, double peak) {
  const std::vector<double> dry = v;
  double lp = 0;
  for (int e = 0; e < 16; ++e) {
    const size_t off = Long(.011 + .023 * e + .009 * Hash2(e, 1, 11101));
    const double much = wet * std::pow(.80, e);
    for (size_t i = off; i < v.size(); ++i) { lp += .30 * (dry[i - off] - lp); v[i] += much * lp; }
  }
  double mean = 0;
  for (double x : v) mean += x / static_cast<double>(v.size());
  for (double& x : v) x -= mean;
  const size_t end = std::min(v.size() / 3, Long(.15));
  for (size_t i = 0; i < end; ++i) v[v.size() - 1 - i] *= static_cast<double>(i) / static_cast<double>(end);
  return Shut(v, kRate, peak / Peak(v));
}

double Swell(double t, double in, double full, double out) { return Smooth(0, in, t) * (1 - Smooth(full, full + out, t)); }

} // namespace

/** A hound, low in a throat that was a man's. */
Sound HoundGrowl() {
  std::vector<double> v(Long(2.6), 0.0);
  Throat t{{11201}};
  Mouth m;
  for (size_t i = 0; i < v.size(); ++i) {
    const double s = static_cast<double>(i) / kRate, roll = .5 + .5 * std::sin(2 * kPi * (19 + 5 * std::sin(1.7 * s)) * s), loud = Swell(s, .35, 1.5, .85);
    const double x = t(58 + 16 * std::sin(1.6 * s) + 9 * loud, .30, .20 + .15 * (1 - loud)) * (.35 + .65 * roll);
    v[i] = std::tanh(2.6 * loud * m(x, 330 + 90 * loud, 880 + 120 * std::sin(2.1 * s), 2300));
  }
  return InPassage(std::move(v), .28, .72);
}

/** Its bark: hoarse, too deep for a dog, twice. */
Sound HoundBark() {
  std::vector<double> v(Long(1.25), 0.0);
  Throat t{{11301}};
  Mouth m;
  for (size_t i = 0; i < v.size(); ++i) {
    const double s = static_cast<double>(i) / kRate;
    double loud = 0, hz = 120;
    for (double at : {.02, .36}) if (s >= at) { const double q = s - at; loud = std::max(loud, Smooth(0, .012, q) * std::exp(-q * 11)); if (q < .3) hz = 118 + 170 * std::exp(-std::pow((q - .035) / .06, 2)); }
    v[i] = std::tanh(4.2 * loud * m(t(hz, .34, .30), 560 + 420 * loud, 1250 + 300 * loud, 2700, .22));
  }
  return InPassage(std::move(v), .36, .86);
}

/** Breath in and out of a wide mouth, fast and wet. */
Sound BeastPant() {
  std::vector<double> v(Long(1.5), 0.0);
  Whiten w{11401};
  Throat t{{11402}};
  Mouth m, n;
  for (size_t i = 0; i < v.size(); ++i) {
    const double s = static_cast<double>(i) / kRate, beat = s / .36, part = beat - std::floor(beat);
    const bool out = part < .55;
    const double loud = (out ? std::pow(std::sin(kPi * part / .55), 1.4) : .55 * std::pow(std::sin(kPi * (part - .55) / .45), 1.6)) * (s < 1.44 ? 1 : 0), click = Hash2(static_cast<int>(i / 90), 3, 11403) > .985 ? 1.0 : 0.0;
    v[i] = loud * (m(w() + .5 * click * w(), out ? 620 : 980, out ? 1500 : 2150, out ? 2900 : 3600, .45) + (out ? .55 * n(t(74, .4, .2), 420, 1000, 2400) : 0));
  }
  return InPassage(std::move(v), .18, .58);
}

/** One paw set down on concrete: a pad, and four claws just before it. */
Sound ClawStep() {
  std::vector<double> v(Long(.30), 0.0);
  Whiten w{11501};
  Band pad, tick, ring;
  for (size_t i = 0; i < v.size(); ++i) {
    const double s = static_cast<double>(i) / kRate;
    double claws = 0;
    for (int k = 0; k < 4; ++k) { const double q = s - .006 - .0085 * k - .003 * Hash2(k, 1, 11502); if (q > 0) claws += (.6 + .4 * Hash2(k, 2, 11502)) * std::exp(-q * 700); }
    const double q = s - .040, soft = q > 0 ? Smooth(0, .006, q) * std::exp(-q * 38) : 0, drag = s > .09 && s < .20 ? .10 * std::sin(kPi * (s - .09) / .11) : 0;
    const double n = w();
    v[i] = 1.5 * tick(n * (claws + drag), 3500, .4, kRate) + .8 * ring(n * claws, 2100, .10, kRate) + 1.6 * pad(n * soft, 170, .6, kRate);
  }
  return InPassage(std::move(v), .20, .62);
}

/** Bare or shod, on a hard floor: heel, then sole. */
Sound SoleStep() {
  std::vector<double> v(Long(.34), 0.0);
  Whiten w{11601};
  Band low, mid, high;
  for (size_t i = 0; i < v.size(); ++i) {
    const double s = static_cast<double>(i) / kRate, q = s - .085, heel = Smooth(0, .003, s) * std::exp(-s * 75), sole = q > 0 ? Smooth(0, .02, q) * std::exp(-q * 42) : 0, n = w();
    v[i] = 1.7 * low(n * heel, 135, .5, kRate) + .8 * mid(n * (heel + .5 * sole), 620, .5, kRate) + .22 * high(n * (.6 * heel + sole), 2700, .7, kRate);
  }
  return InPassage(std::move(v), .22, .58);
}

/** Somebody talking to themselves round a corner, in the tune of speech; there is not a word in it. */
Sound StealerMumble() {
  std::vector<double> v(Long(3.1), 0.0);
  Throat t{{11701}};
  Whiten w{11702};
  Mouth m;
  const double vowels[6][3] = {{310, 870, 2250}, {520, 1190, 2390}, {390, 1990, 2550}, {640, 1080, 2400}, {270, 2200, 2900}, {440, 1020, 2240}};
  double f1 = 400, f2 = 1100, f3 = 2400, loud = 0;
  for (size_t i = 0; i < v.size(); ++i) {
    const double s = static_cast<double>(i) / kRate, beat = s * 4.6;
    const int k = static_cast<int>(beat);
    const double part = beat - k, stress = .55 + .45 * Hash2(k, 1, 11703);
    const bool rest = k == 5 || k == 6 || k >= 13 || Hash2(k, 4, 11703) < .06;
    const double* to = vowels[static_cast<int>(6 * Hash2(k, 2, 11703)) % 6];
    f1 += .0011 * (to[0] - f1); f2 += .0009 * (to[1] - f2); f3 += .0009 * (to[2] - f3);
    loud += .004 * ((rest ? 0 : stress * std::pow(std::sin(kPi * std::min(1.0, part * 1.15)), .7)) - loud);
    const double hz = 104 - 13 * std::fmod(beat, 6.5) / 6.5 * 2 + 16 * stress + 5 * std::sin(1.9 * s);
    const double hush = !rest && part < .22 && Hash2(k, 3, 11703) < .5 ? .10 * std::sin(kPi * part / .22) : 0;
    v[i] = loud * m(t(hz, .05, .10), f1, f2, f3, .11) + hush * w();
  }
  double a = 0;
  for (double& x : v) { a += .34 * (x - a); x = a; } // the wall keeps what is sharp
  return InPassage(std::move(v), .5, .50);
}

/** Skin that parts, and what was folded up in it. */
Sound StealerShed() {
  std::vector<double> v(Long(3.4), 0.0);
  Whiten w{11801};
  Band a, b, c;
  Throat t{{11802}};
  Mouth m;
  double kick = 0, next = .1, was = 0;
  for (size_t i = 0; i < v.size(); ++i) {
    const double s = static_cast<double>(i) / kRate, work = Swell(s, .3, 2.4, .7) * (.55 + .45 * std::sin(2 * kPi * .9 * s));
    if (s >= next) { const int k = static_cast<int>(i); kick = .4 + .9 * Hash2(k, 1, 11803); was = s; next = s + .006 + .040 * std::pow(Hash2(k, 2, 11803), 2) * (1.6 - work); }
    const double tear = kick * std::exp(-(s - was) * 260) * w(), wet = work * w();
    v[i] = work * (1.3 * a(tear, 1650 + 500 * work, .35, kRate) + .7 * b(tear, 3300, .5, kRate)) + .22 * c(wet, 380 + 240 * std::sin(5 * s), .25, kRate);
    v[i] += .30 * Swell(s, .8, 2.7, .5) * m(t(52 + 30 * Smooth(1.2, 2.8, s), .5, .45), 380, 1050, 2500);
  }
  // joints that go back to where they belong
  for (int k = 0; k < 9; ++k) {
    const size_t at = Long(.5 + 2.2 * Hash2(k, 5, 11803));
    Band r;
    for (size_t i = at; i < std::min(v.size(), at + Long(.05)); ++i) { const double q = static_cast<double>(i - at) / kRate; v[i] += 1.6 * r(std::exp(-q * 900) * (i == at ? 6 : w()), 900 + 700 * Hash2(k, 6, 11803), .2, kRate); }
  }
  return InPassage(std::move(v), .30, .74);
}

/** Several throats at once, from high to low. */
Sound BeastShriek() {
  std::vector<double> v(Long(2.1), 0.0);
  Throat t[3] = {{{11901}}, {{11902}}, {{11903}}};
  Mouth m[3];
  for (size_t i = 0; i < v.size(); ++i) {
    const double s = static_cast<double>(i) / kRate, loud = Swell(s, .05, .95, .75), up = Smooth(0, .16, s) - .55 * Smooth(.5, 1.6, s), shake = 1 + .05 * std::sin(2 * kPi * 27 * s);
    double x = 0;
    for (int k = 0; k < 3; ++k) x += (1 - .2 * k) * m[k](t[k]((k == 0 ? 330 : k == 1 ? 397 : 176) * (.8 + .9 * up) * shake, .22 + .1 * k, .22), 820 + 260 * up, 1720 + 420 * up, 3250, .20);
    v[i] = std::tanh(2.4 * loud * x);
  }
  return InPassage(std::move(v), .42, .84);
}

/** Teeth in the dark: a breath let in through them, and one set laid on the other. */
Sound SmilerGrin() {
  std::vector<double> v(Long(2.4), 0.0);
  Whiten w{12001};
  Band a, b, r;
  for (size_t i = 0; i < v.size(); ++i) {
    const double s = static_cast<double>(i) / kRate, in = Swell(s, .9, 1.25, .5);
    v[i] = .5 * in * (a(w(), 2600 + 900 * Smooth(0, 1.4, s), .22, kRate) + .6 * b(w(), 5200, .5, kRate));
    double tap = 0;
    for (int k = 0; k < 7; ++k) { const double q = s - 1.62 - .055 * k - .012 * Hash2(k, 1, 12002); if (q > 0) tap += (.5 + .5 * Hash2(k, 2, 12002)) * std::exp(-q * 520); }
    v[i] += 1.4 * r(tap * w(), 2350, .12, kRate);
  }
  return InPassage(std::move(v), .55, .46);
}

/** A shove with both hands. */
Sound BodyThump() {
  std::vector<double> v(Long(.5), 0.0);
  Whiten w{12101};
  Band a, b;
  double at = 0;
  for (size_t i = 0; i < v.size(); ++i) {
    const double s = static_cast<double>(i) / kRate, hit = Smooth(0, .004, s) * std::exp(-s * 26);
    at += (48 + 60 * std::exp(-s * 30)) / kRate;
    v[i] = 1.1 * hit * std::sin(2 * kPi * at) + 1.3 * a(w() * hit, 260, .6, kRate) + .35 * b(w() * hit, 1500, .7, kRate) * std::exp(-s * 40);
  }
  return InPassage(std::move(v), .16, .80);
}

/** A wretch: a long breath through a throat that has dried up, and it breaks on the way. */
Sound WretchMoan() {
  std::vector<double> v(Long(2.7), 0.0);
  Throat t{{12301}};
  Mouth m;
  for (size_t i = 0; i < v.size(); ++i) {
    const double s = static_cast<double>(i) / kRate, loud = Swell(s, .45, 1.6, .8), crack = Smooth(1.05, 1.12, s) * (1 - Smooth(1.32, 1.46, s));
    const double hz = 92 + 26 * std::sin(1.5 * s) - 20 * Smooth(1.4, 2.6, s) + 85 * crack, rattle = .72 + .28 * std::sin(2 * kPi * 31 * s + 3 * std::sin(4 * s));
    v[i] = loud * rattle * m(t(hz, .20 + .25 * crack, .38 + .3 * crack), 480 + 190 * std::sin(1.3 * s), 1080 + 160 * std::sin(1.9 * s), 2450, .15);
  }
  return InPassage(std::move(v), .42, .62);
}

/** Behind the wallpaper: nails go down the plaster, a few at a time, and then something gives. */
Sound WallScratch() {
  std::vector<double> v(Long(2.3), 0.0);
  Whiten w{12401};
  Band a, b, c;
  for (size_t i = 0; i < v.size(); ++i) {
    const double s = static_cast<double>(i) / kRate, stroke = s / .46, part = stroke - std::floor(stroke);
    const int k = static_cast<int>(stroke);
    const double loud = k < 4 ? std::pow(std::sin(kPi * std::min(1.0, part / .82)), .6) * (.55 + .45 * Hash2(k, 1, 12402)) * (part < .82 ? 1 : 0) : 0;
    double grit = 0;
    for (int f = 0; f < 4; ++f) grit += Noise1((s * (150 + 23 * f) - 40 * part * f) * (1 + .1 * k), 12403 + f) > .32 ? 1 : .12;
    const double n = w(), crack = s > 1.86 ? std::exp(-(s - 1.86) * 60) + .6 * std::exp(-std::abs(s - 1.95) * 90) : 0;
    v[i] = .55 * loud * grit * (a(n, 2300 - 700 * part, .3, kRate) + .5 * b(n, 4100, .4, kRate)) + 2.2 * c(n * crack, 420, .5, kRate) + .5 * crack * n;
  }
  return InPassage(std::move(v), .16, .66);
}

/** A paper horn that rolls out, blown with much good will. */
Sound PartyHorn() {
  std::vector<double> v(Long(1.35), 0.0);
  Whiten w{12501};
  Band paper, air;
  double at = 0;
  Mouth m;
  for (size_t i = 0; i < v.size(); ++i) {
    const double s = static_cast<double>(i) / kRate, loud = Smooth(0, .03, s) * (1 - Smooth(.72, .95, s)), hz = (365 + 38 * Smooth(0, .10, s) - 70 * Smooth(.62, .92, s)) * (1 + .012 * std::sin(2 * kPi * 23 * s));
    at += hz / kRate;
    const double p = at - std::floor(at), reed = (p < .30 ? 1 : -.43) + .35 * (p < .11 ? 1 : 0), n = w();
    const double roll = Smooth(0, .02, s) * (1 - Smooth(.10, .22, s)) + .8 * Smooth(.90, .96, s) * (1 - Smooth(1.05, 1.22, s));
    v[i] = std::tanh(1.5 * loud * m(reed, 900, 1850, 3100, .25)) + .10 * loud * air(n, 3000, .7, kRate) + .45 * roll * paper(n * (.5 + .5 * std::sin(2 * kPi * 62 * s)), 2600, .5, kRate);
  }
  return InPassage(std::move(v), .30, .58);
}

/** Water runs off somebody who sits up, and laps against the edge. */
Sound RiseSplash() {
  std::vector<double> v(Long(2.6), 0.0);
  Whiten w{12601};
  Band a, b, c;
  for (size_t i = 0; i < v.size(); ++i) {
    const double s = static_cast<double>(i) / kRate, heave = Smooth(0, .22, s) * std::exp(-std::max(0.0, s - .3) * 2.6), run = Smooth(.35, .8, s) * (1 - Smooth(1.2, 2.4, s)), n = w();
    v[i] = 1.3 * heave * a(n, 420 + 500 * heave, .6, kRate) + .55 * heave * b(n, 1900, .7, kRate) + .30 * run * c(n, 3100, .6, kRate) * (.6 + .4 * Noise1(s * 40, 12602));
  }
  for (int k = 0; k < 46; ++k) { // drops, each with its own note
    const double from = .5 + 1.9 * std::pow(Hash2(k, 1, 12603), .8), hz = 700 + 1900 * Hash2(k, 2, 12603), loud = .10 + .22 * Hash2(k, 3, 12603);
    double at = 0;
    for (size_t i = Long(from); i < std::min(v.size(), Long(from + .07)); ++i) { const double q = static_cast<double>(i) / kRate - from; at += hz * (1 + 6 * q) / kRate; v[i] += loud * std::exp(-q * 70) * Smooth(0, .002, q) * std::sin(2 * kPi * at); }
  }
  return InPassage(std::move(v), .45, .70);
}

/** Flat hands and bare feet, more of them than there ought to be. */
Sound ClumpSkitter() {
  std::vector<double> v(Long(1.1), 0.0);
  Whiten w{12701};
  Band low, mid, tick;
  double next = .004;
  std::vector<std::pair<double, double>> taps;
  for (int k = 0; next < .86; ++k) { taps.push_back({next, .4 + .6 * Hash2(k, 1, 12702)}); next += .034 + .05 * Hash2(k, 2, 12702); }
  for (size_t i = 0; i < v.size(); ++i) {
    const double s = static_cast<double>(i) / kRate, n = w();
    double pat = 0, nail = 0;
    for (const auto& q : taps) { const double d = s - q.first; if (d > 0 && d < .12) { pat += q.second * Smooth(0, .002, d) * std::exp(-d * 95); nail += (q.second - .4) * std::exp(-d * 600); } }
    v[i] = 1.6 * low(n * pat, 210, .6, kRate) + .9 * mid(n * pat, 950, .6, kRate) + .7 * tick(n * nail, 3300, .4, kRate);
  }
  return InPassage(std::move(v), .22, .62);
}

/** Wings like hands of paper, close by. */
Sound MothFlutter() {
  std::vector<double> v(Long(1.0), 0.0);
  Whiten w{12801};
  Band a, b;
  double at = 0;
  for (size_t i = 0; i < v.size(); ++i) {
    const double s = static_cast<double>(i) / kRate, loud = Smooth(0, .12, s) * (1 - Smooth(.62, .95, s)), n = w();
    at += (17 + 5 * std::sin(6 * s)) / kRate;
    const double p = at - std::floor(at), clap = std::exp(-p * 9) + .5 * std::exp(-std::abs(p - .5) * 14);
    v[i] = loud * clap * (1.2 * a(n, 330, .7, kRate) + .5 * b(n, 1700, .8, kRate));
  }
  return InPassage(std::move(v), .10, .45);
}

/** Caught: everything goes under, the heart goes on, slower and slower, and at last a breath is drawn. */
Sound Blackout() {
  std::vector<double> v(Long(6.0), 0.0);
  Whiten w{12201};
  Band low, a, b;
  double ring = 0;
  for (size_t i = 0; i < v.size(); ++i) {
    const double s = static_cast<double>(i) / kRate;
    double beat = 0, at = .005, gap = .52;
    for (int k = 0; k < 8; ++k) {
      for (double q : {s - at, s - at - .20}) if (q > 0 && q < .4) beat += (q == s - at ? 1.0 : .65) * Smooth(0, .010, q) * std::exp(-q * 17) * std::sin(2 * kPi * 52 * q + 1.6 * std::exp(-q * 30)) * std::pow(.93, k);
      at += gap; gap *= 1.11;
    }
    ring += (3150 - 160 * s) / kRate;
    v[i] = 1.2 * beat + .8 * std::exp(-s * 2.2) * low(w(), 120, .5, kRate) + .05 * std::exp(-s * .9) * std::sin(2 * kPi * ring);
    const double q = s - 4.55;
    if (q > 0) v[i] += .75 * std::pow(std::sin(kPi * std::min(1.0, q / .75)), 1.3) * (a(w(), 1050 + 500 * q, .35, kRate) + .5 * b(w(), 2500 + 700 * q, .4, kRate));
  }
  return InPassage(std::move(v), .12, .70);
}

} // namespace yrart
