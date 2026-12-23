// Yellow Rooms spatial core: logical types. Engine-independent C++17 (no Unreal headers), so the
// same code runs inside the game and in the standalone test suite (Tests/Core). Units: metres;
// the floor plan is the X/Z plane (Unreal maps X->X, Z->Y, and height to Z).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace yr {

// ------------------------------------------------------------------ level constants (Level 0)
constexpr double kHalf = 50.0;        // the map is [-kHalf, kHalf]^2
constexpr int kRN = 8;                // regions per side
constexpr double kRS = 2 * kHalf / kRN; // region size (12.5 m)
constexpr double kCeil = 2.75;        // floor to ceiling
constexpr double kWallT = 0.15;       // partition thickness
constexpr double kTile = 0.6;         // ceiling grid module
constexpr double kSnap = 0.15;        // plan snapping

struct Rect {
  double x0 = 0, z0 = 0, x1 = 0, z1 = 0;
  double W() const { return x1 - x0; }
  double D() const { return z1 - z0; }
  double Cx() const { return (x0 + x1) * 0.5; }
  double Cz() const { return (z0 + z1) * 0.5; }
  bool Contains(double x, double z, double m = 0) const { return x >= x0 - m && x <= x1 + m && z >= z0 - m && z <= z1 + m; }
};
Rect Grow(const Rect& r, double m);
Rect Union(const Rect& a, const Rect& b);
bool Overlaps(const Rect& a, const Rect& b, double m = 0);
double RectGap(const Rect& a, const Rect& b);
double PointGap(const Rect& a, double x, double z);

/** How a level's map is divided into regions: cols x rows equal rectangles over [-kHalf, kHalf]^2.
 *  The default is Level 0's 8 x 8. */
struct Grid {
  int cols = kRN, rows = kRN;
  int Count() const { return cols * rows; }
  Rect RectOf(int i, int j) const;
  int At(double x, double z) const; // region index, -1 outside the map
};

/** A partition centreline, axis-aligned (x0 == x1 or z0 == z1), x0 <= x1 and z0 <= z1. */
struct Wall {
  double x0 = 0, z0 = 0, x1 = 0, z1 = 0;
  bool Horizontal() const { return z0 == z1 && x1 > x0; }
  double Length() const { return (x1 - x0) + (z1 - z0); }
};

/** One round arch opening in an arch wall: centre along the wall, width, spring height. */
struct Arch { double c = 0, w = 0, spring = 0; };
/** A thick wall pierced by arches (axis 'x': runs along x at z = at). */
struct ArchWall { bool alongX = true; double at = 0, a = 0, b = 0, t = 0.3; std::vector<Arch> arches; };
struct Pillar { double x = 0, z = 0, s = 0.5; };
/** A floor hole (a dark drop): an axis-aligned rectangle. */
struct Hole { Rect r; };

/** A stack of crates on the floor. It blocks the way but never counts as hiding what is behind it. */
struct Crate { Rect r; double h = 0.55; };

/** A car left in a stall. As a crate, it blocks the way but never counts as hiding what is behind it. */
enum class CarKind : uint8_t { Saloon, Hatchback, Estate, Van, Covered, Count };
struct Car {
  double x = 0, z = 0;  // its middle
  int nose = 1;         // along x: 1 east, -1 west
  CarKind kind = CarKind::Saloon;
  uint32_t look = 0;    // paint, dust, how straight it stands, what is wrong with it
};

/** A fluorescent troffer (1.2 x 0.6 m), centred at (x, z) on the ceiling grid. */
struct Fixture {
  double x = 0, z = 0;
  bool alongX = true;
  double intensity = 1;
  bool off = false;
  int flicker = -1;   // flicker slot, -1 = steady
  double warmth = 0.5;
  int group = 0;      // switch group within the region (interaction)
};

/** Folded service passage (see YRPassage.h); its seam's destination is topology, not geometry. */
struct Passage {
  std::string id;
  double x = 0, z = 0;
  int rot = 0;            // quarter turns local (u, v) -> world
  bool mouthASide = false; // mouth A in the long side wall (else at the lane end)
  bool mouthCSide = false;
};

struct RegionContent {
  std::vector<Wall> walls;
  std::vector<Passage> passages;
  std::vector<ArchWall> archWalls;
  std::vector<Pillar> pillars;
  std::vector<Hole> holes;
  std::vector<Fixture> fixtures;
  std::vector<Rect> rooms;
  std::vector<Rect> blocks;  // solid mass from floor to ceiling (the closed rooms along service corridors)
  std::vector<Crate> crates;
  std::vector<Car> cars;
};

/** A column's number: its line (A-L as 0-11) and its row (from 1). */
struct ColumnNo { int letter = 0, number = 1; };
/** Level 1's way out (YRExit.h): which closed room it leads through, and how its lock stands. */
struct ExitLock {
  int region = -1; // -1: this level has none
  int side = 1;    // of the corridor: -1 west, 1 east
  std::string typed; // on the keypad since it was last cleared (not saved)
  int tries = 0;   // wrong ones
  bool open = false;
};

/** Where Level 0 comes to its end (YRSeam.h): the region it is reached from, the side of the map (+x, -x, +z, -z) and how far along it. */
struct SeamPlace {
  int region = -1; // -1: none
  int side = 0;
  double at = 0;
};

enum class Persistence : uint8_t {
  Ordinary,     // ordinary reconstruction may replace it
  Overwritable, // kept until a later special phenomenon targets it
  Transient,    // reverts once the player has left its connected zone
  Permanent,    // never changes again
  Conditional,  // kept while a condition holds (the passage link it depends on), then ordinary
};
const char* PersistenceName(Persistence p);

/** A wall creeping in view (gradual phenomenon). Rendering offsets the wall by `progress`. */
struct Motion {
  int wall = -1;
  bool slide = true;      // slide by (dx, dz), or extend along its axis by ext
  double dx = 0, dz = 0, ext = 0, anchor = 0;
  double start = 0, duration = 1, progress = 0;
  Rect band;              // floor swept by the wall (start to end), kept clear of the player
};

/** A phenomenon's claim on a region, resolved (with any others due) when the region is rebuilt. */
struct Intent {
  std::string phId;
  std::string def;
  Persistence persistence = Persistence::Ordinary;
  double at = 0;
  std::string param;  // e.g. a passage id to keep / link to
};

struct RegionState {
  int index = 0;
  std::string id;
  int i = 0, j = 0;
  Rect rect;
  RegionContent content;
  Rect bounds;
  int area = 0;      // the part of the building it lies in; fixed (walls stand between areas)
  std::string home;  // what it is built as and returns to; empty in Level 0, which picks by weight
  uint32_t version = 0;
  std::string archetype;
  std::vector<std::string> tags;
  Persistence persistence = Persistence::Ordinary;
  std::vector<Intent> pending;
  // observation
  double lastSeen = -1e9;
  bool seenEver = false;
  bool visitedEver = false;
  int occlusions = 0;
  double travelSinceSeen = 0;
  double changedAt = -1e9;
  int changeCount = 0;
  bool hasMotion = false;
  Motion motion;
  std::string lock;  // job holding it
};

} // namespace yr
