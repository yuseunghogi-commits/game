// Procedural region generation for one transaction (a set of regions rebuilt together).
//
// Each attempt: interiors by archetype -> service passages (fixed once placed; the interior gives
// way) -> owned boundary lines (west / north) cut back where foreign solids come close -> repair
// loop on the joint/clearance rule -> sealed-pocket check -> fixtures. Up to five attempts with
// derived seeds. The work is a state machine (Step()) so the game can spread it over frames.
#pragma once

#include "YRRng.h"
#include "YRWorld.h"

#include <map>
#include <memory>

namespace yr {

struct Recipe {
  std::string archetype = "office"; // office, dense, hall, islands, hypostyle, colonnade, arcade, arcade2, nave, echo
  std::map<std::string, double> params; // shared by the transaction: sp, lp (pillar spacing, phase), ax (0 = x, 1 = z)
  std::vector<std::string> mods;        // dim, bright, keep-interior, thin, dense, holes
  std::string passage;                  // "keep", "new", "none", or "" (keep whatever the region has)
  std::string passageId;
  // echo: a copy of another region's content, translated into this one
  bool hasSource = false;
  RegionContent source;
  Rect sourceRect;
  bool Has(const char* mod) const;
  double P(const char* k, double d) const { auto it = params.find(k); return it == params.end() ? d : it->second; }
};

/** Parameters shared by every region of a transaction (pillar module, axis), from one stream. */
std::map<std::string, double> SharedParams(Rng& r);

constexpr int kMaxPassages = 16;

struct GenResult {
  std::map<int, RegionContent> contents;
  int attempts = 0;
  int repairs = 0;
};

class Generation {
public:
  Generation(const World& world, std::map<int, Recipe> recipes, uint32_t seed, bool keepInterior = false);
  ~Generation();
  /** Do one slice of work. Returns true when finished (then see Ok() / Result()). */
  bool Step();
  /** Run to completion. */
  bool Run() { while (!Step()) {} return ok_; }
  bool Ok() const { return ok_; }
  const GenResult& Result() const { return result_; }
  int Steps() const { return steps_; }
  /** Why the last failed attempt failed (diagnostics). */
  const std::string& LastFailure() const { return failure_; }

private:
  bool StepBays();
  struct Attempt;
  const World& world_;
  std::map<int, Recipe> recipes_;
  uint32_t seed_;
  bool keepInterior_;
  int attempt_ = 0;
  int steps_ = 0;
  bool done_ = false, ok_ = false;
  std::unique_ptr<Attempt> cur_;
  GenResult result_;
  std::string failure_;
};

/** Convenience: generate and return true on success. */
bool GenerateTx(const World& world, const std::map<int, Recipe>& recipes, uint32_t seed, GenResult& out, bool keepInterior = false);

/** How a level is put together. */
enum class Layout : uint8_t {
  Partitions, // Level 0: rooms and corridors of thin walls, laid out freely in each region (YRGenerate)
  Bays,       // Level 1: a concrete structure on a fixed column grid, with walls and crates in it (YRBays)
  Pipes,      // Level 2: not a World but a Plan (YRPipes); named here for what it is made of
  Inn,        // Level 3: the same, an inn (YRHotel)
  School,     // Level 4: the same, a school (YRSchool)
  Mall,       // Level 5: the same, a shopping centre (YRMall)
  Suburb,     // Level 6: the same, a housing estate at night (YRSuburb)
  Pools,      // Level 7: the same, tiled halls under water (YRPools)
  Court,      // Level 13: the same, yards walled in by windows (YRCourt)
  Drift,      // Level 0.5: blocks adrift in mist, any of whose faces can be the floor (YRDrift)
  Stairs,     // Level 8: a staircase without an end (YRStairs); this and what follows brings its own light (mesh::OwnLight)
  Sea,        // Level 9: a sea without its water (YRSea)
  Metro,      // Level 10: a train that does not stop, and a station (YRMetro)
  Port,       // Level 11: an airport (YRPort)
  Museum,     // Level 12: a museum of its own rooms (YRMuseum)
};

/**
 * Data that makes a level: how its map is divided, what it is built from and how it connects to
 * other levels. A new level is a profile here, plus a Layout where it is built in a new way. A level
 * may carry several classes (composite classification), and its exits name other levels in the
 * hybrid level network (not used until the game can move between levels).
 */
struct LevelProfile {
  std::string id = "level0";
  Layout layout = Layout::Partitions;
  Grid grid;
  double height = kCeil;       // floor to ceiling
  double passageLight = 1;     // share of their light the lamps inside passages give here
  std::vector<std::string> classes = {"office-fabric", "variations:arcade,pillars,holes,unlit"};
  std::vector<std::pair<std::string, double>> archetypes = {
      {"office", 5.0}, {"dense", 4.0}, {"hall", 0.3}, {"islands", 0.6}, {"hypostyle", 0.08},
      {"colonnade", 0.04}, {"arcade", 0.06}, {"arcade2", 0.03}, {"nave", 0.04}};
  int passages = 9;            // seeded service passages (non-Euclidean links)
  int blackoutRegions = 2;     // the limited unlit section
  bool allowJump = false;      // Level 0: no jumping
  std::vector<std::string> exits; // hybrid level network (empty until other levels can be entered)
  std::vector<std::string> without; // phenomena that do not happen here
  double restBetweenJobs = 0;       // s from one rebuild to the next (0: as soon as the next is worked out)
};
const LevelProfile& Level0();
const LevelProfile& Level1();
/** The profile of a world's level (Level 0 for an unknown id). */
const LevelProfile& LevelOf(const World& world);

/**
 * Build the starting world of a level: every region generated against the ones already built,
 * passages seeded into non-Euclidean cycles, and a limited unlit section. In Level 0 the opening
 * view is composed around the start region.
 */
struct StartInfo { double x, z, yaw; int region; };
bool BuildStartingWorld(World& world, uint32_t seed, StartInfo& start, const LevelProfile& level = Level0());

/** Archetype chosen for an ordinary reconstruction of a region (context-weighted). */
std::string PickArchetype(Rng& r, const RegionState& reg, const LevelProfile& level = Level0());

} // namespace yr
