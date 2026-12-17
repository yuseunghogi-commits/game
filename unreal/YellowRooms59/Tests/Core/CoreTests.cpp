// Tests for the engine-independent spatial core (no Unreal needed). Build: see CMakeLists.txt.
// These are logic tests. They do not replace running the game in the editor (see Docs/STATUS.md).
#include "Core/YRDirector.h"
#include "Core/YRLighting.h"
#include "Core/YRPassage.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <set>

using namespace yr;

static constexpr double kPi = 3.14159265358979323846;
static int gFails = 0, gChecks = 0;
#define CHECK(cond, ...) do { ++gChecks; if (!(cond)) { ++gFails; std::printf("    FAIL %s:%d: %s  ", __FILE__, __LINE__, #cond); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

struct TestCase { const char* name; std::function<void()> fn; };
static std::vector<TestCase>& Tests() { static std::vector<TestCase> t; return t; }
struct Reg { Reg(const char* n, std::function<void()> f) { Tests().push_back({n, f}); } };
#define TEST(name) static void name(); static Reg reg_##name(#name, name); static void name()

static const World& Base(StartInfo* s = nullptr) {
  static World w;
  static StartInfo st;
  static bool built = false;
  if (!built) { built = BuildStartingWorld(w, 20190513, st); }
  if (s) *s = st;
  return w;
}

static size_t CountDefects(const World& w) {
  const std::vector<Solid> all = w.Solids();
  return FindDefects(all, {}, [&](int o) -> const Rect* { return o >= 0 ? &w.Region(o).rect : nullptr; }).size();
}
static double WorstPocket(const World& w) {
  double worst = 0;
  for (double a : SealedPockets(w.occ, Rect{-kHalf, -kHalf, kHalf, kHalf})) worst = std::max(worst, a);
  return worst;
}
/** Is a disc of radius rad free? Sampled finer than the thinnest solid (0.15 m). */
static bool Free(const World& w, double x, double z, double rad = 0.25) {
  const int n = static_cast<int>(std::ceil(rad / 0.07));
  for (int i = -n; i <= n; ++i) for (int j = -n; j <= n; ++j) {
    const double dx = rad * i / n, dz = rad * j / n;
    if (dx * dx + dz * dz <= rad * rad + 1e-9 && w.occ.SolidAt(x + dx, z + dz)) return false;
  }
  return true;
}

// ------------------------------------------------------------------ generation
TEST(determinism_fixed_seed) {
  World a, b, c;
  StartInfo sa, sb, sc;
  CHECK(BuildStartingWorld(a, 7, sa) && BuildStartingWorld(b, 7, sb) && BuildStartingWorld(c, 8, sc), "build");
  CHECK(a.Digest() == b.Digest(), "same seed, same world");
  CHECK(a.Digest() != c.Digest(), "different seed, different world");
  CHECK(a.Serialize() == b.Serialize(), "byte-identical serialisation");
}

TEST(stepped_generation_matches_run) {
  const World& w = Base();
  std::map<int, Recipe> rec;
  Rng r(5);
  for (int idx : {10, 11, 18}) { Recipe rc; rc.archetype = "office"; rc.params = SharedParams(r); rec[idx] = rc; }
  Generation g1(w, rec, 99), g2(w, rec, 99);
  CHECK(g1.Run(), "run");
  int steps = 0;
  while (!g2.Step()) ++steps;
  CHECK(steps > 3, "work is split into slices (%d)", steps);
  CHECK(g2.Ok(), "stepped ok");
  World x = w, y = w;
  x.ApplyAll(g1.Result().contents);
  y.ApplyAll(g2.Result().contents);
  CHECK(x.Digest() == y.Digest(), "same result");
}

TEST(starting_layout_is_valid) {
  StartInfo s;
  const World& w = Base(&s);
  const size_t d = CountDefects(w);
  CHECK(d == 0, "joint/clearance defects: %zu", d);
  CHECK(WorstPocket(w) <= 1.0, "sealed pocket %.2f m2", WorstPocket(w));
  CHECK(Free(w, s.x, s.z), "start position is free");
  std::set<std::string> arch;
  size_t walls = 0, fixtures = 0, pillars = 0, archWalls = 0, holes = 0;
  for (const RegionState& r : w.regions) {
    arch.insert(r.archetype);
    walls += r.content.walls.size(); fixtures += r.content.fixtures.size(); pillars += r.content.pillars.size();
    archWalls += r.content.archWalls.size(); holes += r.content.holes.size();
  }
  std::printf("    archetypes=%zu walls=%zu fixtures=%zu pillars=%zu archWalls=%zu holes=%zu passages=%zu\n", arch.size(), walls, fixtures, pillars, archWalls, holes, w.PassageIds().size());
  CHECK(arch.size() >= 6, "varied archetypes");
  CHECK(archWalls >= 1 && pillars >= 10, "arcade and pillar variations present");
  CHECK(w.PassageIds().size() >= 6, "passages seeded");
  int dark = 0;
  for (int b : w.blackout) for (const Fixture& f : w.Region(b).content.fixtures) dark += f.off ? 0 : 1;
  CHECK(!w.blackout.empty() && dark == 0, "unlit section has no lit troffers");
  // the free space is one connected interior: the largest component holds nearly all free cells
  CHECK(SealedPockets(w.occ, Rect{-kHalf, -kHalf, kHalf, kHalf}).size() < 40, "few tiny pockets");
}

TEST(collision_matches_solids) {
  const World& w = Base();
  std::vector<Rect> br;
  for (const Solid& s : w.Solids()) BlockRects(s, br);
  int miss = 0;
  for (const Rect& r : br) if (!w.occ.SolidAt(r.Cx(), r.Cz())) ++miss;
  CHECK(miss == 0, "solid centres not blocked: %d", miss);
  // arch openings are passable
  int open = 0, total = 0;
  for (const RegionState& r : w.regions)
    for (const ArchWall& a : r.content.archWalls)
      for (const Arch& ar : a.arches) { ++total; const double x = a.alongX ? ar.c : a.at, z = a.alongX ? a.at : ar.c; if (!w.occ.SolidAt(x, z)) ++open; }
  CHECK(open == total, "arch openings passable %d/%d", open, total);
}

TEST(every_archetype_generates_valid) {
  const World& w = Base();
  for (const char* a : {"office", "dense", "hall", "islands", "hypostyle", "colonnade", "arcade", "arcade2", "nave"}) {
    std::map<int, Recipe> rec;
    Rng r(3);
    for (int idx : {12, 13, 20, 21}) { Recipe rc; rc.archetype = a; rc.params = SharedParams(r); rec[idx] = rc; }
    Generation g(w, rec, 1234);
    const bool ok = g.Run();
    CHECK(ok, "archetype %s generated (%s)", a, g.LastFailure().c_str());
    if (!ok) continue;
    const GenResult& res = g.Result();
    World x = w;
    x.ApplyAll(res.contents);
    CHECK(CountDefects(x) == 0, "archetype %s valid", a);
    CHECK(WorstPocket(x) <= 1.0, "archetype %s no sealed pocket", a);
  }
}

// ------------------------------------------------------------------ passages and topology
TEST(passage_frames_and_identical_interiors) {
  const World& w = Base();
  const auto ids = w.PassageIds();
  for (const std::string& id : ids) {
    const Passage* p = w.FindPassage(id);
    double x, z, u, v;
    ToWorld(*p, 1.3, -0.4, x, z);
    ToLocal(*p, x, z, u, v);
    CHECK(std::abs(u - 1.3) < 1e-9 && std::abs(v + 0.4) < 1e-9, "frame round trip");
  }
  // walls visible from lane B are the same in every passage's local frame
  const auto a = LocalWalls(false, false), b = LocalWalls(true, true);
  for (int k = 0; k < 6; ++k) CHECK(std::memcmp(&a[static_cast<size_t>(k)], &b[static_cast<size_t>(k)], sizeof(Wall)) == 0, "wall %d identical", k);
}

TEST(topology_operations_keep_a_permutation) {
  Topology t;
  std::vector<std::string> ids = {"a", "b", "c", "d", "e", "f"};
  t.Sync(ids);
  Rng r(42);
  for (int k = 0; k < 2000; ++k) {
    TopoOp op;
    op.kind = static_cast<TopoOpKind>(r.Int(5));
    op.a = ids[static_cast<size_t>(r.Int(6))]; op.b = ids[static_cast<size_t>(r.Int(6))];
    op.ids = {ids[static_cast<size_t>(r.Int(6))], ids[static_cast<size_t>(r.Int(6))], ids[static_cast<size_t>(r.Int(6))]};
    op.seed = static_cast<uint32_t>(k);
    const auto inv = t.Involved(op);
    const auto changed = t.Apply(op, k);
    for (const auto& c : changed) CHECK(std::find(inv.begin(), inv.end(), c.p) != inv.end(), "change %s was announced as involved", c.p.c_str());
    if (!t.Valid()) { CHECK(false, "valid after op %d", k); break; }
    if (k % 300 == 299) { ids.erase(ids.begin()); ids.push_back("n" + std::to_string(k)); t.Sync(ids); CHECK(t.Valid(), "valid after sync"); }
  }
  Topology u;
  CHECK(u.Deserialize(t.Serialize()) && u.Serialize() == t.Serialize(), "round trip");
}

TEST(seam_crossing_carries_pose) {
  World w = Base();
  Director d(w, 1);
  const auto links = w.topology.Links();
  CHECK(!links.empty(), "there are non-Euclidean links");
  if (links.empty()) return;
  const Passage* p = w.FindPassage(links[0].first);
  const Passage* q = w.FindPassage(links[0].second);
  double ax, az, bx, bz;
  ToWorld(*p, kSeam - 0.1, 0.0, ax, az);
  ToWorld(*p, kSeam + 0.1, 0.0, bx, bz);
  Pose b{bx, bz, 0.3};
  std::string from, to;
  CHECK(d.CrossSeams(ax, az, b, &from, &to), "crossed");
  CHECK(to == q->id, "arrived in sigma(p)");
  double u, v;
  ToLocal(*q, b.x, b.z, u, v);
  CHECK(std::abs(u - (kSeam + 0.1)) < 1e-6 && std::abs(v) < 1e-6, "same local position");
  CHECK(Free(w, b.x, b.z), "landed in free space");
  // stepping back goes to sigma^-1(q) == p
  double cx, cz;
  ToWorld(*q, kSeam - 0.1, 0.0, cx, cz);
  Pose back{cx, cz, 0};
  CHECK(d.CrossSeams(b.x, b.z, back, &from, &to) && to == p->id, "the way back returns");
}

// ------------------------------------------------------------------ observation and eligibility
TEST(rotation_alone_never_qualifies) {
  World w = Base();
  StartInfo s;
  Base(&s);
  DirectorConfig cfg;
  cfg.phenomena = false;
  Director d(w, 2, cfg);
  int commits = 0;
  d.onCommit = [&](const std::vector<int>&) { ++commits; };
  for (int k = 0; k < 6000; ++k) { // 10 minutes of looking around on the spot
    Camera2D cam{s.x, s.z, k * 0.013, 1.6};
    d.Update(0.1, cam, false);
  }
  int occl = 0;
  for (const RegionState& r : w.regions) occl += r.occlusions;
  CHECK(occl == 0, "turning does not count as occlusion (%d)", occl);
  CHECK(commits == 0, "no ordinary reconstruction from turning alone (%d)", commits);
}

TEST(occlusion_is_counted_when_view_is_blocked) {
  World w = Base();
  DirectorConfig cfg; cfg.phenomena = false; cfg.ordinary = false;
  Director d(w, 2, cfg);
  // find a wall; look along it from one side then step behind its end
  StartInfo s; Base(&s);
  Camera2D cam{s.x, s.z, 0, 1.6};
  d.Update(0.1, cam, true);
  std::vector<uint8_t> before = d.visible;
  int seen = 0;
  for (uint8_t v : before) seen += v;
  CHECK(seen >= 2, "the opening view sees several regions (%d)", seen);
  // walk sideways along the near wall until something disappears
  int occl = 0;
  for (int k = 0; k < 60 && occl == 0; ++k) {
    cam.x -= 0.1;
    if (!Free(w, cam.x, cam.z)) break;
    d.Update(0.1, cam, true);
    occl = 0;
    for (const RegionState& r : w.regions) occl += r.occlusions;
  }
  std::printf("    occlusions after a sidestep: %d\n", occl);
  CHECK(occl > 0, "moving behind a wall hides regions inside the field of view");
}

TEST(eligibility_rules) {
  World w = Base();
  RegionState r = w.Region(10);
  ObserverState o;
  std::vector<uint8_t> vis(w.regions.size(), 0);
  o.visible = &vis; o.t = 100; o.x = 40; o.z = 40;
  r.lastSeen = 99.5;
  CHECK(!InstantEligible(r, o), "hidden too briefly");
  r.lastSeen = 90;
  CHECK(InstantEligible(r, o), "hidden long enough");
  vis[10] = 1;
  CHECK(!InstantEligible(r, o), "never while visible");
  vis[10] = 0;
  r.lock = "job";
  CHECK(!InstantEligible(r, o) && InstantEligible(r, o, "job"), "locks");
  r.lock.clear();
  r.persistence = Persistence::Permanent;
  CHECK(!InstantEligible(r, o) && !GradualEligible(r, o), "permanent never changes");
  r.persistence = Persistence::Ordinary;
  o.x = r.rect.Cx(); o.z = r.rect.Cz(); o.playerRegion = r.index;
  CHECK(!InstantEligible(r, o) && !GradualEligible(r, o), "never where the player stands");
  r.seenEver = true; r.occlusions = 0; r.travelSinceSeen = 0;
  o.x = 40; o.z = 40; o.playerRegion = -1; o.moving = true;
  CHECK(OrdinaryChance(r, o, 0.5) == 0, "needs occlusion or travel");
  r.occlusions = 1;
  CHECK(OrdinaryChance(r, o, 0.5) > 0, "occluded qualifies");
  r.persistence = Persistence::Overwritable;
  CHECK(OrdinaryChance(r, o, 0.5) == 0, "overwritable is not ordinary");
}

TEST(overlapping_phenomena_combine) {
  const World& w = Base();
  Rng r(1);
  Persistence p;
  std::vector<std::string> tags;
  Intent a; a.def = "elongate"; a.persistence = Persistence::Overwritable;
  Intent b; b.def = "colonnade"; b.persistence = Persistence::Overwritable;
  Recipe rc = ComposeIntents(w.Region(5), {a, b}, r, p, tags);
  CHECK(rc.archetype == "nave" && tags.size() == 2, "elongate + colonnade -> nave (%s)", rc.archetype.c_str());
  a.def = "hollow"; b.def = "subdivide";
  rc = ComposeIntents(w.Region(5), {a, b}, r, p, tags);
  CHECK(rc.archetype == "islands", "hollow + subdivide -> islands");
  Intent c; c.def = "arcade"; c.persistence = Persistence::Permanent;
  rc = ComposeIntents(w.Region(5), {a, c}, r, p, tags);
  CHECK(p == Persistence::Permanent, "strongest persistence wins");
  Intent d1; d1.def = "dim"; d1.persistence = Persistence::Transient;
  rc = ComposeIntents(w.Region(5), {d1}, r, p, tags);
  CHECK(rc.Has("keep-interior") && rc.Has("dim"), "light-only keeps the interior");
}

// ------------------------------------------------------------------ simulated exploration
struct Walker {
  World& w; Director& d; Rng r; double x, z, yaw;
  int teleports = 0, blockedSteps = 0;
  Walker(World& ww, Director& dd, uint32_t seed, StartInfo s) : w(ww), d(dd), r(seed), x(s.x), z(s.z), yaw(s.yaw) {}
  void Step(double dt) {
    if (r() < 0.02) yaw += r.Range(-1.6, 1.6);
    const double sp = 1.4 * dt;
    double nx = x - std::sin(yaw) * sp, nz = z - std::cos(yaw) * sp;
    if (!Free(w, nx, nz)) { yaw += r.Range(1.0, 2.6); ++blockedSteps; nx = x; nz = z; }
    Pose b{nx, nz, yaw};
    if (d.CrossSeams(x, z, b)) ++teleports;
    x = b.x; z = b.z; yaw = b.yaw;
  }
};

TEST(long_exploration_stays_coherent) {
  World w = Base();
  StartInfo s; Base(&s);
  Director d(w, 77);
  Walker p(w, d, 9, s);
  int visibleCommits = 0, zoneCommits = 0, commitBatches = 0, nearCommits = 0;
  size_t worstDefects = 0;
  double worstPocket = 0;
  d.onCommit = [&](const std::vector<int>& regs) {
    ++commitBatches;
    for (int r : regs) {
      // a gradual change lands in view by design, exactly where its motion ended (no pop)
      if (d.visible[static_cast<size_t>(r)] && !d.lastCommitGradual) ++visibleCommits;
      if (d.zones.ZoneOf(r) == d.obs.playerZone) { ++zoneCommits; std::printf("    zone commit: region %d gradual=%d player region %d\n", r, d.lastCommitGradual, d.obs.playerRegion); }
      if (PointGap(w.Region(r).bounds, p.x, p.z) < kMinDist - 1e-6 && d.visible[static_cast<size_t>(r)]) ++nearCommits;
    }
    const size_t nd = CountDefects(w);
    if (nd > worstDefects && std::getenv("YR_DEBUG_DEFECT")) {
      const std::vector<Solid> all = w.Solids();
      for (const Defect& df : FindDefects(all, {}, [&](int o) -> const Rect* { return o >= 0 ? &w.Region(o).rect : nullptr; })) {
        const Solid& sa = all[static_cast<size_t>(df.a)];
        std::printf("    DEFECT t=%.2f %s: a owner %d kind %d (%.3f,%.3f)-(%.3f,%.3f)", w.time, df.reason, sa.owner, int(sa.kind), sa.x0, sa.z0, sa.x1, sa.z1);
        if (df.b >= 0) { const Solid& sb = all[static_cast<size_t>(df.b)]; std::printf(" | b owner %d kind %d (%.3f,%.3f)-(%.3f,%.3f)", sb.owner, int(sb.kind), sb.x0, sb.z0, sb.x1, sb.z1); }
        std::printf("  committed:");
        for (int q : regs) std::printf(" %d(%s)", q, w.Region(q).archetype.c_str());
        std::printf(" gradual=%d\n", d.lastCommitGradual);
      }
    }
    worstDefects = std::max(worstDefects, nd);
    worstPocket = std::max(worstPocket, WorstPocket(w));
  };
  int stuck = 0;
  const auto t0 = std::chrono::steady_clock::now();
  const int frames = 60 * 60 * 20; // 20 simulated minutes at 60 Hz
  for (int f = 0; f < frames; ++f) {
    p.Step(1.0 / 60);
    if (!Free(w, p.x, p.z, 0.1)) {
      if (stuck++ == 0 && std::getenv("YR_DEBUG_STUCK")) {
        std::printf("    first stuck at t=%.2f (%.2f, %.2f) region %d\n", w.time, p.x, p.z, RegionIndexAt(p.x, p.z));
        for (auto it = d.events.rbegin(); it != d.events.rend() && it - d.events.rbegin() < 6; ++it)
          std::printf("      %.2f %s %s regions=%zu first=%d\n", it->t, EventName(it->type), it->what.c_str(), it->regions.size(), it->regions.empty() ? -1 : it->regions[0]);
      }
    }
    d.Update(1.0 / 60, Camera2D{p.x, p.z, p.yaw, 1.6}, true);
  }
  const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
  std::printf("    20 min: commits=%d aborts=%d phenomena=%d teleports=%d blocked=%d stuckFrames=%d  cpu %.0f ms (%.3f ms/frame)\n",
              d.commits, d.aborts, d.fired, p.teleports, p.blockedSteps, stuck, ms, ms / frames);
  std::printf("    %s\n", d.DebugLine().c_str());
  CHECK(d.commits > 5, "the world reconstructs while exploring (%d)", d.commits);
  CHECK(visibleCommits == 0, "nothing committed in view (%d)", visibleCommits);
  CHECK(zoneCommits == 0, "nothing committed in the player's zone (%d)", zoneCommits);
  CHECK(worstDefects == 0, "geometry stays valid after every commit (%zu)", worstDefects);
  CHECK(worstPocket <= 1.0, "no sealed pockets (%.2f)", worstPocket);
  CHECK(stuck == 0, "the player is never inside a solid (%d frames)", stuck);
  CHECK(w.topology.Valid(), "topology valid");
}

TEST(transient_reverts_after_zone_exit_and_large_waits) {
  World w = Base();
  StartInfo s; Base(&s);
  DirectorConfig cfg; cfg.phenomena = false; cfg.ordinary = false;
  Director d(w, 5, cfg);
  d.Update(0.1, Camera2D{s.x, s.z, s.yaw, 1.6}, false);
  // mark the player's zone transient
  const Zone* z = d.zones.Get(d.obs.playerZone);
  CHECK(z != nullptr, "player zone");
  if (!z) return;
  const std::vector<int> zoneRegions = z->regions;
  for (int r : zoneRegions) w.Region(r).persistence = Persistence::Transient;
  std::map<int, uint32_t> v0;
  for (int r : zoneRegions) v0[r] = w.Region(r).version;
  // schedule a large restructure: it must wait for the player to leave their zone
  d.world.time = 100;
  const bool sched = d.Trigger("restructure");
  CHECK(sched, "restructure scheduled");
  const int c0 = d.commits;
  for (int k = 0; k < 300; ++k) d.Update(0.1, Camera2D{s.x, s.z, s.yaw + k * 0.01, 1.6}, false);
  CHECK(d.commits == c0, "large change waits while the player stays (%d)", d.commits - c0);
  // teleport the player far away (as a passage would) and look at a wall
  double fx = -40, fz = -40;
  for (double a = -45; a < 45 && !Free(w, fx, fz); a += 0.5) { fx = a; fz = -44; }
  for (int k = 0; k < 900; ++k) d.Update(0.1, Camera2D{fx, fz, 3.14159, 1.6}, k % 2 == 0);
  bool reverted = true;
  for (int r : zoneRegions) if (w.Region(r).version == v0[r]) reverted = false;
  CHECK(reverted, "transient layout rebuilt after leaving its zone");
  for (int r : zoneRegions) CHECK(w.Region(r).persistence != Persistence::Transient, "no longer transient");
  CHECK(d.commits > c0 + 1, "large restructure committed after the exit (%d)", d.commits - c0);
}

TEST(conditional_persistence_follows_its_link) {
  World w = Base();
  StartInfo s; Base(&s);
  DirectorConfig cfg; cfg.phenomena = false; cfg.ordinary = false;
  Director d(w, 6, cfg);
  d.Update(0.1, Camera2D{s.x, s.z, s.yaw, 1.6}, false);
  CHECK(d.Trigger("loop"), "loop applied");
  int cond = -1;
  for (const RegionState& r : w.regions) if (r.persistence == Persistence::Conditional) cond = r.index;
  CHECK(cond >= 0, "a region became conditional");
  if (cond < 0) return;
  const std::string pid = w.Region(cond).content.passages[0].id;
  TopoOp op; op.kind = TopoOpKind::Straighten; op.a = pid;
  w.topology.Apply(op);
  d.Update(0.2, Camera2D{s.x, s.z, s.yaw, 1.6}, false);
  CHECK(w.Region(cond).persistence == Persistence::Ordinary, "condition gone -> ordinary");
}

TEST(save_and_reload) {
  World w = Base();
  StartInfo s; Base(&s);
  Director d(w, 11);
  Walker p(w, d, 3, s);
  for (int f = 0; f < 60 * 120; ++f) { p.Step(1.0 / 60); d.Update(1.0 / 60, Camera2D{p.x, p.z, p.yaw, 1.6}, true); }
  CHECK(CountDefects(w) == 0, "world valid before saving (%zu)", CountDefects(w));
  const std::string blob = w.Serialize();
  World r;
  CHECK(r.Deserialize(blob), "parse");
  CHECK(r.Digest() == w.Digest(), "same layout and topology after reload");
  CHECK(r.Serialize() == blob, "stable");
  CHECK(CountDefects(r) == 0, "reloaded world valid (%zu)", CountDefects(r));
  CHECK(WorstPocket(r) <= 1.0, "reloaded world: no sealed pocket (%.2f)", WorstPocket(r));
  World bad;
  CHECK(!bad.Deserialize("nonsense"), "rejects garbage");
}

TEST(streaming_residency) {
  World w = Base();
  StartInfo s; Base(&s);
  Director d(w, 12);
  d.Update(0.1, Camera2D{s.x, s.z, s.yaw, 1.6}, false);
  const auto res = ComputeResidency(w, d.obs.playerRegion, s.x, s.z, d.visible, d.graphDist);
  int active = 0, vis = 0, pre = 0, dorm = 0;
  for (Residency r : res) { if (r == Residency::Active) ++active; else if (r == Residency::Visible) ++vis; else if (r == Residency::Preload) ++pre; else ++dorm; }
  std::printf("    active=%d visible=%d preload=%d dormant=%d\n", active, vis, pre, dorm);
  CHECK(active == 1, "player region active");
  CHECK(dorm > 0, "distant regions are released");
  for (size_t k = 0; k < res.size(); ++k) if (d.visible[k]) CHECK(res[k] != Residency::Dormant, "visible region %zu is resident", k);
  // every passage destination of a resident passage region is resident (no pop-in through a seam)
  for (const auto& link : w.topology.Links()) {
    int a = -1, b = -1;
    w.FindPassage(link.first, &a); w.FindPassage(link.second, &b);
    if (a >= 0 && res[static_cast<size_t>(a)] == Residency::Active) CHECK(res[static_cast<size_t>(b)] != Residency::Dormant, "seam destination preloaded");
  }
}

TEST(generation_and_world_build_timing) {
  World w;
  StartInfo s;
  const auto t0 = std::chrono::steady_clock::now();
  BuildStartingWorld(w, 31337, s);
  const double build = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
  std::map<int, Recipe> rec;
  Rng r(1);
  for (int idx : {17, 18, 25, 26}) { Recipe rc; rc.archetype = "office"; rc.params = SharedParams(r); rec[idx] = rc; }
  double worstStep = 0, total = 0;
  Generation g(w, rec, 5);
  bool done = false;
  while (!done) {
    const auto a = std::chrono::steady_clock::now();
    done = g.Step();
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count();
    worstStep = std::max(worstStep, ms); total += ms;
  }
  std::printf("    world build %.1f ms; 4-region tx %.2f ms in %d steps (worst step %.2f ms) [CPU, this container]\n", build, total, g.Steps(), worstStep);
  CHECK(g.Ok(), "tx ok");
}

// ------------------------------------------------------------------ Phase 2a regressions
/** Owners of the solids whose blocking footprint overlaps the occupancy cell at (x, z). */
static std::set<int> OwnersAt(const World& w, double x, double z) {
  const double cx0 = (CellOf(x) - 1) * kOcc - kHalf, cz0 = (CellOf(z) - 1) * kOcc - kHalf;
  const Rect cell{cx0, cz0, cx0 + kOcc, cz0 + kOcc};
  std::set<int> out;
  std::vector<Rect> br;
  for (const Solid& s : w.Solids()) {
    br.clear(); BlockRects(s, br);
    for (const Rect& r : br) if (r.x0 < cell.x1 && r.x1 > cell.x0 && r.z0 < cell.z1 && r.z1 > cell.z0) out.insert(s.owner);
  }
  return out;
}

TEST(seen_walls_mark_their_owner_visible) {
  // A wall face in view belongs to the region that owns the wall, which is not always the region
  // whose floor the ray crossed last (each region owns its west and north boundary lines). That
  // owner must count as visible, or it could be rebuilt (or left unbuilt) while its wall is seen.
  const World& w = Base();
  Rng r(4242);
  int poses = 0, hits = 0, missed = 0;
  while (poses < 120) {
    const double x = r.Range(-kHalf + 1, kHalf - 1), z = r.Range(-kHalf + 1, kHalf - 1);
    if (!Free(w, x, z, 0.3)) continue;
    ++poses;
    const Camera2D cam{x, z, r.Range(-kPi, kPi), 1.6};
    const std::vector<uint8_t> vis = VisibleRegions(w, cam);
    // the same world-fixed 0.5 degree ray grid VisibleRegions uses (this checks ownership, not sampling)
    const double da = 0.5 * kPi / 180;
    for (int k = -40; k <= 40; k += 4) {
      const double a = (std::round(cam.yaw / da) + k) * da;
      const double dx = -std::sin(a), dz = -std::cos(a);
      for (double s = 0.18; s < 2 * kHalf * 1.42; s += 0.18) {
        const double px = x + dx * s, pz = z + dz * s;
        if (RegionIndexAt(px, pz) < 0) break;
        if (!w.occ.SolidAt(px, pz)) continue;
        ++hits;
        for (int o : OwnersAt(w, px, pz))
          if (o >= 0 && !vis[static_cast<size_t>(o)]) { if (missed++ < 3) std::printf("    unseen owner %d of a wall hit at (%.2f, %.2f) from (%.2f, %.2f)\n", o, px, pz, x, z); }
        break;
      }
    }
  }
  std::printf("    %d poses, %d wall hits, %d hits whose owner was not visible\n", poses, hits, missed);
  CHECK(missed == 0, "every wall in view marks its owner visible (%d misses)", missed);
}

TEST(jobs_never_commit_against_changed_neighbours) {
  // Generation fits a job's boundary lines to the walls of the regions around it. If one of those
  // neighbours is committed by another job first, the prepared result no longer fits (a 0.8 m
  // near-miss at a region corner was found this way) and must be thrown away, not committed.
  int defectsAfterCommit = 0, staleAborts = 0, commitsTotal = 0;
  // (director seed, walker seed, minutes): the first run reproduces the near-miss found at t=537 s
  struct Run { uint32_t director, walker; int minutes; };
  for (const Run run : {Run{77u, 9u, 10}, Run{5u, 7u, 4}}) {
    World w = Base();
    StartInfo s; Base(&s);
    Director d(w, run.director);
    Walker p(w, d, run.walker, s);
    d.onCommit = [&](const std::vector<int>&) { ++commitsTotal; if (CountDefects(w) != 0) ++defectsAfterCommit; };
    for (int f = 0; f < 60 * 60 * run.minutes; ++f) {
      p.Step(1.0 / 60);
      d.Update(1.0 / 60, Camera2D{p.x, p.z, p.yaw, 1.6}, true);
      for (const WorldEvent& e : d.events) if (e.type == EventType::Abort && e.what == "neighbour changed") ++staleAborts;
      d.events.clear();
    }
  }
  std::printf("    14 simulated min: commits=%d, aborts for a changed neighbour=%d, commits leaving a defect=%d\n", commitsTotal, staleAborts, defectsAfterCommit);
  CHECK(defectsAfterCommit == 0, "no commit leaves a joint/clearance defect (%d)", defectsAfterCommit);
}

TEST(line_of_sight_and_leak_free_radius_basics) {
  // one wall 2 m east of the point, nothing else (apart from the far map shell)
  OccGrid occ;
  occ.Build({WallSolid(Wall{2.0, -3.0, 2.0, 3.0}, 0)});
  CHECK(LineOfSight(occ, 0, 0, 1.5, 0), "clear in front of the wall");
  CHECK(!LineOfSight(occ, 0, 0, 3.0, 0), "blocked through the wall");
  const double r = LeakFreeRadius(occ, 0, 0, 7.0);
  std::printf("    wall at 2 m (0.15 thick): leak-free radius %.2f m\n", r);
  CHECK(r >= 1.8 && r <= 2.0 + kWallT / 2 + kOcc, "radius stops at the wall (%.2f)", r);
  OccGrid open;
  open.Build({});
  CHECK(std::abs(LeakFreeRadius(open, 0, 0, 7.0) - 7.0) < 1e-9, "open floor: full radius");
  // a pillar casts a shadow too
  OccGrid pil;
  pil.Build({PillarSolid(Pillar{3.0, 0.0, 0.5}, 0)});
  const double rp = LeakFreeRadius(pil, 0, 0, 7.0);
  CHECK(rp <= 3.0 + 0.25 + kOcc, "behind a pillar is out of view (%.2f)", rp);
}

TEST(light_reach_never_crosses_a_wall) {
  // Every lit troffer of the starting world: within its leak-free radius there must be no free
  // floor the troffer cannot see (brute force over every cell), give or take one cell.
  const World& w = Base();
  int fixtures = 0, violations = 0, full = 0;
  double sum = 0, worstExcess = 0;
  const auto t0 = std::chrono::steady_clock::now();
  double radiusMs = 0;
  for (const RegionState& reg : w.regions) {
    const std::vector<Fixture> all = AllFixtures(reg.content);
    for (size_t k = 0; k < all.size(); k += 3) {
      const Fixture& f = all[k];
      if (w.occ.SolidAt(f.x, f.z)) continue;
      ++fixtures;
      const auto a = std::chrono::steady_clock::now();
      const double r = LeakFreeRadius(w.occ, f.x, f.z, 7.0);
      radiusMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count();
      sum += r; if (r >= 7.0 - 1e-9) ++full;
      // the true radius: nearest free cell centre that is out of the troffer's sight
      double truth = 7.0;
      const int ci0 = CellOf(f.x - 7.2), ci1 = CellOf(f.x + 7.2), cj0 = CellOf(f.z - 7.2), cj1 = CellOf(f.z + 7.2);
      for (int cj = cj0; cj <= cj1; ++cj)
        for (int ci = ci0; ci <= ci1; ++ci) {
          if (w.occ.At(ci, cj)) continue;
          const double cx = (ci - 1 + 0.5) * kOcc - kHalf, cz = (cj - 1 + 0.5) * kOcc - kHalf;
          const double d = std::hypot(cx - f.x, cz - f.z);
          if (d >= truth) continue;
          if (!LineOfSight(w.occ, f.x, f.z, cx, cz)) truth = d;
        }
      const double excess = r - truth;
      worstExcess = std::max(worstExcess, excess);
      if (excess > kOcc + 1e-9) ++violations;
    }
  }
  const double total = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
  std::printf("    %d troffers: mean leak-free radius %.2f m, %d at the full 7 m; worst overshoot %.3f m; %.3f ms per radius [CPU] (check %.0f ms)\n",
              fixtures, sum / std::max(1, fixtures), full, worstExcess, radiusMs / std::max(1, fixtures), total);
  CHECK(violations == 0, "no light reaches more than one cell past what it can see (%d)", violations);
}

TEST(region_edges_are_complete_without_their_owner) {
  // A region's east and south boundary walls belong to its neighbours. With EdgeWalls standing in,
  // every solid on those lines is accounted for by the region's own content, the stand-ins, or the
  // shell; and the region never owns walls on those lines itself (so nothing is drawn twice).
  const World& w = Base();
  int uncovered = 0, onlyEdge = 0, doubled = 0, samples = 0;
  std::vector<Rect> br;
  for (const RegionState& reg : w.regions) {
    std::vector<Rect> own, edge, shell;
    std::vector<Solid> sol;
    ContentSolids(reg.content, reg.index, sol);
    for (const Solid& s : sol) BlockRects(s, own);
    for (const Solid& s : w.ShellSolids()) BlockRects(s, shell);
    for (int side = 0; side < 2; ++side) {
      for (const Wall& e : EdgeWalls(w, reg.index, side)) BlockRects(WallSolid(e, EdgeOwner(reg.index, side)), edge);
      for (const Wall& o : reg.content.walls) {
        const bool mine = side == 0 ? (o.x0 == o.x1 && std::abs(o.x0 - reg.rect.x1) < kEps) : (o.z0 == o.z1 && std::abs(o.z0 - reg.rect.z1) < kEps);
        if (mine) ++doubled;
      }
    }
    auto in = [](const std::vector<Rect>& rs, double x, double z) { for (const Rect& r : rs) if (x >= r.x0 - 1e-9 && x <= r.x1 + 1e-9 && z >= r.z0 - 1e-9 && z <= r.z1 + 1e-9) return true; return false; };
    for (int side = 0; side < 2; ++side) {
      if (EdgeOwner(reg.index, side) < 0) continue;
      const double a = side == 0 ? reg.rect.z0 : reg.rect.x0, b = side == 0 ? reg.rect.z1 : reg.rect.x1;
      for (double u = a + 0.1; u < b - 0.1; u += 0.05) {
        const double x = side == 0 ? reg.rect.x1 : u, z = side == 0 ? u : reg.rect.z1;
        // any solid of the full world on the boundary line
        bool solid = false;
        for (const Solid& s : w.Solids()) { br.clear(); BlockRects(s, br); if (in(br, x, z)) { solid = true; break; } }
        if (!solid) continue;
        ++samples;
        const bool byOwn = in(own, x, z) || in(shell, x, z), byEdge = in(edge, x, z);
        if (!byOwn && !byEdge) ++uncovered;
        if (!byOwn && byEdge) ++onlyEdge;
      }
    }
  }
  std::printf("    %d solid boundary samples: %d drawn only by a neighbour's line (needs the stand-in), %d uncovered\n", samples, onlyEdge, uncovered);
  CHECK(uncovered == 0, "boundary walls complete with stand-ins (%d gaps)", uncovered);
  CHECK(onlyEdge > 0, "the neighbour-owned lines are real walls the region depends on");
  CHECK(doubled == 0, "no region owns a wall on its own east/south line (%d)", doubled);
}

TEST(light_pool_never_leaks) {
  // The light pool as the game fills it near many points of the starting world: every unshadowed
  // light's reach stays within its troffer's leak-free radius; shadowed lights are within budget;
  // a second pass with the same input keeps every light on the same troffer (no jumping).
  const World& w = Base();
  const double fullR = 7.0, minPlainR = 3.0;
  const int total = 40, shadowed = 24;
  Rng r(99);
  int points = 0, lit = 0, plainLit = 0, clamped = 0, leaks = 0, moved = 0, overShadow = 0, unknownPlain = 0;
  std::map<uint64_t, double> leakOf;
  while (points < 25) {
    const double x = r.Range(-kHalf + 1, kHalf - 1), z = r.Range(-kHalf + 1, kHalf - 1);
    if (!Free(w, x, z, 0.3)) continue;
    ++points;
    std::vector<LightCandidate> cands;
    int budget = 60; // leak radii computed this pass; the rest stay unknown, as in the game
    for (const RegionState& reg : w.regions) {
      const std::vector<Fixture> all = AllFixtures(reg.content);
      for (size_t k = 0; k < all.size(); ++k) {
        const Fixture& f = all[k];
        if (f.off) continue;
        const double d = std::hypot(f.x - x, f.z - z);
        if (d > 30) continue;
        const uint64_t key = (static_cast<uint64_t>(reg.index) << 32) | k;
        LightCandidate c;
        c.key = key;
        c.rank = d * (LineOfSight(w.occ, x, z, f.x, f.z) ? 1 : 2);
        auto it = leakOf.find(key);
        if (it != leakOf.end()) c.leakR = it->second;
        else if (budget-- > 0) c.leakR = leakOf[key] = LeakFreeRadius(w.occ, f.x, f.z, fullR);
        cands.push_back(c);
      }
    }
    const std::vector<LightSlot> a = AssignLights(cands, shadowed, total, fullR, minPlainR, {});
    std::vector<uint64_t> prev;
    int sh = 0;
    for (const LightSlot& s : a) {
      prev.push_back(s.key);
      if (s.key == kNoFixture) continue;
      ++lit;
      if (s.shadowed) { ++sh; continue; }
      ++plainLit;
      auto it = leakOf.find(s.key);
      if (it == leakOf.end()) { ++unknownPlain; continue; }
      if (s.radius > it->second + 1e-9) ++leaks;
      if (s.radius < fullR) ++clamped;
    }
    if (sh > shadowed) ++overShadow;
    const std::vector<LightSlot> b = AssignLights(cands, shadowed, total, fullR, minPlainR, prev);
    for (size_t k = 0; k < a.size(); ++k) if (a[k].key != b[k].key) ++moved;
  }
  std::printf("    %d points: %d lights on (%d unshadowed, %d of them cut short), %d leaking, %d moved on a repeat pass\n", points, lit, plainLit, clamped, leaks, moved);
  CHECK(leaks == 0, "no unshadowed light reaches past its leak-free radius (%d)", leaks);
  CHECK(unknownPlain == 0, "a troffer with no leak radius yet never gets an unshadowed light (%d)", unknownPlain);
  CHECK(overShadow == 0, "shadow budget respected");
  CHECK(moved == 0, "lights stay on their troffers when the choice holds (%d moved)", moved);
  CHECK(lit > points * 20, "the pool is used (%d lights over %d points)", lit, points);
}

/** Top-down plan of a world as SVG (logical layout only: this is not a rendering). */
static void WriteSvg(const World& w, const StartInfo& s, const char* path, const char* title) {
  FILE* f = std::fopen(path, "w");
  if (!f) return;
  const double S = 9; // px per metre
  auto X = [&](double x) { return (x + kHalf) * S + 20; };
  auto Z = [&](double z) { return (z + kHalf) * S + 40; };
  std::fprintf(f, "<svg xmlns='http://www.w3.org/2000/svg' width='%d' height='%d' font-family='sans-serif'>\n", static_cast<int>(2 * kHalf * S + 40), static_cast<int>(2 * kHalf * S + 60));
  std::fprintf(f, "<rect width='100%%' height='100%%' fill='#f4f1e8'/><text x='20' y='26' font-size='15' fill='#333'>%s</text>\n", title);
  for (const RegionState& r : w.regions) {
    const bool dark = w.blackout.count(r.index) != 0;
    std::fprintf(f, "<rect x='%.1f' y='%.1f' width='%.1f' height='%.1f' fill='%s' stroke='#d9d2bd' stroke-width='0.5'/>\n", X(r.rect.x0), Z(r.rect.z0), r.rect.W() * S, r.rect.D() * S, dark ? "#bdb8ab" : "#ebe2c4");
    std::fprintf(f, "<text x='%.1f' y='%.1f' font-size='9' fill='#a89f86'>%s</text>\n", X(r.rect.x0) + 3, Z(r.rect.z0) + 10, r.archetype.c_str());
    for (const Hole& h : r.content.holes) std::fprintf(f, "<rect x='%.1f' y='%.1f' width='%.1f' height='%.1f' fill='#222'/>\n", X(h.r.x0), Z(h.r.z0), h.r.W() * S, h.r.D() * S);
    for (const Fixture& fx : r.content.fixtures) std::fprintf(f, "<rect x='%.1f' y='%.1f' width='%.1f' height='%.1f' fill='%s'/>\n", X(fx.x - (fx.alongX ? 0.6 : 0.3)), Z(fx.z - (fx.alongX ? 0.3 : 0.6)), (fx.alongX ? 1.2 : 0.6) * S, (fx.alongX ? 0.6 : 1.2) * S, fx.off ? "#9a958a" : "#fffbe0");
  }
  std::vector<Solid> all = w.Solids();
  std::vector<Rect> br;
  for (const Solid& sd : all) BlockRects(sd, br);
  for (const Rect& r : br) std::fprintf(f, "<rect x='%.1f' y='%.1f' width='%.1f' height='%.1f' fill='#5b5240'/>\n", X(r.x0), Z(r.z0), std::max(0.8, r.W() * S), std::max(0.8, r.D() * S));
  for (const auto& link : w.topology.Links()) {
    const Passage* a = w.FindPassage(link.first);
    const Passage* b = w.FindPassage(link.second);
    if (!a || !b) continue;
    double ax, az, bx, bz;
    ToWorld(*a, kSeam, 0, ax, az); ToWorld(*b, kSeam, 0, bx, bz);
    std::fprintf(f, "<line x1='%.1f' y1='%.1f' x2='%.1f' y2='%.1f' stroke='#c0392b' stroke-width='1.2' stroke-dasharray='5 4' opacity='0.7'/>\n", X(ax), Z(az), X(bx), Z(bz));
    std::fprintf(f, "<circle cx='%.1f' cy='%.1f' r='3' fill='#c0392b'/>\n", X(ax), Z(az));
  }
  std::fprintf(f, "<circle cx='%.1f' cy='%.1f' r='5' fill='#2a6fdb'/><line x1='%.1f' y1='%.1f' x2='%.1f' y2='%.1f' stroke='#2a6fdb' stroke-width='2'/>\n", X(s.x), Z(s.z), X(s.x), Z(s.z), X(s.x - std::sin(s.yaw) * 4), Z(s.z - std::cos(s.yaw) * 4));
  std::fprintf(f, "</svg>\n");
  std::fclose(f);
}

int main(int argc, char** argv) {
  if (argc > 2 && std::strcmp(argv[1], "--plan") == 0) {
    World w;
    StartInfo s;
    BuildStartingWorld(w, 20190513, s);
    WriteSvg(w, s, argv[2], "Yellow Rooms Level 0 - starting layout (logical plan, seed 20190513). Red dashes: passage seam links (non-Euclidean).");
    if (argc > 3) {
      Director d(w, 77);
      Walker p(w, d, 9, s);
      for (int k = 0; k < 60 * 60 * 10; ++k) { p.Step(1.0 / 60); d.Update(1.0 / 60, Camera2D{p.x, p.z, p.yaw, 1.6}, true); }
      StartInfo here{p.x, p.z, p.yaw, -1};
      char t[200];
      std::snprintf(t, sizeof t, "Same world after 10 simulated minutes of exploration: %d commits, %d phenomena (blue: player).", d.commits, d.fired);
      WriteSvg(w, here, argv[3], t);
    }
    return 0;
  }
  const char* only = argc > 1 ? argv[1] : nullptr;
  int failedTests = 0, ran = 0;
  for (const TestCase& t : Tests()) {
    if (only && !std::strstr(t.name, only)) continue;
    const int before = gFails;
    std::printf("[ RUN  ] %s\n", t.name);
    const auto a = std::chrono::steady_clock::now();
    t.fn();
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count();
    ++ran;
    if (gFails != before) { ++failedTests; std::printf("[ FAIL ] %s (%.0f ms)\n", t.name, ms); }
    else std::printf("[  OK  ] %s (%.0f ms)\n", t.name, ms);
  }
  std::printf("\n%d tests, %d checks, %d failed checks, %d failed tests\n", ran, gChecks, gFails, failedTests);
  return failedTests ? 1 : 0;
}
