#include "Core/YRDirector.h"
#include "Core/YRPassage.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace yr {

const std::vector<PhenomenonDef>& PhenomenonDefs() {
  static const std::vector<PhenomenonDef> defs = {
      // id            kind              weight cooldown persistence               warns
      {"hollow",      PhKind::Instant,  1.0,  40, Persistence::Overwritable, false}, // a room empties into a hall
      {"subdivide",   PhKind::Instant,  1.0,  40, Persistence::Overwritable, false}, // a hall fills with small rooms
      {"colonnade",   PhKind::Instant,  0.5,  90, Persistence::Overwritable, true},
      {"elongate",    PhKind::Instant,  0.6,  60, Persistence::Overwritable, false}, // a long nave-like hall
      {"arcade",      PhKind::Instant,  0.35, 120, Persistence::Permanent,   true},
      {"echo",        PhKind::Instant,  0.7,  60, Persistence::Transient,    false}, // a copy of a room already seen
      {"rewire",      PhKind::Instant,  1.0,  25, Persistence::Ordinary,     false}, // only the openings change
      {"dim",         PhKind::Instant,  0.6,  45, Persistence::Transient,    true},
      {"drift",       PhKind::Gradual,  0.8,  50, Persistence::Overwritable, false}, // a wall creeps in view
      {"relink",      PhKind::Topology, 1.0,  30, Persistence::Ordinary,     false},
      {"loop",        PhKind::Topology, 0.7,  60, Persistence::Conditional,  true},
      {"reverse",     PhKind::Topology, 0.4,  60, Persistence::Ordinary,     false},
      {"straighten",  PhKind::Topology, 0.3,  60, Persistence::Ordinary,     false},
      {"restructure", PhKind::Large,    0.35, 180, Persistence::Ordinary,    true},
      {"expand",      PhKind::Large,    0.2,  200, Persistence::Overwritable, false},
      {"compress",    PhKind::Large,    0.2,  200, Persistence::Overwritable, false},
      {"duplicate",   PhKind::Large,    0.2,  200, Persistence::Transient,   false},
  };
  return defs;
}
const PhenomenonDef* FindPhenomenon(const std::string& id) {
  for (const PhenomenonDef& d : PhenomenonDefs()) if (id == d.id) return &d;
  return nullptr;
}
namespace {
/** Does this phenomenon happen in the world's level at all? */
bool Happens(const std::string& id, const World& w) {
  const std::vector<std::string>& no = LevelOf(w).without;
  return std::find(no.begin(), no.end(), id) == no.end();
}
} // namespace
const char* EventName(EventType e) {
  switch (e) {
    case EventType::Commit: return "commit";
    case EventType::Warning: return "warning";
    case EventType::Phenomenon: return "phenomenon";
    case EventType::MotionStart: return "motion-start";
    case EventType::MotionEnd: return "motion-end";
    case EventType::ZoneExit: return "zone-exit";
    case EventType::Abort: return "abort";
    case EventType::Topology: return "topology";
    case EventType::Teleport: return "teleport";
  }
  return "?";
}

// ------------------------------------------------------------------ intent composition
Recipe ComposeIntents(const RegionState& reg, const std::vector<Intent>& intents, Rng& r, Persistence& persistence, std::vector<std::string>& tags, const LevelProfile& level) {
  const bool bays = level.layout == Layout::Bays;
  Recipe rc;
  rc.params = SharedParams(r);
  rc.archetype = bays ? reg.home : PickArchetype(r, reg, level);
  persistence = Persistence::Ordinary;
  tags.clear();
  auto has = [&](const char* d) { for (const Intent& i : intents) if (i.def == d) return true; return false; };
  for (const Intent& i : intents) {
    if (std::find(tags.begin(), tags.end(), i.def) == tags.end()) tags.push_back(i.def);
    // the strongest persistence wins: permanent > conditional > overwritable > transient > ordinary
    auto rank = [](Persistence p) { switch (p) { case Persistence::Permanent: return 4; case Persistence::Conditional: return 3; case Persistence::Overwritable: return 2; case Persistence::Transient: return 1; default: return 0; } };
    if (rank(i.persistence) > rank(persistence)) persistence = i.persistence;
  }
  // combinations keep the identity of both (tags) and produce a combined form
  if (bays) {
    // the structure stays; what stands between the columns comes and goes
    if (reg.home == "parking" || reg.home == "storage") {
      if (has("subdivide") || has("compress")) rc.archetype = "storage";
      else if (has("hollow") || has("expand")) { rc.archetype = "parking"; rc.mods.push_back("empty"); }
    }
  }
  else if (has("elongate") && has("colonnade")) rc.archetype = "nave";
  else if (has("hollow") && has("subdivide")) rc.archetype = "islands";
  else if (has("arcade") && has("hollow")) rc.archetype = "arcade2";
  else if (has("hollow") || has("expand")) rc.archetype = "hall";
  else if (has("subdivide") || has("compress")) rc.archetype = "dense";
  else if (has("colonnade")) rc.archetype = "colonnade";
  else if (has("elongate")) rc.archetype = "nave";
  else if (has("arcade")) rc.archetype = "arcade";
  if (has("rewire") || has("dim")) {
    // light-only and opening-only changes keep the interior, unless something else rebuilds it
    bool other = false;
    for (const Intent& i : intents) if (i.def != "rewire" && i.def != "dim" && i.def != "reshuffle") other = true;
    if (!other) { rc.mods.push_back("keep-interior"); rc.archetype = reg.archetype; } // the region stays what it was
  }
  if (has("dim")) rc.mods.push_back("dim");
  for (const Intent& i : intents)
    if ((i.def == "echo" || i.def == "duplicate") && !i.param.empty() && !bays) rc.archetype = "echo";
  if (reg.content.passages.empty()) rc.passage = "none";
  else { rc.passage = "keep"; rc.passageId = reg.content.passages[0].id; }
  return rc;
}

Feel FeelOf(const std::string& a, const RegionContent& c) {
  if (a == "hall" || a == "islands") return Feel::Hall;
  if (a == "hypostyle" || a == "colonnade" || a == "arcade" || a == "arcade2" || a == "nave") return Feel::Pillars;
  if (a != "echo") return Feel::Rooms;
  // a copy reads as what it was copied from
  if (!c.archWalls.empty() || c.pillars.size() >= 3) return Feel::Pillars;
  double len = 0;
  for (const Wall& w : c.walls) len += w.Length();
  return len < 24 ? Feel::Hall : Feel::Rooms; // with its two border walls; regions of rooms have 40 m and more
}

// ------------------------------------------------------------------ jobs
struct Director::Job {
  std::string id;
  std::vector<int> regions;
  std::map<int, Recipe> recipes;
  std::map<int, uint32_t> versions;  // dependency snapshot
  std::map<int, uint32_t> neighbours; // versions of the regions around the job (generation's fixed obstacles)
  std::map<int, Persistence> persistence;
  std::map<int, std::vector<std::string>> tags;
  std::string phId, def;
  bool gradual = false;
  bool hasFinal = false;
  bool dead = false;      // aborted: removed on the next pass
  RegionContent final_;  // gradual: the exact end state of the motion
  std::unique_ptr<Generation> gen;
  enum class State { Queued, Generating, Ready } state = State::Queued;
  double readyAt = 0;
};

struct Director::Pending {
  const PhenomenonDef* def;
  std::string phId;
  std::vector<int> regions;
  double fireAt;
  bool needsZoneExit;
  int zone;
  std::string param;
};

Director::Director(World& w, uint32_t seed, DirectorConfig cfg) : world(w), cfg_(cfg), rng_(seed), seed_(seed) {}
Director::~Director() = default;

int Director::ActiveJobs() const { int n = 0; for (const auto& j : jobs_) if (j->state != Job::State::Queued) ++n; return n; }
int Director::QueuedJobs() const { return static_cast<int>(jobs_.size()); }
bool Director::Idle() const { return jobs_.empty() && pending_.empty(); }

void Director::Emit(EventType type, const std::string& what, const std::vector<int>& regions, double x, double z) {
  WorldEvent e;
  e.t = world.time; e.type = type; e.what = what; e.regions = regions; e.x = x; e.z = z;
  events.push_back(e);
  if (events.size() > 512) events.pop_front();
}

void Director::Update(double dt, const Camera2D& cam, bool moving) {
  world.time += dt;
  obs.moving = moving;
  observeAcc_ += dt;
  if (first_ || observeAcc_ >= cfg_.observeEvery) {
    observeAcc_ = 0;
    Observe(cam);
    if (cfg_.ordinary) RollOrdinary();
    if (cfg_.phenomena) RollPhenomenon();
    CheckConditional();
  }
  UpdateMotion(dt);
  RunJobs(dt);
}

void Director::Observe(const Camera2D& cam) {
  const double travel = first_ ? 0 : std::hypot(cam.x - lastX_, cam.z - lastZ_);
  lastX_ = cam.x; lastZ_ = cam.z;
  std::vector<uint8_t> now = VisibleRegions(world, cam);
  const int here = world.RegionAt(cam.x, cam.z);
  for (RegionState& r : world.regions) {
    const size_t k = static_cast<size_t>(r.index);
    if (now[k]) {
      r.lastSeen = world.time; r.seenEver = true; r.travelSinceSeen = 0;
    } else {
      r.travelSinceSeen += travel;
      // lost from view while still inside the field of view: something now hides it
      // (only when the player moved: turning on the spot never hides anything new)
      if (!visible.empty() && visible[k] && travel > 1e-4 && InFov(cam, r.rect.Cx(), r.rect.Cz())) ++r.occlusions;
    }
  }
  visible.swap(now);
  if (here >= 0) world.Region(here).visitedEver = true;
  bool regionChanged = here != prevRegion_;
  if (regionChanged && here >= 0) {
    history.push_back(here);
    if (history.size() > 32) history.erase(history.begin());
  }
  if (regionChanged || first_ || world.topology.version != lastTopo_) {
    lastTopo_ = world.topology.version;
    zones.Recluster(world, here);
    graphDist = GraphDistances(LogicalGraph(world), here);
  }
  const int zone = zones.ZoneOf(here);
  // The zone the player was in stays protected until they are >= 1 m clear of all of it. Zone ids
  // of other zones change when zones are reclustered, so the old zone is kept as a region list.
  const Zone* cur = zones.Get(zone);
  if (prevZone_ < 0 && cur) { prevZone_ = zone; prevZoneRegions_ = cur->regions; }
  else if (zone != prevZone_ && cur) {
    if (!prevZoneRegions_.empty() && ZoneLeft(prevZoneRegions_, cam.x, cam.z)) {
      Emit(EventType::ZoneExit, "", prevZoneRegions_);
      // transient layouts revert once their zone is left
      for (int r : prevZoneRegions_) {
        RegionState& reg = world.Region(r);
        if (reg.persistence == Persistence::Transient && reg.lock.empty()) {
          Intent in; in.phId = "revert"; in.def = "reshuffle"; in.persistence = Persistence::Ordinary; in.at = world.time;
          reg.pending.push_back(in);
          EnqueueRegions({r}, "revert-" + std::to_string(++jobSeq_), "reshuffle", false);
        }
      }
      for (Pending& p : pending_) p.needsZoneExit = false;
      prevZone_ = zone;
      prevZoneRegions_ = cur->regions;
    }
  } else if (cur) {
    prevZoneRegions_ = cur->regions;
  }
  protect_ = prevZoneRegions_;
  prevRegion_ = here;
  obs.t = world.time; obs.x = cam.x; obs.z = cam.z; obs.playerRegion = here; obs.playerZone = zone;
  obs.visible = &visible; obs.graphDist = &graphDist; obs.zones = &zones; obs.protect = &protect_; obs.travel = travel;
  first_ = false;
}

void Director::RollOrdinary() {
  if (static_cast<int>(jobs_.size()) >= cfg_.maxQueued) return;
  for (RegionState& r : world.regions) {
    if (!r.lock.empty() || !r.pending.empty()) continue;
    bool queued = false;
    for (const auto& j : jobs_) for (int q : j->regions) if (q == r.index) queued = true;
    if (queued) continue;
    if (r.persistence == Persistence::Overwritable && Varied(r) && world.time - r.changedAt > cfg_.variationLife && rng_.Chance(cfg_.observeEvery / 30) && InstantEligible(r, obs)) {
      EnqueueRegions({r.index}, "settle-" + std::to_string(++jobSeq_), "settle", false);
      if (static_cast<int>(jobs_.size()) >= cfg_.maxQueued) return;
      continue;
    }
    const double salt = (Hash(seed_, static_cast<uint32_t>(r.index), r.version) % 1000) / 1000.0;
    const double p = OrdinaryChance(r, obs, salt) * cfg_.observeEvery;
    if (p <= 0 || !rng_.Chance(p)) continue;
    if (!InstantEligible(r, obs)) continue;
    r.occlusions = 0;
    EnqueueRegions({r.index}, "ordinary-" + std::to_string(++jobSeq_), "ordinary", false);
    if (static_cast<int>(jobs_.size()) >= cfg_.maxQueued) return;
  }
}

void Director::RollPhenomenon() {
  // fire pending phenomena whose warning has run out (and whose zone has been left, for large ones)
  for (size_t k = 0; k < pending_.size();) {
    Pending& p = pending_[k];
    if (world.time >= p.fireAt && !p.needsZoneExit) {
      for (int r : p.regions) {
        Intent in; in.phId = p.phId; in.def = p.def->id; in.persistence = p.def->persistence; in.at = world.time; in.param = p.param;
        world.Region(r).pending.push_back(in);
      }
      // large ones rebuild in waves of up to three regions
      for (size_t w = 0; w < p.regions.size(); w += 3) {
        std::vector<int> wave(p.regions.begin() + static_cast<long>(w), p.regions.begin() + static_cast<long>(std::min(p.regions.size(), w + 3)));
        EnqueueRegions(wave, p.phId, p.def->id, p.def->kind == PhKind::Gradual);
      }
      pending_.erase(pending_.begin() + static_cast<long>(k));
    } else ++k;
  }
  if (world.time - lastPhenomenon_ < 6) return;
  if (!rng_.Chance(cfg_.observeEvery / cfg_.phenomenonEvery)) return;
  // context weights: open areas favour structural changes, long walks favour topology, etc.
  std::vector<std::pair<const PhenomenonDef*, double>> cand;
  double sum = 0;
  const bool inPassage = [&] { for (const RegionState& r : world.regions) for (const Passage& p : r.content.passages) if (InsideFootprint(p, obs.x, obs.z, 2)) return true; return false; }();
  for (const PhenomenonDef& d : PhenomenonDefs()) {
    if (!Happens(d.id, world)) continue;
    auto it = lastFired_.find(d.id);
    if (it != lastFired_.end() && world.time - it->second < d.cooldown) continue;
    double w = d.weight;
    if (d.kind == PhKind::Topology) w *= inPassage ? 2.5 : 0.8;
    if (d.kind == PhKind::Large) w *= world.time > 60 ? 1.0 : 0.2;
    if (std::string(d.id) == "echo" && history.size() < 3) w *= 0.2;
    cand.emplace_back(&d, w);
    sum += w;
  }
  if (sum <= 0) return;
  double x = rng_() * sum;
  for (const auto& c : cand) { x -= c.second; if (x <= 0) { if (Schedule(*c.first)) lastPhenomenon_ = world.time; return; } }
}

bool Director::Trigger(const std::string& id) {
  if (visible.empty()) return false;
  const PhenomenonDef* d = FindPhenomenon(id);
  return d && Happens(id, world) && Schedule(*d);
}

bool Director::Schedule(const PhenomenonDef& d) {
  const std::string phId = std::string(d.id) + "-" + std::to_string(++jobSeq_);
  auto eligibleRegions = [&](bool gradual) {
    std::vector<int> out;
    for (const RegionState& r : world.regions) {
      if (!r.lock.empty() || r.persistence == Persistence::Permanent) continue;
      const int gd = graphDist.empty() ? 3 : graphDist[static_cast<size_t>(r.index)];
      if (gd >= 0 && gd < 1) continue;
      if (gradual ? GradualEligible(r, obs) && visible[static_cast<size_t>(r.index)] && !r.content.walls.empty() : (gd < 0 || gd <= 3)) out.push_back(r.index);
    }
    return out;
  };
  lastFired_[d.id] = world.time;
  if (d.kind == PhKind::Topology) {
    const std::vector<std::string> ids = world.topology.Ids();
    if (ids.size() < 2) return false;
    TopoOp op;
    const std::string def = d.id;
    if (def == "relink") { op.kind = TopoOpKind::Swap; op.a = ids[static_cast<size_t>(rng_.Int(static_cast<int>(ids.size())))]; op.b = ids[static_cast<size_t>(rng_.Int(static_cast<int>(ids.size())))]; }
    else if (def == "reverse") { op.kind = TopoOpKind::Reverse; op.a = ids[static_cast<size_t>(rng_.Int(static_cast<int>(ids.size())))]; }
    else if (def == "straighten") { const auto links = world.topology.Links(); if (links.empty()) return false; op.kind = TopoOpKind::Straighten; op.a = links[static_cast<size_t>(rng_.Int(static_cast<int>(links.size())))].first; }
    else { // loop: the passage nearest the player leads back to itself through a short cycle
      op.kind = TopoOpKind::Cycle;
      std::vector<std::pair<double, std::string>> near;
      for (const RegionState& r : world.regions) for (const Passage& p : r.content.passages) near.emplace_back(std::hypot(p.x - obs.x, p.z - obs.z), p.id);
      std::sort(near.begin(), near.end());
      for (size_t k = 0; k < near.size() && k < 2; ++k) op.ids.push_back(near[k].second);
    }
    // never change a link the player is standing in
    for (const std::string& p : world.topology.Involved(op)) {
      const Passage* ps = world.FindPassage(p);
      if (ps && InsideFootprint(*ps, obs.x, obs.z, 0.5)) return false;
    }
    const auto changed = world.topology.Apply(op, world.time);
    if (changed.empty()) return false;
    std::vector<int> regs;
    for (const auto& c : changed) { int o = -1; world.FindPassage(c.p, &o); if (o >= 0) regs.push_back(o); }
    if (d.persistence == Persistence::Conditional)
      for (const auto& c : changed) { int o = -1; world.FindPassage(c.p, &o); if (o >= 0) { world.Region(o).persistence = Persistence::Conditional; conditional_.emplace_back(o, c.p); } }
    Emit(EventType::Topology, d.id, regs);
    graphDist = GraphDistances(LogicalGraph(world), obs.playerRegion);
    ++fired;
    return true;
  }
  std::vector<int> regions;
  if (d.kind == PhKind::Large) {
    // a block of up to 3 x 3 regions outside the player's zone; it waits until the zone is left
    std::vector<int> pool = eligibleRegions(false);
    if (pool.empty()) return false;
    const RegionState& c = world.Region(pool[static_cast<size_t>(rng_.Int(static_cast<int>(pool.size())))]);
    for (const RegionState& r : world.regions)
      if (std::abs(r.i - c.i) <= 1 && std::abs(r.j - c.j) <= 1 && r.persistence != Persistence::Permanent && zones.ZoneOf(r.index) != obs.playerZone) regions.push_back(r.index);
    if (regions.size() < 2) return false;
  } else {
    std::vector<int> pool = eligibleRegions(d.kind == PhKind::Gradual);
    // overwritable layouts are only changed by special phenomena: they are valid targets here
    if (pool.empty()) return false;
    regions.push_back(pool[static_cast<size_t>(rng_.Int(static_cast<int>(pool.size())))]);
  }
  std::string param;
  if (std::string(d.id) == "echo" || std::string(d.id) == "duplicate") {
    // copy a room the player has already been in: repeated-looking but distinct
    for (auto it = history.rbegin(); it != history.rend(); ++it)
      if (std::find(regions.begin(), regions.end(), *it) == regions.end()) { param = std::to_string(*it); break; }
    if (param.empty()) return false;
  }
  Pending p;
  p.def = &d; p.phId = phId; p.regions = regions;
  p.fireAt = world.time + (d.warns ? rng_.Range(2.0, 5.0) : 0.0);
  p.needsZoneExit = d.kind == PhKind::Large && zones.ZoneOf(obs.playerRegion) >= 0;
  p.zone = obs.playerZone;
  // a large block is already outside the player's zone; it still waits until the player has left
  // the zone they stand in now, so nothing connected to where they are changes
  if (d.warns) {
    const RegionState& t = world.Region(regions[0]);
    Emit(EventType::Warning, "light-sag", regions, t.rect.Cx(), t.rect.Cz());
    // a sound from the wrong side: mirrored about the player
    Emit(EventType::Warning, "sound", regions, 2 * obs.x - t.rect.Cx(), 2 * obs.z - t.rect.Cz());
  }
  p.param = param;
  pending_.push_back(p);
  Emit(EventType::Phenomenon, d.id, regions);
  ++fired;
  return true;
}

void Director::EnqueueRegions(const std::vector<int>& regions, const std::string& phId, const std::string& def, bool gradual) {
  for (const auto& j : jobs_) for (int r : j->regions) if (std::find(regions.begin(), regions.end(), r) != regions.end()) return; // already queued
  std::unique_ptr<Job> j(new Job());
  j->id = phId; j->regions = regions; j->phId = phId; j->def = def; j->gradual = gradual;
  jobs_.push_back(std::move(j));
}

void Director::RunJobs(double dt) {
  (void)dt;
  // one job generates at a time; a generated job waits until it can commit unseen
  Job* active = nullptr;
  for (auto& j : jobs_) if (j->state == Job::State::Generating && !j->dead) { active = j.get(); break; }
  if (!active && world.time >= nextJobAt_)
    for (auto& j : jobs_)
      if (j->state == Job::State::Queued) {
        // build recipes from all intents due on each region (overlaps combine here)
        bool ok = true;
        for (int r : j->regions) if (!world.Region(r).lock.empty() || world.Region(r).hasMotion) ok = false;
        if (!ok) continue;
        for (int r : j->regions) {
          RegionState& reg = world.Region(r);
          Rng rr(Hash(seed_, static_cast<uint32_t>(r), reg.version + 101));
          std::vector<Intent> intents = reg.pending;
          Persistence pers;
          std::vector<std::string> tags;
          Recipe rc = ComposeIntents(reg, intents, rr, pers, tags, LevelOf(world));
          for (const Intent& in : intents)
            if (!in.param.empty() && (in.def == "echo" || in.def == "duplicate")) {
              const int src = std::atoi(in.param.c_str());
              rc.hasSource = true; rc.source = world.Region(src).content; rc.sourceRect = world.Region(src).rect;
              // the copy's passage gets a new identity (same look, another place in the topology)
              rc.passage = "none";
              const std::string& like = world.Region(src).archetype;
              if (!reg.home.empty() && reg.home != "service" && like != "service") rc.archetype = like;
            }
          if (j->def == "drift") rc.mods.push_back("keep-interior");
          KeepVariationsRare(r, rc, pers, rr);
          j->recipes[r] = rc;
          j->persistence[r] = pers;
          j->tags[r] = tags;
          j->versions[r] = reg.version;
          reg.lock = j->id;
        }
        // the 8-neighbourhood outside the job is what generation fits the new lines against
        for (int r : j->regions) {
          const RegionState& reg = world.Region(r);
          for (int dj = -1; dj <= 1; ++dj)
            for (int di = -1; di <= 1; ++di) {
              const int ni = reg.i + di, nj = reg.j + dj;
              if (ni < 0 || nj < 0 || ni >= world.grid.cols || nj >= world.grid.rows) continue;
              const int n = ni + nj * world.grid.cols;
              if (j->versions.count(n) == 0) j->neighbours[n] = world.Region(n).version;
            }
        }
        j->gen.reset(new Generation(world, j->recipes, Hash(seed_, static_cast<uint32_t>(jobSeq_), static_cast<uint32_t>(world.time * 10)), false));
        j->state = Job::State::Generating;
        nextJobAt_ = world.time + LevelOf(world).restBetweenJobs;
        active = j.get();
        break;
      }
  if (active) {
    for (int s = 0; s < cfg_.stepsPerUpdate; ++s)
      if (active->gen->Step()) {
        if (!active->gen->Ok()) { Abort(*active, "generation failed"); active = nullptr; }
        else {
          active->state = Job::State::Ready; active->readyAt = world.time;
          if (active->gradual && !StartMotion(*active)) { Abort(*active, "no wall can drift"); active = nullptr; }
        }
        break;
      }
  }
  for (size_t k = 0; k < jobs_.size();) {
    Job& j = *jobs_[k];
    if (j.dead) { jobs_.erase(jobs_.begin() + static_cast<long>(k)); continue; }
    if (j.state == Job::State::Ready || j.state == Job::State::Generating) {
      bool stale = false;
      for (const auto& nv : j.neighbours) if (world.Region(nv.first).version != nv.second) { stale = true; break; }
      if (stale) {
        // committing would join new boundary lines to walls that no longer exist
        if (active == &j) active = nullptr;
        Abort(j, "neighbour changed");
        jobs_.erase(jobs_.begin() + static_cast<long>(k));
        continue;
      }
    }
    if (j.state == Job::State::Ready) {
      if (CanCommit(j)) { Commit(j); jobs_.erase(jobs_.begin() + static_cast<long>(k)); continue; }
      if (world.time - j.readyAt > cfg_.jobTimeout) { Abort(j, "timeout"); jobs_.erase(jobs_.begin() + static_cast<long>(k)); continue; }
    }
    ++k;
  }
}

bool Director::Varied(const RegionState& r) const {
  return LevelOf(world).layout == Layout::Bays ? r.archetype != r.home : FeelOf(r.archetype, r.content) != Feel::Rooms;
}

void Director::KeepVariationsRare(int region, Recipe& rc, Persistence& persistence, Rng& r) const {
  if (rc.Has("keep-interior")) return;
  if (LevelOf(world).layout == Layout::Bays) {
    const std::string& home = world.Region(region).home;
    if (rc.archetype == home) return;
    // counted as varied: what is now, and what a job is about to make of it (a job may still be dropped)
    int varied = 0;
    for (const RegionState& o : world.regions) {
      bool v = o.index != region && o.archetype != o.home;
      for (const auto& q : jobs_) {
        const auto it = q->recipes.find(o.index);
        if (it != q->recipes.end() && o.index != region && it->second.archetype != o.home) v = true;
      }
      varied += v;
    }
    if (varied >= cfg_.maxVaried) {
      rc.archetype = home;
      rc.mods.erase(std::remove(rc.mods.begin(), rc.mods.end(), std::string("empty")), rc.mods.end());
      rc.hasSource = false;
      persistence = Persistence::Ordinary;
    } else if (persistence == Persistence::Permanent) persistence = Persistence::Overwritable; // goes back in time
    return;
  }
  const Feel f = FeelOf(rc.archetype, rc.source);
  if (f == Feel::Rooms) return;
  int same = 0, permanent = 0;
  for (const RegionState& o : world.regions) {
    if (o.index == region) continue;
    Feel g = FeelOf(o.archetype, o.content);
    // a region that is being rebuilt counts as what it will be (this job's own later regions follow)
    for (const auto& q : jobs_) {
      const auto it = q->recipes.find(o.index);
      if (it != q->recipes.end() && !it->second.Has("keep-interior")) g = FeelOf(it->second.archetype, it->second.source);
    }
    same += g == f;
    permanent += o.persistence == Persistence::Permanent && o.index != world.seam.region; // the way out's room is not one of them
  }
  if (same >= (f == Feel::Hall ? cfg_.maxHalls : cfg_.maxPillarZones)) {
    rc.archetype = r() < 0.55 ? "office" : "dense";
    rc.hasSource = false;
    persistence = Persistence::Ordinary;
  } else if (persistence == Persistence::Permanent && permanent >= cfg_.maxPermanent) {
    persistence = Persistence::Overwritable;
  }
}

bool Director::CanCommit(const Job& j) const {
  for (int r : j.regions) {
    const RegionState& reg = world.Region(r);
    if (reg.version != j.versions.at(r)) return false; // changed under us (should not happen while locked)
    if (j.gradual) {
      if (reg.hasMotion && reg.motion.progress < 1) return false;
      if (!GradualEligible(reg, obs, j.id)) return false;
      if (reg.hasMotion && PointGap(reg.motion.band, obs.x, obs.z) < 0.6) return false;
    }
    else if (!InstantEligible(reg, obs, j.id)) return false;
  }
  // neighbours outside the job were the fixed obstacles of generation: RunJobs aborts a job whose
  // neighbourhood changed before it reaches this point
  for (const auto& nv : j.neighbours) if (world.Region(nv.first).version != nv.second) return false;
  return true;
}

void Director::Commit(Job& j) {
  std::map<int, RegionContent> contents;
  if (j.hasFinal) contents[j.regions[0]] = j.final_;
  else contents = j.gen->Result().contents;
  world.ApplyAll(contents);
  for (int r : j.regions) {
    RegionState& reg = world.Region(r);
    reg.lock.clear();
    reg.pending.clear();
    if (!j.hasFinal) reg.archetype = j.recipes[r].archetype;
    reg.persistence = j.persistence[r];
    reg.tags = j.tags[r];
    reg.occlusions = 0;
    reg.travelSinceSeen = 0;
    if (reg.hasMotion) { reg.hasMotion = false; Emit(EventType::MotionEnd, j.def, {r}); }
  }
  ++commits;
  lastCommitGradual = j.gradual;
  Emit(EventType::Commit, j.def, j.regions);
  graphDist = GraphDistances(LogicalGraph(world), obs.playerRegion);
  if (onCommit) onCommit(j.regions);
}

void Director::Abort(Job& j, const char* why) {
  for (int r : j.regions) {
    RegionState& reg = world.Region(r);
    if (reg.lock == j.id) reg.lock.clear();
    reg.hasMotion = false;
    reg.pending.clear();
  }
  ++aborts;
  Emit(EventType::Abort, why, j.regions);
  j.dead = true;
}

bool Director::StartMotion(Job& j) {
  // A gradual change is exactly what the player can watch: one free-standing interior wall slides
  // 0.6 m. The end state is validated before it starts; the commit then applies only that wall,
  // so nothing pops when it lands.
  RegionState& reg = world.Region(j.regions[0]);
  if (reg.hasMotion) return false;
  const std::vector<Solid> all = world.Solids();
  for (size_t k = reg.content.walls.size(); k-- > 0;) {
    const Wall& w = reg.content.walls[k];
    const bool line = (w.x0 == w.x1 && std::abs(w.x0 - reg.rect.x0) < kEps) || (w.z0 == w.z1 && std::abs(w.z0 - reg.rect.z0) < kEps);
    if (line) continue;
    for (double sgn : {1.0, -1.0}) {
      RegionContent c = reg.content;
      Wall& m = c.walls[k];
      const double dx = w.Horizontal() ? 0 : 0.6 * sgn, dz = w.Horizontal() ? 0.6 * sgn : 0;
      m.x0 += dx; m.x1 += dx; m.z0 += dz; m.z1 += dz;
      std::vector<Solid> fresh{WallSolid(m, reg.index)};
      std::vector<Solid> others;
      for (const Solid& s : all) if (!(s.owner == reg.index && s.kind == SolidKind::Wall && s.x0 == w.x0 && s.z0 == w.z0 && s.x1 == w.x1 && s.z1 == w.z1)) others.push_back(s);
      if (!FindDefects(fresh, others, [&](int o) -> const Rect* { return o == reg.index ? &reg.rect : nullptr; }, true).empty()) continue;
      // the swept band must be free of anything else, and must not seal anything
      const Rect band = Union(RectOf(WallSolid(w, 0)), RectOf(fresh[0]));
      bool clear = true;
      for (const Solid& s : others) if (Overlaps(RectOf(s), band)) { clear = false; break; }
      for (const Hole& h : c.holes) if (Overlaps(h.r, Grow(band, 0.5))) clear = false;
      if (!clear) continue;
      OccGrid occ = world.occ;
      std::map<int, RegionContent> ov{{reg.index, c}};
      occ.Refresh(Grow(band, 0.3), world.Solids(&ov));
      bool sealed = false;
      for (double a : SealedPockets(occ, Grow(band, 0.3))) if (a > 1.0) sealed = true;
      if (sealed) continue;
      // troffers that the moved wall would now cross go dark-free: drop them
      c.fixtures.erase(std::remove_if(c.fixtures.begin(), c.fixtures.end(), [&](const Fixture& f) { return Overlaps(Rect{f.x - 0.7, f.z - 0.7, f.x + 0.7, f.z + 0.7}, RectOf(fresh[0])); }), c.fixtures.end());
      j.final_ = c;
      j.hasFinal = true;
      Motion mo;
      mo.wall = static_cast<int>(k); mo.slide = true; mo.dx = dx; mo.dz = dz;
      mo.start = world.time; mo.duration = 8; mo.progress = 0;
      mo.band = band;
      reg.motion = mo;
      reg.hasMotion = true;
      Emit(EventType::MotionStart, j.def, {reg.index});
      return true;
    }
  }
  return false;
}

void Director::UpdateMotion(double dt) {
  for (RegionState& r : world.regions) {
    if (!r.hasMotion) continue;
    // the wall never moves onto the player: it holds while they are near its path
    if (PointGap(r.motion.band, obs.x, obs.z) < 1.0) { r.motion.start += dt; continue; }
    const double p = std::min(1.0, std::max(0.0, (world.time - r.motion.start) / r.motion.duration));
    r.motion.progress = p * p * (3 - 2 * p); // ease
  }
}

void Director::CheckConditional() {
  // a conditional layout lasts while the link it depends on exists
  for (size_t k = 0; k < conditional_.size();) {
    const auto& c = conditional_[k];
    if (!world.topology.Has(c.second) || world.topology.Next(c.second) == c.second) {
      RegionState& r = world.Region(c.first);
      if (r.persistence == Persistence::Conditional) r.persistence = Persistence::Ordinary;
      conditional_.erase(conditional_.begin() + static_cast<long>(k));
    } else ++k;
  }
}

bool Director::ZoneLeft(const std::vector<int>& regions, double x, double z) const {
  for (int r : regions) if (world.Region(r).bounds.Contains(x, z, 1.0)) return false;
  return true;
}

bool Director::CrossSeams(double ax, double az, Pose& b, std::string* from, std::string* to) {
  for (const RegionState& r : world.regions)
    for (const Passage& p : r.content.passages) {
      const int dir = SeamCrossing(p, ax, az, b.x, b.z);
      if (!dir) continue;
      const std::string& dest = world.topology.Through(p.id, dir);
      if (dest == p.id) return false;
      const Passage* q = world.FindPassage(dest);
      if (!q) return false;
      b = Carry(p, *q, b);
      if (from) *from = p.id;
      if (to) *to = dest;
      Emit(EventType::Teleport, p.id + ">" + dest, {});
      return true;
    }
  return false;
}

std::string Director::DebugLine() const {
  char buf[160];
  std::snprintf(buf, sizeof buf, "t=%.1f region=%d zone=%d jobs=%d pending=%zu commits=%d aborts=%d fired=%d topo=v%u",
                world.time, obs.playerRegion, obs.playerZone, QueuedJobs(), pending_.size(), commits, aborts, fired, world.topology.version);
  return buf;
}

// ------------------------------------------------------------------ streaming
std::vector<Residency> ComputeResidency(const World& w, int playerRegion, double x, double z, const std::vector<uint8_t>& visible, const std::vector<int>& graphDist) {
  std::vector<Residency> out(w.regions.size(), Residency::Dormant);
  for (const RegionState& r : w.regions) {
    const size_t k = static_cast<size_t>(r.index);
    const int gd = k < graphDist.size() ? graphDist[k] : -1;
    if (r.index == playerRegion) out[k] = Residency::Active;
    else if (k < visible.size() && visible[k]) out[k] = Residency::Visible;
    else if ((gd >= 0 && gd <= 2) || PointGap(r.bounds, x, z) < 30) out[k] = Residency::Preload;
  }
  return out;
}

} // namespace yr
