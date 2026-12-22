// How a failing lamp burns: going out, staying dark for a while, and striking again.
//
// Everything follows from the lamp and the time alone, so that the lens, the light it gives off, its
// sound and a saved game always agree. Never more than three flashes within a second, however bad the
// tube, for the sake of players who cannot bear them.
#pragma once

#include "YRWorld.h"

namespace yr {

constexpr int kTubeStyles = 4;
/**
 * A tube of Level 1 at a time (s): 1 burning, 0 dark, something between while it goes out or strikes.
 * `style`: 0 goes out every few seconds, 1 is off about as long as it is on, 2 is off most of the time,
 * 3 only winks; below 0 it burns steadily. `key`: which tube; no two keep the same time.
 */
double TubeLight(uint32_t key, int style, double t);
/** The share of its light that a fixture of a region gives off right now (`index` in AllFixtures). */
double LampNow(const World& w, int region, int index, double t);
/** Does LampNow change with time for any lamp of this region? */
bool LampsVary(const World& w, int region);

} // namespace yr
