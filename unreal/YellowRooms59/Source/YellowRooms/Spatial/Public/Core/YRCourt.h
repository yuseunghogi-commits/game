// Level 13, Bryony Court: some 360 x 300 m of small rooms and narrow corridors behind the windows of thirty courtyards.
// An original place: its plan, its look, its rule and its way out were made for this game.
//
// The courtyards lie indoors. Their walls are four storeys of windows, all alike and evenly spaced, nearly all with
// their curtains drawn; each yard faces another way. Behind every window of the ground floor there is a room one can
// go into, and behind those rooms others, in layers. The windows further up are only looked at.
//
// The way out: in every yard a few windows have their curtains open, and behind them lies a piece of a level the
// player has come through. At first all of them show it as it was before the player came. Any of them can be climbed
// through, and leads out at the window across the same yard; once that has been done, they are not all as before any
// more. The nearer the yard is to the right one, the more of what was done can be seen; one window of one yard shows
// all of it, the way this player did it, and leads out. Beside it another shows all of it as somebody else would have
// done it. When nobody looks, other windows are open. The pale path of each yard leads to the gate that is on the way
// to the right one.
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
constexpr int kScenes = 13, kAll = 7, kHowMost = 16;
/** In so many ways it can have been done, as far as it shows: the colour of the can that was caught (5), the hull of the ship
    at which the water turned (6), the seats of the car whose brake was pulled and which of its two handles (4 x 2), the case
    whose tag was torn off (12), the walls of the room in the picture that made place for the canvas (6, or neither of those). */
constexpr int kHows[kScenes] = {1, 1, 1, 1, 1, 1, 1, 1, 5, 6, 8, 12, 7};
/** Can two ways of one scene be told apart at a glance? Only such ones are shown side by side. */
bool Unlike(int scene, int a, int b);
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
  int most = 0;        // so many marks its scenes show at the most; kAll's three only in the right yard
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
  Scene scene = Scene::Tunnel; // behind the window that is, for whoever did none of the later levels
  plan::Pose start;
  double walk = 0;           // m from the start to the right yard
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
  int lead = -1;                 // the scene behind the one that leads out
  Deeds deeds;
  int HowOf(int scene) const { return std::max(0, deeds.how[static_cast<size_t>(scene)]); }
  /** The stage that leads out; -1 until somebody has climbed through another. */
  int Right(const Level& level) const;
};

/** False when this seed gives no valid level; the caller takes another. */
bool Build(Level& level, uint32_t seed);
/** Stands for the finished map (as pipes::Print). */
uint32_t Print(const Level& level);

State Begin(const Level& level, const Deeds& deeds = Deeds());
/** Somebody climbs through a window. The first time every window of every yard changes, wherever one looks (it is dark then): true. */
bool Stir(const Level& level, State& state);
/** Other windows of this yard are open from now on. The one that leads out is never the same twice running. */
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
