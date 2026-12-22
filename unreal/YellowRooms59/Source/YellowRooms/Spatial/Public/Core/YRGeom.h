// Geometry rules shared by generation, validation, visibility and collision.
// Every element is an axis-aligned "solid": a centreline (possibly a point) with a thickness.
// Rule for any two solids: they are joined (T, L, plus, collinear end to end), or they keep a
// clear gap of at least 0.9 m (openings within one wall line: 0.6 m). Anything else is a defect.
#pragma once

#include "YRTypes.h"
#include <cmath>
#include <utility>

namespace yr {

constexpr double kEps = 0.02;
constexpr double kClear = 0.9;
constexpr double kDoorClear = 0.6;
constexpr double kPillarClear = 0.7;

enum class SolidKind : uint8_t { Wall, Arch, Pillar, Block };

struct Solid {
  double x0 = 0, z0 = 0, x1 = 0, z1 = 0; // centreline (a block: its outline, with t = 0)
  double t = kWallT;
  SolidKind kind = SolidKind::Wall;
  int owner = -1; // region index, -1 = outer shell
  std::vector<std::pair<double, double>> piers; // arch walls: solid intervals along the axis
};

Solid WallSolid(const Wall& w, int owner);
Solid ArchSolid(const ArchWall& a, int owner);
Solid PillarSolid(const Pillar& p, int owner);
Solid BlockSolid(const Rect& r, int owner);
std::vector<std::pair<double, double>> ArchPiers(const ArchWall& a);
/** All solids of a region's content (walls, arch walls, pillars, blocks, passage walls); crates are not solids. */
void ContentSolids(const RegionContent& c, int owner, std::vector<Solid>& out);
Rect RectOf(const Solid& s);
/** Footprints that block movement and light (arch walls: their piers only). */
void BlockRects(const Solid& s, std::vector<Rect>& out);

/** nullptr when the pair is acceptable, otherwise a short reason. */
const char* PairDefect(const Solid& a, const Solid& b);

struct Defect { int a = -1; int b = -1; const char* reason = ""; }; // indices into fresh / (fresh+others)

/**
 * Check every pair involving at least one of `fresh` (against fresh + others), slivers, and
 * containment of non-shell solids in their region rect (`regionRect(owner)` may return nullptr).
 */
template <class RegionRectFn>
std::vector<Defect> FindDefects(const std::vector<Solid>& fresh, const std::vector<Solid>& others, RegionRectFn regionRect, bool firstOnly = false);

// ------------------------------------------------------------------ occupancy grid
constexpr double kOcc = 0.2; // cell size (as the browser prototype)
constexpr int kON = static_cast<int>(2 * kHalf / kOcc + 0.5) + 2; // cells per side (one guard cell each side)
inline int CellOf(double v) { return static_cast<int>(std::floor((v + kHalf) / kOcc)) + 1; }

class OccGrid {
public:
  OccGrid() : data(static_cast<size_t>(kON) * kON, 0) {}
  std::vector<uint8_t> data;
  uint8_t At(int ci, int cj) const { return (ci < 0 || cj < 0 || ci >= kON || cj >= kON) ? 1 : data[static_cast<size_t>(cj) * kON + ci]; }
  bool SolidAt(double x, double z) const { return At(CellOf(x), CellOf(z)) != 0; }
  /** Rasterise everything from scratch (the map edge is solid). */
  void Build(const std::vector<Solid>& solids);
  /** Re-rasterise a window only. */
  void Refresh(const Rect& win, const std::vector<Solid>& solids);
private:
  void Fill(const Rect& r, uint8_t v, const Rect* clip);
};

/**
 * Areas (m^2) of the free pockets that touch `win`, other than the largest connected free space
 * of the whole map. A valid layout has none above about 1 m^2.
 */
std::vector<double> SealedPockets(const OccGrid& occ, const Rect& win);

} // namespace yr

#include "YRGeom.inl"
