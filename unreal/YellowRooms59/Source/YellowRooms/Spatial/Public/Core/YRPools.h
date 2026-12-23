// Level 7, Marram Baths: some 500 x 450 m of tiled halls, most of them under water. An original place: its plan,
// its look, its rule and its way out were made for this game.
//
// No corridors to speak of: hall opens into hall, square, round, turned out of line, with columns nobody needed;
// round passages are cut through all of it, square ones lie inside one another, folded ones come out elsewhere.
// The floor of most halls lies lower and is flooded to the knee; dry ones are joined to them by steps. Light comes
// from one side only, wherever one is.
//
// The way out: the water moves. The ripples start in one place and run on through every opening, so in each hall
// they come in by the opening that is nearer to where they start, and behind the columns, on the side away from it,
// the water lies still. In some halls there are two sets of them: the second comes back off a wall. Where the water
// does not move at all, nothing leads on. They start in the middle of a dark round basin, where steps with two rails
// go down under the water: that is the way out. Nothing has to be found, opened or changed.
#pragma once

#include "YRPlan.h"
#include "YRSchool.h"

namespace yr {
namespace pools {

enum Kind : int { Flood, Dark, Round, Odd, Source, Ring /* a round passage */, Dry, Deck /* a dry hall round a basin */, Walk, Basin, Island, Step, Doorway, Folded, WayOut };
enum class Thing : int { Bench, Lounger, Chair, Stack /* of floats */, Shower, Block /* to dive from */, Clock, Ladder, Tube /* afloat, with nobody in it */, Rope /* of floats */, Bin, Locker, Palm, Shelf /* for towels */, Basket, Perch /* whoever watched sat up there */, Board /* of foam, afloat */ };

constexpr double kSideX = 500.0, kSideZ = 450.0;
/** Heights, 0 being the dry floor: the water, the floor under it, a step. */
constexpr double kWater = -0.46, kBed = -0.80, kRise = 0.20, kRun = 0.32;
/** The steps that lead on go down this far, so many of them. */
constexpr int kDown = 9;
constexpr double kDownRun = 0.36, kDownWide = 2.0;

struct Zone { double turn = 0; int look = 0; };
struct Opening { plan::P2 a, b, n; double w = 1, h = 2.2, rise = 0; /* of its arch; 0: straight */ int from = 0, to = 0; double floor = 0; };
/** A row of windows; the measures of one are Level 4's (school::kPitch and so on), for the same rule draws the sun. */
struct Window { plan::P2 at, n; int count = 1; double head = 2.75; int shape = 0; bool sun = false; int lamp = -1; };
struct Column { plan::P2 at; double r = .3; /* to its flat sides */ int sides = 12; double turn = 0; int shape = 0; /* what it stands in */ };
/** Steps down into the water: `at` the middle of the upper edge, `n` the way they go down. */
struct Flight { plan::P2 at, n; double w = 1.4; int count = 3; double run = kRun; bool rails = false; int shape = 0; };
/** The edge of a dry floor over the water, seen from the water: the floor is on the right of a -> b. */
struct Edge { plan::P2 a, b, n; int shape = 0; double mitre = 0; /* how much wider a band along it is at its back, at each end, per metre of its depth */ };
/** What carries a dry floor or a step: an upright box from the bed up to `top`. */
struct Slab { plan::P2 at; double turn = 0, hu = 1, hv = 1, top = 0; int shape = 0; };

/** Where ripples come from, as seen from inside one body of water, and how far they have come by then. */
struct Spring { plan::P2 at; double start = 0; double wide = 1; plan::P2 across; };
struct Water {
  std::vector<Spring> springs;          // none: it lies still
  bool back = false;                    // a second set comes back off the wall through `wall`, `n` into the water
  plan::P2 wall, n;
  int arc = -1;                         // a round passage: they run along it
  double strength = 0;                  // where they come in
};
struct Arc { plan::P2 at; double r = 10, a0 = 0, a1 = 1; };
/** One set of ripples at a point: which way they run, how far they have come (m), how high they are (0..1). */
struct Ripple { plan::P2 way; double gone = 0, high = 0; };
struct Ripples { Ripple first, second; int from = 0; /* which spring the first set comes from */ };

struct Dressing { std::vector<int> openings, windows, columns, flights, edges, slabs; }; // of one chunk
struct DoorOut { double x = 0, z = 0, turn = 0, w = kDownWide; }; // the upper edge of the steps down; they go along +turn

struct Level {
  uint32_t seed = 0;
  plan::Plan map;
  std::vector<double> floor;   // by shape
  std::vector<int> waterOf;    // by shape: what water stands in it, -1 for none
  std::vector<int> columnOf;   // by shape: the column it is, -1 for none
  std::vector<Zone> zones;
  std::vector<Opening> openings;
  std::vector<Window> windows;
  std::vector<int> windowOf;   // by shape: the row of windows that lights it, -1 for none
  std::vector<Column> columns;
  std::vector<Flight> flights;
  std::vector<Edge> edges;
  std::vector<Slab> slabs;
  std::vector<Water> waters;
  std::vector<Arc> arcs;
  std::vector<Dressing> dressing;
  plan::Pose start;
  DoorOut door;
  double walk = 0;             // m from the start to the steps
  double wet = 0;              // share of the floor that is under water
  int rooms = 0;

  /** The floor a body stands on; 1e9 in solid. */
  double FloorHeight(plan::P2 q) const { const int s = map.FloorAt(q); return s < 0 ? 1e9 : floor[static_cast<size_t>(s)]; }
  bool Wet(plan::P2 q) const { const int s = map.FloorAt(q); return s >= 0 && floor[static_cast<size_t>(s)] < kWater; }
};

/** False when this seed gives no valid level; the caller takes another. */
bool Build(Level& level, uint32_t seed);
/** Stands for the finished map (as pipes::Print). */
uint32_t Print(const Level& level);

/** The ripples in one body of water at a point of it. How far they have come is told where it lies still too, so that it
    changes smoothly from place to place; `from`: seen from this spring only, whatever else reaches the point. */
Ripples At(const Level& level, int water, plan::P2 q, int from = -1);
constexpr double kSpeed = 0.55; // m/s they run
/** The sun over all of it, low, warm and never any lower. It falls in by the windows as it does in Level 4. */
school::Sun Day();

bool PastDoor(const Level& level, double x, double z);

} // namespace pools
} // namespace yr
