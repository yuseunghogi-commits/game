// Walking, for the levels that move the player themselves (Level 8 and later): on upright boxes at any angle, up and
// down stairs, over open ground of any height, on floors that carry one along, and through a building that goes on for
// ever because it begins again every so many metres. The game only passes on what is pressed and puts the camera where
// this says; the whole of it runs, and is tested, without Unreal.
#pragma once

#include "Core/YRDrift.h"
#include "Core/YRDriftWalk.h"

#include <cstdint>
#include <functional>
#include <vector>

namespace yr {

/** An upright box, `turn` radians from +x towards +z. */
struct Upright { double x = 0, z = 0, turn = 0, hx = 0, hz = 0, y0 = 0, y1 = 0; };

namespace foot {

using drift::Box3;
using drift::V3;
using drift::Wish;

constexpr double kEyeHigh = 1.45, kEyeLow = 0.92; // m, standing and stooping
constexpr double kStepUp = 0.31;   // what one steps onto without noticing
constexpr double kPull = 9.8;

/** What there is to stand on and to walk into. */
class Ground {
public:
  double period = 0;               // above 0: all of it is there again every so many metres up and down
  double low = -1e18, high = 1e18; // only what lies between these is there
  int gone = -1000;                // and not what has this number
  /** Open ground: its height at a place, or below -1e8 for none. */
  std::function<double(double, double)> land;
  /** What moves, each with its number; put in anew by the level whenever it likes. */
  std::vector<Upright> loose;
  std::vector<int> looseTag;

  void Clear();
  void Add(const Upright& u, int tag = -1);
  void Add(const std::vector<Upright>& all, int tag = -1, double up = 0);
  /** All that stands still is there. */
  void Finish();
  size_t Count() const { return solids_.size(); }

  /** Everything within `r` of an upright line between two heights: fn(box as it is there, its number); false stops. */
  void Near(double x, double z, double r, double y0, double y1, const std::function<bool(const Upright&, int)>& fn) const;
  /** How far a ray goes before it meets anything, at most `far`; `tag`: what that is (-1: nothing in particular). */
  double Ray(V3 o, V3 d, double far, int* tag = nullptr) const;
  /** The highest thing to stand on below `y`, within `r` of a point; -1e9 for none. `tag`: whose it is. */
  double Under(double x, double z, double r, double y, int* tag = nullptr, double deep = 60) const;

private:
  static constexpr double kCell = 2.0;
  std::vector<Upright> solids_;
  std::vector<int> tags_;
  int nx_ = 0, nz_ = 0;
  double x0_ = 0, z0_ = 0;
  std::vector<int> first_, items_;
};

/** How far a point is from the outline of a box seen from above (0 inside), and which way out is the shortest. */
double Apart(const Upright& u, double x, double z, double* nx = nullptr, double* nz = nullptr);

class Walker {
public:
  V3 at;                 // the soles
  V3 vel;
  double yaw = 0;        // 0 looks along -z, as everywhere in the core
  double lift = 0;
  bool standing = true;
  int on = -1;           // the number of what one stands on
  double radius = 0.27;
  double walkSpeed = 1.5, runSpeed = 3.4, carefulSpeed = 0.8;
  double slow = 1;       // mud, water: the share of the speed that is left
  double steep = 0;      // above 0: open ground that rises more than this for each metre throws one back; caught between a bank and something solid, one can climb it all the same
  double aloft = 0;      // s since one last stood
  bool stooped = false;

  // what has happened in the latest step, for the ears
  bool stepped = false, landed = false;
  double landing = 0;    // m/s
  int steps = 0;         // how many so far

  void Put(V3 soles, double facing);
  /** `carry`: how fast the thing with a number moves whoever stands on it. */
  void Step(const Ground& g, const Wish& w, double dt, const std::function<V3(int)>& carry = nullptr);
  V3 Eye() const { return {at.x, at.y + tall_ + lag_, at.z}; }
  V3 Fore() const;
  V3 Flat() const { return {-std::sin(yaw), 0, -std::cos(yaw)}; }
  V3 Up() const;
  /** Carried off by the level: the view keeps up at once. */
  void Shift(V3 by) { at = at + by; }

private:
  void Small(const Ground& g, const Wish& w, double dt, const std::function<V3(int)>& carry);
  double tall_ = kEyeHigh, lag_ = 0, stride_ = 0;
  double caught_ = 0; // s on a bank without getting anywhere
};

} // namespace foot
} // namespace yr
