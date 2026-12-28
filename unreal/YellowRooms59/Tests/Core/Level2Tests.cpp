// Tests for the maps of the later levels (YRPlan, YRPlanLight) and for Level 2's layout (YRPipes):
// outlines cut without losing floor, walls exactly where open floor ends, a level that can be walked from
// end to end, folded passages that carry on unseen, circuits, the wire to the far lamp, and what lamps light.
#include "Core/YRPipes.h"
#include "Core/YRPlanLight.h"
#include "Core/YRRng.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <queue>
#include <set>
#include <string>
#include <vector>

using namespace yr;
using pipes::Level;
using plan::P2;
using plan::Plan;
using plan::Poly;

static int gFails = 0, gChecks = 0;
#define CHECK(cond, ...) do { ++gChecks; if (!(cond)) { ++gFails; std::printf("    FAIL %s:%d: %s  ", __FILE__, __LINE__, #cond); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

struct TestCase { const char* name; std::function<void()> fn; };
static std::vector<TestCase>& Tests() { static std::vector<TestCase> t; return t; }
struct Reg { Reg(const char* n, std::function<void()> f) { Tests().push_back({n, f}); } };
#define TEST(name) static void name(); static Reg reg_##name(#name, name); static void name()

static constexpr double kPi = 3.14159265358979323846;
static constexpr double kBody = 0.32; // the player's radius

/** The game's own level and two others. */
static const std::vector<Level>& Samples() {
  static std::vector<Level> all;
  if (!all.empty()) return all;
  all.resize(3);
  const uint32_t seeds[] = {20190513u, 7u, 4242u};
  for (size_t k = 0; k < 3; ++k) CHECK(pipes::Build(all[k], seeds[k]), "level, seed %u", seeds[k]);
  return all;
}
static P2 OpenPoint(const Plan& m, Rng& r, double clear) {
  for (;;) { const P2 q{r.Range(1, m.w - 1), r.Range(1, m.d - 1)}; if (m.FloorAt(q) >= 0 && m.Clear(q, clear + 0.01) >= clear) return q; }
}

TEST(cutting_loses_nothing) {
  Rng r(5);
  int lost = 0, twice = 0, area = 0;
  for (int t = 0; t < 4000; ++t) {
    const Poly a = plan::Oblong({0, 0}, r.Range(1, 9), r.Range(1, 9), r.Range(0, 3));
    // half of them share a line with it, as a tunnel's end and the junction there do
    Poly b;
    if (r.Chance(.5)) b = plan::Regular({r.Range(-4, 4), r.Range(-4, 4)}, r.Range(.4, 4), 3 + r.Int(8), r.Range(0, 6));
    else { const P2 e = plan::Unit(a[1] - a[0]); const double w = plan::Length(a[2] - a[1]); b = plan::Regular(e * r.Range(-3, 3), w / 2, 8, std::atan2(e.z, e.x)); }
    const std::vector<Poly> left = plan::Without(a, b);
    double sum = 0;
    for (const Poly& p : left) sum += plan::Area(p);
    for (int k = 0; k < 12; ++k) {
      const P2 q{r.Range(-5, 5), r.Range(-5, 5)};
      if (!plan::Inside(a, q, -.003)) continue;
      int in = 0;
      for (const Poly& p : left) in += plan::Inside(p, q);
      if (plan::Inside(b, q, -.003)) { twice += in > 0; continue; }
      if (plan::Inside(b, q, .003)) continue;
      lost += in == 0;
      twice += in > 1;
    }
    area += sum > plan::Area(a) + 1e-6;
  }
  CHECK(lost == 0 && twice == 0 && area == 0, "%d points lost, %d covered twice or not cut, %d grew", lost, twice, area);
}

TEST(floors_covered_once) {
  for (const Level& l : Samples()) {
    Rng r(3);
    int none = 0, twice = 0;
    for (int k = 0; k < 12000; ++k) {
      const P2 q = OpenPoint(l.map, r, .01);
      int in = 0;
      for (const Poly& p : l.map.Showing(l.map.FloorAt(q))) in += plan::Inside(p, q);
      none += in == 0;
      twice += in > 1;
    }
    CHECK(none == 0 && twice == 0, "seed %u: %d points without floor, %d with two", l.seed, none, twice);
  }
}

TEST(walls_where_floor_ends) {
  for (const Level& l : Samples()) {
    const Plan& m = l.map;
    int front = 0, behind = 0, tilt = 0;
    for (const plan::Side& s : m.sides) {
      const P2 mid = (s.a + s.b) * .5;
      if (plan::Length(s.b - s.a) < .02) continue;
      if (m.Ray(mid + s.n * .001, s.n, 1) < .02) continue; // a crack one cannot see into
      const double f = m.HeightAt(mid + s.n * .005), b = m.HeightAt(mid - s.n * .005);
      front += std::abs(f - s.y1) > 1e-6 && std::abs(m.HeightAt(mid + s.n * .0005) - s.y1) > 1e-6; // a doorway may end a hair before a wall
      behind += std::abs(b - s.y0) > 1e-6;
      tilt += std::abs(plan::Dot(s.n, s.b - s.a)) > 1e-6 || plan::Dot(plan::Left(plan::Unit(s.b - s.a)), s.n) < .999;
    }
    CHECK(front == 0 && behind == 0 && tilt == 0, "seed %u: %d walls without their room, %d without a back, %d turned wrongly", l.seed, front, behind, tilt);
    // a ray stops where the open floor does
    Rng r(9);
    int off = 0;
    double worst = 0;
    for (int k = 0; k < 6000; ++k) {
      const P2 q = OpenPoint(m, r, .05);
      const double a = r.Range(0, 2 * kPi);
      const P2 d{std::cos(a), std::sin(a)};
      const double hit = m.Ray(q, d, 30);
      double t = 0;
      while (t < 30 && m.FloorAt(q + d * t) >= 0) t += .004;
      // a corner clipped by less than the step is no hit for the march
      const double gap = t - hit;
      if (gap < -.01) ++off;
      else if (gap > .02 && m.FloorAt(q + d * (hit + 1e-4)) >= 0 && m.Clear(q + d * hit, .1) > .01) ++off;
      worst = std::max(worst, std::min(gap, .02));
    }
    CHECK(off == 0, "seed %u: %d rays go through walls or stop short", l.seed, off);
  }
}

TEST(the_map_is_large_and_varied) {
  for (const Level& l : Samples()) {
    const Plan& m = l.map;
    CHECK(m.w == 500 && m.d == 500, "size");
    double open = 0;
    std::set<int> angles;
    for (size_t k = 0; k < m.shapes.size(); ++k) if (!m.shapes[k].solid) for (const Poly& p : m.Showing(static_cast<int>(k))) open += plan::Area(p);
    for (const plan::Side& s : m.sides) if (plan::Length(s.b - s.a) > 1) { const P2 e = plan::Unit(s.b - s.a); angles.insert(static_cast<int>(std::lround(std::remainder(std::atan2(e.z, e.x), kPi / 2) * 180 / kPi))); }
    int kinds[5] = {};
    for (const pipes::Room& o : l.rooms) if (o.kind >= pipes::Boiler && o.kind <= pipes::Brick) ++kinds[o.kind - pipes::Boiler];
    std::printf("    seed %u: %.0f m2 of floor, %zu rooms, %zu lamps, %zu machines and stores, walls at %zu angles\n", l.seed, open, l.rooms.size(), m.lamps.size(), m.props.size(), angles.size());
    CHECK(open > 70000 && open < 120000, "%.0f m2", open);
    CHECK(angles.size() > 30, "walls at only %zu angles", angles.size());
    for (int k : kinds) CHECK(k >= 15, "a kind of room there is hardly any of (%d)", k);
    for (const plan::Side& s : m.sides) CHECK(std::min(std::min(s.a.x, s.b.x), std::min(s.a.z, s.b.z)) > .3 && std::max(std::max(s.a.x, s.b.x), std::max(s.a.z, s.b.z)) < 499.7, "a wall on the edge of the map");
  }
}

/** Where a person fits, on a grid of 0.2 m: the door and its lamp can be reached on foot without the folded passages, and all the rest with them. */
TEST(it_can_be_walked) {
  constexpr int n = 2500;
  constexpr double h = .2;
  for (const Level& l : Samples()) {
    const Plan& m = l.map;
    std::vector<uint8_t> walk(static_cast<size_t>(n) * n);
    for (int j = 0; j < n; ++j) for (int i = 0; i < n; ++i) { const P2 q{(i + .5) * h, (j + .5) * h}; walk[static_cast<size_t>(j) * n + i] = m.FloorAt(q) >= 0 && m.Clear(q, kBody) >= kBody; }
    const auto block = [&](const Poly& p) {
      double x0 = 1e9, z0 = 1e9, x1 = -1e9, z1 = -1e9;
      for (P2 q : p) { x0 = std::min(x0, q.x); x1 = std::max(x1, q.x); z0 = std::min(z0, q.z); z1 = std::max(z1, q.z); }
      for (int j = std::max(0, static_cast<int>(z0 / h)); j <= std::min(n - 1, static_cast<int>(z1 / h)); ++j)
        for (int i = std::max(0, static_cast<int>(x0 / h)); i <= std::min(n - 1, static_cast<int>(x1 / h)); ++i)
          if (plan::Inside(p, {(i + .5) * h, (j + .5) * h})) walk[static_cast<size_t>(j) * n + i] = 0;
    };
    for (const plan::Prop& p : m.props) block(p.Foot(kBody));
    for (const plan::Fold& f : m.folds) block(plan::Oblong({f.x, f.z}, .8, 2, f.turn));
    std::vector<uint8_t> got(walk.size());
    std::queue<int> q;
    const auto At = [&](double x, double z) { return static_cast<int>(z / h) * n + static_cast<int>(x / h); };
    const int s = At(l.start.x, l.start.z);
    CHECK(walk[static_cast<size_t>(s)], "seed %u: the start is blocked", l.seed);
    got[static_cast<size_t>(s)] = 1;
    q.push(s);
    const auto spread = [&] { while (!q.empty()) { const int k = q.front(); q.pop(); for (int d : {-1, 1, -n, n}) { const size_t o = static_cast<size_t>(k + d); if (o < walk.size() && walk[o] && !got[o]) { got[o] = 1; q.push(k + d); } } } };
    const auto share = [&] { long all = 0, in = 0; for (size_t k = 0; k < walk.size(); ++k) { all += walk[k]; in += got[k]; } return static_cast<double>(in) / static_cast<double>(all); };
    spread();
    const double alone = share();
    CHECK(alone > .98, "seed %u: %.3f without the folded passages", l.seed, alone);
    const auto reached = [&](double x, double z, double within) { const int e = static_cast<int>(within / h); for (int v = -e; v <= e; ++v) for (int u = -e; u <= e; ++u) { const int k = At(x, z) + v * n + u; if (k >= 0 && k < n * n && got[static_cast<size_t>(k)]) return true; } return false; };
    CHECK(reached(l.door.x, l.door.z, .8), "seed %u: the door", l.seed);
    const plan::Lamp& key = m.lamps[static_cast<size_t>(l.keyLamp)];
    CHECK(reached(key.x, key.z, .4), "seed %u: the lamp of the lock", l.seed);
    for (int t = 0; t < 4; ++t) // out of the other passage of each pair whose near half has been reached
      for (const plan::Fold& f : m.folds) for (double e : {-1.0, 1.0}) {
        const P2 a = plan::FromFold(f, {e * -.7, 0}), b = plan::FromFold(m.folds[static_cast<size_t>(f.to)], {e * .7, 0});
        if (!reached(a.x, a.z, .3) || got[static_cast<size_t>(At(b.x, b.z))]) continue;
        got[static_cast<size_t>(At(b.x, b.z))] = 1;
        q.push(At(b.x, b.z));
        spread();
      }
    std::printf("    seed %u: %.2f %% of the floor a person fits on can be walked to, %.2f %% without the folded passages\n", l.seed, 100 * share(), 100 * alone);
    CHECK(share() > .985, "seed %u: %.3f", l.seed, share());
    int no = 0;
    for (const plan::Fold& f : m.folds) for (double e : {-1.0, 1.0}) { const P2 o = plan::FromFold(f, {e * -plan::kFoldMouth + e * .4, -plan::kFoldPitch * e}); no += !reached(o.x, o.z, .6); }
    CHECK(no == 0, "seed %u: %d mouths of folded passages cannot be reached", l.seed, no);
    int shut = 0;
    for (const pipes::Room& o : l.rooms) { bool any = false; for (double u = -.4; u < .5 && !any; u += .1) for (double v = -.4; v < .5 && !any; v += .1) { const P2 e = P2{std::cos(o.turn), std::sin(o.turn)}, w = o.at + e * (u * o.w) + plan::Left(e) * (v * o.d); any = got[static_cast<size_t>(At(w.x, w.z))]; } shut += !any; if (!any) std::printf("      shut: room kind %d at %.1f %.1f, %.1f x %.1f\n", o.kind, o.at.x, o.at.z, o.w, o.d); }
    CHECK(shut <= 2, "seed %u: %d rooms cannot be entered", l.seed, shut);
  }
}

TEST(folded_passages) {
  for (const Level& l : Samples()) {
    const Plan& m = l.map;
    CHECK(m.folds.size() == 28, "%zu folded passages", m.folds.size());
    int near = 0;
    for (size_t k = 0; k < m.folds.size(); ++k) {
      const plan::Fold& f = m.folds[k];
      CHECK(f.to >= 0 && f.to != static_cast<int>(k) && m.folds[static_cast<size_t>(f.to)].to == static_cast<int>(k), "pairs");
      const plan::Fold& g = m.folds[static_cast<size_t>(f.to)];
      near += std::hypot(f.x - g.x, f.z - g.z) < 60;
      // from anywhere within a step of its middle nothing but the passage itself can be seen
      for (double u : {-.5, 0.0, .5}) for (double v : {-.4, 0.0, .4}) for (int a = 0; a < 180; ++a) {
        const P2 q = plan::FromFold(f, {u, v}), d{std::cos(a * kPi / 90), std::sin(a * kPi / 90)};
        const P2 end = plan::ToFold(f, q + d * m.Ray(q, d, 40));
        if (std::abs(end.x) > plan::kFoldTurn + plan::kFoldWidth / 2 + .01 || std::abs(end.z) > plan::kFoldHalfV + .01) { CHECK(false, "seed %u fold %zu is open to the outside at %.2f %.2f", l.seed, k, end.x, end.z); a = 180; }
      }
      // walked through at an angle, backwards too: the way on is the same, in the other one
      for (double way : {-1.0, 1.0}) for (double lean : {-.3, 0.0, .3}) {
        const P2 a = plan::FromFold(f, {-.05 * way, .2}), b = plan::FromFold(f, {.05 * way, .2 + lean * .1});
        const P2 see = plan::FromFold(f, {.05 * way + .8, .2 + lean * .1 + .6});
        plan::Pose p{b.x, b.z, plan::YawOf(see - b)};
        CHECK(m.CrossFold(a, p) == static_cast<int>(k), "crossing");
        const P2 on = plan::ToFold(g, {p.x, p.z}), look = plan::ToFold(g, P2{p.x, p.z} + plan::Facing(p.yaw)) - on;
        CHECK(std::abs(on.x - .05 * way) < 1e-9 && std::abs(on.z - .2 - lean * .1) < 1e-9 && std::abs(look.x - .8) < 1e-6 && std::abs(look.z - .6) < 1e-6, "carried to %.3f %.3f looking %.3f %.3f", on.x, on.z, look.x, look.z);
        plan::Pose stay{a.x, a.z, 0};
        CHECK(m.CrossFold(a, stay) == -1, "standing still is no crossing");
      }
    }
    CHECK(near == 0, "%d lead next door", near);
    // the step over the line does not carry anyone back
    const P2 a = plan::FromFold(m.folds[0], {-.05, 0}), b = plan::FromFold(m.folds[0], {.05, 0});
    plan::Pose p{b.x, b.z, 0};
    m.CrossFold(a, p);
    const P2 e = plan::FromFold(m.folds[static_cast<size_t>(m.folds[0].to)], {.1, 0});
    plan::Pose on{e.x, e.z, 0};
    CHECK(m.CrossFold({p.x, p.z}, on) == -1, "once only");
  }
}

/** Where a pipe bends, both its lengths know of each other, and are as thick as each other. */
TEST(pipes_go_on_round_corners) {
  for (const Level& s : Samples()) {
    size_t joined = 0, bends = 0;
    int bad = 0;
    for (size_t k = 0; k < s.pipes.size(); ++k)
      for (bool end : {false, true}) {
        const pipes::Pipe& p = s.pipes[k];
        const int on = end ? p.onB : p.onA;
        bends += end ? p.bendB : p.bendA;
        if (on < 0) continue;
        ++joined;
        if (on >= static_cast<int>(s.pipes.size()) || on == static_cast<int>(k)) { ++bad; continue; }
        const pipes::Pipe& o = s.pipes[static_cast<size_t>(on)];
        const pipes::V3 q = end ? p.b : p.a;
        const auto meets = [&](const pipes::V3& v) { return std::abs(v.x - q.x) + std::abs(v.y - q.y) + std::abs(v.z - q.z) < 2e-4; };
        const bool back = (o.onA == static_cast<int>(k) && meets(o.a)) || (o.onB == static_cast<int>(k) && meets(o.b));
        bad += !back || o.r != p.r;
      }
    CHECK(bad == 0, "%d ends go on in a length that knows nothing of it", bad);
    CHECK(joined > bends / 2 && joined % 2 == 0, "%zu of %zu bends have found the length they go on in", joined, bends);
  }
}

TEST(circuits_and_the_way_out) {
  for (const Level& l : Samples()) {
    const Plan& m = l.map;
    pipes::Fuses none, one;
    CHECK(!pipes::DoorFree(l, none), "the door is held");
    int folds = 0, most = 0, fewest = 1000;
    for (size_t k = 0; k < m.lamps.size(); ++k) { folds += m.lamps[k].zone < 0; CHECK(pipes::Live(l, none, static_cast<int>(k)) == (static_cast<int>(k) != l.behind), "all lamps have current but the one behind the door"); }
    CHECK(folds == 3 * static_cast<int>(m.folds.size()) + 1, "%d lamps of their own", folds);
    Rng r(8);
    for (int t = 0; t < 60; ++t) {
      const int k = r.Int(static_cast<int>(m.lamps.size()));
      if (m.lamps[static_cast<size_t>(k)].zone < 0 || k == l.keyLamp) continue;
      one.out = {k};
      int dark = 0;
      double far = 0;
      for (size_t o = 0; o < m.lamps.size(); ++o) if (static_cast<int>(o) != l.behind && !pipes::Live(l, one, static_cast<int>(o))) { ++dark; far = std::max(far, std::hypot(m.lamps[o].x - m.lamps[static_cast<size_t>(k)].x, m.lamps[o].z - m.lamps[static_cast<size_t>(k)].z)); }
      most = std::max(most, dark);
      fewest = std::min(fewest, dark);
      CHECK(dark >= 1 && dark <= 8 && far < 53, "lamp %d darkens %d as far as %.0f m", k, dark, far);
      CHECK(!pipes::DoorFree(l, one), "lamp %d opens the door", k);
    }
    one.out = {l.keyLamp};
    CHECK(pipes::DoorFree(l, one) && pipes::Live(l, one, l.behind), "without its lamp the door is there, and light behind it");
    int dark = 0, district = 0;
    for (size_t o = 0; o < m.lamps.size(); ++o) { dark += !pipes::Live(l, one, static_cast<int>(o)); district += m.lamps[o].zone >= 0 && l.DistrictOf(static_cast<int>(o)) == l.DistrictOf(l.keyLamp); }
    CHECK(dark == district && district > 20, "%d of the %d lamps of its district go dark", dark, district);
    one.Turn(l.keyLamp);
    CHECK(one.out.empty() && !pipes::DoorFree(l, one), "put back");
    const plan::Lamp& key = m.lamps[static_cast<size_t>(l.keyLamp)];
    const double away = std::hypot(key.x - l.door.x, key.z - l.door.z), start = std::hypot(l.start.x - l.door.x, l.start.z - l.door.z);
    std::printf("    seed %u: the door is %.0f m from the start, its lamp %.1f m from it, %.0f m of wire lead there; other lamps darken %d to %d\n", l.seed, start, away, l.wireLength, fewest, most);
    CHECK(l.wireLength > 120 && l.wireLength < 420, "%.0f m of wire", l.wireLength);
    CHECK(away < 2.2 && m.Sees({key.x, key.z}, {l.door.x, l.door.z}) && start > 50, "seed %u: %.1f m from its lamp, %.0f m from the start", l.seed, away, start);
    const P2 wide = l.place.b - l.place.a, mid = (l.place.a + l.place.b) * .5;
    CHECK(std::abs(plan::Length(wide) - 1.3) < 1e-6 && m.FloorAt(mid + l.place.n * .1) >= 0 && m.HeightAt(mid + l.place.n * .1) == pipes::kTunnelHeight && std::abs(m.HeightAt(mid - l.place.n * .1) - l.place.h) < 1e-6, "seed %u: its place in the wall", l.seed);
    CHECK(m.FloorAt({l.door.x + .2 * std::cos(l.door.turn), l.door.z + .2 * std::sin(l.door.turn)}) >= 0, "a way behind the door");
    // the way out counts from well inside the dark, where a person still fits, and from nowhere else
    const auto through = [&](double in) { return plan::P2{l.door.x + in * std::cos(l.door.turn), l.door.z + in * std::sin(l.door.turn)}; };
    CHECK(!pipes::PastDoor(l, through(-.5).x, through(-.5).z) && !pipes::PastDoor(l, through(.9).x, through(.9).z), "not before the door, nor in its frame");
    CHECK(pipes::PastDoor(l, through(1.8).x, through(1.8).z) && m.Clear(through(1.8), 1) > .45, "but behind it");
    CHECK(!pipes::PastDoor(l, l.start.x, l.start.z), "not at the start");
    for (const pipes::Room& room : l.rooms) CHECK(!pipes::PastDoor(l, room.at.x, room.at.z), "nor in a room");
  }
}

TEST(wires) {
  for (const Level& l : Samples()) {
    const Plan& m = l.map;
    CHECK(l.wires.size() >= 9, "%zu wires", l.wires.size());
    CHECK(l.wires[0].lamp == l.keyLamp, "the first leads to the door's lamp");
    const pipes::V3 &a = l.wires[0].at.front(), &b = l.wires[0].at.back();
    const plan::Lamp& key = m.lamps[static_cast<size_t>(l.keyLamp)];
    const P2 from = P2{a.x, a.z} - P2{l.start.x, l.start.z};
    CHECK(plan::Length(from) < 2.6 && plan::Dot(plan::Unit(from), plan::Facing(l.start.yaw)) > .95 && a.y < 1.4 && std::hypot(b.x - key.x, b.z - key.z) < .05, "from before the start to the lamp");
    int beside = 0;
    for (size_t k = 0; k < l.wires.size(); ++k) {
      const pipes::Wire& w = l.wires[k];
      CHECK(k == 0 || w.bracket != l.wires[0].bracket, "wire %zu hangs on the first one's brackets", k);
      CHECK(w.bracket >= 0 && w.bracket < pipes::kBracketShapes, "bracket");
      int inside = 0;
      bool with = false;
      for (size_t p = 1; p < w.at.size(); ++p) {
        const P2 u{w.at[p - 1].x, w.at[p - 1].z}, v{w.at[p].x, w.at[p].z};
        const double len = plan::Length(v - u);
        for (double t = .02; t < len - .02; t += .1) inside += m.FloorAt(u + plan::Unit(v - u) * t) < 0;
        for (size_t e = 1; k && !with && e < l.wires[0].at.size(); ++e) with = len > 3 && plan::SegmentDistance((u + v) * .5, {l.wires[0].at[e - 1].x, l.wires[0].at[e - 1].z}, {l.wires[0].at[e].x, l.wires[0].at[e].z}) < 1.2;
        CHECK((w.at[p].y > 1.95 || (k == 0 && p == 0)) && w.at[p].y < 2.3, "wire %zu at %.2f m", k, w.at[p].y);
      }
      beside += with;
      CHECK(inside == 0, "seed %u: wire %zu runs through a wall for %d samples", l.seed, k, inside);
    }
    CHECK(beside >= 4, "seed %u: only %d others run beside the first", l.seed, beside);
  }
}

TEST(lamps_in_reach) {
  for (const Level& l : Samples()) {
    int missed = 0, tried = 0, clash = 0;
    for (size_t k = 0; k < l.map.lamps.size(); ++k) {
      const plan::Lamp& p = l.map.lamps[k];
      CHECK(l.map.FloorAt({p.x, p.z}) >= 0 && p.y < l.map.HeightAt({p.x, p.z}) - .2, "lamp %zu hangs in the open", k);
      for (double t = -.6; t <= .61; t += .3) clash += l.map.FloorAt({p.x + t * std::cos(p.turn), p.z + t * std::sin(p.turn)}) < 0;
      if (!p.within) continue;
      ++tried;
      const pipes::V3 eye{p.x + .5 * std::cos(p.turn + .6), 1.45, p.z + .5 * std::sin(p.turn + .6)};
      const double dx = p.x - eye.x, dy = p.y - eye.y, dz = p.z - eye.z, n = std::sqrt(dx * dx + dy * dy + dz * dz);
      missed += pipes::LampAimedAt(l, eye, {dx / n, dy / n, dz / n}) != static_cast<int>(k);
      CHECK(pipes::LampAimedAt(l, eye, {dx / n, -dy / n, dz / n}) < 0, "looking at the floor");
    }
    CHECK(missed == 0 && clash == 0, "seed %u: %d of %d lamps cannot be aimed at, %d ends in walls", l.seed, missed, tried, clash);
    CHECK(l.map.lamps[static_cast<size_t>(l.keyLamp)].within, "the lamp before the door is in reach");
  }
}

TEST(chunks_hold_everything) {
  for (const Level& l : Samples()) {
    const Plan& m = l.map;
    size_t shapes = 0, sides = 0, lamps = 0, props = 0, pipesIn = 0, open = 0;
    for (const plan::Shape& s : m.shapes) open += !s.solid;
    for (size_t k = 0; k < m.chunks.size(); ++k) { shapes += m.chunks[k].shapes.size(); sides += m.chunks[k].sides.size(); lamps += m.chunks[k].lamps.size(); props += m.chunks[k].props.size(); pipesIn += l.dressing[k].pipes.size(); }
    CHECK(shapes == open && sides == m.sides.size() && lamps == m.lamps.size() && props == m.props.size() && pipesIn == l.pipes.size(), "each thing once");
    // what can be seen belongs to a chunk that Around names
    Rng r(12);
    int missing = 0;
    size_t most = 0;
    double slow = 0;
    for (int t = 0; t < 250; ++t) {
      const P2 q = OpenPoint(m, r, .4);
      const auto t0 = std::chrono::steady_clock::now();
      const std::vector<int> in = m.Around(q, 12, 45);
      slow = std::max(slow, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
      most = std::max(most, in.size());
      for (int k = 0; k < 40; ++k) {
        const double a = r.Range(0, 2 * kPi);
        const P2 d{std::cos(a), std::sin(a)};
        const double to = m.Ray(q, d, 45);
        const int s = m.FloorAt(q + d * (to * r.Range(.1, .98)));
        missing += s >= 0 && !std::binary_search(in.begin(), in.end(), m.ChunkOf(s));
      }
    }
    std::printf("    seed %u: at most %zu chunks at once, worked out in %.1f ms\n", l.seed, most, slow);
    CHECK(missing <= 5, "seed %u: %d of 10000 places in view belong to a chunk left out", l.seed, missing);
    CHECK(most < 40 && slow < 30, "%zu chunks, %.1f ms", most, slow);
  }
}

TEST(what_lamps_light) {
  const Level& l = Samples()[0];
  const Plan& m = l.map;
  plan::LampField field(9);
  Rng r(21);
  int leaks = 0, unlit = 0, most = 0;
  double slowGet = 0, slowLook = 0;
  for (size_t k = 0; k < m.lamps.size(); ++k) {
    const auto t0 = std::chrono::steady_clock::now();
    const plan::LampReach& e = field.Get(m, static_cast<int>(k));
    slowGet = std::max(slowGet, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
    const P2 at{m.lamps[k].x, m.lamps[k].z};
    for (int t = 0; t < 12; ++t) { // no open floor hides inside the radius said to be free of leaks
      const double a = r.Range(0, 2 * kPi), d = r.Range(0, std::max(0.0, e.leakR - .35));
      const P2 q = at + P2{std::cos(a), std::sin(a)} * d;
      leaks += m.FloorAt(q) >= 0 && !m.Sees(at, q) && m.Clear(q, .3) > .12;
    }
  }
  int points = 0, places = 0;
  while (places < 250) {
    const P2 eye = OpenPoint(m, r, .4);
    const double yaw = r.Range(-3.1, 3.1);
    ++places;
    const auto t0 = std::chrono::steady_clock::now();
    field.Look(m, eye, yaw, 1.5708, 40);
    slowLook = std::max(slowLook, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
    std::vector<int> used;
    int count = 0;
    for (size_t k = 0; k < m.lamps.size(); ++k) if (std::hypot(m.lamps[k].x - eye.x, m.lamps[k].z - eye.z) < 45) { const bool on = field.Lights(*field.Find(static_cast<int>(k))); used.push_back(on ? static_cast<int>(k) : -1 - static_cast<int>(k)); count += on; }
    most = std::max(most, count);
    // floor in view that a lamp left out would light
    for (int t = 0; t < 60; ++t) {
      const double a = yaw + r.Range(-.78, .78);
      const P2 d = plan::Facing(a), q = eye + d * (m.Ray(eye, d, 38) * std::sqrt(r.Range(0, 1)) * .98);
      ++points;
      for (int k : used) if (k < 0) { const plan::Lamp& p = m.lamps[static_cast<size_t>(-1 - k)]; if (std::hypot(p.x - q.x, p.z - q.z) < 8 && m.Sees({p.x, p.z}, q)) { ++unlit; break; } }
    }
  }
  std::printf("    at most %d lamps light what is in view; one lamp %.2f ms, a look %.2f ms at most; %d of %d places in view miss a lamp\n", most, slowGet, slowLook, unlit, points);
  CHECK(leaks < 20, "%d places are lit through a wall", leaks);
  CHECK(unlit < points / 200, "%d of %d places in view miss a lamp", unlit, points);
  CHECK(slowGet < 20 && slowLook < 60, "%.1f ms, %.1f ms", slowGet, slowLook);
}

TEST(the_same_every_time) {
  const auto t0 = std::chrono::steady_clock::now();
  Level again;
  CHECK(pipes::Build(again, Samples()[0].seed), "again");
  const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  const Level& l = Samples()[0];
  bool same = again.map.sides.size() == l.map.sides.size() && again.map.lamps.size() == l.map.lamps.size() && again.pipes.size() == l.pipes.size() && again.keyLamp == l.keyLamp;
  for (size_t k = 0; same && k < l.map.lamps.size(); ++k) same = again.map.lamps[k].x == l.map.lamps[k].x && again.map.lamps[k].zone == l.map.lamps[k].zone;
  for (size_t k = 0; same && k < l.pipes.size(); ++k) same = again.pipes[k].a.x == l.pipes[k].a.x && again.pipes[k].r == l.pipes[k].r;
  CHECK(same, "two builds of one seed differ");
  CHECK(pipes::Print(again) == pipes::Print(l) && pipes::Print(l) != pipes::Print(Samples()[1]), "its print");
  std::printf("    %.2f s\n", s);
  CHECK(s < 6, "%.1f s", s);
}

TEST(other_seeds) {
  for (uint32_t seed : {1u, 2u, 99u, 1234567u}) { Level l; CHECK(pipes::Build(l, seed), "seed %u", seed); }
}

int main(int argc, char** argv) {
  int failed = 0, run = 0;
  for (const TestCase& t : Tests()) {
    if (argc > 1 && !std::strstr(t.name, argv[1])) continue;
    const int before = gFails;
    const auto t0 = std::chrono::steady_clock::now();
    std::printf("[ RUN  ] %s\n", t.name);
    std::fflush(stdout);
    t.fn();
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    ++run;
    if (gFails != before) ++failed;
    std::printf("[ %s ] %s (%.0f ms)\n", gFails == before ? " OK " : "FAIL", t.name, ms);
  }
  std::printf("\n%d tests, %d checks, %d failed checks, %d failed tests\n", run, gChecks, gFails, failed);
  return failed ? 1 : 0;
}
