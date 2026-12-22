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
  double clearR = 0;                              // to the nearest wall (m), at most the full reach
  int ci = 0, cj = 0;                             // cell of the window's low corner
  std::array<uint64_t, 2 * kSide> bits{};
};

/**
 * The light a troffer's floor sends back up: a cone from a point just above the floor. It casts no
 * shadow, so its shape alone must keep it off what lies behind walls. Where it meets the ceiling it
 * is as wide as the troffer's leak-free radius, and lower down it is narrower. (A sphere that wide
 * at the ceiling is wider near the floor: it lit the foot of walls in the next room.)
 */
struct BounceCone {
  double outer = 0;  // half angle where the light ends (rad); 0 = no light
  double inner = 0;  // half angle up to which it is at full strength
  double reach = 0;  // attenuation radius (m)
  bool On() const { return outer > 0; }
  /** Share of the full strength that arrives `r` m to the side and `up` m above the light, as UE fades a spot light. */
  double Share(double r, double up) const;
};
/**
 * For a troffer whose light goes `radius` m; `rise`: from the floor light to the ceiling (m). The
 * cone also ends just past the nearest wall, even where nothing lies behind it to be lit (the outer
 * walls): otherwise its edge draws a bright arc on the wall.
 */
BounceCone BounceFor(const TrofferReach& t, double radius, double rise);
/**
 * Strength straight up (cd) per lumen sent back up. With it the ceiling is as bright as under the
 * 2.4 x 1.6 m patch that was there before: a Lambert patch gives 1/pi, less 17 % for its size.
 */
constexpr double kBounceCandelaPerLumen = 0.83 / 3.14159265358979323846;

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
