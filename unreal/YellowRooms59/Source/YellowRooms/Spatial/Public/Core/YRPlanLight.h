// What each lamp of a plan level lights, and which lamps matter for the current view: YRLightField.h for
// maps whose walls stand at any angle. Distances to walls are measured, not read off a grid.
#pragma once

#include "YRLightField.h"
#include "YRLighting.h"
#include "YRPlan.h"

#include <cmath>

namespace yr {
namespace plan {

constexpr double kWindowFoot = 1.6; // m

/** Where most of a lamp's light meets the floor: under it, or before a window. */
inline P2 FootOf(const Lamp& l) { return l.side ? P2{l.x + std::cos(l.turn) * kWindowFoot, l.z + std::sin(l.turn) * kWindowFoot} : P2{l.x, l.z}; }

/** What a lamp lights: how far it may reach without a shadow, and points of the floor it falls on. */
struct LampReach {
  double leakR = 0;  // inside this radius every bit of open floor is in plain view of the lamp
  double clearR = 0; // to the nearest wall
  std::vector<P2> lit;
};

class LampField {
public:
  /** `reach`: how far a lamp's light goes (m). */
  explicit LampField(double reach = 9.0) : reach_(reach) {}
  double Reach() const { return reach_; }
  void Reset() { known_.clear(); eye_.d.clear(); }

  const LampReach* Find(int lamp) const;
  /** The value for this lamp, worked out now if it is not known. The map never changes, so it stays right. */
  const LampReach& Get(const Plan& plan, int lamp);

  /** Look round from a point: the field of view plus a margin for turning and for a step. */
  void Look(const Plan& plan, P2 eye, double yaw, double hfov, double far);
  bool NeedsLook(P2 eye, double yaw) const;
  /** Does this lamp light any of the floor in view? */
  bool Lights(const LampReach& r) const;
  bool Seen(P2 q, double slack = 0.3) const;

private:
  struct Star { P2 at; std::vector<float> d; }; // distances to the walls, all round
  double reach_, far_ = 0, half_ = 0, yaw_ = 0;
  std::unordered_map<int, LampReach> known_;
  Star eye_;
};

/** The share of its light that a floor sends back, as a cone that cannot pass a wall (BounceFor). */
BounceCone BounceOf(const LampReach& r, double radius, double rise);

} // namespace plan
} // namespace yr
