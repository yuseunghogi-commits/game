// Template part of YRGeom.h.
#pragma once

#include <algorithm>
#include <cmath>

namespace yr {

namespace geom_detail {
/** Uniform bucket hash over solids, for "near this rect" queries. */
struct SolidBuckets {
  static constexpr double kCell = 3.0;
  int n = static_cast<int>(std::ceil((2 * kHalf + 8) / kCell));
  std::vector<std::vector<int>> b;
  explicit SolidBuckets(const std::vector<const Solid*>& all) : b(static_cast<size_t>(n) * n) {
    for (size_t i = 0; i < all.size(); ++i) {
      const Rect r = Grow(RectOf(*all[i]), kClear);
      for (int j = Ci(r.z0); j <= Ci(r.z1); ++j)
        for (int k = Ci(r.x0); k <= Ci(r.x1); ++k) b[static_cast<size_t>(j) * n + k].push_back(static_cast<int>(i));
    }
  }
  int Ci(double v) const { return std::max(0, std::min(n - 1, static_cast<int>(std::floor((v + kHalf + 4) / kCell)))); }
};
} // namespace geom_detail

template <class RegionRectFn>
std::vector<Defect> FindDefects(const std::vector<Solid>& fresh, const std::vector<Solid>& others, RegionRectFn regionRect, bool firstOnly) {
  std::vector<const Solid*> all;
  all.reserve(fresh.size() + others.size());
  for (const Solid& s : fresh) all.push_back(&s);
  for (const Solid& s : others) all.push_back(&s);
  geom_detail::SolidBuckets hash(all);
  std::vector<Defect> out;
  std::vector<int> seen(all.size(), -1);
  for (size_t ia = 0; ia < fresh.size(); ++ia) {
    const Solid& a = fresh[ia];
    if (a.kind != SolidKind::Pillar && (a.x1 - a.x0) + (a.z1 - a.z0) < 0.45 - 1e-6) {
      out.push_back({static_cast<int>(ia), -1, "sliver"});
      if (firstOnly) return out;
    }
    if (const Rect* rr = regionRect(a.owner)) {
      const Rect r = RectOf(a);
      const bool onLine = a.kind == SolidKind::Wall && ((a.z0 == a.z1 && (std::abs(a.z0 - rr->z0) < kEps || std::abs(a.z0 - rr->z1) < kEps)) ||
                                                        (a.x0 == a.x1 && (std::abs(a.x0 - rr->x0) < kEps || std::abs(a.x0 - rr->x1) < kEps)));
      const double m = onLine ? a.t : 1e-6;
      if (r.x0 < rr->x0 - m || r.x1 > rr->x1 + m || r.z0 < rr->z0 - m || r.z1 > rr->z1 + m) {
        out.push_back({static_cast<int>(ia), -1, "outside-region"});
        if (firstOnly) return out;
      }
    }
    const Rect q = RectOf(a);
    for (int j = hash.Ci(q.z0); j <= hash.Ci(q.z1); ++j)
      for (int k = hash.Ci(q.x0); k <= hash.Ci(q.x1); ++k)
        for (int ib : hash.b[static_cast<size_t>(j) * hash.n + k]) {
          if (ib == static_cast<int>(ia) || seen[static_cast<size_t>(ib)] == static_cast<int>(ia)) continue;
          seen[static_cast<size_t>(ib)] = static_cast<int>(ia);
          // a pair of two fresh solids is checked once (from the lower index)
          if (ib < static_cast<int>(fresh.size()) && ib < static_cast<int>(ia)) continue;
          if (const char* why = PairDefect(a, *all[static_cast<size_t>(ib)])) {
            out.push_back({static_cast<int>(ia), ib, why});
            if (firstOnly) return out;
          }
        }
  }
  return out;
}

} // namespace yr
