// The light of Level 0.5. Nothing in it moves and no lamp fails, so what falls on every surface is worked
// out once: the glow of the mist from all sides, the lamps of the yellow rooms, and what the surfaces throw
// back at each other. The game draws the result as it is, without a single light of its own.
#pragma once

#include "Core/YRDrift.h"

#include <functional>

namespace yr {
namespace drift {

/** How brightly the mist glows in a direction, seen from a height (cd/m2). */
V3 Glow(V3 dir, double y);
/** The same as one colour, for what is lost in it. */
V3 MistColour(double y);
constexpr double kMistPerM = 0.0165;  // how much of what one sees it takes a metre
constexpr double kClearIndoors = 11; // with walls all round, it only begins so far off (m)

/** Where along an edge of length `w` the light is known: closer together at the ends, where walls stand. */
double LightAt(int i, int n, double w);
int LightCount(double w, bool indoors);
/** Give every facet its places in Map::light. Called by Build. */
void Reserve(Map& m);
/** The light at a place of a facet (over pi: what a white surface would show, cd/m2). */
V3 LightOn(const Map& m, const Facet& f, double a, double b);

/** Work it out. `each` runs a job for 0..n-1 in any order, or at once on several threads. */
using ForEach = std::function<void(int n, const std::function<void(int)>& job)>;
void BakeLight(Map& m, const ForEach& each = {});

} // namespace drift
} // namespace yr
