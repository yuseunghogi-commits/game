// Tests for Level 13, Bryony Court (YRCourt): the map every plan level must be, its yards and their windows, what the
// windows show and when they change, and the way out.
#include "PlanChecks.h"

#include "Core/YRCourt.h"

#include <ctime>

using namespace planchecks;
using yr::court::Bay;
using yr::court::Level;
using yr::court::Pane;
using yr::court::State;
using yr::court::Thing;
using yr::court::Yard_;
namespace court = yr::court;
namespace plan = yr::plan;

/** The game's own yards and others. */
static const std::vector<Level>& Samples() {
  static std::vector<Level> all;
  if (!all.empty()) return all;
  all.resize(2);
  const uint32_t seeds[] = {20190513u, 7u};
  for (size_t k = 0; k < 2; ++k) CHECK(court::Build(all[k], seeds[k]), "level, seed %u", seeds[k]);
  return all;
}
static bool Flat(const plan::Prop& p) { return p.kind == static_cast<int>(Thing::Rug) || p.kind == static_cast<int>(Thing::Heap); }
static int KindAt(const Level& l, P2 q) { const int s = l.map.FloorAt(q); return s < 0 ? -1 : l.map.shapes[static_cast<size_t>(s)].kind; }
static const Bay& BayOf(const Level& l, int stage) { return l.bays[static_cast<size_t>(l.stages[static_cast<size_t>(stage)])]; }

TEST(floors_covered_once) { for (const Level& l : Samples()) FloorsOnce(l.map, l.seed); }
TEST(walls_where_floor_ends) { for (const Level& l : Samples()) WallsWhereFloorEnds(l.map, l.seed); }
TEST(folded_passages) { for (const Level& l : Samples()) FoldedPassages(l.map, l.seed, 8, 60); }
TEST(chunks_hold_everything) {
  for (const Level& l : Samples()) {
    ChunksHoldAll(l.map, l.seed, 40, 60);
    size_t bays = 0;
    for (const court::Dressing& d : l.dressing) bays += d.bays.size();
    CHECK(bays == l.bays.size(), "each window once: %zu of %zu", bays, l.bays.size());
  }
}

TEST(the_place_is_large_and_varied) {
  for (const Level& l : Samples()) {
    const Plan& m = l.map;
    int kinds[court::Folded + 1] = {}, panes[5] = {}, lit = 0;
    double area = 0, yard = 0;
    for (size_t k = 0; k < m.shapes.size(); ++k) {
      const plan::Shape& s = m.shapes[k];
      if (s.solid) continue;
      ++kinds[s.kind];
      for (const Poly& p : m.Showing(static_cast<int>(k))) { area += plan::Area(p); if (s.kind == court::Yard || s.kind == court::Stone) yard += plan::Area(p); }
    }
    std::set<int> turns, looks, sizes;
    for (const court::Zone& z : l.zones) { turns.insert(static_cast<int>(std::lround(std::remainder(z.turn, kPi / 2) * 180 / kPi))); looks.insert(z.look); }
    for (const Yard_& y : l.yards) sizes.insert(static_cast<int>(y.bays.size()));
    for (const Bay& b : l.bays) { ++panes[static_cast<int>(b.what)]; for (int k = 0; k < court::kStoreys; ++k) lit += b.lit >> k & 1; }
    std::printf("    seed %u: %d rooms on %.0f m2, %zu yards of together %.0f m2, %zu doorways, %zu x %d windows (%d lit; on the ground floor %d with their curtains drawn, %d to look through, %d with scenes), %d gates, %zu folds, %zu lamps, %zu things, walk %.0f m\n",
                l.seed, l.rooms, area, l.yards.size(), yard, l.openings.size(), l.bays.size(), court::kStoreys, lit, panes[1] + panes[0], panes[2], panes[3], panes[4], m.folds.size(), m.lamps.size(), m.props.size(), l.walk);
    CHECK(m.w == court::kWide && m.d == court::kDeep && l.rooms > 5000 && area > 60000, "size");
    CHECK(l.yards.size() >= 26 && yard > 6000 && l.bays.size() > 600, "%zu yards, %.0f m2, %zu windows", l.yards.size(), yard, l.bays.size());
    for (int k = 0; k <= court::Folded; ++k) CHECK(kinds[k] > 0, "nothing of kind %d", k);
    CHECK(turns.size() >= 14 && looks.size() >= 5 && sizes.size() >= 8, "%zu turns, %zu looks, %zu sizes of yards", turns.size(), looks.size(), sizes.size());
    CHECK(panes[2] > 60 && panes[3] > 110 && lit > 100 && lit < static_cast<int>(l.bays.size()) * court::kStoreys / 10, "%d to look through, %d with scenes, %d lit", panes[2], panes[3], lit);
  }
}

/** Every window stands in a wall of its yard, evenly spaced, and what is behind it is what it says. */
TEST(where_windows_are) {
  for (const Level& l : Samples()) {
    int off = 0, behind = 0, across = 0, stage = 0;
    for (size_t k = 0; k < l.bays.size(); ++k) {
      const Bay& b = l.bays[k];
      const P2 e = plan::Left(b.n);
      for (double t : {-court::kPitch / 2 + .05, 0.0, court::kPitch / 2 - .05}) off += l.map.HeightAt(b.at + e * t + b.n * .1) != court::kYardHigh;
      for (double t : {-court::kPitch / 2 + .3, court::kPitch / 2 - .3}) off += l.map.FloorAt(b.at + e * t - b.n * .1) >= 0; // wall beside it
      const auto In = [&](double deep) { return KindAt(l, b.at - b.n * deep); };
      if (b.what == Pane::Gate) { behind += In(.1) != court::Gate || In(2) != court::Gate || In(court::kWall + court::kRoomDeep + court::kParting + .4) != court::Hall; continue; }
      const bool deep = b.what == Pane::Through || b.what == Pane::Stage;
      behind += In(court::kReveal - .02) != court::Sill || In(court::kWall - .02) != (deep ? static_cast<int>(court::Sill) : -1);
      const int room = In(court::kWall + .3);
      behind += b.what == Pane::Stage ? room != court::Niche : b.what == Pane::Blind ? b.room >= 0 : (b.room < 0 || (room != court::Front && room != court::Doorway));
      if (b.what == Pane::Stage) { // closed all round
        ++stage;
        const P2 m = b.at - b.n * (court::kWall + court::kNicheDeep / 2);
        for (int a = 0; a < 40; ++a) { const P2 d{std::cos(a * kPi / 20), std::sin(a * kPi / 20)}, q = m + d * (l.map.Ray(m, d, 9) + .02); behind += l.map.FloorAt(q) >= 0 && KindAt(l, q) != court::Niche && plan::Dot(d, b.n) < .7; }
        behind += b.stage < 0 || l.stages[static_cast<size_t>(b.stage)] != static_cast<int>(k) || l.stageLamp[static_cast<size_t>(b.stage)] < 0;
      }
      const Bay& o = l.bays[static_cast<size_t>(b.across)];
      const double far = plan::Length(o.at - b.at);
      across += o.across != static_cast<int>(k) || o.yard != b.yard || plan::Dot(o.n, b.n) > -.999 || std::abs(plan::Dot(o.at - b.at, e)) > 1e-6 || l.map.Ray(b.at + b.n * .02, b.n, 200) < far - .1;
    }
    CHECK(off == 0 && behind == 0 && across == 0 && stage > 0, "seed %u: %d not in their wall, %d with something else behind, %d not across from their partner", l.seed, off, behind, across);
  }
}

/** On foot one gets into every yard, up to every window and into the rooms behind them, but not through a window. */
TEST(it_can_be_walked) {
  for (const Level& l : Samples()) {
    std::vector<P2> places;
    for (const Bay& b : l.bays) {
      if (b.what == Pane::Gate) places.push_back(b.at - b.n * 2);
      else places.push_back(b.at + b.n * .7);
      if (b.room >= 0) places.push_back(b.at - b.n * (court::kWall + .5));
    }
    const Yard_& y = l.yards[static_cast<size_t>(l.right)];
    const Bay& in = l.bays[static_cast<size_t>(y.gates[0])];
    CanBeWalked(l.map, l.seed, Flat, {l.start.x, l.start.z}, in.at - in.n, std::atan2(in.n.z, in.n.x), 0, places, l.openings, &l.floor);
  }
}
TEST(doorways_join_two_rooms) { for (const Level& l : Samples()) DoorwaysJoin(l.map, l.seed, l.openings, 1.0); }

TEST(things_stand_clear) {
  for (const Level& l : Samples()) {
    const std::vector<int> kinds = StandsClear(l.map, l.seed, Flat, static_cast<int>(Thing::Line) + 1);
    for (size_t k = 0; k < kinds.size(); ++k) CHECK(kinds[k] > 0, "none of thing %zu", k);
    int before = 0; // of a window, on either side
    std::vector<std::vector<int>> near(31);
    for (size_t k = 0; k < l.map.props.size(); ++k) if (!Flat(l.map.props[k])) near[static_cast<size_t>(l.map.props[k].x / 12)].push_back(static_cast<int>(k));
    for (const Bay& b : l.bays) {
      std::vector<Poly> free{plan::Strip(b.at + b.n * .05, b.at + b.n, court::kPaneW)};
      if (b.room >= 0) free.push_back(plan::Strip(b.at - b.n * (court::kWall + .05), b.at - b.n * (court::kWall + .5), court::kPaneW));
      for (int i = std::max(0, static_cast<int>(b.at.x / 12) - 1); i <= static_cast<int>(b.at.x / 12) + 1 && i < 31; ++i)
        for (int k : near[static_cast<size_t>(i)]) for (const Poly& p : free) before += plan::Meet(p, l.map.props[static_cast<size_t>(k)].Foot());
    }
    CHECK(before == 0, "seed %u: %d things stand in front of windows", l.seed, before);
    std::vector<int> bins(30, 0);
    for (const plan::Prop& p : l.map.props) ++bins[static_cast<size_t>(std::min(5, static_cast<int>(p.x / 60)) + 6 * std::min(4, static_cast<int>(p.z / 60)))];
    for (int b : bins) CHECK(b > 80, "seed %u: a part of it with only %d things", l.seed, b);
  }
}

/** The pale path of every yard ends at the gate from where it is the shortest way to the right yard. */
TEST(paths_lead_to_the_right_yard) {
  for (const Level& l : Samples()) {
    int off = 0, none = 0;
    for (size_t k = 0; k < l.yards.size(); ++k) {
      const Yard_& y = l.yards[k];
      if (static_cast<int>(k) == l.right) { for (int g : y.gates) { const Bay& b = l.bays[static_cast<size_t>(g)]; off += KindAt(l, b.at + b.n * .3) != court::Stone; } continue; }
      none += y.toward < 0;
      if (y.toward < 0) continue;
      const Bay& b = l.bays[static_cast<size_t>(y.toward)];
      off += KindAt(l, b.at + b.n * .3) != court::Stone;
      int others = 0; // no path to a third gate
      for (int g : y.gates) { const Bay& o = l.bays[static_cast<size_t>(g)]; others += g != y.toward && KindAt(l, o.at + o.n * .3) == court::Stone; }
      off += others > 1;
    }
    CHECK(off == 0 && none == 0, "seed %u: %d gates without their path, %d yards without a way on", l.seed, off, none);
  }
}

static int Bits(int marks) { return (marks & 1) + (marks >> 1 & 1) + (marks >> 2 & 1); }

/** One window of the whole level shows all that was done; the farther from it, the less is to be seen. */
/** Every level left in some way or other, drawn from `pick`. */
court::Deeds SomeDeeds(uint32_t pick) {
  court::Deeds d;
  yr::Rng r(yr::Hash(pick, 7, 813));
  for (size_t k = 0; k < d.how.size(); ++k) d.how[k] = r.Int(court::kHows[k]);
  return d;
}

/** Before anybody has climbed through one: every place as it was, and no way out. */
TEST(at_first_all_is_as_it_was) {
  for (const Level& l : Samples()) {
    for (const court::Deeds& d : {court::Deeds(), SomeDeeds(l.seed)}) {
      State s = court::Begin(l, d);
      int marks = 0, few = 0, scenes = 0;
      for (const Yard_& y : l.yards) {
        int open = 0;
        for (int t : y.stages) { const court::Show& w = s.shows[static_cast<size_t>(t)]; open += w.scene >= 0; marks += w.scene >= 0 && w.marks != 0; if (w.scene >= 0) scenes |= 1 << w.scene; }
        few += !y.stages.empty() && open < 3;
      }
      CHECK(marks == 0 && few == 0 && scenes == (1 << court::kScenes) - 1 && !s.stirred && s.Right(l) == -1, "seed %u: %d windows show what was done, %d yards too little, places %x", l.seed, marks, few, scenes);
      for (int round = 0; round < 6; ++round) for (size_t k = 0; k < l.yards.size(); ++k) court::Draw(l, s, static_cast<int>(k)); // and so it stays, however often they change
      marks = 0;
      for (const court::Show& w : s.shows) marks += w.marks != 0;
      const int lead = s.lead;
      CHECK(marks == 0 && s.Right(l) == -1, "seed %u: %d windows changed by themselves", l.seed, marks);
      const std::vector<court::Show> before = s.shows;
      CHECK(court::Stir(l, s) && !court::Stir(l, s), "seed %u: once only", l.seed);
      int same = 0, all = 0;
      for (const Yard_& y : l.yards) { int now = 0; for (int t : y.stages) now += !(s.shows[static_cast<size_t>(t)] == before[static_cast<size_t>(t)]); same += !y.stages.empty() && now == 0; ++all; }
      CHECK(s.stirred && s.lead == lead && s.Right(l) >= 0 && same == 0, "seed %u: %d of %d yards are as before", l.seed, same, all);
    }
  }
}

TEST(what_the_windows_show) {
  int leads = 0;
  for (const Level& l : Samples()) {
    for (uint32_t v = 0; v < 5; ++v) { // never been anywhere, been everywhere, and in between
      court::Deeds d = v ? SomeDeeds(l.seed + v) : court::Deeds();
      if (v > 2) for (size_t k = 0; k < d.how.size(); ++k) if (k != 8 + (v + l.seed) % 5) d.how[k] = -1;
      State s = court::Begin(l, d);
      CHECK(s.lead >= 0 && s.lead < court::kScenes && (v == 0 || (court::kHows[s.lead] > 1 && d.how[static_cast<size_t>(s.lead)] >= 0)), "seed %u: the place of level %d", l.seed, s.lead);
      leads |= 1 << s.lead;
      CHECK(court::Stir(l, s), "seed %u", l.seed);
      int near[4] = {}, seen[4] = {};
      for (int round = 0; round < 40; ++round) {
        int all = 0, more = 0, few = 0, unread = 0, whole = 0, unlike = 0, odd = 0;
        for (size_t k = 0; k < l.yards.size(); ++k) {
          const Yard_& y = l.yards[k];
          int open = 0, most = 0;
          for (int t : y.stages) {
            const court::Show& w = s.shows[static_cast<size_t>(t)];
            if (w.scene < 0) continue;
            ++open;
            CHECK(w.scene < court::kScenes && w.marks >= 0 && w.marks <= court::kAll && w.how >= 0 && w.how < court::kHows[w.scene], "scene %d, marks %d, way %d", w.scene, w.marks, w.how);
            const bool mine = w.how == std::max(0, s.deeds.how[static_cast<size_t>(w.scene)]);
            all += w.scene == s.lead && w.marks == court::kAll && mine;
            whole += w.marks == court::kAll;
            if (!mine) { ++odd; unlike += w.scene == s.lead && w.marks == court::kAll && static_cast<int>(k) == l.right && court::Unlike(w.scene, w.how, s.HowOf(w.scene)); }
            most = std::max(most, Bits(w.marks));
            if (round == 0) { near[y.most] += Bits(w.marks); ++seen[y.most]; }
          }
          more += most > y.most;
          unread += most < y.most; // each yard shows how near it is
          few += open < 3 || open >= static_cast<int>(y.stages.size()) + (y.stages.size() > 4 ? 0 : 1);
        }
        const int right = s.Right(l);
        CHECK(all == 1 && right >= 0 && BayOf(l, right).yard == l.right, "seed %u, round %d: %d windows lead out", l.seed, round, all);
        CHECK(whole == (v ? 2 : 1) && odd == unlike && unlike == (v ? 1 : 0), "seed %u, round %d: %d places all three things were done in, %d not as this player did, %d of them where they belong", l.seed, round, whole, odd, unlike);
        CHECK(more == 0 && few == 0 && unread == 0, "seed %u, round %d: %d yards show too much, %d too little, %d open too few or all", l.seed, round, more, unread, few);
        for (size_t k = 0; k < l.yards.size(); ++k) court::Draw(l, s, static_cast<int>(k));
        CHECK(s.Right(l) != right, "seed %u: the same window twice", l.seed);
      }
      const auto Mean = [&](int k) { return static_cast<double>(near[k]) / std::max(1, seen[k]); };
      int by[4] = {};
      double far[4] = {};
      for (const Yard_& y : l.yards) { ++by[y.most]; far[y.most] += y.walk; }
      if (v == 0) std::printf("    seed %u: %d yards show nothing (%.0f m to walk), %d one thing (%.0f m), %d two (%.0f m); as a rule %.2f, %.2f, %.2f and in the right one %.2f a window\n", l.seed, by[0], far[0] / by[0], by[1], far[1] / by[1], by[2], far[2] / by[2], Mean(0), Mean(1), Mean(2), Mean(3));
      CHECK(by[0] >= 6 && by[1] >= 6 && by[2] >= 5 && by[3] == 1 && Mean(0) == 0 && Mean(1) > .2 && Mean(2) > Mean(1) && Mean(3) > Mean(1), "in steps");
    }
  }
  std::printf("    places that led out: %x\n", leads);
}

/** Which ways can hang side by side: one is never unlike itself, both ways round it is the same, and each has at least two others. */
TEST(ways_that_can_be_told_apart) {
  for (int k = 0; k < court::kScenes; ++k) {
    const int n = court::kHows[k];
    if (n < 2) continue;
    for (int a = 0; a < n; ++a) {
      int others = 0;
      for (int b = 0; b < n; ++b) { others += court::Unlike(k, a, b); CHECK(court::Unlike(k, a, b) == court::Unlike(k, b, a), "level %d: %d and %d", k, a, b); }
      CHECK(!court::Unlike(k, a, a) && others >= 2, "level %d: %d has %d others", k, a, others);
    }
  }
}

/** While somebody can see a window nothing about it changes; as soon as nobody does, others are open. */
TEST(they_change_when_nobody_looks) {
  for (const Level& l : Samples()) {
    State s = court::Begin(l);
    int still = 0, changed = 0, seen = 0, wrong = 0;
    double slow = 0;
    for (size_t k = 0; k < l.yards.size(); ++k) {
      const Yard_& y = l.yards[k];
      const Bay& b = BayOf(l, y.stages[0]);
      const P2 q = b.at + b.n * 1.5;
      const double yaw = plan::YawOf(b.n * -1);
      for (int t : y.stages) if (t == y.stages[0]) s.shows[static_cast<size_t>(t)] = court::Show{1, 0}; // an open one, looked at
      const std::vector<court::Show> before = s.shows;
      const auto Differs = [&] { int n = 0; for (int t : y.stages) { const court::Show &p = s.shows[static_cast<size_t>(t)], &o = before[static_cast<size_t>(t)]; n += p.scene != o.scene || p.marks != o.marks; } return n; };
      for (int t = 0; t < 40; ++t) {
        const std::clock_t t0 = std::clock(); // time worked, not time gone by: other programs must not count
        court::Watch(l, s, {q.x, q.z, yaw + (t % 2 ? .1 : -.1), 1.57}, .1);
        slow = std::max(slow, 1000.0 * static_cast<double>(std::clock() - t0) / CLOCKS_PER_SEC);
      }
      still += Differs() == 0;
      seen += court::InView(l, y.stages[0], {q.x, q.z, yaw, 1.57});
      // turned away, in the corridor behind it
      const Bay& g = l.bays[static_cast<size_t>(y.gates[0])];
      const P2 out = g.at - g.n * 4.6;
      const yr::Camera2D cam{out.x, out.z, plan::YawOf(g.n * -1), 1.57};
      for (int t : y.stages) wrong += court::InView(l, t, cam);
      court::Watch(l, s, cam, .3);
      const int early = Differs();
      for (int t = 0; t < 5; ++t) court::Watch(l, s, cam, .3);
      changed += early == 0 && Differs() > 0;
    }
    const int n = static_cast<int>(l.yards.size());
    std::printf("    seed %u: a look at all windows about takes %.2f ms at most\n", l.seed, slow);
    CHECK(seen == n && wrong == 0 && still == n && changed == n && slow < 3, "seed %u: of %d yards %d stay while looked at, %d change afterwards; %d windows in view through a wall; %.2f ms", l.seed, n, still, changed, wrong, slow);
  }
}

TEST(climbing_through) {
  for (const Level& l : Samples()) {
    State s = court::Begin(l);
    int off = 0, stand = 0, far = 0, closed = 0;
    for (size_t t = 0; t < l.stages.size(); ++t) {
      const Bay& b = BayOf(l, static_cast<int>(t));
      const auto Aim = [&](double back, double yaw, double pitch) { const P2 q = b.at + b.n * back, f = plan::Facing(plan::YawOf(b.n * -1) + yaw); return court::AimedAt(l, s, {q.x, 1.45, q.z}, {f.x * std::cos(pitch), std::sin(pitch), f.z * std::cos(pitch)}); };
      const int want = s.shows[t].scene >= 0 ? static_cast<int>(t) : -1;
      off += Aim(.6, 0, 0) != want || Aim(1.5, .1, -.2) != want;
      far += Aim(2.6, 0, 0) >= 0 || Aim(.6, kPi, 0) >= 0 || Aim(1.5, 0, 1.0) >= 0 || Aim(1.5, 1.0, 0) == static_cast<int>(t);
      closed += want < 0;
      const plan::Pose p = court::Across(l, static_cast<int>(t));
      const P2 q{p.x, p.z}, f = plan::Facing(p.yaw);
      stand += l.map.Clear(q, 1) < .6 || plan::Dot(f, b.n) > -.999 || l.map.FloorAt(q) < 0; // looking back at where one came from
      for (const plan::Prop& o : l.map.props) if (!Flat(o) && std::abs(o.x - q.x) < 3 && std::abs(o.z - q.z) < 3) stand += plan::Inside(o.Foot(.33), q);
    }
    CHECK(off == 0 && far == 0 && stand == 0 && closed > 20, "seed %u: %d windows cannot be meant, %d can from too far, %d lead into something", l.seed, off, far, stand);
  }
}

TEST(the_start_shows_the_rule) {
  for (const Level& l : Samples()) {
    const State s = court::Begin(l);
    const P2 q{l.start.x, l.start.z};
    const int k = KindAt(l, q);
    CHECK((k == court::Yard || k == court::Stone) && l.map.Clear(q, 1.2) > .7, "seed %u: in a yard", l.seed);
    int open = 0;
    for (size_t t = 0; t < l.stages.size(); ++t) open += s.shows[t].scene >= 0 && plan::Length(BayOf(l, static_cast<int>(t)).at - q) < 15 && court::InView(l, static_cast<int>(t), {q.x, q.z, l.start.yaw, 1.2});
    CHECK(open >= 2, "seed %u: %d open windows in view", l.seed, open);
    CHECK(l.walk > 150 && l.walk < 420, "seed %u: %.0f m", l.seed, l.walk);
  }
}

TEST(what_lamps_light) { WhatLampsLight(Samples()[0].map, 12, 40, 60); }

TEST(the_same_every_time) {
  Level again;
  const Level& l = Samples()[0];
  const auto t1 = std::chrono::steady_clock::now();
  CHECK(court::Build(again, l.seed), "again");
  const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t1).count();
  bool same = again.map.sides.size() == l.map.sides.size() && again.map.lamps.size() == l.map.lamps.size() && again.bays.size() == l.bays.size() && again.map.props.size() == l.map.props.size();
  for (size_t k = 0; same && k < l.map.props.size(); ++k) same = again.map.props[k].x == l.map.props[k].x && again.map.props[k].turn == l.map.props[k].turn;
  CHECK(same && court::Print(again) == court::Print(l) && court::Print(l) != court::Print(Samples()[1]), "two builds of one seed differ");
  std::printf("    %.2f s\n", s);
  CHECK(s < 40, "%.1f s", s);
}

TEST(other_seeds) { for (uint32_t seed : {1u, 2u, 99u}) { Level l; CHECK(court::Build(l, seed), "seed %u", seed); } }
TEST(more_seeds) { for (uint32_t seed : {1234567u, 31u, 4242u}) { Level l; CHECK(court::Build(l, seed), "seed %u", seed); } }

int main(int argc, char** argv) { return RunTests(argc, argv, "yr_level13_tests"); }
