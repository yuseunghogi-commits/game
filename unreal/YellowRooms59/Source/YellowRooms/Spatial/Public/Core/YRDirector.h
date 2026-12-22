// The reconstruction director: observes what the player sees, decides what may change, runs
// generation jobs a slice at a time, and commits them only when nobody can watch it happen.
//
//  - Ordinary reconstruction: a region the player has seen and then lost behind something (or
//    walked away from) may be rebuilt once it is out of sight, far enough, and outside the
//    player's connected zone. Rotating the camera alone never qualifies (see OrdinaryChance).
//  - Special phenomena: occasional, context-weighted, with cooldowns; some warn first (light sag,
//    flicker, a sound from the wrong side); several may overlap and their intents combine.
//  - Topology phenomena change where passage seams lead, without touching any geometry.
//  - Large-scale restructuring waits until the player has completely left the connected zone,
//    then rebuilds a block of regions in waves.
//  - Persistence of the resulting layout: ordinary, overwritable, transient, permanent, or
//    conditional (kept while the passage link it depends on exists).
#pragma once

#include "YRGenerate.h"
#include "YRPassage.h"
#include "YRSense.h"

#include <deque>
#include <functional>

namespace yr {

enum class PhKind : uint8_t { Instant, Gradual, Topology, Large };

struct PhenomenonDef {
  const char* id;
  PhKind kind;
  double weight;
  double cooldown;        // s before the same phenomenon may fire again
  Persistence persistence;
  bool warns;             // announces itself before committing
};
const std::vector<PhenomenonDef>& PhenomenonDefs();
const PhenomenonDef* FindPhenomenon(const std::string& id);

enum class EventType : uint8_t { Commit, Warning, Phenomenon, MotionStart, MotionEnd, ZoneExit, Abort, Topology, Teleport };
struct WorldEvent {
  double t = 0;
  EventType type = EventType::Commit;
  std::string what;           // phenomenon id, warning kind, ...
  std::vector<int> regions;
  double x = 0, z = 0;        // for warnings: where the cue comes from (may be deliberately wrong)
};
const char* EventName(EventType e);

/** Recipe resulting from all intents due on a region (overlapping phenomena combine). */
Recipe ComposeIntents(const RegionState& reg, const std::vector<Intent>& intents, Rng& r, Persistence& persistence, std::vector<std::string>& tags, const LevelProfile& level = Level0());

/** What a region reads as from inside: the ordinary rooms and corridors, or one of the rare variations. */
enum class Feel : uint8_t { Rooms, Hall, Pillars };
Feel FeelOf(const std::string& archetype, const RegionContent& content);

struct DirectorConfig {
  double observeEvery = 0.1;   // s
  double phenomenonEvery = 9;  // mean s between phenomenon rolls that succeed
  int maxQueued = 4;
  int stepsPerUpdate = 2;      // generation slices per Update (the game sets this from a time budget)
  double jobTimeout = 25;      // s a prepared job may wait to commit
  // Halls and pillar or arch zones stay rare however long the level changes: a rebuild that would
  // exceed these numbers makes rooms instead, and a variation made by a phenomenon settles back into
  // rooms, out of sight, some time after its life has passed.
  int maxHalls = 5;
  int maxPillarZones = 3;
  int maxPermanent = 1;        // arcades that stay for good
  double variationLife = 240;  // s
  int maxVaried = 8;           // Bays levels: regions that are not what they were built as
  bool phenomena = true;
  bool ordinary = true;
};

class Director {
public:
  Director(World& world, uint32_t seed, DirectorConfig cfg = DirectorConfig());
  ~Director();

  /** Advance: player pose, camera, whether the player is moving. */
  void Update(double dt, const Camera2D& cam, bool moving);
  /** Force a phenomenon now (debug / tests). Returns false if it could not be scheduled. */
  bool Trigger(const std::string& id);
  /** Move the player along a step; carries the pose through passage seams. Returns true on a teleport. */
  bool CrossSeams(double ax, double az, Pose& b, std::string* from = nullptr, std::string* to = nullptr);

  World& world;
  Zones zones;
  ObserverState obs;
  std::vector<uint8_t> visible;
  std::vector<int> graphDist;
  std::deque<WorldEvent> events; // drained by the game (audio cues, lighting, region rebuilds)
  std::function<void(const std::vector<int>&)> onCommit; // regions whose content just changed
  std::vector<int> history;      // regions the player has been in, most recent last
  int commits = 0, aborts = 0, fired = 0;
  int ActiveJobs() const;
  int QueuedJobs() const;
  bool Idle() const;
  bool lastCommitGradual = false;
  std::string DebugLine() const;

private:
  struct Job;
  struct Pending;
  void Observe(const Camera2D& cam);
  void RollOrdinary();
  void RollPhenomenon();
  bool Schedule(const PhenomenonDef& d);
  void EnqueueRegions(const std::vector<int>& regions, const std::string& phId, const std::string& def, bool gradual);
  void RunJobs(double dt);
  bool Varied(const RegionState& r) const;
  void KeepVariationsRare(int region, Recipe& rc, Persistence& persistence, Rng& r) const;
  bool CanCommit(const Job& j) const;
  void Commit(Job& j);
  void Abort(Job& j, const char* why);
  void UpdateMotion(double dt);
  bool StartMotion(Job& j);
  bool ZoneLeft(const std::vector<int>& regions, double x, double z) const;
  void Emit(EventType type, const std::string& what, const std::vector<int>& regions, double x = 0, double z = 0);
  void CheckConditional();

  DirectorConfig cfg_;
  Rng rng_;
  uint32_t seed_;
  double observeAcc_ = 0;
  double lastPhenomenon_ = 0;
  std::map<std::string, double> lastFired_;
  std::vector<std::unique_ptr<Job>> jobs_;
  std::vector<Pending> pending_;  // warned phenomena waiting to fire / large ops waiting for zone exit
  std::vector<std::pair<int, std::string>> conditional_; // region, passage id
  int prevRegion_ = -1;
  int prevZone_ = -1;
  std::vector<int> prevZoneRegions_;
  std::vector<int> protect_;
  int jobSeq_ = 0;
  double nextJobAt_ = 0; // LevelProfile::restBetweenJobs
  double lastX_ = 0, lastZ_ = 0;
  bool first_ = true;
  uint32_t lastTopo_ = 0;
};

// ------------------------------------------------------------------ streaming
enum class Residency : uint8_t { Active, Visible, Preload, Dormant };
/**
 * Which regions the game keeps built: the player's region and everything visible (Active /
 * Visible), regions within two logical hops or 30 m (Preload: built but may be hidden), and the
 * rest (Dormant: logical state only, geometry released). Never the whole world at once.
 */
std::vector<Residency> ComputeResidency(const World& w, int playerRegion, double x, double z, const std::vector<uint8_t>& visible, const std::vector<int>& graphDist);

} // namespace yr
