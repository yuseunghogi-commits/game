#include "YRPlants.h"

#include <algorithm>

namespace yr {
namespace mesh {
namespace parts {

namespace {

constexpr V3 kUp{0, 1, 0};

V3 By(V3 a, double k) { return {a.x * k, a.y * k, a.z * k}; }
V3 Between(V3 a, V3 b, double t) { return Add(a, Sub(b, a), t); }
double Long(V3 a) { return std::sqrt(Dot(a, a)); }
/** What of `a` is square to `d`, 1 long. */
V3 Square(V3 a, V3 d) {
  const V3 q = Add(a, d, -Dot(a, d));
  if (Dot(q, q) > 1e-6) return Norm(q);
  V3 p, s;
  Across(d, p, s);
  return p;
}
V3 Turn(V3 a, V3 axis, double t) { const double c = std::cos(t), s = std::sin(t); return Add(Add(By(a, c), Cross(axis, a), s), axis, Dot(axis, a) * (1 - c)); }
V3 Anywhere(Rng& r) {
  const double y = r.Range(-1, 1), a = r.Range(0, 2 * kPi), s = std::sqrt(std::max(0.0, 1 - y * y));
  return {s * std::cos(a), y, s * std::sin(a)};
}

/** A corner of something cut out: `u`, `v` on its sheet, and what varies over many metres by where it stands. */
void Put(Writer& w, V3 at, V3 n, double u, double v) {
  w.Push(at, n, u * w.repeat, v * w.repeat);
  float* wide = &w.b.uv1[w.b.uv1.size() - 2];
  wide[0] = static_cast<float>((at.x + .6 * at.y) / kMacroRepeat);
  wide[1] = static_cast<float>((at.z - .8 * at.y) / kMacroRepeat);
}

/** A way that has been laid out: where one is at a share of it, and which way it goes there. */
struct Way {
  std::vector<V3> at;
  std::vector<double> r;
  V3 At(double t) const { const double k = std::min(.99999, std::max(0.0, t)) * static_cast<double>(at.size() - 1); const size_t i = static_cast<size_t>(k); return Between(at[i], at[i + 1], k - static_cast<double>(i)); }
  V3 Dir(double t) const { const size_t i = static_cast<size_t>(std::min(.99999, std::max(0.0, t)) * static_cast<double>(at.size() - 1)); return Norm(Sub(at[i + 1], at[i])); }
  double R(double t) const { const double k = std::min(.99999, std::max(0.0, t)) * static_cast<double>(at.size() - 1); const size_t i = static_cast<size_t>(k); return r[i] + (r[i + 1] - r[i]) * (k - static_cast<double>(i)); }
};
/** From a to b in a bow that leaves along `from` and arrives along `to`, not quite straight anywhere. */
Way Bow(Rng& r, V3 a, V3 b, V3 from, V3 to, int steps, double wander, double r0, double r1) {
  Way w;
  const double l = Long(Sub(b, a));
  const V3 p = Add(a, from, l * .36), q = Add(b, to, -l * .32);
  for (int k = 0; k <= steps; ++k) {
    const double t = static_cast<double>(k) / steps, s = 1 - t;
    V3 at = Add(Add(Add(By(a, s * s * s), p, 3 * s * s * t), q, 3 * s * t * t), b, t * t * t);
    if (k && k < steps) { const V3 off = Anywhere(r); at = Add(at, off, wander * l); }
    w.at.push_back(at);
    w.r.push_back((r0 + (r1 - r0) * std::pow(t, .85)) * (k ? 1 : 1.22)); // thicker where it comes out of what bears it
  }
  return w;
}

/** The round thing sprays belong to, for the light on them and for how dark it is inside. */
struct Crown {
  V3 mid;
  double wide, tall; // m, to each side
  V3 Out(V3 q) const { const V3 d = Sub(q, mid); return Norm({d.x / wide, d.y / tall + .22, d.z / wide}); }
  double Deep(V3 q) const { const V3 d = Sub(q, mid); return std::min(1.15, Long({d.x / wide, d.y / tall, d.z / wide})); } // 0 in its middle, 1 at its skin
};

} // namespace

Tint Toned(Tint t, double k) { const auto c = [&](float v) { return static_cast<float>(std::min(1.0, v * k)); }; return {c(t.r), c(t.g), c(t.b)}; }
Foliate OfCrown(int cell) { return {Surface::Crown, cell, kCrownCols, kCrownRows}; }
Foliate OfFoliage(int cell) { return {Surface::Foliage, cell, kLeafCols, kLeafRows}; }

void Stem(Piece& p, Tint t, const std::vector<V3>& way, const std::vector<double>& r, int sides, double roots, double phase) {
  const size_t n = way.size(), round = static_cast<size_t>(sides);
  if (n < 2) return;
  Writer w = W(p, Surface::Bark);
  Paint(w, t);
  // the bark goes round a whole number of times, so that it closes, and is as much finer along as it is across
  const double most = roots > 0 && n > 5 ? r[5] : r[0], times = std::max(1.0, std::round(2 * kPi * most / w.repeat)), fine = times * w.repeat / (2 * kPi * most);
  std::vector<V3> at(n * round), axis(n);
  std::vector<double> gone{0};
  V3 a, b;
  for (size_t k = 0; k < n; ++k) {
    if (k) gone.push_back(gone.back() + Long(Sub(way[k], way[k - 1])));
    const V3 in = Norm(Sub(way[k], way[k ? k - 1 : 0])), on = Norm(Sub(way[std::min(n - 1, k + 1)], way[k])), d = Norm(Add(in, on));
    if (k) { a = Square(a, d); b = Cross(a, d); } else Across(d, a, b);
    axis[k] = d;
    const double low = roots * std::exp(-gone[k] / .13);
    for (size_t s = 0; s < round; ++s) {
      const double turn = 2 * kPi * static_cast<double>(s) / sides, lobe = .5 + .5 * std::sin(5 * turn + phase) * std::cos(2 * turn + phase * 1.7);
      const double own = r[k] * (1 + low * lobe) * (1 + .05 * std::sin(3 * turn + phase + 1.3 * gone[k]) * (sides > 9)); // no trunk is quite round
      at[k * round + s] = Add(Add(way[k], a, own * std::cos(turn)), b, own * std::sin(turn));
    }
  }
  for (size_t k = 0; k < n; ++k)
    for (size_t s = 0; s <= round; ++s) {
      const V3 q = at[k * round + s % round], along = Sub(at[std::min(n - 1, k + 1) * round + s % round], at[(k ? k - 1 : 0) * round + s % round]);
      const V3 across = Sub(at[k * round + (s + 1) % round], at[k * round + (s + round - 1) % round]);
      V3 out = Norm(Cross(along, across));
      if (Dot(out, Sub(q, way[k])) < 0) out = By(out, -1);
      w.Push(q, out, gone[k] * fine, static_cast<double>(s) / sides * times * w.repeat, static_cast<float>(roots > 0 ? 1 - .40 * std::exp(-gone[k] / .22) : 1));
    }
  w.Net(round + 1, n);
}

void Spray(Piece& p, const Foliate& of, V3 foot, V3 way, V3 face, double size, double hang, Tint t, V3 from, Faces faces) {
  Writer w = W(p, of.s);
  Paint(w, t);
  way = Norm(way);
  const V3 n0 = Square(face, way), s = By(Cross(way, n0), size / 2), way1 = Norm(Add(way, kUp, -hang)), n1 = Norm(Cross(s, way1));
  const int parts = hang > .01 ? 2 : 1;
  const V3 mid = Add(foot, way, size / 2), at[3] = {foot, parts == 2 ? mid : Add(foot, way, size), Add(mid, way1, size / 2)}, n[3] = {n0, Norm(Add(n0, n1)), n1};
  const double u0 = (of.cell % of.cols + .01) / of.cols, u1 = (of.cell % of.cols + .99) / of.cols;
  const auto V = [&](int k) { return (of.cell / of.cols + .99 - .98 * k / parts) / of.rows; };
  for (double e : {1.0, -1.0}) {
    if (e < 0 && faces == Faces::One) break;
    for (int k = 0; k < parts; ++k) {
      const V3 own = By(k ? n1 : n0, e), belongs = Add(from, own, -std::min(0.0, Dot(from, own)));
      const auto Lit = [&](int j) { return Norm(Add(By(n[j], .7 * e), belongs)); };
      const V3 q[4] = {Sub(at[k], s), Add(at[k], s), Add(at[k + 1], s), Sub(at[k + 1], s)};
      Put(w, q[0], Lit(k), u0, V(k)); Put(w, q[1], Lit(k), u1, V(k)); Put(w, q[2], Lit(k + 1), u1, V(k + 1)); Put(w, q[3], Lit(k + 1), u0, V(k + 1));
      w.Close(q[0], q[1], q[2], own);
    }
  }
}

void Frond(Piece& p, V3 foot, V3 way, V3 up, const Blade& q, Tint t, Faces faces) {
  constexpr int kParts = 6;
  constexpr double kFoot = .985, kTip = .020; // where on the sheet it starts and ends
  Writer w = W(p, Surface::Foliage);
  Paint(w, t);
  // how much of its cell one of its kind takes across
  const double share = q.cell >= kFrondSword ? .34 : q.cell >= kFrondFern ? .88 : q.cell >= kFrondPalm && q.cell <= kFrondPalmDead ? .98 : .76;
  const double half = share * .25 * q.l / (kFoot - kTip), mu = (q.cell % kFrondCols + .5) / kFrondCols, du = share * .5 / kFrondCols, row = q.cell / kFrondCols;
  V3 at[kParts + 1], n[kParts + 1], side[kParts + 1], d = Norm(way), m = Square(up, d);
  V3 here = foot;
  for (int k = 0; k <= kParts; ++k) {
    at[k] = here; n[k] = m; side[k] = Cross(d, m);
    here = Add(here, d, q.l / kParts);
    d = Norm(Add(d, kUp, -q.hang * 2 * (k + 1) / (kParts * (kParts + 1.0)))); // more and more towards its tip
    m = Turn(Square(m, d), d, q.twist / kParts);
  }
  const auto V = [&](int k) { return (row + kFoot - (kFoot - kTip) * k / kParts) / kFrondRows; };
  const double cf = std::cos(q.fold), sf = std::sin(q.fold);
  for (double e : {1.0, -1.0}) {
    if (e < 0 && faces == Faces::One) break;
    for (double h : {-1.0, 1.0})
      for (int k = 0; k < kParts; ++k) {
        const auto Edge = [&](int j) { return Add(Add(at[j], side[j], h * half * cf), n[j], half * sf); };
        const auto Out = [&](int j) { return By(Add(By(n[j], cf), side[j], -h * sf), e); };
        const V3 c[4] = {at[k], Edge(k), Edge(k + 1), at[k + 1]};
        const double u = mu + h * du;
        Put(w, c[0], Out(k), mu, V(k)); Put(w, c[1], Out(k), u, V(k)); Put(w, c[2], Out(k + 1), u, V(k + 1)); Put(w, c[3], Out(k + 1), mu, V(k + 1));
        w.Close(c[0], c[1], c[2], Norm(Add(Out(k), Out(k + 1))));
      }
  }
}

// ------------------------------------------------------------------ out of doors
namespace {

/** The trunk, from under the ground to its thin top. `straight`: it does not wander. */
Way Trunk(Piece& p, const Base& b, const Growing& g, Rng& r, double top, double thin, bool straight, double small) {
  Way w;
  std::vector<double> ys;
  for (double y : {-.05, .03, .10, .20, .36, .62, 1.0, 1.5}) ys.push_back(y * small);
  for (double y = ys.back() + .075 * g.high; y < top - .04 * g.high; y += .075 * g.high) ys.push_back(y);
  ys.push_back(top);
  const double lx = straight ? 0 : r.Range(-.05, .05), lz = straight ? 0 : r.Range(-.05, .05), wander = straight ? .001 : .009;
  double x = 0, z = 0, last = 0;
  for (double y : ys) {
    const double much = wander * g.high * std::min(1.0, (y - last) / (.075 * g.high)) * (y < 1.6 * small ? .5 : 1), dx = r.Range(-1, 1) * much, dz = r.Range(-1, 1) * much; // no more than its height allows: it stands over its foot
    if (y > .5 * small) { x += dx; z += dz; }
    last = std::max(0.0, y);
    const double t = std::max(0.0, y / top), up = std::max(0.0, y - 1.2 * small);
    w.at.push_back(b.At(lx * up + x, y, lz * up + z));
    w.r.push_back(g.thick * (1 + .30 * std::exp(-(y + .05) / (.13 * small)) + .10 * std::exp(-(y + .05) / (.6 * small))) * (1 - (1 - thin) * std::pow(t, 1.12)));
  }
  const double phase = r.Range(0, 6);
  Stem(p, g.bark, w.at, w.r, g.thick > .08 ? 18 : 9, straight ? .25 : .55, phase);
  return w;
}
/** Its share of the way at which the trunk is at a height. */
double Reached(const Way& w, double y) {
  for (size_t k = 1; k < w.at.size(); ++k) if (w.at[k].y >= y) return (static_cast<double>(k - 1) + (y - w.at[k - 1].y) / std::max(1e-9, w.at[k].y - w.at[k - 1].y)) / static_cast<double>(w.at.size() - 1);
  return 1;
}

/** A fir: whorl upon whorl of limbs that hang below and rise above, each with its twigs hanging down to both sides of it. */
void Fir(Piece& p, const Base& b, const Growing& g, Rng& r, Faces faces) {
  const double H = g.high, low = g.low * H, top = H * .97;
  const Way trunk = Trunk(p, b, g, r, top, .06, true, 1);
  const double from = r.Range(0, 6);
  int whorl = 0;
  for (double y = low; y < top - .05; ++whorl) {
    const double t = (y - low) / (top - low);
    const int n = 5 + (r.Chance(.5) && t < .8);
    for (int k = 0; k < n; ++k) {
      const double a = from + 2.39996 * whorl + 2 * kPi * k / n + r.Range(-.16, .16), l = g.wide * H * std::pow(1 - t, .80) * r.Range(.80, 1.10) + .14;
      const double rise = -.24 + .85 * std::pow(t, 1.5), lift = r.Range(-.06, .06);
      const double h = y + r.Range(-.05, .05);
      const V3 out = b.Dir(std::cos(a), 0, std::sin(a)), dir = Norm(Add(out, kUp, rise + lift)), foot = trunk.At(Reached(trunk, b.o.y + h));
      const V3 tip = Add(Add(foot, dir, l), kUp, .05 * l);
      Stem(p, g.bark, {foot, Add(Add(foot, dir, l * .5), kUp, -.04 * l), tip}, {.007 + .011 * l, .004 + .006 * l, .003}, 4);
      const V3 up = Square(kUp, dir), side = Cross(dir, up), lit = Norm(Add(out, kUp, .45));
      const Tint tone = Toned(g.leaf, (.74 + .30 * t) * r.Range(.90, 1.10));
      for (double e : {-1.0, 1.0}) {
        const double roll = e * r.Range(.34, .58);
        Spray(p, OfCrown(kCrownFir), Add(foot, dir, .06 * l), dir, Turn(up, dir, roll), l * 1.02, .20, tone, lit, faces);
        if (l < .45) continue;
        const double at = r.Range(.26, .44), part = r.Range(.50, .66) * l, tilt = e * r.Range(.10, .50);
        Spray(p, OfCrown(kCrownFir), Between(foot, tip, at), Norm(Add(By(dir, .72), side, e * .68)), Turn(up, dir, tilt), part, .30, Toned(tone, .90), lit, faces);
      }
    }
    y += (.36 - .16 * t) * r.Range(.88, 1.12);
  }
  const V3 end = trunk.at.back();
  for (int k = 0; k < 3; ++k) { const double a = from + kPi * k / 3; Spray(p, OfCrown(kCrownFir), Add(end, kUp, -.22), kUp, b.Dir(std::cos(a), 0, std::sin(a)), .55, 0, g.leaf, kUp, faces); }
}

} // namespace

void Tree(Piece& p, const Base& b, const Growing& g, Faces faces) {
  using Kind = Growing::Kind;
  Rng r(g.look * 2654435761u + 77u);
  if (g.kind == Kind::Fir) { Fir(p, b, g, r, faces); return; }
  const bool bare = g.kind == Kind::Bare, maple = g.kind == Kind::Maple, fig = g.kind == Kind::Fig;
  const double H = g.high, low = g.low * H, tall = H - low, R = g.wide * H, top = H * (fig ? .78 : .84), small = fig ? .22 : 1;
  const Way trunk = Trunk(p, b, g, r, top, bare ? .10 : .13, false, small);
  const V3 lean = Sub(trunk.at.back(), b.At(0, top, 0));
  const auto Middle = [&](double y) { return Add(b.At(0, y, 0), lean, y / top); };
  const Crown crown{Middle(low + tall * .46), R, tall * .56};
  const double belly = maple ? .42 : fig ? .50 : .58; // where it is widest
  const auto Skin = [&](double t) { const double k = t < belly ? (belly - t) / belly : (t - belly) / (1 - belly); return std::sqrt(std::max(.02, 1 - k * k * (t < belly ? .78 : 1))); };

  const Foliate full = bare ? OfCrown(kCrownTwigs) : fig ? OfFoliage(kLeafTwig) : OfCrown(maple ? kCrownMaple : kCrownFull), thin = bare ? OfCrown(kCrownTwigs) : fig ? OfFoliage(kLeafTwig) : OfCrown(maple ? kCrownMaple : kCrownSparse);
  const double leaf = bare ? .95 : fig ? .40 : maple ? .84 : .74, hang = bare ? 0 : maple ? .26 : .40;
  /** Leaves at a place of a twig, growing along `d`. */
  const auto Leaves = [&](V3 at, V3 d, double size, Tint t) {
    const V3 any = Anywhere(r), out = crown.Out(at);
    const V3 face = Norm(Add(Add(By(kUp, .80), out, .40), any, .55));
    const double deep = crown.Deep(at), k = (bare ? .9 : .60 + .42 * std::min(1.0, deep * deep)) * r.Range(.90, 1.10), sway = hang * r.Range(.5, 1.4);
    Spray(p, r.Chance(.16) ? thin : full, at, d, face, size, sway, Toned(t, k), out, faces);
  };

  const int limbs = fig ? 7 : bare ? 11 : static_cast<int>(std::lround(12 * std::pow(H / 9, .4)));
  const double first = r.Range(0, 6);
  for (int i = 0; i < limbs; ++i) {
    const double share = (i + .5) / limbs, a = first + 2.39996 * i + r.Range(-.25, .25), y0 = low * .97 + (top * .93 - low) * .88 * std::pow(share, 1.15), e = .13 + .84 * std::pow(share, .88);
    const double reach = Skin(e) * R * r.Range(.82, 1.0) - (bare ? .3 : fig ? .12 : .35);
    const V3 out = b.Dir(std::cos(a), 0, std::sin(a)), foot = trunk.At(Reached(trunk, b.o.y + y0)), end = Add(Middle(low + tall * e), out, std::max(.2 * R, reach));
    const double l = Long(Sub(end, foot)), thick = std::min(.58 * trunk.R(Reached(trunk, b.o.y + y0)), fig ? .004 + .006 * l : .012 + .017 * l);
    const Way limb = Bow(r, foot, end, Norm(Add(out, kUp, maple ? .62 : 1.0)), Norm(Add(out, kUp, maple ? .28 : -.06)), 7, .020, thick, fig ? .002 : .007);
    Stem(p, g.bark, limb.at, limb.r, fig ? 5 : 8);
    const Tint tone = Toned(g.leaf, r.Range(.90, 1.10));
    // twigs left and right of it in turn, longer near its foot
    const int twigs = static_cast<int>(std::lround(fig ? 4 : 3.4 + 1.25 * l));
    double hand = r.Chance(.5) ? 1 : -1;
    for (int j = 0; j < twigs; ++j, hand = -hand) {
      const double t = .24 + .70 * (j + .5) / twigs, roll = r.Range(-.55, .55), l2 = (l * (.48 - .25 * t) + (fig ? .06 : .22)) * r.Range(.80, 1.15);
      const V3 d = limb.Dir(t), side = Square(Cross(d, kUp), d), up = Cross(side, d);
      const V3 way = Norm(Add(Add(Add(By(d, .60), side, .80 * hand * std::cos(roll)), up, .75 * std::sin(roll)), kUp, .14)), at = limb.At(t);
      const V3 till = Add(Add(at, way, l2), kUp, (maple ? .06 : -.05) * l2);
      const Way twig = Bow(r, at, till, way, Norm(Add(way, kUp, maple ? .25 : -.20)), 3, .025, std::min(limb.R(t) * .66, fig ? .003 : .006 + .009 * l2), fig ? .0014 : .0036);
      Stem(p, g.bark, twig.at, twig.r, fig ? 4 : 5);
      const int sprays = fig ? 4 : bare ? 4 : 5;
      for (int k = 0; k < sprays; ++k) {
        const double s = .30 + .70 * (k + 1) / sprays, size = leaf * (1.08 - .20 * s) * r.Range(.86, 1.14), turn = r.Range(-.4, .4);
        const V3 q = twig.At(s), f = twig.Dir(s), left = Square(Cross(f, kUp), f);
        const V3 go = k + 1 == sprays ? f : Norm(Add(Add(By(f, .72), left, (k & 1 ? 1 : -1) * .70), kUp, .10 + .5 * turn));
        if (bare && k + 1 < sprays) { const V3 far = Add(q, go, .5 * l2); Stem(p, g.bark, {q, Add(Between(q, far, .5), kUp, .02), far}, {.0048, .0036, .0022}, 4); Leaves(Between(q, far, .55), go, size * .8, tone); }
        else Leaves(q, go, size, tone);
      }
    }
    for (int k = 0; k < (fig ? 2 : 4); ++k) { // and some on itself
      const double t = fig ? .7 + .3 * k : .58 + .14 * k, turn = r.Range(0, 2 * kPi);
      const V3 d = limb.Dir(t);
      Leaves(limb.At(t), k == (fig ? 1 : 3) ? d : Norm(Add(By(d, .70), Turn(Square(kUp, d), d, turn), .70)), leaf * r.Range(.80, 1.05), tone);
    }
  }
  const V3 tip = trunk.at.back();
  for (int k = 0; k < (fig ? 5 : 11); ++k) { // its top
    const double a = first + 2.39996 * k, wide = r.Range(.10, 1.0), y = -r.Range(0, .10) * H;
    Leaves(Add(tip, kUp, k < 2 ? 0 : y), Norm(Add(By(kUp, 1.0), b.Dir(std::cos(a), 0, std::sin(a)), wide)), leaf * r.Range(.85, 1.1), g.leaf);
  }
}

void Hedgerow(Piece& p, const Base& b, double l, double high, double thick, Tint t, uint32_t look) {
  Rng r(look * 2654435761u + 171u);
  const auto Lump = [](double u, double v, double cell, uint32_t salt) {
    u /= cell; v /= cell;
    const double i = std::floor(u), j = std::floor(v), a = (u - i) * (u - i) * (3 - 2 * (u - i)), c = (v - j) * (v - j) * (3 - 2 * (v - j));
    const double p0 = Hash01(i, j, salt), q0 = Hash01(i + 1, j, salt), p1 = Hash01(i, j + 1, salt), q1 = Hash01(i + 1, j + 1, salt);
    return (p0 + (q0 - p0) * a) * (1 - c) + (p1 + (q1 - p1) * a) * c;
  };
  // across it: up one side, round the edge, over the top, down the other side
  struct Point { double z, y, nz, ny, gone; };
  std::vector<Point> way;
  const double half = thick / 2 - .06, slope = thick > 1 ? .02 : .05, round = .10;
  const auto Reach = [&](double y) { return half - slope * y / high; };
  const int up = std::max(2, static_cast<int>(std::lround((high - round) / .16))), over = std::max(1, static_cast<int>(std::lround(2 * (half - slope - round) / .16)));
  for (int k = 0; k <= up; ++k) { const double y = -.03 + (high - round + .03) * k / up; way.push_back({-Reach(y), y, -1, slope / high, 0}); }
  for (int k = 1; k < 4; ++k) { const double a = kPi / 2 * k / 4; way.push_back({-Reach(high) + round - round * std::cos(a), high - round + round * std::sin(a), -std::cos(a), std::sin(a), 0}); }
  for (int k = 0; k <= over; ++k) way.push_back({(Reach(high) - round) * (2.0 * k / over - 1), high, 0, 1, 0});
  for (size_t k = way.size() - static_cast<size_t>(over) - 1; k-- > 0;) { Point q = way[k]; q.z = -q.z; q.nz = -q.nz; way.push_back(q); }
  for (size_t k = 1; k < way.size(); ++k) way[k].gone = way[k - 1].gone + std::hypot(way[k].z - way[k - 1].z, way[k].y - way[k - 1].y);
  const int along = std::max(1, static_cast<int>(std::lround(l / .17)));
  const size_t rows = way.size(), wide = static_cast<size_t>(along) + 1;
  std::vector<V3> at(wide * rows);
  for (size_t j = 0; j < rows; ++j) for (size_t i = 0; i < wide; ++i) {
    const double x = l * static_cast<double>(i) / along, u = b.off + x, v = way[j].gone, out = .075 * (Lump(u, v, .62, 21) - .5) + .055 * (Lump(u, v, .23, 22) - .5);
    at[j * wide + i] = b.At(x, way[j].y + way[j].ny * out, way[j].z + way[j].nz * out);
  }
  const auto At = [&](size_t i, size_t j) { return at[j * wide + i]; };
  const auto Out = [&](size_t i, size_t j) {
    const V3 dx = Sub(At(std::min(wide - 1, i + 1), j), At(i ? i - 1 : 0, j)), dy = Sub(At(i, std::min(rows - 1, j + 1)), At(i, j ? j - 1 : 0)), n = Norm(Cross(dx, dy)), own = b.Dir(0, way[j].ny, way[j].nz);
    return Dot(n, own) < 0 ? By(n, -1) : n;
  };
  const auto Dark = [&](double y) { return static_cast<float>(.42 + .58 * std::min(1.0, std::max(0.0, y) / (.75 * high))); };
  Writer w = W(p, Surface::Hedge);
  Paint(w, t, .66);
  for (size_t j = 0; j < rows; ++j) for (size_t i = 0; i < wide; ++i) w.Push(At(i, j), Out(i, j), b.off + l * static_cast<double>(i) / along, -way[j].gone, Dark(way[j].y));
  w.Net(wide, rows);
  for (size_t e : {size_t{0}, wide - 1}) { // its ends: from each point of one side straight across to the other, and from there up to its uneven top
    const V3 n = b.Dir(e ? 1 : -1, 0, 0);
    const auto Put = [&](V3 q, size_t k, double z) { w.Push(q, n, z, -way[k].y, Dark(way[k].y)); };
    const size_t side = static_cast<size_t>(up) + 1, last = rows - side;
    for (size_t j = 0; j < side; ++j) for (size_t k : {j, rows - 1 - j}) Put(At(e, k), k, way[k].z);
    w.Net(2, side);
    const V3 from = At(e, side - 1), chord = Sub(At(e, last), from);
    double gone = 0;
    for (size_t j = side - 1; j <= last; ++j) {
      gone = std::max(gone, std::min(1.0, Dot(Sub(At(e, j), from), chord) / Dot(chord, chord)));
      Put(Add(from, chord, gone), side - 1, way[side - 1].z * (1 - 2 * gone));
      Put(At(e, j), j, way[j].z);
    }
    w.Net(2, last - side + 2);
  }
  // shoots all over it, more of them where it gets light: up along its sides, a little away from them, and out of its top
  const auto Shoot = [&](V3 at0, V3 n, double y, bool top) {
    const double luck = r(), size = r.Range(.32, .50), k = r.Range(.84, 1.16);
    const V3 any = Anywhere(r);
    if (luck > .50 + .50 * std::min(1.0, y / (.5 * high))) return;
    const bool lone = r.Chance(top ? .34 : .12);
    const V3 go = top ? Add(Add(kUp, n, .35), any, .42) : Add(Add(By(n, r.Range(.24, .62)), kUp, .85), any, .50);
    Spray(p, OfCrown(lone ? kCrownSparse : kCrownFull), Add(at0, n, -.05), Norm(go), Norm(Add(top ? any : n, top ? n : any, .32)), size * (top && lone ? 1.15 : 1), lone ? 0 : .22, Toned(t, k * Dark(y)), n, top ? Faces::Both : Faces::One);
  };
  constexpr double kApart = .25;
  const double total = way.back().gone;
  for (double x = r.Range(0, kApart); x < l; x += kApart) for (double v = .10; v < total - .10; v += kApart) {
    const double dx = r.Range(-.11, .11), dv = r.Range(-.11, .11);
    const size_t q = static_cast<size_t>(std::lower_bound(way.begin(), way.end() - 1, v + dv, [](const Point& one, double d) { return one.gone < d; }) - way.begin());
    Shoot(b.At(std::min(l - .04, std::max(.04, x + dx)), std::max(0.0, way[q].y - (way[q].ny > .5 ? 0 : .12)), way[q].z), b.Dir(0, way[q].ny, way[q].nz), way[q].y, way[q].ny > .5);
  }
  for (double e : {-1.0, 1.0}) for (double y = .05; y < high; y += kApart) for (double z = -half; z <= half; z += kApart) { // and its ends
    const double dy = r.Range(-.08, .08), dz = r.Range(-.08, .08), side = std::min(1.0, std::max(-1.0, 1.25 * (z + dz) / half));
    Shoot(b.At(e < 0 ? .01 : l - .01, std::max(0.0, y + dy - .10), std::min(half, std::max(-half, z + dz))), Norm(Add(b.Dir(e, 0, 0), b.Dir(0, 0, side), .6)), y, y > high - .15);
  }
}

void Shrub(Piece& p, const Base& b, double w, double d, double h, Tint t, uint32_t look) {
  Rng r(look * 2654435761u + 91u);
  const double q = std::min(w, d);
  Writer c = W(p, Surface::Hedge);
  Paint(c, t, .55);
  Lathe(c, b, {{q * .16, 0}, {q * .29, h * .22}, {q * .28, h * .50}, {q * .15, h * .70}, {0, h * .76}}, 9);
  const Crown crown{b.At(0, h * .42, 0), q * .50, h * .58};
  const double from = r.Range(0, 6);
  const int stems = 13;
  for (int i = 0; i < stems; ++i) {
    const double a = from + 2.39996 * i, out = std::sqrt((i + .5) / stems), rise = r.Range(.86, 1.06) * h * (1 - .42 * out * out), wob = r.Range(-.2, .2);
    const V3 foot = b.At(.12 * w * out * std::cos(a), -.02, .12 * d * out * std::sin(a)), tip = b.At(.40 * w * out * std::cos(a + wob), rise * .80, .40 * d * out * std::sin(a + wob));
    const Way stem = Bow(r, foot, tip, Norm(Add(Sub(tip, foot), kUp, .5)), Norm(Add(Sub(tip, foot), kUp, .1)), 4, .03, .010, .004);
    Stem(p, {.42f, .36f, .28f}, stem.at, stem.r, 5);
    for (int k = 0; k < 6; ++k) {
      const double s = .28 + .72 * (k + 1) / 6, turn = r.Range(0, 2 * kPi), size = r.Range(.36, .50) * std::min(1.1, h);
      const V3 f = stem.Dir(s), at = stem.At(s), aside = Turn(Square(kUp, f), f, turn), belongs = crown.Out(at), any = Anywhere(r);
      const V3 go = k == 5 ? f : Norm(Add(Add(By(f, .45), aside, .60), belongs, .55));
      const double deep = crown.Deep(at);
      const bool thin = r.Chance(.2);
      const double tone = r.Range(.9, 1.1);
      Spray(p, OfCrown(thin ? kCrownSparse : kCrownFull), at, go, Norm(Add(Add(By(belongs, .8), kUp, .5), any, .5)), size, .25, Toned(t, (.66 + .36 * std::min(1.0, deep * deep)) * tone), belongs);
    }
  }
}

void Tuft(Piece& p, const Foliate& of, V3 at, double high, int n, double lean, Tint t, Rng& r, Faces faces) {
  const double from = r.Range(0, 6);
  for (int k = 0; k < n; ++k) {
    const double a = from + 2 * kPi * k / n + r.Range(-.3, .3), tip = lean * r.Range(.3, 1.2), size = high * r.Range(.78, 1.10), out = .10 * high * r.Range(.2, 1.0);
    const V3 o{std::cos(a), 0, std::sin(a)};
    Spray(p, of, {at.x + o.x * out, at.y - .01, at.z + o.z * out}, Norm(Add(By(kUp, std::cos(tip)), o, std::sin(tip))), o, size, .25 + tip * .5, Toned(t, r.Range(.86, 1.12)), Norm(Add(By(kUp, .9), o, .4)), faces);
  }
}

void Climbing(Piece& p, const Base& b, double half, double high, Tint t, uint32_t look, const std::function<bool(double, double)>& may) {
  Rng r(look * 2654435761u + 151u);
  const Foliate of = OfCrown(kCrownIvy);
  const double lean = r.Range(-.35, .35), wave = r.Range(0, 6);
  /** How far it has got to each side at a height: more below, and in tongues. */
  const auto Reach = [&](double y) { const double k = y / high; return half * (.42 + .58 * std::pow(std::max(0.0, 1 - k), .55)) * (.80 + .20 * std::sin(wave + 7 * k)); };
  const auto Middle = [&](double y) { return lean * half * std::sin(1.6 * y / high) * 1.2; };
  /** How high it has got there: nowhere as high as next to it. */
  const auto Top = [&](double x) { return high * (.80 + .13 * std::sin(wave + 2.3 * x) + .07 * std::sin(2 * wave + 5.1 * x)); };
  // its stems, against the wall
  for (int k = 0; k < 4; ++k) {
    const double x0 = r.Range(-.16, .16) * half, to = r.Range(-.8, .8), up = Top(x0 + to * half * .3) * r.Range(.70, .98);
    std::vector<V3> way;
    std::vector<double> thick;
    double last = x0;
    for (int i = 0; i <= 14; ++i) {
      const double s = i / 14.0, y = up * s, wander = r.Range(-.03, .03), mid = Middle(y);
      double x = x0 + mid + to * Reach(y) * s + wander;
      // where it may not go it keeps to its own side, and where there is no way left it ends
      for (int n = 0; n < 12 && !may(x, y); ++n) x += (last - x) * .25;
      if (i && !may(x, y)) x = last;
      if (i && !may(x, y)) break;
      last = x;
      way.push_back(b.At(x, y - .02, .012));
      thick.push_back(.016 * (1 - .75 * s));
    }
    if (way.size() > 2) Stem(p, {.42f, .36f, .28f}, way, thick, 5);
  }
  // its leaves, row above row, each hanging over the one below
  constexpr double kStep = .21;
  for (double y = .12; y < high; y += kStep) {
    const double reach = Reach(y), from = r.Range(0, .25);
    for (double x = -reach + from; x < reach; x += .27) {
      const double dx = r.Range(-.05, .05), dy = r.Range(-.05, .05), size = r.Range(.44, .62), turn = r.Range(-.34, .34), off = r.Range(.045, .075), luck = r(), k = r.Range(.86, 1.12);
      const double at = x + dx + Middle(y);
      if (luck < .10 + .25 * std::abs(x) / reach || y > Top(x) || !may(at, y + dy)) continue;
      const Base q = b.On(at, y + dy, off).Roll(turn);
      // out at its lower edge, close to the wall at its upper one
      Spray(p, of, q.At(0, -size / 2, .020), Add(q.y, q.z, -.09), q.z, size, 0, Toned(t, k * (.80 + .20 * off / .075)), Norm(Add(q.z, kUp, .35)), Faces::One);
    }
  }
  // at its rim young shoots feel their way on over the wall: `turn` from straight up, to the right. Their picture hangs from its upper edge
  const Foliate shoot = OfFoliage(kLeafIvy);
  const auto Shoot = [&](double x, double y) {
    const double middle = Middle(y), side = std::clamp((x - middle) / Reach(y), -1.0, 1.0), turn = side * 1.35 + r.Range(-.45, .45), size = r.Range(.32, .58), out = r.Range(.030, .044), k = r.Range(1.0, 1.3), luck = r();
    const V3 g = b.Dir(std::sin(turn), std::cos(turn), 0);
    const double gx = std::sin(turn) * size, gy = std::cos(turn) * size;
    if (luck < .30) return;
    for (double e : {-.5, 0.0, .5}) for (double f : {0.0, .5, .95}) if (!may(x + gx * f + gy * e, y + gy * f - gx * e) || y + gy * f - gx * e < .10) return;
    Spray(p, shoot, b.At(x + gx, y + gy, out), By(g, -1), b.z, size, 0, Toned(t, k), Norm(Add(b.z, kUp, .35)), Faces::One);
  };
  for (double y = .30; y < high; y += .27) for (const double side : {-1.0, 1.0}) { const double x = side * (Reach(y) - .16); if (y < Top(x) - .1) Shoot(Middle(y) + x, y); }
  for (double x = -half; x < half; x += .27) { const double y = Top(x) - .14; if (std::abs(x) < Reach(y)) Shoot(Middle(y) + x, y); }
}

void Fallen(Piece& p, V3 at, double half, double turn, Tint t) {
  Writer w = W(p, Surface::Foliage);
  Paint(w, t);
  const double c = std::cos(turn) * half, s = std::sin(turn) * half;
  Cell(w, at, {c, 0, s}, {-s, 0, c}, kUp, kLeafFallen, kLeafCols, kLeafRows, .98, .98);
}

void Drift(Piece& p, V3 at, double half, double high, double turn, Tint t) {
  constexpr int n = 6;
  Writer w = W(p, Surface::Foliage);
  Paint(w, t);
  const double c = std::cos(turn), s = std::sin(turn);
  const auto High = [&](double u, double v) { const double q = std::max(0.0, 1 - 1.15 * (u * u + v * v)); return high * q * q; };
  for (int j = 0; j <= n; ++j) for (int i = 0; i <= n; ++i) {
    const double u = -1 + 2.0 * i / n, v = -1 + 2.0 * j / n, e = .05, du = (High(u + e, v) - High(u - e, v)) / (2 * e * half), dv = (High(u, v + e) - High(u, v - e)) / (2 * e * half);
    const V3 q{at.x + half * (u * c - v * s), at.y + High(u, v), at.z + half * (u * s + v * c)}, m = Norm({-(du * c - dv * s), 1, -(du * s + dv * c)});
    Put(w, q, m, (kLeafHeap % kLeafCols + .5 + .49 * u) / kLeafCols, (kLeafHeap / kLeafCols + .5 + .49 * v) / kLeafRows);
  }
  w.Net(n + 1, n + 1);
}

bool Leaffall::Rise(V3& at, double r) {
  unsigned taken = 0;
  for (const Lain& o : lain_) if (std::hypot(o.x - at.x, o.z - at.z) < o.r + r) taken |= 1u << o.level;
  int level = 0;
  while (level < 9 && (taken >> level & 1u)) ++level;
  if (level >= 9) return false;
  lain_.push_back({at.x, at.z, r, level});
  at.y += seat_ + .0014 * level;
  return true;
}

// ------------------------------------------------------------------ indoors
void HousePlant(Piece& p, V3 at, double high, Potted kind, Health health, Tint t, uint32_t look, Faces faces) {
  Rng r(look * 2654435761u + 113u);
  const bool dead = health == Health::Dead, tired = health == Health::Tired, wild = health == Health::Wild;
  const double from = r.Range(0, 6), many = wild ? 1.35 : tired ? .75 : dead ? .55 : 1, limp = dead ? 1.0 : tired ? .35 : 0;
  Writer green = W(p, Surface::Gloss);
  const Tint stalk = dead ? Tint{.26f, .19f, .11f} : Tint{.17f, .22f, .08f};
  const auto Out = [&](double a, double lean) { return V3{std::sin(lean) * std::cos(a), std::cos(lean), std::sin(lean) * std::sin(a)}; };
  /** The side of it that is up, for something that leans out this way. */
  const auto Over = [&](V3 d, double a) { return Square(Add(By(kUp, 1), V3{std::cos(a), 0, std::sin(a)}, -.35), d); };
  const auto Tone = [&] { return Toned(t, r.Range(.84, 1.12)); };
  switch (kind) {
    case Potted::Broad: { // stalks from the earth, the older ones further out, a blade on each
      const int n = static_cast<int>(std::lround(17 * many));
      for (int k = 0; k < n; ++k) {
        const double share = (k + .5) / n, a = from + 2.39996 * k + r.Range(-.2, .2), lean = (.10 + .62 * share) * r.Range(.8, 1.15) + .35 * limp, up = high * (.62 - .26 * share) * r.Range(.85, 1.1), l = high * r.Range(.42, .56) * (1 - .18 * share);
        const V3 foot = Add(at, V3{std::cos(a), 0, std::sin(a)}, .012 + .035 * share * high), d0 = Out(a, lean * .45), d1 = Out(a, lean + .22), knee = Add(foot, d0, up * .55), top = Add(knee, d1, up * .45);
        Paint(green, stalk, r.Range(.85, 1.15));
        Winding(green, {foot, Between(Between(foot, knee, .5), knee, .4), knee, Between(knee, top, .6), top}, {.0065, .0058, .0052, .0046, .0040}, 6);
        const double old = r(), sag = r.Range(.7, 1.3) + 1.1 * limp, fold = r.Range(.12, .38) + .5 * limp, twist = r.Range(-.5, .5);
        const int cell = dead ? kFrondBroadDead : tired && old < .5 ? kFrondBroad + 2 : old < .12 ? kFrondBroadToo : old < .45 ? kFrondBroad + 1 : kFrondBroad;
        Frond(p, Add(top, d1, -.01), d1, Over(d1, a), {cell, l, sag, fold, twist}, Tone(), faces);
      }
      break;
    }
    case Potted::Palm: {
      const int n = static_cast<int>(std::lround(13 * many));
      for (int k = 0; k < n; ++k) {
        const double share = (k + .5) / n, a = from + 2.39996 * k + r.Range(-.2, .2), lean = (.06 + .56 * share) * r.Range(.8, 1.2) + .30 * limp, l = high * r.Range(.98, 1.22) * (1 - .22 * share);
        const V3 d = Out(a, lean), foot = Add(at, V3{std::cos(a), 0, std::sin(a)}, .02 + .03 * share);
        const double old = r(), sag = r.Range(.95, 1.45) + .9 * limp, fold = r.Range(.10, .30), twist = r.Range(-.5, .5);
        Frond(p, foot, d, Over(d, a), {dead || (tired && old < .3) ? kFrondPalmDead : old < .4 ? kFrondPalm + 1 : kFrondPalm, l, sag, fold, twist}, Tone(), faces);
      }
      break;
    }
    case Potted::Fern: {
      const int n = static_cast<int>(std::lround(30 * many));
      for (int k = 0; k < n; ++k) {
        const double share = (k + .5) / n, a = from + 2.39996 * k + r.Range(-.25, .25), lean = (.10 + 1.02 * share) * r.Range(.85, 1.15) + .30 * limp, l = high * r.Range(.88, 1.14) * (1 - .16 * share);
        const V3 d = Out(a, lean), foot = Add(at, V3{std::cos(a), 0, std::sin(a)}, .015 + .02 * share);
        const double old = r(), sag = r.Range(.8, 1.3) + .8 * limp, fold = r.Range(-.05, .15), twist = r.Range(-.4, .4);
        Frond(p, foot, d, Over(d, a), {dead ? kFrondFernDead : old < (tired ? .5 : .10) ? kFrondFern + 2 : old < .55 ? kFrondFern + 1 : kFrondFern, l, sag, fold, twist}, Tone(), faces);
      }
      break;
    }
    case Potted::Sword: { // it lives on nearly nothing: hardly ever dead
      const int n = static_cast<int>(std::lround(11 * many));
      const int cell = kFrondSword + (look >> 3 & 1);
      for (int k = 0; k < n; ++k) {
        const double share = (k + .5) / n, a = from + 2.39996 * k, lean = (.03 + .24 * share) * r.Range(.6, 1.4) + .4 * limp, l = high * r.Range(.62, 1.05), off = .015 + .055 * std::sqrt(share);
        const V3 o{std::cos(a), 0, std::sin(a)}, d = Out(a, lean);
        const double sag = r.Range(.0, .10) + .5 * limp, fold = r.Range(.20, .45), twist = r.Range(-.9, .9), turn = r.Range(-.8, .8);
        Frond(p, Add(Add(at, o, off), kUp, -.01), d, Turn(Over(d, a), d, turn), {cell, l, sag, fold, twist}, Tone(), faces);
      }
      break;
    }
    case Potted::Strap: { // canes, each with its rosette
      const int canes = wild ? 4 : 3;
      for (int c = 0; c < canes; ++c) {
        const double a0 = from + 2 * kPi * c / canes, up = high * (c == 0 ? .66 : c == 1 ? .42 : c == 2 ? .20 : .52), lx = r.Range(-.03, .03), lz = r.Range(-.03, .03);
        const V3 foot = Add(at, V3{std::cos(a0), 0, std::sin(a0)}, .05), top = Add(Add(foot, kUp, up), V3{lx, 0, lz});
        Stem(p, {.62f, .54f, .42f}, {Add(foot, kUp, -.02), Add(Between(foot, top, .4), V3{lz, 0, lx}, .3), top}, {.019, .0175, .017}, 9);
        const int n = static_cast<int>(std::lround(24 * many));
        for (int k = 0; k < n; ++k) {
          const double share = (k + .5) / n, a = a0 + 2.39996 * k, lean = (.05 + 1.25 * share) * r.Range(.9, 1.1) + .3 * limp, l = high * r.Range(.30, .40) + .10;
          const V3 d = Out(a, lean);
          const double old = r(), sag = r.Range(.8, 1.4) + .8 * limp, fold = r.Range(.10, .30), twist = r.Range(-.4, .4);
          Frond(p, Add(top, kUp, -.05 * share), d, Over(d, a), {dead ? kFrondBroadDead : old < .75 ? kFrondStrap + 1 : kFrondStrap, l * (dead ? .7 : 1), sag, fold, twist}, Tone(), faces);
        }
      }
      break;
    }
    case Potted::Fig: {
      Base b = Standing(at.x, at.z, from);
      b.o.y = at.y;
      Growing g;
      g.kind = Growing::Kind::Fig;
      g.high = high * 1.1; g.thick = .007 + .008 * high; g.low = .34; g.wide = .34; g.bark = {.78f, .70f, .58f}; g.leaf = t; g.look = look;
      if (!dead) { Tree(p, b, g, faces); break; }
      // nothing left of it but wood, and what has not dropped yet
      Stem(p, g.bark, {b.At(0, -.02, 0), b.At(.02, high * .3, .01), b.At(-.01, high * .7, .02)}, {g.thick, g.thick * .8, g.thick * .5}, 7);
      for (int k = 0; k < 9; ++k) { const double a = from + 2.39996 * k, y = high * r.Range(.30, .68), lean = r.Range(.35, .95); Spray(p, OfFoliage(kLeafDeadTwig), b.At(0, y, .01), Out(a, lean), {std::cos(a), .6, std::sin(a)}, high * r.Range(.42, .62), .1, Toned(t, 1), Out(a, .9), faces); }
      break;
    }
  }
}

void Hanging(Piece& p, V3 top, V3 along, V3 out, double half, double down, bool free, Tint t, uint32_t look, Faces faces) {
  Rng r(look * 2654435761u + 131u);
  constexpr int kParts = 5;
  const V3 lit = Norm(Add(By(out, .8), kUp, .5));
  const double u0 = (kLeafIvy % kLeafCols + .01) / kLeafCols, u1 = (kLeafIvy % kLeafCols + .99) / kLeafCols;
  const auto V = [&](double s) { return (kLeafIvy / kLeafCols + .01 + .98 * s) / kLeafRows; };
  down = std::min(down, half * 3);
  const int n = std::max(1, static_cast<int>(std::lround(2 * half / (1.05 * down))));
  const double step = 2 * half / n;
  for (int layer = 0; layer < 2; ++layer) // one before the other, neither quite straight
    for (int i = 0; i < n + (layer && n > 1 ? -1 : 0); ++i) {
      const double wide = step / 2 * (layer ? r.Range(.80, .96) : 1.06), l = down * (layer ? r.Range(.55, .80) : r.Range(.82, 1.0)), nudge = r.Range(-.12, .12) * step, x = -half + step * (i + .5 + (layer && n > 1 ? .5 : 0)) + (layer ? nudge : 0);
      const double off = .012 + .045 * layer + .004 * (i % 2), belly = r.Range(.03, .07), wave = r.Range(0, 6), mirror = r.Chance(.5) ? -1 : 1, tone = r.Range(.92, 1.08);
      Writer w = W(p, Surface::Foliage);
      Paint(w, Toned(t, tone * (layer ? 1 : .80)));
      V3 at[kParts + 1];
      for (int k = 0; k <= kParts; ++k) { const double s = static_cast<double>(k) / kParts, z = off + belly * std::sin(kPi * std::min(1.0, s * 1.6)) * (free ? .6 : 1) + .018 * std::sin(wave + 4 * s) * s; at[k] = Add(Add(Add(top, along, x + .03 * std::sin(wave + 3 * s) * s), kUp, .02 - l * s), out, z); }
      for (double e : {1.0, -1.0}) {
        if (e < 0 && (!free || faces == Faces::One)) break;
        for (int k = 0; k < kParts; ++k) {
          const V3 d = Norm(Sub(at[k + 1], at[k])), own = By(Square(out, d), e), m = Norm(Add(By(own, .8), Add(lit, own, -std::min(0.0, Dot(lit, own))))), h = By(along, wide * mirror);
          const V3 q[4] = {Sub(at[k], h), Add(at[k], h), Add(at[k + 1], h), Sub(at[k + 1], h)};
          const double v0 = V(static_cast<double>(k) / kParts), v1 = V((k + 1.0) / kParts);
          Put(w, q[0], m, u0, v0); Put(w, q[1], m, u1, v0); Put(w, q[2], m, u1, v1); Put(w, q[3], m, u0, v1);
          w.Close(q[0], q[1], q[2], own);
        }
      }
    }
}

} // namespace parts
} // namespace mesh
} // namespace yr
