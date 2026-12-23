// Level 3, the Lily Bell Inn: some 480 x 380 m of corridors, guest rooms, staff rooms and halls that
// somebody keeps in perfect order. An original place: its plan, its look, its rules and its way out were
// made for this game.
//
// Blocks of rooms between corridors, whole wings set in at an angle, dining rooms and ballrooms with
// corridors in rings round them, folded passages that come out elsewhere. Laid out once from the seed.
//
// The way out: a dark wooden door near the start is held by a bolt, and the lever that draws the bolt is in
// a staff room a long way off. But the inn puts everything back that is out of order, one thing at a time,
// in the order it was disturbed, and never while it is watched. The lever counts as out of order too. So
// whoever only pulls it finds the door bolted again; whoever leaves enough lamps out and pictures crooked
// first has time to walk back. A row of small lights over the lever shows how much is still to be done.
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

struct Fixture { double x = 0, z = 0; plan::P2 n; }; // on a wall, facing n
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
  Fixture lever;
  double leverWalk = 0; // m from the lever to the door
  int rooms = 0;
};

constexpr double kWide = 480.0, kDeep = 380.0;
constexpr double kHallHeight = 2.75, kLampHeight = 2.22;
/** False when this seed gives no valid level; the caller takes another. */
bool Build(Level& level, uint32_t seed);
/** Stands for the finished map: a save made on another one names other things (as pipes::Print). */
uint32_t Print(const Level& level);

// ---- what can be put out of order: the lever, lamps within reach, pictures
constexpr int kLever = 0;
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
/** The bolt is drawn while the lever is out of its place. */
inline bool DoorFree(const Keeper& k) { return k.Untidy(kLever); }
bool PastDoor(const Level& level, double x, double z);

} // namespace hotel
} // namespace yr
