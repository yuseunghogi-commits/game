#include "Core/YRPassage.h"
#include "Core/YRGeom.h"

#include <algorithm>
#include <cmath>

namespace yr {

void ToWorld(const Passage& p, double u, double v, double& x, double& z) {
  switch (p.rot & 3) {
    case 0: x = p.x + u; z = p.z + v; break;
    case 1: x = p.x - v; z = p.z + u; break;
    case 2: x = p.x - u; z = p.z - v; break;
    default: x = p.x + v; z = p.z - u; break;
  }
}
void ToLocal(const Passage& p, double x, double z, double& u, double& v) {
  const double dx = x - p.x, dz = z - p.z;
  switch (p.rot & 3) {
    case 0: u = dx; v = dz; break;
    case 1: u = dz; v = -dx; break;
    case 2: u = -dx; v = -dz; break;
    default: u = -dz; v = dx; break;
  }
}
Rect RectToWorld(const Passage& p, const Rect& r) {
  double ax, az, bx, bz;
  ToWorld(p, r.x0, r.z0, ax, az);
  ToWorld(p, r.x1, r.z1, bx, bz);
  return {std::min(ax, bx), std::min(az, bz), std::max(ax, bx), std::max(az, bz)};
}

std::vector<Wall> LocalWalls(bool mouthASide, bool mouthCSide) {
  const double P = kLaneP, LB = kLaneB, H = 1.5 * P, h = 0.5 * P;
  std::vector<Wall> out = {
      {-P, -h, -P, H},          // end wall of the first turn
      {LB + P, -H, LB + P, h},  // end wall of the second turn
      {-P, H, 0, H},            // outer wall of the first turn
      {LB, -H, LB + P, -H},     // outer wall of the second turn
      {0, h, LB + P, h},        // septum A|B
      {-P, -h, LB, -h},         // septum B|C
      {0, H, mouthASide ? LB : LB + P, H},    // outer wall along lane A
      {mouthCSide ? 0 : -P, -H, LB, -H},      // outer wall along lane C
  };
  if (mouthCSide) out.push_back({-P, -H, -P, -h}); // lane C's end, closed
  if (mouthASide) out.push_back({LB + P, h, LB + P, H}); // lane A's end, closed
  return out;
}

std::vector<Wall> PassageWalls(const Passage& p) {
  std::vector<Wall> out;
  for (const Wall& w : LocalWalls(p.mouthASide, p.mouthCSide)) {
    const Rect r = RectToWorld(p, Rect{w.x0, w.z0, w.x1, w.z1});
    out.push_back({r.x0, r.z0, r.x1, r.z1});
  }
  return out;
}

std::vector<Fixture> PassageFixtures(const Passage& p) {
  const double P = kLaneP;
  struct L { double u, v; bool ax; };
  const L loc[5] = {{kSeam, 0, true}, {kSeam, P, true}, {kSeam, -P, true}, {-P / 2, P / 2, false}, {kLaneB + P / 2, -P / 2, false}};
  std::vector<Fixture> out;
  for (const L& l : loc) {
    Fixture f;
    ToWorld(p, l.u, l.v, f.x, f.z);
    f.alongX = (p.rot % 2 == 0) ? l.ax : !l.ax;
    f.intensity = 0.92; f.warmth = 0.55;
    out.push_back(f);
  }
  return out;
}

Rect LocalFoot() { return {-kLaneP - kWallT / 2, -1.5 * kLaneP - kWallT / 2, kLaneB + kLaneP + kWallT / 2, 1.5 * kLaneP + kWallT / 2}; }
Rect Footprint(const Passage& p) { return RectToWorld(p, LocalFoot()); }
Rect InnerRect(const Passage& p) { return RectToWorld(p, Rect{-kLaneP, -1.5 * kLaneP, kLaneB + kLaneP, 1.5 * kLaneP}); }

void Mouths(const Passage& p, Mouth out[2]) {
  const double P = kLaneP, LB = kLaneB;
  struct M { double u, v, du, dv; };
  const M a = p.mouthASide ? M{LB + P / 2, 1.5 * P, 0, 1} : M{LB + P, P, 1, 0};
  const M c = p.mouthCSide ? M{-P / 2, -1.5 * P, 0, -1} : M{-P, -P, -1, 0};
  const M ms[2] = {a, c};
  Passage o = p; o.x = 0; o.z = 0;
  for (int k = 0; k < 2; ++k) {
    out[k].side = k == 0 ? 'A' : 'C';
    ToWorld(p, ms[k].u, ms[k].v, out[k].x, out[k].z);
    ToWorld(o, ms[k].du, ms[k].dv, out[k].dx, out[k].dz);
  }
}

void Approaches(const Passage& p, Rect out[2], double depth) {
  Mouth m[2];
  Mouths(p, m);
  for (int k = 0; k < 2; ++k) {
    const double half = kLaneP / 2 + 0.1;
    const double ex = m[k].x + m[k].dx * depth, ez = m[k].z + m[k].dz * depth;
    const double sx = std::abs(m[k].dx) < 0.5 ? half : 0, sz = std::abs(m[k].dz) < 0.5 ? half : 0;
    out[k] = {std::min(m[k].x, ex) - sx, std::min(m[k].z, ez) - sz, std::max(m[k].x, ex) + sx, std::max(m[k].z, ez) + sz};
  }
}

bool InsideFootprint(const Passage& p, double x, double z, double m) {
  double u, v;
  ToLocal(p, x, z, u, v);
  const Rect f = LocalFoot();
  return u >= f.x0 - m && u <= f.x1 + m && v >= f.z0 - m && v <= f.z1 + m;
}

namespace {
bool InLaneB(double u, double v) { return std::abs(v) < 0.5 * kLaneP - kWallT / 2 && u > -0.2 && u < kLaneB + 0.2; }
}

int SeamCrossing(const Passage& p, double ax, double az, double bx, double bz) {
  double ua, va, ub, vb;
  ToLocal(p, ax, az, ua, va);
  ToLocal(p, bx, bz, ub, vb);
  if (!InLaneB(ua, va) || !InLaneB(ub, vb)) return 0;
  if (ua < kSeam && ub >= kSeam) return 1;
  if (ua >= kSeam && ub < kSeam) return -1;
  return 0;
}

Pose Carry(const Passage& from, const Passage& to, const Pose& pose) {
  double u, v;
  ToLocal(from, pose.x, pose.z, u, v);
  Pose out{};
  ToWorld(to, u, v, out.x, out.z);
  Passage f0 = from, t0 = to;
  f0.x = f0.z = t0.x = t0.z = 0;
  double fu, fv, fx, fz;
  ToLocal(f0, -std::sin(pose.yaw), -std::cos(pose.yaw), fu, fv);
  ToWorld(t0, fu, fv, fx, fz);
  out.yaw = std::atan2(-fx, -fz);
  return out;
}

bool PassageFits(const Passage& p, const Rect& region, const FitOptions& o) {
  const double m = o.margin;
  const Rect fp = Footprint(p);
  if (fp.x0 < region.x0 + m || fp.z0 < region.z0 + m || fp.x1 > region.x1 - m || fp.z1 > region.z1 - m) return false;
  Rect ap[2];
  Approaches(p, ap);
  if (o.solids)
    for (const Solid& s : *o.solids) {
      const Rect r = RectOf(s);
      if (RectGap(r, fp) < kClear) return false;
      if (RectGap(r, ap[0]) < 0.3 || RectGap(r, ap[1]) < 0.3) return false;
    }
  for (const Rect& a : o.avoid)
    if (RectGap(a, fp) < 1.2 || RectGap(a, ap[0]) < 0.3 || RectGap(a, ap[1]) < 0.3) return false;
  return true;
}

bool FitPassage(const std::string& id, const Rect& region, Rng& r, const FitOptions& o, Passage& out) {
  auto snap = [](double v) { return std::round(v / kSnap) * kSnap; };
  for (int k = 0; k < o.tries; ++k) {
    Passage probe;
    probe.id = id;
    probe.rot = r.Int(4);
    probe.mouthASide = r() >= 0.5;
    probe.mouthCSide = r() >= 0.5;
    const Rect fp = Footprint(probe);
    const double m = o.margin + 0.01;
    const double x0 = region.x0 + m - fp.x0, x1 = region.x1 - m - fp.x1;
    const double z0 = region.z0 + m - fp.z0, z1 = region.z1 - m - fp.z1;
    if (x1 < x0 || z1 < z0) continue;
    probe.x = snap(r.Range(x0, x1));
    probe.z = snap(r.Range(z0, z1));
    if (PassageFits(probe, region, o)) { out = probe; return true; }
  }
  return false;
}

} // namespace yr
