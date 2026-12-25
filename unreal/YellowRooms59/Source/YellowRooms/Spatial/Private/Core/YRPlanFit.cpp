#include "YRPlanFit.h"

#include <algorithm>
#include <cmath>

namespace yr {
namespace kit {

int Fitter::LongestWall(int shape, double least, P2* at, P2* n) const {
  int best = -1;
  double most = least;
  for (size_t k = 0; k < M.sides.size(); ++k) {
    const plan::Side& s = M.sides[k];
    if (s.shape != shape || s.y0 > 0) continue;
    const double l = plan::Length(s.b - s.a);
    if (l > most) { most = l; best = static_cast<int>(k); *at = (s.a + s.b) * .5; *n = s.n; }
  }
  return best;
}

bool Fitter::Flush(P2 at, P2 n, double half) const {
  for (double t : {-half, 0.0, half}) { const P2 q = at + plan::Left(n) * t; if (M.FloorAt(q + n * .05) < 0 || M.FloorAt(q - n * .02) >= 0) return false; }
  return true;
}

// ------------------------------------------------------------------ things
template <class Fn> void Fitter::FootBins(const Poly& p, Fn fn) const {
  double x0 = 1e9, x1 = -1e9, z0 = 1e9, z1 = -1e9;
  for (P2 q : p) { x0 = std::min(x0, q.x); x1 = std::max(x1, q.x); z0 = std::min(z0, q.z); z1 = std::max(z1, q.z); }
  for (int j = std::max(0, static_cast<int>(z0 / kFootBin)); j <= std::min(fz_ - 1, static_cast<int>(z1 / kFootBin)); ++j)
    for (int i = std::max(0, static_cast<int>(x0 / kFootBin)); i <= std::min(fx_ - 1, static_cast<int>(x1 / kFootBin)); ++i) fn(static_cast<size_t>(j) * static_cast<size_t>(fx_) + static_cast<size_t>(i));
}

void Fitter::Begin() {
  fx_ = static_cast<int>(M.w / kFootBin) + 1;
  fz_ = static_cast<int>(M.d / kFootBin) + 1;
  feet_.assign(static_cast<size_t>(fx_) * fz_, {});
  walls_.assign(M.shapes.size(), {});
  for (size_t k = 0; k < M.sides.size(); ++k) if (M.sides[k].y0 <= 0) walls_[static_cast<size_t>(M.sides[k].shape)].push_back(static_cast<int>(k));
  for (const Gap& g : K.gaps) {
    Hold(plan::Strip(g.a - g.n * 1.15, g.a, g.w + .35));
    Hold(plan::Strip(g.b, g.b + g.n * 1.15, g.w + .35));
  }
  for (const plan::Fold& f : M.folds) for (double e : {-1.0, 1.0}) Hold(plan::Strip(plan::FromFold(f, {e * plan::kFoldMouth, e * plan::kFoldPitch}), plan::FromFold(f, {e * (plan::kFoldMouth + 3), e * plan::kFoldPitch}), plan::kFoldWidth));
}

void Fitter::Hold(const Poly& p) { FootBins(p, [&](size_t b) { feet_[b].push_back(p); }); }

bool Fitter::Stands(const Poly& p, int shape) const {
  const P2 c = (p[0] + p[2]) * .5;
  const auto Same = [&](P2 q) {
    const int s = M.FloorAt(q);
    return s == shape || (s >= 0 && together && together(M.shapes[static_cast<size_t>(s)].kind) && together(M.shapes[static_cast<size_t>(shape)].kind));
  };
  const double step = together && together(M.shapes[static_cast<size_t>(shape)].kind) ? .05 : apart; // a fence is thin
  for (size_t k = 0; k < p.size(); ++k) {
    const P2 a = p[k] + (c - p[k]) * .006, b = p[(k + 1) % p.size()] + (c - p[(k + 1) % p.size()]) * .006;
    const int n = std::max(1, static_cast<int>(plan::Length(b - a) / step));
    for (int i = 0; i < n; ++i) if (!Same(a + (b - a) * (static_cast<double>(i) / n))) return false;
  }
  if (!Same(c)) return false;
  for (size_t k = 0; k < p.size(); ++k) { // a sliver of wall between two samples
    const P2 a = plan::Unit(p[(k + 1) % p.size()] - p[k]), b = plan::Unit(p[(k + p.size() - 1) % p.size()] - p[k]);
    if (!Same(p[k] + (a + b) * .02) || !Same(p[k] + (a + b) * .035)) return false;
  }
  bool hit = false;
  FootBins(p, [&](size_t b) { for (const Poly& o : feet_[b]) hit = hit || plan::Meet(p, o); });
  return !hit;
}

bool Fitter::Put(int kind, P2 at, double turn, double w, double d, double h, int shape, bool flat) {
  const Poly foot = plan::Oblong(at, w, d, turn);
  if (!Stands(foot, shape) || (unfit && unfit(foot))) return false;
  if (!flat) Hold(foot);
  plan::Prop p;
  p.kind = kind;
  p.x = at.x;
  p.z = at.z;
  p.turn = turn;
  p.w = w;
  p.d = d;
  p.h = h;
  p.look = Hash(seed, static_cast<uint32_t>(M.props.size()), 90);
  p.shape = shape;
  M.props.push_back(p);
  return true;
}

bool Fitter::Against(int kind, double w, double d, double h, int shape, P2* at, double* turn, bool corner) {
  const std::vector<int>& walls = Walls(shape);
  for (int t = 0; t < 14 && !walls.empty(); ++t) {
    const plan::Side& s = M.sides[static_cast<size_t>(walls[static_cast<size_t>(r.Int(static_cast<int>(walls.size())))])];
    const double l = plan::Length(s.b - s.a);
    if (l < w + .06) continue;
    const P2 e = plan::Unit(s.b - s.a);
    const double slack = l - w - .06, a = corner || r.Chance(.35) ? (r.Chance(.5) ? 0 : slack) : r() * slack;
    const P2 q = s.a + e * (.03 + w / 2 + a) + s.n * (d / 2 + .03);
    const P2 v = s.n * -1, u{v.z, -v.x};
    const double tn = std::atan2(u.z, u.x);
    if (!Put(kind, q, tn, w, d, h, shape)) continue;
    if (at) *at = q;
    if (turn) *turn = tn;
    return true;
  }
  return false;
}

bool Fitter::ClearWays(std::vector<P2> need, size_t must, int flatKind) {
  for (const Gap& g : K.gaps) { need.push_back(g.a - g.n * .6); need.push_back(g.b + g.n * .6); }
  for (const plan::Fold& f : M.folds) for (double e : {-1.0, 1.0}) need.push_back(plan::FromFold(f, {e * (.4 - plan::kFoldMouth), -plan::kFoldPitch * e}));
  const std::vector<uint8_t> bare = K.Passable();
  std::vector<int> part, todo;
  struct Extent { int i0, i1, j0, j1; };
  std::vector<Extent> extent; // by part, in cells
  int parts = 0;
  const auto Flood = [&](const std::vector<uint8_t>& can, int from) { // a run of a row at a time
    const int id = parts++;
    Extent x{K.nx, -1, K.nz, -1};
    const auto Free = [&](int c) { return can[static_cast<size_t>(c)] && part[static_cast<size_t>(c)] < 0; };
    todo.assign(1, from);
    while (!todo.empty()) {
      int a = todo.back();
      todo.pop_back();
      if (!Free(a)) continue;
      int b = a;
      while (Free(a - 1)) --a;
      while (Free(b + 1)) ++b;
      for (int c = a; c <= b; ++c) part[static_cast<size_t>(c)] = id;
      const int j = a / K.nx;
      x = {std::min(x.i0, a - j * K.nx), std::max(x.i1, b - j * K.nx), std::min(x.j0, j), std::max(x.j1, j)};
      for (int row : {-K.nx, K.nx}) for (int c = a; c <= b; ++c) if (Free(c + row) && (c == b || !Free(c + row + 1))) todo.push_back(c + row);
    }
    extent.resize(static_cast<size_t>(id));
    extent.push_back(x);
  };
  // whether a round of that size about a thing may reach any part but the first
  const auto NearOther = [&](const plan::Prop& p, double grow) {
    const double reach = std::hypot(p.w, p.d) / 2 + 2 * grow + kCell;
    const int i0 = static_cast<int>((p.x - reach) / kCell), i1 = static_cast<int>((p.x + reach) / kCell) + 1, j0 = static_cast<int>((p.z - reach) / kCell), j1 = static_cast<int>((p.z + reach) / kCell) + 1;
    for (size_t k = 1; k < extent.size(); ++k) if (i0 <= extent[k].i1 && i1 >= extent[k].i0 && j0 <= extent[k].j1 && j1 >= extent[k].j0) return true;
    return false;
  };
  { // a doorway too tight for a body is no loss
    part.assign(bare.size(), -1);
    const int from = K.NearCell(need[0], bare);
    if (from < 0) return false;
    Flood(bare, from);
    size_t kept = 0;
    for (size_t k = 0; k < need.size(); ++k) { const int c = K.NearCell(need[k], bare); if (k < must || (c >= 0 && part[static_cast<size_t>(c)] == 0)) need[kept++] = need[k]; }
    need.resize(kept);
  }
  // how many things stand on each cell, and where a foot fits between them
  std::vector<uint8_t> on(bare.size(), 0), can = bare;
  const auto Stand = [&](const plan::Prop& p, int by) {
    if (p.kind == flatKind) return;
    K.Over(p.Foot(kFit), [&](int c) {
      uint8_t& n = on[static_cast<size_t>(c)];
      n = static_cast<uint8_t>(n + by);
      can[static_cast<size_t>(c)] = bare[static_cast<size_t>(c)] && !n;
    });
  };
  for (const plan::Prop& p : M.props) Stand(p, 1);
  size_t before = M.props.size() + 1;
  for (int round = 0; round < 60; ++round) {
    const bool stuck = M.props.size() == before; // nothing stood between two parts the last time
    before = M.props.size();
    // which parts there are now
    part.assign(can.size(), -1);
    parts = 0;
    bool all = true;
    std::vector<uint8_t> empty(M.shapes.size(), 0), here(M.shapes.size(), 0), beyond(M.shapes.size(), 0);
    for (size_t k = 0; k < need.size(); ++k) {
      const int c = K.NearCell(need[k], can), o = K.Open(need[k]);
      if (c >= 0 && part[static_cast<size_t>(c)] < 0) Flood(can, c);
      const bool in = c >= 0 && part[static_cast<size_t>(c)] == 0;
      all = all && in;
      if (o < 0) continue;
      if (c < 0 && round > 1) empty[static_cast<size_t>(o)] = 1; // no foot fits before this doorway
      (in ? here : beyond)[static_cast<size_t>(o)] = 1;
    }
    if (all) return true;
    // a room that stays in two parts loses everything; one that merely lies beyond another keeps what it has
    if (stuck) {
      bool any = false;
      for (size_t k = 0; k < empty.size(); ++k) if (here[k] && beyond[k]) { empty[k] = 1; any = true; }
      if (!any) for (size_t k = 0; k < empty.size(); ++k) if (beyond[k]) empty[k] = 1;
    }
    std::vector<plan::Prop> keep, gone;
    for (const plan::Prop& p : M.props) {
      if (p.kind != flatKind && empty[static_cast<size_t>(p.shape)]) { gone.push_back(p); continue; }
      bool one = false, other = false;
      const double grow = .9 + .15 * std::min(round, 5);
      if (p.kind != flatKind && NearOther(p, grow)) K.Over(p.Foot(grow), [&](int c) { const int q = part[static_cast<size_t>(c)]; if (q == 0) one = true; else if (q > 0) other = true; });
      (one && other ? gone : keep).push_back(p);
    }
    if (stuck && keep.size() == M.props.size()) {
      // What is in the way stands where none of the points is: the way with the least in it, from every point that
      // is cut off to the part that counts, and whatever stands on that way goes.
      std::vector<uint8_t> path(can.size(), 0), done(parts > 0 ? static_cast<size_t>(parts) : 1, 0);
      std::vector<int> came(can.size(), -1);
      for (P2 q : need) {
        const int s = K.NearCell(q, bare);
        if (s < 0) return false;
        const int own = part[static_cast<size_t>(s)];
        if (own == 0 || path[static_cast<size_t>(s)] || (own > 0 && done[static_cast<size_t>(own)])) continue;
        if (own > 0) done[static_cast<size_t>(own)] = 1;
        std::vector<int> now{s}, next, seen{s};
        came[static_cast<size_t>(s)] = s;
        int end = -1;
        while (end < 0 && !(now.empty() && next.empty())) {
          if (now.empty()) now.swap(next);
          const int c = now.back();
          now.pop_back();
          if (part[static_cast<size_t>(c)] == 0) { end = c; break; }
          for (int o : {c - 1, c + 1, c - K.nx, c + K.nx}) {
            if (!bare[static_cast<size_t>(o)] || came[static_cast<size_t>(o)] >= 0) continue;
            came[static_cast<size_t>(o)] = c;
            seen.push_back(o);
            (can[static_cast<size_t>(o)] ? now : next).push_back(o);
          }
        }
        for (int c = end; c >= 0; c = came[static_cast<size_t>(c)]) { path[static_cast<size_t>(c)] = 1; if (c == s) break; }
        for (int c : seen) came[static_cast<size_t>(c)] = -1;
      }
      keep.clear();
      for (const plan::Prop& p : M.props) {
        bool hit = false;
        if (p.kind != flatKind) K.Over(p.Foot(kFit), [&](int c) { hit = hit || path[static_cast<size_t>(c)]; });
        (hit ? gone : keep).push_back(p);
      }
      if (keep.size() == M.props.size()) return false;
    }
    for (const plan::Prop& p : gone) Stand(p, -1);
    M.props = keep;
  }
  return false;
}

// ------------------------------------------------------------------ lamps
size_t Fitter::LampBin(P2 q) const {
  return static_cast<size_t>(std::min(lx_ - 1, std::max(0, static_cast<int>(q.x / kLampBin)))) + static_cast<size_t>(lx_) * static_cast<size_t>(std::min(lz_ - 1, std::max(0, static_cast<int>(q.z / kLampBin))));
}

bool Fitter::LampNear(P2 q, double within) const {
  if (lamps_.empty()) return false;
  for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i) for (int k : lamps_[LampBin(q + P2{i * kLampBin, j * kLampBin})]) if (std::hypot(M.lamps[static_cast<size_t>(k)].x - q.x, M.lamps[static_cast<size_t>(k)].z - q.z) < within) return true;
  return false;
}

void Fitter::LastLamps(double power, const std::function<double(int)>& hangs) {
  std::vector<std::vector<int>> of(M.shapes.size());
  for (size_t k = 0; k < M.lamps.size(); ++k) if (M.lamps[k].shape >= 0) of[static_cast<size_t>(M.lamps[k].shape)].push_back(static_cast<int>(k));
  for (size_t s = 0; s < M.shapes.size(); ++s) {
    const plan::Shape& o = M.shapes[s];
    const double y = o.solid ? 0 : hangs(o.kind);
    if (y <= 0) continue;
    bool lit = false;
    for (int k : of[s]) lit = lit || M.lamps[static_cast<size_t>(k)].power > 0;
    if (lit) continue;
    P2 lo{1e18, 1e18}, hi{-1e18, -1e18};
    for (const P2& q : o.p) { lo = {std::min(lo.x, q.x), std::min(lo.z, q.z)}; hi = {std::max(hi.x, q.x), std::max(hi.z, q.z)}; }
    const P2 mid = (lo + hi) * .5;
    int best = -1;
    for (int k : of[s]) if (best < 0 || plan::Length(P2{M.lamps[static_cast<size_t>(k)].x, M.lamps[static_cast<size_t>(k)].z} - mid) < plan::Length(P2{M.lamps[static_cast<size_t>(best)].x, M.lamps[static_cast<size_t>(best)].z} - mid)) best = k;
    if (best >= 0) { M.lamps[static_cast<size_t>(best)].power = power; continue; }
    double most = .35;
    P2 at = mid;
    for (int j = 1; j < 8; ++j) for (int i = 1; i < 8; ++i) {
      const P2 q{lo.x + (hi.x - lo.x) * i / 8, lo.z + (hi.z - lo.z) * j / 8};
      if (M.FloorAt(q) != static_cast<int>(s)) continue;
      const double room = M.Clear(q, 3) - .15 * plan::Length(q - mid);
      if (room > most) { most = room; at = q; }
    }
    if (most > .35) AddLamp(at, y, o.p.size() > 1 ? std::atan2(o.p[1].z - o.p[0].z, o.p[1].x - o.p[0].x) : 0, power, 0);
  }
}

plan::Lamp* Fitter::AddLamp(P2 q, double y, double turn, double power, double room) {
  if (lamps_.empty()) {
    lx_ = static_cast<int>(M.w / kLampBin);
    lz_ = static_cast<int>(std::ceil(M.d / kLampBin));
    lamps_.assign(static_cast<size_t>(lx_) * lz_, {});
  }
  const int s = M.FloorAt(q);
  if (s < 0) return nullptr;
  const double high = M.shapes[static_cast<size_t>(s)].height;
  if (room > 0) for (int k = 0; k < 4; ++k) if (std::abs(M.HeightAt(q + P2{std::cos(k * kPi / 2), std::sin(k * kPi / 2)} * room) - high) > .01) return nullptr;
  plan::Lamp l;
  l.x = q.x;
  l.z = q.z;
  l.y = y;
  l.turn = turn;
  l.power = power;
  l.shape = s;
  l.key = Hash(seed, static_cast<uint32_t>(M.lamps.size()), 71);
  lamps_[LampBin(q)].push_back(static_cast<int>(M.lamps.size()));
  M.lamps.push_back(l);
  return &M.lamps.back();
}

bool Fitter::MiddleOf(const Room& o, P2* at) {
  *at = o.lot.Mid();
  if (M.FloorAt(*at) == o.shape && M.Clear(*at, .8) >= .55) return true;
  double most = .4;
  bool any = false;
  for (int k = 0; k < 24; ++k) {
    const double v = r(), u = r();
    const P2 q = o.lot.At(o.lot.u0 + o.lot.W() * u, o.lot.v0 + o.lot.D() * v);
    if (M.FloorAt(q) != o.shape) continue;
    const double c = M.Clear(q, 2);
    if (c > most) { most = c; *at = q; any = true; }
  }
  return any;
}

std::vector<Gap> Fitter::Doorways() const {
  std::vector<Gap> out;
  for (const Gap& g : K.gaps) {
    bool whole = M.FloorAt(g.a - g.n * .1) >= 0 && M.FloorAt(g.b + g.n * .1) >= 0; // something may have been set across it since
    for (double t = .02; t < 1 && whole; t += .16) for (double e : {-.49, 0.0, .49}) whole = whole && M.FloorAt(g.a + (g.b - g.a) * t + plan::Left(g.n) * (e * g.w)) >= 0;
    if (whole) out.push_back(g);
  }
  return out;
}

// ------------------------------------------------------------------ what stands before the walls
bool Fronts(const Poly& foot, P2 at, P2 n, double half) {
  const P2 e = plan::Left(n);
  double t0 = 1e9, t1 = -1e9, out = 1e9;
  for (P2 q : foot) { const double t = plan::Dot(q - at, e); t0 = std::min(t0, t); t1 = std::max(t1, t); out = std::min(out, plan::Dot(q - at, n)); }
  return out > -.15 && out < .35 && t1 > -half && t0 < half;
}
Standing::Standing(const plan::Plan& m, const std::function<double(const plan::Prop&)>& top) {
  for (const plan::Prop& p : m.props) if (const double h = top(p); h > 0) by_.push_back({p.x, p.Foot(), h});
  std::sort(by_.begin(), by_.end(), [](const One& a, const One& b) { return a.x < b.x; });
}
bool Standing::Hides(P2 at, P2 n, double half, double y) const {
  constexpr double kReach = 3; // m: the middle of what stands before a place is no farther away
  auto k = std::lower_bound(by_.begin(), by_.end(), at.x - kReach, [](const One& a, double x) { return a.x < x; });
  for (; k != by_.end() && k->x < at.x + kReach; ++k) if (k->top > y && Fronts(k->foot, at, n, half)) return true;
  return false;
}

} // namespace kit
} // namespace yr
