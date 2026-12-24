// Level 12: the cloth on a museum's walls, the paint of its pictures, and its sounds: rooms, a frame on its hooks, paint
// that gives way, and a brush when nobody is there.
#include "YRAssetGenParts.h"

namespace yrart {
using namespace parts;

namespace {
/** A leaf that lies with its stalk in (0, 0) and its tip `l` along +x: how deep inside it one is, below 0 outside. */
double Leaf(double x, double y, double l, double w) {
  if (x < 0 || x > l) return -1;
  const double t = x / l, half = w * std::pow(std::sin(kPi * std::pow(t, .8)), .9) * (1 + .10 * std::cos(t * 30));
  return half - std::abs(y);
}
} // namespace

Image Damask() {
  // silk with a large pattern in the weave: two stems that cross, with leaves, and between them an open flower in the shape
  // of a window. What shines and what does not is all there is of it, so that it takes the colour it is given
  const int S = Px(1024);
  constexpr double w = kDamaskRepeat / 2, h = kDamaskRepeat / 2;
  // one figure, x from its middle, y 0..h: how much of it shines, or -1 where the ground is
  const auto Woven = [](double x, double y) {
    const double m = std::abs(x);
    double on = -1;
    // the frame of stems: an ogive that closes above and below
    const double ogive = w / 2 * (.5 - .5 * std::cos(2 * kPi * y / h)), off = std::abs(m - ogive) / std::sqrt(1 + std::pow(w / 2 * kPi / h * std::sin(2 * kPi * y / h), 2));
    if (off < .011) on = off > .0045 && off < .0065 ? 0 : 1;
    // leaves on it, inwards and outwards
    for (int k = 0; k < 7; ++k) {
      const double ly = h * (.10 + .80 * k / 6.0), lx = w / 2 * (.5 - .5 * std::cos(2 * kPi * ly / h));
      for (int side = -1; side <= 1; side += 2) {
        const double a = (side > 0 ? -.55 : kPi + .55) + (k - 3) * .10 * side, dx = m - lx, dy = y - ly, c = std::cos(a), s = std::sin(a);
        const double in = Leaf(dx * c + dy * s, -dx * s + dy * c, .070 + .012 * (k % 2), .017);
        if (in > 0) on = in > .0065 && in < .0085 ? .2 : 1;
      }
    }
    // the flower: petals round four panes
    const double cy = y - h / 2, far = std::hypot(x, cy), way = std::atan2(cy, m);
    const double petal = .116 * (.70 + .30 * std::abs(std::cos(4 * way)));
    if (far < petal && far > .052) on = std::abs(std::sin(4 * way)) < .10 || petal - far < .006 ? .15 : 1;
    if (std::max(m, std::abs(cy)) < .040) on = m < .004 || std::abs(cy) < .004 || std::max(m, std::abs(cy)) > .034 ? 1 : .30;
    // a bud where the ogives meet
    const double by = std::min(y, h - y), bud = std::hypot(x * 1.5, by);
    if (bud < .036) on = bud > .020 && bud < .026 ? 0 : 1;
    return on;
  };
  return Make(S, S, false, [&](int px, int py, double& r, double& g, double& b) {
    const double u = static_cast<double>(px) / S, v = static_cast<double>(py) / S, x0 = (px + .5) / S * kDamaskRepeat, y0 = (py + .5) / S * kDamaskRepeat;
    // the figures stand in rows, every other one half a height lower; stems and leaves reach over into the next row
    const int row = static_cast<int>(x0 / w);
    const double x = x0 - row * w - w / 2;
    const auto At = [&](int q) { const double y = y0 + (q & 1 ? h / 2 : 0); return Woven(x0 - q * w - w / 2, y - std::floor(y / h) * h); };
    double on = At(row);
    if (on < 0) on = std::max(0.0, At(x < 0 ? row - 1 : row + 1));
    // threads: the ground is ribbed across, the pattern along
    const double thread = .5 + .5 * std::sin(2 * kPi * (on > .5 ? u : v) * 210);
    double k = .745 + .165 * on + .050 * (thread - .5);
    k *= 1 + .10 * (Streak(u, v, 170, 5, 1201) - .5) + .07 * (Streak(v, u, 170, 5, 1202) - .5) + .07 * (Fbm(u, v, 3, 5, 1203) - .5) + .05 * Grain(u, v, S, 1204);
    r = 252 * k; g = 249 * k; b = 243 * k;
    Lay(.14 * on + .06 * thread + .5 * (Fbm(u, v, 3, 3, 1205) - .5) + .04 * Grain(u, v, S, 1204), .64 - .20 * on);
  });
}

Image Oil() {
  // paint that has been brushed on and has dried: ridges of bristles, laid this way and that, over a coarse weave; and the
  // finest cracks. Nearly white: what is painted comes with the mesh
  const int S = Px(1024);
  return Make(S, S, false, [&](int px, int py, double& r, double& g, double& b) {
    const double u = static_cast<double>(px) / S, v = static_cast<double>(py) / S;
    double best = -1, ridge = .5;
    // strokes over each other: of all that cover a place the uppermost counts
    const int n = 13;
    for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i) {
      const int ci = ((static_cast<int>(std::floor(u * n)) + i) % n + n) % n, cj = ((static_cast<int>(std::floor(v * n)) + j) % n + n) % n;
      for (int q = 0; q < 3; ++q) {
        double dx = u - (ci + Hash2(ci * 3 + q, cj, 1211)) / n, dy = v - (cj + Hash2(ci * 3 + q, cj, 1212)) / n;
        dx -= std::floor(dx + .5); dy -= std::floor(dy + .5);
        const double a = 2.2 * (Hash2(ci * 3 + q, cj, 1213) - .5) + .5, c = std::cos(a), s = std::sin(a), along = dx * c + dy * s, across = -dx * s + dy * c + 1.6 * along * along * (Hash2(ci, cj * 3 + q, 1214) - .5) * 4;
        const double half = .020 + .012 * Hash2(ci * 3 + q, cj, 1215), high = Hash2(ci * 3 + q, cj, 1216);
        if (std::abs(along) > .062 || std::abs(across) > half || high < best) continue;
        best = high;
        const int hair = static_cast<int>(std::floor(across * 620));
        ridge = .5 + .5 * std::sin(across * 2 * kPi * 310 + 5 * Hash2(hair / 3, ci * 7 + q, 1217)) * (.4 + .6 * Hash2(hair, cj * 5 + q, 1218)) + .35 * Smooth(half - .004, half, std::abs(across));
      }
    }
    const double weave = std::sin(2 * kPi * u * 190) * std::sin(2 * kPi * v * 190);
    double k = .905 + .070 * (ridge - .5) + .014 * weave + .035 * (best - .5);
    const double crack = std::abs(Fbm(u, v, 22, 3, 1219) - .5);
    k *= 1 - .10 * (1 - Smooth(.0, .006, crack)) * Smooth(.50, .62, Fbm(u, v, 5, 3, 1220));
    k *= 1 + .025 * Grain(u, v, S, 1221);
    r = 246 * k; g = 244 * k; b = 239 * k;
    Lay(.42 * ridge + .10 * weave + .20 * best - .14 * (1 - Smooth(.0, .006, crack)) * Smooth(.50, .62, Fbm(u, v, 5, 3, 1220)), .34 + .12 * (1 - ridge));
  });
}

Sound MuseumLoop() {
  // warm air in rooms behind rooms; a clock that nobody hears, two doors away; wood that settles
  const int rate = 24000;
  Whiten w{12101}, z{12102};
  Band low, mid;
  std::vector<double> v = Bed(rate, 16, [&](double t, size_t) {
    const double q = w(), p = z(), s = 2 * kPi * t / 16;
    return .50 * low(q, 118, .30, rate) * (.8 + .2 * std::sin(s)) + .13 * mid(p, 420 + 40 * std::sin(2 * s + .5), .45, rate) * (.7 + .3 * std::sin(3 * s)) + .012 * std::sin(2 * kPi * 100 * t);
  });
  for (int k = 0; k < 16; ++k) { // a second hand
    const size_t from = static_cast<size_t>((k + .11) * rate);
    const double hz = k % 2 ? 1840 : 1610;
    for (size_t j = 0; j < static_cast<size_t>(.05 * rate); ++j) { const double t = static_cast<double>(j) / rate; v[(from + j) % v.size()] += .016 * std::sin(2 * kPi * hz * t) * std::exp(-t * 130); }
  }
  for (int k = 0; k < 4; ++k) { // boards
    const size_t from = static_cast<size_t>((1.7 + 3.9 * k + 1.2 * Hash2(k, 0, 12103)) * rate);
    const double hz = 260 + 240 * Hash2(k, 1, 12103), loud = .020 + .02 * Hash2(k, 2, 12103);
    for (size_t j = 0; j < static_cast<size_t>(.16 * rate); ++j) { const double t = static_cast<double>(j) / rate; v[(from + j) % v.size()] += loud * (std::sin(2 * kPi * hz * t) + .5 * std::sin(2 * kPi * hz * 1.52 * t)) * std::exp(-t * 34) * std::min(1.0, t / .002); }
  }
  Far(v, rate, .48, .55);
  return Looped(v, rate, .40, .58);
}

Sound PictureTake() {
  // two hooks let go, a wire that hums
  const int rate = 24000;
  std::vector<double> v(static_cast<size_t>(rate * 11 / 10), 0.0);
  Knock(v, rate, .0, .20, 940, .012, .25, 12201);
  Knock(v, rate, .07, .16, 1120, .012, .25, 12202);
  Knock(v, rate, .16, .34, 205, .035, .8, 12203);
  Whiten w{12204};
  Band cloth;
  for (size_t i = 0; i < v.size(); ++i) { const double t = static_cast<double>(i) / rate; v[i] += .30 * cloth(w(), 1100, .6, rate) * Smooth(.08, .16, t) * std::exp(-std::max(0.0, t - .16) * 9) + .035 * std::sin(2 * kPi * 311 * t) * std::min(1.0, t / .01) * std::exp(-t * 5); }
  return InHall(v, rate, .22, .50 / Peak(v));
}
Sound PictureHang() {
  // it comes to rest against the wall, and once more
  const int rate = 24000;
  std::vector<double> v(static_cast<size_t>(rate * 12 / 10), 0.0);
  Knock(v, rate, .10, .18, 1010, .012, .25, 12301);
  Knock(v, rate, .30, .42, 172, .04, 1.0, 12302);
  Knock(v, rate, .41, .20, 188, .03, .8, 12303);
  Knock(v, rate, .47, .09, 214, .03, .6, 12304);
  Whiten w{12305};
  Band cloth;
  for (size_t i = 0; i < v.size(); ++i) { const double t = static_cast<double>(i) / rate; v[i] += .20 * cloth(w(), 1300, .6, rate) * std::min(1.0, t / .05) * std::exp(-t * 7); }
  return InHall(v, rate, .24, .54 / Peak(v));
}
Sound PaintThrough() {
  // canvas gives like cloth and closes again; for a moment one hears nothing else
  const int rate = 24000;
  std::vector<double> v(static_cast<size_t>(rate * 15 / 10), 0.0);
  Whiten w{12401}, z{12402};
  Band low, high;
  for (size_t i = 0; i < v.size(); ++i) {
    const double t = static_cast<double>(i) / rate, near = std::exp(-std::pow((t - .15) / .14, 2)), after = std::exp(-std::pow((t - .50) / .20, 2));
    v[i] = 1.0 * low(w(), 210 + 240 * near, .5, rate) * near + .34 * high(z(), 1500 - 700 * t, .7, rate) * (near * .8 + after * .5) + .10 * std::sin(2 * kPi * (74 - 14 * t) * t) * Smooth(0, .2, t) * std::exp(-t * 2.6);
  }
  return InHall(v, rate, .30, .52 / Peak(v));
}
Sound CanvasPaint() {
  // long strokes and short ones, dabbed on in a hurry, and then it is quiet again
  const int rate = 24000;
  std::vector<double> v(static_cast<size_t>(rate * 52 / 10), 0.0);
  Whiten w{12501};
  Band hair, body;
  double from[14], l[14];
  double at = .15;
  for (int k = 0; k < 14; ++k) { from[k] = at; l[k] = k % 5 == 2 ? .52 : .14 + .16 * Hash2(k, 0, 12502); at += l[k] + .05 + .12 * Hash2(k, 1, 12502); }
  for (size_t i = 0; i < v.size(); ++i) {
    const double t = static_cast<double>(i) / rate, q = w();
    double on = 0, push = 0;
    for (int k = 0; k < 14; ++k) { const double s = (t - from[k]) / l[k]; if (s > 0 && s < 1) { on = std::sin(kPi * std::sqrt(s)) * (.6 + .4 * Hash2(k, 2, 12502)); push = 500 * Hash2(k, 3, 12502); } }
    v[i] = on * (.8 * hair(q, 2100 + push, .7, rate) + .5 * body(q, 520, .6, rate));
  }
  return InHall(v, rate, .34, .46 / Peak(v));
}
Sound FarShift() {
  // a long way off, room after room, something heavy is moved a hand's breadth
  const int rate = 24000;
  std::vector<double> v(static_cast<size_t>(rate * 56 / 10), 0.0);
  Whiten w{12601};
  Band low;
  for (size_t i = 0; i < v.size(); ++i) {
    const double t = static_cast<double>(i) / rate, on = Smooth(.3, 1.0, t) * (1 - Smooth(3.2, 4.8, t));
    v[i] = on * (.9 * low(w(), 84, .35, rate) * (.7 + .3 * std::sin(2 * kPi * 3.1 * t)) + .10 * std::sin(2 * kPi * (41 + 3 * std::sin(t)) * t));
  }
  for (int k = 0; k < 11; ++k) Knock(v, rate, .4 + .34 * k + .1 * Hash2(k, 0, 12602), .20 / (1 + .22 * k), 120 + 50 * Hash2(k, 1, 12602), .05, .9, static_cast<uint32_t>(12610 + k));
  return InHall(v, rate, .46, .56 / Peak(v));
}
Sound BoardCreak() {
  // one board that everybody steps on
  const int rate = 24000;
  std::vector<double> v(static_cast<size_t>(rate * 7 / 10), 0.0);
  double p = 0;
  for (size_t i = 0; i < v.size(); ++i) {
    const double t = static_cast<double>(i) / rate, on = Smooth(-.02, .02, t) * (1 - Smooth(.24, .42, t)), hz = 62 + 34 * Smooth(.0, .3, t) + 9 * std::sin(2 * kPi * 7 * t); // it slips and sticks
    p += hz / rate;
    const double tick = p - std::floor(p);
    v[i] = on * std::exp(-tick * 9) * (std::sin(2 * kPi * 540 * tick / hz) + .6 * std::sin(2 * kPi * 1330 * tick / hz));
  }
  double low = 0; // every slip pushes the same way: without this the whole creak would lie off the middle
  for (double& x : v) { low += (x - low) * 2 * kPi * 40 / rate; x -= low; }
  return InHall(v, rate, .20, .42 / Peak(v));
}

} // namespace yrart
