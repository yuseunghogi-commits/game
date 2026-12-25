// Tests for Level 5, Tansy Cross (YRMall): the map every plan level must be, what faces its ways, its four
// ages and what each of them opens, going round the Well, the two handles, and the way out.
#include "PlanChecks.h"

#include <map>

#include "Core/YRMall.h"

using namespace planchecks;
using yr::mall::Bar;
using yr::mall::Level;
using yr::mall::State;
using yr::mall::V3;
namespace mall = yr::mall;
namespace plan = yr::plan;

/** The game's own mall and another. */
static const std::vector<Level>& Samples() {
  static std::vector<Level> all;
  if (!all.empty()) return all;
  all.resize(2);
  const uint32_t seeds[] = {20190513u, 7u};
  for (size_t k = 0; k < 2; ++k) CHECK(mall::Build(all[k], seeds[k]), "level, seed %u", seeds[k]);
  return all;
}
static bool Flat(const plan::Prop&) { return false; }
static int KindAt(const Level& l, P2 q) { const int s = l.map.FloorAt(q); return s < 0 ? -1 : l.map.shapes[static_cast<size_t>(s)].kind; }

TEST(floors_covered_once) { for (const Level& l : Samples()) FloorsOnce(l.map, l.seed); }
TEST(walls_where_floor_ends) { for (const Level& l : Samples()) WallsWhereFloorEnds(l.map, l.seed); }
TEST(folded_passages) { for (const Level& l : Samples()) FoldedPassages(l.map, l.seed, 14, 60); }
TEST(chunks_hold_everything) {
  for (const Level& l : Samples()) {
    ChunksHoldAll(l.map, l.seed, 45, 40);
    size_t n[6] = {};
    for (const mall::Dressing& d : l.dressing) { n[0] += d.openings.size(); n[1] += d.signs.size(); n[2] += d.shuts.size(); n[3] += d.skies.size(); n[4] += d.lines.size(); n[5] += d.medals.size(); }
    CHECK(n[0] == l.openings.size() && n[1] == l.signs.size() && n[2] == l.shuts.size() && n[3] == l.skies.size() && n[4] == l.lines.size() && n[5] == l.medals.size(), "each doorway, sign, front, window, line and picture once");
  }
}

TEST(the_mall_is_large_and_varied) {
  for (const Level& l : Samples()) {
    const Plan& m = l.map;
    double open = 0;
    int kinds[mall::WayOut + 1] = {};
    for (size_t k = 0; k < m.shapes.size(); ++k) {
      if (m.shapes[k].solid) continue;
      double a = 0;
      for (const Poly& p : m.Showing(static_cast<int>(k))) a += plan::Area(p);
      open += a;
      kinds[m.shapes[k].kind] += a > 1.5;
    }
    std::set<int> angles, names;
    for (const plan::Side& s : m.sides) if (plan::Length(s.b - s.a) > 1) { const P2 e = plan::Unit(s.b - s.a); angles.insert(static_cast<int>(std::lround(std::remainder(std::atan2(e.z, e.x), kPi / 2) * 180 / kPi))); }
    for (const mall::Sign& s : l.signs) names.insert(s.name);
    int shut[4] = {};
    for (const mall::Shut& s : l.shuts) ++shut[static_cast<int>(s.kind)];
    std::printf("    seed %u: %.0f m2 of floor, %d rooms (%d shops, %d stores, %d odd), %zu doorways, %zu signs, %d rollers, %d windows, %d boarded, %d walls of posters, %zu windows above, %zu lamps, %zu things, %zu folded passages\n",
                l.seed, open, l.rooms, kinds[mall::Shop], kinds[mall::Stock], kinds[mall::Odd], l.openings.size(), l.signs.size(), shut[0], shut[1], shut[2], shut[3], l.skies.size(), m.lamps.size(), m.props.size(), m.folds.size());
    CHECK(m.w == 520 && m.d == 340 && open > 130000 && l.rooms > 3000, "size: %.0f m2, %d rooms", open, l.rooms);
    CHECK(kinds[mall::Shop] > 1300 && kinds[mall::Stock] > 900 && kinds[mall::Odd] > 150 && kinds[mall::Market] >= 4 && kinds[mall::Food] >= 4 && kinds[mall::Cinema] >= 1 && kinds[mall::Patio] >= 5 && kinds[mall::Well] == 1, "every kind of place");
    CHECK(shut[0] > 500 && shut[1] > 500 && shut[2] > 120 && shut[3] > 200 && l.signs.size() > 2000 && names.size() == static_cast<size_t>(mall::kNames), "%zu names", names.size());
    CHECK(angles.size() > 30, "walls at only %zu angles", angles.size());
    for (const plan::Side& s : m.sides) CHECK(std::min(std::min(s.a.x, s.b.x), std::min(s.a.z, s.b.z)) > .3 && std::max(s.a.x, s.b.x) < m.w - .3 && std::max(s.a.z, s.b.z) < m.d - .3, "a wall on the edge of the map");
    int none = 0;
    for (size_t k = 0; k < m.shapes.size(); ++k) if (!m.shapes[k].solid && m.shapes[k].kind == mall::Shop) none += l.tradeOf[k] < 0;
    CHECK(none == 0, "%d shops sell nothing", none);
  }
}

TEST(it_can_be_walked) {
  for (const Level& l : Samples()) {
    std::vector<P2> places{l.grille.a - l.grille.n, l.grille.b + l.grille.n * 2};
    for (const mall::Fixture& h : l.handle) places.push_back(P2{h.x, h.z} + h.n * .9);
    CanBeWalked(l.map, l.seed, Flat, {l.start.x, l.start.z}, {l.door.x, l.door.z}, l.door.turn, 2.4, places, l.openings);
  }
}
TEST(doorways_join_two_rooms) { for (const Level& l : Samples()) DoorwaysJoin(l.map, l.seed, l.openings, .94); }

TEST(furniture_stands_clear) {
  for (const Level& l : Samples()) {
    const std::vector<int> kinds = StandsClear(l.map, l.seed, Flat, static_cast<int>(mall::Thing::Ladder) + 1);
    for (size_t k = 0; k < kinds.size(); ++k) CHECK(kinds[k] > 0, "none of thing %zu", k);
    std::vector<int> bins(50, 0);
    for (const plan::Prop& p : l.map.props) ++bins[static_cast<size_t>(std::min(9, static_cast<int>(p.x / 52)) + 10 * std::min(4, static_cast<int>(p.z / 68)))];
    for (int b : bins) CHECK(b > 120, "seed %u: a part of the mall with only %d things", l.seed, b);
  }
}

TEST(on_the_walls) {
  for (const Level& l : Samples()) {
    const Plan& m = l.map;
    int off = 0, high = 0;
    std::vector<OnAWall> on;
    for (const mall::Shut& s : l.shuts) { off += !FlatOnWall(m, s.at, s.n, s.w / 2, 2.8); on.push_back({s.at, s.n, s.w / 2, 0, 2.8}); }
    CHECK(off == 0, "seed %u: %d shut fronts are not flat on a wall", l.seed, off);
    for (const mall::Sign& s : l.signs) {
      high += m.HeightAt(s.at + s.n * .1) < s.y + .35 || m.FloorAt(s.at + s.n * .1) != s.shape;
      on.push_back({s.at, s.n, s.w / 2, s.y - .25, s.y + .25});
    }
    CHECK(high == 0, "seed %u: %d signs do not fit under the ceiling", l.seed, high);
    const int over = Overlapping(on);
    CHECK(over < 12, "seed %u: %d hang over another", l.seed, over);
  }
}

/** The windows in the ceiling lie in one ceiling, clear of its walls. */
TEST(windows_above) {
  for (const Level& l : Samples()) {
    const Plan& m = l.map;
    int out = 0, lamps = 0;
    for (size_t k = 0; k < l.skies.size(); ++k) {
      const mall::Sky& s = l.skies[k];
      const int kind = m.shapes[static_cast<size_t>(s.shape)].kind;
      for (P2 q : plan::Oblong(s.at, s.l, s.w, s.turn)) out += KindAt(l, q) != kind || std::abs(m.HeightAt(q) - m.HeightAt(s.at)) > .01;
      lamps += l.skyOf[static_cast<size_t>(s.lamp)] == static_cast<int>(k);
    }
    CHECK(out == 0 && lamps == static_cast<int>(l.skies.size()), "seed %u: %d corners outside, %d of %zu are lamps", l.seed, out, lamps, l.skies.size());
  }
}

/** Of the lamps only those that burn in the same age count together, and none of the small ones in windows and machines: those give way. */
static void LampsOfAge(int age) {
  const Level& l = Samples()[0];
  Plan m = l.map;
  m.lamps.clear();
  for (size_t k = 0; k < l.map.lamps.size(); ++k) if (l.map.lamps[k].zone < 3 && ((l.skyOf[k] >= 0) == (age == 3) || l.map.lamps[k].zone == 2)) m.lamps.push_back(l.map.lamps[k]);
  WhatLampsLight(m, 9, 40, 40);
}
TEST(what_lamps_light) { LampsOfAge(0); }
TEST(what_the_day_lights) { LampsOfAge(3); }

/** New it is bright, then dimmer; in ruins only the day lights it, but one can see nearly everywhere. */
TEST(light_of_each_age) {
  for (const Level& l : Samples()) {
    double sum[mall::kAges] = {};
    int moving[mall::kAges] = {};
    for (int age = 0; age < mall::kAges; ++age)
      for (size_t k = 0; k < l.map.lamps.size(); ++k) {
        const double at = mall::Burns(l, static_cast<int>(k), age, 100);
        CHECK(at >= 0 && at <= 1, "a share");
        sum[age] += at * l.map.lamps[k].power;
        bool moves = false;
        for (double t = 0; t < 12; t += .1) moves = moves || std::abs(mall::Burns(l, static_cast<int>(k), age, 100 + t) - at) > .2;
        moving[age] += moves;
      }
    std::printf("    seed %u: light %.0f, %.0f, %.0f, %.0f; failing %d, %d, %d, %d of %zu\n", l.seed, sum[0], sum[1], sum[2], sum[3], moving[0], moving[1], moving[2], moving[3], l.map.lamps.size());
    CHECK(sum[0] > sum[1] && sum[1] > sum[2] * 1.7 && moving[0] == 0 && moving[1] > 200 && moving[2] > moving[1] && moving[3] == 0, "each age darker than the one before");
    // never more than three flashes in a second
    for (size_t k = 0; k < l.map.lamps.size(); k += 37) for (int age : {1, 2}) for (double t0 = 0; t0 < 30; t0 += .5) {
      int up = 0;
      bool was = mall::Burns(l, static_cast<int>(k), age, t0) > .5;
      for (double t = t0; t < t0 + 1; t += .01) { const bool is = mall::Burns(l, static_cast<int>(k), age, t) > .5; up += is && !was; was = is; }
      CHECK(up <= 3, "%d flashes in a second", up);
    }
    // where people walk there is a lamp or a window above within a few steps, whatever the age
    Rng r(5);
    int dark[mall::kAges] = {}, n = 0;
    for (int k = 0; k < 900; ++k) {
      const P2 q = OpenPoint(l.map, r, .4);
      const int kind = KindAt(l, q);
      if (kind != mall::Walk && kind != mall::Ring) continue;
      ++n;
      bool lit[mall::kAges] = {};
      for (size_t i = 0; i < l.map.lamps.size(); ++i) { const plan::Lamp& p = l.map.lamps[i]; if (std::abs(p.x - q.x) < 13 && std::abs(p.z - q.z) < 13 && std::hypot(p.x - q.x, p.z - q.z) < 13 && l.map.Sees({p.x, p.z}, q)) for (int age = 0; age < mall::kAges; ++age) lit[age] = lit[age] || mall::Burns(l, static_cast<int>(i), age, 50) > .3; }
      for (int age = 0; age < mall::kAges; ++age) dark[age] += !lit[age];
    }
    std::printf("    of %d places on the ways %d, %d, %d, %d are far from any light\n", n, dark[0], dark[1], dark[2], dark[3]);
    CHECK(dark[0] < n * .04 && dark[1] < n * .10 && dark[3] < n * .25, "too dark");
  }
}

// ---- its rules
/** Walk along the middle of the way round, `sign` +1 the way the leaves grow; returns the rounds counted. */
static int GoRound(const Level& l, mall::Round& round, double from, double turns, double* first = nullptr) {
  const double hu = l.halfW + 2.5, hv = l.halfD + 2.5;
  int sum = 0;
  const int steps = static_cast<int>(std::abs(turns) * 400);
  for (int k = 0; k <= steps; ++k) {
    const double a = from + turns * 2 * kPi * k / steps, c = std::cos(a), s = std::sin(a), far = 1 / std::max(std::abs(c) / hu, std::abs(s) / hv);
    const double u = c * far, v = s * far, tc = std::cos(l.turn), ts = std::sin(l.turn);
    const int got = round.Step(l, l.middle.x + u * tc - v * ts, l.middle.z + u * ts + v * tc);
    if (got && first && *first < 0) *first = std::abs(turns) * k / steps;
    sum += got;
  }
  return sum;
}

TEST(once_round_is_one_age) {
  for (const Level& l : Samples()) {
    { mall::Round r; double first = -1; CHECK(GoRound(l, r, .3, 1.02, &first) == 1 && first > .99, "seed %u: after %.2f of a round", l.seed, first); }
    { mall::Round r; CHECK(GoRound(l, r, 2.0, -1.02) == -1, "the other way"); }
    { mall::Round r; CHECK(GoRound(l, r, 1.0, .95) == 0, "not before one is round"); }
    { mall::Round r; CHECK(GoRound(l, r, 1.0, 3.05) == 3, "three times"); }
    { mall::Round r; CHECK(GoRound(l, r, 0, .8) == 0 && GoRound(l, r, .8 * 2 * kPi, -.8) == 0, "there and back again is nothing"); }
    { // whoever leaves the way round begins anew
      mall::Round r;
      CHECK(GoRound(l, r, 0, .7) == 0, "most of it");
      CHECK(r.Step(l, l.middle.x, l.middle.z) == 0 && GoRound(l, r, .7 * 2 * kPi, .4) == 0, "through the Well");
      r.Step(l, 5, 5);
      CHECK(r.gone == 0 && GoRound(l, r, 0, .6) == 0, "from far off");
    }
    // the pictures in the floor tell which way: seed, sapling, tree, stump in the direction things grow older
    std::vector<double> at;
    for (const mall::Medal& m : l.medals) if (m.stage < 4) { CHECK(m.stage == static_cast<int>(at.size()) && KindAt(l, m.at) == mall::Ring, "in order"); at.push_back(std::atan2(m.at.z - l.middle.z, m.at.x - l.middle.x)); }
    CHECK(at.size() == 4, "four pictures");
    for (size_t k = 0; k < 4 && at.size() == 4; ++k) { const double d = std::remainder(at[(k + 1) % 4] - at[k], 2 * kPi); CHECK(d > .3 && d < 2.8, "seed %u: from picture %zu to the next it is %.2f", l.seed, k, d); }
    int against = 0;
    for (const mall::Medal& m : l.medals) { const P2 e{std::cos(m.turn), std::sin(m.turn)}; against += plan::Cross(m.at - l.middle, e) <= 0; }
    CHECK(against == 0, "%d leaves point the wrong way", against);
    // one begins on the way round, looking the way things grow older
    CHECK(KindAt(l, {l.start.x, l.start.z}) == mall::Ring && plan::Cross(P2{l.start.x, l.start.z} - l.middle, plan::Facing(l.start.yaw)) > 0, "seed %u: the start", l.seed);
  }
  CHECK(mall::After(1, 1) == 2 && mall::After(3, 1) == 3 && mall::After(0, -1) == 0 && mall::After(1, -1) == 0, "the first and the last have no neighbour");
}

/** The order in which it can be done, and no other. */
TEST(what_each_age_opens) {
  State s;
  CHECK(s.age == 1 && !s.Open(), "as one arrives");
  for (int age = 0; age < mall::kAges; ++age) {
    s.age = age;
    CHECK(mall::Barred(s, Bar::Grille) == (age < 3) && mall::Barred(s, Bar::Roller) == (age > 0) && mall::Barred(s, Bar::Boards) == (age == 0), "age %d", age);
    // no age lets one draw both, and in the last neither turns any more
    const bool a = !mall::Barred(s, Bar::Roller) && mall::Turns(age), b = !mall::Barred(s, Bar::Boards) && mall::Turns(age);
    CHECK(!(a && b) && (age < 2 ? a != b : !a && !b), "age %d", age);
    CHECK(mall::Barred(s, Bar::Gate), "both bolts hold");
  }
  s.drawn[0] = true;
  CHECK(mall::Barred(s, Bar::Gate), "one bolt holds");
  s.drawn[1] = true;
  for (int age = 0; age < mall::kAges; ++age) { s.age = age; CHECK(!mall::Barred(s, Bar::Gate), "drawn once and for all"); }
}

TEST(the_handles) {
  for (const Level& l : Samples()) {
    const Plan& m = l.map;
    for (int w = 0; w < 2; ++w) {
      const mall::Fixture& h = l.handle[w];
      const P2 at{h.x, h.z}, q = at + h.n * 1.0;
      const V3 eye{q.x, 1.45, q.z}, to = mall::PlaceOf(l, w);
      const double dx = to.x - eye.x, dy = to.y - eye.y, dz = to.z - eye.z, n = std::sqrt(dx * dx + dy * dy + dz * dz);
      CHECK(mall::AimedAt(l, eye, {dx / n, dy / n, dz / n}) == w && mall::AimedAt(l, eye, {-dx / n, dy / n, -dz / n}) == -1, "seed %u: handle %d", l.seed, w);
      CHECK(FlatOnWall(m, at, h.n, .5, 2.0) && KindAt(l, q) == mall::Stock, "on a wall of a store");
      CHECK(l.handleWalk[w] > 69 && l.handleWalk[w] < 241, "seed %u: %.0f m away", l.seed, l.handleWalk[w]);
      // the only doorway of its room is the one that is shut off
      int doors = 0;
      for (const mall::Opening& o : l.openings) doors += m.FloorAt(o.a - o.n * .2) == h.shape || m.FloorAt(o.b + o.n * .2) == h.shape;
      const mall::Opening& o = l.shutOff[w];
      CHECK(doors == 1 && (m.FloorAt(o.a - o.n * .2) == h.shape || m.FloorAt(o.b + o.n * .2) == h.shape), "seed %u: %d doorways", l.seed, doors);
    }
    std::printf("    seed %u: the handles are %.0f and %.0f m from the grille, %.0f m apart\n", l.seed, l.handleWalk[0], l.handleWalk[1], std::hypot(l.handle[0].x - l.handle[1].x, l.handle[0].z - l.handle[1].z));
    CHECK(std::hypot(l.handle[0].x - l.handle[1].x, l.handle[0].z - l.handle[1].z) > 40, "apart");
  }
}

/** Each line runs without a break from before the grille to its handle, on open floor. */
TEST(the_lines) {
  for (const Level& l : Samples()) {
    for (int w = 0; w < 2; ++w) {
      std::vector<const mall::Line*> own;
      for (const mall::Line& s : l.lines) if (s.which == w) own.push_back(&s);
      CHECK(own.size() > 8, "%zu pieces", own.size());
      if (own.empty()) continue;
      double most = 0, sum = 0;
      int off = 0;
      for (size_t k = 0; k < own.size(); ++k) {
        sum += plan::Length(own[k]->b - own[k]->a);
        if (k) most = std::max(most, plan::Length(own[k]->a - own[k - 1]->b));
        for (double t = .02; t < 1; t += .08) off += l.map.FloorAt(own[k]->a + (own[k]->b - own[k]->a) * t) < 0;
      }
      const P2 h{l.handle[w].x, l.handle[w].z};
      std::printf("    seed %u: line %d is %.0f m long\n", l.seed, w, sum);
      CHECK(off == 0 && most < .4, "seed %u: %d places in walls, a gap of %.2f m", l.seed, off, most);
      CHECK(plan::Length(own.front()->a - h) < 1.2 && plan::Length(own.back()->b - (l.grille.a - l.grille.n * 1.3)) < 1, "from the handle to the grille");
    }
    // both start in view of the grille
  }
}

TEST(the_way_out) {
  for (const Level& l : Samples()) {
    const Plan& m = l.map;
    const P2 in{std::cos(l.door.turn), std::sin(l.door.turn)}, door{l.door.x, l.door.z}, start{l.start.x, l.start.z};
    CHECK(m.FloorAt(door + in * .2) >= 0 && m.FloorAt(door + in * 5.8) >= 0 && m.FloorAt(door + in * 7) < 0, "a way behind the gate that ends");
    CHECK(KindAt(l, door - in * 1) == mall::Well && m.Sees(l.grille.b + l.grille.n * .5, door - in * .5), "seed %u: seen from the grille", l.seed);
    // the Well has no other opening than the one with the grille
    int ways = 0;
    for (const mall::Opening& o : l.openings) ways += KindAt(l, o.a - o.n * .2) == mall::Well || KindAt(l, o.b + o.n * .2) == mall::Well || KindAt(l, o.a - o.n * .2) == mall::WayOut || KindAt(l, o.b + o.n * .2) == mall::WayOut;
    CHECK(ways == 0 && l.grille.w > 4, "seed %u: %d other ways in", l.seed, ways);
    const auto Past = [&](double t) { return mall::PastDoor(l, (door + in * t).x, (door + in * t).z); };
    CHECK(!Past(-.5) && !Past(1.0) && Past(2.6) && Past(4.5) && !mall::PastDoor(l, start.x, start.z), "it counts from well inside");
    CHECK(m.Clear(door + in * 2, 1) > .5 && m.Clear(start, 1) > .6, "a person fits");
  }
}

TEST(the_same_every_time) {
  Level again;
  const Level& l = Samples()[0];
  const auto t1 = std::chrono::steady_clock::now();
  CHECK(mall::Build(again, l.seed), "again");
  const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t1).count();
  bool same = again.map.sides.size() == l.map.sides.size() && again.map.lamps.size() == l.map.lamps.size() && again.signs.size() == l.signs.size() && again.map.props.size() == l.map.props.size() && again.handle[1].x == l.handle[1].x;
  for (size_t k = 0; same && k < l.map.props.size(); ++k) same = again.map.props[k].x == l.map.props[k].x && again.map.props[k].turn == l.map.props[k].turn;
  CHECK(same && mall::Print(again) == mall::Print(l) && mall::Print(l) != mall::Print(Samples()[1]), "two builds of one seed differ");
  std::printf("    %.2f s\n", s);
  CHECK(s < 25, "%.1f s", s);
}

TEST(other_seeds) { for (uint32_t seed : {1u, 2u, 99u}) { Level l; CHECK(mall::Build(l, seed), "seed %u", seed); } }
TEST(more_seeds) { for (uint32_t seed : {1234567u, 31u, 4242u}) { Level l; CHECK(mall::Build(l, seed), "seed %u", seed); } }

int main(int argc, char** argv) { return RunTests(argc, argv, "Level 5"); }
