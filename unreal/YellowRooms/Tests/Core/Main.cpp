// Tests for the engine-independent spatial core (no Unreal needed). Build: see CMakeLists.txt.
// These are logic tests. They do not replace running the game in the editor (see Docs/STATUS.md).
#include "Core/YRDirector.h"
#include "Core/YRPassage.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <set>

using namespace yr;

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
    worstDefects = std::max(worstDefects, CountDefects(w));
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
