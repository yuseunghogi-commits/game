#include "Core/YRGeom.h"
#include "Core/YRPassage.h"

#include <algorithm>
#include <cmath>

namespace yr {

Rect Grow(const Rect& r, double m) { return {r.x0 - m, r.z0 - m, r.x1 + m, r.z1 + m}; }
Rect Union(const Rect& a, const Rect& b) { return {std::min(a.x0, b.x0), std::min(a.z0, b.z0), std::max(a.x1, b.x1), std::max(a.z1, b.z1)}; }
bool Overlaps(const Rect& a, const Rect& b, double m) { return a.x0 < b.x1 + m && a.x1 > b.x0 - m && a.z0 < b.z1 + m && a.z1 > b.z0 - m; }
double RectGap(const Rect& a, const Rect& b) {
  const double dx = std::max({b.x0 - a.x1, a.x0 - b.x1, 0.0});
  const double dz = std::max({b.z0 - a.z1, a.z0 - b.z1, 0.0});
  return std::hypot(dx, dz);
}
double PointGap(const Rect& a, double x, double z) { return RectGap(a, Rect{x, z, x, z}); }

const char* PersistenceName(Persistence p) {
  switch (p) {
    case Persistence::Ordinary: return "ordinary";
    case Persistence::Overwritable: return "overwritable";
    case Persistence::Transient: return "transient";
    case Persistence::Permanent: return "permanent";
    case Persistence::Conditional: return "conditional";
  }
  return "?";
}

std::vector<std::pair<double, double>> ArchPiers(const ArchWall& a) {
  std::vector<std::pair<double, double>> out;
  double cur = a.a;
  for (const Arch& ar : a.arches) {
    out.emplace_back(cur, ar.c - ar.w / 2);
    cur = ar.c + ar.w / 2;
  }
  out.emplace_back(cur, a.b);
  return out;
}

Solid WallSolid(const Wall& w, int owner) {
  Solid s;
  s.x0 = w.x0; s.z0 = w.z0; s.x1 = w.x1; s.z1 = w.z1; s.t = kWallT; s.kind = SolidKind::Wall; s.owner = owner;
  return s;
}
Solid ArchSolid(const ArchWall& a, int owner) {
  Solid s;
  if (a.alongX) { s.x0 = a.a; s.x1 = a.b; s.z0 = s.z1 = a.at; }
  else { s.z0 = a.a; s.z1 = a.b; s.x0 = s.x1 = a.at; }
  s.t = a.t; s.kind = SolidKind::Arch; s.owner = owner; s.piers = ArchPiers(a);
  return s;
}
Solid PillarSolid(const Pillar& p, int owner) {
  Solid s;
  s.x0 = s.x1 = p.x; s.z0 = s.z1 = p.z; s.t = p.s; s.kind = SolidKind::Pillar; s.owner = owner;
  return s;
}
Solid BlockSolid(const Rect& r, int owner) {
  Solid s;
  s.x0 = r.x0; s.z0 = r.z0; s.x1 = r.x1; s.z1 = r.z1; s.t = 0; s.kind = SolidKind::Block; s.owner = owner;
  return s;
}

void ContentSolids(const RegionContent& c, int owner, std::vector<Solid>& out) {
  for (const Wall& w : c.walls) out.push_back(WallSolid(w, owner));
  for (const ArchWall& a : c.archWalls) out.push_back(ArchSolid(a, owner));
  for (const Pillar& p : c.pillars) out.push_back(PillarSolid(p, owner));
  for (const Rect& b : c.blocks) out.push_back(BlockSolid(b, owner));
  for (const Passage& p : c.passages)
    for (const Wall& w : PassageWalls(p)) out.push_back(WallSolid(w, owner));
}

Rect RectOf(const Solid& s) { return {s.x0 - s.t / 2, s.z0 - s.t / 2, s.x1 + s.t / 2, s.z1 + s.t / 2}; }

void BlockRects(const Solid& s, std::vector<Rect>& out) {
  if (s.kind != SolidKind::Arch || s.piers.empty()) { out.push_back(RectOf(s)); return; }
  const double h = s.t / 2;
  const bool alongX = s.z0 == s.z1;
  for (const auto& pq : s.piers)
    out.push_back(alongX ? Rect{pq.first, s.z0 - h, pq.second, s.z0 + h} : Rect{s.x0 - h, pq.first, s.x0 + h, pq.second});
}

// ------------------------------------------------------------------ pair rule
namespace {
bool Horiz(const Solid& s) { return s.z0 == s.z1 && s.x1 > s.x0; }
bool Vert(const Solid& s) { return s.x0 == s.x1 && s.z1 > s.z0; }

bool OnPiers(const Solid& s, double v) {
  if (s.piers.empty()) return true;
  for (const auto& pq : s.piers)
    if (v >= pq.first - kEps && v <= pq.second + kEps) return true;
  return false;
}
/** Is (px, pz) on the centreline of s (arch walls: only on a pier)? */
bool OnLine(double px, double pz, const Solid& s) {
  if (s.kind == SolidKind::Pillar) return false;
  if (Horiz(s)) {
    if (std::abs(pz - s.z0) > kEps || px < s.x0 - kEps || px > s.x1 + kEps) return false;
    return OnPiers(s, px);
  }
  if (Vert(s)) {
    if (std::abs(px - s.x0) > kEps || pz < s.z0 - kEps || pz > s.z1 + kEps) return false;
    return OnPiers(s, pz);
  }
  return false;
}
/** Does an end of wall a rest on b? Either the end of its centreline lies on b's, or it stops half a
 *  thickness short, so that the end of its block does (an interior wall ending at the edge of its
 *  region: its block stops exactly at the edge, where the boundary wall is centred). */
bool EndsOn(const Solid& a, const Solid& b) {
  if (OnLine(a.x0, a.z0, b) || OnLine(a.x1, a.z1, b)) return true;
  if (a.kind != SolidKind::Wall) return false;
  const double hx = Horiz(a) ? a.t / 2 : 0, hz = Vert(a) ? a.t / 2 : 0;
  return OnLine(a.x0 - hx, a.z0 - hz, b) || OnLine(a.x1 + hx, a.z1 + hz, b);
}
} // namespace

const char* PairDefect(const Solid& a, const Solid& b) {
  const double g = RectGap(RectOf(a), RectOf(b));
  if (g >= kClear) return nullptr;
  if (a.kind == SolidKind::Block || b.kind == SolidKind::Block) return g <= 1e-3 ? nullptr : "block-clearance"; // walls run along a block or end on it
  if (a.kind == SolidKind::Pillar || b.kind == SolidKind::Pillar) return g >= kPillarClear ? nullptr : "pillar-clearance";
  const bool ha = Horiz(a), hb = Horiz(b);
  if (ha == hb) {
    const bool same = ha ? std::abs(a.z0 - b.z0) < kEps : std::abs(a.x0 - b.x0) < kEps;
    if (same && std::abs(a.t - b.t) < 1e-6) {
      const double a0 = ha ? a.x0 : a.z0, a1 = ha ? a.x1 : a.z1, b0 = ha ? b.x0 : b.z0, b1 = ha ? b.x1 : b.z1;
      if (a1 > b0 + kEps && b1 > a0 + kEps) return "collinear-overlap";
      if (std::abs(a1 - b0) <= kEps || std::abs(b1 - a0) <= kEps) return nullptr; // continues end to end
      const double clear = std::max(b0 - a1, a0 - b1) - a.t;
      if (clear <= 1e-3) return nullptr; // the ends of the two blocks touch: one wall across a region edge
      return clear >= kDoorClear ? nullptr : "narrow-door";
    }
    return g > 0 ? "parallel-clearance" : "parallel-overlap";
  }
  if (EndsOn(a, b) || EndsOn(b, a)) return nullptr; // T / L joint
  const Solid& h = ha ? a : b;
  const Solid& v = ha ? b : a;
  if (v.x0 > h.x0 + kEps && v.x0 < h.x1 - kEps && h.z0 > v.z0 + kEps && h.z0 < v.z1 - kEps)
    return a.kind == SolidKind::Wall && b.kind == SolidKind::Wall ? nullptr : "arch-crossing"; // never cut an arch
  return g > 0 ? "near-miss" : "bad-joint";
}

// ------------------------------------------------------------------ occupancy
void OccGrid::Fill(const Rect& r, uint8_t v, const Rect* clip) {
  double x0 = r.x0, z0 = r.z0, x1 = r.x1, z1 = r.z1;
  if (clip) {
    x0 = std::max(x0, clip->x0); z0 = std::max(z0, clip->z0); x1 = std::min(x1, clip->x1); z1 = std::min(z1, clip->z1);
    if (x1 < x0 || z1 < z0) return;
  }
  const int i0 = std::max(1, CellOf(x0)), i1 = std::min(kON - 2, CellOf(x1));
  const int j0 = std::max(1, CellOf(z0)), j1 = std::min(kON - 2, CellOf(z1));
  for (int j = j0; j <= j1; ++j)
    std::fill(data.begin() + static_cast<long>(j) * kON + i0, data.begin() + static_cast<long>(j) * kON + i1 + 1, v);
}

void OccGrid::Build(const std::vector<Solid>& solids) {
  std::fill(data.begin(), data.end(), 0);
  for (int k = 0; k < kON; ++k) data[static_cast<size_t>(k)] = data[static_cast<size_t>(kON - 1) * kON + k] = data[static_cast<size_t>(k) * kON] = data[static_cast<size_t>(k) * kON + kON - 1] = 1;
  std::vector<Rect> br;
  for (const Solid& s : solids) { br.clear(); BlockRects(s, br); for (const Rect& r : br) Fill(r, 1, nullptr); }
}

void OccGrid::Refresh(const Rect& win, const std::vector<Solid>& solids) {
  Fill(win, 0, nullptr);
  std::vector<Rect> br;
  for (const Solid& s : solids) {
    br.clear(); BlockRects(s, br);
    for (const Rect& r : br) if (Overlaps(r, win)) Fill(r, 1, &win);
  }
}

std::vector<double> SealedPockets(const OccGrid& occ, const Rect& win) {
  // 4-connected flood fill of free cells; components numbered in scan order (ties for the largest
  // go to the first), as the browser prototype numbers them.
  const int wi0 = CellOf(win.x0), wi1 = CellOf(win.x1), wj0 = CellOf(win.z0), wj1 = CellOf(win.z1);
  std::vector<int> comp(occ.data.size(), -1);
  std::vector<int> size;
  std::vector<uint8_t> touch;
  std::vector<int> stack;
  for (int j = 1; j < kON - 1; ++j)
    for (int i = 1; i < kON - 1; ++i) {
      const size_t c0 = static_cast<size_t>(j) * kON + i;
      if (occ.data[c0] || comp[c0] >= 0) continue;
      const int id = static_cast<int>(size.size());
      size.push_back(0); touch.push_back(0);
      stack.assign(1, static_cast<int>(c0));
      comp[c0] = id;
      while (!stack.empty()) {
        const int c = stack.back(); stack.pop_back();
        const int ci = c % kON, cj = c / kON;
        ++size[static_cast<size_t>(id)];
        if (cj >= wj0 && cj <= wj1 && ci >= wi0 && ci <= wi1) touch[static_cast<size_t>(id)] = 1;
        const int nb[4] = {c - 1, c + 1, c - kON, c + kON};
        for (int n : nb) {
          if (occ.data[static_cast<size_t>(n)] || comp[static_cast<size_t>(n)] >= 0) continue;
          comp[static_cast<size_t>(n)] = id;
          stack.push_back(n);
        }
      }
    }
  size_t big = 0;
  for (size_t k = 1; k < size.size(); ++k) if (size[k] > size[big]) big = k;
  std::vector<double> out;
  for (size_t k = 0; k < size.size(); ++k) if (k != big && touch[k]) out.push_back(size[k] * kOcc * kOcc);
  return out;
}

} // namespace yr
