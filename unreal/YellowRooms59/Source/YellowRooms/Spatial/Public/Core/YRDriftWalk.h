// How one moves in Level 0.5, where any of six directions can be down. The game only passes on what the
// player presses and puts the camera where this says: the whole of it runs, and is tested, without Unreal.
//
//   - Standing: as anywhere, only light. Walking over an edge with nothing under it takes one round it.
//   - A tap of the jump: a hop. It ends on the same floor.
//   - The jump held for a moment, then let go: a leap, in a straight line to where one looks. The face it ends on is
//     the floor from then on.
//   - Adrift: past everything. Whatever comes within three metres pulls one in; if nothing does, the mist
//     carries one to the nearest block. Nobody is lost and nobody is hurt.
#pragma once

#include "Core/YRDrift.h"

namespace yr {
namespace drift {

struct Quat { double x = 0, y = 0, z = 0, w = 1; };
Quat operator*(const Quat& a, const Quat& b);
V3 Turned(const Quat& q, V3 v);

namespace walk {
constexpr double kBody = 1.8, kHalf = 0.28, kStep = 0.31; // height, half width, and the step one takes without noticing (m)
constexpr double kPull = 2.94;    // m/s2: three tenths of the usual
constexpr double kHold = 3.0;     // how far from a face it reaches (m)
constexpr double kHop = 3.0;      // m/s: 1.5 m high, two seconds
constexpr double kLeapAfter = 0.24; // s held: a leap instead of a hop
constexpr double kLeapFast = 5.6, kLeapSlow = 3.9;
constexpr double kLost = 3.0;     // s adrift with nothing near, before the mist takes one along
} // namespace walk

/** What the player does. Turning is since the last step (radians); the rest is what is held now. */
struct Wish {
  double ahead = 0, side = 0;
  double turn = 0, lift = 0;
  bool run = false, careful = false, jump = false;
};

enum class Mode : uint8_t { Standing, Falling, Leaping, Adrift };

class Walker {
public:
  V3 at;                     // the middle of the body
  V3 vel;
  int down = kDown;
  Mode mode = Mode::Standing;
  V3 heading{1, 0, 0};       // where one faces, along the floor
  double lift = 0;           // and how far up or down one looks (radians)
  double held = 0;           // how long the jump has been held (s)
  double still = 0;          // for how long one has stood still (s)
  double aloft = 0;          // since one last stood (s)

  // what has happened in the latest step, for the ears
  bool hopped = false, leapt = false, landed = false, turned = false;
  double landing = 0;        // how fast (m/s)

  double walkSpeed = 1.5, runSpeed = 3.4, carefulSpeed = 0.8;

  void Put(const Pose3& p);
  Pose3 Where() const;
  void Step(const Map& m, const Wish& w, double dt);

  /** The camera: where it is, and its axes. It takes a moment to follow when the floor changes. */
  V3 Eye() const;
  V3 Forward() const;
  V3 Up() const;
  V3 Right() const { return Cross(Forward(), Up()); }
  /** Where the eye will be, and look, once it has settled. */
  V3 EyeAtRest() const { return at + DirOf(Opposite(down)) * (kEye - walk::kBody / 2); }
  V3 LookAtRest() const;
  bool Settled() const;

private:
  void Small(const Map& m, const Wish& w, double dt);
  void Stand(const Map& m, const Wish& w, double dt);
  void Fall(const Map& m, const Wish& w, double dt);
  void Fly(const Map& m, const Wish& w, double dt);
  bool Round(const Map& m, V3 before);
  bool Land(const Map& m, int axisDir, const Box3& on, double speed);
  V3 Along(const Wish& w) const;
  /** Another floor. `with`: the view goes round with the body; otherwise one keeps looking the same way as far as one can. */
  void Turn(int newDown, bool with);

  Quat lag_;                 // from the view at rest to the view now
  V3 eyeLag_;
  double tall_ = kEye - walk::kBody / 2;
  bool was_ = false;         // the jump was held
};

/** The face under a body, in direction `down`: how far below its middle, or -1 for none within `most`. */
double FloorBelow(const Map& m, V3 at, int down, double most);

// ---------------------------------------------------------------- pictures in pieces
constexpr double kSeenWithin = 0.34;   // of the spot (m)
constexpr double kSeenAngle = 0.27;    // off its middle (radians)
constexpr double kSeenFor = 1.3;       // s
constexpr double kSetSeconds = 2.8;
/** Is it whole from here? */
bool Whole(const Picture& p, const Walker& w);

/** Looks at the pictures with the walker. One that has been whole for a moment sets. */
class Gaze {
public:
  double held = 0;
  int at = -1;               // the one that is whole from here
  int set = -1;              // the one that has just begun to set, in this step only
  void Step(Map& m, const Walker& w, double dt);
};
/** Through the doorway and down its stairs. */
bool IsPast(const Picture& p, V3 eye);
/** Where a sheet of paper is, and how it lies (its two axes). Falls to nothing at both ends of its way. */
struct Leaf { V3 at, u, v; double size = 1; };
Leaf LeafAt(const Sheet& s, double time);

} // namespace drift
} // namespace yr
