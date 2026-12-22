// Level 1's layout: a concrete building that is part car park, part warehouse.
//
// The structure is fixed: one region is one bay (16.7 x 8.3 m) with a drive aisle down its middle, a
// row of two columns across it and stalls on both sides. The bays belong to areas (parking halls,
// storage, service corridors, one unlit hall), and the areas never change either. What does change
// when a region is rebuilt is what stands in the structure: walls between bays, openings between
// areas, crates, the cars left in the stalls and which lights work.
//
// An aisle runs along z. Where walls and crates may stand is ruled so that every aisle, corridor and
// possible doorway is clear by construction; BayDefect checks the result all the same.
#pragma once

#include "YRGenerate.h"

#include <utility>

namespace yr {
namespace bays {
constexpr double kColumn = 0.8;       // column side
constexpr double kColumnOff = 3.75;   // column centres from the aisle's middle: a 6.7 m aisle
constexpr double kCorridor = 2.0;     // service corridors, between solid blocks
constexpr double kDoor = 1.4;
constexpr double kGate = 5.5;         // where cars passed, across the line between two bays
constexpr double kDoorOff = 1.9;      // doors beside an aisle: this far south of the row of columns
constexpr double kStrip = 1.8;        // way round a folded passage
constexpr double kCrateReach = 7.0;   // crates stay this close to the aisle's middle
constexpr double kStallMid = 1.69;    // middles of the stalls beside a column, off its row; a third lies on the line between two bays
constexpr double kCarReach = 8.05;    // cars stand between the aisle and here
constexpr double kCarAisle = 3.2;     // and leave this much on both sides of the aisle's middle
// heights (m)
constexpr double kHeight = 3.3;       // floor to slab
constexpr double kBeam = 2.7;         // underside of the beams across the aisles, on every row of columns
constexpr double kRib = 2.88;         // underside of the beams along them
constexpr double kDoorHead = 2.2;
constexpr double kGateHead = 2.4;     // openings wider than a door
constexpr double kLamp = 2.95;        // underside of the tubes over the aisles
constexpr double kLampLow = 2.62;     // and in the service corridors

/** One part of the building: a block of regions of one kind (parking, storage, service). */
struct Area { int i = 0, j = 0, w = 1, h = 1; const char* kind = "parking"; bool unlit = false; };
/** How the building is divided up; covers the 6 x 12 grid. */
std::vector<Area> PlanAreas(uint32_t seed);
/** Length, width from mirror to mirror and height of a car (m). */
struct CarSize { double length = 0, width = 0, height = 0; };
CarSize SizeOf(CarKind k);
/** How crooked a car stands: a turn about its middle, from +x towards +z (radians). */
double CarTurn(const Car& c);
} // namespace bays

/** The floor a car takes up, however crooked it stands. */
Rect CarRect(const Car& c);
/** Openings the building has in the wall line on the west (side 0) or north (side 1) of a region:
 *  intervals along the line. Only where that line lies between two areas. */
std::vector<std::pair<double, double>> BayOpenings(const World& w, int region, int side);
/** Is this the region of a service area that holds a folded passage (an exit to somewhere else)? */
bool HoldsPassage(const World& w, int region);

/** Put a region together. `open`: leave every line passable, whatever chance would do. */
RegionContent BuildBay(const World& w, int region, const Recipe& rc, uint32_t seed, bool open);
/** The tube by the way out always works. */
void LightExit(const World& w, int region, RegionContent& c);
/** Regions put together one by one may want the stall on the line between them twice: no crate stands where a car does. */
void ShareStalls(const World& w, std::map<int, RegionContent>& contents);
/** nullptr when these contents fit the world around them and cut nothing off, otherwise a short reason. */
const char* BayDefect(const World& w, const std::map<int, RegionContent>& contents);

bool BuildBayWorld(World& world, uint32_t seed, StartInfo& start, const LevelProfile& level);

} // namespace yr
