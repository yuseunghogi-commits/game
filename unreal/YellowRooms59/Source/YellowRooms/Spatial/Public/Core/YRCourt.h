// Level 13, Bryony Court: some 360 x 300 m of small rooms and narrow corridors behind the windows of thirty courtyards.
// An original place: its plan, its look, its rule and its way out were made for this game.
//
// The courtyards lie indoors. Their walls are four storeys of windows, all alike and evenly spaced, nearly all with
// their curtains drawn; each yard faces another way. Behind every window of the ground floor there is a room one can
// go into, and behind those rooms others, in layers. The windows further up are only looked at.
//
// In every yard a few windows have their curtains open, and behind them lies a piece of a level the player has come
// through. Any of them can be climbed through, and leads out at the window across the same yard. When nobody looks,
// other windows are open.
//
// The way out: the player comes in by a window and stands before it. The first time they climb through one, it takes
// them to another yard far off, and then everything has changed. The way back out is the window they came in by. The
// pale path of each yard leads to the gate that is on the way to its yard; there three windows look alike and show the
// place they came from, and only one of them is it. The others lead far off again.
#pragma once

#include "YRPlan.h"
#include "YRSense.h"

#include <algorithm>
#include <array>

namespace yr {
namespace court {

enum Kind : int { Yard /* moss */, Stone /* the path */, Gate, Hall, Cell, Odd, Front /* a room with a window */, Sill /* of a window */, Niche /* behind the window of a scene */, Doorway, Folded };
enum class Thing : int { Bench, Urn, Basin /* a dry fountain */, Post /* a lamp that is out */, Statue, Chair, Table, Bed, Wardrobe, Shelf, Stove, Sink, Crate, Stool, Rug, Heap /* of moss */,
  Armchair, Sofa, Dresser, Nightstand, Trunk, Cartons, SideTable, Screen, Basket, Tub, Toilet, Floorlamp, Sideboard, Line /* with washing on it */ };

constexpr double kWide = 360.0, kDeep = 300.0;
/** One window to every so many metres of wall, and its measures; so high is a storey, so many are there. */
constexpr double kPitch = 3.3, kPaneW = 1.5, kSillHigh = 0.55, kHead = 2.45, kStorey = 3.25;
constexpr int kStoreys = 4;
constexpr double kYardHigh = kStorey * kStoreys;
/** The wall of a yard, how deep a shut window lies in it, the rooms behind, and the corridor round them. */
constexpr double kWall = 0.36, kReveal = 0.16, kRoomDeep = 3.3, kParting = 0.30, kRing = 1.45;
/** What lies behind the window of a scene. */
constexpr double kNicheW = 2.9, kNicheDeep = 2.4, kNicheFloor = 0.45, kNicheHigh = 2.75, kStageLamp = 1.93;

/** What a scene shows: a piece of the level of that number; and three things of each that the player did there. */
enum class Scene : int { Yellow, Garage, Tunnel, Inn, School, Mall, Street, Pools, Stairs, Sea, Train, Airport, Museum };
constexpr int kLead = static_cast<int>(Scene::Museum); // the level before this one
constexpr int kScenes = 13, kAll = 7, kHowMost = 16;
/** In so many ways it can have been done, as far as it shows: the colour of the can that was caught (5), the hull of the ship
    at which the water turned (6), the seats of the car whose brake was pulled and which of its two handles (4 x 2), the case
    that stood nearest to the gate that was called (12), the walls of the room from which the picture was entered (6, or neither of those). */
constexpr int kHows[kScenes] = {1, 1, 1, 1, 1, 1, 1, 1, 5, 6, 8, 12, 7};
/** By level: how this player did it; below 0 when that is not known. */
struct Deeds {
  std::array<int, kScenes> how;
  Deeds() { how.fill(-1); }
};
/** A window of the ground floor: its curtains open on a scene or, below 0, drawn. */
struct Show {
  int scene = -1;
  int marks = 0; // of what was done, by bits
  int how = 0;   // and in which way, below kHows
  bool operator==(const Show& o) const { return scene == o.scene && marks == o.marks && how == o.how; }
};

struct Zone { double turn = 0; int look = 0; };

/** One stretch of a yard's wall, kPitch wide, with a window in every storey, or a gate at its foot. */
enum class Pane : int { Blind /* no room behind it */, Drawn, Through /* one sees into the room and out of it */, Stage, Gate };
struct Bay {
  plan::P2 at, n;      // the middle of its foot; into the yard
  int yard = 0;
  Pane what = Pane::Drawn;
  int across = -1;     // the bay opposite
  int stage = -1;
  int room = -1;       // the shape of the room behind it
  int lit = 0;         // the storeys with a light behind the curtain, by bits
  uint32_t look = 0;
};

struct Yard_ {
  plan::P2 at;
  double turn = 0;
  int zone = 0;
  std::vector<int> bays, stages, gates; // the last: bays
  int most = 0;        // so many marks its scenes show at the most; all three only in the right yard
  double walk = 0;     // m from here to the right yard
  int toward = -1;     // the gate the path leads to; -1 in the right yard
};

struct Dressing { std::vector<int> bays, openings; }; // of one chunk

struct Opening { plan::P2 a, b, n; double w = 1, h = 2.1; int from = 0, to = 0; };

struct Level {
  uint32_t seed = 0;
  plan::Plan map;
  std::vector<Zone> zones;
  std::vector<Yard_> yards;
  std::vector<Bay> bays;
  std::vector<int> stages;   // the bays with one
  std::vector<int> stageLamp; // by stage
  std::vector<Opening> openings;
  std::vector<Dressing> dressing;
  int right = -1;            // the yard with the way out
  int home = -1;             // the stage of the window one comes in by, and goes out by
  plan::Pose start;          // before it
  plan::Pose away;           // where one gets to by the first window, whichever it is, and by a wrong one there
  double walk = 0;           // m from there to the right yard
  int rooms = 0;

  std::vector<double> floor; // by shape; above 0 only in windows and behind them, where nobody stands
};
double HighOf(int kind);

/** Which windows are open and on what. */
struct State {
  std::vector<Show> shows;       // by stage
  std::vector<uint32_t> draws;   // by yard: how often its windows have changed
  std::vector<uint8_t> seen;     // by yard: a scene of it was in view since then
  std::vector<double> away;      // and for how long (s) none has been
  bool stirred = false;          // somebody has climbed through one
  Deeds deeds;
  int HowOf(int scene) const { return std::max(0, deeds.how[static_cast<size_t>(scene)]); }
  /** The stage that leads out; -1 until somebody has climbed through one. */
  int Right(const Level& level) const { return stirred ? level.home : -1; }
};

/** False when this seed gives no valid level; the caller takes another. */
bool Build(Level& level, uint32_t seed);
/** Stands for the finished map (as pipes::Print). */
uint32_t Print(const Level& level);

State Begin(const Level& level, const Deeds& deeds = Deeds());
/** Somebody climbs through the window of that stage: where they come out. The first time every window of every yard changes, wherever one looks (it is dark then). */
plan::Pose Climb(const Level& level, State& state, int stage);
/** Other windows of this yard are open from now on. The one that leads out stays open once somebody has climbed through one. */
void Draw(const Level& level, State& state, int yard);
/** Is the window of this stage in view, near enough to make out what is behind it? */
bool InView(const Level& level, int stage, const Camera2D& cam);
/** Once per frame: yards whose scenes were seen and are out of sight for a moment change. Returns those that did. */
std::vector<int> Watch(const Level& level, State& state, const Camera2D& cam, double seconds);

struct V3 { double x = 0, y = 0, z = 0; };
/** The stage with open curtains someone looking along `look` (unit, y up) from `eye` means, within reach; -1 for none. */
int AimedAt(const Level& level, const State& state, V3 eye, V3 look);
/** Where one stands after climbing through: before the window across the yard, one's back to it. */
plan::Pose Across(const Level& level, int stage);

} // namespace court
} // namespace yr
