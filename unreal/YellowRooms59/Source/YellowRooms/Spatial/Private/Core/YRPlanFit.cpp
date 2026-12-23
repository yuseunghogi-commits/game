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
  for (size_t k = 0; k < p.size(); ++k) {
    const P2 a = p[k] + (c - p[k]) * .006, b = p[(k + 1) % p.size()] + (c - p[(k + 1) % p.size()]) * .006;
    const int n = std::max(1, static_cast<int>(plan::Length(b - a) / .35));
    for (int i = 0; i < n; ++i) if (M.FloorAt(a + (b - a) * (static_cast<double>(i) / n)) != shape) return false;
  }
  if (M.FloorAt(c) != shape) return false;
  bool hit = false;
  FootBins(p, [&](size_t b) { for (const Poly& o : feet_[b]) hit = hit || plan::Meet(p, o); });
  return !hit;
}

bool Fitter::Put(int kind, P2 at, double turn, double w, double d, double h, int shape, bool flat) {
  const Poly foot = plan::Oblong(at, w, d, turn);
  if (!Stands(foot, shape)) return false;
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
  { // a doorway too tight for a body is no loss
    const std::vector<float> d = K.Walk(need[0], bare, 6000);
    size_t kept = 0;
    for (size_t k = 0; k < need.size(); ++k) { const int c = K.NearCell(need[k], bare); if (k < must || (c >= 0 && d[static_cast<size_t>(c)] < 1e8f)) need[kept++] = need[k]; }
    need.resize(kept);
  }
  size_t before = M.props.size() + 1;
  for (int round = 0; round < 60; ++round) {
    const bool stuck = M.props.size() == before; // nothing stood between two parts the last time
    before = M.props.size();
    std::vector<uint8_t> can = bare;
    for (const plan::Prop& p : M.props) if (p.kind != flatKind) K.Over(p.Foot(kFit), [&](int c) { can[static_cast<size_t>(c)] = 0; });
    // which parts there are now
    std::vector<int> part(can.size(), -1), todo;
    int parts = 0;
    const auto Flood = [&](int from) {
      const int id = parts++;
      part[static_cast<size_t>(from)] = id;
      todo.assign(1, from);
      while (!todo.empty()) {
        const int c = todo.back();
        todo.pop_back();
        for (int o : {c - 1, c + 1, c - K.nx, c + K.nx}) if (can[static_cast<size_t>(o)] && part[static_cast<size_t>(o)] < 0) { part[static_cast<size_t>(o)] = id; todo.push_back(o); }
      }
    };
    bool all = true;
    std::vector<uint8_t> empty(M.shapes.size(), 0), here(M.shapes.size(), 0), beyond(M.shapes.size(), 0);
    for (size_t k = 0; k < need.size(); ++k) {
      const int c = K.NearCell(need[k], can), o = K.Open(need[k]);
      if (c >= 0 && part[static_cast<size_t>(c)] < 0) Flood(c);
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
    std::vector<plan::Prop> keep;
    for (const plan::Prop& p : M.props) {
      if (p.kind != flatKind && empty[static_cast<size_t>(p.shape)]) continue;
      bool one = false, other = false;
      if (p.kind != flatKind) K.Over(p.Foot(.9 + .15 * std::min(round, 5)), [&](int c) { const int q = part[static_cast<size_t>(c)]; if (q == 0) one = true; else if (q > 0) other = true; });
      if (!(one && other)) keep.push_back(p);
    }
    if (stuck && keep.size() == M.props.size()) return false;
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

} // namespace kit
} // namespace yr
