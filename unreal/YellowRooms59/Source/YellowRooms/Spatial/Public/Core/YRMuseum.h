// Level 12: a museum that only shows itself. Every picture in it is of one of its own rooms, and is the way into that
// room; taken off its hook and hung somewhere else, it is a way from there.
// An original place: its plan, its look, its rule and its way out were made for this game.
//
//   on foot       six wings of rooms with their doorways in line, ways and small rooms between them: one maze with rings in it
//   shut rooms    rooms that no doorway leads to: only their pictures do. In each of them a mural, which nobody can take
//                 down, leads back to where one can walk
//   the yard      behind the glass of a gallery in the middle. It is what comes next, and there is no picture of it
//   the canvas    is empty, and stands with its face to the wall in the last of the shut rooms. Hung on a hook and left
//                 alone, it paints the farthest place that it looks straight at
//
// All numbers in metres and seconds; the floor is 0.
#pragma once

#include "Core/YRDrift.h"
#include "Core/YRFoot.h"
#include "Core/YRPlan.h"

#include <cstdint>
#include <vector>

namespace yr {
namespace museum {

using drift::V3;
using plan::P2;

constexpr double kWide = 350, kLong = 350;

enum Kind : int { Passage, Gallery, Cabinet, Hall, Long, Round, Casts /* sculpture */, Cases /* under glass */, Store, Staff, Glass /* the galleries beside the yard */,
  Shut, Start, Doorway, Yard, Out /* the way on from it */, Kinds };
double HighOf(int kind);

/** What stands about; below 40 as in the station (metro::Thing). */
enum Thing : int { Settee = 40, Pedestal, Statue, TableCase, TallCase, Ropes, Chair, Easel, Rack, TallCrate, PlanBoard, Urn, Radiator, Steps, PaintTable, Column, Dolly, Frames, Tree, ThingsEnd };

/** Something laid out along a direction of its own. */
struct Axis {
  P2 at;
  double turn = 0;
  P2 U() const { return {std::cos(turn), std::sin(turn)}; }
  P2 V() const { return {-std::sin(turn), std::cos(turn)}; }
  P2 At(double u, double v) const { return at + U() * u + V() * v; }
  P2 Of(P2 q) const { return {Dot(q - at, U()), Dot(q - at, V())}; }
};

struct Room : Axis {     // `at`: its middle
  double w = 8, d = 8;   // along U and V, from wall to wall
  int kind = Gallery, shape = -1;
  int wing = -1;         // -1: one of those between the wings
  int tone = 0;          // of its walls
  bool dim = false;
  int doors = 0;
};
constexpr int kTones = 6;

/** What a picture is painted from, and where one comes to through it. */
struct View { P2 at; double yaw = 0; int room = -1; };
constexpr int kNoRoom = -1, kYardRoom = -2; // View::room, for what is no room

/** A place for a picture: the middle of it on the wall, and out of the wall. */
struct Hook { P2 at, n; int room = -1; bool mural = false; };
/** A picture. All that can be taken down are of one size. */
struct Picture { View view; int home = -1; /* its hook at the beginning */ int frame = 0; bool mural = false; };

/** A picture hangs from kFoot to kHead, and is as wide as one sees at kNear from it: there the painted room and the real one
    are the same to the eye, and there one goes through. A mural has other measures. */
constexpr double kEye = foot::kEyeHigh;
struct Size { double w, y0, y1; double Near() const { return w / 2; } };
constexpr Size kPicture{1.6, .5, 2.4}, kMural{2.3, .12, 2.62};
inline const Size& SizeOf(bool mural) { return mural ? kMural : kPicture; }
constexpr double kDeep = .05;       // from the wall to the paint
constexpr double kArm = 2.3;        // how far one reaches

struct Pane { P2 a, b, n; };        // of glass, from floor to ceiling; into the yard
struct Walk { P2 a, b; double w = 3; int lies = 0; }; // `lies`: how many runners lie under its own where they cross

struct Level {
  uint32_t seed = 0;
  plan::Plan map;
  std::vector<Room> rooms;
  std::vector<int> roomOf;          // by shape; -1 for ways and doorways
  std::vector<Walk> ways;
  std::vector<Hook> hooks;
  std::vector<Picture> pictures;    // the last of them is the canvas
  std::vector<Pane> panes;
  std::vector<int> shut;            // the shut rooms; the first is the one with the picture of the second, and that is the studio
  Axis start;                       // the middle of the store; the belt comes out of the wall behind
  Axis yard; double yardU = 16, yardV = 11; // half of it
  P2 gate, bend, end;               // the way on: from the yard's wall, round a corner, and there it ends
  int glass = -1;                   // the long gallery beside the yard
  double walk = 0;                  // m on foot from the start to it
  int Canvas() const { return static_cast<int>(pictures.size()) - 1; }
};

bool Build(Level& out, uint32_t seed);
uint64_t PrintOf(const Level& l);
/** The room at a place: its number, kYardRoom in the yard and behind it, kNoRoom elsewhere. */
int RoomAt(const Level& l, P2 q);
/** Is this wall a pane? */
bool Glazed(const Level& l, const plan::Side& s);
/** Straight on from a place, through doorways and glass: where the farthest place begins that one looks into. */
View Farthest(const Level& l, P2 from, P2 dir);

// ---- what hangs where
class Hung {
public:
  std::vector<int> on;       // by hook: a picture, or -1
  int hand = -1;             // the picture one carries
  bool moved = false;        // has any been taken down yet? From then on the pictures know of each other
  View canvas;               // what is on the canvas
  bool painted = false;
  double alone = 0;          // s that the canvas has hung without being seen
  int turns = 0;             // how often anything has been changed

  void Restart(const Level& l);
  const View& ViewOf(const Level& l, int picture) const { return picture == l.Canvas() ? canvas : l.pictures[static_cast<size_t>(picture)].view; }
  bool Blank(const Level& l, int picture) const { return picture == l.Canvas() && !painted; }
  int HookOf(int picture) const;
  /** The hook one looks at from there within reach, -1 for none. */
  int Reach(const Level& l, V3 eye, V3 dir) const;
  /** Take down, hang up, or change one for the other; false where nothing can be done. */
  bool Use(const Level& l, int hook);
  /** `seen`: does anybody look at the canvas? True when it has just painted something. */
  bool Step(const Level& l, double dt, bool seen);
  /** Is somebody with their eye there, looking and going that way, about to step into a picture? Then where to, by how much
      they are turned, and the hook; -1 for no. */
  int Enter(const Level& l, V3 eye, V3 dir, V3 going, P2* to, double* turn) const;
  /** Near one, and going for it: how far beside its middle one is, to be drawn there gently (m, to the right). 0 for not. */
  double Beside(const Level& l, V3 eye, V3 dir, V3 going, P2* right) const;
};
constexpr double kAlone = 4;

} // namespace museum
} // namespace yr
