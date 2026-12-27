#include "Core/YRBeast.h"

#include "Core/YRBays.h"
#include "Core/YRSense.h"

#include <algorithm>
#include <cmath>
#include <queue>

namespace yr {
namespace beast {

// ------------------------------------------------------------------ a level laid out once

PlanField::PlanField(const plan::Plan& map, std::function<bool(const plan::Prop&)> flat, std::function<double(int)> power) : map_(map), power_(std::move(power)) {
  nx_ = static_cast<int>(map.w / kCell) + 1;
  nz_ = static_cast<int>(map.d / kCell) + 1;
  things_.resize(static_cast<size_t>(nx_) * static_cast<size_t>(nz_));
  lamps_.resize(things_.size());
  const auto Put = [&](std::vector<std::vector<int>>& into, P2 q, int k) {
    const int i = static_cast<int>(q.x / kCell), j = static_cast<int>(q.z / kCell);
    if (i >= 0 && j >= 0 && i < nx_ && j < nz_) into[static_cast<size_t>(j * nx_ + i)].push_back(k);
  };
  for (size_t k = 0; k < map.props.size(); ++k) if (!flat(map.props[k])) Put(things_, {map.props[k].x, map.props[k].z}, static_cast<int>(k));
  for (size_t k = 0; k < map.lamps.size(); ++k) Put(lamps_, {map.lamps[k].x, map.lamps[k].z}, static_cast<int>(k));
}

template <class Fn> void PlanField::Cells(P2 q, double r, Fn fn) const {
  const int i0 = std::max(0, static_cast<int>((q.x - r) / kCell)), i1 = std::min(nx_ - 1, static_cast<int>((q.x + r) / kCell));
  const int j0 = std::max(0, static_cast<int>((q.z - r) / kCell)), j1 = std::min(nz_ - 1, static_cast<int>((q.z + r) / kCell));
  for (int j = j0; j <= j1; ++j) for (int i = i0; i <= i1; ++i) if (!fn(static_cast<size_t>(j * nx_ + i))) return;
}

bool PlanField::Fits(P2 q, double r) const {
  if (map_.FloorAt(q) < 0 || map_.HeightAt(q) < 1.95 || map_.Clear(q, r) < r) return false;
  // a folded passage leads somewhere else in its middle: nobody but the player goes through
  for (const plan::Fold& f : map_.folds) if (std::abs(f.x - q.x) < 1.6 && std::abs(f.z - q.z) < 1.6 && plan::Length({f.x - q.x, f.z - q.z}) < 1.4) return false;
  bool free = true;
  Cells(q, 3.5, [&](size_t c) { // nothing is longer than seven metres
    for (int k : things_[c]) {
      const plan::Prop& p = map_.props[static_cast<size_t>(k)];
      const double s = std::sin(p.turn), co = std::cos(p.turn), dx = q.x - p.x, dz = q.z - p.z;
      if (std::abs(dx * co + dz * s) < p.w / 2 + r && std::abs(dz * co - dx * s) < p.d / 2 + r) { free = false; return false; }
    }
    return true;
  });
  return free;
}

double PlanField::Light(P2 q) const {
  double sum = 0;
  Cells(q, 9, [&](size_t c) {
    for (int k : lamps_[c]) {
      const plan::Lamp& l = map_.lamps[static_cast<size_t>(k)];
      const double d2 = (l.x - q.x) * (l.x - q.x) + (l.z - q.z) * (l.z - q.z);
      if (d2 > 81) continue;
      const double p = power_(k);
      if (p > 0 && map_.Sees({l.x, l.z}, q)) sum += p / ((1 + d2 / 6) * (1 + d2 / 30));
    }
    return true;
  });
  return sum;
}

bool PlanField::Lamp(P2 q, double r, P2& at, double& high) const {
  double best = r * r;
  bool any = false;
  Cells(q, r, [&](size_t c) {
    for (int k : lamps_[c]) {
      const plan::Lamp& l = map_.lamps[static_cast<size_t>(k)];
      const double d2 = (l.x - q.x) * (l.x - q.x) + (l.z - q.z) * (l.z - q.z);
      if (l.side || d2 >= best || power_(k) <= .05) continue;
      best = d2;
      at = {l.x, l.z};
      high = l.y;
      any = true;
    }
    return true;
  });
  return any;
}

// ------------------------------------------------------------------ Levels 0 and 1

bool WorldField::Fits(P2 q, double r) const {
  if (std::abs(q.x) > kHalf - r || std::abs(q.z) > kHalf - r) return false;
  for (int a = 0; a < 8; ++a) if (world_.occ.SolidAt(q.x + r * std::cos(a * .785398), q.z + r * std::sin(a * .785398))) return false;
  if (world_.occ.SolidAt(q.x, q.z)) return false;
  // what stands or gapes in its own region and, near an edge, in the next
  int done[4] = {-1, -1, -1, -1}, n = 0;
  for (double ex : {-1.0, 1.0}) for (double ez : {-1.0, 1.0}) {
    const int k = world_.grid.At(q.x + ex * 2.6, q.z + ez * 2.6);
    if (k < 0 || std::find(done, done + n, k) != done + n) continue;
    done[n++] = k;
    const RegionContent& c = world_.Region(k).content;
    for (const Crate& o : c.crates) if (o.r.Contains(q.x, q.z, r)) return false;
    for (const Car& o : c.cars) if (CarRect(o).Contains(q.x, q.z, r)) return false;
    for (const Hole& o : c.holes) if (o.r.Contains(q.x, q.z, r)) return false;
    for (const Passage& p : c.passages) if (std::abs(p.x - q.x) < 1.2 && std::abs(p.z - q.z) < 1.2) return false;
  }
  return true;
}

bool WorldField::Sees(P2 a, P2 b) const { return LineOfSight(world_.occ, a.x, a.z, b.x, b.z); }

double WorldField::Light(P2 q) const {
  double sum = 0;
  for (int dj = -1; dj <= 1; ++dj) for (int di = -1; di <= 1; ++di) {
    const int k = world_.grid.At(q.x + di * 8.0, q.z + dj * 8.0);
    if (k < 0) continue;
    for (const Fixture& f : world_.Region(k).content.fixtures) {
      const double d2 = (f.x - q.x) * (f.x - q.x) + (f.z - q.z) * (f.z - q.z);
      if (!f.off && d2 < 81 && Sees({f.x, f.z}, q)) sum += f.intensity / ((1 + d2 / 6) * (1 + d2 / 30));
    }
  }
  return sum;
}

bool WorldField::Lamp(P2 q, double r, P2& at, double& high) const {
  double best = r * r;
  bool any = false;
  for (int dj = -1; dj <= 1; ++dj) for (int di = -1; di <= 1; ++di) {
    const int k = world_.grid.At(q.x + di * r, q.z + dj * r);
    if (k < 0) continue;
    for (const Fixture& f : world_.Region(k).content.fixtures) {
      const double d2 = (f.x - q.x) * (f.x - q.x) + (f.z - q.z) * (f.z - q.z);
      if (f.off || d2 >= best) continue;
      best = d2;
      at = {f.x, f.z};
      any = true;
    }
  }
  high = 2.4;
  return any;
}

uint64_t WorldField::Edition() const {
  uint64_t all = 1;
  for (const RegionState& r : world_.regions) all += r.version;
  return all;
}

// ------------------------------------------------------------------ the way there

namespace {
int64_t Key(int i, int j) { return (static_cast<int64_t>(i) << 32) ^ static_cast<uint32_t>(j); }
} // namespace

bool Ways::Free(int i, int j) const {
  const int64_t k = Key(i, j);
  const auto it = free_.find(k);
  if (it != free_.end()) return it->second;
  const bool ok = field_.Fits({i * kStep, j * kStep}, radius_);
  free_.emplace(k, ok);
  return ok;
}

bool Ways::Straight(P2 a, P2 b) const {
  const double far = plan::Length(b - a);
  const int n = std::max(1, static_cast<int>(far / .12));
  for (int k = 0; k <= n; ++k) {
    const P2 q = a + (b - a) * (static_cast<double>(k) / n);
    const int i = static_cast<int>(std::floor(q.x / kStep)), j = static_cast<int>(std::floor(q.z / kStep));
    if (Free(i, j) && Free(i + 1, j) && Free(i, j + 1) && Free(i + 1, j + 1)) continue; // looked at before
    if (!field_.Fits(q, radius_ - .04)) return false;
  }
  return true;
}

bool Ways::Snap(P2 q, P2& on) const {
  if (field_.Edition() != edition_ || free_.size() > 400000) { free_.clear(); edition_ = field_.Edition(); }
  const int i = static_cast<int>(std::lround(q.x / kStep)), j = static_cast<int>(std::lround(q.z / kStep));
  double best = 1e9;
  for (int dj = -4; dj <= 4; ++dj) for (int di = -4; di <= 4; ++di) {
    const P2 p{(i + di) * kStep, (j + dj) * kStep};
    const double d = plan::Length(p - q);
    if (d < best && d < 1.05 && Free(i + di, j + dj) && (d < .3 || field_.Sees(q, p))) { best = d; on = p; }
  }
  return best < 1e9;
}

std::vector<P2> Ways::Find(P2 from, P2 to, double most) const {
  P2 a, b;
  if (!Snap(from, a) || !Snap(to, b)) return {};
  if (Straight(a, b)) return {b};
  const int i0 = static_cast<int>(std::lround(a.x / kStep)), j0 = static_cast<int>(std::lround(a.z / kStep));
  const int i1 = static_cast<int>(std::lround(b.x / kStep)), j1 = static_cast<int>(std::lround(b.z / kStep));
  struct Node { double g; int64_t from; bool done; };
  struct Open { double f; int i, j; bool operator<(const Open& o) const { return f > o.f; } };
  std::unordered_map<int64_t, Node> known;
  std::priority_queue<Open> open;
  const auto Rest = [&](int i, int j) { const double x = std::abs(i - i1), z = std::abs(j - j1); return (std::max(x, z) + .41421356 * std::min(x, z)) * kStep; };
  known[Key(i0, j0)] = {0, -1, false};
  open.push({Rest(i0, j0), i0, j0});
  bool there = false;
  for (int left = std::min(12000, 130 * static_cast<int>(most)); left > 0 && !open.empty(); --left) {
    const Open o = open.top();
    open.pop();
    Node& n = known[Key(o.i, o.j)];
    if (n.done) continue;
    n.done = true;
    if (o.i == i1 && o.j == j1) { there = true; break; }
    const double g = n.g;
    for (int dj = -1; dj <= 1; ++dj) for (int di = -1; di <= 1; ++di) {
      if ((!di && !dj) || !Free(o.i + di, o.j + dj)) continue;
      if (di && dj && (!Free(o.i + di, o.j) || !Free(o.i, o.j + dj))) continue;
      const double to2 = g + (di && dj ? 1.41421356 : 1) * kStep, f = to2 + Rest(o.i + di, o.j + dj);
      if (f > most) continue;
      const auto put = known.emplace(Key(o.i + di, o.j + dj), Node{to2, Key(o.i, o.j), false});
      if (!put.second) { if (put.first->second.g <= to2 + 1e-9) continue; put.first->second.g = to2; put.first->second.from = Key(o.i, o.j); put.first->second.done = false; }
      open.push({f + Rest(o.i + di, o.j + dj) * .02, o.i + di, o.j + dj});
    }
  }
  if (!there) return {};
  std::vector<P2> back;
  for (int64_t k = Key(i1, j1);;) {
    back.push_back({static_cast<int>(k >> 32) * kStep, static_cast<int>(static_cast<uint32_t>(k & 0xffffffff)) * kStep});
    if (k == Key(i0, j0)) break;
    k = known[k].from;
  }
  std::reverse(back.begin(), back.end());
  // only its corners
  std::vector<P2> way;
  size_t at = 0;
  while (at + 1 < back.size()) {
    size_t far = at + 1;
    for (size_t step = 32; step > 0; step /= 2) while (far + step < back.size() && far + step - at < 90 && Straight(back[at], back[far + step])) far += step;
    way.push_back(back[far]);
    at = far;
  }
  return way;
}

void Ways::Ease(P2 from, std::vector<P2>& way) const {
  // the shortest way scrapes along every corner; people keep off it, and so have room to go round in a bend
  P2 before = from;
  double gone = 0;
  for (size_t k = 0; k + 1 < way.size() && gone < 30; ++k) {
    const P2 c = way[k], in = plan::Unit(c - before), out = plan::Unit(way[k + 1] - c);
    const double bend = std::acos(std::clamp(plan::Dot(in, out), -1.0, 1.0));
    if (bend > .15) {
      const P2 off = plan::Unit(in - out); // away from what it goes round
      for (double by = std::min(.55, .25 + .3 * bend); by > .09; by -= .1) {
        const P2 q = c + off * by;
        if (!field_.Fits(q, radius_ + .06) || !Straight(before, q) || !Straight(q, way[k + 1])) continue;
        way[k] = q;
        break;
      }
    }
    gone += plan::Length(way[k] - before);
    before = way[k];
  }
}

// ------------------------------------------------------------------ where the player has been

void Trail::Walk(P2 at, double yaw) {
  if (!marks_.empty()) {
    const double d = plan::Length({at.x - marks_.back().x, at.z - marks_.back().z});
    if (d < 2) return;
    if (d > 12) marks_.clear(); // carried off: what lies back there may not be joined to here
  }
  if (marks_.size() > 100) marks_.erase(marks_.begin(), marks_.begin() + 20);
  marks_.push_back({at.x, at.z, yaw});
}

bool Trail::Wake(const Field& f, P2 from, double back, plan::Pose& at) const {
  double gone = 0;
  P2 p = from;
  const plan::Pose* any = nullptr;
  for (size_t k = marks_.size(); k-- > 0;) {
    const plan::Pose& m = marks_[k];
    gone += plan::Length({m.x - p.x, m.z - p.z});
    p = {m.x, m.z};
    if (!f.Fits(p, .34)) continue;
    const double off = plan::Length({m.x - from.x, m.z - from.z});
    if (off > 14 && !f.Sees(p, from)) { any = &m; if (gone >= back) break; }
  }
  if (!any) return false;
  at = *any;
  return true;
}

} // namespace beast
} // namespace yr
