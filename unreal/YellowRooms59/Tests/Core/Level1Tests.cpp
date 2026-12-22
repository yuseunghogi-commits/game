// Tests for Level 1's layout: the building is whole, everywhere is within reach on foot (crates
// included), the structure never moves, and all of that stays true while the level changes. The way
// out can be reached and its number worked out from what is painted on the columns, and only so.
#include "Core/YRBays.h"
#include "Core/YRDirector.h"
#include "Core/YRExit.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <set>

using namespace yr;

static int gFails = 0, gChecks = 0;
#define CHECK(cond, ...) do { ++gChecks; if (!(cond)) { ++gFails; std::printf("    FAIL %s:%d: %s  ", __FILE__, __LINE__, #cond); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

struct TestCase { const char* name; std::function<void()> fn; };
static std::vector<TestCase>& Tests() { static std::vector<TestCase> t; return t; }
struct Reg { Reg(const char* n, std::function<void()> f) { Tests().push_back({n, f}); } };
#define TEST(name) static void name(); static Reg reg_##name(#name, name); static void name()

static constexpr uint32_t kGameSeed = 20190513;
static constexpr double kBody = 0.3;

static World Build(uint32_t seed, StartInfo* start = nullptr) {
  World w;
  StartInfo s;
  CHECK(BuildStartingWorld(w, seed, s, Level1()), "start world, seed %u", seed);
  if (start) *start = s;
  return w;
}

/** Where the middle of a walking person can be: solids and crates grown by the body's radius. */
struct Floor {
  OccGrid grid;
  std::vector<int> part;
  int main = -1, cells = 0, cut = 0;
  explicit Floor(const World& w, bool passages = false) {
    std::vector<Solid> s;
    std::vector<Rect> r;
    for (const Solid& q : w.Solids()) BlockRects(q, r);
    for (const RegionState& g : w.regions) {
      for (const Crate& k : g.content.crates) r.push_back(k.r);
      if (!passages) for (const Passage& p : g.content.passages) r.push_back(Footprint(p));
    }
    for (const Rect& q : r) s.push_back(BlockSolid(Grow(q, kBody), 0));
    grid.Build(s);
    part.assign(grid.data.size(), -1);
    std::vector<int> size, todo;
    for (size_t k = 0; k < part.size(); ++k) {
      if (grid.data[k] || part[k] >= 0) continue;
      const int id = static_cast<int>(size.size());
      size.push_back(0);
      todo.assign(1, static_cast<int>(k));
      part[k] = id;
      while (!todo.empty()) {
        const int c = todo.back();
        todo.pop_back();
        ++size.back();
        for (int n : {c - 1, c + 1, c - kON, c + kON}) if (!grid.data[static_cast<size_t>(n)] && part[static_cast<size_t>(n)] < 0) { part[static_cast<size_t>(n)] = id; todo.push_back(n); }
      }
    }
    for (size_t k = 0; k < size.size(); ++k) { cells += size[k]; if (main < 0 || size[k] > size[static_cast<size_t>(main)]) main = static_cast<int>(k); }
    cut = cells - (main < 0 ? 0 : size[static_cast<size_t>(main)]);
  }
  bool Reach(double x, double z) const { return main >= 0 && part[static_cast<size_t>(CellOf(z)) * kON + CellOf(x)] == main; }
};

/**
 * What a visitor can know: where the columns stand and what is painted on them, and where the door is.
 * The number of the place behind the door, read from the columns in line with it; empty when those are
 * missing or do not agree.
 */
static std::string WorkOutExit(const World& w) {
  const ExitDoor e = ExitDoorOf(w);
  const double x = e.x - e.nx * 2.75, z = e.z; // a column would stand as far behind this wall as others from the aisle's middle
  std::set<int> letters, numbers;
  for (const RegionState& r : w.regions)
    for (const Pillar& p : r.content.pillars) {
      const ColumnNo n = ColumnNumber(w, r.index, p.x > r.rect.Cx() ? 1 : -1);
      if (std::abs(p.x - x) < 0.01) letters.insert(n.letter);
      if (std::abs(p.z - z) < 0.01) numbers.insert(n.number);
    }
  return letters.size() == 1 && numbers.size() == 1 ? ColumnText({*letters.begin(), *numbers.begin()}) : std::string();
}

/** Rules of the way out, whatever the level has turned into meanwhile. */
static void CheckExit(const World& w, const Floor& floor, const char* when) {
  CHECK(HasExit(w) && w.Region(w.exit.region).home == "service" && !HoldsPassage(w, w.exit.region), "%s, seed %u: a way out in a corridor", when, w.seed);
  if (!HasExit(w)) return;
  const ExitDoor e = ExitDoorOf(w);
  CHECK(floor.Reach(e.x + e.nx * 0.6, e.z), "%s, seed %u: the way out cannot be walked up to", when, w.seed);
  bool closed = false;
  for (const Rect& b : w.Region(w.exit.region).content.blocks) closed = closed || (b.Contains(e.x - e.nx * exitdoor::kDepth, e.z - 0.55) && b.Contains(e.x - e.nx * exitdoor::kDepth, e.z + 0.55) && !b.Contains(e.x + e.nx * 0.01, e.z));
  CHECK(closed, "%s, seed %u: no closed room behind the way out", when, w.seed);
  bool lit = false;
  for (const Fixture& f : w.Region(w.exit.region).content.fixtures) lit = lit || (!f.off && f.flicker < 0 && f.intensity > 0.4 && std::hypot(f.x - e.x, f.z - e.z) < 2.5);
  CHECK(lit, "%s, seed %u: no light by the way out", when, w.seed);
  const std::string code = ColumnText(ExitCode(w));
  CHECK(WorkOutExit(w) == code, "%s, seed %u: the columns say '%s', the lock wants %s", when, w.seed, WorkOutExit(w).c_str(), code.c_str());
  int given = 0;
  for (const RegionState& r : w.regions) for (const Pillar& p : r.content.pillars) given += ColumnText(ColumnNumber(w, r.index, p.x > r.rect.Cx() ? 1 : -1)) == code;
  CHECK(given == 0, "%s, seed %u: %s stands on a column", when, w.seed, code.c_str());
}

/** Every rule a Level 1 world keeps at any time. Returns the share of walkable floor behind crates. */
static double CheckWorld(const World& w, const char* when) {
  const Floor floor(w);
  CheckExit(w, floor, when);
  int lost = 0, columns = 0, badCrates = 0, badDoors = 0;
  std::vector<Solid> all;
  for (const RegionState& r : w.regions) ContentSolids(r.content, r.index, all);
  const auto bad = FindDefects(all, w.ShellSolids(), [&](int o) -> const Rect* { return o >= 0 ? &w.Region(o).rect : nullptr; });
  CHECK(bad.empty(), "%s, seed %u: %zu defects, first %s", when, w.seed, bad.size(), bad.empty() ? "" : bad[0].reason);
  for (const RegionState& r : w.regions) {
    const double x = r.rect.Cx(), door = r.rect.Cz() + bays::kDoorOff;
    const bool fold = !r.content.passages.empty();
    CHECK(fold == HoldsPassage(w, r.index), "%s, seed %u: region %d holds a passage", when, w.seed, r.index);
    // the middle of the aisle or corridor from end to end; with a passage, both lobbies
    if (fold) { lost += !floor.Reach(r.rect.x0 + 2, door); lost += !floor.Reach(r.rect.x1 - 2, door); }
    else for (double z = r.rect.z0 + 0.7; z < r.rect.z1 - 0.65; z += 0.75) // the ends may be closed: a body's radius and a cell away
      lost += !floor.Reach(x, z);
    if (r.home != "service") {
      columns += static_cast<int>(r.content.pillars.size());
      for (const Pillar& p : r.content.pillars) CHECK(std::abs(std::abs(p.x - x) - bays::kColumnOff) < 1e-9 && std::abs(p.z - r.rect.Cz()) < 1e-9, "column off its place in region %d", r.index);
    } else CHECK(r.content.pillars.empty() && r.content.crates.empty() && !r.content.blocks.empty(), "service region %d", r.index);
    for (const Crate& k : r.content.crates) {
      const bool aisle = k.r.x0 < x + bays::kColumnOff && k.r.x1 > x - bays::kColumnOff;
      bool ok = !aisle && k.r.x0 >= x - bays::kCrateReach && k.r.x1 <= x + bays::kCrateReach && k.r.z0 >= r.rect.z0 && k.r.z1 <= r.rect.z1;
      for (const Crate& q : r.content.crates) if (&q != &k && Overlaps(k.r, q.r)) ok = false;
      for (const Solid& s : all) if (Overlaps(k.r, RectOf(s), 0.05)) ok = false;
      badCrates += !ok;
    }
    // both sides of every gap in a wall between two areas can be reached
    for (int side = 0; side < 2; ++side) {
      const int n = side == 0 ? w.Neighbour(r.index, -1, 0) : w.Neighbour(r.index, 0, -1);
      if (n < 0 || w.Region(n).area == r.area) continue;
      std::vector<std::pair<double, double>> walls;
      for (const Wall& q : r.content.walls) if (q.Horizontal() == (side == 1)) walls.push_back(side == 0 ? std::make_pair(q.z0, q.z1) : std::make_pair(q.x0, q.x1));
      std::sort(walls.begin(), walls.end());
      double at = side == 0 ? r.rect.z0 : r.rect.x0;
      walls.emplace_back(side == 0 ? r.rect.z1 : r.rect.x1, 0);
      for (const auto& q : walls) {
        if (q.first - at > 0.01) {
          const double mid = (at + q.first) / 2;
          CHECK(q.first - at > bays::kDoor - 1e-6, "%s: a gap of %.2f m in region %d", when, q.first - at, r.index);
          for (double off : {-0.8, 0.0, 0.8}) badDoors += !(side == 0 ? floor.Reach(r.rect.x0 + off, mid) : floor.Reach(mid, r.rect.z0 + off));
        }
        at = q.second;
      }
      walls.pop_back();
      for (const auto& q : walls) CHECK(q.second - q.first > 1.2, "%s: a stub of %.2f m in region %d", when, q.second - q.first, r.index);
    }
  }
  CHECK(lost == 0, "%s, seed %u: %d points of aisles and corridors out of reach", when, w.seed, lost);
  CHECK(badDoors == 0, "%s, seed %u: %d points in doorways out of reach", when, w.seed, badDoors);
  CHECK(badCrates == 0, "%s, seed %u: %d crates in the way", when, w.seed, badCrates);
  CHECK(columns > 60, "%d columns", columns);
  return static_cast<double>(floor.cut) / floor.cells;
}

TEST(the_plan_covers_the_building) {
  double stored = 0;
  const int seeds = 300;
  for (int s = 0; s < seeds; ++s) {
    const uint32_t seed = s == 0 ? kGameSeed : static_cast<uint32_t>(s);
    std::vector<int> hit(static_cast<size_t>(Level1().grid.Count()), 0);
    int service = 0, unlit = 0, parking = 0;
    for (const bays::Area& a : bays::PlanAreas(seed)) {
      const std::string kind = a.kind;
      service += kind == "service"; unlit += a.unlit; parking += kind == "parking" && !a.unlit;
      if (kind == "storage") stored += a.w * a.h;
      for (int j = a.j; j < a.j + a.h; ++j) for (int i = a.i; i < a.i + a.w; ++i) if (i >= 0 && j >= 0 && i < Level1().grid.cols && j < Level1().grid.rows) ++hit[static_cast<size_t>(j * Level1().grid.cols + i)];
    }
    int wrong = 0;
    for (int h : hit) wrong += h != 1;
    CHECK(wrong == 0, "seed %u: %d regions not covered once", seed, wrong);
    CHECK(service >= 2 && service <= 5 && unlit == 1 && parking >= 1, "seed %u: %d service, %d unlit, %d parking", seed, service, unlit, parking);
  }
  std::printf("    %d plans, %.0f%% storage on average\n", seeds, 100 * stored / seeds / Level1().grid.Count());
}

TEST(start_worlds_are_whole) {
  double cut = 0;
  int passages = 0;
  const int seeds = 40;
  for (int s = 0; s < seeds; ++s) {
    StartInfo st{};
    const World w = Build(s == 0 ? kGameSeed : static_cast<uint32_t>(s * 131), &st);
    CHECK(w.level == "level1" && w.regions.size() == 72, "%zu regions", w.regions.size());
    cut = std::max(cut, CheckWorld(w, "start"));
    const Floor floor(w);
    CHECK(floor.Reach(st.x, st.z) && w.RegionAt(st.x, st.z) == st.region, "the start is on free floor");
    double view = 0;
    while (!w.occ.SolidAt(st.x, st.z - view)) view += 0.1;
    CHECK(view > 14, "seed %u: the first view is %.1f m long", w.seed, view);
    const std::vector<std::string> ids = w.PassageIds();
    passages += static_cast<int>(ids.size());
    CHECK(ids.size() >= 2 && w.topology.CycleOf(ids[0]).size() == ids.size(), "seed %u: %zu passages in one loop", w.seed, ids.size());
    std::map<int, int> lit;
    for (const RegionState& r : w.regions) for (const Fixture& f : r.content.fixtures) {
      lit[r.area] += !f.off;
      CHECK(!w.blackout.count(r.index) || f.off, "a light in the unlit hall");
      CHECK(!w.occ.SolidAt(f.x, f.z), "a light inside a wall in region %d", r.index);
    }
    for (const RegionState& r : w.regions) CHECK(w.blackout.count(r.index) || lit[r.area] > 0, "seed %u: area %d has no light", w.seed, r.area);
  }
  std::printf("    %d worlds, %.1f passages each; at most %.1f%% of the floor is shut in behind crates\n", seeds, static_cast<double>(passages) / seeds, 100 * cut);
  CHECK(cut < 0.06, "floor behind crates: %.3f", cut);
}

TEST(rebuilds_never_fail_or_cut_off) {
  int runs = 0, attempts = 0;
  double slow = 0;
  for (uint32_t seed : {kGameSeed, 11u, 12u, 13u}) {
    World w = Build(seed);
    Rng r(seed + 1);
    for (int k = 0; k < 150; ++k) {
      std::map<int, Recipe> tx;
      const int at = r.Int(w.grid.Count());
      for (int q = 0; q < 1 + (k % 5 == 0 ? 2 : 0); ++q) {
        const int idx = q == 0 ? at : w.Neighbour(at, q == 1 ? 1 : 0, q == 2 ? 1 : 0);
        if (idx < 0) continue;
        const RegionState& reg = w.Region(idx);
        Recipe rc;
        rc.archetype = reg.home;
        if (reg.home != "service" && r() < 0.5) rc.archetype = r() < 0.5 ? "storage" : "parking";
        if (r() < 0.2) rc.mods.push_back("empty");
        if (r() < 0.2) rc.mods.push_back("keep-interior");
        if (r() < 0.2) { const RegionState& src = w.Region(r.Int(w.grid.Count())); rc.hasSource = true; rc.source = src.content; rc.sourceRect = src.rect; }
        tx[idx] = rc;
      }
      GenResult g;
      const auto t0 = std::chrono::steady_clock::now();
      const bool ok = GenerateTx(w, tx, Hash(seed, static_cast<uint32_t>(k), 9), g);
      slow = std::max(slow, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
      CHECK(ok, "seed %u rebuild %d", seed, k);
      if (!ok) continue;
      ++runs;
      attempts += g.attempts;
      w.ApplyAll(g.contents);
      if (k % 10 == 9) CheckWorld(w, "rebuilt");
    }
  }
  std::printf("    %d rebuilds, %.2f attempts each, the slowest %.1f ms\n", runs, static_cast<double>(attempts) / runs, slow);
}

/** Someone who walks to one place after another by the shortest way, through passages as well. */
struct Walker {
  Rng r;
  Pose at;
  int seams = 0, arrived = 0, stuck = 0, trips = 0;
  uint64_t seen = 0;
  bool going = false;
  int goal = 0;
  std::vector<int> dist; // steps to the goal, per cell
  /** Changes when the walker enters another region or anything around it is rebuilt. */
  uint64_t Around(const World& w) const {
    const int here = w.RegionAt(at.x, at.z);
    uint64_t v = static_cast<uint64_t>(here);
    for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i) { const int n = w.Neighbour(here, i, j); v = v * 31 + (n < 0 ? 0 : w.Region(n).version); }
    return v;
  }
  static int Cell(double x, double z) { return CellOf(z) * kON + CellOf(x); }
  void Plan(const World& w) {
    const Floor f(w, true);
    std::vector<int> can;
    for (size_t k = 0; k < f.part.size(); ++k) if (f.part[k] == f.main) can.push_back(static_cast<int>(k));
    if (!going || f.part[static_cast<size_t>(goal)] != f.main) { // a rebuilt region may stand on it
      goal = r.Pick(can);
      const std::vector<std::string> ids = w.PassageIds();
      if (++trips % 3 == 0) { // now and then right into a passage, just past the place where it leads elsewhere
        double x, z;
        ToWorld(*w.FindPassage(r.Pick(ids)), kSeam + (r() < 0.5 ? 0.5 : -0.5), 0, x, z);
        if (f.part[static_cast<size_t>(Cell(x, z))] == f.main) goal = Cell(x, z);
      }
    }
    going = true;
    dist.assign(f.part.size(), -1);
    std::vector<int> todo{goal};
    dist[static_cast<size_t>(goal)] = 0;
    for (size_t k = 0; k < todo.size(); ++k)
      for (int n : {todo[k] - 1, todo[k] + 1, todo[k] - kON, todo[k] + kON})
        if (!f.grid.data[static_cast<size_t>(n)] && dist[static_cast<size_t>(n)] < 0) { dist[static_cast<size_t>(n)] = dist[static_cast<size_t>(todo[k])] + 1; todo.push_back(n); }
    seen = Around(w);
  }
  /** The walker keeps to the middle of cells, and a passage may set it down between two: onto the nearest free one. */
  void Settle(const World& w) {
    const Floor f(w, true);
    double best = 0.3;
    const Pose from = at;
    const int c = Cell(from.x, from.z);
    for (int j = -2; j <= 2; ++j)
      for (int i = -2; i <= 2; ++i) {
        const int n = c + j * kON + i;
        const double x = -kHalf + (n % kON - 0.5) * kOcc, z = -kHalf + (n / kON - 0.5) * kOcc, off = std::hypot(x - from.x, z - from.z);
        if (f.part[static_cast<size_t>(n)] == f.main && off < best) { best = off; at.x = x; at.z = z; }
      }
  }
  void Step(const World& w, Director& d, double dt) {
    if (!going || seen != Around(w)) Plan(w);
    for (double left = 1.4 * dt; left > 0; left -= kOcc) {
      const int c = Cell(at.x, at.z), here = dist[static_cast<size_t>(c)];
      if (here < 0) { ++stuck; going = false; return; }
      if (here == 0) { ++arrived; going = false; return; }
      int best = c;
      for (int n : {c - 1, c + 1, c - kON, c + kON}) if (dist[static_cast<size_t>(n)] >= 0 && dist[static_cast<size_t>(n)] < dist[static_cast<size_t>(best)]) best = n;
      const double tx = (best % kON + 0.5) * kOcc + (at.x - (c % kON + 0.5) * kOcc), tz = (best / kON + 0.5) * kOcc + (at.z - (c / kON + 0.5) * kOcc);
      const double k = std::min(1.0, left / kOcc);
      Pose to{at.x + (tx - at.x) * k, at.z + (tz - at.z) * k, std::atan2(at.x - tx, at.z - tz)};
      const bool over = d.CrossSeams(at.x, at.z, to);
      seams += over;
      at = to;
      if (over) { Settle(w); going = false; return; } // somewhere else now
    }
  }
};

static void Play(uint32_t seed) {
  const DirectorConfig cfg;
  StartInfo s{};
  World w = Build(seed, &s);
  const World before = w;
  Director d(w, seed ^ 0xA5A5u);
  Walker p;
  p.r = Rng(seed + 4);
  p.at = {s.x, s.z, s.yaw};
  std::set<std::string> seen;
  int varied = 0, watched = 0, changed = 0, sinceCheck = 0;
  for (int f = 0; f < 10 * 60 * 20; ++f) { // 20 minutes
    p.Step(w, d, 0.1);
    const Camera2D cam{p.at.x, p.at.z, p.at.yaw, 1.57};
    std::vector<int> done;
    d.onCommit = [&](const std::vector<int>& r) { done.insert(done.end(), r.begin(), r.end()); };
    const std::vector<uint8_t> view = VisibleRegions(w, cam, 0);
    d.Update(0.1, cam, true);
    for (int r : done) { watched += view[static_cast<size_t>(r)]; ++changed; }
    for (const WorldEvent& e : d.events) if (e.type == EventType::Phenomenon) seen.insert(e.what);
    d.events.clear();
    if (done.empty()) continue;
    int n = 0;
    for (const RegionState& r : w.regions) n += r.archetype != r.home;
    varied = std::max(varied, n);
    if (++sinceCheck % 8 == 0) CheckWorld(w, "played");
  }
  CheckWorld(w, "after 20 minutes");
  int moved = 0, walls = 0;
  for (const RegionState& r : w.regions) {
    const RegionState& o = before.Region(r.index);
    auto same = [](const Rect& a, const Rect& b) { return a.x0 == b.x0 && a.z0 == b.z0 && a.x1 == b.x1 && a.z1 == b.z1; };
    bool ok = r.area == o.area && r.home == o.home && r.content.pillars.size() == o.content.pillars.size() && r.content.blocks.size() == o.content.blocks.size() && r.content.passages.size() == o.content.passages.size();
    for (size_t k = 0; ok && k < r.content.pillars.size(); ++k) ok = r.content.pillars[k].x == o.content.pillars[k].x && r.content.pillars[k].z == o.content.pillars[k].z;
    for (size_t k = 0; ok && k < r.content.blocks.size(); ++k) ok = same(r.content.blocks[k], o.content.blocks[k]);
    for (size_t k = 0; ok && k < r.content.passages.size(); ++k) ok = r.content.passages[k].id == o.content.passages[k].id && r.content.passages[k].x == o.content.passages[k].x;
    moved += !ok;
    walls += r.content.walls.size() != o.content.walls.size();
  }
  std::printf("    seed %u: %d commits, %d regions rebuilt, %d in view, at most %d not as built, %d with other walls at the end, %zu kinds of phenomena; %d places reached, %d seams crossed\n", seed, d.commits, changed, watched, varied, walls, seen.size(), p.arrived, p.seams);
  CHECK(p.stuck == 0 && p.arrived + p.seams > 10 && p.seams > 0, "a walker gets everywhere: %d places, %d seams, stuck %d times", p.arrived, p.seams, p.stuck);
  CHECK(moved == 0, "%d regions whose structure moved", moved);
  int repainted = 0;
  for (const RegionState& r : w.regions) for (int side : {-1, 1}) repainted += ColumnText(ColumnNumber(w, r.index, side)) != ColumnText(ColumnNumber(before, r.index, side));
  CHECK(repainted == 0 && w.exit.region == before.exit.region && w.exit.side == before.exit.side && !w.exit.open, "%d columns with another number", repainted);
  CHECK(watched == 0, "%d regions changed in view", watched);
  CHECK(d.commits > 100 && d.commits < 500 && walls > 5, "the level changes: %d commits, %d regions with other walls", d.commits, walls);
  CHECK(varied > 0 && varied <= cfg.maxVaried, "%d regions not as built", varied);
  for (const std::string& no : Level1().without) CHECK(!seen.count(no) && !d.Trigger(no), "%s does not happen here", no.c_str());
}

TEST(the_structure_stays_while_the_level_changes) { Play(kGameSeed); }
TEST(another_building_changes_as_safely) { Play(5); }

TEST(what_varies_stays_rare) {
  // a low limit and phenomena one after another: the limit is reached, and never passed
  World w = Build(kGameSeed);
  DirectorConfig cfg;
  cfg.maxVaried = 3;
  cfg.variationLife = 60;
  Director d(w, 8, cfg);
  int most = 0, settled = 0, last = 0;
  for (int f = 0; f < 10 * 60 * 15; ++f) {
    const Rect& r = w.Region((f / 300 * 7) % w.grid.Count()).rect; // somewhere else every 30 s
    if (f % 40 == 0) d.Trigger((f / 40) % 2 ? "subdivide" : "hollow");
    d.Update(0.1, Camera2D{r.Cx(), r.Cz(), f * 0.02, 1.57}, true);
    d.events.clear();
    int n = 0;
    for (const RegionState& g : w.regions) n += g.archetype != g.home;
    most = std::max(most, n);
    settled += n < last;
    last = n;
  }
  std::printf("    %d commits, at most %d of 72 regions not as built, back to normal %d times\n", d.commits, most, settled);
  CHECK(most == cfg.maxVaried, "at most %d", most);
  CHECK(settled > 3, "%d regions went back", settled);
}

TEST(passages_lead_elsewhere) {
  // through every passage from both ends: in at one mouth, over the seam, out at another passage's
  const World w = Build(kGameSeed);
  World world = w;
  Director d(world, 1);
  const Floor open(w, true);
  int turned = 0, crossed = 0;
  for (const std::string& id : w.PassageIds()) {
    int owner = -1;
    const Passage& p = *w.FindPassage(id, &owner);
    Rect front[2];
    Approaches(p, front);
    std::vector<Solid> all = w.Solids();
    for (const Rect& a : front) for (const Solid& s : all) CHECK(!Overlaps(RectOf(s), Grow(a, -0.2)) || Overlaps(RectOf(s), Grow(Footprint(p), -0.01)), "%s: something stands before a mouth", id.c_str());
    for (int dir : {1, -1}) {
      double ax, az;
      Pose to{};
      ToWorld(p, kSeam - 0.1 * dir, 0, ax, az);
      ToWorld(p, kSeam + 0.1 * dir, 0, to.x, to.z);
      std::string from, dest;
      CHECK(d.CrossSeams(ax, az, to, &from, &dest) && from == id && dest != id, "%s leads somewhere else", id.c_str());
      int there = -1;
      const Passage* q = w.FindPassage(dest, &there);
      CHECK(q && InsideFootprint(*q, to.x, to.z) && there != owner && open.Reach(to.x, to.z), "%s arrives inside %s", id.c_str(), dest.c_str());
      turned += q && q->rot != p.rot;
      ++crossed;
    }
  }
  std::printf("    %d crossings, %d of them turn the player round\n", crossed, turned);
  CHECK(crossed == 8, "%d crossings", crossed);
}

/** Wherever the game puts it, the number can be worked out. */
TEST(the_way_out_can_be_worked_out) {
  std::set<std::string> codes;
  int places = 0, clear = 0, wrong = 0, columns = 0;
  for (uint32_t seed : {kGameSeed, 1u, 2u, 3u, 5u, 8u, 77u, 4242u}) {
    World w = Build(seed);
    const Floor floor(w);
    std::set<std::string> here;
    for (uint32_t pick = 0; pick < 60; ++pick) {
      ChooseExit(w, pick);
      const std::string code = ColumnText(ExitCode(w));
      if (!here.insert(code).second) continue;
      CheckExit(w, floor, "chosen");
      const ColumnNo c = ExitCode(w), d = w.exit.dials;
      clear += c.letter != d.letter && c.number != d.number && d.letter >= 0 && d.letter < 12 && d.number >= 1 && d.number <= 12;
      ++places;
    }
    CHECK(here.size() >= 6, "seed %u: only %zu places", seed, here.size());
    if (seed == kGameSeed) codes = here;
    for (const RegionState& r : w.regions) for (const Pillar& p : r.content.pillars) {
      const int side = p.x > r.rect.Cx() ? 1 : -1;
      ++columns;
      wrong += ColumnText(ColumnNumber(w, r.index, side)) != ColumnText(PlaceNumber(w, r.index, side));
    }
  }
  std::printf("    %d places in 8 buildings, %zu of them in the game's own; %d of %d columns numbered wrong\n", places, codes.size(), wrong, columns);
  CHECK(clear == places, "%d of %d locks start with a dial already right", places - clear, places);
  CHECK(codes.size() >= 12 && wrong > 0, "%zu numbers", codes.size());
}

TEST(the_lock) {
  World w = Build(kGameSeed);
  const ColumnNo code = ExitCode(w);
  const ExitDoor e = ExitDoorOf(w);
  // where one looks: along the wall to the right as one faces the door
  const auto aim = [&](double a, double y, double off, double away = 0) { const double ex = e.x + e.nx * off, ez = e.z - e.nx * away; return ExitAim(w, ex, 1.45, ez, e.x - ex, y - 1.45, e.z - e.nx * a - ez); };
  CHECK(aim(exitdoor::kLetterAt, 1.45, 0.8) == ExitPart::Letter && aim(exitdoor::kNumberAt, 1.45, 0.8) == ExitPart::Number && aim(0.35, 1.02, 0.8) == ExitPart::Lever, "each part in front of one");
  CHECK(aim(exitdoor::kLetterAt, 1.3, 1.2, -0.6) == ExitPart::Letter && aim(exitdoor::kNumberAt, 1.6, 1.2, 0.7) == ExitPart::Number, "and from the side");
  CHECK(aim(-0.45, 1.45, 0.8) == ExitPart::None && aim(0.35, 0.5, 0.8) == ExitPart::None && aim(0.14, 1.45, 2.4) == ExitPart::None, "not beside them, not from afar");
  CHECK(ExitAim(w, e.x + e.nx * 0.8, 1.45, e.z, e.nx, 0, 0) == ExitPart::None && ExitAim(w, e.x - e.nx * 0.8, 1.45, e.z, e.nx, 0, 0) == ExitPart::None, "not with one's back to it, not from behind the wall");
  // a turn round each dial comes back, both ways
  for (const ExitPart p : {ExitPart::Letter, ExitPart::Number}) for (int step : {1, -1}) {
    const ColumnNo was = w.exit.dials;
    std::set<std::string> shown;
    for (int k = 0; k < 12; ++k) { CHECK(TurnExitDial(w, p, step), "turns"); shown.insert(ColumnText(w.exit.dials)); }
    CHECK(shown.size() == 12 && ColumnText(was) == ColumnText(w.exit.dials), "%zu of 12 shown", shown.size());
  }
  CHECK(!TurnExitDial(w, ExitPart::Lever, 1) && !TurnExitDial(w, ExitPart::None, 1), "nothing else turns");
  // the wrong number never opens it, and is spun away to another wrong one
  int opened = 0, near = 0;
  std::set<std::string> left;
  for (int k = 0; k < 500; ++k) {
    const std::string tried = ColumnText(w.exit.dials);
    opened += TryExit(w);
    near += w.exit.dials.letter == code.letter || w.exit.dials.number == code.number;
    left.insert(ColumnText(w.exit.dials));
  }
  CHECK(opened == 0 && near == 0 && w.exit.tries == 500 && left.size() > 60, "opened %d times, %d times half right, %zu numbers", opened, near, left.size());
  CHECK(!PastExit(w, e.x - e.nx * 0.5, e.z), "shut");
  // it runs from the number tried to the one the lock is left with, a notch at a time
  {
    const ColumnNo tried = w.exit.dials;
    CHECK(!TryExit(w), "still wrong");
    ColumnNo last = tried;
    int jumps = 0, turns = 0;
    CHECK(ColumnText(ExitSpin(w, tried, 0)) == ColumnText(tried) && ColumnText(ExitSpin(w, tried, 0.19)) == ColumnText(tried), "stands still at first");
    for (double at = 0; at < 1.2; at += 0.005) {
      const ColumnNo now = ExitSpin(w, tried, at);
      CHECK(now.letter >= 0 && now.letter < 12 && now.number >= 1 && now.number <= 12, "%d %d", now.letter, now.number);
      if (ColumnText(now) == ColumnText(last)) continue;
      ++turns;
      jumps += turns > 1 && ((now.letter - last.letter + 12) % 12 != 1 || (last.number - now.number + 12) % 12 != 1);
      last = now;
    }
    CHECK(turns == 14 && jumps == 0 && ColumnText(last) == ColumnText(w.exit.dials) && ColumnText(ExitSpin(w, tried, kExitSpinTime)) == ColumnText(w.exit.dials), "%d turns, %d jumps, stops on %s", turns, jumps, ColumnText(last).c_str());
    double was = 0;
    for (double at = 0; at < 3; at += 0.01) { const double now = ExitSwing(at); CHECK(now >= was && now <= 1 && now - was < 0.03, "swings evenly"); was = now; }
    CHECK(ExitSwing(0.4) == 0 && ExitSwing(kExitSwingTo) == 1, "from shut to open");
  }
  // one dial right is not enough
  w.exit.dials = {code.letter, code.number % 12 + 1};
  CHECK(!TryExit(w), "only the letter");
  const World shut = w;
  w.exit.dials = code;
  CHECK(TryExit(w) && w.exit.open, "%s opens it", ColumnText(code).c_str());
  CHECK(!TryExit(w) && !TurnExitDial(w, ExitPart::Letter, 1) && aim(0.14, 1.45, 0.8) == ExitPart::None, "and then there is nothing left to do");
  CHECK(PastExit(w, e.x - e.nx * 0.5, e.z) && !PastExit(w, e.x + e.nx * 0.3, e.z) && !PastExit(w, e.x - e.nx * 0.5, e.z + 0.7), "through the door, not before or beside it");
  // saved and loaded as it stands
  for (const World* q : {&shut, static_cast<const World*>(&w)}) {
    World a;
    CHECK(a.Deserialize(q->Serialize()) && a.Serialize() == q->Serialize() && a.exit.open == q->exit.open && a.exit.tries == q->exit.tries && ColumnText(ExitCode(a)) == ColumnText(code) && ColumnText(a.exit.dials) == ColumnText(q->exit.dials), "the lock comes back");
  }
  // saved before there was a way out
  World old;
  const std::string text = w.Serialize();
  CHECK(old.Deserialize(text.substr(0, text.rfind('#') + 1)) && HasExit(old) && !old.exit.open, "an older save gets one");
  CHECK(!old.Deserialize(text.substr(0, text.size() - 4)), "a save cut short is refused");
  World zero;
  StartInfo s;
  BuildStartingWorld(zero, 5, s);
  ChooseExit(zero, 3);
  CHECK(!HasExit(zero) && !TryExit(zero) && ExitAim(zero, 0, 1.45, 0, 1, 0, 0) == ExitPart::None && !PastExit(zero, 0, 0), "none in Level 0");
}

TEST(saves_keep_the_level) {
  World w = Build(77);
  Director d(w, 3);
  for (int f = 0; f < 600; ++f) d.Update(0.1, Camera2D{w.Region(0).rect.Cx(), w.Region(0).rect.Cz(), f * 0.01, 1.57}, true);
  World a; // a Level 0 world takes on whatever level the save holds
  CHECK(a.Deserialize(w.Serialize()), "loads");
  CHECK(a.level == "level1" && a.grid.cols == 6 && a.grid.rows == 12 && a.Digest() == w.Digest() && a.Serialize() == w.Serialize(), "comes back the same");
  CHECK(a.occ.data == w.occ.data, "same occupancy");
  int kept = 0;
  for (const RegionState& r : w.regions) kept += a.Region(r.index).area == r.area && a.Region(r.index).home == r.home;
  CHECK(kept == 72, "areas and kinds: %d of 72", kept);
  World zero;
  StartInfo s;
  BuildStartingWorld(zero, 5, s);
  CHECK(zero.Serialize().compare(0, 5, "YRW1;") == 0, "Level 0 saves keep their format");
  CHECK(a.Deserialize(zero.Serialize()) && a.level == "level0" && a.regions.size() == 64 && a.Digest() == zero.Digest(), "and back to Level 0");
  CHECK(!a.Deserialize("YRW2;level1;0;12;5;") && !a.Deserialize("YRW9;"), "broken saves are refused");
}

TEST(same_seed_same_building) {
  CHECK(Build(9).Digest() == Build(9).Digest(), "same");
  CHECK(Build(9).Digest() != Build(10).Digest(), "different");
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
