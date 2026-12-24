#include "YRCloth.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace yr {
namespace mesh {
namespace parts {
namespace {

double Ease(double a, double b, double x) { const double t = std::min(1.0, std::max(0.0, (x - a) / (b - a))); return t * t * (3 - 2 * t); }

/** A surface over lines `us` and `vs`, smooth all over: `at` gives its place in b, `shade` how light it is, `uv` its texture (m).
    The way out is that of dv x du, or the other one; at a corner it is the mean of the meshes round it, so that it never
    points into one of them however steep the folds are. */
template <class A, class K, class T> void Drawn(Writer& w, const Base& b, const std::vector<double>& us, const std::vector<double>& vs, A at, K shade, T uv, bool other = false) {
  const size_t n = us.size(), m = vs.size();
  std::vector<V3> q(n * m), out(n * m, V3{0, 0, 0});
  for (size_t j = 0; j < m; ++j) for (size_t i = 0; i < n; ++i) q[j * n + i] = at(us[i], vs[j]);
  for (size_t j = 0; j + 1 < m; ++j) for (size_t i = 0; i + 1 < n; ++i) {
    const size_t k = j * n + i;
    const V3 c = Cross(Sub(q[k + n + 1], q[k]), Sub(q[k + 1], q[k + n]));
    const double size = std::sqrt(Dot(c, c));
    if (size < 1e-10) continue;
    for (size_t to : {k, k + 1, k + n, k + n + 1}) out[to] = Add(out[to], c, (other ? -1 : 1) / size); // each says as much as the next, large or small
  }
  // where it closes on itself or runs together
  const auto Meet = [&](size_t a, size_t c) {
    const V3 d = Sub(q[a], q[c]);
    return Dot(d, d) < 1e-14;
  };
  for (size_t j = 1; j + 1 < m; ++j) if (Meet(j * n, j * n + n - 1)) out[j * n] = out[j * n + n - 1] = Add(out[j * n], out[j * n + n - 1]);
  for (size_t j : {size_t{0}, m - 1}) {
    const std::vector<V3> own(out.begin() + static_cast<std::ptrdiff_t>(j * n), out.begin() + static_cast<std::ptrdiff_t>(j * n + n));
    for (size_t i = 0; i < n; ++i) for (size_t k = 0; k < n; ++k) if (k != i && Meet(j * n + i, j * n + k)) out[j * n + i] = Add(out[j * n + i], own[k]);
  }
  for (size_t j = 0; j < m; ++j) for (size_t i = 0; i < n; ++i) {
    const V3 p = q[j * n + i], c = Dot(out[j * n + i], out[j * n + i]) > 1e-24 ? Norm(out[j * n + i]) : V3{0, 1, 0};
    const plan::P2 t = uv(us[i], vs[j]);
    w.Push(b.At(p.x, p.y, p.z), b.Dir(c.x, c.y, c.z), t.x, t.z, static_cast<float>(shade(us[i], vs[j])));
  }
  w.Net(n, m, true);
}

/** The front of a garment: u from -1 to 1 across it, v from 0 to 1 down it. */
struct Fall {
  struct Cut { double v, half, deep; };
  std::array<Cut, 5> cuts{};
  double l = 1, back = 0, open = 9, waves = 3, phase = 0, other = 0, top = .003, foot = .014;
  double Of(double v, double Cut::*what) const {
    if (v <= cuts.front().v) return cuts.front().*what;
    for (size_t k = 0; k + 1 < cuts.size(); ++k) if (v < cuts[k + 1].v) return cuts[k].*what + (cuts[k + 1].*what - cuts[k].*what) * Ease(cuts[k].v, cuts[k + 1].v, v);
    return cuts.back().*what;
  }
  double Half(double v) const { return Of(v, &Cut::half); }
  double Fold(double u, double v) const { 
    const double a = std::sin(phase + waves * 3.1 * u + .5 * v), b = std::sin(other + waves * 5.3 * u - .9 * v);
    return .70 * (a > 0 ? a * (1.25 - .25 * a) : a * (.75 - .25 * a)) + .30 * b; // round where it comes forward, narrow where it falls back
  }
  V3 At(double u, double v) const {
    const double q = std::min(1.0, u * u), round = std::pow(std::max(0.0, 1 - q * q * std::abs(u)), .5), a = (top + (foot - top) * v) * (1 - q * q);
    const double over = open < 2 ? .008 * Ease(open - .03, open + .015, u) * (1 - q) : 0; // one side lies on the other
    return {u * Half(v), -v * l - .012 * std::sin(2.1 * u + phase) * v * v, back + (Of(v, &Cut::deep) - back) * round + a * Fold(u, v) + over};
  }
  double Shade(double u, double v) const {
    const double q = u * u, dip = open < 2 ? .34 * std::exp(-std::pow((u - open + .012) / .022, 2)) : 0; // in the shade of what lies over it
    return std::max(.3, (.84 + .16 * Fold(u, v) * std::min(1.0, .3 + v)) * (1 - .34 * q * q * q) * (1 - dip));
  }
};

/** Something sewn onto the front: four corners (x, y) from the top left round, laid over it `lift` high, with an edge. */
void Sewn(Writer& w, const Base& b, const Fall& f, const plan::P2 (&c)[4], int across, int down, double lift, double k) {
  const auto At = [&](double u, double v, double up) {
    const plan::P2 q = (c[0] * (1 - u) + c[1] * u) * (1 - v) + (c[3] * (1 - u) + c[2] * u) * v;
    const double y = std::min(1.0, std::max(0.0, -q.z / f.l));
    V3 a = f.At(std::min(.98, std::max(-.98, q.x / f.Half(y))), y);
    a.z += up;
    return a;
  };
  std::vector<double> us, vs;
  for (int i = 0; i <= across; ++i) us.push_back(static_cast<double>(i) / across);
  for (int i = 0; i <= down; ++i) vs.push_back(static_cast<double>(i) / down);
  Drawn(w, b, us, vs, [&](double u, double v) { return At(u, v, lift); }, [&](double, double v) { return k * (.94 + .06 * (1 - v)); }, [&](double u, double v) { const V3 q = At(u, v, 0); return plan::P2{q.x, -q.y}; }, c[1].x < c[0].x);
  const auto Edge = [&](double u0, double v0, double u1, double v1) {
    const V3 a = At(u0, v0, 0), e = At(u1, v1, 0), a1 = At(u0, v0, lift), e1 = At(u1, v1, lift), way = Sub(e, a);
    if (Dot(way, way) < 1e-8) return;
    const V3 mid = At(.5, .5, 0), at{(a.x + e.x) / 2, (a.y + e.y) / 2, 0};
    V3 n = Norm({way.y, -way.x, 0});
    if (n.x * (at.x - mid.x) + n.y * (at.y - mid.y) < 0) n = {-n.x, -n.y, 0};
    const double s = std::sqrt(Dot(way, way));
    const float dark = static_cast<float>(k * .55);
    Face(w, {b.At(a.x, a.y, a.z), b.At(e.x, e.y, e.z), b.At(e1.x, e1.y, e1.z), b.At(a1.x, a1.y, a1.z)}, b.Dir(n.x, n.y, 0), {0, 0, s, 0, s, lift, 0, lift}, {dark, dark, dark, dark});
  };
  for (int i = 0; i < across; ++i) { Edge(us[static_cast<size_t>(i)], 1, us[static_cast<size_t>(i) + 1], 1); Edge(us[static_cast<size_t>(i)], 0, us[static_cast<size_t>(i) + 1], 0); }
  for (int i = 0; i < down; ++i) for (double u : {0.0, 1.0}) Edge(u, vs[static_cast<size_t>(i)], u, vs[static_cast<size_t>(i) + 1]);
}

void Button(Writer& w, const Base& b, const Fall& f, double x, double y, double size) {
  const double v = -y / f.l, u = x / f.Half(v);
  const V3 at = f.At(u, v);
  Base q = b.On(at.x, at.y, at.z);
  q = q.Tip(kPi / 2); // y out of it
  Lathe(w, q, {{size, -.001}, {size, .0026}, {size * .7, .0036}, {0, .0026}}, 8);
}

} // namespace

void Sleeve(Writer& w, const Base& b, V3 from, V3 to, double wide, double deep, double bend, Rng& r, int sides) {
  const double turn = r.Range(0, 6), creases = std::floor(r.Range(2, 4)), high = std::abs(from.y - to.y); // whole ones: it closes on itself
  const auto At = [&](double a, double t) {
    const double s = std::sin(a), c = std::cos(a), elbow = std::exp(-std::pow((t - .52) / .16, 2));
    const double head = std::sqrt(std::min(1.0, std::max(0.0, t) / .15 + .02)), narrow = (1 - .22 * t) * head, puff = 1 + .10 * elbow * std::sin(18 * t + turn + 1.2 * s) + .045 * std::sin(creases * a + turn + 2.4 * t) * std::min(1.0, 3 * t);
    const V3 mid{from.x + (to.x - from.x) * t - (from.x > 0 ? 1 : -1) * wide * .62 * (1 - head), from.y + (to.y - from.y) * t, from.z + (to.z - from.z) * t + bend * std::sin(kPi * std::min(1.0, t * 1.05)) * .5};
    return V3{mid.x + s * wide * narrow * puff, mid.y, mid.z + c * deep * narrow * puff};
  };
  std::vector<double> us, vs{0, .03, .08, .15, .36, .46, .56, .68, 1};
  for (int k = 0; k <= sides; ++k) us.push_back(2 * kPi * k / sides);
  if (high < .3) vs = {0, .03, .08, .15, .5, 1};
  Drawn(w, b, us, vs, At, [&](double a, double t) { return .80 + .16 * std::cos(a) - .10 * std::exp(-std::pow((t - .5) / .1, 2)) * std::max(0.0, std::sin(18 * t + turn)); },
        [&](double a, double t) { return plan::P2{a * (wide + deep) / 2, t * high}; });
  // into the cuff, or what there is to see of it
  V3 mid{0, 0, 0};
  for (int k = 0; k < sides; ++k) { const V3 q = At(us[static_cast<size_t>(k)], 1); mid = Add(mid, q, 1.0 / sides); }
  for (int row = 0; row < 2; ++row) for (double u : us) { const V3 q = row ? mid : At(u, 1); w.Push(b.At(q.x, q.y + .006, q.z), b.Dir(0, -1, 0), q.x, q.z, .24f); }
  w.Net(us.size(), 2);
}

void Hangs(Piece& p, const Base& b, Worn what, double l, double size, double back, Tint t, Rng& r) {
  Writer c = W(p, Surface::Cloth), g = W(p, Surface::Gloss);
  Paint(c, t);
  const double s = size;
  const bool loop = what == Worn::Coat || what == Worn::Jacket;
  Fall f;
  f.l = l;
  f.back = back;
  f.phase = r.Range(0, 6.2);
  f.other = r.Range(0, 6.2);
  const double shoulder = .075 * s / l;
  if (loop) { // its shoulders have slipped down: it hangs from one place
    f.waves = r.Range(2.0, 2.8);
    f.top = .006;
    f.foot = what == Worn::Coat ? .030 : .020;
    f.cuts = {{{0, .052 * s, .030}, {.05 * s / l, .072 * s, .046}, {.16 * s / l, .142 * s, .064}, {.40 * s / l, .168 * s, .080}, {1, (what == Worn::Coat ? .205 : .180) * s, .088}}};
    f.open = r.Range(-.16, .02);
  } else if (what == Worn::Dress) {
    f.waves = r.Range(3.2, 4.2);
    f.foot = .032;
    f.cuts = {{{0, .070 * s, .016}, {.4 * shoulder, .110 * s, .022}, {shoulder, .172 * s, .032}, {.36, .128 * s, .040}, {1, .265 * s, .070}}};
  } else {
    f.waves = r.Range(1.8, 2.8);
    f.foot = .018;
    f.cuts = {{{0, .070 * s, .016}, {.4 * shoulder, .115 * s, .022}, {shoulder, .186 * s, .034}, {.42, .192 * s, .050}, {1, .200 * s, .054}}};
    if (what == Worn::Shirt) f.open = 0;
  }
  std::vector<double> us, vs;
  const int across = l * s <= .5 ? 12 : what == Worn::Dress ? 28 : loop ? 20 : 16; // enough of them for its folds
  for (int i = 0; i <= across; ++i) us.push_back(std::sin(kPi / 2 * (-1 + 2.0 * i / across)));
  if (f.open < 2) { // a line on either side of its opening
    us.erase(std::remove_if(us.begin(), us.end(), [&](double u) { return std::abs(u - f.open) < .07 && std::abs(u) < .99; }), us.end());
    for (double e : {-.05, -.012, .02}) us.push_back(f.open + e);
    std::sort(us.begin(), us.end());
  }
  if (loop) vs = {0, .05 * s / l, .10 * s / l, .17 * s / l, .28 * s / l, .45 * s / l, .64, .82, 1};
  else vs = {0, .4 * shoulder, shoulder, shoulder * 1.5, .30, .46, .64, .82, 1};
  vs.erase(std::unique(vs.begin(), vs.end(), [](double a, double e) { return e - a < .02; }), vs.end());
  vs.back() = 1;
  Drawn(c, b, us, vs, [&](double u, double v) { return f.At(u, v); }, [&](double u, double v) { return f.Shade(u, v); }, [&](double u, double v) { return plan::P2{u * f.Half(v) * 1.08, v * l}; });
  for (size_t i = 0; i + 1 < us.size(); ++i) for (int foot = 0; foot < 2; ++foot) { // up into it, and down into its collar
    const double v = foot, u0 = us[i], u1 = us[i + 1], in = foot ? .010 : -.012;
    const V3 a = f.At(u0, v), e = f.At(u1, v);
    if (a.z < back + 1e-6 && e.z < back + 1e-6) continue;
    const float k = foot ? .22f : .34f;
    Face(c, {b.At(a.x, a.y + in, std::max(back, a.z - .002)), b.At(e.x, e.y + in, std::max(back, e.z - .002)), b.At(e.x, e.y + in, back), b.At(a.x, a.y + in, back)}, b.Dir(0, foot ? -1 : 1, 0), {a.x, a.z, e.x, e.z, e.x, back, a.x, back}, {k, k, k * .6f, k * .6f});
  }
  // sleeves
  const bool shortened = what == Worn::Top || what == Worn::Dress;
  const double arm = shortened ? .20 * s : std::min(l * .92, .60 * s), y0 = loop ? -.10 * s : -shoulder * l * .72;
  for (double e : {-1.0, 1.0}) {
    if (what == Worn::Dress && f.phase > 3) break; // it has none
    const double at = loop ? .118 * s : .160 * s, out = loop ? r.Range(.176, .196) * s : r.Range(.205, .235) * s;
    Sleeve(c, b, {e * at, y0, back + .028 + .008 * s}, {e * out, y0 - arm, back + .034 + .012 * s}, (shortened ? .066 : .054) * s, (loop ? .042 : .030) * s, r.Range(0, .020), r);
  }
  // what is sewn on
  const double m = f.open < 2 ? f.open * f.Half(.12) : 0;
  if (what == Worn::Coat) {
    for (double e : {-1.0, 1.0}) {
      const double in = m + (e > 0 ? .004 : -.012) * s;
      Sewn(c, b, f, {{in, -.050 * s}, {in + e * .052 * s, -.034 * s}, {in + e * .082 * s, -.118 * s}, {in + e * .004 * s, -.255 * s}}, 2, 4, .007, .96); // lapels
      const double x = e * .105 * s, y = -std::min(.62 * l, .60 * s);
      Sewn(c, b, f, {{x - .055 * s, y}, {x + .055 * s, y - .006}, {x + .055 * s, y - .048 * s}, {x - .055 * s, y - .042 * s}}, 3, 1, .005, .92); // the flaps of its pockets
    }
    Paint(g, {.10f, .085f, .07f});
    for (double y : {.30, .42, .54, .66}) if (y * s < l * .8) Button(g, b, f, m + .022 * s, -y * s, .0105);
  } else if (what == Worn::Jacket) {
    Paint(g, {.46f, .44f, .40f});
    const double x = m + .004;
    Sewn(g, b, f, {{x, -.05 * s}, {x + .007, -.05 * s}, {x + .007, -l * .96}, {x, -l * .96}}, 1, 6, .0028, 1); // a zip
    for (double e : {-1.0, 1.0}) { const double q = e * .10 * s; Sewn(c, b, f, {{q - .008, -.50 * l}, {q + .008, -.50 * l}, {q + e * .034 * s + .008, -.76 * l}, {q + e * .034 * s - .008, -.76 * l}}, 1, 2, .0035, .80); }
  } else if (what == Worn::Shirt) {
    for (double e : {-1.0, 1.0}) Sewn(c, b, f, {{e * .006, -.006}, {e * .060 * s, -.004}, {e * .072 * s, -.058 * s}, {e * .010, -.030 * s}}, 2, 1, .006, 1); // its collar
    Paint(g, {.80f, .78f, .72f});
    for (double y = .10; y * s < l * .92; y += .10) Button(g, b, f, m + .010 * s, -y * s, .0055);
    if (r.Chance(.6)) Sewn(c, b, f, {{.045 * s, -.17 * s}, {.120 * s, -.17 * s}, {.120 * s, -.26 * s}, {.045 * s, -.26 * s}}, 2, 2, .0032, .95);
  }
  if (loop) { // its collar, turned down round the neck
    for (double e : {-1.0, 1.0}) {
      const double n0 = m + e * .012 * s;
      Drawn(c, b, {0, .35, .7, 1}, {0, .3, 1}, [&](double u, double v) {
        const double x = n0 + (e * .066 * s - n0) * u, wide = 1 + .22 * v, h = std::max(0.0, 1 - std::pow(u, 2.6));
        return V3{x * wide, .030 * s * (1 - .5 * u) - v * (.066 + .014 * u) * s, back + .006 + (.036 + .024 * std::sqrt(std::max(0.0, v))) * std::sqrt(h) * s};
      }, [&](double u, double v) { return .78 + .22 * v - .10 * u; }, [&](double u, double v) { return plan::P2{u * .07 * s, v * .07 * s}; }, e < 0);
    }
  } else { // the hanger
    Paint(g, {.50f, .50f, .49f});
    const V3 q[5] = {{0, -.004, .012}, {.004, .030, .012}, {.018, .046, .012}, {.004, .062, .012}, {-.012, .052, .012}};
    for (int k = 0; k < 4; ++k) Tube(g, b.At(q[k].x, q[k].y, q[k].z + back), b.At(q[k + 1].x, q[k + 1].y, q[k + 1].z + back), .0022, .0022, 5);
  }
}

void OnRail(Piece& p, const Base& b, double l, bool sleeves, Tint t, double tone, Rng& r) {
  Writer c = W(p, Surface::Cloth), m = W(p, Surface::Gloss);
  Paint(m, {.62f, .62f, .60f});
  const double kHook[7][2] = {{-.060, 0}, {-.026, 0}, {-.014, .014}, {.004, .017}, {.016, .007}, {.017, -.007}, {.008, -.015}}; // over the rail
  for (int k = 0; k < 6; ++k) Tube(m, b.At(0, kHook[k][0], kHook[k][1]), b.At(0, kHook[k + 1][0], kHook[k + 1][1]), .0019, .0019, 5);
  Paint(c, t, tone);
  struct Cut { double y, half, thick; };
  const double half = r.Range(.196, .216), phase = r.Range(0, 6.2), other = r.Range(0, 6.2), waves = r.Range(2.2, 3.4), neck = -.055, flare = sleeves ? 1.03 : r.Range(1.05, 1.32);
  const Cut cuts[] = {{0, .058, .014}, {-.018, .100, .019}, {-.062, half * .90, .022}, {-.095, half, .023}, {-std::min(.22, l * .32), half * .97, .026}, {-std::min(.42, l * .54), half * .96, .029}, {-l * .72, half * (1 + flare) / 2, .031}, {-l, half * flare, .033}};
  constexpr int kCuts = static_cast<int>(sizeof(cuts) / sizeof(cuts[0]));
  const auto At = [&](double a, double v) {
    const double at = std::min(kCuts - 1.0, std::max(0.0, v));
    const int k = std::min(kCuts - 2, static_cast<int>(at));
    const double f = at - k, y = cuts[k].y + (cuts[k + 1].y - cuts[k].y) * f, h = cuts[k].half + (cuts[k + 1].half - cuts[k].half) * f, d = cuts[k].thick + (cuts[k + 1].thick - cuts[k].thick) * f;
    const double co = std::cos(a), si = std::sin(a), e = si * si, deep = .014 * std::min(1.0, -y / l) * (1 - e * e);
    const double fold = .7 * std::sin(phase + waves * 3.1 * si) + .3 * std::sin(other + waves * 5.1 * si + 2 * v);
    return V3{(co < 0 ? -1 : 1) * std::sqrt(std::abs(co)) * d + deep * fold, neck + y - .010 * std::sin(phase + 2 * si) * at / kCuts, si * h};
  };
  std::vector<double> us, vs;
  for (int k = 0; k <= 16; ++k) us.push_back(2 * kPi * k / 16 + .001);
  for (int k = 0; k < kCuts; ++k) vs.push_back(k);
  Drawn(c, b, us, vs, At, [&](double a, double v) { const double s = std::sin(a); return (.80 + .20 * std::sin(phase + waves * 3.1 * s) * std::min(1.0, v / 5) * (std::cos(a) > 0 ? 1 : -1)) * (v < .5 ? .8 : 1) * (1 - .12 * v / kCuts); },
        [&](double a, double v) { const V3 q = At(a, v); return plan::P2{q.z + (std::cos(a) > 0 ? .5 : 0), -q.y}; }, true);
  for (int foot = 0; foot < 2; ++foot) { // into it from below, and at the neck: from its front to its back, all along it
    for (int row = 0; row < 2; ++row) for (int k = 0; k <= 8; ++k) {
      const double a = -kPi / 2 + kPi * k / 8;
      const V3 q = At((row ? kPi - a : a) + .001 * (row ? -1 : 1), foot * (kCuts - 1.0));
      c.Push(b.At(q.x, q.y, q.z), b.Dir(0, foot ? -1 : 1, 0), q.x, q.z, foot ? .16f : .28f);
    }
    c.Net(9, 2);
  }
  if (sleeves) for (double e : {-1.0, 1.0}) {
    const double fore = r.Range(-.012, .012), arm = std::min(l * .86, r.Range(.52, .58)), out = r.Range(.99, 1.06);
    Sleeve(c, b.Turned(e * kPi / 2), {half * .86, neck - .052, 0}, {half * out, neck - .052 - arm, -e * fore}, .050, .030, r.Range(-.010, .010), r, 8);
  }
}

void Shoes(Piece& p, const Base& b, double l, bool leather, Tint t, double tone, Rng& r) {
  Writer c = W(p, leather ? Surface::Gloss : Surface::Cloth), g = W(p, Surface::Gloss);
  Paint(c, t, tone);
  Paint(g, leather ? Tint{.075f, .062f, .050f} : Tint{.70f, .69f, .64f}, tone);
  struct Cut { double v, half, top; }; // from the heel to the toe, in lengths of it: half its width, how high it is
  static const Cut cuts[] = {{0, .034, .285}, {.02, .072, .300}, {.06, .110, .295}, {.22, .120, .262}, {.36, .117, .290}, {.44, .124, .300}, {.62, .148, .205}, {.76, .150, .158}, {.90, .112, .130}, {.97, .062, .105}, {1, .028, .080}};
  constexpr size_t kCuts = sizeof(cuts) / sizeof(cuts[0]);
  const double stout = r.Range(.93, 1.05), high = leather ? r.Range(.86, 1.0) : r.Range(.95, 1.12);
  const auto Of = [&](double v, double Cut::*what) {
    if (v <= 0) return cuts[0].*what;
    for (size_t k = 0; k + 1 < kCuts; ++k) if (v < cuts[k + 1].v) return cuts[k].*what + (cuts[k + 1].*what - cuts[k].*what) * (v - cuts[k].v) / (cuts[k + 1].v - cuts[k].v);
    return cuts[kCuts - 1].*what;
  };
  const auto Sole = [&](double v) { return leather ? .095 - .055 * Ease(.26, .44, v) : .100 - .030 * Ease(.15, .60, v) + .012 * Ease(.86, 1, v); };
  const auto Foot = [&](double v) { return leather ? .058 * Ease(.27, .30, v) * (1 - Ease(.40, .56, v)) : .012 * Ease(.86, 1, v); }; // a heel, and an arch before it
  for (double e : {-1.0, 1.0}) {
    const double turn = r.Range(-.05, .05), ahead = r.Range(-.012, .012);
    const Base q = b.On(e * .185 * l, 0, ahead).Turned(turn);
    const auto Mid = [&](double v) { return -e * (.050 * v * v - .014); }; // straighter on its inner side
    const auto At = [&](double a, double along) { // before its heel and beyond its toe it is closed
      const double v = std::min(1.0, std::max(0.0, along)), s = std::sin(a), o = along < 0 || along > 1 ? 0 : std::cos(a), low = Sole(v), top = std::max(low, Of(v, &Cut::top) * high);
      const double open = Ease(.045, .085, v) * (1 - Ease(.375, .415, v)), into = 1 - Ease(.42, .56, std::abs(o)); // where the foot goes in
      const double x = -o * Of(v, &Cut::half) * stout * (1 - .16 * s * s * (1 - v)), y = low + (top - low) * std::pow(std::max(0.0, s), v < .5 ? .50 : .72);
      return V3{l * (Mid(v) + x), l * (y - .15 * open * into), l * (v - .5)};
    };
    Drawn(c, q, {0, .45, .97, 1.055, 1.14, kPi / 2, kPi - 1.14, kPi - 1.055, kPi - .97, kPi - .45, kPi}, {-1, 0, .02, .044, .066, .088, .22, .372, .394, .418, .52, .63, .76, .88, .96, 1, 2}, At, [&](double a, double v) {
      const double open = Ease(.05, .08, v) * (1 - Ease(.375, .41, v)) * (1 - Ease(.42, .56, std::abs(std::cos(a))));
      return (.74 + .26 * std::sin(a)) * (1 - .80 * open);
    }, [&](double a, double v) { return plan::P2{a * .10 * l, v * l}; });
    // round its sole
    std::vector<double> vs{0, .02, .06, .20, .28, .34, .46, .62, .76, .90, .97, 1};
    const size_t n = vs.size(), all = 2 * n;
    const auto Rim = [&](size_t k, double out) { // from the heel along one side to the toe and back along the other
      const double v = vs[k < n ? k : all - 1 - k], way = k < n ? -1 : 1;
      return plan::P2{l * (Mid(v) + way * Of(v, &Cut::half) * stout * out), l * (v - .5) * (out > 1 ? 1.012 : 1)};
    };
    if (leather) for (size_t k = 3; k < 7; ++k) { // the arch before its heel, from below
      const plan::P2 o[4] = {Rim(k, 1.05), Rim(all - 1 - k, 1.05), Rim(all - 2 - k, 1.05), Rim(k + 1, 1.05)};
      const double y0 = l * Foot(vs[k]), y1 = l * Foot(vs[k + 1]);
      Face(g, {q.At(o[0].x, y0, o[0].z), q.At(o[1].x, y0, o[1].z), q.At(o[2].x, y1, o[2].z), q.At(o[3].x, y1, o[3].z)}, q.Dir(0, -1, 0), {0, 0, .08, 0, .08, .05, 0, .05}, {.5f, .5f, .5f, .5f});
    }
    for (int row = 0; row < 4; ++row) for (size_t k = 0; k <= all; ++k) {
      const size_t i = k % all, before = (i + all - 1) % all, after = (i + 1) % all;
      const double v = vs[i < n ? i : all - 1 - i];
      const plan::P2 way = plan::Unit(Rim(after, 1.05) - Rim(before, 1.05)), o = Rim(i, row < 3 ? 1.05 : .96); // it goes up one side and down the other: out is on its left hand
      const V3 m = row < 2 ? q.Dir(-way.z, 0, way.x) : V3{0, 1, 0};
      g.Push(q.At(o.x, l * (row ? Sole(v) : Foot(v)), o.z), m, static_cast<double>(k) * .02, row * .012, row ? 1.f : .6f);
      if (row == 1 && k == all) g.Net(all + 1, 2);
      if (row == 3 && k == all) g.Net(all + 1, 2);
    }
  }
}

void Strip(Writer& w, const Base& b, const std::vector<V3>& path, const std::vector<V3>& out, double half, double thick) {
  const size_t n = path.size();
  if (n < 2 || out.size() != n) return;
  std::vector<V3> at;
  for (size_t k = 0; k < n; ++k) {
    const V3 t = Norm(Sub(path[std::min(k + 1, n - 1)], path[k ? k - 1 : 0])), o = Norm(Add(out[k], t, -Dot(out[k], t))), x = Cross(t, o);
    at.push_back(Add(path[k], x, -half));
    at.push_back(Add(path[k], x, half));
  }
  Moulded(w, b, at, 2, thick);
}

V3 Holdall::Skin(double a, double along, double lift) const {
  const double c = std::cos(a), s = std::sin(a), x = along / half, near = std::fabs(x);
  // two ends of stiffer stuff with a soft body between them
  static const double ends[][2] = {{0, .985}, {.55, .985}, {.80, 1.005}, {.955, 1}, {.985, .965}, {1, .90}};
  double r = ends[5][1];
  for (int k = 0; k < 5; ++k) if (near < ends[k + 1][0]) { r = ends[k][1] + (ends[k + 1][1] - ends[k][1]) * Ease(ends[k][0], ends[k + 1][0], near); break; }
  const double soft = (1 - std::pow(near, 8)), fold = soft * (.0055 * std::sin(5 * a + 7 * x + turn) + .0045 * std::sin(3 * a - 8.5 * x + 2.1 * turn)) * (c > -.6 ? 1 : .2);
  const double rz = (thick * r + fold + lift), ry = (high / 2 * r + fold * .7 + lift);
  const double y = std::copysign(std::pow(std::fabs(c), .74), c), z = std::copysign(std::pow(std::fabs(s), .80), s);
  return {along, std::max(high / 2 + ry * y - .022 * soft * (1 - x * x) * std::max(0.0, c), .001 + std::max(0.0, lift)), rz * z};
}
void Holdall::Put(Piece& p, const Base& b, Tint t, Tint trim, bool tag) const {
  Writer c = W(p, Surface::Cloth), d = W(p, Surface::Cloth), m = W(p, Surface::Metal);
  Paint(c, t);
  Paint(d, trim);
  Paint(m, {.46f, .45f, .42f});
  std::vector<double> us, vs;
  for (int k = 0; k <= 28; ++k) us.push_back(2 * kPi * k / 28);
  static const double rows[] = {0, .10, .20, .30, .40, .50, .60, .70, .79, .87, .93, .965, .99, 1, 1.5, 2};
  for (int k = 15; k > 0; --k) vs.push_back(-rows[k]);
  for (double v : rows) vs.push_back(v);
  const auto At = [&](double a, double v) { // beyond 1 it is the round of its end, a little hollow
    if (std::fabs(v) <= 1) return Skin(a, v * half, 0);
    const double in = 2 - std::fabs(v), e = v < 0 ? -1 : 1;
    V3 q = Skin(a, e * half, 0);
    const double mid = high / 2 - .004;
    return V3{e * (half + .004 - .010 * (1 - in) * (1 - in)), mid + (q.y - mid) * in, q.z * in};
  };
  Drawn(c, b, us, vs, At, [&](double a, double v) { return (.74 + .26 * Ease(-1.0, -.1, std::cos(a))) * (std::fabs(v) > 1 ? .94 : 1); }, [&](double a, double v) { return plan::P2{v * half, a * (thick + high / 2) / 2}; }, true);
  for (double e : {-1.0, 1.0}) { // a cord sewn in where the end begins
    const int n = 28;
    for (int k = 0; k < n; ++k) { const V3 f = Skin(2 * kPi * k / n, e * half * .985, .001), h = Skin(2 * kPi * (k + 1) / n, e * half * .985, .001); Tube(d, b.At(f.x, f.y, f.z), b.At(h.x, h.y, h.z), .0045, .0045, 5); }
  }
  // the zip along its top, and what one pulls
  std::vector<V3> zip, up;
  for (int k = 0; k <= 12; ++k) { zip.push_back(Skin(0, half * .9 * (k / 6.0 - 1), .0035)); up.push_back({0, 1, 0}); }
  Strip(d, b, zip, up, .014, .002);
  for (V3& q : zip) q.y += .0014;
  Strip(m, b, zip, up, .0034, .001);
  const Base pull = b.On(half * .9, Skin(0, half * .9, .0045).y, 0);
  Bar(m, pull, -.012, 0, -.005, .004, .005, .005, false, 0);
  Bar(m, pull, .004, .001, -.0035, .030, .0025, .0035, false, 0);
  // two straps, each up one side, over as a handle, and down again
  const double s = half * .40, top = high + .062;
  for (double side : {-1.0, 1.0}) {
    std::vector<V3> path, out;
    const auto body = [&](double a, double x) { path.push_back(Skin(side * a, x, .0068)); out.push_back(Norm(V3{0, std::cos(a) * thick, side * std::sin(a) * high / 2})); };
    for (double a : {2.75, 2.45, 2.15, 1.85, 1.55, 1.25, 1.0, .80}) body(a, -s);
    const V3 from = path.back(), to{-.050, top, side * .010}, hand{0, .25, side};
    const V3 c0 = Add(from, Norm(Sub(from, path[path.size() - 2])), .085), c1{-.105, top - .004, side * .014};
    const V3 n0 = out.back();
    for (int k = 1; k <= 7; ++k) {
      const double q = k / 7.0, u0 = (1 - q) * (1 - q) * (1 - q), u1 = 3 * q * (1 - q) * (1 - q), u2 = 3 * q * q * (1 - q), u3 = q * q * q;
      path.push_back({from.x * u0 + c0.x * u1 + c1.x * u2 + to.x * u3, from.y * u0 + c0.y * u1 + c1.y * u2 + to.y * u3, from.z * u0 + c0.z * u1 + c1.z * u2 + to.z * u3});
      out.push_back(Norm(Add(V3{n0.x * (1 - q), n0.y * (1 - q), n0.z * (1 - q)}, hand, q)));
    }
    const size_t n = path.size();
    for (size_t k = 0; k < n; ++k) { const V3 q = path[n - 1 - k], o = out[n - 1 - k]; path.push_back({-q.x, q.y, q.z}); out.push_back({-o.x, o.y, o.z}); }
    Strip(d, b, path, out, .016, .003);
  }
  Writer g = W(p, Surface::CarTrim);
  Paint(g, {.055f, .05f, .045f});
  Lathe(g, b.On(0, top, 0).Roll(kPi / 2), {{.012, -.052}, {.0185, -.050}, {.0195, 0}, {.0185, .050}, {.012, .052}}, 12); // held together where the hand goes
  if (!tag) return;
  std::vector<V3> path{{0, top - .044, .030}, {0, top - .030, -.008}, {0, top - .010, -.023}, {0, top + .012, -.018}, {0, top + .022, 0}, {0, top + .012, .020}, {0, top - .014, .028}, {0, top - .040, .034}}, out;
  out = {{0, .2, -1}, {0, -.8, -.6}, {0, 0, -1}, {0, .7, -.7}, {0, 1, 0}, {0, .7, .7}, {0, .1, 1}, {0, .4, 1}};
  for (double a : {.42, .60, .80, 1.0, 1.2}) { path.push_back(Skin(a, .0, .0045)); out.push_back(V3{0, std::cos(a), std::sin(a)}); }
  Writer w = W(p, Surface::Gloss);
  Paint(w, {1.f, 1.f, .98f});
  Strip(w, b, path, out, .026, .0008);
}

void Sack(Writer& w, const Base& b, double high, Rng& r) {
  // from the sewn end to the neck, over what stands out beyond the string and into its middle: where, half how wide, half how high, how deep its folds
  struct Cut { double z, x, y, fold; };
  const double h = high / 2;
  const Cut cuts[] = {{.264, .150, 0, 0}, {.258, .154, .018, 0}, {.243, .158, h * .46, 0}, {.215, .163, h * .74, .001}, {.170, .167, h * .92, .001}, {.100, .170, h, .001}, {.010, .171, h * 1.02, .001}, {-.080, .168, h, .002}, {-.140, .160, h * .96, .004}, {-.180, .143, h * .86, .007}, {-.210, .115, h * .70, .010},
                      {-.232, .082, h * .52, .011}, {-.248, .050, .040, .008}, {-.258, .031, .029, .005}, {-.268, .031, .029, .005}, {-.280, .043, .040, .010}, {-.294, .058, .053, .013}, {-.306, .068, .061, .015}, {-.303, .055, .049, .013}, {-.292, .036, .032, .011}, {-.284, .012, .011, .003}, {-.283, 0, 0, 0}};
  const double p0 = r.Range(0, 6.28), p1 = r.Range(0, 6.28), p2 = r.Range(0, 6.28);
  std::vector<double> us, vs;
  for (int k = 0; k <= 40; ++k) us.push_back(2 * kPi * k / 40);
  for (size_t k = 0; k < sizeof(cuts) / sizeof(cuts[0]); ++k) vs.push_back(static_cast<double>(k));
  Drawn(w, b, us, vs, [&](double a, double v) {
    const Cut& c = cuts[static_cast<size_t>(v)];
    const double full = std::min(1.0, c.y / h), cs = std::cos(a), sn = std::sin(a); // full: it lies flat on what is under it
    const double power = 1 - .42 * full, x = std::copysign(std::min(1.0, std::pow(std::fabs(cs), power) * (1.02 - .02 * full)), cs), y = std::copysign(std::pow(std::fabs(sn), sn < 0 ? power * .8 : power), sn);
    const double lump = .009 * full * full * (std::sin(2 * a + 9 * c.z + p0) + .7 * std::sin(3 * a - 14 * c.z + p1)) * (sn < -.2 ? .3 : 1), fold = c.fold * std::sin(8 * a + p2 + .8 * std::sin(2 * a + p1));
    const double grow = lump + fold, middle = c.z < -.2 ? h * 1.0 + (std::max(h * .62, .078) - h) * std::min(1.0, (-.2 - c.z) / .06) : h; // the neck hangs a little
    return V3{x * c.x + cs * grow, std::max(.001, middle + y * c.y + sn * grow), c.z};
  }, [&](double, double v) { return v > 18.5 ? .34 : v > 17.5 ? .7 : v > 12.5 && v < 14.5 ? .72 : 1; }, [&](double a, double v) { return plan::P2{a * .13, cuts[static_cast<size_t>(v)].z}; });
}
void Veiled(Writer& w, const Base& b, double s, double from, Rng& r) {
  // half its width and depth at each height, how far back its middle, how deep the folds, how much the cloth lies on what is under it
  struct Cut { double y, x, z, back, fold; };
  static const Cut body[] = {{0, .305, .285, .02, .034}, {.03, .285, .262, .02, .030}, {.12, .262, .240, .018, .026}, {.45, .236, .212, .012, .024}, {.80, .214, .186, .004, .021}, {1.0, .216, .176, 0, .017},
                             {1.12, .222, .168, 0, .013}, {1.26, .224, .152, .004, .009}, {1.36, .214, .134, .010, .006}, {1.42, .188, .118, .012, .005}, {1.47, .148, .104, .010, .0045}, {1.51, .112, .096, .002, .004}, {1.55, .092, .096, -.008, .0032},
                             {1.60, .086, .104, -.016, .0022}, {1.66, .088, .110, -.018, .0014}, {1.72, .087, .109, -.014, .0008}, {1.838, .087, .109, -.004, 0}};
  constexpr int kCuts = static_cast<int>(sizeof(body) / sizeof(body[0]));
  const auto cut = [&](double y) {
    int k = 0;
    while (k + 2 < kCuts && y > body[k + 1].y) ++k;
    // through its points without a corner in any
    const Cut &a = body[k], &c = body[k + 1], &before = body[std::max(0, k - 1)], &after = body[std::min(kCuts - 1, k + 2)];
    const double d = c.y - a.y, t = std::min(1.0, std::max(0.0, (y - a.y) / d)), t2 = t * t, t3 = t2 * t;
    const auto go = [&](double Cut::* m) {
      const double sa = k ? (c.*m - before.*m) / (c.y - before.y) * d : c.*m - a.*m, sc = k + 2 < kCuts ? (after.*m - a.*m) / (after.y - a.y) * d : c.*m - a.*m;
      return (2 * t3 - 3 * t2 + 1) * a.*m + (t3 - 2 * t2 + t) * sa + (3 * t2 - 2 * t3) * c.*m + (t3 - t2) * sc;
    };
    const bool crown = k + 2 >= kCuts; // half an egg
    const double in = std::sqrt(std::max(0.0, 1 - t2));
    return Cut{y, crown ? a.x * in : go(&Cut::x), crown ? a.z * in : go(&Cut::z), go(&Cut::back), std::max(0.0, go(&Cut::fold))};
  };
  const double bow = r.Range(.004, .034), lean = r.Range(-.030, .030), look = r.Range(-.32, .32), sway0 = r.Range(0, 6.28), sway1 = r.Range(0, 6.28);
  const int hands = r.Int(3);
  // the folds, each as wide as it likes
  const int n = 11 + r.Int(4);
  double edge[16] = {0};
  for (int k = 0; k < n; ++k) edge[k + 1] = edge[k] + r.Range(.55, 1.5);
  const auto hump = [](double x, double wide) { return std::exp(-x * x / (wide * wide)); };
  const auto round = [](double a) { return std::remainder(a, 2 * kPi); };
  const auto At = [&](double u, double y) { // u: which fold, from its front towards x; the folds sway on their way down, and the net with them
    const double a = u - .11 * std::sin(2.3 * y + sway0) - .05 * std::sin(5.3 * y + sway1);
    const bool under = y < from; // closed below
    const double keep = under ? std::sqrt(std::max(0.0, 1 - std::pow((from - y) / .05, 2))) : 1;
    const Cut c = cut(std::max(y, from));
    const double head = Ease(1.46, 1.58, y), way = a - look * head; // the way the head looks
    const double fx = c.x * std::sin(a), fz = -c.z * std::cos(a);
    V3 out = c.x > 1e-6 && c.z > 1e-6 ? Norm(V3{std::sin(a) / c.x, 0, -std::cos(a) / c.z}) : V3{0, 1, 0};
    double lift = 0;
    // a fold is round where it stands out and sharp where it meets the next
    double t = (u / (2 * kPi) - std::floor(u / (2 * kPi))) * edge[n];
    int k = 0;
    while (k + 1 < n && t > edge[k + 1]) ++k;
    t = (t - edge[k]) / (edge[k + 1] - edge[k]);
    const double front = round(a), calm = 1 - .72 * hump(front, .75) * Ease(.98, 1.12, y); // over the breast it lies closer
    lift += c.fold * calm * 1.5 * (std::pow(std::sin(kPi * std::min(1.0, std::max(0.0, t))), .72) - .62);
    // it hangs in bows from shoulder to shoulder
    const double bows = Ease(1.06, 1.16, y) * (1 - Ease(1.38, 1.46, y)) * hump(front, 1.0);
    if (bows > 1e-3) lift += .0065 * bows * std::sin(46 * (y - .15 * front * front) + sway0);
    // what is under it: elbows, and hands folded, hanging, or one at the breast
    for (double e : {-1.0, 1.0}) {
      const double side = round(a - e * kPi / 2);
      if (hands == 1) lift += .020 * hump(y - .98, .34) * hump(side, .30) + .014 * hump(y - .74, .06) * hump(round(side + e * .22), .24);
      else {
        const bool up = hands == 2 && e > 0;
        lift += .030 * hump(y - 1.07, .085) * hump(side, .40);
        const double along = std::min(1.0, std::max(0.0, 1 - e * front / 1.35)), rise = 1.06 + along * (up ? .19 : -.015); // the forearm from there to the front
        if (e * front > -.1 && e * front < 1.45) lift += .026 * hump(y - rise, .040) * Ease(-.1, .15, e * front) * (1 - Ease(1.2, 1.45, e * front));
      }
    }
    if (hands == 0) lift += .034 * hump(y - 1.035, .044) * hump(front, .34);
    if (hands == 2) lift += .024 * hump(y - 1.245, .040) * hump(front - .10, .26) + .022 * hump(y - 1.045, .038) * hump(front + .12, .26);
    // no more of a face than the cloth lets through
    const double face = round(way);
    if (head > 0) lift += head * (.0150 * hump(y - 1.648, .024) * hump(face, .13) + .0070 * hump(y - 1.672, .030) * hump(face, .10) + .0042 * hump(y - 1.705, .016) * hump(face, .55) - .0075 * hump(y - 1.683, .013) * (hump(face - .36, .17) + hump(face + .36, .17))
                                  + .0040 * hump(y - 1.612, .010) * hump(face, .24) - .0022 * hump(y - 1.598, .006) * hump(face, .22) + .0085 * hump(y - 1.576, .017) * hump(face, .26));
    const double tip = bow * Ease(1.44, 1.66, y); // the head is bent
    const double cs = std::cos(look * head), sn = std::sin(look * head), hx = fx * keep + out.x * lift * keep, hz = fz * keep + out.z * lift * keep;
    // turned about its own middle, which only shows where it is longer than wide
    const double tx = hx * cs - (hz)*sn * .55 * head, tz = hz * cs + hx * sn * .55 * head;
    return V3{(tx + lean * Ease(.2, 1.4, y)) * s, y * s, (tz + c.back - tip) * s};
  };
  std::vector<double> us, vs;
  const double each = s > .8 ? .038 : .062;
  const int rows = s > .8 ? 1 : 2;
  // a line where two folds meet, more of them near it and in front; it closes behind
  int last = 0;
  for (int k = 1; k < n; ++k) if (std::fabs(edge[k] / edge[n] - .5) < std::fabs(edge[last] / edge[n] - .5)) last = k;
  for (int k = 0; k < n; ++k) {
    const int fold = (last + k) % n;
    const double u0 = 2 * kPi * (edge[fold] / edge[n] - (last + k < n ? 1 : 0)), wide = 2 * kPi * (edge[fold + 1] - edge[fold]) / edge[n];
    const int cuts = std::max(4, static_cast<int>(std::ceil(wide / (each * (1 + 1.4 * std::pow(std::min(1.0, std::fabs(u0 + wide / 2) / kPi), 1.5))))));
    for (int j = 0; j < cuts; ++j) { const double t = static_cast<double>(j) / cuts; us.push_back(u0 + wide * (t - .6 * std::sin(2 * kPi * t) / (2 * kPi))); }
  }
  us.push_back(us.front() + 2 * kPi);
  if (from > 0) for (double d : {.05, .049, .042, .028, .012}) vs.push_back(from - d);
  static const double ys[] = {0,     .012,  .03,   .06,   .10,   .16,   .23,   .31,   .40,   .49,   .58,   .67,   .74,   .80,   .86,   .91,   .95,   .98,   1.005, 1.03,  1.055, 1.08,  1.105, 1.13,  1.155, 1.18,  1.205, 1.23,  1.255, 1.28,  1.305, 1.33,
                             1.355, 1.38,  1.405, 1.43,  1.455, 1.48,  1.505, 1.528, 1.548, 1.562, 1.574, 1.586, 1.597, 1.607, 1.617, 1.628, 1.638, 1.648, 1.658, 1.668, 1.678, 1.688, 1.699, 1.711, 1.726, 1.744, 1.764, 1.784, 1.802, 1.817, 1.828, 1.8345, 1.838};
  constexpr int kRows = static_cast<int>(sizeof(ys) / sizeof(ys[0]));
  for (int k = 0; k < kRows; ++k) if (ys[k] >= from && (k % rows == 0 || k + 1 == kRows || ys[k] > 1.8)) vs.push_back(ys[k]);
  Drawn(w, b, us, vs, At, [](double, double) { return 1.0; }, [&](double a, double v) { return plan::P2{a * .22 * s, -v * s}; });
}

} // namespace parts
} // namespace mesh
} // namespace yr
