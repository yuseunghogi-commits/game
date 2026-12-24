// Tools for laying out a building of rooms on a Plan: dividing blocks into corridors and rooms, setting
// turned pieces and halls into them, and joining everything up with doorways. Private to the core; used by
// the levels after the pipe corridors (YRHotel.cpp and the ones that follow it).
//
// The order of work: lay corridors and rooms, each a closed space of its own; Join() then looks for places
// where only a wall parts two spaces and cuts doorways until all are one, and a few more.
#pragma once

#include "Core/YRPlan.h"
#include "Core/YRRng.h"

#include <functional>
#include <unordered_map>
#include <vector>

namespace yr {
namespace kit {

using plan::P2;
using plan::Poly;

constexpr double kPi = 3.14159265358979323846;
constexpr double kHalfWall = 0.15; // every space keeps this far inside its share of the ground
constexpr double kCell = 0.25;     // of the working raster
constexpr double kFit = 0.39;      // a body's radius (0.32) and enough more that what the raster lets through is no squeeze

/**
 * Two corners that all but touch leave a crack from one room into the next: nobody fits through, but everyone sees
 * through. A piece of wall from corner to corner closes it. `stays`: kinds of ground where it may (out of doors).
 */
struct Slit { Poly piece; int zone = 0; };
std::vector<Slit> Slits(const plan::Plan& m, const std::function<bool(int)>& stays);

/** An oblong of ground in a frame of its own: u along `turn`, v to its left. */
struct Lot {
  P2 o;
  double turn = 0, u0 = 0, v0 = 0, u1 = 0, v1 = 0;
  double W() const { return u1 - u0; }
  double D() const { return v1 - v0; }
  P2 U() const;
  P2 At(double u, double v) const;
  P2 Mid() const { return At((u0 + u1) / 2, (v0 + v1) / 2); }
  Poly Shape(double inset = 0) const;
  Lot Part(double a0, double b0, double a1, double b1) const { Lot l = *this; l.u0 = a0; l.v0 = b0; l.u1 = a1; l.v1 = b1; return l; }
  Lot Inset(double by) const { return Part(u0 + by, v0 + by, u1 - by, v1 - by); }
  static Lot Round(P2 middle, double w, double d, double turn) { Lot l; l.o = middle; l.turn = turn; l.u0 = -w / 2; l.u1 = w / 2; l.v0 = -d / 2; l.v1 = d / 2; return l; }
};

struct Room { Lot lot; int kind = 0, zone = 0, shape = 0, within = -1; }; // `within`: the room it was cut out of
struct Way { P2 a, b; double w = 2; int kind = 0, zone = 0; };           // a corridor as it was laid

/** A doorway: from the face at `a` through the wall to the face at `b`. */
struct Gap {
  P2 a, b, n;
  double w = 1;
  int shape = -1, from = -1, to = -1;
  bool shut = false; // laid by hand, and looked at as shut while all else is joined: a front door is no way from room to room
  P2 Mid() const { return (a + b) * .5; }
};

/** A part one can walk about in without going through a doorway that is still to be cut. */
struct Space { int kind = -1, zone = -1, room = -1, cells = 0; };

/** How two spaces may be joined. */
struct Rule { double cost = 1; /* below 0: never */ double more = 0; /* chance of a doorway that is not needed */ double wide = 1, wider = 1.1; };

/** How a block is divided. */
struct Bands {
  double cor0 = 1.9, cor1 = 2.8;    // corridors, their walls included
  double band0 = 5, band1 = 11;     // depth of the rooms between two of them
  double block0 = 8, block1 = 20;   // length of a run of rooms
  double cross = .8;                // chance of a corridor across between two runs
  double drop = .36;                // chance that a piece of corridor is given to the rooms
  int kind = 0;                     // of the corridors
  double height = 2.7;
};

class Kit {
public:
  plan::Plan& M;
  Rng& r;
  std::vector<Room> rooms;
  std::vector<Way> ways;
  std::vector<Gap> gaps;
  std::vector<Poly> kept; // ground no doorway may touch
  int nx = 0, nz = 0;
  std::vector<int> top;   // by cell: the shape on top, -1 for none

  Kit(plan::Plan& plan, Rng& rng);

  int Lay(Poly p, int kind, int zone, double height);
  void Fill(Poly p, int zone);
  int AddRoom(const Lot& lot, int kind, int zone, double height, int within = -1);
  void AddWay(P2 a, P2 b, double w, int kind, int zone, double height);

  int CellOf(P2 q) const;
  /** The open shape at a point of the raster, -1 in solid. */
  int Open(P2 q) const { const int c = CellOf(q); return c < 0 ? -1 : OpenCell(c); }
  int OpenCell(int c) const { const int s = top[static_cast<size_t>(c)]; return s >= 0 && !M.shapes[static_cast<size_t>(s)].solid ? s : -1; }
  template <class Fn> void Over(const Poly& p, Fn fn) const {
    double x0 = 1e9, x1 = -1e9, z0 = 1e9, z1 = -1e9;
    for (P2 q : p) { x0 = q.x < x0 ? q.x : x0; x1 = q.x > x1 ? q.x : x1; z0 = q.z < z0 ? q.z : z0; z1 = q.z > z1 ? q.z : z1; }
    const int i0 = x0 > 0 ? static_cast<int>(x0 / kCell) : 0, i1 = static_cast<int>(x1 / kCell) < nx - 1 ? static_cast<int>(x1 / kCell) : nx - 1;
    const int j0 = z0 > 0 ? static_cast<int>(z0 / kCell) : 0, j1 = static_cast<int>(z1 / kCell) < nz - 1 ? static_cast<int>(z1 / kCell) : nz - 1;
    for (int j = j0; j <= j1; ++j) for (int i = i0; i <= i1; ++i) if (plan::Inside(p, {(i + .5) * kCell, (j + .5) * kCell})) fn(j * nx + i);
  }

  /** Halve a block again and again until no side is longer than `most`; `stop`: chance to leave a larger piece. */
  void Split(const Lot& lot, double most, double least, double stop, const std::function<void(const Lot&)>& piece);
  /** Corridors along and across a block, and what lies between them handed to `fill`. */
  void Divide(const Lot& lot, const Bands& how, int zone, const std::function<void(const Lot&)>& fill);
  /** Corridors in square rings, one inside the other; returns what is left in the middle. */
  Lot Rings(const Lot& lot, int count, double wide, double wall, int kind, int zone, double height);
  /** A long bent way cut through everything. */
  void Avenue(P2 at, double turn, double length, double wide, int kind, int zone, double height);

  /** Folded passages that come out into corridors of `kind`, paired with others far away. */
  void Folds(int count, int kind, int foldKind, double height, const std::function<bool(const Poly&)>& free);

  /** Kinds that stay as they are even where nobody can get to: ground under the open sky. */
  std::function<bool(int)> stays;
  /** What was laid a little into a higher room, so as to be sure to meet it, ends at that room's wall from now on: then there is no step in the wall over it. */
  void Abut();
  /** Cut doorways until everything that can be is one. What stays cut off is filled in. */
  void Join(int doorKind, double doorHigh, const std::function<Rule(const Space&, const Space&, const Kit&)>& rule);
  std::vector<int> spaceOf; // by cell; after Join there is one space that matters
  std::vector<Space> spaces;

  // ---- after Join
  /** Where a body fits, going by the walls as they were last worked out. */
  std::vector<uint8_t> Passable() const;
  /** Steps (m) from a point to everywhere within `most`; 1e9 where one does not get. */
  std::vector<float> Walk(P2 from, const std::vector<uint8_t>& passable, double most) const;
  /** The cell nearest to a point (within a metre) that is passable, -1 for none. */
  int NearCell(P2 q, const std::vector<uint8_t>& passable) const;

private:
  size_t finished_ = 0; // how many shapes the walls were worked out from
  void Finish();
  void Mend();
  void Label(bool shut = false); // `shut`: not through the doorways that are marked so
};

} // namespace kit
} // namespace yr
