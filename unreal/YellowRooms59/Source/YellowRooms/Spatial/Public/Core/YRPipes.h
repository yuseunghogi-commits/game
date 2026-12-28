// Level 2, the pipe corridors: some 500 x 500 m of narrow service tunnels, machine rooms and stores.
//
// Twenty districts, each a tangle of tunnels on its own slanting grid, joined to the next in one or two
// places only; rooms laid over them; folded passages that come out somewhere else. Everything is
// worked out from the seed alone, once: this level does not rebuild itself.
//
// The way out: an iron door that is not there while the lamp beside it burns: there is only wall. The wire of
// that lamp leads there from the start, under the ceiling among others, and only the shape of its brackets
// tells it from them. Whoever takes that lamp out stands in the dark, and before the door; any other lamp only
// darkens the few around it.
#pragma once

#include "YRPlan.h"

namespace yr {
namespace pipes {

enum Kind : int { Tunnel, Boiler, Tank, Electric, Store, Brick, Doorway, Folded, WayOut, Mass };
enum class Thing : int { Boiler, Tank, Pump, Cabinet, Shelf, Barrel, Crate, Workbench, Locker, Spool, Steps, Desk, Stool, Sacks, Trolley };
enum class Look : uint8_t { Lagging, Foil, Rust, Grey, Green, Dark, Red }; // of a pipe

struct Zone { double x = 0, z = 0, turn = 0, width = 2, step = 8; int kind = Boiler; bool warm = false; };

/** A tunnel's centreline as it was laid; rooms and folds may have cut it since. */
struct Way { plan::P2 a, b; double w = 2; int zone = 0, na = 0, nb = 0; bool whole = false; };

struct Room { plan::P2 at; double w = 0, d = 0, turn = 0, height = 3; int kind = 0, zone = 0, shape = 0; bool round = false; };

struct V3 { double x = 0, y = 0, z = 0; };
/** A straight length of pipe; `bendA`/`bendB`: an elbow at that end; `onA`/`onB`: the length it goes on in from there, -1 for none. */
struct Pipe { V3 a, b; double r = 0.05; Look look = Look::Grey; bool bendA = false, bendB = false; int onA = -1, onB = -1; };
/** Something fixed to a pipe or a wall, facing n. */
/** `n`: out of the wall; of a hanger along its pipe, of a cap the way the pipe would have gone on. `on`: how thick the pipe is it sits on. */
struct Fitting { enum Kind : uint8_t { Wheel, Gauge, Hanger, Cap } kind = Wheel; V3 at; plan::P2 n; double size = 0.1, on = 0.04; };

constexpr int kBracketShapes = 5;
/** A wire under the ceiling from one end to the other, on brackets of one shape all the way. */
struct Wire { int bracket = 0; std::vector<V3> at; int lamp = -1; };

struct DoorOut { double x = 0, z = 0, turn = 0; double w = 1.0, h = 2.05; }; // the middle of its sill; it is entered along +turn

struct Dressing { std::vector<int> pipes, fittings; std::vector<std::pair<int, int>> wires; }; // of one chunk; wires: (wire, piece)

struct Level {
  uint32_t seed = 0;
  plan::Plan map;
  std::vector<Zone> zones;
  std::vector<Way> ways;
  std::vector<Room> rooms;
  std::vector<Pipe> pipes;
  std::vector<Fitting> fittings;
  std::vector<Wire> wires; // the first leads from the start to the door's lamp
  std::vector<Dressing> dressing; // by chunk
  plan::Pose start;
  DoorOut door;          // in the wall beside its lamp; there is only wall to be seen while that lamp burns
  int keyLamp = -1;
  int behind = -1;       // the lamp in the passage behind the door: it burns once the other is out
  double wireLength = 0; // of the first wire, m
  /** The door's place in the face of its wall: from `a` to `b`, `n` out of the wall. */
  struct Place { plan::P2 a, b, n; double h = 2.25; int shape = 0; /* of the tunnel before it */ } place;

  int DistrictOf(int lamp) const { return map.shapes[static_cast<size_t>(map.lamps[static_cast<size_t>(lamp)].shape)].zone; }
};

constexpr double kSize = 500.0;
constexpr double kTunnelHeight = 2.6;
/** False when this seed gives no valid level (never seen; the caller takes another seed). */
bool Build(Level& level, uint32_t seed);

/**
 * A number that stands for the finished map. A saved game names lamps by number: when a later version of the
 * game lays the map out differently, its print differs and those numbers mean nothing any more.
 */
uint32_t Print(const Level& level);

/** Which lamps have been taken out: everything about this level that changes. */
struct Fuses {
  std::vector<int> out; // ascending
  bool Has(int lamp) const;
  /** Take a lamp out, or put it back. */
  void Turn(int lamp);
};
/** Does a lamp have current? (It may still be a failing one, YRTube.h.) */
bool Live(const Level& level, const Fuses& fuses, int lamp);
/** While the lamp before it is out the door is there, and ajar. */
inline bool DoorFree(const Level& level, const Fuses& fuses) { return fuses.Has(level.keyLamp); }
/** Has someone gone through the iron door, into the dark behind it? */
bool PastDoor(const Level& level, double x, double z);
/** The lamp within reach that someone looking along `look` (unit, y up) from `eye` means; -1 for none. */
int LampAimedAt(const Level& level, V3 eye, V3 look);

} // namespace pipes
} // namespace yr
