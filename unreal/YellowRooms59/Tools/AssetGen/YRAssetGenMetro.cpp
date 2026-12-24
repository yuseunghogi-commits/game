// The sounds of Level 10: a train under way and its brake, and the station it does not stop at.
#include "YRAssetGenParts.h"

namespace yrart {
using namespace parts;

Sound TrainLoop() {
  // wheels on steel, the wind of the tunnel along the walls, and the motors under the floor
  const int rate = 24000;
  Whiten w{10101}, z{10102};
  Band low, mid, wind, sing;
  std::vector<double> v = Bed(rate, 12, [&](double t, size_t) {
    const double q = w(), p = z(), s = 2 * kPi * t / 12, sway = .5 + .3 * std::sin(3 * s) + .2 * std::sin(5 * s + 1.3);
    return 1.15 * low(q, 74 + 9 * sway, .42, rate) + .46 * mid(p, 265 + 40 * sway, .55, rate) * (.7 + .5 * sway) + .15 * wind(p, 1120 + 260 * sway, .8, rate) * (.5 + sway)
           + .05 * sing(q, 1890, .05, rate) * sway + .045 * std::sin(2 * kPi * 116 * t) + .030 * std::sin(2 * kPi * 232 * t + .5) + .014 * std::sin(2 * kPi * 583 * t + 1.1) * (.6 + .4 * std::sin(4 * s));
  });
  for (int k = 0; k < 46; ++k) { // what rattles in an old car
    const double hz = 900 + 2300 * Hash2(k, 1, 10103), loud = .02 + .05 * std::pow(Hash2(k, 2, 10103), 2);
    const size_t from = static_cast<size_t>(Hash2(k, 0, 10103) * static_cast<double>(v.size()));
    for (int hit = 0; hit < 3; ++hit) for (size_t j = 0; j < static_cast<size_t>(.03 * rate); ++j) { const double t = static_cast<double>(j) / rate; v[(from + static_cast<size_t>(hit * .043 * rate) + j) % v.size()] += loud / (1 + hit) * std::sin(2 * kPi * hz * t) * std::exp(-t * 210); }
  }
  return Looped(v, rate, .58, .55);
}

Sound TrainBrake() {
  // blocks that press on wheels: two howls that rub against each other, and grinding under them
  const int rate = 24000;
  Whiten w{10201}, z{10202};
  Band a, b, c, d;
  std::vector<double> v = Bed(rate, 6, [&](double t, size_t) {
    const double q = w(), s = 2 * kPi * t / 6, give = 1 + .006 * std::sin(4 * s) + .004 * std::sin(9 * s + 2);
    return .50 * a(q, 1240 * give, .012, rate) * (.75 + .25 * std::sin(7 * s)) + .40 * b(q, 1317 * give, .012, rate) * (.75 + .25 * std::sin(6 * s + 1)) + .22 * c(q, 2510 * give, .03, rate) + 1.5 * d(z(), 330, .7, rate);
  });
  return Looped(v, rate, .46, .75);
}

Sound StationLoop() {
  // a very large place without anybody: fans a long way off, a hum in the tiles, a staircase that still turns somewhere
  const int rate = 24000;
  Whiten w{10301}, z{10302};
  Band fan, far, draught;
  std::vector<double> v = Bed(rate, 12, [&](double t, size_t) {
    const double q = w(), s = 2 * kPi * t / 12;
    return .60 * fan(q, 118, .28, rate) + .24 * far(z(), 402 + 30 * std::sin(s), .30, rate) * (.75 + .25 * std::sin(2 * s + .6)) + .05 * draught(q, 1500 + 380 * std::sin(s + 2), .5, rate) * (.5 + .5 * std::sin(s)) + .030 * std::sin(2 * kPi * 100 * t) + .012 * std::sin(2 * kPi * 300 * t + .7);
  });
  for (int k = 0; k < 20; ++k) { // the staircase: a step that catches, over and over, not quite evenly
    const size_t from = static_cast<size_t>((.6 * k + .06 * Hash2(k, 0, 10303)) * rate);
    const double loud = .020 + .012 * Hash2(k, 1, 10303);
    for (size_t j = 0; j < static_cast<size_t>(.16 * rate); ++j) { const double t = static_cast<double>(j) / rate; v[(from + j) % v.size()] += loud * (std::sin(2 * kPi * 340 * t) + .5 * std::sin(2 * kPi * 911 * t + 1)) * std::exp(-t * 34) * std::min(1.0, t / .004); }
  }
  Far(v, rate, .55, .55);
  return Looped(v, rate, .42, .50);
}

Sound RailBeat() {
  // the two axles of a truck over one joint
  const int rate = 24000;
  std::vector<double> v(static_cast<size_t>(rate * 8 / 10), 0.0);
  Knock(v, rate, .0, .40, 122, .05, 1.0, 10401);
  Knock(v, rate, .118, .34, 131, .05, .9, 10402);
  double lp = 0;
  for (double& x : v) { lp += .30 * (x - lp); x = lp; } // through the floor
  return InHall(v, rate, .12, .62 / Peak(v));
}

Sound TrainDoors() {
  // air let in, both leaves on their rails, rubber against rubber, and the bolt
  const int rate = 24000;
  std::vector<double> v(static_cast<size_t>(rate * 24 / 10), 0.0);
  Whiten w{10501}, z{10502};
  Band air, roll;
  for (size_t i = 0; i < v.size(); ++i) {
    const double t = static_cast<double>(i) / rate, q = w();
    v[i] = .55 * air(q, 2900 - 900 * std::min(1.0, t), .7, rate) * std::min(1.0, t / .02) * std::exp(-t * 2.6) + (t > .12 && t < 1.52 ? .55 * roll(z(), 230 + 60 * std::sin(2 * kPi * 7.3 * t), .5, rate) * std::sin(kPi * (t - .12) / 1.4) : 0);
  }
  Knock(v, rate, 1.50, .42, 94, .07, 1.0, 10503);
  Knock(v, rate, 1.62, .13, 410, .03, .2, 10504);
  return InHall(v, rate, .14, .60 / Peak(v));
}

Sound TrainChime() {
  // our own three notes out of a small loudspeaker: up a fourth, and back down by one
  const int rate = 24000;
  std::vector<double> v(static_cast<size_t>(rate * 24 / 10), 0.0);
  const int note[] = {71, 76, 74};
  for (int k = 0; k < 3; ++k) {
    const size_t from = static_cast<size_t>(.36 * k * rate);
    for (size_t i = from; i < v.size(); ++i) { const double t = static_cast<double>(i - from) / rate, a = 2 * kPi * Hz(note[k]) * t; v[i] += (std::sin(a) + .30 * std::sin(2 * a + .3) + .16 * std::sin(3 * a)) * std::exp(-t * 2.9) * std::min(1.0, t / .006); }
  }
  double hp = 0;
  for (double& x : v) { hp += .05 * (x - hp); x -= hp; } // too small a loudspeaker for the low half
  return InHall(v, rate, .22, .48 / Peak(v));
}

Sound BrakeHandle() {
  // the wire seal, the handle against its stop, and the air that leaves the pipe
  const int rate = 24000;
  std::vector<double> v(static_cast<size_t>(rate * 26 / 10), 0.0);
  Knock(v, rate, .0, .10, 1450, .02, .1, 10601);
  Knock(v, rate, .09, .50, 262, .05, 1.1, 10602);
  Whiten w{10603};
  Band air, low;
  for (size_t i = static_cast<size_t>(.10 * rate); i < v.size(); ++i) { const double t = static_cast<double>(i) / rate - .10, q = w(); v[i] += (1.0 * air(q, 3300 * std::exp(-t * .55), .8, rate) + .7 * low(q, 640 * std::exp(-t * .5), .7, rate)) * std::min(1.0, t / .03) * std::exp(-t * 1.7) * .7; }
  return InHall(v, rate, .15, .66 / Peak(v));
}

Sound LightsOut() {
  // the big switch falls, the converter runs down, one relay after another lets go
  const int rate = 24000;
  std::vector<double> v(static_cast<size_t>(rate * 3), 0.0);
  Knock(v, rate, .0, .50, 88, .10, 1.3, 10701);
  double p = 0;
  for (size_t i = 0; i < v.size(); ++i) {
    const double t = static_cast<double>(i) / rate, hz = 60 + 520 * std::exp(-t * 1.5);
    p += 2 * kPi * hz / rate;
    v[i] += .16 * (std::sin(p) + .5 * std::sin(2 * p) + .25 * std::sin(3 * p)) * std::min(1.0, t / .01) * std::exp(-t * 1.6);
  }
  const double at[] = {.16, .27, .33, .52, .88, 1.41};
  for (int k = 0; k < 6; ++k) Knock(v, rate, at[k], .13 / (1 + .25 * k), 620 + 170 * Hash2(k, 0, 10702), .02, .15, static_cast<uint32_t>(10710 + k));
  return InHall(v, rate, .20, .64 / Peak(v));
}

Sound TileStep() {
  // a sole on stone or hard floor, with a wall not far off
  const int rate = 24000;
  std::vector<double> v(static_cast<size_t>(rate * 7 / 10), 0.0);
  Whiten w{10801};
  Band heel, sole;
  for (size_t i = 0; i < v.size(); ++i) {
    const double t = static_cast<double>(i) / rate, q = w(), u = t - .055;
    v[i] = 1.0 * heel(q, 510, .35, rate) * std::min(1.0, t / .0015) * std::exp(-t * 95) + (u > 0 ? .45 * sole(q, 1650, .6, rate) * std::min(1.0, u / .006) * std::exp(-u * 60) : 0) + .5 * std::sin(2 * kPi * 148 * t) * std::exp(-t * 62) * std::min(1.0, t / .002);
  }
  return InHall(v, rate, .28, .55 / Peak(v));
}

} // namespace yrart
