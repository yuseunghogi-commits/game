// Tests for how Level 0 plays and looks, as far as it can be checked without Unreal: the walls that
// are planned are really there, every room and corridor has a light, holes can be left again, and
// the light pool's knowledge of the level stays right while the level changes.
#include "Core/YRDirector.h"
#include "Core/YRGenerate.h"
#include "Core/YRLightField.h"
#include "Core/YRLighting.h"
#include "Mesh/YRRegionMesh.h"

#include <chrono>
#include <cmath>
#include <cstdio>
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

static bool Partitioned(const RegionState& r) { return r.archetype == "office" || r.archetype == "dense"; }
static bool Free(const World& w, double x, double z, double m) {
  for (double dx : {-m, 0.0, m}) for (double dz : {-m, 0.0, m}) if (w.occ.SolidAt(x + dx, z + dz)) return false;
  return true;
}
/** Someone strolling about: keeps going, turns away from walls, looks round. */
struct Stroller {
  const World& w; Rng r; double x, z, yaw;
  void Step(double dt) {
    const double nx = x - std::sin(yaw) * 1.6 * dt, nz = z - std::cos(yaw) * 1.6 * dt;
    if (Free(w, nx, nz, 0.3)) { x = nx; z = nz; if (r() < 0.004) yaw += r.Range(-1.2, 1.2); }
    else yaw += r.Range(0.2, 0.9);
  }
};

TEST(planned_walls_are_kept) {
  // Interior walls that ran to the edge of their region used to be thrown away as "outside" it:
  // 76 % of the planned length was lost, and what was left read as stray pillars in open space.
  double wall = 0, outline = 0, walled = 0;
  int regions = 0, rooms = 0, enclosed = 0, stray = 0;
  for (uint32_t seed : {20190513u, 5u, 77u, 8u}) {
    World w;
    StartInfo s;
    CHECK(BuildStartingWorld(w, seed, s), "start world, seed %u", seed);
    for (const RegionState& r : w.regions) {
      for (const Wall& q : r.content.walls) if (q.Length() < 1.0) ++stray;
      if (!Partitioned(r) || !r.content.passages.empty()) continue;
      ++regions;
      for (const Wall& q : r.content.walls) {
        const bool line = (q.x0 == q.x1 && std::abs(q.x0 - r.rect.x0) < kEps) || (q.z0 == q.z1 && std::abs(q.z0 - r.rect.z0) < kEps);
        if (!line) wall += q.Length();
      }
      for (const Rect& m : r.content.rooms) {
        int n = 0, hit = 0;
        auto at = [&](double x, double z) {
          ++n;
          for (double o : {0.0, 0.1, -0.1}) if (w.occ.SolidAt(x + o, z) || w.occ.SolidAt(x, z + o)) { ++hit; return; }
        };
        for (double x = m.x0 + 0.1; x < m.x1; x += 0.1) { at(x, m.z0); at(x, m.z1); }
        for (double z = m.z0 + 0.1; z < m.z1; z += 0.1) { at(m.x0, z); at(m.x1, z); }
        ++rooms; outline += n; walled += hit; enclosed += hit >= 0.7 * n;
      }
    }
  }
  std::printf("    %.1f m of interior wall per office region, %.0f%% of room outlines are wall, %.0f%% of rooms at least 70%% walled, %d wall pieces under 1 m\n", wall / regions, 100 * walled / outline, 100.0 * enclosed / rooms, stray);
  CHECK(wall / regions > 24, "interior walls per region: %.1f m", wall / regions);
  CHECK(walled / outline > 0.7, "outlines walled: %.2f", walled / outline);
  CHECK(enclosed > 0.65 * rooms, "rooms that read as rooms: %d of %d", enclosed, rooms);
}

TEST(regions_generate_without_retries) {
  // a layout that has to be thrown away costs time and, at the start, falls back to a plain hall
  int runs = 0, failed = 0, attempts = 0;
  for (uint32_t seed = 0; seed < 8; ++seed) {
    World w;
    StartInfo s;
    CHECK(BuildStartingWorld(w, seed, s), "start world, seed %u", seed);
    for (int k = 0; k < 64; ++k) {
      const int idx = (k * 37 + static_cast<int>(seed)) % (kRN * kRN);
      Recipe rc;
      rc.archetype = k % 4 == 0 ? "islands" : k % 4 == 1 ? "office" : "dense";
      Rng pr(Hash(seed, static_cast<uint32_t>(k), 11));
      rc.params = SharedParams(pr);
      GenResult g;
      ++runs;
      if (!GenerateTx(w, {{idx, rc}}, Hash(seed, static_cast<uint32_t>(k), 99), g)) { ++failed; continue; }
      attempts += g.attempts;
      w.Apply(idx, g.contents.at(idx));
    }
  }
  std::printf("    %d rebuilds: %d failed, %.3f attempts each\n", runs, failed, static_cast<double>(attempts) / std::max(1, runs - failed));
  CHECK(failed == 0, "%d of %d rebuilds failed", failed, runs);
  CHECK(attempts < runs * 1.05, "attempts %d for %d rebuilds", attempts, runs);
}

TEST(every_room_has_a_troffer) {
  int rooms = 0, none = 0, narrow = 0, narrowNone = 0;
  for (uint32_t seed : {20190513u, 5u, 77u, 8u}) {
    World w;
    StartInfo s;
    BuildStartingWorld(w, seed, s);
    for (const RegionState& r : w.regions) {
      if (!Partitioned(r) || !r.content.passages.empty()) continue; // a passage takes up part of the rooms it cuts
      for (const Rect& m : r.content.rooms) {
        bool has = false;
        for (const Fixture& f : r.content.fixtures) has = has || m.Contains(f.x, f.z, 0);
        const bool corridor = std::min(m.W(), m.D()) < 3.0;
        ++rooms; none += !has; narrow += corridor; narrowNone += corridor && !has;
      }
    }
  }
  std::printf("    %d rooms, %d without a troffer; %d corridors, %d without\n", rooms, none, narrow, narrowNone);
  CHECK(narrow > 20, "corridors exist (%d)", narrow);
  CHECK(none * 100 <= rooms, "%d of %d rooms have no troffer", none, rooms);
  CHECK(narrowNone * 50 <= narrow, "%d of %d corridors have no troffer", narrowNone, narrow);
}

TEST(variations_stay_rare_while_the_level_changes) {
  // Halls and pillar zones used to pile up: from 8 or 9 of 64 regions to about 25 in half an hour.
  const DirectorConfig cfg;
  for (uint32_t seed : {20190513u, 5u}) {
    World w;
    StartInfo s;
    BuildStartingWorld(w, seed, s);
    Director d(w, seed ^ 0xA5A5u);
    Stroller p{w, Rng(seed + 4), s.x, s.z, s.yaw};
    auto count = [&](Feel f) { int n = 0; for (const RegionState& r : w.regions) n += FeelOf(r.archetype, r.content) == f; return n; };
    const int halls0 = count(Feel::Hall), pillars0 = count(Feel::Pillars);
    int halls = halls0, pillars = pillars0, made = 0;
    for (int f = 0; f < 15 * 60 * 20; ++f) { // 20 minutes
      p.Step(1.0 / 15);
      d.Update(1.0 / 15, Camera2D{p.x, p.z, p.yaw, 1.57}, true);
      for (const WorldEvent& e : d.events)
        if (e.type == EventType::Commit) {
          for (int r : e.regions) made += FeelOf(w.Region(r).archetype, w.Region(r).content) != Feel::Rooms;
          halls = std::max(halls, count(Feel::Hall)); pillars = std::max(pillars, count(Feel::Pillars));
        }
      d.events.clear();
    }
    std::printf("    seed %u: halls %d at the start, at most %d; pillar zones %d, at most %d; %d commits, %d made a variation\n", seed, halls0, halls, pillars0, pillars, d.commits, made);
    CHECK(halls <= std::max(halls0, cfg.maxHalls), "halls %d", halls);
    CHECK(pillars <= std::max(pillars0, cfg.maxPillarZones), "pillar zones %d", pillars);
    CHECK(made > 0, "variations still come and go");
  }
}

TEST(holes_can_be_left_again) {
  CHECK(-mesh::kLidTop <= mesh::kStepUp - 0.05, "a hole is %.2f m deep underfoot, the player steps up %.2f m", -mesh::kLidTop, mesh::kStepUp);
  CHECK(mesh::kLidTop < -mesh::kFloorDepth, "the lid lies below the floor slab");
}

static bool Same(const TrofferReach& a, const TrofferReach& b) { return a.leakR == b.leakR && a.clearR == b.clearR && a.ci == b.ci && a.cj == b.cj && a.bits == b.bits; }

TEST(light_field_stays_right_while_the_level_changes) {
  // The field forgets only the troffers near a change. After every commit, what it still holds
  // must equal what a fresh field works out.
  World w;
  StartInfo s;
  BuildStartingWorld(w, 20190513, s);
  Director d(w, 77);
  Stroller p{w, Rng(3), s.x, s.z, s.yaw};
  LightField field;
  auto fill = [&] { for (const RegionState& r : w.regions) for (size_t k = 0; k < AllFixtures(r.content).size(); ++k) field.Get(w, TrofferKey(r.index, static_cast<int>(k))); };
  fill();
  const size_t whole = field.Size();
  int commits = 0, wrong = 0, compared = 0;
  double kept = 0;
  for (int f = 0; f < 60 * 60 * 3 && commits < 40; ++f) {
    p.Step(1.0 / 60);
    d.Update(1.0 / 60, Camera2D{p.x, p.z, p.yaw, 1.57}, true);
    bool changed = false;
    for (const WorldEvent& e : d.events) if (e.type == EventType::Commit) { field.Changed(w, e.regions); changed = true; }
    d.events.clear();
    if (!changed) continue;
    ++commits;
    kept += static_cast<double>(field.Size()) / whole;
    LightField fresh;
    for (const RegionState& r : w.regions)
      for (size_t k = 0; k < AllFixtures(r.content).size(); ++k) {
        const uint64_t key = TrofferKey(r.index, static_cast<int>(k));
        const TrofferReach* have = field.Find(key);
        if (!have || (commits % 5 && k % 7)) continue; // every troffer now and then, a sample otherwise
        ++compared;
        wrong += !Same(*have, *fresh.Get(w, key));
      }
    fill();
  }
  std::printf("    %d commits, %.0f%% of %zu troffers kept at each, %d compared, %d out of date\n", commits, 100 * kept / std::max(1, commits), whole, compared, wrong);
  CHECK(commits >= 20, "the level changed %d times", commits);
  CHECK(wrong == 0, "%d remembered values are out of date", wrong);
  CHECK(kept / commits > 0.8, "most troffers keep their light through a change (%.2f)", kept / commits);
}

/**
 * Free cells a troffer cannot see: the most of its floor light that arrives there at any height, with
 * the cone and with the sphere used before. `arcs`: cones that end on the lower half of a wall.
 */
struct Behind { int cells = 0, lit = 0, litBefore = 0, arcs = 0; double most = 0; };
static void AddBehind(const World& w, const Fixture& f, const TrofferReach& t, double fullR, double ceiling, Behind& b) {
  const double low = 0.1, rise = ceiling - low, plan = std::min(fullR, t.leakR);
  const BounceCone cone = BounceFor(t, fullR, rise);
  if (cone.Share(t.clearR, 0.5 * rise) > 0) ++b.arcs;
  const int n = static_cast<int>(std::ceil(std::hypot(fullR, rise) / kOcc)), ci = CellOf(f.x), cj = CellOf(f.z);
  for (int v = -n; v <= n; ++v)
    for (int u = -n; u <= n; ++u) {
      if (w.occ.At(ci + u, cj + v)) continue;
      const double x = (ci + u - 1 + 0.5) * kOcc - kHalf, z = (cj + v - 1 + 0.5) * kOcc - kHalf, r = std::hypot(x - f.x, z - f.z);
      if (r >= std::hypot(fullR, rise) || LineOfSight(w.occ, f.x, f.z, x, z)) continue;
      ++b.cells;
      double now = 0, before = 0;
      for (double up = 0.05; up < rise; up += 0.1) {
        now = std::max(now, cone.Share(r, up));
        const double q = (r * r + up * up) / (plan * plan + rise * rise);
        if (q < 1) before = std::max(before, (1 - q * q) * (1 - q * q));
      }
      b.most = std::max(b.most, now);
      b.lit += now > 0.02;
      b.litBefore += before > 0.02;
    }
}

TEST(floor_light_stays_on_its_own_side_of_walls) {
  // The upward light at the floor casts no shadow. Behind a wall there must be none of it, at any
  // height: it used to light the foot of walls in the next room.
  World w;
  StartInfo s;
  BuildStartingWorld(w, 5, s);
  LightField field(6.0);
  Behind b;
  int troffers = 0, on = 0, narrow = 0;
  for (const RegionState& reg : w.regions) {
    const std::vector<Fixture> all = AllFixtures(reg.content);
    for (size_t k = 0; k < all.size(); k += 2) {
      const Fixture& f = all[k];
      if (f.off || w.occ.SolidAt(f.x, f.z)) continue;
      ++troffers;
      const TrofferReach& t = *field.Get(w, TrofferKey(reg.index, static_cast<int>(k)));
      const BounceCone c = BounceFor(t, 6.0, kCeil - 0.1);
      const double plan = std::sqrt(c.reach * c.reach - (kCeil - 0.1) * (kCeil - 0.1));
      if (!c.On()) continue;
      ++on;
      // the ceiling keeps its light: 70 % of the way out, at least three quarters of what the soft patch gave
      // (which falls with the cosine of the angle and fades towards the reach)
      const double rise = kCeil - 0.1, d2 = 0.49 * plan * plan + rise * rise, q = d2 / (c.reach * c.reach);
      if (c.Share(0.7 * plan, rise) < 0.75 * rise / std::sqrt(d2) * (1 - q * q) * (1 - q * q)) ++narrow;
      CHECK(c.Share(plan * 1.001, kCeil - 0.1) == 0 && c.Share(plan * 0.6, 0.2 * (kCeil - 0.1)) == 0 && c.Share(0, -0.05) == 0, "the cone narrows towards the floor and lights nothing below it");
      AddBehind(w, f, t, 6.0, kCeil, b);
    }
  }
  std::printf("    %d troffers, %d with floor light; of %d cells behind walls %d get some (strongest %.4f of full), %d did before\n", troffers, on, b.cells, b.lit, b.most, b.litBefore);
  CHECK(b.lit == 0, "%d cells behind walls lit from the floor, up to %.3f of full strength", b.lit, b.most);
  CHECK(b.arcs == 0, "%d cones draw an arc on the lower half of a wall", b.arcs);
  CHECK(b.litBefore > 1000, "the check would have caught the light used before (%d cells)", b.litBefore);
  CHECK(on * 100 >= troffers * 97 && narrow == 0, "ceilings keep their light: %d of %d troffers, %d too narrow", on, troffers, narrow);
}

TEST(no_light_is_left_out_that_the_player_can_see) {
  // A troffer that is given no light must not reach any floor in view, from where the player stands
  // or after a small step, checked by brute force on the same grid.
  World w;
  StartInfo s;
  BuildStartingWorld(w, 5, s);
  LightField field(6.0);
  Rng r(11);
  int poses = 0, dropped = 0, kept = 0, missed = 0;
  while (poses < 40) {
    const double x = r.Range(-45, 45), z = r.Range(-45, 45), yaw = r.Range(-kPi, kPi);
    if (!Free(w, x, z, 0.4)) continue;
    ++poses;
    field.Look(w, x, z, yaw, 1.57, 30);
    CHECK(!field.NeedsLook(x + 0.3, z, yaw - 0.2) && field.NeedsLook(x + 1, z, yaw) && field.NeedsLook(x, z, yaw + 1), "a new sweep is asked for past the margins");
    // the floor in view, from the pose and from half a metre to the side
    std::vector<std::pair<double, double>> seen;
    for (int k = -45; k <= 45; k += 3)
      for (double side : {0.0, 0.5}) {
        const double ex = x + std::cos(yaw) * side, ez = z - std::sin(yaw) * side;
        if (!Free(w, ex, ez, 0.15) || !LineOfSight(w.occ, x, z, ex, ez)) continue;
        const double a = yaw + k * kPi / 180, dx = -std::sin(a), dz = -std::cos(a);
        for (double q = 0.4; q < 29; q += 0.6) { if (w.occ.SolidAt(ex + dx * q, ez + dz * q) || !LineOfSight(w.occ, ex, ez, ex + dx * q, ez + dz * q)) break; seen.emplace_back(ex + dx * q, ez + dz * q); }
      }
    for (const RegionState& reg : w.regions) {
      const std::vector<Fixture> all = AllFixtures(reg.content);
      for (size_t k = 0; k < all.size(); ++k) {
        const Fixture& f = all[k];
        if (std::hypot(f.x - x, f.z - z) > 30) continue;
        if (field.Lights(*field.Get(w, TrofferKey(reg.index, static_cast<int>(k))))) { ++kept; continue; }
        ++dropped;
        for (const auto& q : seen)
          if (std::hypot(q.first - f.x, q.second - f.z) < 5.9 && LineOfSight(w.occ, f.x, f.z, q.first, q.second)) { ++missed; break; }
      }
    }
  }
  std::printf("    %d poses: %.1f troffers light the view, %.1f within 30 m do not, %d wrongly left out\n", poses, static_cast<double>(kept) / poses, static_cast<double>(dropped) / poses, missed);
  // the grid and the sampling differ by a cell here and there: allow one in a thousand
  CHECK(missed * 1000 <= dropped, "%d of %d dropped troffers do light the view", missed, dropped);
}

int main(int argc, char** argv) {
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
    if (gFails > before) ++failedTests;
    std::printf("[ %s ] %s (%.0f ms)\n", gFails > before ? "FAIL" : " OK ", t.name, ms);
  }
  std::printf("\n%d tests, %d checks, %d failed checks, %d failed tests\n", ran, gChecks, gFails, failedTests);
  return failedTests ? 1 : 0;
}
