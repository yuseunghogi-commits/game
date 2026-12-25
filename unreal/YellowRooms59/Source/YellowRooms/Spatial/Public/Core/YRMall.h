// Level 5, Tansy Cross: some 520 x 340 m of shopping centre that is four ages old at once. An original place:
// its plan, its look, its shop names, its rules and its way out were made for this game.
//
// Wide ways between blocks of shops, narrow corridors for the staff behind them, supermarkets, food halls,
// cinema lobbies, small patios, folded passages that come out elsewhere. Laid out once from the seed; what
// changes is its age: new, worn, left behind, in ruins.
//
// The way out: in the middle stands the Well, a court with a dead escalator, and a way leads all round it. Once
// round, the way the leaves in the floor grow, and everything is one age older; once round the other way and
// it is one age younger. The grille before the Well only falls away in the last age. The gate at the foot of the
// escalator hangs on two bolts that are drawn by two handles far off behind the shops; lines on the floor lead
// there. One of them stands in a room that is shut off once the place is no longer new, the other in one that is
// still boarded up while it is; and in the later ages both are rusted fast. What has been drawn stays drawn.
#pragma once

#include "YRPlan.h"
#include "YRSense.h"

namespace yr {
namespace mall {

enum Kind : int { Walk, Shop, Back, Stock, Odd, Market, Food, Cinema, Patio, Ring, Well, Gate /* the opening of the Well */, Doorway, Front /* a shop's wide opening */, Folded, WayOut };
enum class Thing : int { Planter, Bench, Bin, Rack, Shelf, Counter, Table, Chair, Bust, Phone, Vending, Trolley, Till, Crate, Stall, Fountain, Board, Ride, Ladder };
enum class Trade : int { Clothes, Books, Food, Shoes, Home, Toys, Cafe, Sound, Empty, Count };

struct V3 { double x = 0, y = 0, z = 0; };
struct Zone { double turn = 0; int look = 0; };

/** A doorway or a shop's opening, for its frame: from the face at `a` through the wall to the face at `b`. */
struct Opening { plan::P2 a, b, n; double w = 1, h = 2.2; int from = 0, to = 0; };
/** A shop's name over its opening, or over a front that is shut; `at` on the wall's face, `y` its middle. */
struct Sign { plan::P2 at, n; double y = 3.2, w = 2.4; int name = 0; int shape = 0; };
constexpr int kNames = 24;
enum class Closed : int { Roller, Window, Boards, Posters };
/** A shop that is never open, seen from the way before it. A window is let into the wall: `deep` behind its face is room for what it shows, and `lamp` lights that. */
struct Shut { plan::P2 at, n; double w = 3; Closed kind = Closed::Roller; int look = 0; int shape = 0; double deep = 0; int lamp = -1; };
/** What shows the goods of a window, along it from its middle, to the right for whoever stands before it; a wide one has a door at its other end (-1 left, 1 right). */
struct Pane { double x0 = 0, x1 = 0; int door = 0; };
Pane PaneOf(const Shut& s);
/** Its posts are so wide; it is glazed between these heights, stands out so far, and is let into the wall no farther than kPaneDeep. */
constexpr double kPanePost = 0.10, kPaneFoot = 0.38, kPaneHead = 2.72, kPaneOut = 0.14, kPaneDeep = 0.62;
/** A window in the ceiling, dark at night and bright in the last age; `hole`: only torn open by then. */
struct Sky { plan::P2 at; double turn = 0, l = 3, w = 1.8; int shape = 0; int lamp = -1; bool hole = false; };
/** A piece of the painted line that leads to a handle. */
struct Line { plan::P2 a, b; int which = 0; int shape = 0; };
/** One of the four pictures in the floor of the way round: acorn, sapling, tree, stump. */
struct Medal { plan::P2 at; double turn = 0; int stage = 0; int shape = 0; };

struct Dressing { std::vector<int> openings, signs, shuts, skies, lines, medals; }; // of one chunk

struct Fixture { double x = 0, z = 0; plan::P2 n; int shape = 0; };
struct DoorOut { double x = 0, z = 0, turn = 0; double w = 2.2, h = 2.9; }; // the middle of its sill; it is entered along +turn

constexpr int kAges = 4, kFirstAge = 1;
struct State {
  int age = kFirstAge;
  bool drawn[2] = {false, false};
  bool Open() const { return drawn[0] && drawn[1]; }
};
/** What may stand in the way: the grille before the Well, what shuts off the two handles, the gate of the escalator. */
enum class Bar : int { Grille, Roller, Boards, Gate };
bool Barred(const State& s, Bar what);

struct Level {
  uint32_t seed = 0;
  plan::Plan map;
  std::vector<Zone> zones;
  std::vector<Opening> openings;
  std::vector<Sign> signs;
  std::vector<Shut> shuts;
  std::vector<Sky> skies;
  std::vector<Line> lines;
  std::vector<Medal> medals;
  std::vector<Dressing> dressing;
  std::vector<int> skyOf;  // by lamp: index of its sky, -1 for a lamp
  std::vector<int> shutOf; // by lamp: index of the window it lights, -1 for any other
  std::vector<int> thingOf; // by lamp: index of the machine or booth (map.props) that shines there, -1 for any other
  std::vector<int> tradeOf; // by shape: Trade of a shop, -1 for none
  plan::Pose start;
  plan::P2 middle;         // of the Well
  double turn = 0;         // of the Well
  double halfW = 0, halfD = 0; // of the ground within the way round, outer walls included
  DoorOut door;
  Opening grille;          // as an opening: from the way round into the Well
  Opening shutOff[2];      // the doorway of each handle's room
  Fixture handle[2];
  double handleWalk[2] = {0, 0}; // m from the grille
  int rooms = 0;
};

constexpr double kWide = 520.0, kDeep = 340.0;
constexpr double kWalkHeight = 4.2, kLampDrop = 0.12;
double HighOf(int kind);
/** False when this seed gives no valid level; the caller takes another. */
bool Build(Level& level, uint32_t seed);
/** Stands for the finished map: a save made on another one names other things (as pipes::Print). */
uint32_t Print(const Level& level);

/** How a lamp of the plan is at that age: one of yr::TubeLight's styles when it fails, -1 burning steadily, kOut without light. */
constexpr int kOut = -2;
int StyleAt(const Level& level, int lamp, int age);
/** Is there still light in a machine that sells things, or in the booth of a cinema? `look` is the thing's own. */
bool Shines(uint32_t look, int age);
/** Share of a lamp's power at that age and time (s): out, burning, or failing. Windows in the ceiling only light the last age. */
double Burns(const Level& level, int lamp, int age, double time);

// ---- once round
class Round {
public:
  /** The player is here now. +1 when that completes a round the way things grow older, -1 the other way, else 0. */
  int Step(const Level& level, double x, double z);
  double gone = 0; // turned about the middle since the round began (radians)
private:
  bool on_ = false;
  double last_ = 0;
};
/** The age after a round; the first and the last have no neighbour. */
int After(int age, int way);

// ---- the handles
V3 PlaceOf(const Level& level, int which);
/** The handle someone looking along `look` (unit, y up) from `eye` means, within reach; -1 for none. */
int AimedAt(const Level& level, V3 eye, V3 look);
/** Does it still turn at that age? */
inline bool Turns(int age) { return age <= 1; }

bool PastDoor(const Level& level, double x, double z);

} // namespace mall
} // namespace yr
