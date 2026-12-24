// Level 10: a train that does not stop, and the interchange station it leads to.
//
// The train: fourteen cars in a ring (after the last comes the first again), in a tunnel that is a ring as well. For
// whoever rides the train stands still and the tunnel moves. The emergency brake can be pulled; the train then slides for
// a good while before it stands, always as far, and the doors open on whatever is there: a wall, nearly always. One short
// platform goes by on every round. Pulled one slide before it, the brake brings a door to it.
//
// The station: platforms and passages below, more passages and halls above, a maze on two storeys joined by stairs. The
// train that does not stop runs through all of its platforms. Far off, behind a last passage, the hall of the airport's railway.
#pragma once

#include "Core/YRFoot.h"
#include "Core/YRPlan.h"

#include <cstdint>
#include <functional>
#include <vector>

namespace yr {
namespace metro {

using plan::P2;

// ---- a car: x along it from its rear end, z across (the doors that open are on the side of +z), its floor at 0
constexpr int kCars = 14;
constexpr double kCarLong = 13, kTrain = kCars * kCarLong;
constexpr double kCarHalf = 1.36, kSkin = .14, kCarHigh = 2.24, kRoof = 2.62;
constexpr double kDoorAt = 3.25, kDoorHalf = .70, kDoorTop = 1.96; // two doors to a side, so far to each side of its middle
constexpr double kEndHalf = .68, kEndTop = 2.04, kEndDeep = .50;   // the way through to the next car
constexpr double kSeatDeep = .52, kSeatHigh = .45;
/** Where a door is along the train, from the rear end of car 0. */
inline double DoorAt(int door) { return (door / 2 + .5) * kCarLong + (door % 2 ? kDoorAt : -kDoorAt); }

// ---- the tunnel, by the distance along it; the train goes towards larger ones
constexpr double kRing = 1092;
constexpr double kNear = 1.97, kBed = -1.12, kVault = 3.05, kEdge = 1.56; // its walls and the platform's edge from the middle; the ground and the ceiling
constexpr double kPlatform = 24, kPlatformDeep = 4.6;
/** What is to be seen on its walls. */
enum class Sight : uint8_t { Chair, Arch, RedLamps, Tiles, Ladder, Pipes, Mouth, Columns, Posters, Boards, Stripes, Cabinets, Door, Rubble, Count };
struct Spot { Sight what = Sight::Arch; double at = 0, half = 5; bool left = false; }; // left: on the side of -z
inline double Along(double d) { return d - kRing * std::floor(d / kRing); }
/** The shorter way round from a to b. */
inline double AlongTo(double a, double b) { const double d = Along(b - a); return d > kRing / 2 ? d - kRing : d; }

// ---- how it runs
constexpr double kFast = 16, kBrake = .76, kGain = .85; // m/s, m/s2
constexpr double kSlide = kFast * kFast / (2 * kBrake); // 168 m, 21 s
constexpr double kStand = 15, kShutting = 1.8, kOpening = 1.1; // s
enum class Run : uint8_t { Boarding, Riding, Sliding, Standing, Shutting };
struct Drive {
  Run run = Run::Boarding;
  double at = 0;      // what of the tunnel is beside the rear end of car 0
  double speed = 0;
  double since = 0;   // s in this state
  double doors = 1;   // how far they are open
  int stops = 0;      // how often it has come to stand
  /** What happened in this step. */
  enum Event : int { Nothing = 0, Stood = 1, Opened = 2, Shut = 4, Left = 8, Warned = 16 };
  int Step(double dt);
  bool Ready() const { return run == Run::Riding && speed >= kFast; }
  void Pull() { if (Ready()) { run = Run::Sliding; since = 0; } }
};

// ---- the station
constexpr double kWide = 400, kLong = 300;
constexpr double kUp = 5.2;       // the upper storey's floor
constexpr double kLine = 6;       // z of the middle of the first line
enum Kind : int { Passage, Hall, Track, Tunnel, Concourse, Waiting, Staff, Store, Wash, Shop, Doorway, Tube, Last, Airport };
constexpr double kHallHigh = 4.6;

/** Stairs between the storeys: from `foot`, on the lower one, up along `turn`. */
struct Stairs { P2 foot; double turn = 0, wide = 2.4; bool still = false; int hall = -1; // still: an escalator that does not move
  P2 U() const { return {std::cos(turn), std::sin(turn)}; }
  P2 V() const { return {-std::sin(turn), std::cos(turn)}; }
  P2 At(double u, double v) const { return foot + U() * u + V() * v; }
  P2 Of(P2 q) const { return {Dot(q - foot, U()), Dot(q - foot, V())}; } };
constexpr int kRisers = 30;
constexpr double kRiser = kUp / kRisers, kTread = .30, kRest = 1.5, kStub = .5;
constexpr double kStairsLong = 28 * kTread + kRest + 2 * kStub; // two flights with a landing between them, and a flat bit at either end
/** The height of a step's top at `u` along the stairs, and of the ceiling over it. */
double StairsAt(double u);
inline double StairsLid(double u) { return StairsAt(u) + 2.5; }

struct Platform {
  P2 mid;                 // the middle of what one stands on
  double turn = 0;        // of the line; the first track is on the side of -v
  double half = 40, deep = 8;
  bool both = false;      // a track on either side
  int tone = 0;           // the colour of the line
  P2 U() const { return {std::cos(turn), std::sin(turn)}; }
  P2 V() const { return {-std::sin(turn), std::cos(turn)}; }
  P2 At(double u, double v) const { return mid + U() * u + V() * v; }
  P2 Of(P2 q) const { return {Dot(q - mid, U()), Dot(q - mid, V())}; }
  double Track(int side) const { return (side ? 1 : -1) * (deep / 2 + kEdge); } // v of a train's middle
};

/** What stands about; below 20 as in the pipe corridors (YRPipes.h: Thing). */
enum Thing : int { Cabinet = 3, Shelf = 4, Crate = 6, Workbench = 7, Locker = 8, Steps = 10, Desk = 11, Stool = 12, Trolley = 14,
  Bench = 20, Bin, Booth, Tickets, Gate, Column, Case, Board, Vending, Coins, Seats, Basin, Stall, Table, Rope };

struct Walk { P2 a, b; double w = 3; };
struct Storey { plan::Plan map; std::vector<Walk> ways; double turn = 0; };
struct Hanging { P2 at; double turn = 0; int storey = 0, tone = 0; }; // a sign over the way, with nothing on it

struct Level {
  uint32_t seed = 0;
  std::vector<Spot> marks;       // round the ring; the platform is not among them
  double platform = 0;           // its middle, round the ring
  std::vector<double> cuts;      // the tunnel in pieces, each from one of these to the next, once round; none cuts a mark or the platform in two
  Storey storeys[2];
  std::vector<Platform> halls;   // [0]: the short platform
  std::vector<Stairs> stairs;
  std::vector<Hanging> signs;
  P2 last, airport;              // where the last passage begins, and the middle of the hall behind it
  double lastTurn = 0;
  double walk = 0;               // m on foot from the short platform to the last passage
  int cases = 0;
};

using Each = std::function<void(int, const std::function<void(int)>&)>;
bool Build(Level& out, uint32_t seed, const Each& each);
uint64_t PrintOf(const Level& l);
/** Does this wall of a storey stand where the short platform is open to its train, or where stairs go on? Then there is none. */
bool Open(const Level& l, int storey, const plan::Side& s);
/** What one walks into on the stairs. */
void StairsSolids(const Stairs& s, std::vector<Upright>& out);
/** What one walks into in one car, its rear end at x. */
void CarSolids(int car, double x, std::vector<Upright>& out);

} // namespace metro
} // namespace yr
