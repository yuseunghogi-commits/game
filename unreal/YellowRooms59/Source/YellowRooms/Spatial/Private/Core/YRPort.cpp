#include "Core/YRPort.h"

#include "Core/YRRng.h"
#include "YRNet.h"
#include "YRPlanFit.h"

#include <algorithm>
#include <cmath>
#include <memory>

namespace yr {
namespace port {

using kit::kPi;
using kit::Lot;
using kit::Mouth;
using plan::Poly;

double HighOf(int kind) {
  static const double high[Kinds] = {2.8, 6.4, 4.8, 4.4, 3.6, 3.4, 3.2, 2.7, 2.7, 2.7, 2.7, 3.0, 2.1, 2.5, 2.5, kBeltHigh + kChuteLid, 5.4, 3.0, 4.6, 4.2};
  return high[kind];
}

// ---------------------------------------------------------------------------------------------------- belts

void Line::To(V3 q) {
  at.push_back(p.empty() ? 0 : at.back() + drift::Length(q - p.back()));
  p.push_back(q);
}
V3 Line::On(double s) const {
  size_t k = 1;
  while (k + 1 < p.size() && s > at[k]) ++k;
  const double t = std::max(0.0, std::min(1.0, (s - at[k - 1]) / (at[k] - at[k - 1])));
  return p[k - 1] + (p[k] - p[k - 1]) * t;
}
V3 Line::Way(double s) const {
  size_t k = 1;
  while (k + 1 < p.size() && s > at[k]) ++k;
  return drift::Unit(p[k] - p[k - 1]);
}
double Line::Near(P2 q, double* off) const {
  double best = 0;
  double least = 1e9;
  for (size_t k = 1; k < p.size(); ++k) {
    const P2 a{p[k - 1].x, p[k - 1].z}, b{p[k].x, p[k].z}, e = b - a;
    const double l = plan::Length(e), t = std::max(0.0, std::min(1.0, Dot(q - a, e) / (l * l))), d = plan::Length(q - a - e * t);
    if (d < least - 1e-9) { least = d; best = at[k - 1] + t * (at[k] - at[k - 1]); }
  }
  if (off) *off = least;
  return best;
}

V3 Loop::On(double s) const {
  s -= kAround * std::floor(s / kAround);
  const double q = kPi * r / 2;
  if (s < q) { const double a = s / r; return {mid.x + r * std::sin(a), kRoundHigh, mid.z - r * std::cos(a)}; }
  s -= q;
  if (s < l) return {mid.x + r, kRoundHigh, mid.z + s};
  s -= l;
  if (s < 2 * q) { const double a = s / r; return {mid.x + r * std::cos(a), kRoundHigh, mid.z + l + r * std::sin(a)}; }
  s -= 2 * q;
  if (s < l) return {mid.x - r, kRoundHigh, mid.z + l - s};
  s -= l;
  const double a = s / r;
  return {mid.x - r * std::cos(a), kRoundHigh, mid.z - r * std::sin(a)};
}
V3 Loop::Way(double s) const { const V3 d = On(s + .05) - On(s - .05); return drift::Unit(d); }
double Loop::Near(P2 q, double* off) const {
  const double x = q.x - mid.x, z = q.z - mid.z, h = kPi * r / 2;
  if (z < 0) { const double a = std::atan2(x, -z); if (off) *off = std::fabs(std::hypot(x, z) - r); return a >= 0 ? a * r : kAround + a * r; }
  if (z > l) { const double a = std::atan2(z - l, x); if (off) *off = std::fabs(std::hypot(x, z - l) - r); return h + l + a * r; }
  if (off) *off = std::fabs(std::fabs(x) - r);
  return x > 0 ? h + z : 3 * h + l + (l - z);
}
bool Loop::Behind(double s) const { return On(s).z < mid.z + 7.5; }

double ChuteAt(double u) {
  const double t = (u - kChuteFlat) / (kChuteLong - 2 * kChuteFlat);
  return kBeltHigh + kUp * std::max(0.0, std::min(1.0, t));
}

V3 Sorter::Where(const Belts& b, const Bag& q) {
  if (q.line >= kRound) return b.loops[q.line - kRound].On(q.s);
  const V3 at = (q.line == kBack ? b.back : q.line == kOut ? b.out : q.line == kFeed ? b.feed : b.in[q.line]).On(q.s);
  if (q.aside == 0) return at;
  const V3 w = Heading(b, q);
  const double far = std::fabs(q.aside), down = std::min(1.0, std::max(0.0, (far - .55) / .5));
  return {at.x + w.z * q.aside, at.y - (kBeltHigh - kLedgeHigh) * down, at.z - w.x * q.aside};
}
V3 Sorter::Heading(const Belts& b, const Bag& q) {
  if (q.line >= kRound) return b.loops[q.line - kRound].Way(q.s);
  return (q.line == kBack ? b.back : q.line == kOut ? b.out : q.line == kFeed ? b.feed : b.in[q.line]).Way(q.s);
}

std::vector<int> Sorter::Step(const Belts& b, double dt) {
  std::vector<int> off;
  if (!on) return off;
  turned += kBeltSpeed * dt;
  const auto line = [&](int k) -> const Line& { return k == kBack ? b.back : k == kOut ? b.out : k == kFeed ? b.feed : b.in[k]; };
  const auto left = [&](const Bag& q) { return line(q.line).Long() - q.s; }; // to the parting
  wait -= dt;
  if (wait <= 0) {
    wait += kFeedEvery;
    ++come;
    Bag q;
    q.line = kFeed;
    q.look = static_cast<int>(Hash(static_cast<uint32_t>(come), 77, 5) & 0xffffff);
    bags.push_back(q);
  }
  std::vector<V3> at(bags.size());
  for (size_t k = 0; k < bags.size(); ++k) at[k] = Where(b, bags[k]);
  std::vector<uint8_t> drop(bags.size(), 0);
  for (size_t k = 0; k < bags.size(); ++k) {
    Bag& q = bags[k];
    if (q.aside != 0) { // from its plate on to the belt, once there is room
      const double far = std::fabs(q.aside);
      bool room = true;
      if (far < 1.3) for (size_t o = 0; o < bags.size() && room; ++o) if (o != k && bags[o].aside == 0) { Bag over = q; over.aside = 0; room = drift::Length(at[o] - Where(b, over)) > .75; }
      if (room || far < .9) q.aside = std::max(0.0, far - .8 * dt) * (q.aside > 0 ? 1 : -1);
      continue;
    }
    if (q.line <= kFeed) { // it waits for what is before it, where belts come together
      bool held = false;
      const double mine = left(q);
      for (size_t o = 0; o < bags.size() && !held; ++o) if (o != k && bags[o].line <= kFeed) { const double his = left(bags[o]); held = (his < mine || (his == mine && o < k)) && drift::Length(at[o] - at[k]) < .78; }
      if (held) continue;
    }
    q.s += kBeltSpeed * dt;
    if (q.line <= kFeed) {
      const double is = left(q);
      if (is <= 0) { q.line = kBack; q.s = -is; }
    } else if (q.line == kBack) {
      if (q.s >= b.back.Long()) { q.line = kRound; q.s = 0; }
    } else q.s -= Loop::kAround * std::floor(q.s / Loop::kAround);
  }
  // the first round does not fill up: what has been on it longest is taken off behind the wall
  int round = 0;
  for (const Bag& q : bags) round += q.line == kRound;
  for (size_t k = 0; k < bags.size() && round > kMost; ++k) {
    if (bags[k].line != kRound || !b.loops[0].Behind(bags[k].s)) continue;
    drop[k] = 1;
    --round;
    if (bags[k].own >= 0) off.push_back(bags[k].own);
  }
  size_t to = 0;
  for (size_t k = 0; k < bags.size(); ++k) if (!drop[k]) bags[to++] = bags[k];
  bags.resize(to);
  return off;
}

// ---------------------------------------------------------------------------------------------------- the building

int NextCall(const Level& l, int from, int times, int before) {
  Rng r(Hash(l.seed, static_cast<uint32_t>(times), 1131));
  const int n = static_cast<int>(l.gates.size()), pier = from >= 0 ? l.gates[static_cast<size_t>(from)].pier : -1;
  int best = -1;
  double most = -1;
  for (int k = 0; k < n; ++k) {
    const Gate& g = l.gates[static_cast<size_t>(k)];
    const double much = r.Range(0, 1);
    if (g.pier == pier || k == before || much <= most) continue;
    if (from < 0 && g.along < l.piers[static_cast<size_t>(g.pier)].length * .3) continue; // the first one is some way down its pier
    most = much;
    best = k;
  }
  return best;
}
void CallLights(const Level& l, int gate, Lit (&out)[4]) {
  const Gate& g = l.gates[static_cast<size_t>(gate)];
  const PierOf& p = l.piers[static_cast<size_t>(g.pier)];
  size_t n = 0;
  const auto put = [&](P2 at, double turn, double y, bool sign) { Lit o; o.at = at; o.turn = turn; o.y = y; o.sign = sign; if (n < 4) out[n++] = o; };
  put(g.at, g.turn + kPi / 2, 2.95, false);
  const auto sign = [&](const Hanging& s) { const double top = l.storeys[s.storey].map.HeightAt(s.at); put(s.at, s.turn, std::min(top - .36, top > 5 ? 3.5 : 2.86), true); };
  const Hanging* own = nullptr;
  for (const Hanging& s : l.signs) if (s.storey && s.at.z > l.spine[3] && (!own || plan::Length(s.at - g.at) < plan::Length(own->at - g.at))) own = &s;
  if (own) sign(*own);
  for (const Hanging& s : l.signs) if (s.storey && s.at.z > l.spine[1] && s.at.z < l.spine[3] && std::fabs(s.at.x - p.at.x) < 7.5) sign(s);
}
int CaseNear(const Level& l, int gate) {
  int best = 0;
  double least = 1e9;
  for (size_t k = 0; k < l.cases.size(); ++k) { const double d = plan::Length(l.cases[k].at - l.gates[static_cast<size_t>(gate)].at); if (l.cases[k].storey && d < least) { least = d; best = static_cast<int>(k); } }
  return best;
}

int GateAt(const Level& l, P2 q) {
  for (size_t k = 0; k < l.gates.size(); ++k) {
    const P2 o = l.gates[k].Of(q);
    if (o.x < 0 || o.x > kBridgeEnd + .2 || o.z < -kBridgeHalf - .2 || o.z > kBridgeOver + .2) continue;
    for (const Oblong& b : kBridge) if (o.x > b.u0 - .01 && o.x < b.u1 + .01 && o.z > b.v0 - .01 && o.z < b.v1 + .01) return static_cast<int>(k);
  }
  return -1;
}
P2 Across(const Level& l, int gate, P2 q, double* turn) {
  const Gate& a = l.gates[static_cast<size_t>(gate)], &b = l.gates[static_cast<size_t>(a.to)];
  const P2 o = a.Of(q);
  *turn = b.turn - a.turn + kPi;
  return b.At(2 * kMidU - o.x, 2 * kMidV - o.z);
}

bool Outside(const Level& l, int storey, P2 q) {
  if (storey == 0) { const P2 o = l.rail.Of(q); return o.x > kRailLong && o.x < kRailLong + 9 && std::fabs(o.z) < kRailWide + 2; }
  if (q.z < l.hall[1]) return q.x > l.hall[0] - 2 && q.x < l.hall[2] + 2;
  if (q.z < l.spine[1] - .1) return false;
  if (q.z < l.spine[3]) return q.x < l.spine[0] || q.x > l.spine[2];
  for (const PierOf& p : l.piers) { const P2 o = p.Of(q); if (o.x > -2 && o.x < p.length && std::fabs(o.z) < p.wide / 2) return false; }
  return true;
}
bool Glazed(const Level& l, int storey, const plan::Side& s) {
  const int kind = l.storeys[storey].map.shapes[static_cast<size_t>(s.shape)].kind;
  if (s.y0 > 0 || (storey ? kind != Hall && kind != Spine && kind != Pier : kind != Rail)) return false;
  return Outside(l, storey, (s.a + s.b) * .5 - s.n * .7);
}
bool Open(const Level& l, int storey, const plan::Side& s) {
  const P2 m = (s.a + s.b) * .5;
  const int kind = l.storeys[storey].map.shapes[static_cast<size_t>(s.shape)].kind;
  if (kind == Tube) for (const Stairs& o : l.stairs) {
    const P2 q = o.Of(m);
    if (std::fabs(q.z) < o.wide / 2 && std::fabs(q.x - (storey ? kStairsLong - metro::kStub : metro::kStub)) < .02 && std::fabs(Dot(s.n, o.U())) > .9) return true;
  }
  if (kind == Duct) for (const Chute& o : l.chutes) {
    const P2 q = o.Of(m);
    if (std::fabs(q.z) < kChuteHalf && std::fabs(q.x - (storey ? kChuteLong : 0)) < .02 && std::fabs(Dot(s.n, o.U())) > .9) return true;
  }
  return false;
}

void ChuteSolids(const Chute& c, std::vector<Upright>& out) {
  const auto box = [&](double u0, double v0, double u1, double v1, double y0, double y1) { const P2 m = c.At((u0 + u1) / 2, (v0 + v1) / 2); out.push_back({m.x, m.z, c.turn, (u1 - u0) / 2, (v1 - v0) / 2, y0, y1}); };
  box(0, -kChuteHalf - .3, kChuteLong, -kChuteHalf, -.3, kUp + 2.8);
  box(0, kChuteHalf, kChuteLong, kChuteHalf + .3, -.3, kUp + 2.8);
  constexpr int n = 48; // steps so small that one glides over them
  for (int k = 0; k < n; ++k) { const double a = kChuteLong * k / n, e = kChuteLong * (k + 1) / n, y = ChuteAt((a + e) / 2); box(a, -kChuteHalf, e, kChuteHalf, y - .8, y); }
}

namespace {

/** Laid by hand: no doorway is cut into it unless said so, and it stays where nothing else leads to it. */
bool ByHand(int k) { return k == Hall || k == Spine || k == Pier || k == Security || k == Tube || k == Bridge || k == Duct || k == Rail || k == Stub || k == Sorting || k == Claim; }
Poly Round(const Axis& f, double u0, double v0, double u1, double v1) { return {f.At(u0, v0), f.At(u1, v0), f.At(u1, v1), f.At(u0, v1)}; }
Poly Box(double x0, double z0, double x1, double z1) { return {{x0, z0}, {x1, z0}, {x1, z1}, {x0, z1}}; }

/** What both storeys are laid out round: the halls, the piers, their gates, the belts. */
struct Bulkhead { double x, z0, z1; };
struct Frame {
  std::vector<Bulkhead> across;                       // in the long hall
  std::vector<Poly> held[2];                          // where no way may go
  std::vector<std::vector<std::pair<double, double>>> cores; // of each pier: from and to, along it
};

struct Builder {
  Level& L;
  const Frame& W;
  int storey;
  Storey& S;
  Rng r;
  kit::Kit K;
  kit::Fitter F;
  std::vector<Mouth> mouths;
  std::vector<uint8_t> can;    // where a body fits

  Builder(Level& level, const Frame& frame, int number, uint32_t seed) : L(level), W(frame), storey(number), S(level.storeys[number]), r(seed), K(S.map, r), F(K, seed) {}

  int Lay(const Poly& p, int kind) { return K.Lay(p, kind, 0, HighOf(kind)); }
  /** A large one in pieces, so that no more of it need be there than can be seen. */
  void Tiled(const Axis& f, double u0, double v0, double u1, double v1, int kind) {
    const int n = std::max(1, static_cast<int>(std::ceil((u1 - u0) / 26))), m = std::max(1, static_cast<int>(std::ceil((v1 - v0) / 32)));
    for (int i = 0; i < n; ++i) for (int j = 0; j < m; ++j) Lay(Round(f, u0 + (u1 - u0) * i / n - (i ? .01 : 0), v0 + (v1 - v0) * j / m - (j ? .01 : 0), u0 + (u1 - u0) * (i + 1) / n + (i + 1 < n ? .01 : 0), v0 + (v1 - v0) * (j + 1) / m + (j + 1 < m ? .01 : 0)), kind);
  }

  // ---------------------------------------------------------------- what is laid by hand
  void Tubes() {
    for (const Stairs& s : L.stairs) {
      const Axis f{s.foot, s.turn};
      const double w = s.wide / 2;
      if (storey == 0) { Lay(Round(f, -.02, -w, metro::kStub, w), Tube); mouths.push_back({s.foot, s.U() * -1, s.wide, true}); }
      else { Lay(Round(f, kStairsLong - metro::kStub, -w, kStairsLong + .02, w), Tube); mouths.push_back({s.At(kStairsLong, 0), s.U(), s.wide, true}); }
    }
  }
  void Below() {
    // where one begins, and the way one came by
    Lay(Round(L.rail, -kRailLong, -kRailWide, kRailLong, kRailWide), Rail);
    Lay(Round(L.rail, -kRailLong - 13, -2, -kRailLong + .02, 2), Stub);
    for (double e : {-1.0, 1.0}) for (double u : {-9.0, 7.0}) if (u > 0 || r.Chance(.6)) mouths.push_back({L.rail.At(u + r.Range(-2, 2), e * kRailWide), L.rail.V() * e, r.Range(2.6, 3.4), u > 0});
    const double* s = L.sort, *c = L.claim;
    Tiled(Axis(), s[0], s[1], s[2], s[3], Sorting);
    Tiled(Axis(), c[0], c[1], c[2], c[3], Claim);
    for (const Chute& o : L.chutes) Lay({{o.at.x - kChuteHalf, o.at.z}, {o.at.x + kChuteHalf, o.at.z}, {o.at.x + kChuteHalf, s[1] + .02}, {o.at.x - kChuteHalf, s[1] + .02}}, Duct);
    for (const Loop& o : L.belts.loops) for (double e : {-1.0, 1.0}) { const double x = o.mid.x + e * Loop::r; Lay(Box(x - kChuteHalf - .05, s[3] - .02, x + kChuteHalf + .05, c[1] + .02), Duct); }
    const V3 a = L.belts.out.p.back();
    Lay(Box(s[2] - .02, a.z - kChuteHalf, a.x + 1.5, a.z + kChuteHalf), Duct);
    const V3 f = L.belts.feed.p.front();
    Lay(Box(f.x - .4, f.z - kChuteHalf, s[0] + .02, f.z + kChuteHalf), Duct);
    for (const Shutter& o : L.shutters) if (o.way) mouths.push_back({o.at, o.U(), o.wide, false});
    for (double x : {c[0], c[2]}) mouths.push_back({{x, (c[1] + c[3]) / 2 + r.Range(-8, 8)}, {x == c[0] ? -1.0 : 1.0, 0}, 3.4, true});
    for (double t : {.2, .5, .8}) if (t != .5 || r.Chance(.7)) mouths.push_back({{c[0] + (c[2] - c[0]) * t + r.Range(-6, 6), c[3]}, {0, 1}, 3.2, false});
  }
  void Above() {
    const double* h = L.hall, *s = L.spine;
    Tiled(Axis(), h[0], h[1], h[2], h[3], Hall);
    for (const Chute& o : L.chutes) { const P2 top = o.At(kChuteLong, 0); Lay(Box(top.x - kChuteHalf, h[3] - .02, top.x + kChuteHalf, top.z), Duct); }
    // behind the desks one is looked through; behind that the way divides
    for (size_t k = 0; k + 1 < L.chutes.size(); k += 2) {
      const double x = (L.chutes[k].at.x + L.chutes[k + 1].at.x) / 2, w = 11, z = h[3] + 16;
      Lay(Box(x - w, h[3] - .02, x + w, z), Security);
      for (double e : {-1.0, 1.0}) mouths.push_back({{x + e * r.Range(4, 7.5), z}, {0, 1}, r.Range(2.4, 3.2), e > 0});
    }
    for (double x : {h[0] + r.Range(8, 26), h[2] - r.Range(8, 26), (L.chutes[1].at.x + L.chutes[2].at.x) / 2}) mouths.push_back({{x, h[3]}, {0, 1}, 3.2, false});
    for (double e : {-1.0, 1.0}) mouths.push_back({{e < 0 ? h[0] : h[2], h[1] + r.Range(16, 38)}, {e, 0}, 3.2, true});
    Tiled(Axis(), s[0], s[1], s[2], s[3], Spine);
    for (const Bulkhead& b : W.across) K.Fill(Box(b.x - .25, b.z0, b.x + .25, b.z1), 0);
    for (const PierOf& p : L.piers) { mouths.push_back({{p.at.x + r.Range(-14, 14), s[1]}, {0, -1}, r.Range(2.8, 3.8), true}); if (r.Chance(.7)) { const double e = r.Chance(.5) ? 1 : -1, u = p.at.x + e * r.Range(24, 34); mouths.push_back({{std::max(s[0] + 6, std::min(s[2] - 6, u)), s[1]}, {0, -1}, r.Range(2.4, 3), false}); } }
    for (size_t k = 0; k < L.piers.size(); ++k) Along(L.piers[k], W.cores[k]);
    for (const Gate& g : L.gates) for (const Oblong& b : kBridge) Lay(Round(g, b.u0, b.v0, b.u1, b.v1), Bridge);
  }
  void Along(const PierOf& p, const std::vector<std::pair<double, double>>& cores) {
    Tiled(p, -1.4, -p.wide / 2, p.length, p.wide / 2, Pier);
    for (const auto& c : cores) {
      K.Fill(Round(p, c.first, -p.core, c.second, p.core), 0);
      Lot l;
      l.o = p.at; l.turn = p.turn; l.u0 = c.first; l.u1 = c.second; l.v0 = -p.core; l.v1 = p.core;
      K.Split(l, 10.5, 4.6, .28, [&](const Lot& one) { const int kind = KindFor(one.W() * one.D(), true); K.AddRoom(one, kind, 0, HighOf(kind)); });
      // a wall reaches into the aisle here and there: no pier is seen from one end to the other
      const double u = c.first + (c.second - c.first) * r.Range(.2, .8), side = r.Chance(.5) ? 1 : -1;
      bool ok = r.Chance(.75);
      for (const Gate& g : L.gates) { const P2 q = p.Of(g.at); if (g.pier == static_cast<int>(&p - L.piers.data()) && q.z * side > 0) ok = ok && std::fabs(q.x - u) > 7 && std::fabs(q.x + (Dot(g.V(), p.U()) > 0 ? kMidV : -kMidV) - u) > 7; }
      if (ok) K.Fill(Round(p, u - .2, side > 0 ? p.core + 3.3 : -p.wide / 2 - .05, u + .2, side > 0 ? p.wide / 2 + .05 : -p.core - 3.3), 0);
    }
  }
  int KindFor(double size, bool pier) {
    if (storey == 0) return size > 90 ? (r.Chance(.4) ? Plant : Store) : r.Chance(.3) ? Crew : r.Chance(.25) ? Office : r.Chance(.2) ? Wash : r.Chance(.2) ? Plant : Store;
    if (size > 90) return r.Chance(.5) ? Lounge : Shop;
    return r.Chance(.34) ? Shop : r.Chance(pier ? .3 : .24) ? Lounge : r.Chance(.35) ? Wash : r.Chance(.5) ? Office : Store;
  }

  bool Lay() {
    if (storey) Above(); else Below();
    Tubes();
    const double wide = storey ? r.Range(3.0, 3.5) : r.Range(2.5, 2.9), step = r.Range(8.4, 9.8);
    S.turn = (r.Chance(.5) ? 1 : -1) * r.Range(.14, .42);
    kit::Net net(r, kWide, kLong, S.turn, step, wide, 7, W.held[storey]);
    if (!kit::Connect(K, net, mouths, storey ? 26 : 24, wide, Passage, HighOf(Passage), [&](P2 a, P2 b, double w) { S.ways.push_back({a, b, w}); })) return false;
    net.Rooms(.22, {{3, 2}, {2, 3}, {2, 2}, {2, 1}, {1, 2}, {1, 1}}, [&](const Lot& l) { const int kind = KindFor(l.W() * l.D(), false); K.AddRoom(l, kind, 0, HighOf(kind)); });
    for (const Poly& p : W.held[storey]) if (p[0].z < 190) K.kept.push_back(p);
    for (const Gate& g : L.gates) if (storey) K.kept.push_back(Round(g, -3, -3, 1, 3));
    K.stays = ByHand;
    K.Abut();
    K.Join(Doorway, 2.1, [](const kit::Space& a, const kit::Space& b, const kit::Kit&) {
      const bool hand = ByHand(a.kind) || ByHand(b.kind);
      if (hand) { // only the rooms down the middle of a pier open into it
        const bool pier = a.kind == Pier || b.kind == Pier || a.kind == Spine || b.kind == Spine, room = !ByHand(a.kind) || !ByHand(b.kind);
        const int k = ByHand(a.kind) ? b.kind : a.kind;
        return pier && room && k != Passage ? kit::Rule{1, .22, k == Shop || k == Lounge ? 1.6 : 1.0, k == Shop || k == Lounge ? 3.0 : 1.1} : kit::Rule{-1, 0, 1, 1};
      }
      const auto big = [](int k) { return k == Lounge || k == Shop; };
      const bool ways = a.kind == Passage || b.kind == Passage;
      if (big(a.kind) || big(b.kind)) return ways ? kit::Rule{.6, .5, 1.3, 2.6} : kit::Rule{1.5, .3, 1.1, 1.6};
      return ways ? kit::Rule{1, .18, 1.0, 1.1} : kit::Rule{2, .12, 1.0, 1.1};
    });
    can = K.Passable();
    const std::vector<float> walk = K.Walk(mouths[0].Front(), can, 5000);
    for (const Mouth& m : mouths) {
      if (m.node < 0) continue;
      const int c = K.NearCell(m.Front(), can);
      if (c < 0 || walk[static_cast<size_t>(c)] > 4900) return false;
    }
    Furnish();
    std::vector<P2> need;
    for (const Mouth& m : mouths) if (m.node >= 0) need.push_back(m.Front());
    if (storey) { for (const Gate& g : L.gates) need.push_back(g.At(1, 0)); for (const PierOf& p : L.piers) need.push_back(p.At(p.length - 3, 0)); for (const Desk& d : L.desks) need.push_back(d.at + P2{d.at.x > L.chutes[static_cast<size_t>(d.island)].at.x ? 1.2 : -1.2, 0}); }
    if (!F.ClearWays(need, need.size(), metro::Rope)) return false;
    can = K.Passable();
    Lamps();
    return true;
  }

  // ---------------------------------------------------------------- what stands about
  int ShapeAt(P2 q) const { return K.Open(q); }
  bool Put(int kind, P2 q, double turn, double w, double d, double h) { const int s = ShapeAt(q); return s >= 0 && F.Put(kind, q, turn, w, d, h, s); }
  void Furnish() {
    F.Begin();
    for (const Belts* b = &L.belts; b; b = nullptr) {
      for (const Line& l : b->in) for (size_t k = 1; k < l.p.size(); ++k) if ((l.p[k].y > 3) == (storey == 1) && l.p[k].y == l.p[k - 1].y) F.Hold(plan::Strip({l.p[k - 1].x, l.p[k - 1].z}, {l.p[k].x, l.p[k].z}, 2 * (kBeltHalf + kLedge) + (storey ? .1 : 1.2)));
      if (!storey) {
        for (const Line* l : {&b->feed, &b->out, &b->back}) for (size_t k = 1; k < l->p.size(); ++k) F.Hold(plan::Strip({l->p[k - 1].x, l->p[k - 1].z}, {l->p[k].x, l->p[k].z}, 3.2));
        for (const Loop& o : b->loops) F.Hold(Box(o.mid.x - Loop::r - 1.6, o.mid.z - Loop::r - 1.6, o.mid.x + Loop::r + 1.6, o.mid.z + Loop::l + Loop::r + 2));
      }
    }
    if (storey) {
      for (const Moving& m : L.walks) { const P2 e = plan::Unit(m.b - m.a); F.Hold(plan::Strip(m.a - e * 3, m.b + e * 3, 2 * kMovingHalf + 1.1)); }
      for (const Gate& g : L.gates) F.Hold(Round(g, -4.5, -1.7, .3, 1.7));
      CheckIn();
      for (const PierOf& p : L.piers) Aisles(p);
      LongHall();
    } else Baggage();
    for (const kit::Room& o : K.rooms) Inside(o);
    for (const Walk& w : S.ways) {
      const double l = plan::Length(w.b - w.a);
      const P2 e = plan::Unit(w.b - w.a);
      for (double t = r.Range(3, 14); t < l - 2; t += r.Range(9, 24)) {
        const double side = r.Chance(.5) ? 1 : -1;
        const int what = r.Int(7);
        struct Of { int kind; double w, d, h; };
        static const Of up[] = {{metro::Bin, .42, .42, .8}, {metro::Seats, 2.3, .62, .82}, {metro::Vending, .95, .75, 1.85}, {metro::Coins, 1.8, .5, 1.85}, {Planter, 1.2, .5, .5}, {Carts, 2.2, .62, 1.0}, {metro::Seats, 2.3, .62, .82}};
        static const Of down[] = {{metro::Bin, .42, .42, .8}, {metro::Crate, .9, .7, .7}, {metro::Trolley, 1.0, .6, .95}, {metro::Locker, 1.5, .5, 1.85}, {metro::Shelf, 1.6, .5, 1.85}, {Carts, 2.2, .62, 1.0}, {metro::Cabinet, .9, .4, 1.85}};
        const Of& o = (storey ? up : down)[what];
        const P2 q = w.a + e * t + plan::Left(e) * (side * (w.w / 2 - o.d / 2 - .02));
        const int s = ShapeAt(q);
        if (s < 0 || S.map.shapes[static_cast<size_t>(s)].kind != Passage || !F.Flush(q, plan::Left(e) * -side, o.w / 2 + .15)) continue;
        F.Put(o.kind, q, std::atan2(e.z, e.x) + (side > 0 ? 0 : kPi), o.w, o.d, o.h, s);
      }
    }
  }
  void CheckIn() {
    const double* h = L.hall;
    for (const Desk& d : L.desks) {
      const double x = L.chutes[static_cast<size_t>(d.island)].at.x, e = d.at.x > x ? 1 : -1;
      F.Hold(Box(std::min(x, d.at.x) - .5, d.at.z - .5, std::max(x, d.at.x) + .5, d.at.z + .5));
      Put(Counter, {x + e * 2.05, d.at.z - 1.6}, e > 0 ? -kPi / 2 : kPi / 2, 2.0, .7, 1.12);
    }
    for (double x = h[0] + 8; x < h[2] - 6; x += 12) for (double z : {h[1] + 9.5, h[3] - 5.5}) { bool ok = true; for (const Chute& c : L.chutes) ok = ok && std::fabs(c.at.x - x) > 3.6; if (ok || z < h[1] + 12) Put(Pillar, {x, z}, 0, .9, .9, HighOf(Hall)); }
    // where people would have stood in line
    for (const Chute& c : L.chutes) for (double e : {-1.0, 1.0}) {
      if (r.Chance(.3)) continue;
      const double x = c.at.x + e * r.Range(6.2, 7.2);
      for (int i = 0; i < 6; ++i) for (int j = 0; j < 2; ++j) if (!r.Chance(.12)) Put(Post, {x + e * j * 1.7, h[1] + 20 + i * 2.1}, kPi / 2, 2.1, .28, 1.0);
    }
    for (int k = 0; k < 30; ++k) { const P2 q{r.Range(h[0] + 3, h[2] - 3), r.Range(h[1] + 2, h[1] + 9)}; const int t = r.Int(5); if (t < 2) Put(metro::Seats, q, r.Chance(.5) ? 0 : kPi, 2.3, .62, .82); else if (t == 2) Put(Planter, q, 0, 1.6, .7, .55); else if (t == 3) Put(Carts, q, r.Chance(.5) ? 0 : kPi, 3.0, .62, 1.0); else Put(metro::Bin, q, 0, .42, .42, .8); }
    for (int k = 0; k < 8; ++k) { const P2 q{r.Chance(.5) ? h[0] + .5 : h[2] - .5, r.Range(h[1] + 6, h[3] - 6)}; const double t = q.x < 300 ? kPi / 2 : -kPi / 2; const int w = r.Int(3); Put(w == 0 ? metro::Vending : w == 1 ? metro::Tickets : metro::Coins, q, t, w == 0 ? .95 : w == 1 ? 1.0 : 1.8, .7, 1.85); }
    for (size_t k = 0; k + 1 < L.chutes.size(); k += 2) {
      const double x = (L.chutes[k].at.x + L.chutes[k + 1].at.x) / 2, z = h[3] + 7;
      for (int i = 0; i < 4; ++i) { const double a = x - 8 + i * 5.33; Put(Lane, {a - .5, z}, kPi / 2, 4.6, .95, 1.35); Put(Arch, {a + 1.15, z}, 0, 1.2, .5, 2.15); }
      Put(metro::Table, {x - 6.6, z + 6.6}, 0, 1.6, .8, .75); Put(metro::Bench, {x + 1, z + 6.8}, 0, 1.9, .5, .46); Put(metro::Bin, {x + 9.8, z + 8}, 0, .42, .42, .8);
    }
    for (size_t k = 0; k < L.chutes.size(); ++k) L.signs.push_back({{L.chutes[k].at.x, h[1] + 14}, 0, 1, static_cast<int>(k)});
  }
  void LongHall() {
    const double* s = L.spine;
    for (double x = s[0] + 7; x < s[2] - 5; x += 11) for (double z : {s[1] + 3.2, s[3] - 3.2}) { bool ok = true; for (const Bulkhead& b : W.across) ok = ok && std::fabs(b.x - x) > 3; for (const PierOf& p : L.piers) ok = ok && (z < 208 || std::fabs(p.at.x - x) > p.wide / 2 + 1); if (ok) Put(Pillar, {x, z}, 0, .8, .8, HighOf(Spine)); }
    for (int k = 0; k < 90; ++k) {
      const P2 q{r.Range(s[0] + 3, s[2] - 3), r.Chance(.5) ? s[1] + r.Range(.6, 1.4) : s[3] - r.Range(.8, 1.6)};
      const int t = r.Int(7);
      const double turn = q.z > (s[1] + s[3]) / 2 ? 0 : kPi;
      if (t < 3) Put(metro::Seats, q, turn, 2.3, .62, .82); else if (t == 3) Put(Planter, q, 0, 1.6, .7, .55); else if (t == 4) Put(metro::Bin, q, 0, .42, .42, .8); else if (t == 5) Put(Carts, q, turn, 3.0, .62, 1.0); else Put(metro::Vending, q, turn, .95, .75, 1.85);
    }
    for (const PierOf& p : L.piers) for (double e : {-1.0, 1.0}) L.signs.push_back({{p.at.x + e * 7, s[3] - 1.2}, kPi / 2, 1, static_cast<int>(&p - L.piers.data())});
  }
  void Aisles(const PierOf& p) {
    const double w = p.wide / 2;
    const int me = static_cast<int>(&p - L.piers.data());
    for (const Gate& g : L.gates) {
      if (g.pier != me) continue;
      const double side = p.Of(g.at).z > 0 ? 1 : -1, u = p.Of(g.at).x;
      Put(GateDesk, p.At(u + (r.Chance(.5) ? 1 : -1) * 3.3, side * (w - 1.9)), p.turn + (side > 0 ? 0 : kPi), 2.3, .8, 1.12);
      for (int k = 0; k < 3; ++k) Put(Post, p.At(u - 1.75 + 3.5 * (k % 2), side * (w - 1.3 - k / 2 * 1.6)), p.turn + kPi / 2, 1.5, .28, 1.0);
      L.signs.push_back({p.At(u, side * (w - 2.6)), p.turn + kPi / 2, 1, g.first ? 1 : 0});
      // where one waits: rows along the windows, back to back
      for (double d : {-1.0, 1.0}) {
        const int n = 2 + r.Int(4);
        for (int k = 0; k < n; ++k) for (int j = 0; j < 2; ++j) if (!r.Chance(.16)) Put(metro::Seats, p.At(u + d * (6.4 + k * 2.42), side * (w - 1.25 - j * .66)), p.turn + ((side > 0) != (j > 0) ? 0 : kPi), 2.3, .62, .82);
        if (r.Chance(.6)) Put(metro::Bin, p.At(u + d * 4.9, side * (w - .6)), p.turn, .42, .42, .8);
      }
    }
    for (double u = 6; u < p.length - 3; u += 10) for (double e : {-1.0, 1.0}) Put(Pillar, p.At(u + r.Range(-.4, .4), e * (w - .62)), p.turn, .7, .5, HighOf(Pier));
    if (p.open) for (double u = 12; u < p.length - 14; u += r.Range(5, 11)) for (double e : {-1.0, 1.0}) { const int t = r.Int(4); const P2 q = p.At(u, e * r.Range(3.0, 4.6)); if (t == 0) Put(Planter, q, p.turn, 2.2, .8, .55); else if (t < 3) Put(metro::Seats, q, p.turn + (r.Chance(.5) ? 0 : kPi), 2.3, .62, .82); else Put(Sofa, q, p.turn, 1.8, .8, .75); }
    // the end of it
    for (int k = 0; k < 9; ++k) { const int t = r.Int(4); const double v = r.Range(-w + 2.5, w - 2.5), u = p.length - r.Range(2.5, 15); const P2 q = p.At(u, v); const double a = p.turn + kPi / 2 * r.Int(4); if (t < 2) Put(metro::Seats, q, a, 2.3, .62, .82); else if (t == 2) Put(Sofa, q, a, 1.8, .8, .75); else Put(Planter, q, a, 1.6, .7, .55); }
  }
  void Baggage() {
    const double* s = L.sort, *c = L.claim;
    for (double e : {-6.6, -4.1, 4.1, 6.6}) for (double a : {1.5, 4.5, 7.5}) Put(metro::Seats, L.rail.At(a, e), L.rail.turn + kPi / 2, 2.3, .62, .82);
    for (double b : {-8.5, 8.5}) Put(metro::Bin, L.rail.At(-1.5, b), L.rail.turn, .42, .42, .8);
    for (int k = 0; k < 4; ++k) Put(metro::Trolley, L.rail.At(-13.8, -7.6 + k * .72), L.rail.turn, 1.0, .6, .95);
    for (double x = s[0] + 9; x < s[2] - 4; x += 12) for (double z : {s[1] + 21, s[1] + 38}) Put(Pillar, {x, z}, 0, .6, .6, HighOf(Sorting));
    for (int k = 0; k < 150; ++k) {
      const P2 q{r.Range(s[0] + 1.5, s[2] - 1.5), r.Range(s[1] + 13, s[3] - 1.5)};
      const int t = r.Int(6);
      const double a = kPi / 2 * r.Int(4);
      if (t < 2) Put(Carts, q, a, 3.0, 1.3, .55); else if (t == 2) Put(metro::Crate, q, a, .9, .7, .7); else if (t == 3) Put(metro::Trolley, q, a, 1.0, .6, .95); else if (t == 4) Put(Rack, q, a, 2.4, .7, 1.9); else Put(metro::Shelf, q, a, 1.8, .5, 2.0);
    }
    for (double x = c[0] + 9; x < c[2] - 4; x += 12) for (double z : {c[1] + 6, c[3] - 6}) Put(Pillar, {x, z}, 0, .7, .7, HighOf(Claim));
    for (int k = 0; k < 60; ++k) { const P2 q{r.Range(c[0] + 1, c[2] - 1), r.Range(c[1] + 1, c[3] - 1)}; const int t = r.Int(4); const double a = kPi / 2 * r.Int(4); if (t < 2) Put(Carts, q, a, 3.0, .62, 1.0); else if (t == 2) Put(metro::Seats, q, a, 2.3, .62, .82); else Put(metro::Bin, q, a, .42, .42, .8); }
    for (const Loop& o : L.belts.loops) L.signs.push_back({{o.mid.x, o.mid.z + Loop::l + 6}, 0, 0, static_cast<int>(&o - L.belts.loops)});
  }
  /** Things in rows across the middle of a room that is large enough, with gaps to walk through. */
  void Rows(const kit::Room& o, int kind, double wide, double deep, double high) {
    const Lot& l = o.lot;
    const double w = l.W(), d = l.D();
    if (std::min(w, d) < 5.0) return;
    const bool across = w < d;
    const double run = across ? w : d, far = across ? d : w;
    const int rows = std::max(1, static_cast<int>((far - 2.6) / (deep + 1.7))), each = std::max(1, static_cast<int>((run - 2.8) / (wide + .06)));
    for (int j = 0; j < rows; ++j) for (int i = 0; i < each; ++i) {
      if (r.Chance(.16)) continue;
      const double a = 1.4 + (run - 2.8) * (i + .5) / each, b = 1.3 + (far - 2.6) * (j + .5) / rows;
      const P2 q = across ? l.At(l.u0 + a, l.v0 + b) : l.At(l.u0 + b, l.v0 + a);
      F.Put(kind, q, l.turn + (across ? 0 : kPi / 2) + (r.Chance(.5) ? kPi : 0), wide, deep, high, o.shape);
    }
  }
  void Inside(const kit::Room& o) {
    const Lot& l = o.lot;
    const double w = l.W(), d = l.D(), size = w * d, less = std::min(w, d);
    if (r.Chance(.07)) return;
    const auto wall = [&](int kind, double a, double b, double c, bool corner = false) { return F.Against(kind, a, b, c, o.shape, nullptr, nullptr, corner); };
    switch (o.kind) {
      case Lounge:
        if (r.Chance(.5)) { Rows(o, metro::Seats, 2.3, .62, .82); }
        else for (int k = 0; k < 1 + static_cast<int>(size / 22); ++k) {
          const double v = r.Range(l.v0 + 1.8, l.v1 - 1.8), u = r.Range(l.u0 + 1.8, l.u1 - 1.8);
          const P2 q = l.At(u, v);
          if (F.Put(LowTable, q, l.turn, .9, .9, .42, o.shape)) for (int e = 0; e < 4; ++e) if (!r.Chance(.3)) { const double t = l.turn + e * kPi / 2; F.Put(Sofa, q + P2{-std::sin(t), std::cos(t)} * 1.15, t, 1.7, .8, .75, o.shape); }
        }
        wall(metro::Booth, std::min(3.2, less - 1.6), .7, 1.05); wall(Planter, 1.2, .5, .5, true); wall(metro::Vending, .95, .75, 1.85); wall(metro::Bin, .42, .42, .8, true);
        break;
      case Shop:
        Rows(o, Rack, 1.6, .7, 1.45);
        wall(metro::Booth, std::min(2.8, std::max(1.6, less - 1.6)), .7, 1.05);
        for (int k = 0; k < 2 + static_cast<int>(size / 12); ++k) wall(metro::Shelf, std::min(2.0, less - 1.2), .5, 2.0);
        break;
      case Office: case Crew:
        wall(metro::Desk, 1.3, .7, .76); wall(metro::Stool, .4, .4, .5);
        for (int k = 0; k < 1 + static_cast<int>(size / 14); ++k) { const int t = r.Int(3); wall(t == 0 ? metro::Locker : t == 1 ? metro::Cabinet : metro::Shelf, t == 0 ? 1.5 : t == 1 ? .9 : 1.6, .5, 1.85); }
        if (r.Chance(.6)) F.Put(metro::Table, l.Mid(), l.turn, 1.6, .8, .75, o.shape);
        if (o.kind == Crew) { wall(metro::Bench, 1.9, .5, .46); wall(metro::Locker, 1.5, .5, 1.85); }
        break;
      case Wash: {
        for (int k = 0; k < 2 + static_cast<int>(size / 14); ++k) wall(metro::Basin, .56, .46, .84);
        const int stalls = std::max(2, static_cast<int>(std::max(w, d) / 1.3) - 2);
        for (int k = 0; k < stalls; ++k) wall(metro::Stall, 1.0, 1.35, 2.05);
        wall(metro::Bin, .42, .42, .8, true);
        break;
      }
      case Plant:
        for (int k = 0; k < 2 + static_cast<int>(size / 14); ++k) { const int t = r.Int(3); wall(t == 0 ? metro::Workbench : metro::Cabinet, t == 0 ? 1.8 : .9, t == 0 ? .7 : .5, t == 0 ? .9 : 1.9); }
        if (less > 5) for (int k = 0; k < 1 + static_cast<int>(size / 40); ++k) { const double v = r.Range(l.v0 + 1.6, l.v1 - 1.6), u = r.Range(l.u0 + 1.6, l.u1 - 1.6); F.Put(metro::Crate, l.At(u, v), l.turn, 1.4, 1.0, 1.1, o.shape); }
        break;
      default:
        Rows(o, r.Chance(.7) ? static_cast<int>(metro::Shelf) : static_cast<int>(Rack), 1.8, .5, 2.0);
        for (int k = 0; k < 2 + static_cast<int>(size / 10); ++k) {
          const int t = r.Int(6);
          if (t < 2) wall(metro::Shelf, std::min(2.0, less - 1.2), .5, 2.0); else if (t == 2) wall(metro::Trolley, 1.0, .6, .95); else if (t == 3) wall(metro::Steps, .5, .8, 1.5); else if (t == 4) wall(Carts, 2.2, .62, 1.0); else wall(metro::Crate, .9, .7, .8, true);
        }
    }
  }

  void Lamps() {
    const auto row = [&](P2 a, P2 b, double apart, double y, double power, int kind, double dead) {
      const double l = plan::Length(b - a);
      const P2 e = plan::Unit(b - a);
      const int count = std::max(1, static_cast<int>(std::lround(l / apart)));
      for (int k = 0; k < count; ++k) {
        const P2 q = a + e * (l * (k + .5) / count);
        const int s = ShapeAt(q);
        const bool out = r.Chance(dead);
        const double own = r.Range(.9, 1.06);
        if (s < 0 || (kind >= 0 && S.map.shapes[static_cast<size_t>(s)].kind != kind) || F.LampNear(q, 2.4) || S.map.Clear(q, 1) < .4) continue;
        F.AddLamp(q, y, std::atan2(e.z, e.x), out ? 0 : power * own, .3);
      }
    };
    const auto high = [](int k) { return HighOf(k) - .06; };
    for (const Walk& w : S.ways) row(w.a, w.b, 4.8, high(Passage), storey ? 1.15 : .9, Passage, storey ? .04 : .12);
    if (storey) {
      const double* h = L.hall, *s = L.spine;
      for (double z = h[1] + 5; z < h[3]; z += 7.6) row({h[0] + 1, z}, {h[2] - 1, z}, 7, high(Hall), 4.6, Hall, .03);
      for (double z : {s[1] + 4, s[3] - 4}) row({s[0] + 1, z}, {s[2] - 1, z}, 6, high(Spine), 2.6, Spine, .04);
      for (size_t k = 0; k + 1 < L.chutes.size(); k += 2) { const double x = (L.chutes[k].at.x + L.chutes[k + 1].at.x) / 2; for (double z : {h[3] + 4, h[3] + 11}) row({x - 11, z}, {x + 11, z}, 5.4, high(Security), 1.6, Security, 0); }
      for (const PierOf& p : L.piers) {
        const double a = (p.core + p.wide / 2) / 2;
        for (double v : {-a, a}) row(p.At(1, v), p.At(p.length - 1, v), 6, high(Pier), 1.7, Pier, .08);
        row(p.At(1, 0), p.At(p.length - 1, 0), 6, high(Pier), 1.6, Pier, .08);
      }
    } else {
      const double* s = L.sort, *c = L.claim;
      for (double z : {-5.4, -1.8, 1.8, 5.4}) row(L.rail.At(-15, z), L.rail.At(15, z), 3.2, high(Rail), 3.4, Rail, 0);
      row(L.rail.At(-kRailLong - 12.5, 0), L.rail.At(-kRailLong, 0), 3.4, high(Stub), 1.2, Stub, 0);
      for (double z = s[1] + 6; z < s[3]; z += 8.4) row({s[0] + 2, z}, {s[2] - 2, z}, 8.6, high(Sorting), 5.2, Sorting, .1);
      for (double z = c[1] + 5; z < c[3]; z += 7.6) row({c[0] + 2, z}, {c[2] - 2, z}, 7, high(Claim), 2.0, Claim, .05);
    }
    for (const kit::Room& o : K.rooms) {
      const Lot& l = o.lot;
      const bool wide = o.kind == Lounge || o.kind == Shop;
      const int nv = std::max(1, static_cast<int>(std::lround(l.D() / 4.8)));
      const bool dark = r.Chance(wide ? .08 : storey ? .12 : .18);
      for (int j = 0; j < nv; ++j) { const double t = l.v0 + l.D() * (j + .5) / nv; row(l.At(l.u0 + .3, t), l.At(l.u1 - .3, t), 4.8, high(o.kind), dark ? 0 : wide ? 1.1 : .8, o.kind, wide ? .08 : .22); }
    }
    F.LastLamps(.42, [&](int k) { return k == Lounge || k == Shop || k == Office || k == Crew || k == Store || k == Wash || k == Plant ? high(k) : 0; });
  }
};

// ---------------------------------------------------------------------------------------------------- where it all is

bool Pairs(Level& L, Rng& r) {
  const int n = static_cast<int>(L.gates.size());
  if (n % 2) return false;
  for (int t = 0; t < 400; ++t) {
    std::vector<int> some;
    for (int k = 0; k < n; ++k) some.push_back(k);
    for (size_t k = some.size(); k > 1; --k) std::swap(some[k - 1], some[static_cast<size_t>(r.Int(static_cast<int>(k)))]);
    bool ok = true;
    while (ok && !some.empty()) { // each with the last that is far enough away
      const int a = some.back();
      some.pop_back();
      int found = -1;
      for (int k = static_cast<int>(some.size()) - 1; k >= 0 && found < 0; --k) { const Gate& p = L.gates[static_cast<size_t>(a)], &q = L.gates[static_cast<size_t>(some[static_cast<size_t>(k)])]; if (std::abs(p.pier - q.pier) >= 2 && plan::Length(p.at - q.at) > 150) found = k; }
      if (found < 0) { ok = false; break; }
      const int b = some[static_cast<size_t>(found)];
      some.erase(some.begin() + found);
      L.gates[static_cast<size_t>(a)].to = b; L.gates[static_cast<size_t>(b)].to = a;
      L.gates[static_cast<size_t>(a)].first = true; L.gates[static_cast<size_t>(b)].first = false;
    }
    if (ok) return true;
  }
  return false;
}

bool Place(Level& L, Frame& W, Rng& r) {
  const auto set = [](double (&to)[4], double a, double b, double c, double d) { to[0] = a; to[1] = b; to[2] = c; to[3] = d; };
  const double shift = r.Range(-26, 14); // of everything between the desks and the baggage claim
  set(L.hall, 180 + shift, 24, 424 + shift, 74);
  set(L.spine, 40, 200, 560, 216);
  set(L.sort, 246 + shift, 90, 394 + shift, 144);
  set(L.claim, 268 + shift, 146.3, 394 + shift, 177);
  L.rail.at = {r.Range(27, 36), r.Range(46, 150)};
  L.rail.turn = kPi;
  // ---- belts: four from the desks, one line below, the parting, and the rounds
  Belts& b = L.belts;
  const double line = 100, part = L.sort[0] + 128;
  for (int k = 0; k < kLines; ++k) {
    const double x = L.sort[0] + 12 + 29 * k;
    Chute c;
    c.at = {x, 86.5};
    c.turn = -kPi / 2;
    L.chutes.push_back(c);
    Line& l = b.in[k];
    l.To({x, kUp + kBeltHigh, 39}); l.To({x, kUp + kBeltHigh, 74.5 + kChuteFlat}); l.To({x, kBeltHigh, 86.5 - kChuteFlat}); l.To({x, kBeltHigh, line}); l.To({part, kBeltHigh, line});
    for (int j = 0; j < 9; ++j) for (double e : {-1.0, 1.0}) L.desks.push_back({{x + e * 2.05, 43.2 + j * 3.3}, k});
  }
  b.feed.To({L.sort[0] - 5, kBeltHigh, line}); b.feed.To({part, kBeltHigh, line});
  b.out.To({part, kBeltHigh, line}); b.out.To({L.sort[2] + 28, kBeltHigh, line});
  for (int k = 0; k < 3; ++k) b.loops[k].mid = {part - 38 * k, 136};
  b.back.To({part, kBeltHigh, line}); b.back.To({part, kBeltHigh, 136 - Loop::r});
  for (double e : {0.0, 1.0}) { Shutter s; s.at = {e > 0 ? L.sort[2] : L.sort[0], e > 0 ? r.Range(116, 124) : r.Range(114, 134)}; s.turn = e > 0 ? 0 : kPi; s.wide = 3.4; L.shutters.push_back(s); }
  for (const Loop& o : b.loops) for (double e : {-1.0, 1.0}) { Shutter s; s.at = {o.mid.x + e * Loop::r, L.claim[1]}; s.turn = kPi / 2; s.wide = 2 * kChuteHalf + .1; s.high = kBeltHigh + kChuteLid; s.foot = kRoundHigh; s.way = false; L.shutters.push_back(s); }
  for (const Chute& c : L.chutes) { Shutter s; s.at = {c.at.x, L.hall[3]}; s.turn = -kPi / 2; s.wide = 2 * kChuteHalf; s.high = kBeltHigh + kChuteLid; s.foot = kBeltHigh; s.storey = 1; s.way = false; L.shutters.push_back(s); }
  // ---- piers
  int left = 0;
  for (int k = 0; k < 6; ++k) {
    PierOf p;
    p.at = {80.0 + 88 * k + r.Range(-4, 4), L.spine[3]};
    p.turn = kPi / 2 - (k - 2.5) * .030 + r.Range(-.012, .012);
    p.wide = r.Range(25, 29);
    p.length = r.Range(168, 262);
    p.core = p.wide / 2 - r.Range(6.8, 7.8);
    p.open = k == left;
    L.piers.push_back(p);
  }
  left = r.Int(6);
  for (int k = 0; k < 6; ++k) L.piers[static_cast<size_t>(k)].open = k == left || k == (left + 3) % 6;
  for (int k = 0; k < 6; ++k) {
    const PierOf& p = L.piers[static_cast<size_t>(k)];
    for (double side : {-1.0, 1.0}) {
      const int n = std::max(2, static_cast<int>((p.length - 26) / 58));
      for (int j = 0; j < n; ++j) {
        Gate g;
        g.pier = k;
        g.along = 24 + (p.length - 46) * (j + r.Range(.25, .75)) / n;
        g.at = p.At(g.along, side * p.wide / 2);
        g.turn = p.turn + side * kPi / 2;
        L.gates.push_back(g);
      }
    }
  }
  if (L.gates.size() % 2) L.gates.erase(L.gates.begin() + r.Int(static_cast<int>(L.gates.size())));
  if (L.gates.size() < 28 || !Pairs(L, r)) return false;
  // the rooms down the middle, with ways across between them
  W.cores.resize(6);
  for (int k = 0; k < 6; ++k) {
    const PierOf& p = L.piers[static_cast<size_t>(k)];
    if (p.open) continue;
    for (double u = r.Range(11, 17); u < p.length - 32;) { const double to = std::min(p.length - 20, u + r.Range(13, 30)); if (!r.Chance(.12)) W.cores[static_cast<size_t>(k)].push_back({u, to}); u = to + r.Range(3.2, 5.6); }
  }
  // ---- floors that carry one, and the walls that reach into the long hall
  for (int k = 0; k < 5; ++k) {
    const double x = 124 + 88 * k + r.Range(-5, 5);
    const bool turn = r.Chance(.5);
    W.across.push_back({x, turn ? 199.9 : 207.2, turn ? 208.8 : 216.1});
    W.across.push_back({x + (r.Chance(.5) ? 5.5 : -5.5), turn ? 207.2 : 199.9, turn ? 216.1 : 208.8});
  }
  const auto two = [&](P2 m, P2 e, double half) { const P2 v = plan::Left(e) * .92; L.walks.push_back({m - e * half + v, m + e * half + v}); L.walks.push_back({m + e * half - v, m - e * half - v}); };
  for (int k = r.Int(2); k < 6; k += 2) two({L.piers[static_cast<size_t>(k)].at.x, 208}, {1, 0}, r.Range(19, 25));
  for (const PierOf& p : L.piers) if (p.open) for (double u = 16; u + 40 < p.length - 20;) { const double l = std::min(46.0, p.length - 20 - u); two(p.At(u + l / 2, 0), p.U(), l / 2); u += l + 7; }
  // ---- where no way may go
  std::vector<Poly>& down = W.held[0], &up = W.held[1];
  const auto both = [&](const Poly& q) { down.push_back(q); up.push_back(q); };
  both(Round(L.rail, -kRailLong - 13.4, -kRailWide - .4, kRailLong + 9, kRailWide + .4));
  both(Box(-1, L.spine[1] - .4, kWide + 1, kLong + 1));
  down.push_back(Box(L.sort[0] - .4, L.sort[1] - 4, L.sort[2] + .4, L.claim[1]));
  down.push_back(Box(L.sort[0] - 6, 98.6, L.sort[0], 101.4));
  down.push_back(Box(L.sort[2], 98.6, L.sort[2] + 30.4, 101.4));
  down.push_back(Box(L.claim[0] - .4, L.sort[3], L.claim[2] + .4, L.claim[3] + .4));
  for (const Chute& c : L.chutes) both(Box(c.at.x - kChuteHalf - .5, 73, c.at.x + kChuteHalf + .5, 92));
  up.push_back(Box(L.hall[0] - .4, -1, L.hall[2] + .4, L.hall[3] + .4));
  for (int k = 0; k + 1 < kLines; k += 2) { const double x = (L.chutes[static_cast<size_t>(k)].at.x + L.chutes[static_cast<size_t>(k) + 1].at.x) / 2; up.push_back(Box(x - 11.4, L.hall[3], x + 11.4, L.hall[3] + 16.4)); }
  // ---- stairs; not right before the openings of the halls
  std::vector<Poly> before[2];
  before[1].push_back(Box(L.hall[0] - 16, L.hall[1], L.hall[0], L.hall[3])); before[1].push_back(Box(L.hall[2], L.hall[1], L.hall[2] + 16, L.hall[3]));
  before[1].push_back(Box(L.hall[0], L.hall[3], L.hall[2], L.hall[3] + 32)); before[1].push_back(Box(0, L.spine[1] - 16, kWide, L.spine[1]));
  before[0].push_back(Box(L.sort[0] - 14, L.sort[1], L.sort[2] + 14, L.claim[3] + 14)); before[0].push_back(Round(L.rail, -kRailLong, -kRailWide - 12, kRailLong, kRailWide + 12));
  const auto Free = [&](const Poly& p, int s, double edge) {
    for (P2 q : p) if (q.x < edge || q.z < edge || q.x > kWide - edge || q.z > L.spine[1] - 4) return false;
    for (const Poly& o : W.held[s]) if (plan::Meet(p, o)) return false;
    for (const Poly& o : before[s]) if (plan::Meet(p, o)) return false;
    return true;
  };
  for (int t = 0; t < 9000 && L.stairs.size() < 15; ++t) {
    Stairs s;
    const double x = t < 2500 && L.stairs.empty() ? L.rail.at.x + r.Range(20, 70) : r.Range(12, kWide - 12), y = t < 2500 && L.stairs.empty() ? L.rail.at.z + r.Range(-40, 40) : r.Range(14, 194);
    s.foot = {x, y};
    s.turn = r.Range(-kPi, kPi);
    s.wide = r.Range(2.3, 2.8);
    s.still = r.Chance(.5);
    const Axis f{s.foot, s.turn};
    const Poly tube = Round(f, 0, -s.wide / 2 - .4, kStairsLong, s.wide / 2 + .4), foot = Round(f, -7, -2, 0, 2), head = Round(f, kStairsLong, -2, kStairsLong + 7, 2);
    bool ok = Free(tube, 0, 5) && Free(tube, 1, 5) && Free(foot, 0, 7) && Free(head, 1, 7);
    for (const Stairs& o : L.stairs) ok = ok && plan::Length(o.foot - s.foot) > 34;
    if (!ok) continue;
    both(Round(f, .02, -s.wide / 2 - .35, kStairsLong - .02, s.wide / 2 + .35));
    L.stairs.push_back(s);
  }
  return L.stairs.size() >= 12;
}

/** Cases that nobody came back for, and how far it is on foot. */
bool Cases(Level& L, Builder& down, Builder& up, Rng& r) {
  constexpr double most = 5000;
  // on foot from where one begins, over both storeys, until nothing gets nearer
  std::vector<float> below = down.K.Walk(L.rail.at, down.can, most), above(up.can.size(), 1e9f);
  std::vector<double> foot(L.stairs.size(), 1e9), head = foot;
  const auto at = [](Builder& b, const std::vector<float>& w, P2 q) { const int c = b.K.NearCell(q, b.can); return c < 0 ? 1e9 : static_cast<double>(w[static_cast<size_t>(c)]); };
  for (int t = 0; t < 3; ++t) {
    bool better = false;
    for (size_t k = 0; k < L.stairs.size(); ++k) {
      const P2 q = L.stairs[k].At(kStairsLong + 1.2, 0);
      const double from = at(down, below, L.stairs[k].At(-1.2, 0));
      if (from > most || at(up, above, q) < from + 14) continue;
      const std::vector<float> w = up.K.Walk(q, up.can, most);
      for (size_t c = 0; c < above.size(); ++c) above[c] = std::min(above[c], w[c] + static_cast<float>(from + 14));
      better = true;
    }
    for (size_t k = 0; k < L.stairs.size(); ++k) {
      const P2 q = L.stairs[k].At(-1.2, 0);
      const double from = at(up, above, L.stairs[k].At(kStairsLong + 1.2, 0));
      if (from > most || at(down, below, q) <= from + 14) continue;
      const std::vector<float> w = down.K.Walk(q, down.can, most);
      for (size_t c = 0; c < below.size(); ++c) below[c] = std::min(below[c], w[c] + static_cast<float>(from + 14));
      better = true;
    }
    if (!better) break;
  }
  L.walk = 1e9;
  for (const Desk& d : L.desks) L.walk = std::min(L.walk, at(up, above, d.at + P2{d.at.x > L.chutes[static_cast<size_t>(d.island)].at.x ? 1.2 : -1.2, 0}));
  for (const Gate& g : L.gates) if (at(up, above, g.At(1, 0)) > most) return false;
  for (const PierOf& p : L.piers) if (at(up, above, p.At(p.length - 3, 0)) > most) return false;
  if (at(down, below, {L.claim[0] + 3, L.claim[1] + 20}) > most) return false;
  // ---- cases
  const auto put = [&](Builder& b, int storey, P2 q, double close, double wide) {
    const std::vector<float>& w = storey ? above : below;
    const int s = b.K.Open(q), c = b.K.CellOf(q);
    if (s < 0 || c < 0 || static_cast<double>(w[static_cast<size_t>(c)]) > most) return false;
    const double room = b.S.map.Clear(q, 6);
    if (room < close || room > wide) return false;
    for (const plan::Prop& o : b.S.map.props) if (std::fabs(o.x - q.x) + std::fabs(o.z - q.z) < 5 && plan::Inside(o.Foot(.36), q)) return false;
    for (const Case& o : L.cases) if (o.storey == storey && plan::Length(o.at - q) < 1.3) return false;
    double off;
    if (storey) { for (const Line& l : L.belts.in) { l.Near(q, &off); if (off < 2.9 && q.z < 88) return false; } for (const Moving& m : L.walks) if (plan::SegmentDistance(q, m.a, m.b) < 1.4) return false; for (const Gate& g : L.gates) if (plan::Length(g.at - q) < 3.2) return false; }
    else for (const Loop& l : L.belts.loops) { l.Near(q, &off); if (off < 1.7) return false; }
    Case o;
    o.at = q; o.storey = storey;
    o.turn = r.Range(-kPi, kPi);
    o.look = r.Int(1 << 24);
    L.cases.push_back(o);
    return true;
  };
  int near = 0;
  for (int k = 0; k < 4000 && near < 8; ++k) { const double x = r.Range(L.hall[0] + 2, L.hall[2] - 2), z = r.Range(L.hall[1] + 3, L.hall[3] - 2); near += put(up, 1, {x, z}, .5, 60); }
  for (const PierOf& p : L.piers) for (int k = 0; k < 400; ++k) if (put(up, 1, p.At(p.length - r.Range(1.2, 9), r.Range(-.42, .42) * p.wide), .5, 60)) break; // one at the far end of each pier
  for (int k = 0; k < 40000 && L.cases.size() < 58; ++k) {
    const int s = r.Chance(.72) ? 1 : 0;
    const double x = r.Range(4, kWide - 4), z = r.Range(8, s ? kLong - 6 : 198);
    Builder& b = s ? up : down;
    const int o = b.K.Open({x, z});
    if (o < 0) continue;
    const int kind = b.S.map.shapes[static_cast<size_t>(o)].kind;
    if (kind != Pier && kind != Spine && kind != Lounge && kind != Passage && kind != Claim) continue;
    if (kind == Passage && !r.Chance(.35)) continue;
    put(b, s, {x, z}, .36, kind == Passage ? .6 : 1.6);
  }
  return near >= 6 && L.cases.size() > 30;
}

} // namespace

bool Build(Level& out, uint32_t seed, const Each& each) {
  for (uint32_t t = 0; t < 14; ++t) {
    out = Level();
    out.seed = seed;
    Rng r(Hash(seed, 11, 1000 + t));
    Frame frame;
    if (!Place(out, frame, r)) continue;
    std::unique_ptr<Builder> b[2];
    Level lone[2]; // each storey into one of its own, so that both can be laid out at the same time
    uint8_t good[2] = {0, 0};
    each(2, [&](int s) {
      lone[s] = out;
      lone[s].storeys[s].map.w = kWide; lone[s].storeys[s].map.d = kLong;
      b[s].reset(new Builder(lone[s], frame, s, Hash(seed, static_cast<uint32_t>(s), 1100 + t)));
      good[s] = b[s]->Lay();
    });
    if (!good[0] || !good[1]) continue;
    if (!Cases(out, *b[0], *b[1], r)) continue;
    if (out.walk < 170 || out.walk > 1500) continue;
    each(2, [&](int s) { lone[s].storeys[s].map.Group(); });
    for (int s = 0; s < 2; ++s) { out.storeys[s] = std::move(lone[s].storeys[s]); out.signs.insert(out.signs.end(), lone[s].signs.begin(), lone[s].signs.end()); }
    return true;
  }
  return false;
}

uint64_t PrintOf(const Level& l) {
  uint64_t h = 1469598103934665603ull;
  const auto mix = [&](double v) { h = (h ^ static_cast<uint64_t>(static_cast<int64_t>(std::llround(v * 1000)))) * 1099511628211ull; };
  for (const PierOf& p : l.piers) { mix(p.at.x); mix(p.turn); mix(p.length); mix(p.wide); }
  for (const Gate& g : l.gates) { mix(g.at.x); mix(g.at.z); mix(g.to); }
  for (const Stairs& s : l.stairs) { mix(s.foot.x); mix(s.foot.z); mix(s.turn); }
  for (const Case& c : l.cases) { mix(c.at.x); mix(c.at.z); }
  for (const Storey& s : l.storeys) { mix(static_cast<double>(s.map.shapes.size())); mix(static_cast<double>(s.map.sides.size())); mix(static_cast<double>(s.map.props.size())); mix(static_cast<double>(s.map.lamps.size())); }
  mix(l.rail.at.x); mix(l.rail.at.z); mix(l.walk);
  return h;
}

} // namespace port
} // namespace yr
