// Tests for Level 10 (YRMetro, YRMetroMesh, YRStationMesh, the stage that runs it): the train and its brake, the station on
// two storeys, and the whole way from the one through the other to the airport's railway.
#include "StageChecks.h"

#include "Core/YRMetro.h"
#include "Mesh/YRMetroMesh.h"

using namespace yr;
using namespace yr::metro;
using namespace stagechecks;
using planchecks::OpenPoint;

namespace {
constexpr double kPi = 3.14159265358979323846;
/** The game's own map and others. */
const uint32_t kSeeds[] = {20190512u, 7u, 11u, 2024u};
const std::vector<Level>& Samples() {
  static std::vector<Level> all;
  if (!all.empty()) return all;
  all.resize(4);
  for (size_t k = 0; k < 4; ++k) CHECK(Build(all[k], kSeeds[k], OnThreads), "level, seed %u", kSeeds[k]);
  return all;
}
std::unique_ptr<Stage> Laid(uint32_t seed) {
  std::unique_ptr<Stage> st = stage::MakeMetro();
  st->each = OnThreads;
  CHECK(st->Build(seed), "the level itself, seed %u", seed);
  return st;
}
bool Flat(const plan::Prop& p) { return p.kind == Rope; }

/** Both storeys on foot, stairs and all: how far it is to the airport's hall from anywhere. */
struct OnFoot {
  const Level& l;
  planchecks::Walk on[2];
  std::vector<int32_t> far[2]; // steps of 10 cm; -1: not from there
  explicit OnFoot(const Level& level) : l(level), on{planchecks::Walk(level.storeys[0].map, Flat), planchecks::Walk(level.storeys[1].map, Flat)} {}
  int Near(int s, P2 q) const {
    const planchecks::Walk& w = on[s];
    for (int e = 0; e < 9; ++e) for (int j = -e; j <= e; ++j) for (int i = -e; i <= e; ++i) { const int c = w.At(q) + j * w.nx + i; if (std::max(std::abs(i), std::abs(j)) == e && c >= 0 && c < w.nx * w.nz && w.can[static_cast<size_t>(c)]) return c; }
    return -1;
  }
  /** One or two of the stairs may be shut (-1: none is). */
  void From(int storey, P2 start, int shut = -1) {
    std::vector<std::pair<int, int>> ring{{storey, Near(storey, start)}}, late; // over the stairs it takes 130 steps
    std::vector<std::vector<std::pair<int, int>>> due;
    for (int s = 0; s < 2; ++s) far[s].assign(on[s].can.size(), -1);
    if (ring[0].second < 0) return;
    int ends[2][64];
    for (size_t k = 0; k < l.stairs.size(); ++k) { ends[0][k] = Near(0, l.stairs[k].At(-.5, 0)); ends[1][k] = Near(1, l.stairs[k].At(kStairsLong + .5, 0)); }
    std::vector<std::pair<int, int>> next;
    far[storey][static_cast<size_t>(ring[0].second)] = 0;
    for (int d = 1; !ring.empty() || d < static_cast<int>(due.size()); ++d) {
      next.clear();
      for (const auto& c : ring) {
        const planchecks::Walk& w = on[c.first];
        for (int e : {-1, 1, -w.nx, w.nx}) { const int o = c.second + e; if (o < 0 || o >= w.nx * w.nz || !w.can[static_cast<size_t>(o)] || far[c.first][static_cast<size_t>(o)] >= 0) continue; far[c.first][static_cast<size_t>(o)] = d; next.push_back({c.first, o}); }
        for (size_t k = 0; k < l.stairs.size(); ++k) if (ends[c.first][k] == c.second && static_cast<int>(k) != shut) { if (due.size() < static_cast<size_t>(d) + 131) due.resize(static_cast<size_t>(d) + 131); due[static_cast<size_t>(d) + 130].push_back({1 - c.first, ends[1 - c.first][k]}); }
      }
      if (d < static_cast<int>(due.size())) for (const auto& c : due[static_cast<size_t>(d)]) if (c.second >= 0 && far[c.first][static_cast<size_t>(c.second)] < 0) { far[c.first][static_cast<size_t>(c.second)] = d; next.push_back(c); }
      ring.swap(next);
    }
  }
  double Share(int s) const { long all = 0, in = 0; for (size_t k = 0; k < far[s].size(); ++k) { all += on[s].can[k]; in += far[s][k] >= 0; } return static_cast<double>(in) / static_cast<double>(std::max(1L, all)); }
  double Metres(int s, P2 q) const { const int c = Near(s, q); return c < 0 || far[s][static_cast<size_t>(c)] < 0 ? -1 : far[s][static_cast<size_t>(c)] * planchecks::Walk::h; }
};

struct Play {
  std::unique_ptr<Stage> st;
  Level l;
  Guide g;
  explicit Play(uint32_t seed) : st(Laid(seed)), g(*st) { CHECK(Build(l, seed, OnThreads), "map"); }
  bool Is(const char* what) const { return st->Doing().find(what) != std::string::npos; }
  /** How far on the short platform is, from where one stands. */
  double Left() const { const std::string s = st->Doing(); const size_t at = s.find("platform "); return at == std::string::npos ? 1e9 : std::atof(s.c_str() + at + 9); }
  /** Before the handle at the rear end of a car, looking at it. */
  void AtHandle(int car) { st->Stand({car * kCarLong + 1.45, 0, .55}, std::atan2(.95, -.5), -.10); st->Step({}, 1 / 60.0); }
  bool Pull() { if (st->Hint().empty()) return false; st->Use(); g.Listen(); return true; }
  void Until(const std::function<bool()>& so, double most) { for (double t = 0; t < most && !so(); t += .02) g.Wait(.02); }
};
} // namespace

// ------------------------------------------------------------------------------------------------ the train
TEST(it_always_slides_as_far) {
  for (double dt : {1 / 240.0, 1 / 60.0, 1 / 30.0, .1}) {
    Drive d;
    double t = 0;
    while (!d.Ready() && t < 90) { d.Step(dt); t += dt; }
    CHECK(d.Ready() && d.doors == 0 && t < 40, "it runs after %.0f s, its doors shut", t);
    d.Pull();
    const double from = d.at;
    int stood = 0, opened = 0;
    double slid = 0, open = 0;
    for (t = 0; t < 60; t += dt) { const int e = d.Step(dt); if (e & Drive::Stood) { ++stood; slid = AlongTo(from, d.at); } opened += (e & Drive::Opened) != 0; open = std::max(open, d.doors); CHECK(d.doors == 0 || d.speed == 0 || d.run == Run::Boarding, "no door opens while it moves"); if (e & Drive::Left) break; }
    CHECK(stood == 1 && std::fabs(slid - kSlide) < 1e-6, "%.2f m at %.0f steps a second", slid, 1 / dt);
    CHECK(opened == 1 && open == 1 && d.run == Run::Riding && d.doors == 0 && t > kStand, "the doors open, and shut after a while (%.0f s)", t);
    d.Pull();
    CHECK(d.run == Run::Riding, "before it is up to speed there is nothing to pull");
  }
}

TEST(what_goes_by) {
  for (const Level& l : Samples()) {
    CHECK(l.marks.size() == static_cast<size_t>(Sight::Count), "seed %u: one of each", l.seed);
    std::set<int> kinds;
    double least = 1e9;
    for (size_t k = 0; k < l.marks.size(); ++k) {
      const Spot &a = l.marks[k], &b = l.marks[(k + 1) % l.marks.size()];
      kinds.insert(static_cast<int>(a.what));
      const double gap = Along(b.at - a.at) - a.half - b.half;
      least = std::min(least, gap);
      CHECK(gap > 1, "seed %u: %d and %d run into each other (%.1f)", l.seed, static_cast<int>(a.what), static_cast<int>(b.what), gap);
      CHECK(std::fabs(AlongTo(l.platform, a.at)) > kPlatform / 2 + a.half, "seed %u: %d stands on the platform", l.seed, static_cast<int>(a.what));
      if (a.what == Sight::Chair) CHECK(std::fabs(Along(l.platform - a.at) - kSlide) < 1e-9 && !a.left, "the chair is one slide before the platform, on the side where the doors open");
    }
    CHECK(kinds.size() == l.marks.size() && least < 1e8, "seed %u: %zu kinds", l.seed, kinds.size());
    CHECK(std::fabs(l.cuts.back() - l.cuts.front() - kRing) < 1e-9, "seed %u: the pieces go once round", l.seed);
    for (size_t k = 0; k + 1 < l.cuts.size(); ++k) {
      CHECK(l.cuts[k + 1] - l.cuts[k] > 4 && l.cuts[k + 1] - l.cuts[k] < 60, "a piece of %.1f m", l.cuts[k + 1] - l.cuts[k]);
      for (const Spot& m : l.marks) CHECK(std::fabs(AlongTo(l.cuts[k], m.at)) > m.half, "seed %u: a cut goes through %d", l.seed, static_cast<int>(m.what));
    }
    // what is lit out there never passes faster than three times a second
    std::vector<double> at;
    for (int k = 0; k + 1 < static_cast<int>(l.cuts.size()); ++k) {
      glow::Field f;
      mesh::BoreLight(l, k, 0, f);
      const double mid = (l.cuts[static_cast<size_t>(k)] + l.cuts[static_cast<size_t>(k) + 1]) / 2;
      for (const glow::Source& s : f.lamps) if (std::fabs(AlongTo(mid + s.at.x, l.platform)) > kPlatform / 2 + 2 && s.reach > 0) at.push_back(Along(mid + s.at.x));
    }
    std::sort(at.begin(), at.end());
    int fast = 0;
    for (size_t k = 0; k + 3 < at.size(); ++k) fast += at[k + 3] - at[k] < kFast - .01 && at[k + 1] - at[k] > .8 && at[k + 2] - at[k + 1] > .8 && at[k + 3] - at[k + 2] > .8;
    CHECK(fast == 0, "seed %u: at %d places four lamps go by within a second", l.seed, fast);
  }
}

TEST(a_ring_of_cars) {
  Play p(7);
  CHECK(!p.st->WayOutOpen() && p.Is("boarding"), "one has just got in (%s)", p.st->Doing().c_str());
  CHECK(std::fabs(p.Left()) < 4, "the platform is still there (%.0f m)", p.Left());
  // the doors are shutting, and nobody gets out any more
  for (int k = 0; k < 150; ++k) p.g.Towards(p.st->ViewNow().eye.x, 9);
  CHECK(p.st->ViewNow().eye.z < kCarHalf && !p.st->WayOutOpen(), "the door does not wait at first");
  p.g.Wait(4);
  CHECK(p.Is("riding") && p.g.Heard("TrainDoors") >= 1 && p.g.Heard("TrainChime") >= 1, "%s", p.st->Doing().c_str());
  // through all of the cars: after the last comes the first
  p.st->Stand({6, 0, 0}, -kPi / 2, 0);
  p.st->Step({}, .02);
  std::vector<int> seen;
  for (int car = 1; car <= kCars + 1; ++car) {
    const int now = std::atoi(p.st->Doing().c_str() + 4);
    if (seen.empty() || seen.back() != now) seen.push_back(now);
    // one goes ahead, whatever the numbers do
    for (double gone = 0, x = p.st->ViewNow().eye.x; gone < kCarLong && p.g.spent < 200;) { const double e = p.st->ViewNow().eye.x; p.g.Towards(e + 3, 0); double d = p.st->ViewNow().eye.x - e; if (d < -90) d += kTrain; gone += d; (void)x; if (d < 1e-4) break; }
  }
  CHECK(seen.size() == static_cast<size_t>(kCars) + 1 && seen.front() == seen.back(), "%zu cars, from %d to %d", seen.size(), seen.front(), seen.back());
  CHECK(p.g.Heard("RailBeat") > 60, "over the joints of the rails (%d)", p.g.Heard("RailBeat"));
  // the platform goes by again and again, and it does not stop
  int by = 0;
  double was = p.Left();
  const int twice = static_cast<int>(2 * kRing / kFast * 10);
  for (int k = 0; k < twice; ++k) { p.g.Wait(.1); const double now = p.Left(); by += was > 0 && was < 40 && now <= 0; was = now; }
  CHECK(by == 2 && p.Is("riding"), "%d times in %d s", by, twice / 10);
}

TEST(the_brake) {
  Play p(20190512);
  const std::unique_ptr<Stage> twin = Laid(20190512);
  Kept(*p.st, *twin, "at the start");
  p.AtHandle(2);
  CHECK(p.st->Hint().empty(), "not before it is up to speed");
  p.Until([&] { return !p.st->Hint().empty(); }, 60);
  CHECK(p.st->Hint() == "pull the emergency brake", "then it can be pulled");
  // anywhere: it takes its time, and behind the doors there is a wall
  p.Until([&] { return p.Left() < -100 && p.Left() > -300; }, 90);
  const double from = p.Left();
  CHECK(p.Pull() && p.Is("sliding") && p.g.Heard("BrakeHandle") == 1, "pulled");
  CHECK(!p.Pull(), "once is all");
  Kept(*p.st, *twin, "sliding");
  double lean = 0;
  std::vector<stage::Loop> loops;
  float squeal = 0;
  p.Until([&] { p.st->Hear(loops); for (const auto& s : loops) if (std::string(s.name) == "TrainBrake") squeal = std::max(squeal, s.volume); for (int m = 0; m < p.st->Movers(); ++m) lean = std::max(lean, std::fabs(p.st->MoverAt(m).y.z)); return p.Is("standing"); }, 40);
  CHECK(squeal > .3f && p.g.Heard("LightsOut") == 1, "it is heard, and the lights go out");
  CHECK(std::fabs(from - p.Left() - kSlide) < 2, "it slid %.0f m", from - p.Left());
  p.g.Wait(.4);
  CHECK(p.st->AirNow().light < .05, "for a moment it is dark");
  Wants(*p.st, "standing in the tunnel", 160);
  p.g.Wait(4);
  CHECK(p.g.Heard("TrainDoors") >= 1 && p.st->AirNow().light > .95, "then there is some light again, and the doors are open");
  Meshes(*p.st, Layout::Metro, 0, 1, 100000);
  for (int door = 0; door < 2; ++door) {
    const double x = DoorAt(4 + door);
    p.st->Stand({x, 0, 0}, kPi, 0);
    for (int k = 0; k < 100; ++k) p.g.Towards(x, 9);
    const double z = p.st->ViewNow().eye.z;
    CHECK(z > kCarHalf - .45 && z < kEdge + .1 && !p.st->WayOutOpen(), "there is a wall (z %.2f)", z);
  }
  // it waits for whoever stands in the door, then shuts it and goes on, now without its lamps
  p.g.Wait(kStand + 4);
  CHECK(p.Is("standing") || p.Is("closing"), "%s", p.st->Doing().c_str());
  p.st->Stand({30, 0, 0}, 0, 0);
  p.Until([&] { return p.Is("riding"); }, 40);
  CHECK(p.Is("riding"), "%s", p.st->Doing().c_str());
  std::vector<stage::Want> want;
  p.st->Wanted(want);
  int dim = 0;
  for (const stage::Want& w : want) if (w.part < kCars) dim += p.st->LookOf(w) != 0;
  CHECK(dim > 8, "%d cars with their emergency lamps", dim);
  Kept(*p.st, *twin, "after the first stop");
  p.st->Restart();
  want.clear();
  p.st->Wanted(want);
  CHECK(p.st->LookOf(want[0]) == 0 && p.Is("boarding"), "begun again it is as it was");
}

/** Pulled just as the chair goes by the handle: does a door get to the platform? `late` s too late. */
static bool ToThePlatform(Play& p, int car, double late) {
  p.st->Restart();
  p.g.Wait(26);
  p.AtHandle(car);
  p.Until([&] { return p.Left() > kSlide + 30 && p.Left() < kSlide + 60; }, 90);
  p.Until([&] { return p.Left() <= kSlide - late * kFast; }, 20);
  if (!p.Pull()) return false;
  p.Until([&] { return p.Is("standing"); }, 40);
  p.g.Wait(3);
  double best = 1e9;
  for (int d = car * 2; d < car * 2 + 2; ++d) if (std::fabs(DoorAt(d) - p.st->ViewNow().eye.x) < std::fabs(best - p.st->ViewNow().eye.x)) best = DoorAt(d);
  p.g.Go(best, 0, .3, 5);
  p.g.Go(best, 2.8, .4, 5);
  return p.st->WayOutOpen();
}

TEST(when_the_chair_goes_by) {
  Play p(11);
  for (int car : {0, 5, 13}) CHECK(ToThePlatform(p, car, 0), "from car %d", car + 1);
  int early = 0, late = 0;
  for (double s : {.2, .4}) { early += ToThePlatform(p, 3, -s); late += ToThePlatform(p, 3, s); }
  CHECK(early == 2 && late == 2, "nobody has to be quicker than that (%d, %d)", early, late);
  CHECK(!ToThePlatform(p, 3, 2.5) && !ToThePlatform(p, 3, -2.5), "but guessing does not do");
}

// ---------------------------------------------------------------------------------------------- the station
TEST(two_storeys_of_ways) {
  std::set<uint64_t> prints;
  for (const Level& l : Samples()) {
    double ways = 0, floor = 0;
    int rooms[16] = {};
    for (const Storey& s : l.storeys) {
      for (const metro::Walk& w : s.ways) ways += plan::Length(w.b - w.a);
      for (const plan::Shape& o : s.map.shapes) if (!o.solid) { rooms[o.kind & 15]++; double a = 0; for (size_t k = 0; k < o.p.size(); ++k) { const P2 u = o.p[k], v = o.p[(k + 1) % o.p.size()]; a += u.x * v.z - v.x * u.z; } floor += std::fabs(a) / 2; }
    }
    std::printf("    seed %u: %.1f km of passages, %.0f m2, %zu platforms, %zu stairs, rooms: %d halls, %d waiting, %d staff, %d stores, %d shops, %d washrooms; %.0f m to the last passage, %d bags\n", l.seed, ways / 1000, floor, l.halls.size(), l.stairs.size(),
                rooms[Concourse], rooms[Waiting], rooms[Staff], rooms[Store], rooms[Shop], rooms[Wash], l.walk, l.cases);
    CHECK(ways > 5000 && l.halls.size() >= 6 && l.stairs.size() >= 13, "how large it is (%.0f m)", ways);
    CHECK(rooms[Concourse] >= 4 && rooms[Waiting] > 4 && rooms[Staff] > 15 && rooms[Store] > 10 && rooms[Shop] > 5 && rooms[Wash] > 5, "rooms of every kind");
    CHECK(l.cases > 30 && l.walk > 260 && l.walk < 1500, "bags, and a long way");
    for (int s = 0; s < 2; ++s) {
      const plan::Plan& m = l.storeys[s].map;
      planchecks::FloorsOnce(m, l.seed);
      planchecks::WallsWhereFloorEnds(m, l.seed);
      planchecks::StandsClear(m, l.seed, [](const plan::Prop& p) { return p.kind == Rope || p.kind == Case || p.kind == Column; }, 32); // (columns reach the ceiling)
    }
    prints.insert(PrintOf(l));
  }
  CHECK(prints.size() == Samples().size(), "every number has its own map");
  Level again;
  CHECK(Build(again, 7, [](int n, const std::function<void(int)>& j) { for (int k = n - 1; k >= 0; --k) j(k); }) && PrintOf(again) == PrintOf(Samples()[1]), "the same number the same one, whoever does the work in whatever order");
}

TEST(every_place_in_two_ways) {
  std::vector<int> bad(4, 0);
  std::vector<std::string> said(4);
  Samples();
  OnThreads(4, [&](int k) {
    const Level& l = Samples()[static_cast<size_t>(k)];
    OnFoot w(l);
    w.From(1, l.airport);
    const double below = w.Share(0), above = w.Share(1), start = w.Metres(0, l.halls[0].mid);
    int cut = 0;
    for (const metro::Platform& p : l.halls) cut += w.Metres(0, p.mid) < 0;
    int only = 0;
    for (int s = 0; s < static_cast<int>(l.stairs.size()); ++s) {
      if (s == 0) continue; // the short platform's
      w.From(1, l.airport, s);
      only += w.Share(0) < .95 || w.Share(1) < .95 || w.Metres(0, l.halls[0].mid) < 0;
    }
    char b[200];
    std::snprintf(b, sizeof b, "    seed %u: %.1f and %.1f %% of the floor can be walked to, %.0f m from the short platform, %d stairs are the only way", l.seed, 100 * below, 100 * above, start, only);
    said[static_cast<size_t>(k)] = b;
    bad[static_cast<size_t>(k)] = (below < .97) + (above < .97) + (start < 200) + cut + only;
  });
  for (size_t k = 0; k < 4; ++k) { std::printf("%s\n", said[k].c_str()); CHECK(bad[k] == 0, "%s", said[k].c_str()); }
}

TEST(from_the_train_to_the_airport) {
  for (uint32_t seed : {20190512u, 7u}) {
    Play p(seed);
    const std::unique_ptr<Stage> twin = Laid(seed);
    CHECK(ToThePlatform(p, 3, .1), "seed %u: out of the train", seed);
    CHECK(p.Is("station, below") && !p.st->PastWayOut(), "%s", p.st->Doing().c_str());
    Kept(*p.st, *twin, "on the platform");
    Wants(*p.st, "on the platform", 220);
    p.g.Wait(6);
    // it goes, and it does not come back
    p.Until([] { return false; }, 5);
    CHECK(p.g.Heard("TrainDoors") >= 2, "behind one the doors shut");
    OnFoot w(p.l);
    w.From(1, p.l.airport);
    // every step where it is nearer, looking a little ahead
    int stuck = 0, legs = 0;
    size_t most = 0;
    double slowest = 0;
    for (; legs < 6000 && !p.st->PastWayOut(); ++legs) {
      const V3 e = p.st->ViewNow().eye;
      const double feet = e.y - foot::kEyeHigh;
      const P2 q{e.x, e.z};
      P2 to = q;
      bool stairs = false;
      if (feet > .3 && feet < kUp - .3) for (const Stairs& s : p.l.stairs) { const P2 o = s.Of(q); if (o.x > 0 && o.x < kStairsLong && std::fabs(o.z) < s.wide / 2) { to = s.At(kStairsLong + .5, 0); stairs = true; } }
      if (!stairs) {
        const int s = feet > kUp / 2 ? 1 : 0;
        int c = w.Near(s, q);
        if (c < 0) { ++stuck; break; }
        const int nx = w.on[s].nx;
        for (int k = 0; k < 9; ++k) { for (int d : {-1, 1, -nx, nx}) { const int o = c + d; if (o >= 0 && static_cast<size_t>(o) < w.far[s].size() && w.far[s][static_cast<size_t>(o)] >= 0 && w.far[s][static_cast<size_t>(o)] < w.far[s][static_cast<size_t>(c)]) { c = o; break; } } }
        to = {(c % nx + .5) * .1, (c / nx + .5) * .1};
        if (s == 0) for (const Stairs& o : p.l.stairs) { const P2 u = o.Of(q); if (std::fabs(u.z) < o.wide / 2 + .3 && u.x > -1.1 && u.x < .6 && w.Metres(1, o.At(kStairsLong + .5, 0)) + 12.5 < w.Metres(0, o.At(-.5, 0)) + .3 && w.Metres(1, o.At(kStairsLong + .5, 0)) >= 0) to = o.At(1.4, 0); }
      }
      if (!p.g.Go(to.x, to.z, .25, 3, true)) ++stuck;
      if (stuck > 30) break;
      if (plan::Length(q - p.l.airport) < .8 && feet > kUp - .5) { p.g.Go(p.l.airport.x + std::cos(p.l.lastTurn) * 1.2, p.l.airport.z + std::sin(p.l.lastTurn) * 1.2, .2, 3); break; }
      if (legs % 60 == 0) { std::vector<stage::Want> want; p.st->Wanted(want); most = std::max(most, want.size()); double near = 1e9; for (const auto& o : want) near = std::min(near, o.gap); slowest = std::max(slowest, near); }
      if (legs == 400) Kept(*p.st, *twin, "in the station");
    }
    const V3 e = p.st->ViewNow().eye;
    CHECK(p.st->PastWayOut(), "seed %u: at the airport (%.0f %.1f %.0f after %d legs, %d times stuck)", seed, e.x, e.y, e.z, legs, stuck);
    CHECK(most < 220 && slowest < 3, "at most %zu parts on the way", most);
    std::printf("    seed %u: %.0f s in all, at most %zu parts at once\n", seed, p.g.spent, most);
    p.st->Restart();
    CHECK(!p.st->WayOutOpen() && !p.st->PastWayOut(), "begun again it is as it was");
  }
}

TEST(nowhere_can_one_fall_out) {
  for (uint32_t seed : {7u, 2024u}) {
    Play p(seed);
    Rng r(seed);
    int out = 0;
    for (int t = 0; t < 140; ++t) {
      const int s = t % 2;
      const P2 q = OpenPoint(p.l.storeys[s].map, r, .35);
      const int kind = p.l.storeys[s].map.shapes[static_cast<size_t>(p.l.storeys[s].map.FloorAt(q))].kind;
      if (kind == Track || kind == Tunnel) continue;
      p.st->Stand({q.x, s * kUp, q.z}, r.Range(-3, 3), 0);
      double yaw = r.Range(-3, 3);
      for (int k = 0; k < 200; ++k) { const V3 e = p.st->ViewNow().eye; if (k % 40 == 0) yaw = r.Range(-3, 3); p.g.Towards(e.x - std::sin(yaw), e.z - std::cos(yaw), true); }
      const V3 e = p.st->ViewNow().eye;
      out += e.y < 1 || e.y > kUp + 2;
    }
    CHECK(out == 0, "seed %u: %d times one fell out of the station", seed, out);
  }
}

TEST(shapes_with_their_light) {
  const std::unique_ptr<Stage> st = Laid(20190512);
  Wants(*st, "at the start", 220);
  Meshes(*st, Layout::Metro, 70, 5, 100000);
  for (int part : {0, 6, kCars + 1, kCars + 9}) { const std::string bad = Wrong(st->Part(part, mesh::kDim), Layout::Metro); CHECK(bad.empty(), "part %d by emergency light: %s", part, bad.c_str()); }
  const mesh::Piece a = st->Part(4, 0), b = st->Part(4, 0);
  bool same = true;
  for (size_t s = 0; s < a.surf.size(); ++s) same = same && a.surf[s].pos == b.surf[s].pos && a.surf[s].sun == b.surf[s].sun && a.surf[s].idx == b.surf[s].idx;
  CHECK(same, "a part is made the same every time");
}

int main(int argc, char** argv) { return RunTests(argc, argv, "yr_level10_tests"); }
