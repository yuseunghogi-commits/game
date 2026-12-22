#include "Core/YRSense.h"
#include "Core/YRBays.h"
#include "Core/YRPassage.h"

#include <algorithm>
#include <cmath>
#include <deque>

namespace yr {

namespace {
constexpr double kPi = 3.14159265358979323846;
/** How far a ray walks through a solid it hit to find every region the solid body lies in (m). */
constexpr double kSeenDepth = 0.6;
double AngleDiff(double a, double b) { double d = std::fmod(a - b + kPi, 2 * kPi); if (d < 0) d += 2 * kPi; return d - kPi; }
// yaw 0 faces -z; the direction of yaw is (-sin, -cos)
double YawTo(double dx, double dz) { return std::atan2(-dx, -dz); }
} // namespace

bool InFov(const Camera2D& cam, double x, double z, double marginDeg) {
  const double dx = x - cam.x, dz = z - cam.z;
  if (dx * dx + dz * dz < 1e-9) return true;
  return std::abs(AngleDiff(YawTo(dx, dz), cam.yaw)) <= cam.hfov / 2 + marginDeg * kPi / 180;
}

std::vector<uint8_t> VisibleRegions(const World& w, const Camera2D& cam, double marginDeg, double maxDist) {
  std::vector<uint8_t> vis(w.regions.size(), 0);
  const int here = w.RegionAt(cam.x, cam.z);
  if (here >= 0) vis[static_cast<size_t>(here)] = 1;
  const double half = cam.hfov / 2 + marginDeg * kPi / 180;
  const double da = 0.5 * kPi / 180;
  const double step = kOcc * 0.9;
  const long k0 = static_cast<long>(std::ceil((cam.yaw - half) / da)), k1 = static_cast<long>(std::floor((cam.yaw + half) / da));
  for (long k = k0; k <= k1; ++k) {
    const double a = k * da;
    const double dx = -std::sin(a), dz = -std::cos(a);
    int last = here;
    for (double s = step; s < maxDist; s += step) {
      const double x = cam.x + dx * s, z = cam.z + dz * s;
      if (w.occ.SolidAt(x, z)) {
        // The wall face in view belongs to whichever region owns the wall: boundary lines are owned
        // by the region east/south of them, whose floor the ray never reaches. Walk through the
        // solid in fine steps and mark every region that a solid cell on the way reaches into
        // (conservative; a cell can straddle a boundary, with the wall on its far side only).
        for (double u = 0; u < kSeenDepth; u += kOcc / 4) {
          const double sx = x + dx * u, sz = z + dz * u;
          if (!w.occ.SolidAt(sx, sz)) break;
          const double cx = (CellOf(sx) - 1) * kOcc - kHalf, cz = (CellOf(sz) - 1) * kOcc - kHalf;
          for (double ex : {0.001, kOcc - 0.001})
            for (double ez : {0.001, kOcc - 0.001}) {
              const int sr = w.RegionAt(cx + ex, cz + ez);
              if (sr >= 0) vis[static_cast<size_t>(sr)] = 1;
            }
        }
        break;
      }
      const int r = w.RegionAt(x, z);
      if (r < 0) break;
      if (r != last) { vis[static_cast<size_t>(r)] = 1; last = r; }
    }
  }
  // a car on the line between two regions is seen from either
  for (const RegionState& reg : w.regions)
    for (const Car& c : reg.content.cars) {
      const Rect f = CarRect(c);
      if (f.z1 <= reg.rect.z1) continue;
      const int over = w.RegionAt(c.x, f.z1);
      if (over >= 0 && vis[static_cast<size_t>(over)]) vis[static_cast<size_t>(reg.index)] = 1;
    }
  // inside a passage, what lies beyond the seam is another passage's lane B
  for (const RegionState& reg : w.regions)
    for (const Passage& p : reg.content.passages) {
      if (!InsideFootprint(p, cam.x, cam.z)) continue;
      for (int dir : {1, -1}) {
        int owner = -1;
        if (w.FindPassage(w.topology.Through(p.id, dir), &owner) && owner >= 0) vis[static_cast<size_t>(owner)] = 1;
      }
    }
  return vis;
}

// ------------------------------------------------------------------ lighting support
bool LineOfSight(const OccGrid& occ, double x0, double z0, double x1, double z1) {
  const double dx = x1 - x0, dz = z1 - z0, len = std::sqrt(dx * dx + dz * dz);
  const int n = std::max(1, static_cast<int>(std::ceil(len / (kOcc / 4))));
  for (int k = 0; k <= n; ++k) {
    const double t = static_cast<double>(k) / n;
    if (occ.SolidAt(x0 + dx * t, z0 + dz * t)) return false;
  }
  return true;
}

double LeakFreeRadius(const OccGrid& occ, double x, double z, double maxR) {
  // Radial rays dense enough that neighbouring rays are at most one cell apart at maxR. Along each,
  // the first free sample after a solid is floor the point cannot see: the radius stops short of it.
  const double step = kOcc / 2;
  const int rays = std::max(16, static_cast<int>(std::ceil(2 * kPi * maxR / kOcc)));
  double best = maxR;
  for (int k = 0; k < rays; ++k) {
    const double a = 2 * kPi * k / rays, dx = std::cos(a), dz = std::sin(a);
    bool blocked = false;
    for (double s = step; s < best; s += step) {
      const bool solid = occ.SolidAt(x + dx * s, z + dz * s);
      if (solid) blocked = true;
      else if (blocked) { best = std::max(0.0, s - step); break; }
    }
  }
  return best;
}

// ------------------------------------------------------------------ connectivity
double Openness(const World& w, const RegionState& r, int dir) {
  // walk the shared boundary one cell inside each side; count runs where both sides are free
  const bool east = dir == 0;
  if (east ? r.i == w.grid.cols - 1 : r.j == w.grid.rows - 1) return 0;
  const double at = east ? r.rect.x1 : r.rect.z1;
  const double a = east ? r.rect.z0 : r.rect.x0, b = east ? r.rect.z1 : r.rect.x1;
  int free = 0;
  for (double s = a + kOcc / 2; s < b; s += kOcc) {
    bool ok = true;
    for (double off : {-0.25, 0.0, 0.25}) {
      const double x = east ? at + off : s, z = east ? s : at + off;
      if (w.occ.SolidAt(x, z)) { ok = false; break; }
    }
    if (ok) ++free;
  }
  return free * kOcc;
}

Graph LogicalGraph(const World& w) {
  Graph g(w.regions.size());
  auto add = [&](int a, int b, double wt) {
    if (a == b || a < 0 || b < 0) return;
    for (auto& e : g[static_cast<size_t>(a)]) if (e.first == b) { e.second += wt; for (auto& f : g[static_cast<size_t>(b)]) if (f.first == a) f.second += wt; return; }
    g[static_cast<size_t>(a)].emplace_back(b, wt);
    g[static_cast<size_t>(b)].emplace_back(a, wt);
  };
  for (const RegionState& r : w.regions)
    for (int dir = 0; dir < 2; ++dir) {
      const double o = Openness(w, r, dir);
      if (o >= 0.6) add(r.index, dir == 0 ? r.index + 1 : r.index + w.grid.cols, o);
    }
  for (const auto& link : w.topology.Links()) {
    int a = -1, b = -1;
    w.FindPassage(link.first, &a);
    w.FindPassage(link.second, &b);
    add(a, b, kLinkW);
  }
  return g;
}

std::vector<int> GraphDistances(const Graph& g, int from) {
  std::vector<int> d(g.size(), -1);
  if (from < 0) return d;
  std::deque<int> q{from};
  d[static_cast<size_t>(from)] = 0;
  while (!q.empty()) {
    const int a = q.front(); q.pop_front();
    for (const auto& e : g[static_cast<size_t>(a)])
      if (d[static_cast<size_t>(e.first)] < 0) { d[static_cast<size_t>(e.first)] = d[static_cast<size_t>(a)] + 1; q.push_back(e.first); }
  }
  return d;
}

void Zones::Recluster(const World& w, int playerRegion) {
  const Graph g = LogicalGraph(w);
  const size_t n = w.regions.size();
  std::vector<int> nextOf(n, -1);
  std::vector<Zone> next;
  // keep the player's zone as it is (it must not change under the player's feet)
  const Zone* keep = Get(ZoneOf(playerRegion));
  if (keep) { next.push_back(*keep); for (int r : keep->regions) nextOf[static_cast<size_t>(r)] = keep->id; }
  // strongest edges first; grow clusters up to four regions
  struct E { int a, b; double w; };
  std::vector<E> edges;
  for (size_t a = 0; a < n; ++a) for (const auto& e : g[a]) if (static_cast<int>(a) < e.first) edges.push_back({static_cast<int>(a), e.first, e.second});
  std::stable_sort(edges.begin(), edges.end(), [](const E& x, const E& y) { return x.w > y.w; });
  auto zoneIdx = [&](int id) { for (size_t k = 0; k < next.size(); ++k) if (next[k].id == id) return static_cast<int>(k); return -1; };
  for (const E& e : edges) {
    const int za = nextOf[static_cast<size_t>(e.a)], zb = nextOf[static_cast<size_t>(e.b)];
    if (keep && (za == keep->id || zb == keep->id)) continue;
    if (za < 0 && zb < 0) {
      Zone z; z.id = nextId_++; z.regions = {e.a, e.b};
      nextOf[static_cast<size_t>(e.a)] = nextOf[static_cast<size_t>(e.b)] = z.id;
      next.push_back(z);
    } else if (za >= 0 && zb < 0 && next[static_cast<size_t>(zoneIdx(za))].regions.size() < 4) {
      next[static_cast<size_t>(zoneIdx(za))].regions.push_back(e.b); nextOf[static_cast<size_t>(e.b)] = za;
    } else if (zb >= 0 && za < 0 && next[static_cast<size_t>(zoneIdx(zb))].regions.size() < 4) {
      next[static_cast<size_t>(zoneIdx(zb))].regions.push_back(e.a); nextOf[static_cast<size_t>(e.a)] = zb;
    }
  }
  for (size_t r = 0; r < n; ++r)
    if (nextOf[r] < 0) { Zone z; z.id = nextId_++; z.regions = {static_cast<int>(r)}; nextOf[r] = z.id; next.push_back(z); }
  zones_.swap(next);
  of_.swap(nextOf);
}

const Zone* Zones::Get(int id) const {
  for (const Zone& z : zones_) if (z.id == id) return &z;
  return nullptr;
}

bool Zones::Left(const World& w, int id, double x, double z) const {
  const Zone* zn = Get(id);
  if (!zn) return true;
  for (int r : zn->regions) if (w.Region(r).bounds.Contains(x, z, 1.0)) return false;
  return true;
}

// ------------------------------------------------------------------ eligibility
bool InstantEligible(const RegionState& r, const ObserverState& o, const std::string& job) {
  if (!r.lock.empty() && r.lock != job) return false;
  if (r.persistence == Persistence::Permanent) return false;
  if (r.hasMotion) return false;
  if (o.visible && (*o.visible)[static_cast<size_t>(r.index)]) return false;
  if (o.t - r.lastSeen < kHideTime) return false;
  if (PointGap(r.bounds, o.x, o.z) < kMinDist) return false;
  if (o.zones && o.zones->ZoneOf(r.index) == o.playerZone && o.playerZone >= 0) return false;
  if (o.protect) for (int p : *o.protect) if (p == r.index) return false;
  return true;
}

bool GradualEligible(const RegionState& r, const ObserverState& o, const std::string& job) {
  if (!r.lock.empty() && r.lock != job) return false;
  if (r.persistence == Persistence::Permanent) return false;
  if (r.index == o.playerRegion) return false;
  // the connected zone the player stands in is never reshaped, not even slowly
  if (o.zones && o.zones->ZoneOf(r.index) == o.playerZone && o.playerZone >= 0) return false;
  if (o.protect) for (int p : *o.protect) if (p == r.index) return false;
  return PointGap(r.bounds, o.x, o.z) >= 4.0;
}

double OrdinaryChance(const RegionState& r, const ObserverState& o, double salt) {
  if (r.persistence != Persistence::Ordinary || !r.seenEver) return 0;
  if (!(r.occlusions > 0 || r.travelSinceSeen >= 7 + salt * 11)) return 0;
  const int gd = o.graphDist ? (*o.graphDist)[static_cast<size_t>(r.index)] : 2;
  if (gd >= 0 && gd < 1) return 0;
  double p = 0.03 * (1 + 0.5 * std::min(3, r.occlusions));
  if (r.visitedEver) p *= 1.4;
  p *= PointGap(r.bounds, o.x, o.z) < 20 ? 1.2 : 0.8;
  if (!o.moving) p *= 0.15;
  return p;
}

} // namespace yr
