#include "Core/YRSeam.h"

#include "Core/YRGenerate.h"

#include <algorithm>
#include <cmath>

namespace yr {

namespace {
constexpr double kInside = kHalf - 0.35;
double Smooth(double a, double b, double v) { const double t = std::min(1.0, std::max(0.0, (v - a) / (b - a))); return t * t * (3 - 2 * t); }
/** Can one stand before the wall there, over the width of the mouth and some way into the room? */
bool Clear(const World& w, const SeamLine& s) {
  for (double in = 0.45; in < 3.0; in += 0.15)
    for (double across = -1.05; across <= 1.05; across += 0.15) {
      const double x = s.x - s.dx * in - s.dz * across, z = s.z - s.dz * in + s.dx * across;
      if (w.occ.SolidAt(x, z)) return false;
      const int r = w.RegionAt(x, z);
      if (r < 0) return false;
      for (const Hole& h : w.Region(r).content.holes) if (x > h.r.x0 - 0.2 && x < h.r.x1 + 0.2 && z > h.r.z0 - 0.2 && z < h.r.z1 + 0.2) return false;
    }
  return true;
}
SeamLine LineAt(int side, double at) {
  switch (side) {
    case 0: return {kHalf, at, 1, 0};
    case 1: return {-kHalf, at, -1, 0};
    case 2: return {at, kHalf, 0, 1};
    default: return {at, -kHalf, 0, -1};
  }
}
} // namespace

bool HasSeam(const World& w) { return w.seam.region >= 0; }
SeamLine SeamOf(const World& w) { return LineAt(w.seam.side, w.seam.at); }

void ChooseSeam(World& w, uint32_t pick) {
  if (w.seam.region >= 0 && w.seam.region < w.grid.Count()) w.Region(w.seam.region).persistence = Persistence::Ordinary;
  w.seam = SeamPlace();
  if (LevelOf(w).layout != Layout::Partitions) return;
  std::vector<SeamPlace> can, any;
  for (int side = 0; side < 4; ++side)
    for (double at = -kHalf + 1.8; at < kHalf - 1.8; at += 0.6) {
      const SeamLine s = LineAt(side, at);
      const int region = w.RegionAt(s.x - s.dx * 0.5, s.z - s.dz * 0.5);
      if (region < 0) continue;
      const RegionState& r = w.Region(region);
      // the whole of it at one region, that is an ordinary one
      if (w.RegionAt(s.x - s.dx * 0.5 - s.dz * 1.2, s.z - s.dz * 0.5 + s.dx * 1.2) != region || w.RegionAt(s.x - s.dx * 0.5 + s.dz * 1.2, s.z - s.dz * 0.5 - s.dx * 1.2) != region) continue;
      if (!r.content.passages.empty() || w.blackout.count(region) || r.persistence == Persistence::Permanent || r.archetype == "opening" || !Clear(w, s)) continue;
      SeamPlace p;
      p.region = region; p.side = side; p.at = at;
      any.push_back(p);
      if (r.archetype == "office" || r.archetype == "dense") can.push_back(p);
    }
  if (can.empty()) can = any;
  if (can.empty()) return;
  w.seam = can[Hash(w.seed, pick, 211) % can.size()];
  w.Region(w.seam.region).persistence = Persistence::Permanent;
}

double SeamDepth(const World& w, double x, double z) {
  if (!HasSeam(w)) return 0;
  const SeamLine s = SeamOf(w);
  const double in = (x - s.x) * s.dx + (z - s.z) * s.dz, across = -(x - s.x) * s.dz + (z - s.z) * s.dx;
  return std::fabs(across) > seam::kHalf + 0.2 || in > seam::kLong + 1 ? 0 : std::max(0.0, in);
}
double SeamWeight(double depth) { return 1 - 0.7 * Smooth(2.0, seam::kPast - 1, depth); }
double SeamBlue(double depth) { return Smooth(1.0, seam::kPast - 2, depth); }

void IntoMap(double& x, double& z) {
  x = std::min(kInside, std::max(-kInside, x));
  z = std::min(kInside, std::max(-kInside, z));
}

} // namespace yr
