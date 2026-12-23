// The map of a later level (2 onwards): any size, walls at any angle.
//
// Levels 0 and 1 are 100 x 100 m of axis-aligned walls divided into regions that rebuild themselves
// (YRWorld, YRDirector). The later levels are several hundred metres across, turned pieces and slanting
// ways included, and do not rebuild; they are a Plan instead: an ordered list of convex floor shapes,
// each laid over the ones before it like paper. A shape opens space, or puts solid mass back. The walls
// follow from the shapes exactly, wherever open floor meets solid, or a low ceiling a high one, so a
// doorway or a junction is simply a shape that touches both sides.
//
// Everything is grouped into chunks (by the middle of each shape), the unit the game loads and draws.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace yr {
namespace plan {

struct P2 { double x = 0, z = 0; };
inline P2 operator+(P2 a, P2 b) { return {a.x + b.x, a.z + b.z}; }
inline P2 operator-(P2 a, P2 b) { return {a.x - b.x, a.z - b.z}; }
inline P2 operator*(P2 a, double k) { return {a.x * k, a.z * k}; }
inline double Dot(P2 a, P2 b) { return a.x * b.x + a.z * b.z; }
inline double Cross(P2 a, P2 b) { return a.x * b.z - a.z * b.x; }
double Length(P2 a);
P2 Unit(P2 a);
/** The normal on the left of a direction, with x to the right and z up the page. */
inline P2 Left(P2 a) { return {-a.z, a.x}; }
double SegmentDistance(P2 p, P2 a, P2 b);
double SegmentsDistance(P2 a, P2 b, P2 c, P2 d);

/** A convex outline, its corners in the order that keeps the inside on the left. */
using Poly = std::vector<P2>;
Poly Oblong(P2 middle, double length, double width, double turn);
/** Along a line from a to b, `width` across, carried on past its ends by `more`. */
Poly Strip(P2 a, P2 b, double width, double more = 0);
/** Regular, `inner` from the middle to each side; one side faces `turn`. */
Poly Regular(P2 middle, double inner, int sides, double turn);
Poly Oval(P2 middle, double length, double width, int sides, double turn);
bool Inside(const Poly& p, P2 q, double margin = 0);
double Area(const Poly& p);
/** Do two convex outlines overlap by more than `margin` (negative: do they come closer than that)? */
bool Meet(const Poly& a, const Poly& b, double margin = 0);
/** The part of a convex outline to the left of the line through `at` along `dir`. */
Poly LeftOf(const Poly& p, P2 at, P2 dir);
/** What is left of `a` without `b`, in convex pieces. */
std::vector<Poly> Without(const Poly& a, const Poly& b);

struct Shape {
  Poly p;
  bool solid = false;   // mass put back over the shapes before it
  int kind = 0;         // what it is (the level's own list)
  int zone = 0;         // the part of the map it belongs to
  double height = 2.6;  // floor to ceiling
};

/** A straight piece of wall, seen from the open side. */
struct Side {
  P2 a, b;       // the open floor is on the left of a -> b
  P2 n;          // unit normal into the open floor
  double y0 = 0; // above 0: the wall over an opening into a lower space
  double y1 = 0;
  int shape = 0; // the open shape it encloses
};

struct Lamp {
  double x = 0, y = 0, z = 0; // the middle of its tube
  double turn = 0;            // of its length from +x towards +z
  double power = 1;
  int zone = 0;               // its circuit
  int style = -1;             // YRTube.h; below 0 it burns steadily
  uint32_t key = 0;           // keeps its time
  bool warm = false;
  bool within = false;        // reachable: it can be taken out
  bool side = false;          // it shines along `turn` instead of down: a window
  int shape = 0;
};

/** Something standing on the floor, w along its own x and d along its own z. */
struct Prop {
  int kind = 0;
  double x = 0, z = 0, turn = 0;
  double w = 1, d = 1, h = 1;
  uint32_t look = 0;
  int shape = 0;
  Poly Foot(double grow = 0) const { return Oblong({x, z}, w + 2 * grow, d + 2 * grow, turn); }
};

/**
 * A folded passage: three lanes joined by two turns. From the middle of the second lane nothing outside
 * can be seen, and every one looks the same inside, so walking past that middle goes on in the one it is
 * paired with, somewhere else on the map, with no visible change (as in Level 0, YRPassage.h).
 */
struct Fold { double x = 0, z = 0, turn = 0; int to = -1; };
constexpr double kFoldPitch = 2.0, kFoldWidth = 1.5, kFoldTurn = 2.4, kFoldMouth = 3.6;
constexpr double kFoldHalfU = kFoldMouth, kFoldHalfV = kFoldPitch + kFoldWidth / 2;
P2 FromFold(const Fold& f, P2 local);
P2 ToFold(const Fold& f, P2 world);
/** Its five open shapes and nothing else (kind, zone and height are the caller's). */
std::vector<Poly> FoldShapes(const Fold& f);

/** Position and heading (radians about the up axis, 0 = facing -z, as everywhere in the core). */
struct Pose { double x = 0, z = 0, yaw = 0; };
P2 Facing(double yaw);
double YawOf(P2 direction);

constexpr double kChunk = 20.0;
struct Chunk {
  std::vector<int> shapes, sides, lamps, props;
  double x0 = 1e9, z0 = 1e9, x1 = -1e9, z1 = -1e9; // of its shapes
  bool Empty() const { return shapes.empty(); }
};

class Plan {
public:
  double w = 0, d = 0; // the map is [0, w] x [0, d]
  std::vector<Shape> shapes;
  std::vector<Lamp> lamps;
  std::vector<Prop> props;
  std::vector<Fold> folds;

  // worked out by Finish()
  std::vector<Side> sides;
  std::vector<Chunk> chunks;
  int cols = 0, rows = 0;

  int Add(Shape s);
  /** Shapes are complete: index them and work out the walls. Lamps and props may follow, then Group(). */
  void Finish();
  /** Sort shapes, walls, lamps and props into chunks. */
  void Group();

  /** The shape on top at a point; -1 where there is none. */
  int TopAt(P2 q) const;
  /** The open shape at a point; -1 in solid. */
  int FloorAt(P2 q) const { const int k = TopAt(q); return k >= 0 && !shapes[static_cast<size_t>(k)].solid ? k : -1; }
  double HeightAt(P2 q) const { const int k = FloorAt(q); return k >= 0 ? shapes[static_cast<size_t>(k)].height : 0; }
  /** The parts of a shape that no later one covers. */
  std::vector<Poly> Showing(int shape) const;
  /** Distance from a point along a unit direction to the next wall standing on the floor, at most `most`. */
  double Ray(P2 from, P2 dir, double most) const;
  bool Sees(P2 a, P2 b) const;
  /** Distance from a point to the nearest wall standing on the floor, at most `most`. */
  double Clear(P2 q, double most) const;
  int ChunkOf(int shape) const { return chunkOf_[static_cast<size_t>(shape)]; }
  /** Chunks with anything within `near` of a point, or in sight of it within `far` (any direction). */
  std::vector<int> Around(P2 q, double near, double far) const;
  /** Shapes whose box comes within `margin` of a box. */
  void Near(double x0, double z0, double x1, double z1, std::vector<int>& out) const;

  /**
   * A step from a to b: when it passes the middle of a folded passage, carry the pose into the one it is
   * paired with. Returns the passage left, or -1.
   */
  int CrossFold(P2 a, Pose& b) const;

private:
  static constexpr double kCell = 4.0;
  int nx_ = 0, nz_ = 0;
  std::vector<std::vector<int>> cells_, sideCells_; // ascending
  struct Bounds { double x0 = 1e18, z0 = 1e18, x1 = -1e18, z1 = -1e18; };
  std::vector<Bounds> bounds_; // by shape
  std::vector<double> high_;   // by shape, as the walls were worked out for: 0 for solid
  std::vector<size_t> first_;  // by shape: where its walls begin in `sides`
  static Bounds BoundsOf(const Poly& p);
  static bool Apart(const Bounds& a, const Bounds& b);
  std::vector<int> chunkOf_;
  int CellAt(double x, double z) const;
  void Walls(const std::vector<uint8_t>& again);
};

} // namespace plan
} // namespace yr
