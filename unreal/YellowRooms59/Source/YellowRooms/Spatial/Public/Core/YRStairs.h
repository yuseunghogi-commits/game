// Level 8: an emergency staircase without an end. Nine wells, twenty storeys, and on every storey a net of
// corridors and plant rooms of its own between some of the wells. The twenty storeys lie on top of each other in a
// ring: below the lowest comes the highest again.
//
// The rule: a can that is dropped down the gap of a well comes past again from above. In one well a rail is bent into
// the gap; a can dropped above that end of it is caught there, and with it the ring is broken: from then on the stairs
// have a top and a bottom, and at the bottom of that well a door.
#pragma once

#include "Core/YRFoot.h"
#include "Core/YRPlan.h"

#include <cstdint>
#include <functional>
#include <vector>

namespace yr {
namespace stairs {

using plan::P2;

constexpr int kStoreys = 20, kWells = 9;
constexpr double kSize = 246, kHigh = 3.4, kPeriod = kStoreys * kHigh, kSlab = .3;
// a well: u across it, v from the landing with the doors (front) to the half landing; two flights of ten risers
constexpr double kRise = .17, kTread = .28;
constexpr int kSteps = 9;               // treads of a flight; the tenth riser is the landing's
constexpr double kGapU = .36, kGapV = kSteps * kTread / 2, kHalfU = kGapU + 1.3, kHalfV = kGapV + 1.56;
constexpr double kDoorWide = 1.0, kDoorHigh = 2.1, kRail = .96, kCrook = .62; // kCrook: how far a bent rail reaches into the gap

enum Kind : int { Hall, Machine, TankRoom, Store, Lockers, Odd, Doorway, Landing };
/** Which way the rail before the gap is bent on a landing. */
enum class Bend : uint8_t { None, Into, Back, Torn };

struct Well {
  P2 at;
  double turn = 0;
  uint32_t doors = 0;                   // by storey: it opens into the corridors there
  uint32_t barred = 0;                  // by storey: the flights up from there are behind a grating
  Bend bend[kStoreys] = {};
  int paint = 0;
  bool Opens(int storey) const { return (doors >> storey) & 1u; }
  bool Barred(int storey) const { return (barred >> storey) & 1u; }
  P2 U() const { return {std::cos(turn), std::sin(turn)}; }
  P2 V() const { return {-std::sin(turn), std::cos(turn)}; }
  P2 At(double u, double v) const { return at + U() * u + V() * v; }
  P2 Of(P2 q) const { return {Dot(q - at, U()), Dot(q - at, V())}; } // x: u, z: v
};
struct Pipe { P2 a, b; double y = 2.3, r = .05; int look = 0; };
struct Run { P2 a, b; double w = 2; }; // a piece of corridor as it was laid
struct Storey {
  plan::Plan map;
  std::vector<Pipe> pipes;
  std::vector<std::vector<int>> pipesOf; // by chunk
  std::vector<Run> runs;
  int theme = 0;
  double turn = 0;
};
struct CanAt { int storey = 0; P2 at; uint32_t look = 0; };

struct Level {
  uint32_t seed = 0;
  std::vector<Storey> storeys;
  Well wells[kWells];
  int right = 0, crook = 0;             // the well where a can is caught, and the storey of its bent rail
  std::vector<CanAt> cans;
  int startWell = 0, startStorey = 0;
  int chunks = 0;                       // of each storey's map
};

/** `each`: runs n jobs, in any order and at the same time if it can. */
using Each = std::function<void(int, const std::function<void(int)>&)>;
bool Build(Level& out, uint32_t seed, const Each& each);
uint64_t PrintOf(const Level& l);

inline int Mod(int n) { return ((n % kStoreys) + kStoreys) % kStoreys; }
/** What one walks into in one storey of a well, its floor at 0. `flights`: the two flights with their rails as well. */
std::vector<Upright> WellSolids(const Well& w, int storey, bool flights = true);
/** Is every landing with a door to be reached from every other? `cut`: this flight upwards is missing in every well
    (-1: none), `well`, `flight`: and this one. */
bool AllJoined(const Level& l, int cut = -1, int well = -1, int flight = -1);
/** How far up from the caught can the building is cut open: that many storeys below it there is a floor. */
inline int BelowCrook(int above) { return above > kStoreys - 5 ? kStoreys - 1 - above : 4; }

} // namespace stairs
} // namespace yr
