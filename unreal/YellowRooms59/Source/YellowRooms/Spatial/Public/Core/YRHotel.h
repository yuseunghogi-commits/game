// Level 3, the Lily Bell Inn: some 480 x 380 m of corridors, guest rooms, staff rooms and halls that
// somebody keeps in perfect order. An original place: its plan, its look, its rules and its way out were
// made for this game.
//
// Blocks of rooms between corridors, whole wings set in at an angle, dining rooms and ballrooms with
// corridors in rings round them, folded passages that come out elsewhere. Laid out once from the seed.
//
// The way out: a door without a number, in a wall where mostly there is none. Every so often the lamps before
// that wall falter, all of them in step, and for a few breaths it is there. Whoever walks through the inn
// sees a corridor blink where every other lamp burns steadily, and has to be before it in time.
//
// Whatever is put out of order here is put right again, one thing at a time, and never while it is watched.
#pragma once

#include "YRPlan.h"
#include "YRSense.h"

namespace yr {
namespace hotel {

enum Kind : int { Hall, Back, Guest, Bath, Staff, Odd, Lounge, Dining, Ball, Doorway, Folded, WayOut };
enum class Thing : int { Bed, Nightstand, Wardrobe, Desk, Chair, Armchair, Sofa, Table, RoundTable, Rug, Tub, Basin, Toilet, Linen, Trolley, Plant, Phonograph, Counter, Column, Radiator, Dresser, Floorlamp, SideTable, Trunk, Screen, Sideboard, Bookcase, Basket, Ironing, Console, Cartons };

struct V3 { double x = 0, y = 0, z = 0; };

struct Zone { double turn = 0; bool staff = false; int look = 0; };

/** A doorway, for its casing: from the face at `a` through the wall to the face at `b`. */
struct Opening { plan::P2 a, b, n; double w = 1, h = 2.1; int from = 0, to = 0; };
/** A door that is shut for good, with its number. */
struct Shut { plan::P2 at, n; int number = 0; int shape = 0; };
struct Picture { plan::P2 at, n; double y = 1.55, w = .5, h = .4; int look = 0; int shape = 0; };

struct DoorOut { double x = 0, z = 0, turn = 0; double w = 1.0, h = 2.1; }; // the middle of its sill; it is entered along +turn

struct Dressing { std::vector<int> openings, shuts, pictures; }; // of one chunk

struct Level {
  uint32_t seed = 0;
  plan::Plan map;
  std::vector<Zone> zones;
  std::vector<Opening> openings;
  std::vector<Shut> shuts;
  std::vector<Picture> pictures;
  std::vector<Dressing> dressing;
  std::vector<plan::P2> music; // where a phonograph plays
  plan::Pose start;
  DoorOut door;
  plan::P2 face, out;       // the wall the door is in where one stands before it, and its normal; mostly it is only wall
  double doorWalk = 0;      // m from the start to the door
  std::vector<int> faltering; // the lamps one sees that wall by
  int rooms = 0;
};

constexpr double kWide = 480.0, kDeep = 380.0;
constexpr double kHallHeight = 2.75, kLampHeight = 2.22;
/** False when this seed gives no valid level; the caller takes another. */
bool Build(Level& level, uint32_t seed);
/** Stands for the finished map: a save made on another one names other things (as pipes::Print). */
uint32_t Print(const Level& level);

// ---- what can be put out of order: lamps within reach, pictures
inline int LampThing(int lamp) { return 1 + 2 * lamp; }
inline int PictureThing(int picture) { return 2 + 2 * picture; }
inline int LampOf(int thing) { return thing > 0 && (thing & 1) ? thing / 2 : -1; }
inline int PictureOf(int thing) { return thing > 0 && !(thing & 1) ? thing / 2 - 1 : -1; }
/** Where a thing is. */
V3 PlaceOf(const Level& level, int thing);
/** What someone looking along `look` (unit, y up) from `eye` means, within reach; -1 for nothing. */
int AimedAt(const Level& level, V3 eye, V3 look);

/** Can it be seen from there now: inside the field of view, no wall between, not lost in the distance? */
bool InView(const Level& level, int thing, const Camera2D& cam);

/** How long putting one thing right takes (s). */
constexpr double kTidySeconds = 7.0;
/** Whoever keeps the inn: nobody ever sees them. */
class Keeper {
public:
  /** Put a thing out of order, or right again by hand. */
  void Touch(int thing);
  bool Untidy(int thing) const;
  /** Time passes; `seen`: the thing whose turn it is can be seen now. Returns what was put right, or -1. */
  int Tick(double seconds, bool seen);
  int Next() const { return queue.empty() ? -1 : queue.front(); }
  std::vector<int> queue; // in the order they were disturbed
  double done = 0;        // s spent on the first of them
};

// ---- the way out
constexpr double kGapWide = 1.4; // of the opening the door stands in
/**
 * The lamps before one wall falter, all of them together, and for a few breaths there is a door in it that has
 * no number. Then they burn as before, and it is wall again: but not while somebody stands in it.
 */
class Falter {
public:
  static constexpr double kRound = 24, kFrom = 13, kThere = 15, kGone = 23, kEnd = 24; // s
  /** Time passes; someone is `far` m from the door's sill. */
  void Tick(double seconds, double far);
  bool There() const { return t >= kThere && t < kGone; }
  /** What the lamps before it burn at, 0 to 1. */
  double Light() const;
  double t = 0;    // s into the round
  double open = 0; // the door, 0 shut to 1: it opens to whoever comes near
};
bool PastDoor(const Level& level, double x, double z);

} // namespace hotel
} // namespace yr
