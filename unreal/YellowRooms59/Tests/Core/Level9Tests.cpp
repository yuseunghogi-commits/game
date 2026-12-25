// Tests for Level 9: the mud (YRSea), its shapes (YRSeaMesh), and the water that comes back (YRSeaStage).
#include "StageChecks.h"

#include "Core/YRSea.h"
#include "Mesh/YRSeaMesh.h"

using namespace yr;
using namespace yr::sea;
using namespace stagechecks;
using foot::Ground;
using foot::Walker;
using foot::Wish;

namespace {
constexpr uint32_t kSeeds[] = {20190512u, 7u, 2024u};
const std::vector<Level>& Samples() {
  static std::vector<Level> all;
  if (!all.empty()) return all;
  all.resize(3);
  for (size_t k = 0; k < 3; ++k) CHECK(Build(all[k], kSeeds[k], OnThreads), "level, seed %u", kSeeds[k]);
  return all;
}
std::unique_ptr<Stage> Laid(uint32_t seed) {
  std::unique_ptr<Stage> st = stage::MakeSea();
  st->each = OnThreads;
  CHECK(st->Build(seed), "the level itself, seed %u", seed);
  return st;
}
double Facing(P2 d) { return std::atan2(-d.x, -d.z); }
size_t Start(const Level& l) { return WalkMap::Cell({Level::WallX(l.startZ), l.startZ}) + WalkMap::kCells; }

struct Play {
  std::unique_ptr<Stage> st;
  Level l;
  Guide g;
  explicit Play(uint32_t seed) : st(Laid(seed)), g(*st) { CHECK(Build(l, seed, OnThreads), "map"); }
  P2 Here() const { const V3 e = st->ViewNow().eye; return {e.x, e.z}; }
  double Feet() const { return st->ViewNow().eye.y - foot::kEyeHigh; }
  /** To a place in the map, by the shorter way round. */
  bool Go(P2 to, double near = .35, double seconds = 20, bool run = false) { const P2 h = Here(), d = To(h, to); return g.Go(h.x + d.x, h.z + d.z, near, seconds, run); }
  void StandAt(P2 p, P2 look, double y = -99) { p = In(p); st->Stand({p.x, y > -90 ? y : l.High(p.x, p.z), p.z}, Facing(look), 0); st->Step({}, .02); }
  void Flood() { std::vector<double> v; st->Save(v); v[6] = 500; CHECK(st->Load(v), "with the water high"); }
};
} // namespace

// ------------------------------------------------------------------------------------------------ the map
TEST(mud_cut_up_by_channels) {
  std::set<uint64_t> prints;
  for (const Level& l : Samples()) {
    int how[3] = {}, floats = 0;
    for (const Crossing& c : l.crossings) ++how[static_cast<int>(c.how)];
    for (const Ship& s : l.ships) floats += s.floats;
    double deep = 0;
    for (float h : l.high) deep += static_cast<double>(h) < -1.5;
    std::printf("    seed %u: %d islands, %d barges, %d bridges, %d dams, %zu ships (%d in the channels), %zu trails, %zu things, %.0f %% of it channels; the right trail has %zu prints\n", l.seed, l.islands, how[0], how[1], how[2], l.ships.size(), floats,
                l.trails.size(), l.things.size(), deep / l.high.size() * 100, l.trails[0].prints.size());
    CHECK(l.islands > 35 && how[0] > 15 && how[1] > 15 && how[2] > 8, "islands, and ways between them");
    CHECK(l.ships.size() - static_cast<size_t>(floats) >= 7 && floats >= 3 && l.things.size() > 120, "ships and what else was left");
    CHECK(deep / l.high.size() > .12 && deep / l.high.size() < .5, "channels are not everything");
    int gaps = 0;
    for (int k = 0; k < kGrid; ++k) { // one edge goes on at the other
      gaps += std::fabs(l.High(.01, k * .5) - l.High(kSize - .01, k * .5)) > .1;
      gaps += std::fabs(l.High(k * .5, .01) - l.High(k * .5, kSize - .01)) > .1;
    }
    CHECK(gaps == 0, "the edges of the map fit (%d)", gaps);
    prints.insert(PrintOf(l));
  }
  CHECK(prints.size() == Samples().size(), "every number has its own map");
  Level again;
  CHECK(Build(again, 7, [](int n, const std::function<void(int)>& j) { for (int k = n - 1; k >= 0; --k) j(k); }) && PrintOf(again) == PrintOf(Samples()[1]), "the same number the same one, whoever does the work in whatever order");
}

TEST(nobody_is_stuck) {
  for (uint32_t seed : kSeeds) {
    Play p(seed);
    const Level& l = p.l;
    for (bool flood : {false, true}) {
      if (flood) p.Flood();
      const WalkMap m(l, flood);
      const std::vector<uint8_t> to = m.Reached(Start(l), true), back = m.Reached(Start(l), true, true);
      size_t went = 0, lost = 0, dry = 0, cut = 0;
      std::vector<size_t> narrow;
      for (size_t c = 0; c < to.size(); ++c) { went += to[c]; if (to[c] && !back[c]) { ++lost; narrow.push_back(c); } if (c < WalkMap::kCells && m.Open(c) && m.Height(c) > -.3) { ++dry; cut += !to[c]; } }
      std::printf("    seed %u, water %s: %zu places reached, %zu of them without a way back; %zu of %zu dry ones are not reached\n", l.seed, flood ? "high" : "low", went, lost, cut, dry);
      CHECK(went > 100000, "most of it can be walked");
      // the map is too coarse for the gaps between a bank and what lies before it: there one tries it on foot
      CHECK(lost < 40, "from nearly everywhere one comes back");
      for (size_t c : narrow) {
        const P2 at = WalkMap::Middle(c);
        p.StandAt(at, {1, 0}, m.Height(c));
        bool out = false;
        for (int k = 0; k < 16 && !out; ++k) {
          const double a = k * 3.14159265358979 / 4;
          p.Go(at + P2{std::cos(a), std::sin(a)} * 6, .5, 3);
          for (double dx : {-.5, .5}) for (double dz : {-.5, .5}) out = out || back[WalkMap::Cell(In(p.Here() + P2{dx, dz}))];
          out = out && p.st->Doing().find("carried") == std::string::npos;
        }
        CHECK(out, "at %.1f %.1f one is caught (water %s)", at.x, at.z, flood ? "high" : "low");
      }
      CHECK(cut < dry / 50, "hardly any dry place is out of reach");
    }
  }
}

TEST(prints_lead_to_the_breakwater) {
  for (const Level& l : Samples()) {
    CHECK(l.trails.size() >= 7 && l.trails[0].backward, "trails");
    for (size_t k = 0; k < l.trails.size(); ++k) {
      const Trail& t = l.trails[k];
      CHECK(t.backward == (k == 0) && t.prints.size() > 60, "trail %zu: %zu prints", k, t.prints.size());
      CHECK(std::fabs(Round(t.prints[0].at.x - Level::WallX(t.prints[0].at.z))) < 9, "it begins below the breakwater");
      int away = 0, wide = 0, off = 0;
      double stride = 0, heel = 0, toe = 0;
      for (size_t i = 0; i + 2 < t.prints.size(); ++i) {
        const Print& p = t.prints[i];
        const P2 d = To(t.prints[i + 2].at, p.at), toes{-std::sin(p.turn), -std::cos(p.turn)}; // d: towards the breakwater
        const double n = plan::Length(d);
        away += n > .2 && plan::Dot(d, toes) < 0;
        wide += Apart(p.at, t.prints[i + 1].at) > 1.3;
        off += p.y > -50 && p.y < l.High(p.at.x, p.at.z) - .02; // none are left on a barge
        stride += Apart(p.at, t.prints[i + 1].at) / static_cast<double>(t.prints.size() - 2);
        heel += static_cast<double>(p.heel) / static_cast<double>(t.prints.size() - 2);
        toe += static_cast<double>(p.toe) / static_cast<double>(t.prints.size() - 2);
      }
      CHECK(away < 12 && off == 0, "trail %zu: toes point to the breakwater (%d do not)", k, away);
      CHECK(wide < 25, "trail %zu: one foot after the other (%d wide steps)", k, wide);
      if (k == 0) CHECK(stride < .58 && heel > toe * 1.25, "backwards: short steps (%.2f m) on deep heels (%.2f, %.2f)", stride, heel, toe);
      else CHECK(stride > .48 && toe > heel * .85, "forwards: long ones (%.2f m; %.2f, %.2f)", stride, heel, toe);
      if (k == 0) CHECK(Apart(t.prints.back().at, l.out.at) < 4, "the right one goes on to the way down (%.1f m)", Apart(t.prints.back().at, l.out.at));
      else CHECK(t.ship >= 0 && Apart(t.prints.back().at, l.ships[static_cast<size_t>(t.ship)].at) < 9, "trail %zu begins at a ship", k);
    }
    CHECK(Apart(l.out.at, {Level::WallX(l.out.at.z), l.out.at.z}) > 90, "the way down is far out in the mud");
  }
}

TEST(mud_too_steep_to_climb) {
  Ground g;
  g.land = [](double x, double) { return x < 0 ? 0 : x < 2 ? -x : x < 6 ? -2.0 : x < 12 ? -2 + (x - 6) / 3 : 0; }; // a bank of 45 degrees, a bed, a ramp of 18
  g.Finish();
  Walker w;
  w.steep = kSteep;
  Wish go;
  go.ahead = 1;
  const double kPi = 3.14159265358979323846;
  w.Put({-1, 0, 0}, -kPi / 2);
  double fast = 0;
  for (int k = 0; k < 200 && w.at.x < 4; ++k) { w.Step(g, go, .02); fast = std::max(fast, -w.vel.y); }
  CHECK(w.at.x >= 4 && w.standing && std::fabs(w.at.y + 2) < .02 && fast < 4.5, "down a bank one slides (%.1f m/s)", fast);
  w.yaw = kPi / 2;
  for (int k = 0; k < 400; ++k) w.Step(g, go, .02);
  CHECK(w.at.x > 1.5 && w.at.y < -1.4, "but not up again (at %.2f, %.2f)", w.at.x, w.at.y);
  w.yaw = -kPi / 2;
  for (int k = 0; k < 800; ++k) w.Step(g, go, .02);
  CHECK(w.at.x > 12 && std::fabs(w.at.y) < .01, "the ramp is there for that");
}

// ----------------------------------------------------------------------------------------------- the rule
TEST(the_water_comes) {
  Play p(20190512);
  CHECK(!p.st->WayOutOpen(), "at first it is far off");
  p.g.Wait(30);
  CHECK(!p.st->WayOutOpen(), "and does not come by itself");
  int seen = 0;
  for (size_t k = 0; k < p.l.ships.size() && seen < 4; ++k) {
    const Ship& s = p.l.ships[k];
    if (s.floats || static_cast<int>(k) == p.l.trails[0].ship) continue;
    ++seen;
    p.StandAt(s.at + P2{std::cos(s.turn), std::sin(s.turn)} * (kShipLong / 2 * s.size + .5), {1, 0});
    p.g.Wait(.2);
  }
  CHECK(seen == 4 && !p.st->WayOutOpen(), "nor for a few ships");
  const Ship& s = p.l.ships[static_cast<size_t>(p.l.trails[0].ship)];
  const P2 u{std::cos(s.turn), std::sin(s.turn)};
  p.StandAt(s.at + plan::Left(u) * 6.5, u);
  p.g.Wait(.1);
  CHECK(p.st->WayOutOpen() && p.g.Heard("HornFar") == 1, "at the ship somebody backed into, a horn");
  const auto high = [&] { std::vector<stage::Want> w; p.st->Wanted(w); double y = -99; for (const stage::Want& q : w) if (q.shift.y < -.1 && q.shift.y > -5) y = q.shift.y; return y; };
  double was = high(), top = 0;
  CHECK(std::fabs(was - kEbb) < .02, "the water is low");
  for (int k = 0; k < 100; ++k) { p.g.Wait(1); const double y = high(); top = std::max(top, y - was); was = y; }
  CHECK(std::fabs(was - kFlood) < .001 && top < .05, "then it rises to %.2f, never faster than %.0f cm a second", was, top * 100);
  CHECK(p.g.Heard("HullCreak") > 0, "what has lain begins to float");
  const std::unique_ptr<Stage> twin = Laid(20190512);
  Kept(*p.st, *twin, "with the water high");
  Wants(*p.st, "with the water high", 420);
}

TEST(to_the_ship_and_on) {
  for (uint32_t seed : {20190512u, 7u}) {
    Play p(seed);
    const std::unique_ptr<Stage> twin = Laid(seed);
    Kept(*p.st, *twin, "at the start");
    const Trail& t = p.l.trails[0];
    // down from the breakwater where the trail ends
    const Steps* s = nullptr;
    for (const Steps& q : p.l.steps) if (!s || Apart(q.top, t.prints[0].at) < Apart(s->top, t.prints[0].at)) s = &q;
    const P2 along{0, static_cast<double>(s->way)};
    p.StandAt(s->top, along, kWallTop);
    CHECK(p.Go(s->top + along * (kWallSteps * kStepLong + 1.3), .4, 12), "seed %u: down the steps", seed);
    CHECK(p.Feet() < .3, "to the mud (%.2f)", p.Feet());
    // as far as the ship, along the prints
    bool lost = false;
    size_t k = 2;
    double at = 0;
    const auto follow = [&](size_t to) {
      for (; k < to && !lost; k += 3) {
        const P2 h = p.Here();
        at = p.g.spent;
        lost = !p.Go(t.prints[k].at, .8, 9, true); // some were left close along a ship's side
        if (lost) std::printf("    lost at print %zu of %zu, %.2f m from it, feet %.2f, print %.2f, %.1f s from %.1f %.1f; %s\n", k, t.prints.size(), Apart(p.Here(), t.prints[k].at), p.Feet(), t.prints[k].y, p.g.spent - at, h.x, h.z, p.st->Doing().c_str());
      }
    };
    follow(static_cast<size_t>(t.bump));
    CHECK(!lost, "seed %u: along the prints to the ship", seed);
    CHECK(p.st->WayOutOpen(), "seed %u: there the water begins to come", seed);
    CHECK(!p.st->PastWayOut(), "one is not out");
    p.g.Wait(100);
    if (lost) continue;
    // round the ship, not through it, and on
    k = static_cast<size_t>(t.bump) + 3;
    follow(t.prints.size());
    CHECK(!lost, "seed %u: on to the way down, over what floats now", seed);
    if (lost) continue;
    const P2 e{std::cos(p.l.out.turn), std::sin(p.l.out.turn)};
    CHECK(p.Go(p.l.out.at + e * -1.5, .4, 12), "before it");
    CHECK(p.Go(p.l.out.at + e * (.6 + kDownSteps * kDownRun + 7), .4, 20), "and down");
    CHECK(p.Feet() < p.l.out.y - 2 && p.st->PastWayOut(), "seed %u: out (%.0f s on the way)", seed, p.g.spent);
    const sea::Ship* by = nullptr;
    const auto off = [&](const sea::Ship& o) { return Apart(o.at, t.prints[static_cast<size_t>(t.bump)].at); };
    for (const sea::Ship& o : p.l.ships) if (!by || off(o) < off(*by)) by = &o;
    LeftAs(*p.st, yr::court::Scene::Sea, static_cast<int>(by->look % mesh::kHulls));
    p.st->Restart();
    CHECK(!p.st->WayOutOpen() && !p.st->PastWayOut(), "begun again it is as it was");
  }
}

TEST(water_carries_one_ashore) {
  for (uint32_t seed : kSeeds) {
    Play p(seed);
    p.Flood();
    Rng r(seed);
    const WalkMap m(p.l, true);
    const std::vector<uint8_t> good = m.Reached(Start(p.l), false);
    int stuck = 0, wrong = 0, tried = 0;
    double longest = 0;
    while (tried < 24) {
      const P2 q{r.Range(0, kSize), r.Range(0, kSize)};
      if (p.l.High(q.x, q.z) > kFlood - .8) continue;
      ++tried;
      p.StandAt(q, {1, 0});
      double t = 0;
      bool wet = false;
      for (; t < 90; t += .5) { p.g.Wait(.5); const bool in = p.st->Doing().find("carried") != std::string::npos; wet = wet || in; if (wet && !in) break; }
      stuck += t >= 90 || !wet;
      longest = std::max(longest, t);
      const size_t c = WalkMap::Cell(p.Here());
      bool near = false;
      for (double dx : {-1.0, 0.0, 1.0}) for (double dz : {-1.0, 0.0, 1.0}) near = near || good[WalkMap::Cell(In(p.Here() + P2{dx, dz}))];
      wrong += t < 90 && !near;
      (void)c;
    }
    std::printf("    seed %u: at most %.0f s in the water\n", seed, longest);
    CHECK(stuck == 0 && wrong == 0, "seed %u: %d never came out of it, %d where one cannot go on", seed, stuck, wrong);
  }
}

TEST(somebody_walks_beside) {
  Play p(7);
  const Trail& t = p.l.trails[1];
  // fifty metres on foot, not looking round
  p.StandAt(t.prints[20].at, To(t.prints[20].at, t.prints[30].at));
  p.g.Wait(46);
  for (size_t k = 23; k < 140 && k < t.prints.size(); k += 3) p.Go(t.prints[k].at, .5, 6);
  const std::string said = p.st->Doing();
  const size_t plus = said.find('+'), own = said.find("prints ");
  const int mine = std::atoi(said.c_str() + own + 7), other = std::atoi(said.c_str() + plus + 1);
  CHECK(mine > 60, "one leaves prints (%d)", mine);
  CHECK(other > mine / 3 && other < mine - 12, "and there are others beside them, but not as far (%d)", other);
  std::vector<stage::Want> want;
  p.st->Wanted(want);
  int parts = 0;
  for (const stage::Want& w : want) if (p.st->LookOf(w) > 3 * 65 - 1 || w.part > 3 * mesh::kSeaAcross * mesh::kSeaAcross + 1) { const std::string bad = Wrong(p.st->Part(w.part, p.st->LookOf(w)), Layout::Sea); CHECK(bad.empty(), "prints: %s", bad.c_str()); ++parts; }
  CHECK(parts >= 2, "both are drawn");
}

TEST(shapes_with_their_light) {
  const std::unique_ptr<Stage> st = Laid(20190512);
  Wants(*st, "at the start", 420);
  Meshes(*st, Layout::Sea, 60, 5, 230000);
  const int c = 7 * mesh::kSeaAcross + 7;
  for (int look = 0; look < mesh::kSeaDetail; ++look) { const std::string bad = Wrong(st->Part(c, look), Layout::Sea); CHECK(bad.empty(), "ground as %d: %s", look, bad.c_str()); }
  const mesh::Piece a = st->Part(c, 1), b = st->Part(c, 1);
  bool same = true;
  for (size_t s = 0; s < a.surf.size(); ++s) same = same && a.surf[s].pos == b.surf[s].pos && a.surf[s].sun == b.surf[s].sun && a.surf[s].idx == b.surf[s].idx;
  CHECK(same, "a part is made the same every time");
}

int main(int argc, char** argv) { return RunTests(argc, argv, "yr_level9_tests"); }
