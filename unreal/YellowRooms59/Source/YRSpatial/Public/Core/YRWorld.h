// Logical world state: an 8 x 8 grid of regions, their content, the passage topology and the
// occupancy grid derived from them. Rendering, collision and lighting are all derived from this.
#pragma once

#include "YRGeom.h"
#include "YRTopology.h"

#include <map>
#include <set>

namespace yr {

Rect RegionRect(int i, int j);
int RegionIndexAt(double x, double z); // -1 outside the map
Rect ContentBounds(const RegionContent& c, const Rect& rect);
std::vector<Fixture> AllFixtures(const RegionContent& c); // room troffers + passage troffers

class World {
public:
  World();
  std::vector<RegionState> regions;
  Topology topology;
  OccGrid occ;
  std::set<int> blackout;   // regions whose troffers are dead (the limited unlit section)
  uint32_t seed = 20190513;
  double time = 0;

  RegionState& Region(int index) { return regions[static_cast<size_t>(index)]; }
  const RegionState& Region(int index) const { return regions[static_cast<size_t>(index)]; }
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
int EdgeOwner(int region, int side);
std::vector<Wall> EdgeWalls(const World& w, int region, int side);

} // namespace yr
