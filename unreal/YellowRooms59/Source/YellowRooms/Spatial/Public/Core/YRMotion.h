// How people move: short loops of recorded standing, walking and running, and how to mix them.
//
// The recordings are from the 100STYLE dataset by Ian Mason, Sebastian Starke and Taku Komura, CC BY 4.0
// (doi.org/10.5281/zenodo.8127870; CREDITS.md). They are kept as turns of the bones from a figure with its arms held out
// sideways, looking along -z, so that any skeleton can take them over.
#pragma once

#include <array>
#include <cstdint>

namespace yr {
namespace motion {

enum class Clip : uint8_t { kNeutralStand, kNeutralWalk, kHandsInPocketsStand, kHandsInPocketsWalk,
  kOnPhoneRightStand, kOnPhoneRightWalk, kArmsFoldedStand, kArmsFoldedWalk, kDepressedStand, kDepressedWalk, kOldStand,
  kOldWalk, kStiffStand, kStiffWalk, kHeavysetStand, kHeavysetWalk, kStruttingStand, kStruttingWalk, kAngryRun,
  kRushedRun, kZombieStand, kZombieWalk, kZombieRun, kWildArmsRun, kDrunkStand, kDrunkWalk, kElatedStand, kSkipWalk,
  kElatedRun, kDragRightLegStand, kDragRightLegWalk, kLimpLeftRun, kInTheDarkStand, kBentForwardWalk, kBentForwardRun,
  kDinosaurStand, kDinosaurWalk, kCount };
constexpr int kClips = static_cast<int>(Clip::kCount);

/** The bones, each turned from the one before it: the upper ones from the hips up, the arms from the chest over the collar bone, the legs from the hips. */
enum Bone : int { kHips, kBelly, kRibs, kNape, kSkull, kCollarL, kUpperArmL, kLowerArmL, kPalmL, kCollarR, kUpperArmR, kLowerArmR, kPalmR, kUpperLegL, kLowerLegL, kSoleL, kUpperLegR, kLowerLegR, kSoleR, kBones };
int Before(int bone);

struct Quat { double w = 1, x = 0, y = 0, z = 0; };
Quat operator*(const Quat& a, const Quat& b);
Quat Mixed(const Quat& a, const Quat& b, double t); // the short way round

struct Track {
  int frames, strides;     // strides 0: somebody who stands
  double stride, speed;    // in legs (hip to ankle), and legs a second
  double secs;
  const int16_t* data;
};
const Track& Of(Clip c);

/** One moment. shift: of the hips from where they are with straight legs, in legs. The body goes on evenly along -z. */
struct Frame { std::array<Quat, kBones> turn; double shift[3] = {0, 0, 0}; };
/** `at`: strides since the left foot came down for one that goes, seconds for one that stands; it goes round for ever. */
Frame At(Clip c, double at);
Frame Mixed(const Frame& a, const Frame& b, double t);

} // namespace motion
} // namespace yr
