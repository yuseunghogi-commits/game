// People as they are made: a human body (from the MakeHuman base mesh, CC0, see CREDITS.md) in several shapes that can be
// mixed, bent into any skeleton the creatures have, and covered with skin.
#pragma once

#include "YRFlesh.h"

namespace yr {
namespace mesh {
namespace figure {

enum Of : int { kMan, kWoman, kOld, kBroad, kEast, kSouth, kStarved, kBlank, kLoose, kKinds }; // as in YRFigureData.inl
enum Part : int { kLips, kLids, kEars, kNails, kInside, kFace, kTooth, kParts };

/** One place on a body. `home`: where it lies on the plain man, 1.75 m tall, standing; says which part of a body it is. */
struct Spot {
  V3 p, home;
  std::array<float, kJoints> share{};  // of each joint
  std::array<float, kParts> part{};
};

struct Figure {
  std::vector<Spot> spots;
  std::vector<std::array<int, 4>> quads;
  std::array<V3, kJoints> at{}, tip{};
  V3 eye[2];               // left (x < 0) and right
  double eyeball = .0140;  // radius
  bool blank = false;      // has no face

  /** Lets the mouth fall open, radians. */
  void Open(double angle);
  void Move(const std::function<V3(const Spot&)>& to);
  /** Only what is wanted. */
  Figure Cut(const std::function<bool(const Spot&)>& keep) const;
  /** Four for each quad, rounder (Catmull and Clark). */
  Figure Finer() const;
  std::vector<V3> Normals() const;
};

struct Share { Of of; double much; };
/** So much of each shape; the rest is the plain man. */
Figure Mixed(const std::vector<Share>& of);

/**
 * How a joint's part is to be brought over: how thick it gets; whether it keeps looking the way it does; and for hands
 * and feet, if it matters, which way the palm or the sole is to look.
 */
struct Fit { std::array<double, kJoints> thick; std::array<bool, kJoints> level; std::array<V3, kJoints> palm{}; Fit() { thick.fill(1); level.fill(false); level[kHead] = level[kJaw] = true; } };
/** Bends and stretches a body into another skeleton. */
void Into(Figure& f, const Skeleton& s, const Fit& fit = Fit());
/** Has it follow other joints: `to` for each of its own. */
void Follow(Figure& f, const std::function<int(int)>& to);
/** Where teeth stand. */
struct Bite { V3 middle; std::array<V3, 14> up, low; }; // the edges of the upper and the lower teeth, from side to side
Bite BiteOf(const Figure& f);
/** How far away the skin is (less than 0: inside), for clothes to lie on; .05 where it is not near. */
std::function<double(V3)> Around(const Figure& f);
/** How far the nearest place on somebody's skin is. */
std::function<double(V3)> Clear(const Figure& f);
/** One arm (or leg) of it alone, laid along root, knee, wrist and tip; `palm`: which way the inside of the hand (the sole) looks. */
Figure Limb(const Figure& f, bool arm, bool left, V3 root, V3 knee, V3 wrist, V3 tip, V3 palm, double thick);

struct Cover {
  Surface surface = Surface::Skin;
  std::function<V3(const Spot& s, V3 n)> colour;
  std::function<double(const Spot& s)> relief;  // m outwards
};
Hide Covered(Figure f, const Cover& c);

/** How far the skin of a head is from its middle, every way: for hair to lie on. */
struct Crown {
  V3 middle;
  std::array<float, 96 * 48> far{};
  double At(V3 p) const; // m outside it
};
Crown CrownOf(const Figure& f);
/** The place on the front of a face at (x, y), and which way it looks. */
bool Front(const Figure& f, double x, double y, V3& p, V3& n);

} // namespace figure
} // namespace mesh
} // namespace yr
