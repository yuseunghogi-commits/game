// Service passages: the physical side of the non-Euclidean topology.
//
// A passage is a folded corridor: mouth A -> lane A -> U-turn -> lane B -> U-turn -> lane C -> mouth C.
// No straight sightline goes round a U-turn, so from near the middle of lane B (the seam) nothing
// outside the passage can be seen. Every passage has the same interior in its own local frame,
// so crossing the seam can continue in another passage's lane B elsewhere on the map without any
// visible change. Where the seam leads is decided by YRTopology, not by geometry.
#pragma once

#include "YRTypes.h"
#include "YRRng.h"

namespace yr {

struct Solid;

constexpr double kLaneP = 1.8;            // lane pitch; clear lane width 1.65 m
constexpr double kLaneB = 4.8;            // length of lane B between the turns
constexpr double kSeam = kLaneB / 2;      // seam position along lane B
constexpr double kMouthH = 2.2;           // mouth opening height

void ToWorld(const Passage& p, double u, double v, double& x, double& z);
void ToLocal(const Passage& p, double x, double z, double& u, double& v);
Rect RectToWorld(const Passage& p, const Rect& local);
/** Wall centrelines in local coordinates (identical in every passage where visible from lane B). */
std::vector<Wall> LocalWalls(bool mouthASide, bool mouthCSide);
std::vector<Wall> PassageWalls(const Passage& p);
std::vector<Fixture> PassageFixtures(const Passage& p);
Rect LocalFoot();
Rect Footprint(const Passage& p);
Rect InnerRect(const Passage& p);

struct Mouth { char side; double x, z, dx, dz; };
void Mouths(const Passage& p, Mouth out[2]);
/** Floor in front of each mouth that must stay clear. */
void Approaches(const Passage& p, Rect out[2], double depth = 1.8);
bool InsideFootprint(const Passage& p, double x, double z, double m = 0);

/** +1 if the step a->b crossed the seam towards +u, -1 the other way, 0 otherwise. */
int SeamCrossing(const Passage& p, double ax, double az, double bx, double bz);

/** Carry a pose (position, yaw in radians about the up axis, 0 = facing -z) between passage frames. */
struct Pose { double x, z, yaw; };
Pose Carry(const Passage& from, const Passage& to, const Pose& pose);

struct FitOptions {
  const std::vector<Solid>* solids = nullptr; // what stays (must keep clear)
  std::vector<Rect> avoid;                    // holes, other passages
  double margin = 1.0;
  int tries = 60;
};
bool PassageFits(const Passage& p, const Rect& region, const FitOptions& o);
bool FitPassage(const std::string& id, const Rect& region, Rng& r, const FitOptions& o, Passage& out);

} // namespace yr
