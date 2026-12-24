// The sounds of Level 8: a stairwell without an end, and a tin can that falls down it.
#include "YRAssetGenParts.h"

namespace yrart {
using namespace parts;

namespace {
/** Out of a shaft of bare concrete: late, close together and slow to die. */
Sound InShaft(std::vector<double> v, int rate, double wet, double peak) {
  const std::vector<double> dry = v;
  const size_t n = v.size();
  for (int e = 0; e < 14; ++e) {
    const double at = .037 + .061 * e + .011 * Hash2(e, 1, 8101), gain = .52 * std::pow(.80, e), soft = .42 / (1 + .32 * e);
    const size_t off = static_cast<size_t>(at * rate);
    double lp = 0;
    for (size_t i = off; i < n; ++i) { lp += soft * (dry[i - off] - lp); v[i] += wet * gain * lp; }
  }
  double mean = 0;
  for (double x : v) mean += x / static_cast<double>(n);
  const size_t tail = static_cast<size_t>(rate / 12);
  for (size_t i = 0; i < n; ++i) v[i] = (v[i] - mean) * (i + tail > n ? static_cast<double>(n - 1 - i) / static_cast<double>(tail) : 1);
  return Shut(v, rate, peak / Peak(v));
}
/** Thin tin struck once: many short partials that do not agree. */
void Tin(std::vector<double>& v, int rate, double at, double gain, double pitch, double ring, uint32_t seed) {
  static const double partial[] = {1, 1.41, 2.09, 2.76, 3.52, 4.48, 5.63}, share[] = {.30, .34, .24, .22, .14, .10, .06};
  Whiten w{seed * 7919u + 17u};
  double lp = 0;
  for (size_t i = static_cast<size_t>(at * rate), j = 0; i < v.size(); ++i, ++j) {
    const double t = static_cast<double>(j) / rate;
    if (t > ring * 9) break;
    double x = 0;
    for (int k = 0; k < 7; ++k) x += share[k] * std::sin(2 * kPi * pitch * partial[k] * t + 1.7 * k) * std::exp(-t * (1 + .55 * k) / ring);
    lp += .55 * (w() - lp);
    x += 1.5 * lp * std::exp(-t * 520);
    v[i] += gain * x * std::min(1.0, static_cast<double>(j) / 12);
  }
}
/** A bed of noise whose end runs into its beginning. */
std::vector<double> Bed(int rate, int seconds, const std::function<double(double, size_t)>& at) {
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
Sound Looped(std::vector<double> v, int rate, double peak, double soft = 1) {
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
} // namespace

Sound StairLoop() {
  // air that stands in a very deep shaft, and now and then something far below that has nothing to do with one
  const int rate = 24000;
  Whiten w{8201};
  double a = 0, b = 0;
  Band f, g;
  std::vector<double> v = Bed(rate, 16, [&](double t, size_t) {
    const double q = w(), s = 2 * kPi * t / 16;
    a += .012 * (q - a); b += .012 * (a - b);
    return 7.5 * b * (1 + .25 * std::sin(s + .4)) + .20 * f(q, 118 + 9 * std::sin(2 * s), .06, rate) * (.7 + .3 * std::sin(3 * s)) + .11 * g(q, 236, .05, rate);
  });
  for (int k = 0; k < 5; ++k) { // a drop, a tick in a pipe
    std::vector<double> one(v.size(), 0.0);
    const double at = 1.1 + 2.9 * k + 1.2 * Hash2(k, 0, 8202);
    if (k & 1) Knock(one, rate, at, .045, 190 + 60 * Hash2(k, 1, 8202), .12, .5, 8210 + static_cast<uint32_t>(k));
    else for (size_t i = static_cast<size_t>(at * rate), j = 0; i < one.size() && j < static_cast<size_t>(rate / 8); ++i, ++j) { const double t = static_cast<double>(j) / rate; one[i] += .06 * std::sin(2 * kPi * (820 + 900 * t) * t) * std::exp(-t * 42) * std::min(1.0, t * 900); }
    for (size_t i = 0; i < v.size(); ++i) v[i] += one[i];
  }
  Far(v, rate, .40, .70);
  return Looped(v, rate, .42);
}

Sound CanFallLoop() {
  // something light turns over and over in the air it falls through
  const int rate = 24000;
  Whiten w{8301};
  Band f, g;
  std::vector<double> v = Bed(rate, 4, [&](double t, size_t) {
    const double q = w(), turn = .5 + .5 * std::sin(2 * kPi * 6 * t), wob = .5 + .5 * std::sin(2 * kPi * 2.25 * t + 1);
    return f(q, 520 + 260 * turn, .30, rate) * (.35 + .65 * turn * turn) + .5 * g(q, 1500 + 500 * wob, .22, rate) * (.2 + .8 * std::pow(turn, 3)) + .05 * std::sin(2 * kPi * 940 * t) * std::pow(turn, 4);
  });
  return Looped(v, rate, .44, .42);
}

Sound WindLoop() {
  // open air behind a door, wide and slow; under it, very far off, water that comes and goes
  const int rate = 24000;
  Whiten w{8401}, z{8402};
  Band f, g;
  double a = 0;
  std::vector<double> v = Bed(rate, 16, [&](double t, size_t) {
    const double q = w(), s = 2 * kPi * t / 16, gust = .55 + .25 * std::sin(s + .3) + .16 * std::sin(3 * s + 1.7) + .10 * std::sin(5 * s + .9);
    a += .20 * (z() - a);
    const double wave = std::pow(.5 + .5 * std::sin(2 * s - .8), 3);
    return .9 * f(q, 250 + 330 * gust, .55, rate) * gust + .22 * g(q, 900 + 500 * gust, .35, rate) * gust * gust + .34 * a * wave;
  });
  return Looped(v, rate, .46, .24);
}

Sound StairStep() {
  // a sole on concrete, and the shaft that hears it
  const int rate = 24000;
  std::vector<double> v(static_cast<size_t>(rate * 13 / 10), 0.0);
  Whiten w{8501};
  Band f, g;
  for (size_t i = 0; i < v.size(); ++i) {
    const double t = static_cast<double>(i) / rate, q = w(), heel = std::exp(-t * 62) * std::min(1.0, t * 1800), ball = t < .055 ? 0 : std::exp(-(t - .055) * 48) * std::min(1.0, (t - .055) * 900);
    v[i] = .9 * heel * f(q, 420, .5, rate) + .55 * heel * std::sin(2 * kPi * 96 * t) + .5 * ball * g(q, 900, .5, rate) + .10 * ball * q;
  }
  return InShaft(v, rate, .62, .42);
}

Sound CanTake() {
  const int rate = 24000;
  std::vector<double> v(static_cast<size_t>(rate * 6 / 10), 0.0);
  Tin(v, rate, .002, .5, 1180, .024, 8601);
  Tin(v, rate, .062, .8, 1320, .034, 8602);
  Tin(v, rate, .131, .35, 1240, .018, 8603);
  return InShaft(v, rate, .30, .30);
}

Sound CanLetGo() {
  // off the fingers
  const int rate = 24000;
  std::vector<double> v(static_cast<size_t>(rate * 5 / 10), 0.0);
  Whiten w{8611};
  Band f;
  for (size_t i = 0; i < v.size(); ++i) { const double t = static_cast<double>(i) / rate; v[i] = .5 * f(w(), 900, .5, rate) * std::exp(-t * 24) * std::min(1.0, t * 800); }
  Tin(v, rate, .004, .4, 1290, .020, 8612);
  return InShaft(v, rate, .30, .24);
}

Sound CanDown() {
  // set down on concrete: the rim, then the whole bottom
  const int rate = 24000;
  std::vector<double> v(static_cast<size_t>(rate * 8 / 10), 0.0);
  Tin(v, rate, .002, .6, 930, .040, 8621);
  Tin(v, rate, .070, .9, 810, .030, 8622);
  Knock(v, rate, .070, .25, 210, .02, .8, 8623);
  return InShaft(v, rate, .42, .36);
}

Sound CanTing() {
  // in passing, against a rail
  const int rate = 24000;
  std::vector<double> v(static_cast<size_t>(rate * 22 / 10), 0.0);
  Tin(v, rate, .001, .8, 1410, .070, 8631);
  Knock(v, rate, .001, .55, 512, .34, .2, 8632); // the rail answers
  return InShaft(v, rate, .85, .50);
}

Sound CanLand() {
  // on a landing: once hard, then smaller and quicker, then it rolls to a stop
  const int rate = 24000;
  std::vector<double> v(static_cast<size_t>(rate * 34 / 10), 0.0);
  double at = .001, gap = .34, loud = 1;
  for (int k = 0; k < 11; ++k) {
    Tin(v, rate, at, loud, 860 + 240 * Hash2(k, 0, 8641), .050, 8642 + static_cast<uint32_t>(k));
    Knock(v, rate, at, .3 * loud, 180, .03, .9, 8660 + static_cast<uint32_t>(k));
    at += gap;
    gap *= .70;
    loud *= .68;
  }
  Whiten w{8680};
  Band f;
  for (size_t i = static_cast<size_t>(1.1 * rate); i < v.size(); ++i) {
    const double t = static_cast<double>(i) / rate - 1.1, e = std::min(1.0, t * 6) * std::max(0.0, 1 - t / 1.3);
    v[i] += .16 * e * f(w(), 1050, .10, rate) * (.5 + .5 * std::sin(2 * kPi * (5.5 - 2 * t) * t));
  }
  return InShaft(v, rate, .70, .60);
}

Sound CanClang() {
  // caught: tin against iron, with the weight of a whole fall behind it. The rail carries it up and down the shaft
  const int rate = 24000;
  std::vector<double> v(static_cast<size_t>(rate * 58 / 10), 0.0);
  Tin(v, rate, .001, 1.2, 690, .16, 8701);
  Knock(v, rate, .001, 1.3, 208, 1.5, 1.4, 8702);
  Knock(v, rate, .003, .8, 331, 1.1, .4, 8703);
  Knock(v, rate, .012, .5, 87, 1.9, .8, 8704);
  for (int k = 0; k < 6; ++k) Knock(v, rate, .32 + .27 * k, .26 * std::pow(.72, k), 208 + 3 * k, .5, .1, 8710 + static_cast<uint32_t>(k)); // it shakes between the bars
  return InShaft(v, rate, 1.0, .82);
}

Sound RingBreak() {
  // the whole shaft settles: a blow from underneath, stone that gives, and then for the first time an end to the echo
  const int rate = 24000;
  const size_t n = static_cast<size_t>(rate * 88 / 10);
  std::vector<double> v(n, 0.0);
  Whiten w{8801};
  Band f, g;
  double low = 0, phase = 0;
  for (size_t i = 0; i < n; ++i) {
    const double t = static_cast<double>(i) / rate, q = w();
    low += .02 * (q - low);
    const double hit = std::exp(-t * 2.4) * std::min(1.0, t * 600), roll = std::exp(-std::pow((t - 2.3) / 1.7, 2)), creak = std::exp(-std::pow((t - 3.4) / 1.2, 2));
    phase += (34 - 9 * std::min(1.0, t / 5) + 4 * std::sin(2 * kPi * .7 * t)) / rate;
    const double groan = 2 * (phase - std::floor(phase)) - 1;
    v[i] = 1.2 * hit * std::sin(2 * kPi * (43 - 3 * std::min(t, 3.0)) * t) + 9 * low * (hit + .7 * roll) + .85 * roll * f(q, 150, .3, rate) + .35 * creak * g(groan, 310 + 60 * std::sin(2 * kPi * 1.3 * t), .10, rate);
  }
  for (int k = 0; k < 9; ++k) Knock(v, rate, 1.2 + 4.2 * std::pow(Hash2(k, 0, 8810), 1.2), .10 + .10 * Hash2(k, 1, 8810), 150 + 260 * Hash2(k, 2, 8810), .05, 1.1, 8820 + static_cast<uint32_t>(k)); // chips
  return InShaft(v, rate, .55, .80);
}

} // namespace yrart
