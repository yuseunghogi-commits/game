// What each troffer lights, and which troffers matter for the current view. Both are worked out on
// the occupancy grid: a troffer's leak-free radius and the floor it reaches are kept until walls
// near it change; the floor the player can see is swept again at every refresh of the light pool.
// Engine-independent so that it can be tested here.
#pragma once

#include "YRSense.h"
#include <array>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace yr {

/** Id of a troffer: its region and its index in AllFixtures(). */
inline uint64_t TrofferKey(int region, int fixture) { return (static_cast<uint64_t>(static_cast<uint32_t>(region)) << 32) | static_cast<uint32_t>(fixture); }
inline int TrofferRegion(uint64_t key) { return static_cast<int>(key >> 32); }
inline int TrofferIndex(uint64_t key) { return static_cast<int>(key & 0xffffffffu); }

/** Free grid cells that a troffer lights directly: a square window around it, one bit per cell. */
struct TrofferReach {
  static constexpr int kRadius = 58;              // cells (11.6 m)
  static constexpr int kSide = 2 * kRadius + 1;   // 117, two words per row
  double leakR = 0;                               // LeakFreeRadius at the full reach
  int ci = 0, cj = 0;                             // cell of the window's low corner
  std::array<uint64_t, 2 * kSide> bits{};
};

class LightField {
public:
  /** `reach`: how far a troffer's light goes (m), at most 11. */
  explicit LightField(double reach = 7.0) : reach_(reach) {}

  void Reset() { known_.clear(); }
  /**
   * Walls or troffers of these regions changed: forget the regions' own troffers and every other
   * troffer whose light could reach the change. All others keep their values.
   */
  void Changed(const World& w, const std::vector<int>& regions);

  const TrofferReach* Find(uint64_t key) const;
  /** The value for this troffer, worked out now if it is not known. Null for an unknown troffer. */
  const TrofferReach* Get(const World& w, uint64_t key);
  size_t Size() const { return known_.size(); }

  /**
   * Sweep the floor in view from (x, z): the field of view plus a margin for turning, from there and
   * from a step to each side, so that the result holds until NeedsLook says otherwise.
   */
  void Look(const World& w, double x, double z, double yaw, double hfov, double maxDist);
  /** Has the player moved or turned past the margins of the last Look? */
  bool NeedsLook(double x, double z, double yaw) const;
  /** Does this troffer light any of the floor swept by the last Look? */
  bool Lights(const TrofferReach& t) const;
  /** Was this point swept by the last Look? */
  bool Seen(double x, double z) const;

private:
  static constexpr int kWords = (kON + 63) / 64; // per grid row
  double reach_;
  std::unordered_map<uint64_t, TrofferReach> known_;
  std::vector<uint64_t> view_;
  double x_ = 0, z_ = 0, yaw_ = 0;
};

} // namespace yr
