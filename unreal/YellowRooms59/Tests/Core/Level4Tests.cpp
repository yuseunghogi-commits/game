// Tests for Level 4, Starling Lane School (YRSchool): the map every plan level must be, windows and the sun
// that falls through them, what tells the right time, and the clock that opens the way out.
#include "PlanChecks.h"

#include <map>

#include "Core/YRSchool.h"

using namespace planchecks;
using yr::school::Clockwork;
using yr::school::Hung;
using yr::school::Level;
using yr::school::Part;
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

TEST(it_can_be_walked) { for (const Level& l : Samples()) CanBeWalked(l.map, l.seed, Flat, {l.start.x, l.start.z}, {l.door.x, l.door.z}, l.door.turn, 2.4, {P2{l.clock.x, l.clock.z} + l.clock.n * .9}, l.openings); }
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
    std::printf("    seed %u: day %d has %d lessons, the last ends at %d:%02d\n", l.seed, l.week.today, l.week.lessons[l.week.today], 6 + l.week.Right() / 60, l.week.Right() % 60);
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
    CHECK(l.staffWalk < 230, "seed %u: %.0f m to a staff room", l.seed, l.staffWalk);
    int dials = 0;
    for (const school::OnWall& h : l.hung) if (h.kind == Hung::Lessons) { ++dials; CHECK(KindAt(l, h.at + h.n * .2) == school::Staff, "the dials hang in a staff room"); }
    CHECK(dials > 20, "seed %u: %d rows of dials", l.seed, dials);
  }
}

TEST(the_clock) {
  const school::Week& w = Samples()[0].week;
  Clockwork c;
  CHECK(c.minutes == school::kStopped && !c.open && !c.Tick(100, w), "it stands still");
  c.Turn(Part::None);
  CHECK(!c.Tick(100, w) && c.minutes == school::kStopped, "nothing turned");
  c.Turn(Part::Minutes);
  CHECK(c.minutes == school::kStopped + 5, "five minutes on");
  for (int k = 0; k < 4; ++k) c.Turn(Part::Minutes);
  CHECK(c.minutes == 5, "past six it is six in the morning");
  // the hands follow, forwards, and only then it counts how long they rest
  double t = 0;
  bool said = false;
  while (!said && t < 60) { const double was = c.shown; said = c.Tick(.05, w); t += .05; CHECK(std::fmod(c.shown - was + school::kDay, school::kDay) < 60, "never backwards"); }
  CHECK(said && !c.open && c.shown == 5 && t > school::kRestSeconds && t < 8, "wrong: it strikes after %.1f s", t);
  CHECK(!c.Tick(100, w), "once");
  CHECK(school::Over(w, 5) == 0 && school::Over(w, w.ends[2]) == 3 && school::Over(w, w.ends[2] - 5) == 2 && school::Over(w, 719) == 8, "a stroke for every lesson that is over");
  // to the right time, passing others
  int turns = 0;
  while (c.minutes / 60 != w.Right() / 60) { c.Turn(Part::Hours); ++turns; c.Tick(.1, w); }
  while (c.minutes != w.Right()) { c.Turn(Part::Minutes); ++turns; c.Tick(.1, w); if (c.minutes % 60 == 0 && turns > 40) break; }
  CHECK(!c.open, "not before it rests");
  for (t = 0; !c.open && t < 20; t += .05) c.Tick(.05, w);
  CHECK(c.open && turns < 26, "the bell rings after %d turns", turns);
  const int at = c.minutes;
  c.Turn(Part::Hours);
  CHECK(c.minutes == at && c.open, "then it stays");
}

TEST(the_wheels) {
  for (const Level& l : Samples()) {
    const P2 at{l.clock.x, l.clock.z}, q = at + l.clock.n * 1.1;
    const V3 eye{q.x, 1.45, q.z};
    const auto Aim = [&](V3 to) { const double dx = to.x - eye.x, dy = to.y - eye.y, dz = to.z - eye.z, n = std::sqrt(dx * dx + dy * dy + dz * dz); return school::AimedAt(l, eye, {dx / n, dy / n, dz / n}); };
    CHECK(Aim(school::PlaceOf(l, Part::Hours)) == Part::Hours && Aim(school::PlaceOf(l, Part::Minutes)) == Part::Minutes, "seed %u: the wheels can be aimed at", l.seed);
    CHECK(Aim({at.x, 2.75, at.z}) == Part::None, "the dial is no wheel");
    CHECK(FlatOnWall(l.map, at, l.clock.n, 1.7, 4.1), "seed %u: room for the dial", l.seed);
  }
}

TEST(the_way_out) {
  for (const Level& l : Samples()) {
    const Plan& m = l.map;
    const P2 in{std::cos(l.door.turn), std::sin(l.door.turn)}, door{l.door.x, l.door.z}, start{l.start.x, l.start.z}, clock{l.clock.x, l.clock.z};
    std::printf("    seed %u: the door is %.0f m from the start, the clock %.0f m from the door on foot, the next staff room %.0f m from the start\n", l.seed, plan::Length(start - door), l.clockWalk, l.staffWalk);
    CHECK(l.clockWalk >= 119 && l.clockWalk <= 216 && plan::Length(start - door) < 75 && plan::Length(clock - door) > 50, "distances");
    CHECK(m.FloorAt(door + in * .2) >= 0 && m.FloorAt(door + in * 5.5) >= 0 && m.FloorAt(door + in * 5.8) < 0, "a way behind the door that ends");
    // it closes the end of a corridor: one sees it from afar
    for (double t : {1.0, 2.5, 4.0, 5.5}) CHECK(KindAt(l, door - in * (t + .4)) == school::Hall, "seed %u: %.1f m before the door", l.seed, t);
    CHECK(m.Sees(door - in * 6, door - in * .5), "in plain view");
    const auto Past = [&](double t) { return school::PastDoor(l, (door + in * t).x, (door + in * t).z); };
    CHECK(!Past(-.5) && !Past(1.2) && Past(2.6) && Past(4.5), "it counts from well inside");
    CHECK(!school::PastDoor(l, start.x, start.z) && !school::PastDoor(l, clock.x, clock.z), "and from nowhere else");
    CHECK(m.Clear(door + in * 2, 1) > .5 && m.Clear(start, 1) > .6, "a person fits");
    CHECK(KindAt(l, start) == school::Class && KindAt(l, clock + l.clock.n * .3) == school::Clock, "a classroom and the clock room");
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
