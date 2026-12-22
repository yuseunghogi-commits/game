#include "Core/YRTube.h"

#include "Core/YRGenerate.h"
#include "Core/YRRng.h"

#include <algorithm>
#include <cmath>

namespace yr {

namespace {
double Part(uint32_t h) { return (h & 0xFFFFFF) / 16777216.0; }
constexpr uint32_t kFoldKey = 977; // lamps in folded passages keep time together: one steps from one passage into another
constexpr int kFoldStyle = 0;
constexpr double kDying = 0.45, kStriking = 0.80;

/** Two gasps before it is dark. */
double Dying(double s) { return s < 0.10 ? 0.12 : s < 0.28 ? 0.62 : 0.05 * std::max(0.0, 1 - (s - 0.28) / 0.17); }
/** The starter tries twice, then it catches and comes up. */
double Striking(double s) { return s < 0.07 ? 0.45 : s < 0.32 ? 0.03 : s < 0.41 ? 0.65 : s < 0.66 ? 0.04 : 0.75 + 0.25 * std::min(1.0, (s - 0.66) / (kStriking - 0.66)); }
} // namespace

double TubeLight(uint32_t key, int style, double t) {
  if (style < 0) return 1;
  struct Habit { double every, never, dark0, dark1; }; // s between two failures, share of them that do not come, s of darkness
  static const Habit habits[kTubeStyles] = {{3.8, 0.10, 0.10, 0.50}, {2.6, 0.0, 0.28, 0.60}, {4.0, 0.0, 1.60, 2.05}, {7.5, 0.0, 0.10, 0.35}};
  const Habit& q = habits[style % kTubeStyles];
  const double pace = 0.8 + 0.4 * Part(Hash(key, 1, 111)), every = q.every * pace, at = t / every + 64 * Part(Hash(key, 2, 111));
  const double n = std::floor(at), s = (at - n) * every;
  const uint32_t h = Hash(key, static_cast<uint32_t>(static_cast<int64_t>(n)), 112);
  if (Part(Hash(h, 1)) < q.never) return 1;
  const double dark = pace * (q.dark0 + (q.dark1 - q.dark0) * Part(Hash(h, 2))), whole = kDying + dark + kStriking;
  // 0.15 s of light before and after at least: two failures in a row still make no more than three flashes in a second
  const double from = 0.15 + std::max(0.0, every - whole - 0.30) * Part(Hash(h, 3)), u = s - from;
  if (u < 0 || u >= whole) return 1;
  return u < kDying ? Dying(u) : u < kDying + dark ? 0 : Striking(u - kDying - dark);
}

double LampNow(const World& w, int region, int index, double t) {
  const RegionContent& c = w.Region(region).content;
  const bool own = index < static_cast<int>(c.fixtures.size());
  if (LevelOf(w).layout == Layout::Bays) return own ? TubeLight(Hash(w.seed, static_cast<uint32_t>(region * 16 + index), 113), c.fixtures[static_cast<size_t>(index)].flicker, t) : TubeLight(kFoldKey, kFoldStyle, t);
  const int slot = own ? c.fixtures[static_cast<size_t>(index)].flicker : -1;
  if (slot < 0) return 1;
  // Level 0: restrained, irregular: brief dips, mostly steady
  const double a = t * (3.1 + slot * 0.7) + slot * 17.0;
  return std::sin(a) * std::sin(a * 2.3 + 1.0) * std::sin(a * 0.37) > 0.82 ? 0.15 : 1;
}

bool LampsVary(const World& w, int region) {
  const RegionContent& c = w.Region(region).content;
  if (!c.passages.empty() && LevelOf(w).layout == Layout::Bays) return true;
  for (const Fixture& f : c.fixtures) if (!f.off && f.flicker >= 0) return true;
  return false;
}

} // namespace yr
