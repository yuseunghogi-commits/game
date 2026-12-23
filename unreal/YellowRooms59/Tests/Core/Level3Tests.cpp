// Tests for Level 3, the Lily Bell Inn (YRHotel): the map every plan level must be, doorways and furniture
// that leave the way free, and the rule that makes the way out: things are put right one by one, unseen.
#include "PlanChecks.h"

#include "Core/YRHotel.h"

using namespace planchecks;
using yr::hotel::Keeper;
using yr::hotel::Level;
using yr::hotel::V3;
namespace hotel = yr::hotel;
namespace plan = yr::plan;

/** The game's own inn and another. */
static const std::vector<Level>& Samples() {
  static std::vector<Level> all;
  if (!all.empty()) return all;
  all.resize(2);
  const uint32_t seeds[] = {20190513u, 7u};
  for (size_t k = 0; k < 2; ++k) CHECK(hotel::Build(all[k], seeds[k]), "level, seed %u", seeds[k]);
  return all;
}
static bool Flat(const plan::Prop& p) { return p.kind == static_cast<int>(hotel::Thing::Rug); }

TEST(floors_covered_once) { for (const Level& l : Samples()) FloorsOnce(l.map, l.seed); }
TEST(walls_where_floor_ends) { for (const Level& l : Samples()) WallsWhereFloorEnds(l.map, l.seed); }
TEST(folded_passages) { for (const Level& l : Samples()) FoldedPassages(l.map, l.seed, 12, 60); }
TEST(chunks_hold_everything) {
  for (const Level& l : Samples()) {
    ChunksHoldAll(l.map, l.seed, 45, 40);
    size_t o = 0, s = 0, p = 0;
    for (const hotel::Dressing& d : l.dressing) { o += d.openings.size(); s += d.shuts.size(); p += d.pictures.size(); }
    CHECK(o == l.openings.size() && s == l.shuts.size() && p == l.pictures.size(), "each doorway, door and picture once");
  }
}
TEST(what_lamps_light) { WhatLampsLight(Samples()[0].map, 9, 40, 34); }

TEST(the_inn_is_large_and_varied) {
  for (const Level& l : Samples()) {
    const Plan& m = l.map;
    double open = 0;
    int kinds[hotel::WayOut + 1] = {};
    for (size_t k = 0; k < m.shapes.size(); ++k) {
      if (m.shapes[k].solid) continue;
      double a = 0;
      for (const Poly& p : m.Showing(static_cast<int>(k))) a += plan::Area(p);
      open += a;
      kinds[m.shapes[k].kind] += a > 1.5;
    }
    std::set<int> angles;
    for (const plan::Side& s : m.sides) if (plan::Length(s.b - s.a) > 1) { const P2 e = plan::Unit(s.b - s.a); angles.insert(static_cast<int>(std::lround(std::remainder(std::atan2(e.z, e.x), kPi / 2) * 180 / kPi))); }
    std::printf("    seed %u: %.0f m2 of floor, %d rooms (%d guest, %d bath, %d staff, %d odd, %d lounges, %d dining, %d ball), %zu doorways, %zu numbered doors, %zu pictures, %zu lamps, %zu things, walls at %zu angles\n",
                l.seed, open, l.rooms, kinds[hotel::Guest], kinds[hotel::Bath], kinds[hotel::Staff], kinds[hotel::Odd], kinds[hotel::Lounge], kinds[hotel::Dining], kinds[hotel::Ball], l.openings.size(), l.shuts.size(), l.pictures.size(), m.lamps.size(), m.props.size(), angles.size());
    CHECK(m.w == 480 && m.d == 380 && open > 90000 && l.rooms > 4000, "size: %.0f m2, %d rooms", open, l.rooms);
    CHECK(kinds[hotel::Guest] > 1500 && kinds[hotel::Bath] > 250 && kinds[hotel::Staff] > 700 && kinds[hotel::Odd] > 60 && kinds[hotel::Lounge] >= 8 && kinds[hotel::Dining] >= 3 && kinds[hotel::Ball] >= 4, "a kind of room there is hardly any of");
    CHECK(angles.size() > 30, "walls at only %zu angles", angles.size());
    for (const plan::Side& s : m.sides) CHECK(std::min(std::min(s.a.x, s.b.x), std::min(s.a.z, s.b.z)) > .3 && std::max(s.a.x, s.b.x) < m.w - .3 && std::max(s.a.z, s.b.z) < m.d - .3, "a wall on the edge of the map");
    // the ballrooms are all the same
    std::set<int> sizes;
    for (const plan::Shape& s : m.shapes) if (s.kind == hotel::Ball && !s.solid) sizes.insert(static_cast<int>(std::lround(plan::Area(s.p))));
    CHECK(sizes.size() == 1, "%zu sizes of ballroom", sizes.size());
  }
}

TEST(it_can_be_walked) {
  for (const Level& l : Samples()) {
    const Plan& m = l.map;
    Walk w(m, Flat);
    const P2 start{l.start.x, l.start.z}, in{std::cos(l.door.turn), std::sin(l.door.turn)}, door{l.door.x, l.door.z};
    w.Block(plan::Strip(door - in * .1, door + in * .3, 2.0)); // shut
    CHECK(w.can[static_cast<size_t>(w.At(start))], "seed %u: the start is blocked", l.seed);
    w.From(start);
    const double alone = w.Share();
    CHECK(w.Reached(door - in * .8, .3), "seed %u: the door", l.seed);
    CHECK(w.Reached(P2{l.lever.x, l.lever.z} + l.lever.n * .7, .3), "seed %u: the lever", l.seed);
    CHECK(!w.Reached(door + in * 2, .3), "seed %u: there is a way round the door", l.seed);
    int shut = 0;
    for (const hotel::Opening& o : l.openings) {
      if (w.Reached((o.a + o.b) * .5, .45)) continue;
      if (++shut <= 6) std::printf("      not through: %.2f %.2f, %.2f wide, %.2f long, room %d to %d, clear %.2f %.2f %.2f\n", o.a.x, o.a.z, o.w, plan::Length(o.b - o.a), o.from, o.to, m.Clear(o.a - o.n * .4, 2), m.Clear((o.a + o.b) * .5, 2), m.Clear(o.b + o.n * .4, 2));
    }
    w.ThroughFolds();
    std::printf("    seed %u: %.2f %% of the floor a person fits on can be walked to, %.2f %% without the folded passages; %d of %zu doorways not\n", l.seed, 100 * w.Share(), 100 * alone, shut, l.openings.size());
    CHECK(alone > .97 && w.Share() > .98, "seed %u: %.3f, %.3f", l.seed, alone, w.Share());
    CHECK(shut <= static_cast<int>(l.openings.size() / 200), "seed %u: %d doorways cannot be gone through", l.seed, shut);
    int no = 0;
    for (const plan::Fold& f : m.folds) for (double e : {-1.0, 1.0}) no += !w.Reached(plan::FromFold(f, {e * -plan::kFoldMouth + e * .4, -plan::kFoldPitch * e}), .6);
    CHECK(no == 0, "seed %u: %d mouths of folded passages cannot be reached", l.seed, no);
  }
}

TEST(doorways_join_two_rooms) {
  for (const Level& l : Samples()) {
    const Plan& m = l.map;
    int off = 0, narrow = 0;
    for (const hotel::Opening& o : l.openings) {
      const P2 e = plan::Left(o.n);
      bool ok = m.FloorAt(o.a - o.n * .1) >= 0 && m.FloorAt(o.b + o.n * .1) >= 0 && plan::Length(o.b - o.a) < 5.2 && plan::Dot(plan::Unit(o.b - o.a), o.n) > .999;
      for (double t = .02; t < 1 && ok; t += .16) for (double s : {-.49, 0.0, .49}) ok = m.FloorAt(o.a + (o.b - o.a) * t + e * (s * o.w)) >= 0;
      off += !ok;
      if (!ok) std::printf("      %.3f %.3f to %.3f %.3f, n %.3f %.3f, %.2f wide; floor %d %d\n", o.a.x, o.a.z, o.b.x, o.b.z, o.n.x, o.n.z, o.w, m.FloorAt(o.a - o.n * .1), m.FloorAt(o.b + o.n * .1));
      narrow += o.w < .99;
    }
    CHECK(off == 0 && narrow == 0, "seed %u: %d doorways lead nowhere or are blocked, %d too narrow", l.seed, off, narrow);
    // none runs into another
    int cross = 0;
    for (size_t a = 0; a < l.openings.size(); ++a) for (size_t b = a + 1; b < l.openings.size(); ++b) {
      const hotel::Opening &p = l.openings[a], &q = l.openings[b];
      if (std::abs(p.a.x - q.a.x) > 6 || std::abs(p.a.z - q.a.z) > 6) continue;
      cross += plan::Meet(plan::Strip(p.a, p.b, p.w + .2), plan::Strip(q.a, q.b, q.w + .2));
    }
    CHECK(cross == 0, "seed %u: %d doorways run into each other", l.seed, cross);
  }
}

TEST(furniture_stands_clear) {
  for (const Level& l : Samples()) {
    const Plan& m = l.map;
    int through = 0, on = 0, kinds[20] = {};
    std::vector<std::vector<int>> bins(120 * 96);
    for (size_t k = 0; k < m.props.size(); ++k) {
      const plan::Prop& p = m.props[k];
      ++kinds[p.kind];
      if (Flat(p)) continue;
      for (P2 q : p.Foot(-.02)) through += m.FloorAt(q) < 0;
      through += m.FloorAt({p.x, p.z}) < 0 || p.h > m.HeightAt({p.x, p.z}) - .3;
      const int i = static_cast<int>(p.x / 4), j = static_cast<int>(p.z / 4);
      for (int dj = -1; dj <= 1; ++dj) for (int di = -1; di <= 1; ++di) {
        const int b = (j + dj) * 120 + i + di;
        if (i + di < 0 || i + di >= 120 || b < 0 || b >= static_cast<int>(bins.size())) continue;
        for (int o : bins[static_cast<size_t>(b)]) on += plan::Meet(p.Foot(-.01), m.props[static_cast<size_t>(o)].Foot(-.01));
      }
      bins[static_cast<size_t>(j * 120 + i)].push_back(static_cast<int>(k));
    }
    CHECK(through == 0 && on == 0, "seed %u: %d corners in walls, %d things inside others", l.seed, through, on);
    for (int k = 0; k <= static_cast<int>(hotel::Thing::Radiator); ++k) if (k != static_cast<int>(hotel::Thing::Column)) CHECK(kinds[k] > 0, "none of thing %d", k);
    CHECK(kinds[0] > 1500 && l.music.size() >= 8, "%d beds, %zu phonographs", kinds[0], l.music.size());
  }
}

TEST(on_the_walls) {
  for (const Level& l : Samples()) {
    const Plan& m = l.map;
    int off = 0, over = 0;
    const auto Flush = [&](P2 at, P2 n, double half, double y1) {
      const P2 e = plan::Left(n);
      for (double t : {-half, 0.0, half}) if (m.FloorAt(at + e * t + n * .05) < 0 || m.FloorAt(at + e * t - n * .02) >= 0 || m.HeightAt(at + e * t + n * .05) < y1 + .05) return false;
      return true;
    };
    struct On { P2 at, n; double half; };
    std::vector<On> on; // and none over another
    for (const hotel::Shut& s : l.shuts) { off += !Flush(s.at, s.n, .55, 2.1); on.push_back({s.at, s.n, .55}); CHECK(s.number >= 100 && s.number <= 999, "number %d", s.number); }
    for (const hotel::Picture& p : l.pictures) { const bool flush = Flush(p.at, p.n, p.w / 2 + .03, p.y + p.h / 2); off += !flush; if (!flush) std::printf("      picture %.3f %.3f n %.3f %.3f w %.2f\n", p.at.x, p.at.z, p.n.x, p.n.z, p.w); on.push_back({p.at, p.n, p.w / 2 + .03}); }
    on.push_back({{l.lever.x, l.lever.z}, l.lever.n, .5});
    std::sort(on.begin(), on.end(), [](const On& a, const On& b) { return a.at.x < b.at.x; });
    for (size_t a = 0; a < on.size(); ++a) for (size_t b = a + 1; b < on.size() && on[b].at.x - on[a].at.x < 1.2; ++b)
      over += plan::Length(on[a].at - on[b].at) < on[a].half + on[b].half && plan::Dot(on[a].n, on[b].n) > .99 && std::abs(plan::Dot(on[a].at - on[b].at, on[a].n)) < .05;
    CHECK(off == 0, "seed %u: %d doors and pictures are not flat on a wall", l.seed, off);
    CHECK(over == 0, "seed %u: %d hang over another", l.seed, over);
  }
}

TEST(lamps_and_pictures_in_reach) {
  for (const Level& l : Samples()) {
    const Plan& m = l.map;
    int missed = 0, tried = 0, high = 0;
    const auto Aim = [&](V3 eye, V3 at) { const double dx = at.x - eye.x, dy = at.y - eye.y, dz = at.z - eye.z, n = std::sqrt(dx * dx + dy * dy + dz * dz); return hotel::AimedAt(l, eye, {dx / n, dy / n, dz / n}); };
    for (size_t k = 0; k < m.lamps.size(); ++k) {
      const plan::Lamp& p = m.lamps[k];
      CHECK(m.FloorAt({p.x, p.z}) >= 0 && p.y < m.HeightAt({p.x, p.z}) - .2 && p.y > 1.95, "lamp %zu hangs in the open, over one's head", k);
      if (!p.within) { ++high; continue; }
      ++tried;
      for (double a = 0; a < 6.2; a += .7) {
        const V3 eye{p.x + .5 * std::cos(a), 1.45, p.z + .5 * std::sin(a)};
        if (m.Clear({eye.x, eye.z}, .3) < .25) continue;
        missed += Aim(eye, hotel::PlaceOf(l, hotel::LampThing(static_cast<int>(k)))) != hotel::LampThing(static_cast<int>(k));
        break;
      }
    }
    CHECK(missed == 0 && high < 90, "seed %u: %d of %d lamps cannot be aimed at, %d hang too high", l.seed, missed, tried, high);
    int blind = 0;
    for (size_t k = 0; k < l.pictures.size(); ++k) {
      const hotel::Picture& p = l.pictures[k];
      const P2 q = p.at + p.n * .8;
      if (m.FloorAt(q) < 0 || !m.Sees(q, p.at + p.n * .06)) continue; // too tight to stand before it
      blind += Aim({q.x, 1.45, q.z}, hotel::PlaceOf(l, hotel::PictureThing(static_cast<int>(k)))) != hotel::PictureThing(static_cast<int>(k));
    }
    CHECK(blind <= static_cast<int>(l.pictures.size() / 500), "seed %u: %d of %zu pictures cannot be aimed at", l.seed, blind, l.pictures.size());
    const P2 q = P2{l.lever.x, l.lever.z} + l.lever.n * .9;
    CHECK(Aim({q.x, 1.45, q.z}, hotel::PlaceOf(l, hotel::kLever)) == hotel::kLever, "seed %u: the lever", l.seed);
    CHECK(hotel::AimedAt(l, {q.x, 1.45, q.z}, {0, -1, 0}) < 0, "looking at the floor");
    for (int k : {0, 1, 77}) CHECK(hotel::LampOf(hotel::LampThing(k)) == k && hotel::PictureOf(hotel::PictureThing(k)) == k && hotel::LampOf(hotel::PictureThing(k)) < 0 && hotel::PictureOf(hotel::LampThing(k)) < 0, "names");
    CHECK(hotel::LampOf(hotel::kLever) < 0 && hotel::PictureOf(hotel::kLever) < 0, "names");
  }
}

TEST(put_right_one_by_one_unseen) {
  Keeper k;
  CHECK(k.Tick(100, false) == -1 && k.Next() == -1 && !hotel::DoorFree(k), "nothing to do");
  const int a = hotel::LampThing(3), b = hotel::PictureThing(9);
  k.Touch(a);
  k.Touch(b);
  k.Touch(hotel::kLever);
  CHECK(k.queue.size() == 3 && k.Next() == a && k.Untidy(b) && hotel::DoorFree(k), "in the order they were disturbed");
  for (int t = 0; t < 1000; ++t) CHECK(k.Tick(1, true) == -1, "nothing happens while it is watched");
  int right = -1;
  double t = 0;
  while (right < 0 && t < 60) { right = k.Tick(.1, false); t += .1; }
  CHECK(right == a && std::abs(t - hotel::kTidySeconds) < .25, "the first, after %.1f s", t);
  // seen in between: it goes on where it was
  t = 0;
  for (; t < hotel::kTidySeconds / 2; t += .1) CHECK(k.Tick(.1, false) == -1, "not yet");
  CHECK(k.Tick(50, true) == -1, "seen");
  while ((right = k.Tick(.1, false)) < 0 && t < 60) t += .1;
  CHECK(right == b && std::abs(t - hotel::kTidySeconds) < .35, "the second, after %.1f s unseen", t);
  CHECK(hotel::DoorFree(k), "the lever is still down");
  t = 0;
  while ((right = k.Tick(.1, false)) < 0 && t < 60) t += .1;
  CHECK(right == hotel::kLever && !hotel::DoorFree(k) && k.queue.empty(), "and at last the bolt is back");
  k.Touch(b);
  k.Touch(b);
  CHECK(k.queue.empty(), "put right by hand");
}

/** What the inn's keeper waits for: only what is in the picture and behind no wall counts as watched. */
TEST(what_is_watched) {
  const Level& l = Samples()[0];
  int asked = 0, back = 0, wrong = 0;
  for (size_t k = 0; k < l.pictures.size(); k += 7) {
    const hotel::Picture& p = l.pictures[k];
    const int thing = hotel::PictureThing(static_cast<int>(k));
    const P2 eye = p.at + p.n * 1.2;
    if (l.map.FloorAt(eye) < 0 || !l.map.Sees(eye, p.at + p.n * .03)) continue; // another wall stands closer than that
    const P2 d = p.at - eye;
    const double at = std::atan2(-d.x, -d.z); // the yaw that looks at it
    ++asked;
    wrong += !hotel::InView(l, thing, {eye.x, eye.z, at, 1.6}) + !hotel::InView(l, thing, {eye.x, eye.z, at + .7, 1.6}) + hotel::InView(l, thing, {eye.x, eye.z, at + 1.5, 1.6}) + hotel::InView(l, thing, {eye.x, eye.z, at + kPi, 1.6});
    const P2 behind = p.at - p.n * 1.0; // on the other side of its wall, looking its way
    if (l.map.FloorAt(behind) >= 0) { ++back; wrong += hotel::InView(l, thing, {behind.x, behind.z, at + kPi, 1.6}); }
  }
  CHECK(asked > 200 && back > 50 && wrong == 0, "%d of %d and %d", wrong, asked, back);
}

TEST(the_way_out) {
  for (const Level& l : Samples()) {
    const Plan& m = l.map;
    const P2 in{std::cos(l.door.turn), std::sin(l.door.turn)}, door{l.door.x, l.door.z}, start{l.start.x, l.start.z}, lever{l.lever.x, l.lever.z};
    std::printf("    seed %u: the door is %.0f m from the start, the lever %.0f m from the door on foot\n", l.seed, plan::Length(start - door), l.leverWalk);
    // whoever only pulls the lever is always too late, running too; ten things out of order are enough at a run
    const double run = 3.3, walk = 1.5;
    CHECK(l.leverWalk >= 119 && l.leverWalk <= 176, "%.0f m", l.leverWalk);
    CHECK(l.leverWalk / run > hotel::kTidySeconds * 2, "the lever alone is enough");
    CHECK(l.leverWalk / run < hotel::kTidySeconds * 9 && l.leverWalk / walk < hotel::kTidySeconds * 18, "it takes too much");
    CHECK(plan::Length(start - door) < 90 && plan::Length(lever - door) > 25, "distances");
    CHECK(m.FloorAt(door + in * .2) >= 0 && m.FloorAt(door + in * 4.5) >= 0 && m.FloorAt(door + in * 5.1) < 0, "a way behind the door that ends");
    const auto Past = [&](double t) { return hotel::PastDoor(l, (door + in * t).x, (door + in * t).z); };
    CHECK(!Past(-.5) && !Past(.9) && Past(2.0) && Past(3.5), "it counts from well inside");
    CHECK(!hotel::PastDoor(l, start.x, start.z) && !hotel::PastDoor(l, lever.x, lever.z), "and from nowhere else");
    CHECK(m.Clear(door + in * 2, 1) > .5, "a person fits");
    CHECK(m.Clear(start, 1) > .9, "room to stand at the start");
    CHECK(m.shapes[static_cast<size_t>(m.FloorAt(start))].kind == hotel::Lounge && m.shapes[static_cast<size_t>(m.FloorAt(lever + l.lever.n * .3))].kind == hotel::Staff, "a lounge and a staff room");
  }
}

TEST(the_same_every_time) {
  const auto t0 = std::chrono::steady_clock::now();
  Level again;
  const Level& l = Samples()[0];
  const auto t1 = std::chrono::steady_clock::now();
  CHECK(hotel::Build(again, l.seed), "again");
  const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t1).count();
  (void)t0;
  bool same = again.map.sides.size() == l.map.sides.size() && again.map.lamps.size() == l.map.lamps.size() && again.pictures.size() == l.pictures.size() && again.map.props.size() == l.map.props.size() && again.lever.x == l.lever.x;
  for (size_t k = 0; same && k < l.map.props.size(); ++k) same = again.map.props[k].x == l.map.props[k].x && again.map.props[k].turn == l.map.props[k].turn;
  for (size_t k = 0; same && k < l.pictures.size(); ++k) same = again.pictures[k].at.x == l.pictures[k].at.x;
  CHECK(same, "two builds of one seed differ");
  CHECK(hotel::Print(again) == hotel::Print(l) && hotel::Print(l) != hotel::Print(Samples()[1]), "its print");
  std::printf("    %.2f s\n", s);
  CHECK(s < 12, "%.1f s", s);
}

TEST(other_seeds) {
  for (uint32_t seed : {1u, 2u, 99u}) { Level l; CHECK(hotel::Build(l, seed), "seed %u", seed); }
}
TEST(more_seeds) {
  for (uint32_t seed : {1234567u, 31u, 4242u}) { Level l; CHECK(hotel::Build(l, seed), "seed %u", seed); }
}

int main(int argc, char** argv) { return RunTests(argc, argv, "Level 3"); }
