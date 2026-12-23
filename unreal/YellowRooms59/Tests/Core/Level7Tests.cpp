// Tests for Level 7, Marram Baths (YRPools): the map every plan level must be, its floors at two heights and the steps
// between them, its light from one side, how the ripples spread, where the water lies still, and the way out.
#include "PlanChecks.h"

#include "Core/YRPools.h"

using namespace planchecks;
using yr::pools::Level;
using yr::pools::Thing;
namespace pools = yr::pools;
namespace plan = yr::plan;

/** The game's own baths and others. */
static const std::vector<Level>& Samples() {
  static std::vector<Level> all;
  if (!all.empty()) return all;
  all.resize(2);
  const uint32_t seeds[] = {20190513u, 7u};
  for (size_t k = 0; k < 2; ++k) CHECK(pools::Build(all[k], seeds[k]), "level, seed %u", seeds[k]);
  return all;
}
static bool Flat(const plan::Prop& p) { return p.kind == static_cast<int>(Thing::Tube) || p.kind == static_cast<int>(Thing::Rope) || p.kind == static_cast<int>(Thing::Board); }
static int KindAt(const Level& l, P2 q) { const int s = l.map.FloorAt(q); return s < 0 ? -1 : l.map.shapes[static_cast<size_t>(s)].kind; }
static int WaterAt(const Level& l, P2 q) { const int s = l.map.FloorAt(q); return s < 0 ? -1 : l.waterOf[static_cast<size_t>(s)]; }

TEST(floors_covered_once) { for (const Level& l : Samples()) FloorsOnce(l.map, l.seed); }
TEST(walls_where_floor_ends) { for (const Level& l : Samples()) WallsWhereFloorEnds(l.map, l.seed); }
TEST(folded_passages) { for (const Level& l : Samples()) FoldedPassages(l.map, l.seed, 8, 60); }
TEST(chunks_hold_everything) {
  for (const Level& l : Samples()) {
    ChunksHoldAll(l.map, l.seed, 40, 60);
    size_t n[6] = {};
    for (const pools::Dressing& d : l.dressing) { n[0] += d.openings.size(); n[1] += d.windows.size(); n[2] += d.columns.size(); n[3] += d.flights.size(); n[4] += d.edges.size(); n[5] += d.slabs.size(); }
    CHECK(n[0] == l.openings.size() && n[1] == l.windows.size() && n[2] == l.columns.size() && n[3] == l.flights.size() && n[4] == l.edges.size() && n[5] == l.slabs.size(), "each doorway, row of windows, column, flight, edge and slab once");
  }
}

TEST(the_baths_are_large_and_varied) {
  for (const Level& l : Samples()) {
    const Plan& m = l.map;
    int kinds[pools::WayOut + 1] = {}, arched = 0, wide = 0;
    double area = 0;
    for (size_t k = 0; k < m.shapes.size(); ++k) if (!m.shapes[k].solid) { ++kinds[m.shapes[k].kind]; for (const Poly& p : m.Showing(static_cast<int>(k))) area += plan::Area(p); } // not what lies under others
    std::set<int> turns, looks, sides;
    for (const pools::Zone& z : l.zones) { turns.insert(static_cast<int>(std::lround(std::remainder(z.turn, kPi / 2) * 180 / kPi))); looks.insert(z.look); }
    for (const pools::Column& c : l.columns) sides.insert(c.sides);
    for (const pools::Opening& o : l.openings) { arched += o.rise > 0; wide += o.w > 2; }
    std::printf("    seed %u: %d halls on %.0f m2, %zu doorways (%d arched, %d wide), %zu rows of windows, %zu columns, %zu flights of steps, %zu round passages, %zu folds, %zu things, %.0f %% under water, walk %.0f m\n",
                l.seed, l.rooms, area, l.openings.size(), arched, wide, l.windows.size(), l.columns.size(), l.flights.size(), l.arcs.size(), m.folds.size(), m.props.size(), 100 * l.wet, l.walk);
    CHECK(m.w == pools::kSideX && m.d == pools::kSideZ && l.rooms > 4000 && area > 100000, "size");
    for (int k = 0; k <= pools::WayOut; ++k) CHECK(kinds[k] > 0, "nothing of kind %d", k);
    CHECK(l.arcs.size() >= 20 && l.columns.size() > 2000 && l.windows.size() > 1500 && arched > 1500 && wide > 500, "%zu arcs, %zu columns, %zu rows of windows", l.arcs.size(), l.columns.size(), l.windows.size());
    CHECK(turns.size() >= 8 && looks.size() >= 3 && sides.size() >= 2 && l.wet > .5 && l.wet < .85, "%zu turns, %zu looks, columns with %zu numbers of sides, %.2f wet", turns.size(), looks.size(), sides.size(), l.wet);
  }
}

/** Dry floor at 0, flooded floor lower, steps between: water stands in what lies lower than it, and nowhere else. */
TEST(floors_at_two_heights) {
  for (const Level& l : Samples()) {
    int odd = 0, wet = 0, edges = 0, steps = 0;
    for (size_t s = 0; s < l.map.shapes.size(); ++s) {
      const plan::Shape& o = l.map.shapes[s];
      if (o.solid) continue;
      const double y = l.floor[s];
      odd += !(o.kind == pools::Step || o.kind == pools::WayOut ? y < 0 && y > -3 : y == 0 || y == pools::kBed);
      wet += o.kind == pools::Step ? l.waterOf[s] < 0 : (l.waterOf[s] >= 0) != (y < pools::kWater); // under steps the water goes on
      odd += o.height < y + 2.1;
    }
    for (const pools::Edge& e : l.edges) {
      const P2 q = (e.a + e.b) * .5;
      edges += !(l.FloorHeight(q - e.n * .05) == 0 && l.FloorHeight(q + e.n * .05) < 0);
    }
    for (const pools::Flight& f : l.flights) {
      const P2 e = plan::Left(f.n) * (f.w / 2 - .05);
      steps += l.FloorHeight(f.at - f.n * .05) != 0 || l.FloorHeight(f.at + f.n * (f.count * f.run + .05)) != pools::kBed;
      for (int k = 0; k < f.count; ++k) for (double t : {-1.0, 0.0, 1.0}) steps += std::abs(l.FloorHeight(f.at + f.n * ((k + .5) * f.run) + e * t) - pools::kBed * (k + 1) / (f.count + 1)) > 1e-9;
    }
    CHECK(odd == 0 && wet == 0, "seed %u: %d floors at another height, %d with water where none can stand or without", l.seed, odd, wet);
    CHECK(edges == 0 && steps == 0, "seed %u: %d edges and %d steps are not where the floor changes", l.seed, edges, steps);
  }
}

/** On foot, no step higher than a person takes: every hall is reached, and every basin can be left again. */
TEST(it_can_be_walked) {
  for (const Level& l : Samples()) {
    std::vector<P2> places;
    for (size_t s = 0; s < l.map.shapes.size(); ++s) { // the middle of what is open of each basin
      const plan::Shape& o = l.map.shapes[s];
      if (o.kind != pools::Basin || o.solid) continue;
      P2 mid;
      for (P2 q : o.p) mid = mid + q * (1.0 / static_cast<double>(o.p.size()));
      if (l.map.FloorAt(mid) == static_cast<int>(s) && l.map.Clear(mid, 1) > .5) places.push_back(mid);
    }
    CHECK(places.size() > 60, "seed %u: %zu basins", l.seed, places.size());
    CanBeWalked(l.map, l.seed, Flat, {l.start.x, l.start.z}, {l.door.x, l.door.z}, l.door.turn, 0, places, l.openings, &l.floor);
  }
}
TEST(doorways_join_two_rooms) { for (const Level& l : Samples()) DoorwaysJoin(l.map, l.seed, l.openings, .94); }

TEST(things_stand_clear) {
  for (const Level& l : Samples()) {
    const std::vector<int> kinds = StandsClear(l.map, l.seed, Flat, static_cast<int>(Thing::Board) + 1);
    for (size_t k = 0; k < kinds.size(); ++k) CHECK(kinds[k] > 0, "none of thing %zu", k);
    std::vector<int> bins(25, 0);
    int afloat = 0;
    for (const plan::Prop& p : l.map.props) {
      ++bins[static_cast<size_t>(std::min(4, static_cast<int>(p.x / 100)) + 5 * std::min(4, static_cast<int>(p.z / 90)))];
      if (Flat(p)) afloat += !l.Wet({p.x, p.z});
    }
    for (int b : bins) CHECK(b > 60, "seed %u: a part of the baths with only %d things", l.seed, b);
    CHECK(afloat == 0, "seed %u: %d float on dry floor", l.seed, afloat);
    int before = 0; // of a window
    for (const pools::Window& w : l.windows) {
      const plan::P2 e = plan::Left(w.n) * (w.count * yr::school::kPitch / 2 - .1);
      const plan::Poly there = plan::Strip(w.at - e + w.n * .25, w.at + e + w.n * .25, .4);
      for (int k : l.map.chunks[static_cast<size_t>(l.map.ChunkOf(w.shape))].props) before += !Flat(l.map.props[static_cast<size_t>(k)]) && plan::Meet(there, l.map.props[static_cast<size_t>(k)].Foot());
    }
    CHECK(before == 0, "seed %u: %d things stand in front of windows", l.seed, before);
  }
}

/** Columns are solid, stand clear of doorways and of each other. */
TEST(columns) {
  for (const Level& l : Samples()) {
    int hollow = 0, tight = 0;
    for (const pools::Column& c : l.columns) {
      hollow += l.map.FloorAt(c.at) >= 0;
      for (int k = 0; k < 8; ++k) { const P2 d{std::cos(k * kPi / 4), std::sin(k * kPi / 4)}; hollow += l.map.FloorAt(c.at + d * (c.r * .97)) >= 0; }
    }
    std::vector<const pools::Column*> by;
    for (const pools::Column& c : l.columns) by.push_back(&c);
    std::sort(by.begin(), by.end(), [](const pools::Column* a, const pools::Column* b) { return a->at.x < b->at.x; });
    for (size_t a = 0; a < by.size(); ++a) for (size_t b = a + 1; b < by.size() && by[b]->at.x - by[a]->at.x < 2.6; ++b) tight += plan::Length(by[a]->at - by[b]->at) < by[a]->r + by[b]->r + .9;
    CHECK(hollow == 0 && tight == 0, "seed %u: %d hollow, %d too close to pass between", l.seed, hollow, tight);
  }
}

/** A hall has windows on one wall at most, over solid ground, and the sun falls in by those that face it. */
TEST(light_from_one_side) {
  for (const Level& l : Samples()) {
    const yr::school::Sun day = pools::Day();
    int off = 0, dark = 0, sunny = 0, two = 0, lamps = 0;
    std::set<int> lit;
    for (size_t k = 0; k < l.windows.size(); ++k) {
      const pools::Window& w = l.windows[k];
      const P2 e = plan::Left(w.n);
      const double half = w.count * yr::school::kPitch / 2;
      off += w.count < 1 || w.head > l.map.HeightAt(w.at + w.n * .1) - .05;
      for (double t = -half + .1; t <= half - .05; t += .4) off += l.map.FloorAt(w.at + e * t + w.n * .05) < 0 || l.map.FloorAt(w.at + e * t - w.n * .05) >= 0;
      const double into = -(day.to.x * w.n.x + day.to.z * w.n.z);
      dark += w.sun && into <= 0;
      sunny += w.sun;
      two += !lit.insert(w.shape).second || l.windowOf[static_cast<size_t>(w.shape)] != static_cast<int>(k);
      lamps += w.lamp < 0 || !l.map.lamps[static_cast<size_t>(w.lamp)].side;
    }
    std::printf("    seed %u: the sun falls in by %d of %zu rows\n", l.seed, sunny, l.windows.size());
    CHECK(off == 0 && dark == 0 && two == 0 && lamps == 0, "seed %u: %d parts of windows off their wall, %d face away from the sun they let in, %d halls with two rows, %d rows give no light", l.seed, off, dark, two, lamps);
    CHECK(sunny > 700, "%d", sunny);
  }
  const yr::school::Sun d = pools::Day();
  CHECK(std::abs(d.to.x * d.to.x + d.to.y * d.to.y + d.to.z * d.to.z - 1) < 1e-12 && d.to.y > .35 && d.to.y < .5, "a low sun");
}

/** What comes in by a doorway is what ran out at its other side, from water nearer to the source: against the ripples one always gets there. */
TEST(ripples_lead_to_their_source) {
  for (const Level& l : Samples()) {
    int moving = 0, still = 0, sources = 0, lost = 0, jump = 0, uphill = 0;
    double most = 0;
    for (size_t k = 0; k < l.waters.size(); ++k) {
      const pools::Water& w = l.waters[k];
      if (w.springs.empty()) { ++still; continue; }
      ++moving;
      const pools::Spring& s = w.springs[0];
      most = std::max(most, s.start);
      if (s.start == 0) { ++sources; CHECK(plan::Length(s.at - P2{l.door.x, l.door.z}) < 6 && KindAt(l, P2{l.door.x, l.door.z} - P2{std::cos(l.door.turn), std::sin(l.door.turn)} * .3) == pools::Source, "seed %u: they start by the steps that lead on", l.seed); continue; }
      bool found = false;
      for (double way : {-1.0, 1.0}) {
        const P2 n = plan::Left(s.across) * way;
        for (double t = .1; t < 6 && !found; t += .08) {
          const P2 q = s.at + n * t;
          const int kind = KindAt(l, q), b = WaterAt(l, q);
          if (kind < 0) break;
          if (kind == pools::Doorway || kind == pools::Step || b < 0 || b == static_cast<int>(k)) continue;
          const pools::Water& from = l.waters[static_cast<size_t>(b)];
          if (from.springs.empty() || from.springs[0].start >= s.start) break; // the way in
          found = true;
          const pools::Ripples r = pools::At(l, b, q);
          uphill += r.first.high <= 0;
          jump += r.first.high > 0 && std::abs(r.first.gone + t - s.start) > 1.2;
          break;
        }
      }
      lost += !found;
    }
    std::printf("    seed %u: %d bodies of water move, %d lie still; the farthest ripples have come %.0f m\n", l.seed, moving, still, most);
    CHECK(sources == 1 && lost == 0, "seed %u: %d sources, %d halls whose ripples come from nowhere", l.seed, sources, lost);
    CHECK(jump <= moving / 100 && uphill <= moving / 33, "seed %u: %d doorways where they do not fit together, %d where none run on the side they come from", l.seed, jump, uphill);
  }
}

TEST(ripples_can_be_read) {
  for (const Level& l : Samples()) {
    Rng r(5);
    // they run away from where they come in, and get no lower than can be seen
    int points = 0, calm = 0, astray = 0, both = 0;
    double low = 9;
    for (int t = 0; t < 4000; ++t) {
      const P2 q = OpenPoint(l.map, r, .3);
      const int b = WaterAt(l, q), kind = KindAt(l, q);
      if (b < 0 || kind == pools::Basin) continue;
      ++points;
      const pools::Ripples o = pools::At(l, b, q);
      if (o.first.high <= 0) { ++calm; continue; }
      low = std::min(low, l.waters[static_cast<size_t>(b)].strength);
      const pools::Ripples on = pools::At(l, b, q + o.first.way * .05);
      astray += std::abs(plan::Length(o.first.way) - 1) > 1e-9 || o.first.high > 1 || (on.first.high > 0 && std::abs(on.first.gone - o.first.gone - .05) > .03);
      both += o.second.high > .1;
    }
    // behind a column, on the side away from where they come in, the water lies still
    int seen = 0, quiet = 0;
    for (const pools::Column& c : l.columns) {
      const int b = l.waterOf[static_cast<size_t>(c.shape)];
      if (b < 0 || l.waters[static_cast<size_t>(b)].springs.size() != 1 || l.waters[static_cast<size_t>(b)].arc >= 0) continue;
      const pools::Spring& s = l.waters[static_cast<size_t>(b)].springs[0];
      const P2 to = plan::Unit(s.at - c.at), before = c.at + to * (c.r * 1.09 + .25), behind = c.at - to * (c.r * 1.09 + .12);
      if (plan::Length(s.at - c.at) < 2.5 || WaterAt(l, before) != b || WaterAt(l, behind) != b) continue;
      const double front = pools::At(l, b, before).first.high;
      if (front < .1) continue;
      ++seen;
      quiet += pools::At(l, b, behind).first.high < .45 * front;
    }
    std::printf("    seed %u: %d of %d places in water lie still, %d have a second set; behind %d of %d columns it is quieter\n", l.seed, calm, points, both, quiet, seen);
    CHECK(calm < points * .3 && calm > points / 100 && low > .45 && astray <= points / 200, "seed %u: %d still, the weakest %.2f, %d run astray", l.seed, calm, low, astray);
    CHECK(both > points / 50 && both < points / 2, "seed %u: %d with a second set", l.seed, both);
    CHECK(seen > 300 && quiet > seen * .9, "seed %u: %d of %d", l.seed, quiet, seen);
  }
}

TEST(the_start_shows_the_rule) {
  for (const Level& l : Samples()) {
    const P2 q{l.start.x, l.start.z};
    const int b = WaterAt(l, q);
    CHECK(b >= 0 && !l.waters[static_cast<size_t>(b)].back, "seed %u: in water, one set of ripples", l.seed);
    const pools::Ripples o = pools::At(l, b, q);
    const pools::Spring& s = l.waters[static_cast<size_t>(b)].springs[0];
    CHECK(o.first.high > .2 && l.map.Sees(q, s.at) && plan::Dot(plan::Facing(l.start.yaw), plan::Unit(s.at - q)) > .99, "seed %u: they run towards the player, who sees where they come in", l.seed);
    CHECK(l.walk > 190 && l.walk < 420, "seed %u: %.0f m", l.seed, l.walk);
    int columns = 0;
    for (const pools::Column& c : l.columns) columns += c.shape == l.map.FloorAt(q);
    CHECK(l.windowOf[static_cast<size_t>(l.map.FloorAt(q))] >= 0, "seed %u: by daylight, %d columns", l.seed, columns);
  }
}

TEST(the_way_out) {
  for (const Level& l : Samples()) {
    const P2 in{std::cos(l.door.turn), std::sin(l.door.turn)}, door{l.door.x, l.door.z};
    const double len = pools::kDown * pools::kDownRun;
    for (int k = 0; k < pools::kDown; ++k) {
      const P2 q = door + in * ((k + .5) * pools::kDownRun);
      CHECK(KindAt(l, q) == pools::WayOut && std::abs(l.FloorHeight(q) - pools::kBed + pools::kRise * (k + 1)) < 1e-9, "seed %u: step %d", l.seed, k);
    }
    CHECK(l.FloorHeight(door - in * .1) == pools::kBed, "from the bed");
    const auto Past = [&](double t) { return pools::PastDoor(l, (door + in * t).x, (door + in * t).z); };
    CHECK(!Past(-.5) && !Past(1.2) && Past(2.0) && Past(len) && !pools::PastDoor(l, l.start.x, l.start.z), "it counts once the eyes come near the water");
    // where it counts the eyes are still over the water, but no farther than a hand
    const double eyes = l.FloorHeight(door + in * 1.7) + 1.45;
    CHECK(eyes > pools::kWater && eyes < pools::kWater + .45, "the eyes are %.2f over it", eyes - pools::kWater);
    CHECK(l.map.Clear({l.start.x, l.start.z}, 1.2) > .7, "a person fits");
  }
}

TEST(what_lamps_light) { WhatLampsLight(Samples()[0].map, 12, 40, 60); }

TEST(the_same_every_time) {
  Level again;
  const Level& l = Samples()[0];
  const auto t1 = std::chrono::steady_clock::now();
  CHECK(pools::Build(again, l.seed), "again");
  const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t1).count();
  bool same = again.map.sides.size() == l.map.sides.size() && again.map.lamps.size() == l.map.lamps.size() && again.windows.size() == l.windows.size() && again.map.props.size() == l.map.props.size() && again.slabs.size() == l.slabs.size();
  for (size_t k = 0; same && k < l.map.props.size(); ++k) same = again.map.props[k].x == l.map.props[k].x && again.map.props[k].turn == l.map.props[k].turn;
  CHECK(same && pools::Print(again) == pools::Print(l) && pools::Print(l) != pools::Print(Samples()[1]), "two builds of one seed differ");
  std::printf("    %.2f s\n", s);
  CHECK(s < 40, "%.1f s", s);
}

TEST(other_seeds) { for (uint32_t seed : {1u, 2u, 99u}) { Level l; CHECK(pools::Build(l, seed), "seed %u", seed); } }
TEST(more_seeds) { for (uint32_t seed : {1234567u, 31u, 4242u}) { Level l; CHECK(pools::Build(l, seed), "seed %u", seed); } }

int main(int argc, char** argv) { return RunTests(argc, argv, "yr_level7_tests"); }
