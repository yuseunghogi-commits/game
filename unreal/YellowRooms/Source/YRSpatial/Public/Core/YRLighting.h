// Which troffers get one of the game's real (rect) lights, and how far each light may reach.
// The rule that keeps light from leaking through walls: a light either casts shadows, or its reach
// is limited to the troffer's leak-free radius (LeakFreeRadius in YRSense.h), inside which every
// free cell is in plain view of the troffer. Engine-independent so that it can be tested here.
#pragma once

#include <cstdint>
#include <vector>

namespace yr {

constexpr uint64_t kNoFixture = ~0ull;

struct LightCandidate {
  uint64_t key = kNoFixture; // the game's id of the troffer
  double rank = 0;           // lower is more important (e.g. distance, penalised when out of sight)
  double leakR = -1;         // leak-free radius (m); < 0 when not known yet
};

struct LightSlot {
  uint64_t key = kNoFixture; // troffer shown by this light, kNoFixture = light off
  double radius = 0;         // reach (m)
  bool shadowed = false;
};

/**
 * Fill `total` lights, the first `shadowed` of which cast shadows, from the candidates in rank order.
 * A troffer whose leak-free radius covers the full reach takes an unshadowed light at full reach
 * (or a shadowed one when none is left). Any other troffer needs a shadowed light; failing that it
 * takes an unshadowed light cut to its leak-free radius, if that is at least `minPlainR`, or none.
 * Troffers already shown by a light of the right kind keep that light (`prev`: last keys per slot),
 * so lights do not jump between troffers while the choice holds.
 */
std::vector<LightSlot> AssignLights(std::vector<LightCandidate> cands, int shadowed, int total, double fullR, double minPlainR, const std::vector<uint64_t>& prev);

} // namespace yr
