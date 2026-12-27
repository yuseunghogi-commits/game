// How people move: recordings of them standing, walking, running, starting, stopping and turning, and how somebody goes
// from one recorded moment to the next.
//
// The recordings are from the 100STYLE dataset by Ian Mason, Sebastian Starke and Taku Komura, CC BY 4.0
// (doi.org/10.5281/zenodo.8127870; CREDITS.md). They are kept as turns of the bones from a figure with its arms held out
// sideways, looking along -z, so that any skeleton can take them over. Nothing in them is a loop: several times a second
// a Mover looks through all it may do for the moment that fits best to how it stands now and to where it means to go,
// and passes over to that one without a jolt.
#pragma once

#include <array>
#include <cstdint>

namespace yr {
namespace motion {

/** The bones, each turned from the one before it: the upper ones from the hips up, the arms from the chest over the collar bone, the legs from the hips. */
enum Bone : int { kHips, kBelly, kRibs, kNape, kSkull, kCollarL, kUpperArmL, kLowerArmL, kPalmL, kCollarR, kUpperArmR, kLowerArmR, kPalmR, kUpperLegL, kLowerLegL, kSoleL, kUpperLegR, kLowerLegR, kSoleR, kBones };
int Before(int bone);

struct Quat { double w = 1, x = 0, y = 0, z = 0; };
Quat operator*(const Quat& a, const Quat& b);
Quat Mixed(const Quat& a, const Quat& b, double t); // the short way round
Quat Back(const Quat& q);
/** A turn about x, y and z at once, by as many radians as it is long. */
struct Spin { double x = 0, y = 0, z = 0; };
Quat TurnBy(const Spin& s);
Spin SpinOf(const Quat& q);

/** One moment. shift: of the hips from where they are with straight legs, in legs (hip to ankle). The body goes on evenly along -z. */
struct Frame { std::array<Quat, kBones> turn; double shift[3] = {0, 0, 0}; };
Frame Mixed(const Frame& a, const Frame& b, double t);

/** The recordings, by who was meant and what they do; `Change`: from walking to running, to standing and back. */
enum class Reel : uint8_t {
#include "YRMotionReels.inl"
  kCount };
constexpr int kReels = static_cast<int>(Reel::kCount);
static_assert(kReels <= 64, "a cast is 64 bits");
/** A set of recordings. */
using Cast = uint64_t;
constexpr Cast Only(Reel r) { return Cast{1} << static_cast<int>(r); }
constexpr Cast operator|(Reel a, Reel b) { return Only(a) | Only(b); }
constexpr Cast operator|(Cast a, Reel b) { return a | Only(b); }

constexpr int kRate = 30; // moments a second
/** Decodes the recordings; happens by itself when they are needed first, and takes a few hundredths of a second. */
void Ready();
int Moments();
/** The recorded moment itself; between it and the next for `part` more than 0. */
Frame At(int moment, double part = 0, bool mirrored = false);
struct Stretch { Reel reel; int first, count; bool both; /* may be seen in a mirror */ };
int Stretches();
const Stretch& StretchOf(int k);
/** How fast, in legs a second, somebody goes in it: usually, and at most for some time. */
double Usual(Reel r);
double Most(Reel r);

/** Where one means to be a little later, which way one will face then, and how fast one goes now: in legs and radians, seen from where one is. */
constexpr double kSoon[3] = {1 / 3.0, 2 / 3.0, 1.0}; // s
struct Wish { double x[3] = {0, 0, 0}, z[3] = {0, 0, 0}, turn[3] = {0, 0, 0}, speed = 0; };

/** Where the ball of a foot and its ankle are, seen from the floor under the hips, and which way the foot points; in legs. */
struct Foot { double x = 0, z = 0, ankle = 0, turn = 0; };
Foot FootOf(const Frame& f, bool left);

/** Somebody who moves. */
struct Mover {
  int32_t moment = -1;       // the recorded one it is at; -1 before the first
  double part = 0;           // of the way to the next
  bool mirrored = false;
  bool back = false;         // somebody who stands goes through a recording and back again
  uint32_t seed = 0;         // where in it one begins
  bool stands[2] = {true, true}; // left, right: that foot stands, says the recording
  double held = 0, looked = 0; // s since it went over to another stretch, and since it looked for one
  double rate = 1;           // how fast the recording goes by
  double longer = 1;         // how much longer its steps are than the recorded ones
  Frame now;                 // how it holds itself
  // what is left of the difference between the last stretch and this, and how fast that goes
  std::array<Spin, kBones> rest{}, restGoes{}, goes{};
  double shiftRest[3] = {0, 0, 0}, shiftRestGoes[3] = {0, 0, 0}, shiftGoes[3] = {0, 0, 0};
  int32_t been[8] = {-1, -1, -1, -1, -1, -1, -1, -1}; // it does not do the same again so soon
  int changes = 0;
};
/** Moves it on by `dt` seconds within what `cast` may do. */
void Move(Mover& m, Cast cast, const Wish& wish, double dt);

} // namespace motion
} // namespace yr
