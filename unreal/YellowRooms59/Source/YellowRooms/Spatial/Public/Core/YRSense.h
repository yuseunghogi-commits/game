// What the player can see, how regions connect, and when a region may change.
#pragma once

#include "YRWorld.h"

namespace yr {

// ------------------------------------------------------------------ visibility
struct Camera2D { double x = 0, z = 0, yaw = 0, hfov = 1.6; }; // yaw 0 = facing -z (radians)

/**
 * Regions with any floor visible from the camera: rays over the field of view plus a margin,
 * marched through the occupancy grid until they hit a solid. Standing in a passage, the regions
 * the seam leads to count as visible too (their lane B is what the player sees).
 */
std::vector<uint8_t> VisibleRegions(const World& w, const Camera2D& cam, double marginDeg = 14, double maxDist = 2 * kHalf * 1.42);
/** Is the point inside the camera's horizontal field of view (no occlusion test)? */
bool InFov(const Camera2D& cam, double x, double z, double marginDeg = 0);

// ------------------------------------------------------------------ lighting support
/** Is the straight segment between two points free of solids on the occupancy grid (plan view)? */
bool LineOfSight(const OccGrid& occ, double x0, double z0, double x1, double z1);
/**
 * The largest radius (m, at most maxR) around (x, z) inside which every free cell is in plain view
 * of the point: a light whose reach is limited to it cannot illuminate floor or walls on the far side
 * of a solid, even without casting shadows. Plan-view, accurate to about one occupancy cell.
 */
double LeakFreeRadius(const OccGrid& occ, double x, double z, double maxR);

// ------------------------------------------------------------------ connectivity
constexpr double kLinkW = 100; // weight of a passage link edge (it binds regions into one zone)
/** Free width (m) along the boundary between region r and its east (dir 0) or south (dir 1) neighbour. */
double Openness(const World& w, const RegionState& r, int dir);
/** Weighted graph: physical openings >= 0.6 m, plus logical passage links (sigma). */
using Graph = std::vector<std::vector<std::pair<int, double>>>;
Graph LogicalGraph(const World& w);
/** Hop distances (unweighted BFS), -1 unreachable. */
std::vector<int> GraphDistances(const Graph& g, int from);

struct Zone { int id = -1; std::vector<int> regions; };
/** Connected zones of 2-4 regions, clustered along the strongest edges; the player's zone is kept. */
class Zones {
public:
  void Recluster(const World& w, int playerRegion);
  int ZoneOf(int region) const { return region >= 0 && region < static_cast<int>(of_.size()) ? of_[static_cast<size_t>(region)] : -1; }
  const Zone* Get(int id) const;
  /** Has the player left zone `id` completely (>= 1 m clear of all its regions)? */
  bool Left(const World& w, int id, double x, double z) const;
  const std::vector<Zone>& All() const { return zones_; }
private:
  std::vector<Zone> zones_;
  std::vector<int> of_;
  int nextId_ = 0;
};

// ------------------------------------------------------------------ eligibility
struct ObserverState {
  double t = 0;
  double x = 0, z = 0;
  int playerRegion = -1;
  int playerZone = -1;
  bool moving = false;
  const std::vector<uint8_t>* visible = nullptr;
  const std::vector<int>* graphDist = nullptr;
  const Zones* zones = nullptr;
  /** regions of the zone the player has not yet completely left */
  const std::vector<int>* protect = nullptr;
  double travel = 0;
};

constexpr double kHideTime = 1.2; // s a region must have been out of sight
constexpr double kMinDist = 2.5;  // m between the player and anything that changes instantly

/** May the region change instantly now (unseen long enough, far enough, not in the player's zone)? */
bool InstantEligible(const RegionState& r, const ObserverState& o, const std::string& job = "");
/** May the region change gradually in view (not the player's region, >= 4 m away)? */
bool GradualEligible(const RegionState& r, const ObserverState& o, const std::string& job = "");
/**
 * Per-second chance of ordinary reconstruction. Needs the region to have been seen and then lost
 * behind something (an occlusion) or walked away from: turning the camera alone never qualifies.
 */
double OrdinaryChance(const RegionState& r, const ObserverState& o, double salt);

} // namespace yr
