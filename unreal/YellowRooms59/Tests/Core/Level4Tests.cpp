// Tests for Level 4, Starling Lane School (YRSchool): the map every plan level must be, windows and the sun
// that falls through them, what tells the right time, and the clock that opens the way out.
#include "PlanChecks.h"

#include <map>

#include "Core/YRSchool.h"

using namespace planchecks;
using yr::Camera2D;
using yr::school::Hung;
using yr::school::Level;
using yr::school::Sun;
using yr::school::V3;
namespace school = yr::school;
namespace plan = yr::plan;

/** The game's own school and another. */
static const std::vector<Level>& Samples() {
  static std::vector<Level> all;
  if (!all.empty()) return all;
  all.resize(2);
  const uint32_t seeds[] = {20190513u, 7u};
  for (size_t k = 0; k < 2; ++k) CHECK(school::Build(all[k], seeds[k]), "level, seed %u", seeds[k]);
  return all;
}
static bool Flat(const plan::Prop&) { return false; }
static int KindAt(const Level& l, P2 q) { const int s = l.map.FloorAt(q); return s < 0 ? -1 : l.map.shapes[static_cast<size_t>(s)].kind; }

TEST(floors_covered_once) { for (const Level& l : Samples()) FloorsOnce(l.map, l.seed); }
TEST(walls_where_floor_ends) { for (const Level& l : Samples()) WallsWhereFloorEnds(l.map, l.seed); }
TEST(folded_passages) { for (const Level& l : Samples()) FoldedPassages(l.map, l.seed, 10, 60); }
TEST(chunks_hold_everything) {
  for (const Level& l : Samples()) {
    ChunksHoldAll(l.map, l.seed, 45, 40);
    size_t o = 0, s = 0, w = 0, h = 0;
    for (const school::Dressing& d : l.dressing) { o += d.openings.size(); s += d.shuts.size(); w += d.windows.size(); h += d.hung.size(); }
    CHECK(o == l.openings.size() && s == l.shuts.size() && w == l.windows.size() && h == l.hung.size(), "each doorway, door, window and board once");
  }
}
TEST(what_lamps_light) { WhatLampsLight(Samples()[0].map, 9, 40, 40); }

TEST(the_school_is_large_and_varied) {
  for (const Level& l : Samples()) {
    const Plan& m = l.map;
    double open = 0;
    int kinds[school::WayOut + 1] = {};
    for (size_t k = 0; k < m.shapes.size(); ++k) {
      if (m.shapes[k].solid) continue;
      double a = 0;
      for (const Poly& p : m.Showing(static_cast<int>(k))) a += plan::Area(p);
      open += a;
      kinds[m.shapes[k].kind] += a > 1.5;
    }
    std::set<int> angles;
    for (const plan::Side& s : m.sides) if (plan::Length(s.b - s.a) > 1) { const P2 e = plan::Unit(s.b - s.a); angles.insert(static_cast<int>(std::lround(std::remainder(std::atan2(e.z, e.x), kPi / 2) * 180 / kPi))); }
    int hung[6] = {};
    for (const school::OnWall& h : l.hung) ++hung[static_cast<int>(h.kind)];
    std::printf("    seed %u: %.0f m2 of floor, %d rooms (%d classrooms, %d stores, %d odd, %d staff rooms, %d yards), %zu doorways, %zu shut doors, %zu rows of windows, %d blackboards, %d timetables, %d dials, %zu lamps, %zu things, walls at %zu angles\n",
                l.seed, open, l.rooms, kinds[school::Class], kinds[school::Store], kinds[school::Odd], kinds[school::Staff], kinds[school::Yard], l.openings.size(), l.shuts.size(), l.windows.size(), hung[0], hung[1], hung[3], m.lamps.size(), m.props.size(), angles.size());
    CHECK(m.w == 500 && m.d == 320 && open > 100000 && l.rooms > 2800, "size: %.0f m2, %d rooms", open, l.rooms);
    CHECK(kinds[school::Class] > 1800 && kinds[school::Store] > 300 && kinds[school::Odd] > 150 && kinds[school::Staff] > 20 && kinds[school::Yard] >= 10 && kinds[school::Library] >= 3 && kinds[school::Gym] >= 2 && kinds[school::Assembly] >= 2 && kinds[school::Clock] == 1, "a kind of room there is hardly any of");
    CHECK(hung[0] > 1800 && hung[1] > 500 && hung[2] > 20 && hung[3] > 800, "%d %d %d %d", hung[0], hung[1], hung[2], hung[3]);
    CHECK(angles.size() > 30, "walls at only %zu angles", angles.size());
    for (const plan::Side& s : m.sides) CHECK(std::min(std::min(s.a.x, s.b.x), std::min(s.a.z, s.b.z)) > .3 && std::max(s.a.x, s.b.x) < m.w - .3 && std::max(s.a.z, s.b.z) < m.d - .3, "a wall on the edge of the map");
  }
}

TEST(it_can_be_walked) { for (const Level& l : Samples()) {
  std::vector<P2> to{P2{l.clock.x, l.clock.z} + l.clock.n * .9};
  for (const school::Stairs& s : l.stairs) to.push_back(s.face - s.in * .8);
  const school::Stairs& s = l.stairs[0];
  CanBeWalked(l.map, l.seed, Flat, {l.start.x, l.start.z}, s.face, std::atan2(s.in.z, s.in.x), 2.4, to, l.openings);
} }
TEST(doorways_join_two_rooms) { for (const Level& l : Samples()) DoorwaysJoin(l.map, l.seed, l.openings, .94); }

TEST(furniture_stands_clear) {
  for (const Level& l : Samples()) {
    const std::vector<int> kinds = StandsClear(l.map, l.seed, Flat, static_cast<int>(school::Thing::Cartons) + 1);
    for (size_t k = 0; k < kinds.size(); ++k) CHECK(kinds[k] > 0, "none of thing %zu", k);
    CHECK(kinds[0] > 5000 && l.organs.size() >= 1, "%d desks, %zu organs", kinds[0], l.organs.size());
    // most wings keep their furniture: no large part of the map stands empty
    std::vector<int> bins(50, 0), rooms(50, 0);
    const auto Bin = [&](double x, double z) { return static_cast<size_t>(std::min(9, static_cast<int>(x / 50)) + 10 * std::min(4, static_cast<int>(z / 64))); };
    for (const plan::Prop& p : l.map.props) ++bins[Bin(p.x, p.z)];
    for (int b : bins) CHECK(b > 120, "seed %u: a part of the school with only %d things", l.seed, b);
  }
}

TEST(on_the_walls) {
  for (const Level& l : Samples()) {
    const Plan& m = l.map;
    int off = 0;
    std::vector<OnAWall> on;
    for (const school::Shut& s : l.shuts) { off += !FlatOnWall(m, s.at, s.n, .55, 2.3); on.push_back({s.at, s.n, .55}); }
    for (const school::OnWall& h : l.hung) { off += !FlatOnWall(m, h.at, h.n, h.w / 2, h.y + h.h / 2); on.push_back({h.at, h.n, h.w / 2, h.y - h.h / 2, h.y + h.h / 2}); }
    for (const school::Window& w : l.windows) {
      const double half = w.count * school::kPitch / 2 - .45;
      const int kind = m.shapes[static_cast<size_t>(w.shape)].kind;
      off += !FlatOnWall(m, w.at, w.n, half, school::HeadOf(kind));
      on.push_back({w.at, w.n, half});
    }
    on.push_back({{l.clock.x, l.clock.z}, l.clock.n, 1.8});
    CHECK(off == 0, "seed %u: %d doors, boards and windows are not flat on a wall", l.seed, off);
    const int over = Overlapping(on);
    CHECK(over == 0, "seed %u: %d hang over another", l.seed, over);
    // nothing tall stands before a window or a board
    int hidden = 0;
    std::map<int, std::vector<int>> in;
    for (size_t k = 0; k < m.props.size(); ++k) if (m.props[k].h > 1.0) in[m.props[k].shape].push_back(static_cast<int>(k));
    for (const school::Window& w : l.windows) for (int k : in[w.shape]) hidden += plan::Meet(m.props[static_cast<size_t>(k)].Foot(), plan::Strip(w.at, w.at + w.n * .28, w.count * school::kPitch - .8));
    for (const school::OnWall& h : l.hung) if (h.kind != Hung::Drawing && h.kind != Hung::Dial && h.kind != Hung::Map) for (int k : in[h.shape]) hidden += plan::Meet(m.props[static_cast<size_t>(k)].Foot(), plan::Strip(h.at, h.at + h.n * .5, h.w - .02));
    CHECK(hidden == 0, "seed %u: %d windows and boards are hidden", l.seed, hidden);
  }
}

/** Every window lamp shines into the room it belongs to. */
TEST(nothing_before_doors_and_drawings) {
  for (const Level& l : Samples()) {
    int doors = 0, hung = 0;
    const auto High = [](const plan::Prop& p) { return p.h; };
    for (const school::Shut& s : l.shuts) doors += Before(l.map, s.at, s.n, .5, High) > 0;
    for (const school::OnWall& h : l.hung) if (h.kind == school::Hung::Drawing || h.kind == school::Hung::Map) hung += Before(l.map, h.at, h.n, h.w / 2, High) > h.y - h.h / 2;
    CHECK(l.shuts.size() > 2000 && l.hung.size() > 10000, "seed %u: %zu shut doors and %zu things on the walls", l.seed, l.shuts.size(), l.hung.size());
    CHECK(doors == 0 && hung == 0, "seed %u: something stands before %d doors, %d drawings and maps", l.seed, doors, hung);
  }
}

TEST(windows_are_lamps) {
  for (const Level& l : Samples()) {
    int wrong = 0, count = 0;
    for (size_t k = 0; k < l.windows.size(); ++k) {
      const school::Window& w = l.windows[k];
      if (w.lamp < 0) continue;
      ++count;
      const plan::Lamp& p = l.map.lamps[static_cast<size_t>(w.lamp)];
      wrong += !p.side || p.shape != w.shape || plan::Dot({std::cos(p.turn), std::sin(p.turn)}, w.n) < .999 || l.map.FloorAt({p.x, p.z}) != w.shape || p.y > l.map.HeightAt({p.x, p.z}) - .3 || l.windowOf[static_cast<size_t>(w.shape)] != static_cast<int>(k);
    }
    CHECK(wrong == 0 && count > 1200, "seed %u: %d of %d", l.seed, wrong, count);
    // where the sun is drawn on the floor, the whole oblong is one floor
    int broken = 0, sunny = 0;
    for (const school::Window& w : l.windows) {
      if (!w.sun || l.map.shapes[static_cast<size_t>(w.shape)].kind == school::Hall) continue;
      ++sunny;
      for (const plan::Side& s : l.map.sides) if (s.shape == w.shape && plan::Dot(s.n, w.n) < -.99 && std::abs(plan::Dot(s.a - w.at, w.n)) < .5) ++broken;
    }
    CHECK(broken == 0 && sunny > 500, "seed %u: %d of %d", l.seed, broken, sunny);
  }
}

TEST(the_sun) {
  // it rises in the east, stands high in the south at noon and stopped low in the west
  const Sun dawn = school::SunAt(10), noon = school::SunAt(360), late = school::SunAt(school::kStopped);
  CHECK(dawn.to.x > .9 && std::abs(noon.to.x) < .01 && noon.to.z > .5 && noon.to.y > .75 && late.to.x < -.9 && late.to.y < .2 && late.to.y > .05, "its path");
  CHECK(late.g < .6 && late.b < .3 && noon.g > .9 && noon.lux > late.lux * 1.5, "its colour");
  for (double t = 0; t <= school::kDay; t += 7) { const Sun s = school::SunAt(t); CHECK(std::abs(s.to.x * s.to.x + s.to.y * s.to.y + s.to.z * s.to.z - 1) < 1e-9 && s.to.y > 0, "a direction above the ground"); }
  // through two windows that face west, late: the light lies on the floor in patches as large as the panes stretched by the low sun
  const P2 n{1, 0}; // the wall's face looks east, so the windows look west
  const double head = 2.75;
  double lit = 0, all = 0;
  for (double u = -4; u < 4; u += .02) for (double d = .02; d < 40; d += .04) { const double s = school::SunThrough(u, d, 0, n, 2, head, late); CHECK(s >= 0 && s <= 1, "a share"); lit += s * .02 * .04; all += s; }
  const double out = -late.to.x, panes = 2 * school::kPane * (head - school::kSill), want = panes * out / late.to.y;
  std::printf("    %.1f m2 of floor lit through %.1f m2 of glass, %.1f if there were no bars\n", lit, panes, want);
  CHECK(all > 0 && lit < want && lit > want * .82, "%.2f of %.2f", lit, want);
  CHECK(school::SunThrough(1.5, .001, 1.4, n, 2, head, late) > .9 && school::SunThrough(1.5, .001, .8, n, 2, head, late) == 0 && school::SunThrough(0, .001, 1.5, n, 2, head, late) == 0, "at the glass: pane, sill and the pier between the two");
  CHECK(school::SunThrough(1.2, 1, .4, {-1, 0}, 2, head, late) == 0, "none through windows that look east");
  CHECK(school::SunThrough(1.2, 1, .4, n, 0, head, late) == 0, "none where there is no window");
  // at the hour it stopped, many rooms have sun; and every room gets some at some time of the day or none ever
  const Level& l = Samples()[0];
  int now = 0, west = 0;
  for (const school::Window& w : l.windows) if (w.lamp >= 0) { ++west; now += school::Facing(w, late) > .3; }
  std::printf("    at the start the sun shines into %d of %d rooms with windows\n", now, west);
  CHECK(now > west * .4 && now < west * .85, "%d of %d", now, west);
}

/** What tells the right time can be found, and near by. */
TEST(the_clues) {
  for (const Level& l : Samples()) {
    const Plan& m = l.map;
    std::set<int> many;
    for (int k : l.week.lessons) { CHECK(k >= 4 && k <= 8, "%d lessons", k); many.insert(k); }
    CHECK(many.size() == 5 && l.week.today >= 0 && l.week.today < 5, "every day has another number of lessons");
    for (int k = 0; k < 8; ++k) CHECK(l.week.ends[k] % 5 == 0 && l.week.ends[k] > (k ? l.week.ends[k - 1] + 40 : 120) && l.week.ends[k] < school::kStopped, "lesson %d ends at %d", k, l.week.ends[k]);
    std::printf("    seed %u: day %d has %d lessons\n", l.seed, l.week.today, l.week.lessons[l.week.today]);
    int board = 0, table = 0;
    const int room = m.FloorAt({l.start.x, l.start.z});
    P2 dir;
    for (const school::OnWall& h : l.hung) {
      if (h.shape != room) continue;
      board += h.kind == Hung::Board && m.Sees({l.start.x, l.start.z}, h.at + h.n * .1);
      if (h.kind == Hung::Board) dir = plan::Unit(h.at - P2{l.start.x, l.start.z});
      table += h.kind == Hung::Timetable;
    }
    CHECK(board == 1 && table == 1, "seed %u: %d boards and %d timetables where it begins", l.seed, board, table);
    CHECK(plan::Dot(dir, plan::Facing(l.start.yaw)) > .8, "seed %u: one begins looking at the board", l.seed);
    int dials = 0;
    for (const school::OnWall& h : l.hung) if (h.kind == Hung::Lessons) { ++dials; CHECK(KindAt(l, h.at + h.n * .2) == school::Staff, "the dials hang in a staff room"); }
    CHECK(dials > 20, "seed %u: %d rows of dials", l.seed, dials);
  }
}

TEST(the_stairs) {
  for (const Level& l : Samples()) {
    const Plan& m = l.map;
    const P2 start{l.start.x, l.start.z}, clock{l.clock.x, l.clock.z};
    std::printf("    seed %u: %zu flights of stairs, %.0f to %.0f m from the start on foot\n", l.seed, l.stairs.size(), l.stairs[0].walk, l.stairs.back().walk);
    CHECK(l.stairs.size() >= 5 && l.stairs[0].walk > 60 && l.stairs[0].walk < 131, "%zu flights, the first at %.0f m", l.stairs.size(), l.stairs[0].walk);
    CHECK(FlatOnWall(m, clock, l.clock.n, 1.7, 4.1) && KindAt(l, clock + l.clock.n * .3) == school::Clock, "seed %u: room for the dial", l.seed);
    CHECK(m.Clear(start, 1) > .6 && KindAt(l, start) == school::Class, "a classroom");
    int lamps = 0;
    for (int k : l.under) lamps += k >= 0;
    CHECK(l.under.size() == m.lamps.size() && lamps == static_cast<int>(l.stairs.size()), "a lamp over each: %d", lamps);
    for (size_t k = 0; k < l.stairs.size(); ++k) {
      const school::Stairs& s = l.stairs[k];
      const auto At = [&](double t) { return s.face + s.in * t; };
      CHECK(KindAt(l, At(.1)) == school::WayOut && KindAt(l, At(school::kLanding + .1)) == school::Well && m.FloorAt(At(school::kWellLong + .1)) < 0, "a landing, stairs, an end");
      CHECK(school::kLanding + school::kSteps * school::kTread < school::kWellLong - 1, "room for them");
      for (double t : {.4, 1.9, 3.4, 4.9}) CHECK(KindAt(l, At(-t)) == school::Hall, "seed %u: %.1f m before the stairs", l.seed, t);
      CHECK(m.Sees(At(-6), At(-.1)), "one sees them from afar");
      const auto Past = [&](double t) { return school::PastDoor(l, static_cast<int>(k), At(t).x, At(t).z); };
      CHECK(!Past(-.5) && !Past(1.2) && Past(1.8) && Past(4.5), "it counts from the first step");
      CHECK(!school::PastDoor(l, static_cast<int>(k), start.x, start.z), "and from nowhere else");
      for (size_t o = 0; o < k; ++o) CHECK(plan::Length(l.stairs[o].face - s.face) > 24, "too near each other");
    }
  }
}

TEST(the_bell) {
  using school::Bell;
  for (const Level& l : Samples()) {
    const auto Look = [&](const school::Stairs& s, double back, bool at) { const P2 q = s.face - s.in * back, d = at ? s.in : s.in * -1; return Camera2D{q.x, q.z, plan::YawOf(d), 1.6}; };
    Bell b;
    const Camera2D start{l.start.x, l.start.z, l.start.yaw, 1.6};
    int rings = 0;
    for (double t = 0; t < 60; t += .1) rings += b.Tick(l, start, .1) == Bell::What::Rings;
    CHECK(b.here == 0 && !b.seen && rings >= 6 && rings <= 8, "it rings from the nearest, %d times a minute", rings);
    // seen from down the corridor, and kept in sight: they stay
    for (double t = 0; t < 60; t += .1) CHECK(b.Tick(l, Look(l.stairs[0], 7, true), .1) != Bell::What::Gone, "they stay while they are seen");
    CHECK(b.seen && b.here == 0, "seen");
    // turned away from: gone, and never to where one can see them come
    std::set<int> where{0};
    for (int k = 0; k < 12; ++k) {
      const int was = b.here;
      const Camera2D see = Look(l.stairs[static_cast<size_t>(was)], 7, true), away = Look(l.stairs[static_cast<size_t>(was)], 7, false);
      b.Tick(l, see, .1);
      CHECK(b.Tick(l, away, .3) != Bell::What::Gone, "a glance aside does not matter");
      b.Tick(l, see, .1);
      bool gone = false;
      for (double t = 0; t < 2 && !gone; t += .1) gone = b.Tick(l, away, .1) == Bell::What::Gone;
      CHECK(gone && b.here != was && !school::InView(l, b.here, away) && b.times == k + 1, "gone, and not into view");
      const P2 d = l.stairs[static_cast<size_t>(b.here)].face - P2{away.x, away.z};
      CHECK(plan::Length(d) > 22, "%.0f m", plan::Length(d));
      where.insert(b.here);
    }
    CHECK(where.size() >= 3, "only %zu places", where.size());
    // on the way down one need not look back
    Bell c;
    c.here = b.here;
    const school::Stairs& s = l.stairs[static_cast<size_t>(c.here)];
    c.Tick(l, Look(s, 7, true), .1);
    for (double u = 1; u > -1.8; u -= .1) CHECK(c.Tick(l, Look(s, u, false), .5) != Bell::What::Gone, "they went from under someone, %.1f m", u);
  }
}

TEST(the_same_every_time) {
  Level again;
  const Level& l = Samples()[0];
  const auto t1 = std::chrono::steady_clock::now();
  CHECK(school::Build(again, l.seed), "again");
  const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t1).count();
  bool same = again.map.sides.size() == l.map.sides.size() && again.map.lamps.size() == l.map.lamps.size() && again.hung.size() == l.hung.size() && again.map.props.size() == l.map.props.size() && again.clock.x == l.clock.x;
  for (size_t k = 0; same && k < l.map.props.size(); ++k) same = again.map.props[k].x == l.map.props[k].x && again.map.props[k].turn == l.map.props[k].turn;
  CHECK(same && school::Print(again) == school::Print(l) && school::Print(l) != school::Print(Samples()[1]), "two builds of one seed differ");
  std::printf("    %.2f s\n", s);
  CHECK(s < 25, "%.1f s", s);
}

TEST(other_seeds) { for (uint32_t seed : {1u, 2u, 99u}) { Level l; CHECK(school::Build(l, seed), "seed %u", seed); } }
TEST(more_seeds) { for (uint32_t seed : {1234567u, 31u, 4242u}) { Level l; CHECK(school::Build(l, seed), "seed %u", seed); } }

int main(int argc, char** argv) { return RunTests(argc, argv, "Level 4"); }
