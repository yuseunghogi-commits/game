// Logical world state: a grid of regions (8 x 8 in Level 0), their content, the passage topology and the
// occupancy grid derived from them. Rendering, collision and lighting are all derived from this.
#pragma once

#include "YRGeom.h"
#include "YRTopology.h"

#include <map>
#include <set>

namespace yr {

// Level 0's grid. Code that works on any level asks the world: World::grid, World::RegionAt.
Rect RegionRect(int i, int j);
int RegionIndexAt(double x, double z); // -1 outside the map
Rect ContentBounds(const RegionContent& c, const Rect& rect);
std::vector<Fixture> AllFixtures(const RegionContent& c); // room troffers + passage troffers

class World {
public:
  World() : World("level0", Grid()) {}
  World(const std::string& levelId, const Grid& regionGrid);
  std::string level;        // LevelProfile::id
  Grid grid;
  std::vector<RegionState> regions;
  Topology topology;
  OccGrid occ;
  std::set<int> blackout;   // regions whose troffers are dead (the limited unlit section)
  ExitLock exit;            // Level 1's way out
  SeamPlace seam;           // Level 0's
  uint32_t seed = 20190513;
  double time = 0;

  RegionState& Region(int index) { return regions[static_cast<size_t>(index)]; }
  const RegionState& Region(int index) const { return regions[static_cast<size_t>(index)]; }
  int RegionAt(double x, double z) const { return grid.At(x, z); }
  /** The region di columns and dj rows away, -1 past the map edge. */
  int Neighbour(int index, int di, int dj) const;
  const RegionState* RegionById(const std::string& id) const;
  /** The outer shell (four walls on the map edge). */
  std::vector<Solid> ShellSolids() const;
  /** All solids, with `override` replacing the content of the regions it names. */
  std::vector<Solid> Solids(const std::map<int, RegionContent>* override = nullptr) const;

  /** Replace a region's content (bumps version, recomputes bounds, refreshes occupancy and topology). */
  void Apply(int index, RegionContent content);
  /** Apply several at once (one occupancy refresh window per region). */
  void ApplyAll(const std::map<int, RegionContent>& contents);
  void RebuildOcc();
  /** Passage lookup across regions. */
  const Passage* FindPassage(const std::string& id, int* owner = nullptr) const;
  std::vector<std::string> PassageIds() const;

  /** Order-independent fingerprint of the logical layout (regions + topology). */
  uint64_t Digest() const;
  std::string Serialize() const;
  bool Deserialize(const std::string& s);
};

/**
 * Each region owns the wall line on its west and north boundary. The east (side 0) and south
 * (side 1) boundaries of `region` are therefore drawn by its neighbour: EdgeOwner names it (-1 on
 * the map edge, where the shell stands instead) and EdgeWalls returns the neighbour's walls on that
 * shared line, so a renderer can stand them in while the neighbour itself is not built.
 */
int EdgeOwner(const World& w, int region, int side);
int EdgeOwner(int region, int side); // Level 0's grid
std::vector<Wall> EdgeWalls(const World& w, int region, int side);

} // namespace yr
