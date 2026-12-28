// Tests for Level 11 (YRPort, YRPortMesh, YRPortBelts, the stage that runs it): the airport on two storeys, gates that lead
// to each other, the one that is called and leads out, the belts, and the whole way from the railway's hall on board.
#include "StageChecks.h"
#include "TwoStoreys.h"

#include "Core/YRPort.h"
#include "Mesh/YRPortMesh.h"

using namespace yr;
using namespace yr::port;
using namespace stagechecks;
using planchecks::OpenPoint;

namespace {
constexpr double kPi = 3.14159265358979323846;
/** The game's own map and others. */
const uint32_t kSeeds[] = {20190513u, 7u, 11u, 2024u};
const std::vector<Level>& Samples() {
  static std::vector<Level> all;
  if (!all.empty()) return all;
  all.resize(4);
  for (size_t k = 0; k < 4; ++k) CHECK(Build(all[k], kSeeds[k], OnThreads), "level, seed %u", kSeeds[k]);
  return all;
}
std::unique_ptr<Stage> Laid(uint32_t seed) {
  std::unique_ptr<Stage> st = stage::MakePort();
  st->each = OnThreads;
  CHECK(st->Build(seed), "the level itself, seed %u", seed);
  return st;
}
/** Ropes one steps over, and the arches of the security one walks through. */
bool Under(const plan::Prop& p) { return p.kind == metro::Rope || p.kind == port::Arch; }
/** On foot round the cases that stand about, and round the sides of the floors that carry. */
OnFoot<Level> Afoot(const Level& l) {
  OnFoot<Level> w(l, Under);
  for (const Case& c : l.cases) w.on[c.storey].Block(plan::Oblong(c.at, .36 + 2 * planchecks::kBody, .56 + 2 * planchecks::kBody, c.turn));
  for (const Moving& m : l.walks) {
    const P2 e = plan::Unit(m.b - m.a), n = plan::Left(e) * (kMovingHalf + .075);
    for (double s : {-1.0, 1.0}) w.on[1].Block(plan::Strip(m.a - e * .7 + n * s, m.b + e * .7 + n * s, .15 + 2 * planchecks::kBody, planchecks::kBody));
  }
  return w;
}

struct Play {
  std::unique_ptr<Stage> st;
  Level l;
  Guide g;
  explicit Play(uint32_t seed) : st(Laid(seed)), g(*st) { CHECK(Build(l, seed, OnThreads), "map"); }
  bool Is(const char* what) const { return st->Doing().find(what) != std::string::npos; }
  P2 At() const { const V3 e = st->ViewNow().eye; return {e.x, e.z}; }
  double Feet() const { return st->ViewNow().eye.y - foot::kEyeHigh; }
  /** Turns to a point and looks down at it, from where one is. */
  void Face(V3 at) { const V3 e = st->ViewNow().eye; st->Stand({e.x, Feet(), e.z}, std::atan2(-(at.x - e.x), -(at.z - e.z)), std::atan2(at.y - e.y, std::hypot(at.x - e.x, at.z - e.z))); st->Step({}, .02); g.Listen(); }
  bool Use(const char* hint) { if (st->Hint() != hint) return false; st->Use(); g.Listen(); return true; }
  void Until(const std::function<bool()>& so, double most) { for (double t = 0; t < most && !so(); t += .02) g.Wait(.02); }
  /** Beside a case of the map, looking at it. */
  void Beside(size_t k) { const Case& c = l.cases[k]; const plan::Plan& m = l.storeys[c.storey].map; double best = -1; P2 to = c.at; for (int e = 0; e < 16; ++e) { const P2 q = c.at + P2{std::cos(e * kPi / 8), std::sin(e * kPi / 8)} * 1.0; const double room = m.FloorAt(q) < 0 ? 0 : m.Clear(q, 2); if (room > best) { best = room; to = q; } } st->Stand({to.x, c.storey * kUp, to.z}, 0, 0); Face({c.at.x, c.storey * kUp + .4, c.at.z}); }
  /** At one of the desks, on the outer side of its plate. */
  void AtDesk(size_t k) { const Desk& d = l.desks[k]; const double x = l.belts.in[d.island].p[0].x, e = d.at.x > x ? 1 : -1; st->Stand({d.at.x + e * .9, kUp, d.at.z}, e * kPi / 2, 0); Face({x, kUp + kBeltHigh, d.at.z}); }
};
} // namespace

// ------------------------------------------------------------------------------------------------ the map
TEST(two_storeys_and_six_piers) {
  std::set<uint64_t> prints;
  for (const Level& l : Samples()) {
    double ways = 0, floor = 0, high = 0;
    int rooms[Kinds] = {};
    for (const Storey& s : l.storeys) {
      for (const metro::Walk& w : s.ways) ways += plan::Length(w.b - w.a);
      for (const plan::Shape& o : s.map.shapes) if (!o.solid) { rooms[o.kind]++; double a = 0; for (size_t k = 0; k < o.p.size(); ++k) { const P2 u = o.p[k], v = o.p[(k + 1) % o.p.size()]; a += u.x * v.z - v.x * u.z; } floor += std::fabs(a) / 2; high = std::max(high, o.height); }
    }
    std::printf("    seed %u: %.1f km of passages, %.0f m2, %zu gates, %zu stairs, rooms: %d lounges, %d shops, %d offices, %d stores, %d washrooms; %.0f m to the desks, %zu cases\n", l.seed, ways / 1000, floor, l.gates.size(), l.stairs.size(), rooms[Lounge], rooms[Shop], rooms[Office], rooms[Store],
                rooms[Wash], l.walk, l.cases.size());
    CHECK(ways > 5000 && floor > 60000 && l.gates.size() >= 28 && l.stairs.size() >= 12, "how large it is");
    CHECK(rooms[Lounge] > 5 && rooms[Shop] > 5 && rooms[Office] > 5 && rooms[Store] > 5 && rooms[Wash] > 3 && rooms[Security] >= 1, "rooms of every kind");
    CHECK(l.cases.size() > 30 && l.walk > 170, "cases");
    for (int s = 0; s < 2; ++s) {
      const plan::Plan& m = l.storeys[s].map;
      planchecks::FloorsOnce(m, l.seed);
      planchecks::WallsWhereFloorEnds(m, l.seed);
      planchecks::StandsClear(m, l.seed, [](const plan::Prop& p) { return p.kind == metro::Rope || p.kind == port::Pillar; }, ThingsEnd);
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
  std::atomic<int> next{0};
  std::vector<std::thread> t;
  for (int k = 0; k < 2; ++k) t.emplace_back([&] { for (int i; (i = next++) < 4;) {
    const Level& l = Samples()[static_cast<size_t>(i)];
    OnFoot<Level> w = Afoot(l);
    const P2 start = l.rail.at;
    w.From(0, start);
    const double below = w.Share(0), above = w.Share(1);
    int cut = 0, only = 0;
    for (const Gate& g : l.gates) cut += w.Metres(1, g.At(-1, 0)) < 0;
    for (const Case& c : l.cases) cut += !w.Within(c.storey, c.at, 1.2);
    for (const PierOf& p : l.piers) cut += w.Metres(1, p.At(p.length - 3, 0)) < 0;
    for (int s = i < 2 ? 0 : 99; s < static_cast<int>(l.stairs.size()); ++s) { // (it takes long)
      w.From(0, start, s);
      only += w.Share(0) < below - .05 || w.Share(1) < above - .05;
    }
    char b[200];
    std::snprintf(b, sizeof b, "    seed %u: %.1f and %.1f %% of the floor can be walked to, %d places cannot, %d stairs are the only way", l.seed, 100 * below, 100 * above, cut, only);
    said[static_cast<size_t>(i)] = b;
    bad[static_cast<size_t>(i)] = (below < .90) + (above < .97) + cut + only;
  } });
  for (std::thread& x : t) x.join();
  for (size_t k = 0; k < 4; ++k) { std::printf("%s\n", said[k].c_str()); CHECK(bad[k] == 0, "%s", said[k].c_str()); }
}

TEST(every_gate_is_another_gate) {
  for (const Level& l : Samples()) {
    int near = 0, same = 0;
    for (int k = 0; k < static_cast<int>(l.gates.size()); ++k) {
      const Gate& a = l.gates[static_cast<size_t>(k)];
      CHECK(a.to >= 0 && a.to != k && l.gates[static_cast<size_t>(a.to)].to == k, "seed %u: gate %d and its partner", l.seed, k);
      const Gate& b = l.gates[static_cast<size_t>(a.to)];
      CHECK(a.first != b.first, "one of the two is the first");
      near += plan::Length(a.at - b.at) < 60;
      same += a.pier == b.pier;
      // the middle of the bridge is the middle of the other's, turned round
      double turn = 0;
      const P2 to = Across(l, k, a.At(kMidU, kMidV), &turn);
      CHECK(plan::Length(to - b.At(kMidU, kMidV)) < 1e-6, "seed %u: gate %d: the middles are %.3f m apart", l.seed, k, plan::Length(to - b.At(kMidU, kMidV)));
      const P2 u = a.At(3, .4), v = Across(l, k, u, &turn);
      double back = 0;
      CHECK(plan::Length(Across(l, a.to, v, &back) - u) < 1e-6 && std::fabs(std::remainder(turn + back, 2 * kPi)) < 1e-9, "there and back again is nowhere else");
      CHECK(GateAt(l, a.At(2, 0)) == k && GateAt(l, a.At(-1, 0)) < 0, "which gate one is behind");
    }
    CHECK(near == 0 && same < static_cast<int>(l.gates.size()) / 3, "seed %u: %d gates lead to one that is in sight, %d to one of the same pier", l.seed, near, same);
  }
}

// ---------------------------------------------------------------------------------------------- the belts
TEST(where_the_belts_run) {
  for (const Level& l : Samples()) {
    const Belts& b = l.belts;
    const V3 part = b.feed.p.back();
    for (const Line& i : b.in) CHECK(Length(i.p.back() - part) < 1e-9, "all end where the ways part");
    CHECK(Length(b.out.p[0] - part) < 1e-9 && Length(b.back.p[0] - part) < 1e-9, "and both go on from there");
    double off = 1;
    const V3 end = b.back.p.back();
    const double s = b.loops[0].Near({end.x, end.z}, &off);
    CHECK(off < .05 && b.loops[0].Behind(s), "what is sent back comes to the first round (%.2f m), behind the wall", off);
    std::vector<const Line*> all{&b.feed, &b.out, &b.back};
    for (const Line& i : b.in) all.push_back(&i);
    for (const Line* i : all) for (double t = 0; t < i->Long(); t += .37) {
      const V3 p = i->On(t), q = i->On(std::min(i->Long(), t + .01));
      double o = 1;
      CHECK(Length(q - p) < .011 && std::fabs(i->Near({p.x, p.z}, &o) - t) < .25 && o < 1e-6, "%.1f m along", t);
      CHECK(std::fabs(Length(i->Way(t)) - 1) < 1e-9 && std::fabs(i->Way(t).y) < .6, "a way nobody slips on");
    }
    for (const port::Loop& o : b.loops) {
      CHECK(Length(o.On(0) - o.On(port::Loop::kAround - 1e-9)) < 1e-6, "a round is closed");
      int hidden = 0, seen = 0;
      for (double t = 0; t < port::Loop::kAround; t += .23) {
        const V3 p = o.On(t);
        double e = 1;
        const double n = o.Near({p.x, p.z}, &e);
        CHECK(e < 1e-6 && std::fabs(std::remainder(n - t, port::Loop::kAround)) < 1e-6, "%.1f m along it is %.1f", t, n);
        (o.Behind(t) ? hidden : seen)++;
      }
      CHECK(hidden > 10 && seen > 100, "most of it is seen");
    }
    CHECK(std::fabs(ChuteAt(0) - kBeltHigh) < 1e-9 && std::fabs(ChuteAt(kChuteLong) - kUp - kBeltHigh) < 1e-9, "a chute begins and ends on the belts' height");
    for (double u = 0; u < kChuteLong; u += .1) CHECK(ChuteAt(u + .1) >= ChuteAt(u) - 1e-9 && ChuteAt(u + .1) - ChuteAt(u) < .06, "and slopes evenly");
  }
}

TEST(everything_comes_round_again) {
  const Belts& b = Samples()[0].belts;
  for (double dt : {1 / 240.0, 1 / 60.0, 1 / 30.0, .1}) {
    Sorter s;
    s.on = true;
    s.wait = 1e9; // nothing else comes
    for (int k = 0; k < 6; ++k) { Bag q; q.line = k % kLines; q.s = 40 + 9 * k; q.own = k; s.bags.push_back(q); }
    double fastest = 0, lowest = 0;
    for (double t = 0; t < 260; t += dt) {
      std::vector<V3> was;
      for (const Bag& q : s.bags) was.push_back(Sorter::Where(b, q));
      const size_t n = s.bags.size();
      CHECK(s.Step(b, dt).empty(), "none is taken off");
      if (s.bags.size() == n) for (size_t k = 0; k < n; ++k) { const V3 d = Sorter::Where(b, s.bags[k]) - was[k]; fastest = std::max(fastest, std::hypot(d.x, d.z) / dt); lowest = std::min(lowest, d.y); }
    }
    CHECK(fastest < kBeltSpeed * 1.35 && lowest > -.25, "nothing leaps (%.2f m/s, %.2f m down)", fastest, lowest); // (a round lies a little lower)
    CHECK(s.bags.size() == 6, "none leaves");
    for (const Bag& q : s.bags) CHECK(q.line >= kRound && q.line < kRound + 3, "they go round and round");
  }
  // what comes by itself, for an hour: never more than there is room for, and never one through another
  Sorter s;
  s.on = true;
  size_t most = 0;
  int through = 0;
  for (double t = 0; t < 3600; t += .05) {
    s.Step(b, .05);
    most = std::max(most, s.bags.size());
    if (static_cast<int>(t / .05) % 20) continue;
    for (size_t i = 0; i < s.bags.size(); ++i) for (size_t j = 0; j < i; ++j) through += Length(Sorter::Where(b, s.bags[i]) - Sorter::Where(b, s.bags[j])) < .30;
  }
  CHECK(s.come > 400 && most < 60 && most > 10, "%d came by themselves, at most %zu at once", s.come, most);
  CHECK(through < 40, "%d times one lay in another", through);
  std::printf("    in an hour %d bags come by themselves, at most %zu lie on the belts\n", s.come, most);
}

// ---------------------------------------------------------------------------------------------- the flight that is called
TEST(which_gate_is_called) {
  for (const Level& l : Samples()) {
    std::set<int> all;
    int before = -1, bad = 0;
    double off = 0;
    for (int t = 0; t < 400; ++t) {
      const int from = t ? static_cast<int>(Hash(l.seed, static_cast<uint32_t>(t), 3) % l.gates.size()) : -1, k = NextCall(l, from, t, before);
      if (k < 0 || k >= static_cast<int>(l.gates.size())) { ++bad; break; }
      bad += k == before || (from >= 0 && l.gates[static_cast<size_t>(k)].pier == l.gates[static_cast<size_t>(from)].pier);
      all.insert(k);
      before = k;
      Lit o[4];
      CallLights(l, k, o);
      const Gate& g = l.gates[static_cast<size_t>(k)];
      const P2 mouth = l.piers[static_cast<size_t>(g.pier)].at;
      off = std::max(off, plan::Length(o[0].at - g.at));
      bad += plan::Length(o[1].at - g.at) > 6 || !o[1].sign;                             // the sign before it
      for (int e = 2; e < 4; ++e) bad += plan::Length(o[e].at - mouth) > 14 || !o[e].sign; // and two where its pier begins
    }
    CHECK(bad == 0 && off < .01, "seed %u: %d times wrong", l.seed, bad);
    CHECK(all.size() > l.gates.size() * 3 / 4, "%zu of %zu are called at some time", all.size(), l.gates.size());
    CHECK(NextCall(l, 3, 5, 1) == NextCall(l, 3, 5, 1), "the same one after the same way");
  }
}

// ---------------------------------------------------------------------------------------------- playing it
TEST(through_every_gate) {
  Play p(7);
  int wrong = 0, light = 0;
  double jump = 0;
  const int called = NextCall(p.l, -1, 0, -1);
  for (size_t k = 0; k < p.l.gates.size(); ++k) {
    if (static_cast<int>(k) == called) continue;
    const Gate& g = p.l.gates[k];
    const Gate& to = p.l.gates[static_cast<size_t>(g.to)];
    p.st->Restart();
    const P2 a = g.At(-1.5, 0), mid = g.At(kMidU, 0), over = g.At(kMidU, kMidV - .3);
    p.st->Stand({a.x, kUp, a.z}, 0, 0);
    p.g.Go(mid.x, mid.z, .3, 12);
    p.g.Go(over.x, over.z, .2, 6);
    // on in the same direction: from here on one is behind the other gate
    const P2 on = to.At(kMidU, .1), out = to.At(-1.5, 0);
    for (int t = 0; t < 100 && GateAt(p.l, p.At()) == static_cast<int>(k); ++t) { const P2 q = p.At(), n = g.At(kMidU, kMidV + 4); p.g.Towards(n.x, n.z); const V3 e = p.st->ViewNow().eye; if (GateAt(p.l, {e.x, e.z}) == static_cast<int>(k)) jump = std::max(jump, plan::Length(p.At() - q)); }
    wrong += GateAt(p.l, p.At()) != g.to;
    const V3 f = p.st->ViewNow().fore;
    wrong += Dot(P2{f.x, f.z}, to.V() * -1) < .95; // and goes on straight ahead
    p.g.Go(on.x, on.z, .3, 6);
    wrong += !p.g.Go(out.x, out.z, .4, 14);
    wrong += p.Is(("gate " + std::to_string(called) + " ").c_str()) || p.st->PastWayOut(); // and another one is called
    light += !p.Is(("light " + std::to_string(g.first ? 1 : kTones - 1)).c_str());
  }
  CHECK(wrong == 0 && light == 0 && jump < .1, "%d ways wrong, %d with the wrong light, %.2f m in a step", wrong, light, jump);
  { // but for the one that is called: that is an aircraft's
    const Gate& g = p.l.gates[static_cast<size_t>(called)];
    p.st->Restart();
    const P2 a = g.At(-1.5, 0), mid = g.At(kMidU, 0), over = g.At(kMidU, 2 * kMidV), end = g.At(kBridgeEnd + 1, 2 * kMidV);
    p.st->Stand({a.x, kUp, a.z}, 0, 0);
    CHECK(p.g.Go(mid.x, mid.z, .3, 12) && p.g.Go(over.x, over.z, .3, 12) && GateAt(p.l, p.At()) == called && !p.st->PastWayOut(), "past its middle one is still in it");
    for (int t = 0; t < 400 && !p.st->PastWayOut(); ++t) p.g.Towards(end.x, end.z);
    CHECK(p.st->PastWayOut() && g.Of(p.At()).x < kBridgeEnd, "on board (%s)", p.st->Doing().c_str());
  }
  // back through the same one the light is as it was
  const size_t first = called == 0 || p.l.gates[0].to == called ? 1 : 0;
  const Gate& g = p.l.gates[first];
  p.st->Restart();
  const P2 b = g.At(kMidU, kMidV - .2), c = g.At(kMidU, kMidV + 3);
  p.st->Stand({b.x, kUp, b.z}, std::atan2(-g.V().x, -g.V().z), 0);
  for (int t = 0; t < 60; ++t) p.g.Towards(c.x, c.z);
  CHECK(GateAt(p.l, p.At()) == g.to, "over");
  const Gate& o = p.l.gates[static_cast<size_t>(g.to)];
  const P2 back = o.At(kMidU, kMidV + 3);
  for (int t = 0; t < 120; ++t) if (GateAt(p.l, p.At()) == g.to) p.g.Towards(back.x, back.z);
  CHECK(GateAt(p.l, p.At()) == static_cast<int>(first) && p.Is("light 0"), "and back (%s)", p.st->Doing().c_str());
}

TEST(cases_can_be_carried) {
  Play p(11);
  const std::unique_ptr<Stage> twin = Laid(11);
  Kept(*p.st, *twin, "at the start");
  int none = 0;
  for (size_t k = 0; k < p.l.cases.size(); ++k) {
    p.Beside(k);
    none += p.st->Hint() != "take the case";
  }
  CHECK(none == 0, "%d of %zu cannot be got at", none, p.l.cases.size());
  p.st->Restart();
  const size_t plain = 0;
  p.Beside(plain);
  CHECK(p.Use("take the case") && p.Is("carrying") && p.g.Heard("CaseUp") == 1, "taken");
  Kept(*p.st, *twin, "with a case in hand");
  const V3 e = p.st->ViewNow().eye;
  p.st->Stand({p.l.hall[0] + 60, kUp, p.l.hall[1] + 6}, 0, 0);
  (void)e;
  CHECK(p.Use("set it down") && !p.Is("carrying") && p.g.Heard("CaseDown") == 1, "and set down somewhere else");
  Kept(*p.st, *twin, "after it was set down");
  p.g.Wait(.1);
  const V3 at = p.st->ViewNow().eye;
  p.Face({at.x - std::sin(0.0), kUp + .3, at.z - .8});
  CHECK(p.Use("take the case"), "it can be taken again from there");
  // every desk takes it
  int refused = 0;
  for (size_t k = 0; k < p.l.desks.size(); ++k) { p.AtDesk(k); refused += p.st->Hint() != "put it on the belt"; }
  CHECK(refused == 0, "%d of %zu desks are out of reach of their belt", refused, p.l.desks.size());
}

TEST(the_first_case_starts_everything) {
  Play p(20190513);
  const std::unique_ptr<Stage> twin = Laid(20190513);
  // the sorting hall is shut
  const P2 in{p.l.sort[0] + 6, (p.l.sort[1] + p.l.sort[3]) / 2};
  int through = 0;
  for (const Shutter& s : p.l.shutters) if (s.way) {
    const P2 a = s.At(1.2, 0), b = s.At(-2, 0);
    p.st->Stand({a.x, 0, a.z}, 0, 0);
    p.g.Go(b.x, b.z, .5, 4);
    through += p.Is("sorting");
  }
  CHECK(through == 0, "%d ways in are open", through);
  (void)in;
  std::vector<stage::Loop> loops;
  p.st->Hear(loops);
  for (const auto& s : loops) if (std::string(s.name) == "BeltLoop") CHECK(s.volume < .01f, "the belts stand still");
  const size_t plain = 0;
  p.Beside(plain);
  CHECK(p.Use("take the case"), "a case");
  p.AtDesk(4);
  CHECK(p.Use("put it on the belt") && p.Is("belts on") && p.g.Heard("BeltStart") == 1 && p.g.Heard("ShutterUp") >= 2, "it runs (%s)", p.st->Doing().c_str());
  Kept(*p.st, *twin, "with the shutters half way");
  p.g.Wait(8);
  p.st->Hear(loops);
  float loud = 0;
  for (const auto& s : loops) if (std::string(s.name) == "BeltLoop") loud = s.volume;
  CHECK(loud > .3f, "and is heard (%.2f)", loud);
  for (const Shutter& s : p.l.shutters) if (s.way) {
    const P2 a = s.At(1.2, 0), b = s.At(-3, 0);
    p.st->Stand({a.x, 0, a.z}, 0, 0);
    CHECK(p.g.Go(b.x, b.z, .5, 8) && p.Is("sorting"), "now one can go in (%s)", p.st->Doing().c_str());
  }
  Kept(*p.st, *twin, "in the sorting hall");
  Meshes(*p.st, Layout::Port, 0, 1, 260000);
  // floors that carry
  const Moving& m = p.l.walks[0];
  const P2 e = plan::Unit(m.b - m.a), from = m.a + e * 2;
  p.st->Stand({from.x, kUp + .1, from.z}, 0, 0);
  p.g.Wait(5);
  CHECK(std::fabs(Dot(p.At() - from, e) - 5 * kWalkSpeed) < .5, "a floor carried one %.1f m in 5 s", Dot(p.At() - from, e));
  // the case is on its way, and in the end it stands where it was
  p.st->Stand({p.l.rail.at.x, 0, p.l.rail.at.z}, 0, 0);
  p.g.Wait(200);
  p.Beside(plain);
  CHECK(p.st->Hint() == "take the case" || p.Is("belts on"), "%s", p.st->Hint().c_str());
}

/** On the belt behind a desk; how long the ride is. */
static double Ride(Play& p, size_t desk, const std::function<bool()>& until) {
  const Desk& d = p.l.desks[desk];
  const double x = p.l.belts.in[d.island].p[0].x, start = p.g.spent;
  p.AtDesk(desk);
  for (int k = 0; k < 300 && std::fabs(p.At().x - x) > .25; ++k) p.g.Towards(x, p.At().z);
  p.Until(until, 260);
  return p.g.spent - start;
}

TEST(whoever_rides_comes_round_as_well) {
  for (uint32_t seed : {20190513u, 2024u}) for (size_t desk : {0u, 13u, 35u}) {
    Play p(seed);
    const size_t plain = 0;
      p.Beside(plain);
    CHECK(p.Use("take the case"), "a case");
    p.AtDesk(desk);
    CHECK(p.Use("put it on the belt"), "on the belt");
    p.g.Wait(12);
    double least = 1e9, low = 1e9;
    const double t = Ride(p, desk, [&] { least = std::min(least, p.Feet()); if (p.Feet() < 1) low = std::min(low, p.Feet()); return p.Is("baggage claim"); });
    CHECK(p.Is("baggage claim") && !p.st->PastWayOut(), "seed %u, desk %zu: at the baggage claim (%s after %.0f s, %.1f %.1f)", seed, desk, p.st->Doing().c_str(), t, p.At().x, p.At().z);
    CHECK(least > -.1, "nowhere did one fall through (%.2f)", least);
    // and one can get off there
    p.Until([&] { return p.At().z > p.l.claim[1] + 8; }, 60);
    const P2 q = p.At();
    p.g.Go(q.x + 6, q.z + 1, .8, 10);
    CHECK(p.Feet() < .05, "off the belt again (%.2f)", p.Feet());
    if (desk == 0) std::printf("    seed %u: %.0f s from the desk to the baggage claim\n", seed, t);
  }
}

TEST(the_whole_way) {
  for (uint32_t seed : {20190513u, 7u}) {
    Play p(seed);
    const std::unique_ptr<Stage> twin = Laid(seed);
    OnFoot<Level> w = Afoot(p.l);
    size_t most = 0;
    int stuck = 0;
    const auto on = [&](int leg, P2, double) { if (leg % 60 == 0) { std::vector<stage::Want> want; p.st->Wanted(want); most = std::max(most, want.size()); } return true; };
    const auto gate = [&] { const std::string s = p.st->Doing(); return static_cast<size_t>(std::atoi(s.c_str() + s.find("gate ") + 5)); };
    CHECK(!p.st->WayOutOpen() && p.g.Heard("GateCall") == 0, "nothing is called yet");
    // up from the railway's hall, and through the nearest gate that is not the one: a different one is called then
    const size_t first = gate();
    size_t near = 0;
    w.From(0, p.l.rail.at);
    double least = 1e9;
    for (size_t k = 0; k < p.l.gates.size(); ++k) { const double d = w.Metres(1, p.l.gates[k].At(-1.5, 0)); if (k != first && p.l.gates[k].to != static_cast<int>(first) && d > 0 && d < least) { least = d; near = k; } }
    const auto lead = [&](size_t k) { w.From(1, p.l.gates[k].At(-1.5, 0)); w.Lead(p.g, 9000, &stuck, on, .5); const P2 mid = p.l.gates[k].At(kMidU, 0); p.g.Go(mid.x, mid.z, .3, 14); };
    lead(near);
    CHECK(p.st->WayOutOpen() && p.g.Heard("GateCall") >= 2 && gate() == first, "seed %u: gate %zu is called, over and over (%s, %.0f s, %d times stuck)", seed, first, p.st->Doing().c_str(), p.g.spent, stuck);
    Kept(*p.st, *twin, "on the wrong bridge");
    const P2 over = p.l.gates[near].At(kMidU, kMidV + 1);
    for (int t = 0; t < 300 && GateAt(p.l, p.At()) == static_cast<int>(near); ++t) p.g.Towards(over.x, over.z);
    const size_t next = gate();
    CHECK(next != first && p.l.gates[next].pier != p.l.gates[static_cast<size_t>(p.l.gates[near].to)].pier && !p.st->PastWayOut(), "seed %u: back in the airport, and gate %zu is called", seed, next);
    // its lights go on and off while the voice speaks, and not in between
    int lights = 0, dark = 0;
    const V3 was = p.st->ViewNow().eye;
    const P2 before = p.l.gates[next].At(-7, 0);
    p.st->Stand({before.x, kUp, before.z}, 0, 0);
    for (int t = 0; t < 700; ++t) { p.g.Wait(.1); int n = 0; for (int k = p.st->Movers() - 4; k < p.st->Movers(); ++k) n += p.st->MoverAt(k).piece >= 0; (n >= 2 ? lights : dark) += 1; }
    CHECK(lights > 50 && dark > 400, "seed %u: %d tenths of a second alight and %d dark", seed, lights, dark);
    p.st->Stand({was.x, kUp, was.z}, 0, 0);
    const P2 out = p.l.gates[static_cast<size_t>(p.l.gates[near].to)].At(-1.5, 0), mid = p.l.gates[static_cast<size_t>(p.l.gates[near].to)].At(kMidU, .1);
    p.g.Go(mid.x, mid.z, .3, 14);
    p.g.Go(out.x, out.z, .4, 14);
    lead(next);
    CHECK(gate() == next && !p.st->PastWayOut(), "seed %u: in the bridge of the one that is called, after %.0f s (%s; %d times stuck)", seed, p.g.spent, p.st->Doing().c_str(), stuck);
    const Gate& g = p.l.gates[next];
    const P2 turn = g.At(kMidU, 2 * kMidV), end = g.At(kBridgeEnd + 1, 2 * kMidV);
    p.g.Go(turn.x, turn.z, .3, 12);
    Kept(*p.st, *twin, "before the aircraft");
    for (int t = 0; t < 400 && !p.st->PastWayOut(); ++t) p.g.Towards(end.x, end.z);
    CHECK(p.st->PastWayOut(), "seed %u: on board (%s)", seed, p.st->Doing().c_str());
    LeftAs(*p.st, yr::court::Scene::Airport, p.l.cases[static_cast<size_t>(CaseNear(p.l, static_cast<int>(next)))].look % mesh::kBagLooks);
    CHECK(most < 220, "at most %zu parts on the way", most);
    std::printf("    seed %u: %.0f s in all, at most %zu parts at once\n", seed, p.g.spent, most);
    p.st->Restart();
    CHECK(!p.st->WayOutOpen() && !p.st->PastWayOut() && p.Is("belts off"), "begun again it is as it was");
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
      if (kind == Duct) continue;
      p.st->Stand({q.x, s * kUp + .02, q.z}, r.Range(-3, 3), 0);
      double yaw = r.Range(-3, 3);
      for (int k = 0; k < 200; ++k) { const V3 e = p.st->ViewNow().eye; if (k % 40 == 0) yaw = r.Range(-3, 3); p.g.Towards(e.x - std::sin(yaw), e.z - std::cos(yaw), true); }
      const V3 e = p.st->ViewNow().eye;
      const bool bad = e.y < 1 || e.y > kUp + 2.6 || p.Is("?");
      if (bad) std::printf("    from %.1f %.1f (%d) to %.1f %.1f %.1f %s\n", q.x, q.z, s, e.x, e.y, e.z, p.st->Doing().c_str());
      out += bad;
    }
    CHECK(out == 0, "seed %u: %d times one fell out of the airport", seed, out);
  }
}

// ---------------------------------------------------------------------------------------------- what is seen
TEST(shapes_with_their_light) {
  const std::unique_ptr<Stage> st = Laid(20190513);
  Wants(*st, "at the start", 220);
  Meshes(*st, Layout::Port, 60, 5, 260000);
  const Level& l = Samples()[0];
  for (int k : {0, 5, 11}) {
    const P2 q = l.gates[static_cast<size_t>(k)].At(3, 0);
    st->Stand({q.x, kUp, q.z}, 0, 0);
    Wants(*st, "on a bridge", 220);
  }
  // the light outside changes what it falls on, and nothing else
  std::vector<double> s;
  st->Stand({l.hall[0] + 60, kUp, l.hall[1] + 6}, 0, 0);
  st->Save(s);
  std::vector<stage::Want> want;
  st->Wanted(want);
  size_t near = 0;
  for (size_t k = 0; k < want.size(); ++k) if (want[k].gap < want[near].gap) near = k;
  const Piece a = st->Part(want[near].part, 0), b = st->Part(want[near].part, 0), c = st->Part(want[near].part, 3);
  bool same = true, shape = true;
  double changed = 0;
  for (size_t k = 0; k < a.surf.size(); ++k) {
    same = same && a.surf[k].pos == b.surf[k].pos && a.surf[k].sun == b.surf[k].sun && a.surf[k].idx == b.surf[k].idx;
    shape = shape && a.surf[k].Empty() == c.surf[k].Empty();
    for (int e = 0; e < 3; ++e) { double lo[2] = {1e9, 1e9}, hi[2] = {-1e9, -1e9}; for (const Buffer* q : {&a.surf[k], &c.surf[k]}) for (size_t i = static_cast<size_t>(e); i < q->pos.size(); i += 3) { const size_t w = q == &c.surf[k]; lo[w] = std::min(lo[w], static_cast<double>(q->pos[i])); hi[w] = std::max(hi[w], static_cast<double>(q->pos[i])); } shape = shape && std::fabs(lo[0] - lo[1]) + std::fabs(hi[0] - hi[1]) < 1e-3; }
    double sum[2] = {0, 0};
    for (const Buffer* q : {&a.surf[k], &c.surf[k]}) for (size_t i = 0; i < q->sun.size(); i += 4) sum[q == &c.surf[k]] += (q->sun[i] + q->sun[i + 1] + q->sun[i + 2]) / static_cast<double>(q->sun.size());
    changed = std::max(changed, std::fabs(sum[0] - sum[1]));
  }
  CHECK(same, "a part is made the same every time");
  CHECK(shape && changed > 1, "in another light it is the same shape (%.1f)", changed);
  for (int t = 0; t < kTones; ++t) { const std::string bad = Wrong(st->Part(want[near].part, t), Layout::Port); CHECK(bad.empty(), "light %d: %s", t, bad.c_str()); }
}

int main(int argc, char** argv) { return RunTests(argc, argv, "yr_level11_tests"); }
