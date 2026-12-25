// Level 9: a sea without its water. 600 x 600 m of mud flats, cut up by channels deeper than a person; out past any edge
// it begins again on the other side, so nobody comes to an end of it.
//
//   flats      cells round scattered middles, some grown together into islands (LandAt)
//   channels   between the islands; their banks are too steep to climb but for the ramps
//   crossings  what leads from island to island over a channel: footbridges, dams of stone, and barges, which lie on the
//              channel's bed until there is water to carry them
//   trails     footprints. All of them point from the sea to the breakwater. All but one begin at a stranded ship.
//
// Everything is laid out from one number, on heights known every half metre; what is seen and trodden is worked out finer (Fine).
#pragma once

#include "Core/YRFoot.h"
#include "Core/YRPlan.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

namespace yr {
namespace sea {

using plan::P2;
using drift::V3;

constexpr double kSize = 600;             // m, either way; then it begins again
constexpr int kGrid = 1200;               // heights along a side
constexpr double kDeep = 2.75;            // the beds of the channels below the flats
constexpr double kEbb = -2.72, kFlood = -.42; // where the water stands, before and after
constexpr double kWade = .40;             // m: deeper water takes one's feet away
constexpr double kSteep = .78;            // the slope (rise over run) up to which mud holds a foot
constexpr double kWallTop = 1.90, kWallHalf = 2.3; // the breakwater

/** The way from one place to another by the shorter way round. */
inline double Round(double d) { return d - kSize * std::floor(d / kSize + .5); }
inline P2 To(P2 a, P2 b) { return {Round(b.x - a.x), Round(b.z - a.z)}; }
inline double Apart(P2 a, P2 b) { return plan::Length(To(a, b)); }
inline P2 In(P2 p) { return {p.x - kSize * std::floor(p.x / kSize), p.z - kSize * std::floor(p.z / kSize)}; }

/** Smooth lumps, 0 to 1, `n` of them along a side. */
double Noise(P2 p, int n, uint32_t seed);

struct Flat { P2 at; int island = 0; };
enum class Over : uint8_t { Barge, Bridge, Dam };
struct Crossing {
  P2 a, b;             // on the edge of either bank
  Over how = Over::Bridge;
  P2 at;               // its middle
  double turn = 0;     // from a to b
  double span = 0, hull = 0; // m from edge to edge, and how long the barge is
  double lie = 0;      // a barge: the height of its underside while it lies
  double lean = 0;     // and how far to the side it leans then
  uint32_t look = 0;
};
constexpr double kHullHigh = 1.05, kHullDraws = .50, kBargeHalf = 1.65, kStageHalf = .8, kBridgeHalf = .75, kDeck = .16; // a barge's sides, how deep it goes; half widths; the height of planks above the flats

/** A stranded ship. Its bow points along `turn`; `roll` is how far it has fallen over, to the right if above nought. */
struct Ship { P2 at; double turn = 0, roll = 0, lie = 0, size = 1; bool floats = false; uint32_t look = 0; };
constexpr double kShipLong = 15.5, kShipWide = 4.6, kShipHigh = 2.5;

struct Print { P2 at; double y = 0, turn = 0; float heel = 1, toe = 1, size = 1; bool left = false; }; // `turn`: where the toes point (0: along -z)
struct Trail {
  P2 stair;                   // where it reaches the breakwater
  int ship = -1;              // where it begins; the backward one: the ship it bumped into
  bool backward = false;
  std::vector<P2> way;        // from the breakwater outwards
  std::vector<Print> prints;  // likewise
  int bump = 0;               // the print before the ship's side
};

enum Kind : uint8_t { Roof, Pole, LampPost, Stakes, Buoy, Anchor, SunkCar, Crates, Pots, Tyre, Driftwood, Rock, Bench, Chair, Kinds };
struct Thing { Kind kind = Rock; P2 at; double turn = 0, y = 0, lean = 0, size = 1; uint32_t look = 0; };

/** Steps from the breakwater down to the mud: `side` +1 on its east. They go down along +z or -z. */
struct Steps { P2 top; int side = 1, way = 1; };
constexpr int kWallSteps = 11;
constexpr double kStepLong = .30, kStepsWide = 1.2;

/** The way down in the middle of the mud. Along `turn` one goes in and down. */
struct Entrance { P2 at; double turn = 0, y = 0; };
constexpr int kDownSteps = 17;
constexpr double kDownRise = .17, kDownRun = .29, kDownHalf = 1.25, kDownHall = 9.0, kDownHigh = 2.45, kSill = .34;

/** What the flats and the channels between them are worked out from. */
struct Terrain;
/** Where in a bank a place is. */
struct Bank { double along = 0, down = 0; int who = -1; }; // m along the channel; 0 at its edge to 1 at its foot; which one, -1: in none

struct Level {
  uint32_t seed = 0;
  std::vector<float> high;       // kGrid x kGrid, row by row along x
  std::shared_ptr<const Terrain> lay;
  std::vector<Flat> flats;
  int islands = 0;
  std::vector<Crossing> crossings;
  std::vector<Ship> ships;
  std::vector<Trail> trails;     // [0] is the one that was walked backwards
  std::vector<Thing> things;
  std::vector<Steps> steps;
  Entrance out;
  int outFlat = 0;
  double startZ = 0;             // of the hut on the breakwater

  /** The height of the ground, anywhere, as the level was laid out on it: between the places `high` knows. */
  double High(double x, double z) const;
  /** The same as one sees and treads it: worked out for the very place, so that a bank is round and not cut in half metres. */
  double Fine(double x, double z, Bank* in = nullptr) const;
  /** Which way it rises, and how steeply. */
  P2 Rise(double x, double z) const;
  /** The breakwater's middle line. */
  static double WallX(double z);
  static double WallTurn(double z); // its direction, from +x
  /** Inside the hole where the stairs go down? */
  bool InShaft(double x, double z, double more = 0) const;
  P2 ShaftAt(double along, double across) const;
};

/** `each`: runs jobs, at the same time if it can. */
bool Build(Level& out, uint32_t seed, const std::function<void(int, const std::function<void(int)>&)>& each);
uint64_t PrintOf(const Level& l);

/** What one walks on and into, but for the ground itself and what floats. */
void Solids(const Level& l, std::vector<Upright>& out);
/** A barge as it is with the water at `water`: how high its underside is, and its leaning. */
double Lies(double lie, double water, double draws = kHullDraws);
void BargeSolids(const Crossing& c, double under, std::vector<Upright>& out);
void ShipSolids(const Ship& s, double lie, std::vector<Upright>& out);

/** Where one can go on foot, metre by metre: for laying trails, and for the tests. */
class WalkMap {
public:
  static constexpr int kSide = 600;
  static constexpr size_t kCells = static_cast<size_t>(kSide) * kSide;
  /** With the water at kEbb or at kFlood. */
  WalkMap(const Level& l, bool flood);
  /** Cells are numbered row by row; above kCells: on the planks over that cell. */
  static size_t Cell(P2 p);
  static P2 Middle(size_t c);
  bool Open(size_t c) const { return open_[c] != 0; }
  double Height(size_t c) const { return high_[c]; }
  /** What can be stepped to: gently, up or down; `slide` 1: down a bank as well; -1: from where one slides here. */
  void Next(size_t c, int slide, const std::function<void(size_t, double)>& fn) const;
  /** The cheapest way; empty for none. `dear`: what a metre costs more there. */
  std::vector<size_t> Way(size_t from, size_t to, const std::vector<float>* dear = nullptr) const;
  /** All that can be reached, or with `back` all from where `from` can be reached. */
  std::vector<uint8_t> Reached(size_t from, bool slide, bool back = false) const;

private:
  std::vector<float> high_;
  std::vector<uint8_t> open_;
};

} // namespace sea
} // namespace yr
