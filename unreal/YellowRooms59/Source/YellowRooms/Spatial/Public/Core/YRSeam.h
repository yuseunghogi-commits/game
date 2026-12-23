// Where Level 0 comes to its end: a corridor through the outer wall whose carpet turns blue, step by step, and in
// which one weighs less and less. It leads to Level 0.5. It lies outside the grid of regions, so nothing the
// director does can touch it; the region it leaves from never changes again.
#pragma once

#include "YRWorld.h"

namespace yr {

namespace seam {
constexpr double kHalf = 0.75, kLong = 16.0;  // half its width, and how far it goes (m); as high as the level
constexpr double kBare = 2.4;                 // over so much of its end the walls and the ceiling are gone
constexpr double kPast = kLong - 2.6;         // from here on one is in Level 0.5
} // namespace seam

bool HasSeam(const World& w);
/** Put it somewhere on the outer wall. For a world that has just been made, or a save from before there was one. */
void ChooseSeam(World& w, uint32_t pick);

/** Its axes: `x`, `z` the middle of its mouth, `dx`, `dz` the way it goes. Across it, to the right: (-dz, dx). */
struct SeamLine { double x = 0, z = 0, dx = 1, dz = 0; };
SeamLine SeamOf(const World& w);
/** How far into it a point is (m); 0 at the wall and before it, and anywhere else. */
double SeamDepth(const World& w, double x, double z);
/** The share of one's weight that is left so far in: 1 to three tenths. */
double SeamWeight(double depth);
/** How blue the carpet is: 0 as in Level 0, 1 as in Level 0.5. */
double SeamBlue(double depth);
/** The nearest point inside the map, for whatever only knows the map. */
void IntoMap(double& x, double& z);

} // namespace yr
