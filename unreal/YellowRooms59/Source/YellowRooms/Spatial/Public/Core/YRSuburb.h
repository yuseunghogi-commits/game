// Level 6, Fennel Rise: some 700 x 700 m of a housing estate at night. An original place: its plan, its look,
// its street names, its rules and its way out were made for this game.
//
// Winding streets, dead ends, houses set close together, gardens parted by fences and hedges with gaps in
// them, narrow ways behind them all, and here and there a house that many houses have grown together into.
// Laid out once from the seed. The sky is not a ceiling: outdoor ground has the height kSky, and what stands
// on it (houses, fences, hedges) is solid mass whose own height only the mesher knows.
//
// The way out: two houses side by side are the same house. They bear the same number; the flag of one letter
// box goes up with the other's; a knock on one door is heard at both. Neither front door opens from the
// street, but the back door of one stands ajar, and its front door can be unlatched from inside: then both
// open, and behind the other one there is no hall. Signs along the streets show two like houses and an arrow.
// Elsewhere stand pairs that are only alike: one thing is different, and their flags know nothing of each other.
#pragma once

#include "YRPlan.h"
#include "YRSense.h"

namespace yr {
namespace suburb {

enum Kind : int { Lawn, Road, Pave, Path, Drive, Gap /* through a fence */, Doorway, Hall, Living, Kitchen, Bedroom, Bath, Store, Odd, Passage /* of a grown house */, Folded, WayOut };
constexpr bool Outdoors(int kind) { return kind <= Gap; }
enum class Thing : int {
  Tree, Bush, Letterbox, Signpost, Streetlamp, Car, Bin, Swing, Washing, Statue, Grill, Porchpost, GardenTable, GardenChair, // outside
  Sofa, Armchair, Tv, Table, Chair, Bed, Shelf, Wardrobe, Cooker, Fridge, Sink, Tub, Basin, Stair, Box, Floorlamp, Pot, Clock,
  Rail, // of a porch
  Pole, // that carries the wires
  Dresser, Sideboard, SideTable, Cartons, Basket // inside
};
enum class Line : int { Boards, Hedge, Bricks, Wire, Pickets };

struct V3 { double x = 0, y = 0, z = 0; };
struct Zone { double turn = 0; int look = 0; };

/** Sides of a house: its front looks along -v, that is to the right of its own +u. */
enum Face : int { Front, Back, West /* -u */, East /* +u */ };

/** A house as it is seen from outside; the parts of a grown house are each one of these. */
struct House {
  plan::P2 at;
  double turn = 0;       // of its u axis; v is to the left of that
  double w = 12, d = 9;  // outside, along u and v
  uint32_t look = 0;     // colours and shapes follow from it
  int storeys = 1;
  int number = 0;        // on its door and its letter box
  int grown = -1;        // the grown house it is part of
  bool open = false;     // it has rooms
  bool joined[4] = {false, false, false, false}; // another part stands against that side
  int twin = -1;         // the house beside it that looks the same
  int differs = 0;       // of a false pair: what is different here (kDiffers), 0 for nothing
  plan::Poly plot;       // its garden
  double doorU = 0;      // the middle of its front door along u
  double backU = 0;      // of its back door
  bool porch = false, garage = false, chimney = false;
  double garageU = 0;
  int chunk = 0;
  int seat = 0;          // 0 to 3: parts of a grown house that touch differ in it
};
constexpr int kDiffers = 5; // 1 a window, 2 the chimney, 3 the rail of the porch, 4 a window that is lit, 5 the colour of the door

/** A window: seen from outside, and from inside where there is a room behind it. */
struct Window { plan::P2 at, n; double y = 1.5, w = 1.2, h = 1.2; int look = 0; bool lit = false; int house = 0; };

/** A doorway through a wall, or a gap in a fence: from the face at `a` to the face at `b`. */
struct Opening { plan::P2 a, b, n; double w = 1, h = 2.1; int from = 0, to = 0; int house = -1; };
/** A fence, a hedge or a garden wall, gaps still in it. */
struct Fence { plan::P2 a, b; double thick = .12, high = 1.8; Line kind = Line::Boards; uint32_t look = 0; int seat = 0; }; // `seat`: those that meet have different ones
/** A shed: solid, with a door that stays shut. */
struct Shed { plan::P2 at; double turn = 0, w = 3, d = 2.4, h = 2.3; uint32_t look = 0; };

/** Which way a sign's board points and what it shows. */
enum class Shows : int { Twins, Swings, Street };
struct Board { Shows what = Shows::Street; double turn = 0; int name = 0; };
struct Post { plan::P2 at; double turn = 0; std::vector<Board> boards; int shape = 0; };
struct Letterbox { plan::P2 at; double turn = 0; int house = 0; int shape = 0; }; // `turn`: the way its door looks

/** A piece of the wires between two poles. */
struct WireBit { V3 a, b; };

struct Street { std::vector<plan::P2> line; double w = 6; int name = 0; };
constexpr int kNames = 16;

struct Dressing { std::vector<int> houses, windows, openings, fences, sheds, posts, boxes, wires; }; // of one chunk

struct DoorOut { double x = 0, z = 0, turn = 0; double w = 1.16, h = 2.1; }; // the middle of its sill; it is entered along +turn

/** What changes: which flags are up, and whether the latch has been lifted. */
struct State {
  std::vector<uint8_t> up; // by letter box
  bool unlatched = false;
};

struct Level {
  uint32_t seed = 0;
  plan::Plan map;
  std::vector<Zone> zones;
  std::vector<Street> streets;
  std::vector<House> houses;
  std::vector<Window> windows;
  std::vector<Opening> openings;
  std::vector<Fence> fences;
  std::vector<Shed> sheds;
  std::vector<Post> posts;
  std::vector<Letterbox> boxes;
  std::vector<WireBit> wires;
  std::vector<Dressing> dressing;
  std::vector<int> boxOf; // by house: its letter box, -1 for none
  plan::Pose start;
  int out = -1, in = -1; // the pair: behind the door of `out` lies the next level; `in` has rooms and an open back door
  DoorOut door;          // of `out`
  DoorOut latch;         // the front door of `in`, as seen from the street
  std::vector<plan::P2> swings; // the middle of each playground
  double walk = 0;       // m from the start to the pair
  int rooms = 0, grown = 0;
};

constexpr double kSide = 700.0;
constexpr double kSky = 12.0;
constexpr double kPoleHigh = 7.6;
double HighOf(int kind);
/** False when this seed gives no valid level; the caller takes another. */
bool Build(Level& level, uint32_t seed);
/** Stands for the finished map: a save made on another one names other things (as pipes::Print). */
uint32_t Print(const Level& level);

/** Of a house: a point given along u and v from its middle. */
plan::P2 At(const House& h, double u, double v);
plan::P2 Normal(const House& h, Face side);
/** Height of its walls up to the eaves. */
double EavesOf(const House& h);

// ---- letter boxes
constexpr double kBoxHigh = 1.12;
V3 PlaceOf(const Level& level, int box);
/** The letter box someone looking along `look` (unit, y up) from `eye` means, within reach; -1 for none. */
int AimedAt(const Level& level, V3 eye, V3 look);
/** Lift or lower its flag, and its other half's. */
void Turn(const Level& level, State& state, int box);

// ---- front doors
/** The house whose shut front door is meant from the street, within reach; -1 for none. */
int DoorAimedAt(const Level& level, V3 eye, V3 look);
/** Is the latch of the pair's inner door meant, from inside? */
bool LatchAimedAt(const Level& level, V3 eye, V3 look);

bool PastDoor(const Level& level, double x, double z);

} // namespace suburb
} // namespace yr
