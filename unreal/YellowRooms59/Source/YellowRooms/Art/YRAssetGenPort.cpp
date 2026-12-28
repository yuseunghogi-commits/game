// Level 11: the polished floor of an airport, and its sounds: air, belts, shutters, and the voice that calls a flight.
#include "YRAssetGenParts.h"

namespace yrart {
using namespace parts;

Image Slab() {
  // 4 x 4 slabs of 60 cm, polished: pale stone with a little cloud in it, each cut from another place
  const int S = Px(1024);
  return Make(S, S, false, [&](int px, int py, double& r, double& g, double& b) {
    const double u = static_cast<double>(px) / S, v = static_cast<double>(py) / S;
    const int i = static_cast<int>(u * 4), j = static_cast<int>(v * 4);
    const double e = std::min(std::min(u * 4 - i, 1 - u * 4 + i), std::min(v * 4 - j, 1 - v * 4 + j)) * .6; // m from the nearest joint
    const double du = Hash2(i, j, 1101), dv = Hash2(i, j, 1102);
    double k = .955 + .035 * (Hash2(i, j, 1103) - .5);
    const double cu = std::fmod(u + du, 1.0), cv = std::fmod(v + dv, 1.0);
    k *= 1 + .055 * (Fbm(cu, cv, 9, 6, 1104) - .5) + .012 * Grain(u, v, S, 1105);
    // veins as thin as a thread in a paler cloud; the crystals of the stone, and between them a few dark ones
    const double vein = std::abs(Fbm(cu, cv, 5, 7, 1106) - .5), strong = Smooth(.40, .60, Fbm(cu, cv, 6, 3, 1112));
    k *= 1 - (.050 * (1 - Smooth(.0, .0016, vein)) + .014 * (1 - Smooth(.0, .016, vein))) * strong;
    const Bit crystal = Stones(cu, cv, 460, .75, .56, 1107), dark = Stones(cu, cv, 330, .13, .36, 1113);
    k *= 1 + .060 * crystal.in * (crystal.tone - .5) - .13 * dark.in * (.4 + .6 * dark.tone);
    k *= 1 - .025 * Smooth(.52, .74, Fbm(u, v, 3, 4, 1108)); // where most have walked
    Rgb c{236, 235, 229};
    c = Mix(c, {150, 149, 143}, 1 - Smooth(.0012, .0026, e));
    r = c.r * k; g = c.g * k; b = c.b * k;
    const double joint = 1 - Smooth(.0009, .0024, e), walked = Smooth(.52, .74, Fbm(u, v, 3, 4, 1108));
    Lay(.36 * ((Hash2(i, j, 1109) - .5) * (u * 4 - i - .5) + (Hash2(i, j, 1110) - .5) * (v * 4 - j - .5)) - .9 * joint + .10 * (Fbm(u, v, 10, 3, 1111) - .5), .11 + .15 * walked + .55 * joint);
  });
}

Sound AirportLoop() {
  // a very large and very quiet hall: air from hundreds of grilles, glass that gives a little, a lift somewhere
  const int rate = 24000;
  Whiten w{11101}, z{11102};
  Band low, mid, air;
  std::vector<double> v = Bed(rate, 14, [&](double t, size_t) {
    const double q = w(), p = z(), s = 2 * kPi * t / 14;
    return .62 * low(q, 92, .32, rate) * (.8 + .2 * std::sin(s)) + .20 * mid(p, 310 + 24 * std::sin(2 * s), .40, rate) + .17 * air(p, 1720 + 260 * std::sin(s + 1), .75, rate) * (.62 + .20 * std::sin(3 * s + .4))
           + .018 * std::sin(2 * kPi * 100 * t) + .010 * std::sin(2 * kPi * 200 * t + .7);
  });
  for (int k = 0; k < 7; ++k) { // the glass in its frames
    const size_t from = static_cast<size_t>((.9 + 1.9 * k + .8 * Hash2(k, 0, 11103)) * rate);
    const double hz = 640 + 900 * Hash2(k, 1, 11103), loud = .014 + .022 * Hash2(k, 2, 11103);
    for (size_t j = 0; j < static_cast<size_t>(.22 * rate); ++j) { const double t = static_cast<double>(j) / rate; v[(from + j) % v.size()] += loud * (std::sin(2 * kPi * hz * t) + .4 * std::sin(2 * kPi * hz * 2.7 * t)) * std::exp(-t * 28) * std::min(1.0, t / .003); }
  }
  Far(v, rate, .60, .60);
  return Looped(v, rate, .40, .58);
}

Sound BeltLoop() {
  // rubber over rollers, the ribs that go by, and its motor
  const int rate = 24000;
  Whiten w{11201}, z{11202};
  Band roll, rub;
  std::vector<double> v = Bed(rate, 6, [&](double t, size_t) {
    const double q = w(), p = z(), rib = .5 + .5 * std::cos(2 * kPi * 3 * t); // a rib every third of a second
    return .80 * roll(q, 168, .45, rate) * (.75 + .25 * rib) + .20 * rub(p, 940, .5, rate) * (.55 + .45 * rib) + .085 * std::sin(2 * kPi * 98 * t) + .050 * std::sin(2 * kPi * 196 * t + .4) + .022 * std::sin(2 * kPi * 441 * t);
  });
  for (int k = 0; k < 36; ++k) { // rollers that have worn unevenly
    const size_t from = static_cast<size_t>((k / 6.0 + (k % 3 ? .02 : 0)) * rate);
    const double loud = k % 3 == 0 ? .09 : .035;
    for (size_t j = 0; j < static_cast<size_t>(.05 * rate); ++j) { const double t = static_cast<double>(j) / rate; v[(from + j) % v.size()] += loud * std::sin(2 * kPi * (230 + 12 * (k % 5)) * t) * std::exp(-t * 90) * std::min(1.0, t / .002); }
  }
  return Looped(v, rate, .52, .62);
}

Sound WalkLoop() {
  // a floor that carries people and carries nobody: combs, plates, the band one could hold
  const int rate = 24000;
  Whiten w{11301};
  Band comb, band;
  std::vector<double> v = Bed(rate, 6, [&](double t, size_t) {
    const double q = w(), beat = .5 + .5 * std::cos(2 * kPi * 2 * t);
    return .55 * comb(q, 1280, .35, rate) * (.35 + .30 * beat) + .60 * band(q, 205, .4, rate) + .060 * std::sin(2 * kPi * 147 * t) + .030 * std::sin(2 * kPi * 294 * t + 1);
  });
  for (int k = 0; k < 12; ++k) { // a plate goes under the comb
    const size_t from = static_cast<size_t>(k * .5 * rate);
    for (size_t j = 0; j < static_cast<size_t>(.07 * rate); ++j) { const double t = static_cast<double>(j) / rate; v[(from + j) % v.size()] += .13 * (std::sin(2 * kPi * 520 * t) + .6 * std::sin(2 * kPi * 1330 * t)) * std::exp(-t * 70) * std::min(1.0, t / .002); }
  }
  return Looped(v, rate, .44, .60);
}

Sound BeltStart() {
  // relays one after the other, a long way through the building, and motors that take up the load
  const int rate = 24000;
  std::vector<double> v(static_cast<size_t>(rate * 42 / 10), 0.0);
  const double at[] = {.0, .24, .41, .80, 1.25, 1.62, 2.3};
  for (int k = 0; k < 7; ++k) Knock(v, rate, at[k], .42 / (1 + .5 * k), 150 + 60 * Hash2(k, 0, 11401), .05, 1.0, static_cast<uint32_t>(11410 + k));
  double p = 0;
  Whiten w{11402};
  Band roll;
  for (size_t i = 0; i < v.size(); ++i) {
    const double t = static_cast<double>(i) / rate, up = Smooth(.1, 2.2, t), hz = 34 + 64 * up;
    p += 2 * kPi * hz / rate;
    v[i] += (.17 * std::sin(p) + .10 * std::sin(2 * p + .4) + .05 * std::sin(4.5 * p) + .55 * roll(w(), 90 + 90 * up, .5, rate) * up) * Smooth(.05, .4, t) * (1 - Smooth(2.8, 4.1, t));
  }
  return InHall(v, rate, .24, .64 / Peak(v));
}

Sound ShutterUp() {
  // its catch, slats that roll up for as long as it takes them, and the stop
  const int rate = 24000;
  std::vector<double> v(static_cast<size_t>(rate * 64 / 10), 0.0);
  Knock(v, rate, .0, .34, 210, .04, 1.0, 11504);
  for (int k = 0; k < 58; ++k) Knock(v, rate, .12 + 5.2 * std::pow(k / 58.0, .92) + .012 * Hash2(k, 0, 11501), .10 + .06 * Hash2(k, 1, 11501), 330 + 150 * Hash2(k, 2, 11501), .022, .30, static_cast<uint32_t>(11510 + k));
  Whiten w{11502};
  Band motor;
  for (size_t i = 0; i < v.size(); ++i) { const double t = static_cast<double>(i) / rate, on = Smooth(.0, .3, t) * (1 - Smooth(5.3, 5.5, t)); v[i] += on * (.09 * std::sin(2 * kPi * 73 * t) + .05 * std::sin(2 * kPi * 146 * t + 1) + .35 * motor(w(), 480, .5, rate)); }
  Knock(v, rate, 5.45, .46, 118, .07, 1.2, 11503);
  return InHall(v, rate, .26, .62 / Peak(v));
}

Sound GateCall() {
  // three notes from every loudspeaker, then somebody who speaks and cannot be understood: vowels one after the other on a
  // tired tune, through a horn that lets half of it by, in a hall that answers for seconds
  const int rate = 24000;
  std::vector<double> v(static_cast<size_t>(rate * 13), 0.0);
  const double notes[] = {659.3, 523.3, 392.0};
  for (int k = 0; k < 3; ++k) for (size_t i = static_cast<size_t>(k * .62 * rate); i < v.size(); ++i) {
    const double t = static_cast<double>(i) / rate - k * .62;
    if (t > 2.6) break;
    v[i] += .42 * std::min(1.0, t / .006) * std::exp(-t * 1.9) * (std::sin(2 * kPi * notes[k] * t) + .30 * std::sin(2 * kPi * notes[k] * 2.01 * t) * std::exp(-t * 3) + .12 * std::sin(2 * kPi * notes[k] * 3.9 * t) * std::exp(-t * 7));
  }
  struct Vowel { double a, b, c; };
  const Vowel vowels[] = {{310, 2250, 2950}, {660, 1720, 2500}, {780, 1180, 2550}, {500, 900, 2450}, {330, 820, 2350}, {520, 1450, 2480}};
  std::vector<double> say(v.size(), 0.0);
  Whiten w{11651}, hiss{11652};
  Band f1, f2, f3, breath;
  double at = 2.75, phase = 0;
  size_t i = static_cast<size_t>(at * rate);
  for (int s = 0; at < 11.0; ++s) {
    const bool rest = s % 7 == 6;                          // it breathes
    const double l = rest ? .42 : .135 + .11 * Hash2(s, 0, 11653), tail = s % 7 == 5 ? .16 : 0, first = s % 7 / 6.0;
    const Vowel &a = vowels[static_cast<size_t>(Hash2(s, 1, 11653) * 5.99)], &b = vowels[static_cast<size_t>(Hash2(s, 2, 11653) * 5.99)];
    const double hz = 214 * (1.10 - .20 * first + .10 * (Hash2(s, 3, 11653) - .5)), hard = Hash2(s, 4, 11653);
    const size_t end = std::min(say.size(), i + static_cast<size_t>((l + tail) * rate));
    for (size_t k = 0; i < end; ++i, ++k) {
      const double t = static_cast<double>(k) / rate, u = t / (l + tail);
      phase += 2 * kPi * hz * (1 - .05 * u + .008 * std::sin(2 * kPi * 5.2 * (at + t))) / rate;
      const double p = std::fmod(phase, 2 * kPi) / (2 * kPi), puff = p < .6 ? std::sin(kPi * p / .6) : 0, voice = puff * puff - .30 + .03 * w();
      const double m = Smooth(.15, .85, u), open = rest ? 0 : Smooth(0, .22, u) * (1 - Smooth(.74, 1, u));
      const double x = voice * open;
      say[i] = 1.0 * f1(x, a.a + (b.a - a.a) * m, .16, rate) + .75 * f2(x, a.b + (b.b - a.b) * m, .10, rate) + .40 * f3(x, a.c + (b.c - a.c) * m, .08, rate)
               + (hard > .45 && !rest ? .10 * breath(hiss(), 2600, .7, rate) * (1 - Smooth(.02, .05, t)) : 0);
    }
    at += l + tail;
  }
  const double loud = Peak(say);
  Band horn;
  for (size_t k = 0; k < v.size(); ++k) { // the horn: nothing low, nothing high, and it is driven too hard
    const double x = std::tanh(2.0 * say[k] / loud);
    v[k] = .55 * v[k] + .85 * horn(x, 1150, .95, rate);
  }
  for (const double late : {.083, .171, .263}) for (size_t k = v.size(); k-- > static_cast<size_t>(late * rate);) v[k] += .34 * v[k - static_cast<size_t>(late * rate)]; // other loudspeakers, further off
  return InHall(v, rate, .46, .60 / Peak(v));
}

Sound CaseUp() {
  // the handle, and small wheels that leave the floor
  const int rate = 24000;
  std::vector<double> v(static_cast<size_t>(rate * 8 / 10), 0.0);
  Knock(v, rate, .0, .14, 880, .02, .2, 11601);
  Knock(v, rate, .07, .20, 610, .02, .5, 11602);
  Whiten w{11603};
  Band cloth;
  for (size_t i = 0; i < v.size(); ++i) { const double t = static_cast<double>(i) / rate; v[i] += .42 * cloth(w(), 1500, .6, rate) * std::min(1.0, t / .03) * std::exp(-t * 11); }
  return InHall(v, rate, .14, .48 / Peak(v));
}
Sound CaseDown() {
  const int rate = 24000;
  std::vector<double> v(static_cast<size_t>(rate * 8 / 10), 0.0);
  Knock(v, rate, .0, .46, 132, .04, 1.3, 11701);
  Knock(v, rate, .035, .16, 520, .02, .4, 11702);
  Knock(v, rate, .11, .10, 690, .02, .2, 11703);
  return InHall(v, rate, .18, .58 / Peak(v));
}

Sound FlapBrush() {
  // strips of rubber that slide over something, and fall back one by one
  const int rate = 24000;
  std::vector<double> v(static_cast<size_t>(rate * 11 / 10), 0.0);
  Whiten w{11801};
  Band rub;
  for (size_t i = 0; i < v.size(); ++i) { const double t = static_cast<double>(i) / rate; v[i] = .7 * rub(w(), 780 - 260 * t, .6, rate) * std::min(1.0, t / .08) * std::exp(-t * 4.6); }
  for (int k = 0; k < 7; ++k) Knock(v, rate, .30 + .075 * k + .03 * Hash2(k, 0, 11802), .10, 190 + 60 * Hash2(k, 1, 11802), .012, .5, static_cast<uint32_t>(11810 + k));
  return InHall(v, rate, .16, .46 / Peak(v));
}

} // namespace yrart
