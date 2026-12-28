// Level 11: an airport with nobody in it. Whatever people go through leads back into it: every gate is another gate of
// the same building. But one flight is called, over and over: the bridge of that one gate has an aircraft at its end.
// Whoever comes back into the building by another gate hears a different one called.
//
//   upper storey   the check-in hall, a band of passages and rooms behind it, the long hall, six piers with their gates
//   lower storey   the railway's hall one comes from, service ways, the sorting hall behind its shutters, the baggage claim
//
// All numbers in metres and seconds; the lower storey's floor is 0.
#pragma once

#include "Core/YRDrift.h"
#include "Core/YRMetro.h"

#include <cstdint>
#include <functional>
#include <vector>

namespace yr {
namespace port {

using drift::V3;
using plan::P2;
using metro::Each;
using metro::Hanging;
using metro::Stairs;
using metro::Storey;
using metro::Walk;
using metro::kStairsLong;
using metro::kUp;

constexpr double kWide = 600, kLong = 500;

enum Kind : int { Passage, Hall, Spine, Pier, Security, Lounge, Shop, Office, Crew, Store, Wash, Plant, Doorway, Tube, Bridge, Duct, Rail, Stub, Sorting, Claim, Kinds };
double HighOf(int kind);

/** What stands about; below 20 as in the pipe corridors, below 40 as in the station (metro::Thing). */
enum Thing : int { GateDesk = 40, Lane, Arch, Planter, Sofa, LowTable, Post, Carts, Pillar, Counter, Scale, Rack, ThingsEnd };

// ---- the piers and their gates
/** Something laid out along a direction of its own. */
struct Axis {
  P2 at;
  double turn = 0;
  P2 U() const { return {std::cos(turn), std::sin(turn)}; }
  P2 V() const { return {-std::sin(turn), std::cos(turn)}; }
  P2 At(double u, double v) const { return at + U() * u + V() * v; }
  P2 Of(P2 q) const { return {Dot(q - at, U()), Dot(q - at, V())}; }
};
struct PierOf : Axis {  // `at`: the middle of where it leaves the long hall
  double wide = 28, length = 200;
  double core = 6;      // half the width of the rooms down its middle
  bool open = false;    // it has none, but floors that carry one along
};
/** A gate: the middle of its opening in the pier's outer wall, and the way out. Behind it a bridge goes out, across and on
    out; the middle of the piece across is the middle of its partner's too. */
struct Gate : Axis {
  int pier = 0, to = -1;
  double along = 0;     // m down the pier
  bool first = false;   // of the two: from here the light outside moves on by one, from the other back
};
constexpr double kBridgeHalf = 1.25, kBridgeOut = 9.6, kBridgeOver = 7.7; // the first leg goes out this far, and the second across as far as this
constexpr double kMidU = kBridgeOut - kBridgeHalf, kMidV = (kBridgeOver - kBridgeHalf) / 2; // the middle of it all
constexpr double kBridgeEnd = 2 * kMidU - 4.2;                            // of the leg beyond: nobody gets there, or sees more of it
/** The open ground of a bridge, in the gate's own measure. */
struct Oblong { double u0, v0, u1, v1; };
constexpr Oblong kBridge[] = {{-.02, -kBridgeHalf, kBridgeOut, kBridgeHalf}, {kBridgeOut - 2 * kBridgeHalf, kBridgeHalf - .02, kBridgeOut, kBridgeOver}, {kBridgeOut - .02, kBridgeOver - 2 * kBridgeHalf, kBridgeEnd, kBridgeOver}};
constexpr int kTones = 5; // of the light outside

// ---- what carries baggage
constexpr double kBeltHigh = .5, kBeltHalf = .55, kBeltSpeed = 1.45; // m, m/s
constexpr double kLedge = .24, kLedgeHigh = .25;                     // along every belt, to climb up by
constexpr double kRoundHigh = .30;                                   // of the rounds in the baggage claim
constexpr double kWalkSpeed = .8;                                    // of a floor that carries people
/** A belt from one end to the other; heights are those of its top. */
struct Line {
  std::vector<V3> p;
  std::vector<double> at;      // how far along each corner is
  double Long() const { return at.empty() ? 0 : at.back(); }
  void To(V3 q);
  V3 On(double s) const;
  V3 Way(double s) const;      // the direction there
  /** How far along one is, and how far beside it; the height is not looked at. */
  double Near(P2 q, double* off) const;
};
/** A round of belts through a wall: two straight sides along z, joined at both ends by half a circle. */
struct Loop {
  P2 mid;                      // of the end behind the wall
  static constexpr double r = 2.4, l = 27;
  static constexpr double kAround = 2 * l + 2 * 3.14159265358979 * r;
  V3 On(double s) const;       // 0 is the farthest point behind the wall
  V3 Way(double s) const;
  double Near(P2 q, double* off) const;
  bool Behind(double s) const; // out of sight of the baggage claim
};
/** The sloping way down for baggage, as wide as its belt: from its foot below, up along `turn`. */
struct Chute : Axis {};
constexpr double kChuteLong = 12, kChuteFlat = .5, kChuteHalf = .8, kChuteLid = 1.95;
/** The belt's height at u from the foot, against the lower storey's floor. */
double ChuteAt(double u);
constexpr int kLines = 4;
struct Belts {
  Line in[kLines];             // from the desks to where the ways part, the last bit of it shared
  Line feed;                   // what comes by itself
  Line out, back;              // on from there: away, which is barred, or round again
  Loop loops[3];               // the first is the one that `back` leads to
};
constexpr double kReader = 8;  // m before the parting that a frame stands over the belt
constexpr double kCaged = 20;  // and from where on nobody gets off
struct Moving { P2 a, b; };    // a floor that carries one from a to b; all of them on the upper storey
constexpr double kMovingHalf = .6;
struct Case : Axis { int storey = 1; int look = 0; };
/** Down until the belts run. Across `turn`, which is the side it is seen from. `way`: one walks through there; the others close
    the holes that belts go through. */
struct Shutter : Axis { double wide = 3, high = 2.4, foot = 0; int storey = 0; bool way = true; };
struct Desk { P2 at; int island = 0; };                     // the plate one steps up from, beside the belt

struct Level {
  uint32_t seed = 0;
  Storey storeys[2];
  std::vector<Stairs> stairs;
  std::vector<PierOf> piers;
  std::vector<Gate> gates;
  std::vector<Chute> chutes;
  Belts belts;
  std::vector<Moving> walks;
  std::vector<Case> cases;
  std::vector<Shutter> shutters;
  std::vector<Desk> desks;
  std::vector<Hanging> signs;
  Axis rail;                   // the middle of the hall one begins in; its windows are at the far end of U
  double hall[4] = {}, spine[4] = {}, sort[4] = {}, claim[4] = {}; // x0, z0, x1, z1
  double walk = 0;             // m on foot from there to the nearest desk
};
constexpr double kRailLong = 16, kRailWide = 9; // half of it

bool Build(Level& out, uint32_t seed, const Each& each);
uint64_t PrintOf(const Level& l);
/** Under the open sky, or what is there in its place. */
bool Outside(const Level& l, int storey, P2 q);
/** Is this wall of a storey a pane? */
bool Glazed(const Level& l, int storey, const plan::Side& s);
/** Is there no wall, because stairs or a belt go on here? */
bool Open(const Level& l, int storey, const plan::Side& s);
/** What one walks on and into in there, but for the belt. */
void ChuteSolids(const Chute& c, std::vector<Upright>& out);
/** The gate behind whose opening a point of the upper storey lies, -1 for none. */
int GateAt(const Level& l, P2 q);
/** Past the middle of a bridge: the same place in the partner's, and by how much one's heading turns. */
P2 Across(const Level& l, int gate, P2 q, double* turn);

// ---- the flight that is called
/** The gate that is called after one has come out of `from` for the `times`th time; at first `from` is -1. Never one of
    that pier, nor the one that was called before. */
int NextCall(const Level& l, int from, int times, int before);
constexpr double kCallEvery = 48, kCallLong = 13, kCallFirst = 14; // s: from one to the next, how long the lights blink, until the first
constexpr double kBlink = 1.3;                                     // s, on and off
/** Its lights: over the opening of the gate, on the sign before it, and on the two signs where its pier begins. */
struct Lit : Axis { double y = 0; bool sign = false; };  // a mesh faces that way with its z; `sign`: one that hangs, seen from both sides
void CallLights(const Level& l, int gate, Lit (&out)[4]);
/** How far into the bridge one is on board. */
constexpr double kBoard = kBridgeEnd - .55;
/** The case that stands nearest to a gate. */
int CaseNear(const Level& l, int gate);

// ---- how baggage goes round
constexpr int kFeed = kLines, kOut = kLines + 1, kBack = kLines + 2, kRound = kLines + 3; // kRound + k: on loop k
struct Bag {
  int line = 0;
  double s = 0;
  int look = 0;
  int own = -1;                // which of Level::cases it is; -1: one that came by itself
  double aside = 0;            // m beside its belt, still on the plate it was put on: to the right of the way there, or the left
};
class Sorter {
public:
  std::vector<Bag> bags;
  bool on = false;
  double turned = 0;           // m the belts have gone
  /** All of it goes round again. Which cases have been taken off the round. */
  std::vector<int> Step(const Belts& b, double dt);
  static V3 Where(const Belts& b, const Bag& q);
  static V3 Heading(const Belts& b, const Bag& q);
  /** How long until the next comes by itself, and how many have: kept. */
  double wait = 1.5;
  int come = 0;
};
constexpr double kFeedEvery = 7.6; // s
constexpr int kMost = 9;           // on the first round

} // namespace port
} // namespace yr
