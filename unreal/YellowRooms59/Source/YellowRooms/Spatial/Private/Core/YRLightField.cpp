#include "Core/YRLightField.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace yr {
namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kPlayerStep = 0.7;       // how far the eye may move between two sweeps (m)
constexpr double kTurnMargin = 0.45;      // how far the view may turn between two sweeps (rad)
constexpr double kTubeHalf = 0.4;         // a troffer is lit along this half length, not at a point (m)

/** Bits [bit, bit + 64) of a row, as one word. */
uint64_t Window(const uint64_t* row, int words, int bit) {
  const int k = bit >> 6, s = bit & 63; // floor division: also right for a window that starts left of the map
  auto at = [&](int q) { return q >= 0 && q < words ? row[q] : 0ull; };
  return s ? (at(k) >> s) | (at(k + 1) << (64 - s)) : at(k);
}
} // namespace

double BounceCone::Share(double r, double up) const {
  const double d2 = r * r + up * up;
  if (!On() || up <= 0 || d2 >= reach * reach) return 0;
  const double edge = std::cos(outer), f = std::clamp((up / std::sqrt(d2) - edge) / (std::cos(inner) - edge), 0.0, 1.0);
  const double q = d2 / (reach * reach), fade = 1 - q * q;
  return f * f * fade * fade;
}

BounceCone BounceFor(const TrofferReach& t, double radius, double rise) {
  const double planR = std::min({radius, t.leakR, t.clearR + 0.3});
  BounceCone c;
  if (planR < 0.3 || rise <= 0) return c; // no more than a spot on the ceiling
  c.outer = std::atan2(planR, rise);
  c.inner = 0.8 * c.outer; // a soft edge where it crosses a wall
  c.reach = std::hypot(planR, rise);
  return c;
}

void LightField::Changed(const World& w, const std::vector<int>& regions) {
  for (auto it = known_.begin(); it != known_.end();) {
    const int own = TrofferRegion(it->first);
    const TrofferReach& t = it->second;
    const double x = (t.ci - 1 + TrofferReach::kRadius + 0.5) * kOcc - kHalf, z = (t.cj - 1 + TrofferReach::kRadius + 0.5) * kOcc - kHalf;
    bool drop = false;
    for (int r : regions) drop = drop || own == r || PointGap(Grow(w.Region(r).rect, 0.3), x, z) < reach_ + kOcc;
    it = drop ? known_.erase(it) : std::next(it);
  }
}

const TrofferReach* LightField::Find(uint64_t key) const {
  const auto it = known_.find(key);
  return it == known_.end() ? nullptr : &it->second;
}

const TrofferReach* LightField::Get(const World& w, uint64_t key) {
  if (const TrofferReach* t = Find(key)) return t;
  const int r = TrofferRegion(key);
  if (r < 0 || r >= w.grid.Count()) return nullptr;
  const std::vector<Fixture> all = AllFixtures(w.Region(r).content);
  const size_t k = static_cast<size_t>(TrofferIndex(key));
  if (k >= all.size()) return nullptr;
  const Fixture& f = all[k];
  TrofferReach& t = known_[key];
  t.leakR = LeakFreeRadius(w.occ, f.x, f.z, reach_);
  t.ci = CellOf(f.x) - TrofferReach::kRadius;
  t.cj = CellOf(f.z) - TrofferReach::kRadius;
  const double range = std::min(reach_, (TrofferReach::kRadius - 3) * kOcc + 0.5), step = kOcc * 0.75;
  const int rays = static_cast<int>(std::ceil(2 * kPi * range / kOcc));
  t.clearR = reach_;
  for (double along : {-kTubeHalf, 0.0, kTubeHalf}) {
    const double x = f.x + (f.alongX ? along : 0), z = f.z + (f.alongX ? 0 : along);
    for (int q = 0; q < rays; ++q) {
      const double a = 2 * kPi * q / rays, dx = std::cos(a), dz = std::sin(a);
      for (double s = 0; s <= range; s += step) {
        const int ci = CellOf(x + dx * s), cj = CellOf(z + dz * s);
        if (w.occ.At(ci, cj)) { if (along == 0.0) t.clearR = std::min(t.clearR, s); break; }
        const int u = ci - t.ci, v = cj - t.cj;
        if (u < 0 || v < 0 || u >= TrofferReach::kSide || v >= TrofferReach::kSide) break;
        t.bits[static_cast<size_t>(2 * v + (u >> 6))] |= 1ull << (u & 63);
      }
    }
  }
  return &t;
}

void LightField::Look(const World& w, double x, double z, double yaw, double hfov, double maxDist) {
  x_ = x; z_ = z; yaw_ = yaw;
  view_.assign(static_cast<size_t>(kON) * kWords, 0);
  const double step = kOcc * 0.75, half = std::min(hfov / 2 + kTurnMargin, kPi), da = 0.5 * kPi / 180;
  const int rays = static_cast<int>(std::ceil(half / da));
  const double from[5][2] = {{0, 0}, {kPlayerStep, 0}, {-kPlayerStep, 0}, {0, kPlayerStep}, {0, -kPlayerStep}};
  for (const auto& o : from) {
    const double ex = x + o[0], ez = z + o[1];
    if (w.occ.SolidAt(ex, ez) || !LineOfSight(w.occ, x, z, ex, ez)) continue;
    for (int q = -rays; q <= rays; ++q) {
      const double a = yaw + q * da, dx = -std::sin(a), dz = -std::cos(a);
      for (double s = 0; s < maxDist; s += step) {
        const int ci = CellOf(ex + dx * s), cj = CellOf(ez + dz * s);
        if (w.occ.At(ci, cj)) break;
        view_[static_cast<size_t>(cj) * kWords + static_cast<size_t>(ci >> 6)] |= 1ull << (ci & 63);
      }
    }
  }
}

bool LightField::NeedsLook(double x, double z, double yaw) const {
  return view_.empty() || std::hypot(x - x_, z - z_) > 0.8 * kPlayerStep || std::abs(std::remainder(yaw - yaw_, 2 * kPi)) > 0.8 * kTurnMargin;
}

bool LightField::Lights(const TrofferReach& t) const {
  if (view_.empty()) return true; // not looked yet: leave nothing out
  for (int v = 0; v < TrofferReach::kSide; ++v) {
    const int cj = t.cj + v;
    if (cj < 0 || cj >= kON) continue;
    for (int k = 0; k < 2; ++k) {
      const uint64_t lit = t.bits[static_cast<size_t>(2 * v + k)];
      if (lit && (lit & Window(&view_[static_cast<size_t>(cj) * kWords], kWords, t.ci + 64 * k))) return true;
    }
  }
  return false;
}

bool LightField::Seen(double x, double z) const {
  const int ci = CellOf(x), cj = CellOf(z);
  if (view_.empty() || ci < 0 || cj < 0 || ci >= kON || cj >= kON) return false;
  return (view_[static_cast<size_t>(cj) * kWords + static_cast<size_t>(ci >> 6)] >> (ci & 63)) & 1;
}

} // namespace yr
