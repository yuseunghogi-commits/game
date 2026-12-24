// Level 0.5: what is left where Level 0 comes apart. Blocks covered in carpet hang in a pale mist, with
// pieces of yellow rooms on them, whichever way up; the large ones are hollow, a maze through all three
// dimensions. There is no one floor here:
//
//   - weight is a third of the usual and only holds close to a surface (YRDriftWalk.h); whatever one lands
//     on with the feet is the floor;
//   - everything is made of boxes along the axes, so "down" is one of six directions at any time;
//   - nothing moves and no lamp fails, so its light is worked out once (YRDriftLight.h).
//
// The way out is a doorway in pieces. Seen from one spot, standing on the right face, the pieces fall into
// place and make a whole: they lie at different distances from that spot, each larger the farther off it is.
// Whoever stands there and looks for a moment finds it whole from then on. Nothing in the level says so. The
// first thing one sees is the same trick: a corridor that is only one from where one arrives. A small one
// near the start can be put together too. Loose sheets of paper drift, very slowly, towards the doorway.
//
// Units are metres; x, y (up on a plan of the level), z as everywhere in the core.
#pragma once

#include "Core/YRRng.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace yr {
namespace drift {

struct V3 {
  double x = 0, y = 0, z = 0;
  double& operator[](int a) { return a == 0 ? x : a == 1 ? y : z; }
  double operator[](int a) const { return a == 0 ? x : a == 1 ? y : z; }
};
inline V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V3 operator*(V3 a, double s) { return {a.x * s, a.y * s, a.z * s}; }
inline V3 operator-(V3 a) { return {-a.x, -a.y, -a.z}; }
inline double Dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 Cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline double Length(V3 a) { return std::sqrt(Dot(a, a)); }
inline V3 Unit(V3 a) { const double l = Length(a); return l > 1e-12 ? a * (1 / l) : V3{0, 0, 0}; }

/** The six directions: +x, -x, +y, -y, +z, -z. */
constexpr int kDirs = 6, kUp = 2, kDown = 3;
constexpr int Opposite(int d) { return d ^ 1; }
constexpr int AxisOf(int d) { return d >> 1; }
constexpr double SignOf(int d) { return (d & 1) ? -1.0 : 1.0; }
inline V3 DirOf(int d) { V3 v; v[AxisOf(d)] = SignOf(d); return v; }
/** The direction closest to a vector. */
int NearestDir(V3 v);
/** The third axis of a right-handed set: a x b. */
int CrossDir(int a, int b);

struct Box3 {
  V3 lo, hi;
  V3 Mid() const { return (lo + hi) * 0.5; }
  V3 Size() const { return hi - lo; }
  bool Has(V3 p, double m = 0) const { return p.x > lo.x - m && p.x < hi.x + m && p.y > lo.y - m && p.y < hi.y + m && p.z > lo.z - m && p.z < hi.z + m; }
};
Box3 Grown(const Box3& b, double m);
bool Meet(const Box3& a, const Box3& b, double m = 0);
/** The box round two points. */
Box3 Round(V3 a, V3 b);

/** What a face is covered with. */
enum class Look : uint8_t {
  None,      // not drawn
  Blue, Navy, // the carpet of the blocks
  Carpet,    // Level 0's, and the other three things its rooms are made of
  Paper,
  Tiles,
  White,     // skirting, steel
  Wood,
  Concrete,  // where the doorway leads
  Screed,
  Steel,
  Seat,      // orange cloth
  Dark,
  Sheet,     // paper
  Lamp,      // a lit panel
  LampOff,
  Count
};
/** The colour of light a face gives back, on average (linear). */
V3 Albedo(Look look);

/** Axes of something put into the level: three directions, y being its own up. */
struct Frame {
  V3 o;
  int x = 0, y = 2, z = 4;
  V3 At(double a, double b, double c) const { return o + DirOf(x) * a + DirOf(y) * b + DirOf(z) * c; }
  Frame Moved(double a, double b, double c) const { Frame f = *this; f.o = At(a, b, c); return f; }
  /** A quarter turn about its own up. */
  Frame Turned() const { Frame f = *this; f.x = z; f.z = Opposite(x); return f; }
};
/** A frame that stands on a face looking in direction `up`. */
Frame StandingOn(V3 o, int up, int turn = 0);

/** What stops a body, and light. */
struct Solid {
  Box3 b;
  bool ground = true; // can become the floor when one leaps at it; furniture and shards cannot
};

/** A flat rectangle that is seen: a corner and two edges along axes. */
struct Facet {
  V3 o;
  int u = 0, v = 0;       // directions of its edges
  double w = 0, h = 0;    // their lengths
  int dir = 0;            // it faces this way
  Look look = Look::Blue;
  int tu = 0, tv = 0;     // directions the texture runs in
  float shade = 1;        // its own lightness
  bool indoors = false;
  uint16_t nu = 2, nv = 2; // light is known at this many places along its edges
  uint32_t light = 0;     // the first of them in Map::light
  V3 At(double a, double b) const { return o + DirOf(u) * a + DirOf(v) * b; }
  V3 Mid() const { return At(w / 2, h / 2); }
};

struct Lamp {
  V3 at;
  int dir = kDown;       // it shines this way
  double w = 1.2, d = 0.6;
  double lumens = 3200;
};

/** A hierarchy of boxes, for finding what is near and what a ray meets. */
class Tree {
public:
  void Build(const std::vector<Box3>& boxes);
  /** Every box that meets `b`. Stops when the visitor returns false. */
  template <class F> void Near(const Box3& b, F&& visit) const {
    int stack[64], n = 0;
    if (!nodes_.empty()) stack[n++] = 0;
    while (n) {
      const Node& k = nodes_[static_cast<size_t>(stack[--n])];
      if (!Meet(k.b, b)) continue;
      if (k.count) {
        for (int i = 0; i < k.count; ++i) if (!visit(order_[static_cast<size_t>(k.first + i)])) return;
      } else { stack[n++] = k.first; stack[n++] = k.first + 1; }
    }
  }
  /** Every box that something going straight from anywhere in `a` to anywhere in `b` could meet. */
  template <class F> void Between(const Box3& a, const Box3& b, F&& visit) const {
    int stack[64], n = 0;
    if (!nodes_.empty()) stack[n++] = 0;
    while (n) {
      const Node& k = nodes_[static_cast<size_t>(stack[--n])];
      if (!Crosses(k.b, a, b)) continue;
      if (k.count) { for (int i = 0; i < k.count; ++i) visit(order_[static_cast<size_t>(k.first + i)]); }
      else { stack[n++] = k.first; stack[n++] = k.first + 1; }
    }
  }
  /** Does `o` meet what `a` sweeps on its way to become `b`? */
  static bool Crosses(const Box3& o, const Box3& a, const Box3& b) {
    double t0 = 0, t1 = 1;
    const auto cut = [&](double at0, double by) { // at0 + t by <= 0
      if (by > 1e-12) t1 = t1 < -at0 / by ? t1 : -at0 / by;
      else if (by < -1e-12) t0 = t0 > -at0 / by ? t0 : -at0 / by;
      else if (at0 > 0) t1 = -1;
    };
    for (int k = 0; k < 3; ++k) { cut(a.lo[k] - o.hi[k], b.lo[k] - a.lo[k]); cut(o.lo[k] - a.hi[k], a.hi[k] - b.hi[k]); }
    return t0 <= t1;
  }
  /** Boxes a ray may meet before `*far` (which the visitor may shorten), roughly the nearest first. */
  template <class F> void Along(V3 o, V3 d, double* far, F&& visit) const {
    if (nodes_.empty()) return;
    const V3 inv{1 / Nudge(d.x), 1 / Nudge(d.y), 1 / Nudge(d.z)};
    int stack[64], n = 0;
    stack[n++] = 0;
    while (n) {
      const Node& k = nodes_[static_cast<size_t>(stack[--n])];
      if (Enter(k.b, o, inv, *far) < 0) continue;
      if (k.count) {
        for (int i = 0; i < k.count; ++i) if (!visit(order_[static_cast<size_t>(k.first + i)])) return;
      } else {
        const double a = Enter(nodes_[static_cast<size_t>(k.first)].b, o, inv, *far), b = Enter(nodes_[static_cast<size_t>(k.first) + 1].b, o, inv, *far);
        if (a >= 0 && b >= 0) { stack[n++] = a < b ? k.first + 1 : k.first; stack[n++] = a < b ? k.first : k.first + 1; }
        else if (a >= 0) stack[n++] = k.first;
        else if (b >= 0) stack[n++] = k.first + 1;
      }
    }
  }
  /** Where a ray enters a box (0 from inside); -1 when it does not before `far`. */
  static double Enter(const Box3& b, V3 o, V3 inv, double far) {
    double t0 = 0, t1 = far;
    for (int a = 0; a < 3; ++a) {
      double p = (b.lo[a] - o[a]) * inv[a], q = (b.hi[a] - o[a]) * inv[a];
      if (p > q) { const double s = p; p = q; q = s; }
      if (p > t0) t0 = p;
      if (q < t1) t1 = q;
      if (t0 > t1) return -1;
    }
    return t0;
  }
  static double Nudge(double v) { return std::fabs(v) < 1e-12 ? (v < 0 ? -1e-12 : 1e-12) : v; }

private:
  struct Node { Box3 b; int first = 0, count = 0; };
  std::vector<Node> nodes_;
  std::vector<int> order_;
};

/** One piece of a picture: a box of the whole, and how many times farther off (and larger) it really is. */
struct Shard {
  Box3 whole;        // about the spot it is right from, along the picture's axes: x right, y up, z towards the viewer
  double far = 1;
  Look look[6] = {Look::None, Look::None, Look::None, Look::None, Look::None, Look::None}; // its -x, +x, -y, +y, -z, +z
  bool hard = true;
  bool ground = false; // once it is whole
};

enum class PictureKind : uint8_t { Arrival, Practice, WayOut };
/** Something in pieces that is whole from one spot. */
struct Picture {
  PictureKind kind = PictureKind::Practice;
  Frame eye;           // the spot (for the eye), right, up and backwards
  Box3 room;           // all of it, in pieces or whole
  std::vector<Shard> shards;
  double set = 0;          // 0 in pieces .. 1 whole
  V3 Forward() const { return DirOf(Opposite(eye.z)); }
};
/** Where a box of a picture is, when its shard is `far` times off. */
Box3 PlacedAt(const Picture& p, const Box3& whole, double far);
/** How far off a shard is, for how far the picture has come together. */
double FarNow(const Picture& p, const Shard& s);

enum class BlockKind : uint8_t { Plain, Cut, Hollow, Tube };
struct Block { Box3 b; BlockKind kind = BlockKind::Plain; Look look = Look::Blue; int district = 0; };

/** Somewhere one can be: a cell of a hollow block, or a room on a face. `b` is the air in it. */
struct Room { Box3 b; int block = 0; int down = kDown; bool yellow = false; bool hollow = false; };

/** A sheet of paper adrift: it crosses from `from` to `to` in `period` seconds and starts again. */
struct Sheet { V3 from, to; double period = 60, phase = 0; int cell = 0; };

enum District { kShore, kStacks, kHollows, kDeep, kRings, kOpen, kDistricts };
const char* DistrictName(int d);

struct Settings {
  double half = 200, halfHigh = 60; // of the map
};

struct Pose3 { V3 feet; int down = kDown; double yaw = 0; };

class Map {
public:
  uint32_t seed = 0;
  Settings size;
  std::vector<Block> blocks;
  std::vector<Solid> solids;
  std::vector<Facet> facets;
  std::vector<Lamp> lamps;
  std::vector<Picture> pictures;
  std::vector<Room> rooms;
  std::vector<Sheet> sheets;
  std::vector<Frame> chairs;                 // the middle of the floor under each
  std::vector<Facet> shardFacets;            // of the pictures in pieces, where they are at first
  std::vector<std::pair<int, int>> shardOf;  // which picture and which shard of it each belongs to
  Pose3 start;
  std::vector<V3> light;    // YRDriftLight.h: what falls on each place of each facet, over pi (cd/m2 of a white one)
  std::vector<V3> led;      // and how much more a slope of it would get, for each direction it leans in (as glow::Field::Direct)

  int DistrictAt(V3 p) const;
  int arrival = -1, practice = -1, wayOut = -1; // in `pictures`
  const Picture& WayOut() const { return pictures[static_cast<size_t>(wayOut)]; }

  Tree solidTree;           // of `solids`; the pictures' shards are apart, as they move
  /** Every solid near a box, the shards of pictures too: visit(box, ground). Stops when it returns false. */
  template <class F> void Near(const Box3& b, F&& visit) const {
    bool on = true;
    solidTree.Near(b, [&](int i) { const Solid& s = solids[static_cast<size_t>(i)]; return !Meet(s.b, b) || (on = visit(s.b, s.ground)); });
    for (const Picture& p : pictures) {
      if (!on) return;
      if (!Meet(p.room, b)) continue;
      for (const Shard& s : p.shards) {
        if (!s.hard) continue;
        const Box3 q = PlacedAt(p, s.whole, FarNow(p, s));
        if (Meet(q, b) && !(on = visit(q, s.ground && p.set >= 1))) return;
      }
    }
  }
  /** Is a box free of everything that stops a body? */
  bool Free(const Box3& b) const;
  /** The first solid a ray meets, and how far off; -1 for none before `most`. Shards are passed by. */
  int Ray(V3 o, V3 d, double most, double* at = nullptr) const;
  /** How shut in a point is: 0 in the open, 1 with walls on every side. */
  double Shut(V3 p) const;
};

// The corridor one comes by, the same inside as the one that leads here from Level 0 (m).
constexpr double kEye = 1.45;
constexpr double kHallHalf = 0.75, kHallHigh = 2.75, kHallLong = 13.0;
constexpr double kStandBack = 2.6; // where one arrives, from its open end
/** Where in front of the way out one has left: behind the doorway, down its stairs (along the picture's -z, from the eye). */
constexpr double kGoneAt = -6.6;

/** Lay it out for a seed. False when that seed does not work out (rare). */
bool Build(Map& out, uint32_t seed);
uint32_t PrintOf(const Map& m);

} // namespace drift
} // namespace yr
