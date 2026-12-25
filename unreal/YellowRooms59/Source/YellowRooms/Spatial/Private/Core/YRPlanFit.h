// Fitting out a laid-out plan: things along the walls and on the floor that keep every way free, and lamps.
// Private to the core; used by the levels built with YRPlanKit.h, once Kit::Join() has made the rooms one.
#pragma once

#include "YRPlanKit.h"

namespace yr {
namespace kit {

class Fitter {
public:
  Kit& K;
  plan::Plan& M;
  Rng& r;
  uint32_t seed;
  Fitter(Kit& kit, uint32_t s) : K(kit), M(kit.M), r(kit.r), seed(s) {}

  // ---- the walls
  /** The longest wall of a shape, longer than `least`: its middle and which way it faces. -1 for none. */
  int LongestWall(int shape, double least, P2* at, P2* n) const;
  /** Is there wall, with open floor before it, over this whole width? */
  bool Flush(P2 at, P2 n, double half) const;

  // ---- things
  /** The walls are final: list them by shape, and start with bare floors but for the doorways and the mouths of folded passages. */
  void Begin();
  const std::vector<int>& Walls(int shape) const { return walls_[static_cast<size_t>(shape)]; }
  /** Nothing may stand here from now on. */
  void Hold(const Poly& p);
  /** Kinds that are one ground to stand on, whatever shapes they are laid in; none when it is not set. */
  std::function<bool(int)> together;
  double apart = .35; // m between the spots of an outline that are looked at: no wall ends within less
  /** Where, for now, nothing may stand although there is room; nowhere when it is not set. */
  std::function<bool(const Poly&)> unfit;
  /** Does all of it lie on this shape's floor, clear of what is held? */
  bool Stands(const Poly& p, int shape) const;
  /** `flat`: it lies on the floor and takes no room. */
  bool Put(int kind, P2 at, double turn, double w, double d, double h, int shape, bool flat = false);
  /** Its back to a wall of the room, +v towards that wall. */
  bool Against(int kind, double w, double d, double h, int shape, P2* at = nullptr, double* turn = nullptr, bool corner = false);
  /**
   * No furniture may part a doorway from the rest: whatever stands between the two is taken away. `need`:
   * places that must be reached besides the doorways, the first of them the start; the first `must` at any
   * price. False when that cannot be had.
   */
  bool ClearWays(std::vector<P2> need, size_t must, int flatKind);

  // ---- lamps
  bool LampNear(P2 q, double within) const;
  /** A hanging lamp; false where there is no room for one. */
  plan::Lamp* AddLamp(P2 q, double y, double turn, double power, double room = .3);
  /**
   * No room is left quite dark, for its walls let no light in from next door: where every lamp is out, the one nearest its middle
   * still gives `power`, and where there is none one is hung. `hangs`: how high, for each kind; 0: such rooms may be dark.
   */
  void LastLamps(double power, const std::function<double(int)>& hangs);
  /** Where a room is best lit from: its middle or, where that has been cut away, wherever there is most room. */
  bool MiddleOf(const Room& o, P2* at);

  /** The doorways that are still whole. */
  std::vector<Gap> Doorways() const;

private:
  static constexpr double kFootBin = 4, kLampBin = 8;
  int fx_ = 0, fz_ = 0, lx_ = 0, lz_ = 0;
  std::vector<std::vector<Poly>> feet_;
  std::vector<std::vector<int>> walls_, lamps_;
  template <class Fn> void FootBins(const Poly& p, Fn fn) const;
  size_t LampBin(P2 q) const;
};

/** What stands before the walls once everything is in its place: a door nobody could get to and a picture nobody could see are left out. */
class Standing {
public:
  /** `top`: up to which height a thing hides what is behind it (m); 0 for one that is seen past. */
  Standing(const plan::Plan& m, const std::function<double(const plan::Prop&)>& top);
  /** Does anything hide the wall at `at`, so far each way along it, above height y? `n`: into the room. */
  bool Hides(P2 at, P2 n, double half, double y) const;

private:
  struct One { double x = 0; Poly foot; double top = 0; };
  std::vector<One> by_; // by x
};
/** Is this ground right before the wall at `at`, somewhere within so far each way along it? */
bool Fronts(const Poly& foot, P2 at, P2 n, double half);

} // namespace kit
} // namespace yr
