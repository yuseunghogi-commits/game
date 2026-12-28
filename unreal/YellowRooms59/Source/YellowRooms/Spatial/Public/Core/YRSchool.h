// Level 4, Starling Lane School: some 500 x 320 m of classrooms, corridors, stores and inner yards where it
// is always the same late afternoon. An original place: its plan, its look, its rules and its way out were
// made for this game.
//
// Classrooms between corridors, classrooms inside classrooms, whole wings set in at an angle, yards with
// walks round them, folded passages that come out elsewhere. Laid out once from the seed.
//
// The way out: somewhere a hand bell is rung, and where it rings the end of a corridor is no wall but stairs
// that go down. One finds them by ear. But they are only there for as long as they are looked at: whoever has
// seen them and turns away hears the bell from somewhere else.
#pragma once

#include "YRPlan.h"
#include "YRSense.h"

namespace yr {
namespace school {

enum Kind : int { Hall, Class, Store, Odd, Staff, Clock, Library, Gym, Assembly, Yard, Doorway, Folded, WayOut, Well /* the stairs that go down from it */ };
enum class Thing : int { Desk, SmallDesk, TeacherDesk, Cupboard, Shelf, Bench, Rail, Chair, Table, Horse, Bars, Organ, Stove, Tree, Radiator, Globe, Piled, Trough, Pigeonholes, Easel, Showcase, Stacked, WasteBin, Cartons };

struct V3 { double x = 0, y = 0, z = 0; };
struct Zone { double turn = 0; int look = 0; };

/** A doorway, for its casing: from the face at `a` through the wall to the face at `b`. */
struct Opening { plan::P2 a, b, n; double w = 1, h = 2.3; int from = 0, to = 0; };
/** A classroom door that is shut for good. */
struct Shut { plan::P2 at, n; int number = 0; int shape = 0; };

/** A row of windows in one wall; `at` is the middle of the row, on the wall's face. */
struct Window { plan::P2 at, n; int count = 1; int shape = 0; bool sun = false; /* the room is plain enough for the sun to be drawn on its floor and walls */ int lamp = -1; };
constexpr double kPitch = 2.4, kPane = 1.40, kSill = 0.95;
double HeadOf(int kind); // top of the windows of such a room (m)

enum class Hung : int { Board, Timetable, Lessons /* the dials in a staff room */, Dial, Drawing, Map };
/** On a wall; `at` on its face, `y` its middle. */
struct OnWall { Hung kind = Hung::Board; plan::P2 at, n; double y = 1.5, w = 1, h = 1; int look = 0; int shape = 0; };

struct Fixture { double x = 0, z = 0; plan::P2 n; };
/** A corridor's end where stairs may go down: `face` its middle, in the wall there; one goes on along `in`. */
struct Stairs { plan::P2 face, in; double walk = 0; /* m from the start */ };
constexpr double kStairsWide = 1.7, kStairsHigh = 2.6, kLanding = 1.7, kSteps = 10, kRise = .17, kTread = .28, kWellLong = 6.2; // m; a landing behind the wall, then steps

struct Dressing { std::vector<int> openings, shuts, windows, hung; }; // of one chunk

/** Minutes on a twelve hour dial that begins at six in the morning and ends at six in the evening. */
constexpr int kDay = 720, kStep = 5, kStopped = 700; // it stopped at twenty to six
struct Week { int lessons[5] = {}; int today = 0; int ends[8] = {}; };

struct Level {
  uint32_t seed = 0;
  plan::Plan map;
  std::vector<Zone> zones;
  std::vector<Opening> openings;
  std::vector<Shut> shuts;
  std::vector<Window> windows;
  std::vector<OnWall> hung;
  std::vector<Dressing> dressing;
  std::vector<int> windowOf; // by shape: the windows whose light falls in, -1 for none
  std::vector<int> dayOf;    // by lamp: the windows it stands for, kSkyLamp for the sky over a yard, -1 for a lamp
  std::vector<plan::P2> organs;
  Week week;
  plan::Pose start;
  std::vector<Stairs> stairs; // the nearest first
  std::vector<int> under;     // by lamp: the stairs it hangs over, -1 for none
  Fixture clock;        // the great dial, standing still
  int rooms = 0;
};

constexpr int kSkyLamp = -2;
constexpr double kWide = 500.0, kDeep = 320.0;
constexpr double kHallHeight = 3.2, kClassHeight = 3.4, kLampHeight = 2.55;
double HighOf(int kind);
/** False when this seed gives no valid level; the caller takes another. */
bool Build(Level& level, uint32_t seed);
/** Stands for the finished map: a save made on another one names other things (as pipes::Print). */
uint32_t Print(const Level& level);

// ---- the sun
struct Light { double much = 0, r = 1, g = 1, b = 1; };
struct Sun { V3 to; /* unit, towards it */ double lux = 0; double r = 1, g = 1, b = 1; Light sky; /* cd/m2 of a pane that faces away from it */ };
Sun SunAt(double minutes);
/** How squarely the sun stands to a window: 0 behind the wall .. 1. */
double Facing(const Window& w, const Sun& sun);
/**
 * Share of the sun that gets to a point of a room through a row of windows (0..1), the bars and a soft edge
 * included. `u`: along the wall from the middle of the row, to the left of its normal; `d`: from the wall; `y` up.
 * The surface shader does the same sum (Content/Python/yr_setup.py, sunlight()).
 */
double SunThrough(double u, double d, double y, plan::P2 n, int count, double head, const Sun& sun);
/** What a lamp gives that stands for a window or for a yard's sky (Level::dayOf), as a share of its power, and its colour. */
Light Daylight(const Level& level, int lamp, const Sun& sun);
constexpr double kPaneShare = 0.3; // cd/m2 of a hazy pane the sun stands behind, for each lux

constexpr double kDialHigh = 2.75; // m, the middle of the great dial

// ---- the way out
/** Can someone there see the end of that corridor now? */
bool InView(const Level& level, int stairs, const Camera2D& cam);
/** Which of the stairs are there, and when the bell rings. */
class Bell {
public:
  static constexpr double kEvery = 9, kLost = .7; // s from one ringing to the next; s out of sight until they are gone
  enum class What { Nothing, Rings, Gone /* wall again; they are at `here` now */ };
  What Tick(const Level& level, const Camera2D& cam, double seconds);
  int here = 0;
  int times = 0;      // how often they have gone
  bool seen = false;  // since they are here
  double unseen = 0;  // s
  double next = 3;    // s until it rings
};
/** Has someone gone down? */
bool PastDoor(const Level& level, int stairs, double x, double z);

} // namespace school
} // namespace yr
