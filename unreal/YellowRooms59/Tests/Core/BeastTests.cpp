// The creatures: how they find their way, what they notice, and that there is always something one can do about them.
#include "BeastPlaces.h"
#include "PlanChecks.h"

#include "Core/YRBays.h"
#include "Core/YRBeast.h"
#include "Core/YRCourt.h"
#include "Core/YRExit.h"
#include "Core/YRHotel.h"
#include "Core/YRMall.h"
#include "Core/YRPipes.h"
#include "Core/YRPools.h"
#include "Core/YRSchool.h"
#include "Core/YRSuburb.h"

#include <atomic>
#include <memory>
#include <map>
#include <thread>

using namespace yr;
using namespace yr::beast;

namespace {
const char* kNames[] = {"smiler", "hound", "skin-stealer", "faceling", "wretch", "duller", "partygoer", "drowner", "clump", "moth"};

struct Ground { std::unique_ptr<Field> field; P2 start; int level = 0; };
/** Every level that has creatures. */
std::vector<Ground>& Grounds() {
  static std::vector<Ground> all;
  if (!all.empty()) return all;
  static World garage;
  StartInfo s{};
  BuildStartingWorld(garage, 11, s, Level1());
  all.push_back({std::make_unique<WorldField>(garage), {s.x, s.z}, 1});
  static pipes::Level p;
  pipes::Build(p, 11);
  static pipes::Fuses fuses;
  all.push_back({std::make_unique<PlanField>(p.map, [](const plan::Prop&) { return false; }, [](int k) { return pipes::Live(p, fuses, k) ? p.map.lamps[static_cast<size_t>(k)].power : 0.0; }), {p.start.x, p.start.z}, 2});
  static hotel::Level h;
  hotel::Build(h, 11);
  all.push_back({std::make_unique<PlanField>(h.map, [](const plan::Prop& q) { return q.kind == static_cast<int>(hotel::Thing::Rug); }, [](int k) { return h.map.lamps[static_cast<size_t>(k)].power; }), {h.start.x, h.start.z}, 3});
  static school::Level c;
  school::Build(c, 11);
  all.push_back({std::make_unique<PlanField>(c.map, [](const plan::Prop&) { return false; }, [](int k) { return c.map.lamps[static_cast<size_t>(k)].power; }), {c.start.x, c.start.z}, 4});
  static mall::Level m;
  mall::Build(m, 11);
  all.push_back({std::make_unique<PlanField>(m.map, [](const plan::Prop&) { return false; }, [](int k) { return m.map.lamps[static_cast<size_t>(k)].power; }), {m.start.x, m.start.z}, 5});
  static suburb::Level u;
  suburb::Build(u, 11);
  all.push_back({std::make_unique<PlanField>(u.map, [](const plan::Prop&) { return false; }, [](int k) { return u.map.lamps[static_cast<size_t>(k)].power; }), {u.start.x, u.start.z}, 6});
  static pools::Level b;
  pools::Build(b, 11);
  auto baths = std::make_unique<PlanField>(b.map, [](const plan::Prop&) { return false; }, [](int k) { return b.map.lamps[static_cast<size_t>(k)].power; });
  baths->floor = [](P2 q) { const double y = b.FloorHeight(q); return y < 100 ? y : 0.0; };
  baths->wet = [](P2 q) { return b.Wet(q); };
  all.push_back({std::move(baths), {b.start.x, b.start.z}, 7});
  static court::Level v;
  court::Build(v, 11);
  all.push_back({std::make_unique<PlanField>(v.map, [](const plan::Prop&) { return false; }, [](int k) { return v.map.lamps[static_cast<size_t>(k)].power; }), {v.start.x, v.start.z}, 13});
  return all;
}

/** Somebody who walks about: to one place after another, at a pace. */
struct Wanderer {
  const Field& f;
  Ways ways;
  Rng rng;
  Watcher who;
  std::vector<P2> path;
  Wanderer(const Field& field, P2 at, uint32_t seed) : f(field), ways(field, .32), rng(seed) { who.at = at; }
  bool Leg(double from, double to) {
    for (int t = 0; t < 60; ++t) {
      const double a = rng.Range(0, 6.283);
      P2 q = who.at + P2{std::cos(a), std::sin(a)} * rng.Range(from, to);
      if (!f.Fits(q, .34)) continue;
      path = ways.Find(who.at, q, 120);
      if (!path.empty()) return true;
    }
    return false;
  }
  void Walk(double speed, double dt) {
    double left = speed * dt;
    who.speed = path.empty() ? 0 : speed;
    while (!path.empty() && left > 0) {
      const double d = plan::Length(path[0] - who.at);
      if (d > 1e-6) who.yaw += std::max(-6 * dt, std::min(6 * dt, AngleTo(who.yaw, YawTo(who.at, path[0]))));
      if (d <= left) { who.at = path[0]; path.erase(path.begin()); left -= d; }
      else { who.at = who.at + (path[0] - who.at) * (left / d); left = 0; }
    }
  }
};
} // namespace

TEST(ways_keep_clear_of_walls_and_things) {
  for (const Ground& g : Grounds()) {
    const Ways ways(*g.field, .3);
    Wanderer w(*g.field, g.start, 5);
    int found = 0, bad = 0;
    double slow = 0, all = 0;
    for (int k = 0; k < 110; ++k) {
      const double a = w.rng.Range(0, 6.283);
      const P2 q = w.who.at + P2{std::cos(a), std::sin(a)} * w.rng.Range(6, 35);
      if (!g.field->Fits(q, .34)) continue;
      const auto t0 = std::chrono::steady_clock::now();
      const std::vector<P2> way = ways.Find(w.who.at, q, 110);
      const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
      slow = std::max(slow, ms);
      all += ms;
      if (way.empty()) continue;
      ++found;
      P2 p = w.who.at;
      for (P2 c : way) { const double d = plan::Length(c - p); for (double t = .3; t < d; t += .1) bad += !g.field->Fits(p + (c - p) * (t / d), .22); p = c; }
      CHECK(plan::Length(way.back() - q) < 1.1, "it ends %.2f m off", plan::Length(way.back() - q));
      w.who.at = way.back();
    }
    std::printf("    Level %d: %d ways, %.1f ms each, %.1f ms the longest\n", g.level, found, all / std::max(1, found), slow);
    CHECK(found > 15 && bad == 0, "Level %d: %d found, %d steps through something", g.level, found, bad);
  }
}

namespace {
struct Outing { int came[kKinds] = {}, sight = 0, wall = 0, jump = 0, caught = 0; double worst = 0, sum = 0; long steps = 0; };
/** Nine minutes of walking about in a level. */
Outing WalkAbout(const Ground& g, uint32_t seed) {
  Outing o;
  Pack pack(*g.field, HerdOf(g.level), seed);
  Wanderer w(*g.field, g.start, seed);
  std::vector<Beast> before;
  for (int k = 0; k < 30 * 60 * 9; ++k) {
    if (w.path.empty()) w.Leg(8, 40);
    w.Walk(1.5, 1 / 30.0);
    const auto t0 = std::chrono::steady_clock::now();
    pack.Step(w.who, 1 / 30.0);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    o.worst = std::max(o.worst, ms);
    o.sum += ms;
    ++o.steps;
    for (const Beast& b : pack.All()) {
      const Beast* old = nullptr;
      for (const Beast& q : before) if (q.id == b.id) old = &q;
      if (!old) { ++o.came[static_cast<int>(b.kind)]; o.sight += b.shown > .1 && g.field->Sees(b.at, w.who.at); }
      else if (plan::Length(b.at - old->at) > .3) { ++o.jump; std::printf("    a %s jumps %.2f m in mood %d\n", kNames[static_cast<int>(b.kind)], plan::Length(b.at - old->at), static_cast<int>(b.mood)); }
      o.wall += !g.field->Fits(b.at, .15);
    }
    before = pack.All();
    if (pack.Caught()) { ++o.caught; pack.Calm(); before.clear(); }
  }
  return o;
}
} // namespace

TEST(nothing_appears_before_ones_eyes_or_in_a_wall) {
  const size_t n = Grounds().size();
  std::vector<Outing> outs(n * 3);
  std::atomic<size_t> next{0};
  std::vector<std::thread> hands;
  for (int t = 0; t < 4; ++t) hands.emplace_back([&]() { for (size_t k; (k = next++) < outs.size();) outs[k] = WalkAbout(Grounds()[k / 3], static_cast<uint32_t>(k % 3 + 1)); });
  for (std::thread& t : hands) t.join();
  for (size_t l = 0; l < n; ++l) {
    Outing all;
    for (size_t s = 0; s < 3; ++s) {
      const Outing& o = outs[l * 3 + s];
      for (int k = 0; k < kKinds; ++k) all.came[k] += o.came[k];
      all.sight += o.sight; all.wall += o.wall; all.jump += o.jump; all.caught += o.caught; all.sum += o.sum; all.steps += o.steps;
      all.worst = std::max(all.worst, o.worst);
    }
    const Ground& g = Grounds()[l];
    std::printf("    Level %d, 27 minutes of walking about: ", g.level);
    for (int k = 0; k < kKinds; ++k) if (all.came[k]) std::printf("%d %ss, ", all.came[k], kNames[k]);
    std::printf("caught %d times; a step %.2f ms, %.1f ms at most\n", all.caught, all.sum / static_cast<double>(all.steps), all.worst);
    int missing = 0;
    const Herd h = HerdOf(g.level);
    for (int k = 0; k < kKinds; ++k) missing += h.most[k] > 0 && all.came[k] == 0;
    CHECK(all.sight == 0 && all.wall == 0 && all.jump == 0, "Level %d: %d in plain sight, %d in walls, %d jumps", g.level, all.sight, all.wall, all.jump);
    CHECK(missing == 0, "Level %d: %d kinds never came", g.level, missing);
  }
}

TEST(a_smiler_lets_one_go_who_backs_away) {
  Hall hall;
  Pack pack(hall, {}, 1);
  pack.Put(Kind::Smiler, {5, 5}, 0);
  Watcher who;
  who.at = {5, 13};
  who.yaw = YawTo(who.at, {5, 5});
  double shown = 0;
  bool chased = false, caught = false;
  for (int k = 0; k < 30 * 30; ++k) {
    if (k > 90 && who.at.z < 36) { who.at.z += .9 / 30; who.speed = .9; }
    pack.Step(who, 1 / 30.0);
    for (const Beast& b : pack.All()) { shown = std::max(shown, b.shown); chased = chased || b.mood == Mood::Chase; }
    caught = caught || pack.Caught();
  }
  CHECK(shown > .95 && !chased && !caught && pack.All().empty(), "shown %.2f, chased %d, caught %d, left %zu", shown, chased, caught, pack.All().size());
}

TEST(a_smiler_comes_after_one_who_runs_and_stops_at_the_light) {
  for (double lit : {1e9, 22.0}) {
    Hall hall;
    hall.lit = lit;
    Pack pack(hall, {}, 1);
    pack.Put(Kind::Smiler, {4, 5}, 0);
    Watcher who;
    who.at = {10, 5};
    who.yaw = YawTo(who.at, {60, 5});
    bool chased = false, caught = false;
    double furthest = 0;
    for (int k = 0; k < 30 * 24; ++k) {
      // away along the wall, then standing still
      if (k > 80 && who.at.x < 30) { who.at.x += 3.4 / 30; who.speed = 3.4; } else who.speed = 0;
      pack.Step(who, 1 / 30.0);
      caught = caught || pack.Caught();
      for (const Beast& b : pack.All()) { chased = chased || b.mood == Mood::Chase; furthest = std::max(furthest, b.at.x); }
    }
    CHECK(chased, "it does not mind");
    if (lit > 100) CHECK(caught, "one who stands still in the dark is safe"); else CHECK(!caught && furthest < 22.8, "caught %d, it came as far as %.1f", caught, furthest);
  }
}

TEST(a_hound_can_be_stared_down_for_a_while) {
  Hall hall;
  Pack pack(hall, {}, 4);
  pack.Put(Kind::Hound, {5, 5}, YawTo({5, 5}, {5, 25}));
  Watcher who;
  who.at = {5, 20};
  who.yaw = YawTo(who.at, {5, 5});
  double cowered = 0, until = -1;
  for (int k = 0; k < 30 * 30 && until < 0; ++k) {
    pack.Step(who, 1 / 30.0);
    if (!pack.All().empty()) cowered += (pack.All()[0].mood == Mood::Cower) / 30.0;
    if (pack.Caught()) until = k / 30.0;
  }
  CHECK(cowered > kHoundNerve - .5 && cowered < kHoundNerve + 1.5 && until > cowered, "it cowers for %.1f s and has one after %.1f s", cowered, until);
  // looking at it, backwards round the corner while it cowers, and then as fast as one can
  Pack again(hall, {}, 4);
  who.at = {14, 31};
  again.Put(Kind::Hound, {8, 20}, YawTo({8, 20}, who.at));
  std::vector<P2> way{{17, 34}, {30, 35}, {50, 35}, {55, 8}};
  bool caught = false;
  double after = 0;
  cowered = 0;
  for (int k = 0; k < 30 * 40; ++k) {
    const P2 h = again.All().empty() ? P2{5, 5} : again.All()[0].at;
    if (k > 45 && !way.empty()) {
      const double d = plan::Length(way[0] - who.at), v = hall.Sees(h, who.at) && k < 400 ? 1.5 : 3.4;
      if (d < .2) way.erase(way.begin()); else who.at = who.at + (way[0] - who.at) * (std::min(d, v / 30) / d);
      who.speed = v;
    } else who.speed = 0;
    who.yaw = hall.Sees(h, who.at) ? YawTo(who.at, h) : 0;
    again.Step(who, 1 / 30.0);
    caught = caught || again.Caught();
    if (!again.All().empty()) { const Mood m = again.All()[0].mood; cowered += (m == Mood::Cower) / 30.0; after += (m == Mood::Come || m == Mood::Chase) / 30.0; }
  }
  std::printf("    backing off: it came for %.1f s and cowered for %.1f s\n", after, cowered);
  CHECK(after > 2 && cowered > 3, "it did not mind anybody: came for %.1f s, cowered for %.1f s", after, cowered);
  CHECK(!caught, "backing off round the corner does not help");
}

TEST(a_skin_stealer_is_harmless_until_it_is_hungry) {
  Hall hall;
  for (bool hungry : {false, true}) {
    Pack pack(hall, {}, 9);
    pack.Put(Kind::Stealer, {5, 5}, 0).hunger = hungry ? 1 : 0;
    Watcher who;
    who.at = {8, 14};
    bool caught = false, bare = false;
    for (int k = 0; k < 30 * 60 && !caught; ++k) {
      if (!hungry && !pack.All().empty()) { const P2 b = pack.All()[0].at; const double d = plan::Length(b - who.at); if (d < 3) { const P2 to = who.at + (who.at - b) * (.05 / std::max(.1, d)); if (hall.Fits(to, .35)) who.at = to; } }
      pack.Step(who, 1 / 30.0);
      caught = caught || pack.Caught();
      for (const Beast& b : pack.All()) bare = bare || b.bare > 0;
    }
    CHECK(caught == hungry && bare == hungry, "hungry %d: caught %d, out of its skin %d", hungry, caught, bare);
  }
}

TEST(facelings_mind_their_own_business) {
  Hall hall;
  for (bool rude : {false, true}) {
    Pack pack(hall, {}, 2);
    const int first = pack.Put(Kind::Faceling, {5, 5}, 0).id;
    pack.Put(Kind::Faceling, {8, 8}, 0);
    Watcher who;
    who.at = {8, 14};
    int angry = 0, pushes = 0;
    bool caught = false;
    for (int k = 0; k < 30 * 90 && !caught; ++k) {
      const P2 b = pack.Find(first)->at;
      const double d = plan::Length(b - who.at);
      who.speed = 0;
      if (rude && !angry) { if (d > .7) { who.at = who.at + (b - who.at) * (std::min(d - .7, 3.4 / 30) / d); who.speed = 3.4; } } // straight into it
      else if (!rude && d < 2) { const P2 to = who.at + (who.at - b) * (.05 / std::max(.1, d)); if (hall.Fits(to, .35)) who.at = to; }
      pack.Step(who, 1 / 30.0);
      pushes += plan::Length(pack.Push()) > 0;
      caught = caught || pack.Caught();
      int now = 0;
      for (const Beast& o : pack.All()) now += o.mood == Mood::Chase;
      angry = std::max(angry, now);
    }
    CHECK(rude ? angry == 2 && pushes >= 3 && caught : angry == 0 && pushes == 0, "rude %d: %d angry, %d pushes, caught %d", rude, angry, pushes, caught);
  }
}

TEST(whoever_runs_gets_away) {
  // one keeps running to somewhere else, looking where one goes: what chases is slower, and loses sight sooner or later
  for (const Ground& g : Grounds()) {
    const Herd h = HerdOf(g.level);
    for (int k = 0; k < kKinds; ++k) {
      if (!h.most[k]) continue;
      int caught = 0, runs = 0, chased = 0;
      for (uint32_t seed = 1; seed <= 28; ++seed) {
        Pack pack(*g.field, h, seed);
        pack.closed = true;
        Wanderer w(*g.field, g.start, seed * 7);
        for (int leg = 0; leg < 3; ++leg) if (w.Leg(10, 35) && !w.path.empty()) { w.who.at = w.path.back(); w.path.clear(); }
        // behind one's back, some seven metres off
        P2 at;
        bool put = false;
        for (int t = 0; t < 200 && !put; ++t) { const double a = w.rng.Range(0, 6.283); at = w.who.at + P2{std::cos(a), std::sin(a)} * w.rng.Range(6, 8); put = g.field->Fits(at, .45) && g.field->Sees(at, w.who.at); }
        if (!put) continue;
        Beast& b = pack.Put(static_cast<Kind>(k), at, YawTo(at, w.who.at));
        b.hunger = 1; b.shown = 1; b.temper = 1; b.nerve = b.kind == Kind::Wretch ? kWretchWind : 0;
        // a skin-stealer first has to come out of its skin
        b.mood = b.kind == Kind::Stealer ? Mood::Shed : Mood::Chase;
        bool got = false, ran = false;
        // a way that does not lead past it, and another before one stands at the end of that
        const auto Flee = [&](P2 from) {
          std::vector<P2> best;
          double most = -1;
          for (int t = 0; t < 14; ++t) {
            if (!w.Leg(15, 45)) continue;
            double near = 1e9, gone = 0;
            P2 p = w.who.at;
            for (P2 c : w.path) {
              const double d = plan::Length(c - p);
              for (double u = .5; u < d && gone + u < 18; u += .5) near = std::min(near, plan::Length(p + (c - p) * (u / d) - from) - (gone + u < 3 ? 0 : 1));
              gone += d;
              p = c;
            }
            const double good = std::min(near, 7.0) + std::min(gone, 40.0) * .05;
            if (good > most) { most = good; best = w.path; }
          }
          w.path = best;
          return most;
        };
        // where the only way out leads past it there is nowhere to run to: that is for not going in there
        if (Flee(at) < 2.5) continue;
        for (int s = 0; s < 30 * 45 && !got; ++s) {
          if (w.path.empty() || (w.path.size() == 1 && plan::Length(w.path[0] - w.who.at) < 2)) Flee(pack.All().empty() ? at : pack.All()[0].at);
          w.Walk(3.4, 1 / 30.0);
          pack.Step(w.who, 1 / 30.0);
          for (const Beast& o : pack.All()) ran = ran || o.speed > 2;
          got = pack.Caught();
        }
        ++runs;
        caught += got;
        chased += ran;
      }
      std::printf("    Level %d, %s: %d runs, %d of them chased, %d caught\n", g.level, kNames[k], runs, chased, caught);
      CHECK(runs > 7 && caught <= runs / 4, "Level %d: a %s has %d of %d", g.level, kNames[k], caught, runs);
    }
  }
}

TEST(one_wakes_up_somewhere_known) {
  for (const Ground& g : Grounds()) {
    int woke = 0, bad = 0;
    for (uint32_t seed = 1; seed < 8; ++seed) {
      Wanderer w(*g.field, g.start, seed);
      Trail trail;
      for (int k = 0; k < 30 * 100; ++k) { if (w.path.empty()) w.Leg(10, 40); w.Walk(1.5, 1 / 30.0); trail.Walk(w.who.at, w.who.yaw); }
      plan::Pose at;
      if (!trail.Wake(*g.field, w.who.at, 35, at)) continue;
      ++woke;
      bad += !g.field->Fits({at.x, at.z}, .32) || g.field->Sees({at.x, at.z}, w.who.at) || plan::Length(P2{at.x, at.z} - w.who.at) < 14;
    }
    CHECK(woke >= 5 && bad == 0, "Level %d: %d of 7 wake up, %d badly", g.level, woke, bad);
  }
}

TEST(where_it_is_dark) {
  const Ground& g = Grounds()[1];
  Rng r(3);
  P2 low, high;
  g.field->Extent(low, high);
  int all = 0, dark = 0, bright = 0;
  while (all < 4000) { const P2 q{r.Range(low.x, high.x), r.Range(low.z, high.z)}; if (!g.field->Fits(q, .3)) continue; ++all; const double l = g.field->Light(q); dark += l < kDark; bright += l > kBright; }
  std::printf("    Level 2: %d %% of the floor is dark enough for a smiler, %d %% too light\n", dark * 100 / all, bright * 100 / all);
  CHECK(dark > all / 50 && bright > all / 5, "%d dark, %d bright of %d", dark, bright, all);
}

TEST(people_and_hounds_do_walk_about) {
  // whoever wanders about goes somewhere, looks where it goes, does not spin, and never stands there for good
  struct Walks { Kind kind; size_t ground; };
  for (const Walks& o : {Walks{Kind::Faceling, 5}, Walks{Kind::Stealer, 5}, Walks{Kind::Hound, 0}, Walks{Kind::Wretch, 5}, Walks{Kind::Duller, 3}, Walks{Kind::Partygoer, 4}, Walks{Kind::Clump, 2}}) {
    const Ground& g = Grounds()[o.ground];
    Pack pack(*g.field, {}, 7);
    pack.closed = true;
    struct Way { P2 at; double far = 0, stands = 0, longest = 0; };
    std::map<int, Way> way;
    Wanderer w(*g.field, g.start, 9);
    for (int k = 0; k < 90 && way.size() < 5; ++k) {
      const double a = w.rng.Range(0, 6.283);
      const P2 q = g.start + P2{std::cos(a), std::sin(a)} * w.rng.Range(2, 14);
      if (!g.field->Fits(q, .5)) continue;
      const int id = pack.Put(o.kind, q, a, static_cast<uint32_t>(k + 1)).id;
      way[id].at = q;
    }
    Watcher who; // somebody quite still, a good way off
    who.at = g.start + P2{0, 32};
    who.stooped = true;
    std::vector<double> aside, turns;
    for (int k = 0; k < 75 * 30; ++k) {
      pack.Step(who, 1 / 30.0);
      for (const Beast& b : pack.All()) {
        if (!way.count(b.id)) continue;
        Way& q = way[b.id];
        const double went = plan::Length(b.at - q.at);
        if (went < 1) q.far += went; // a duller goes into a wall and comes out of another
        q.at = b.at;
        q.stands = b.speed < .08 ? q.stands + 1 / 30.0 : 0;
        q.longest = std::max(q.longest, q.stands);
        if (b.mood != Mood::Roam) continue;
        turns.push_back(std::abs(b.turning));
        if (b.speed > .3 && plan::Length(b.goes) > .3) aside.push_back(std::acos(std::max(-1.0, std::min(1.0, plan::Dot(plan::Unit(b.goes), plan::Facing(b.yaw))))));
      }
    }
    for (auto it = way.begin(); it != way.end();) it = pack.Find(it->first) ? std::next(it) : way.erase(it); // some are gone by then
    int walked = 0;
    double all = 0, longest = 0;
    for (const auto& q : way) { walked += q.second.far > 6; all += q.second.far; longest = std::max(longest, q.second.longest); }
    std::sort(aside.begin(), aside.end());
    std::sort(turns.begin(), turns.end());
    const double off = aside.empty() ? 9 : aside[aside.size() * 99 / 100] * 57.3, turn = turns.empty() ? 0 : turns.back() * 57.3;
    std::printf("    %-12s %.0f m each in 75 s; stands for %.0f s at most; goes %.0f degrees aside of where it looks, turns by %.0f a second at most\n", kNames[static_cast<int>(o.kind)], all / static_cast<double>(std::max<size_t>(1, way.size())), longest, off, turn);
    CHECK(way.size() >= 3 && walked + 1 >= static_cast<int>(way.size()), "%s: %d of %zu went anywhere", kNames[static_cast<int>(o.kind)], walked, way.size());
    CHECK(longest < 25, "%s stands there for %.0f s", kNames[static_cast<int>(o.kind)], longest);
    CHECK(off < 25 && turn < 260, "%s goes %.0f degrees aside, and turns by %.0f a second", kNames[static_cast<int>(o.kind)], off, turn);
  }
}

TEST(two_who_meet_in_a_doorway_let_each_other_by) {
  /** Two rooms with a door between them that is wide enough for one. */
  struct Rooms : Field {
    bool Fits(P2 q, double r) const override {
      if (q.x < r || q.z < r || q.x > 8 - r || q.z > 16.2 - r) return false;
      // the wall on either side of the opening
      for (double side : {-1.0, 1.0}) {
        const P2 on{side < 0 ? std::min(q.x, 3.5) : std::max(q.x, 4.5), std::max(8.0, std::min(8.2, q.z))};
        if (plan::Length(q - on) < r) return false;
      }
      return true;
    }
    bool Sees(P2 a, P2 b) const override { for (int k = 0; k <= 100; ++k) if (!Fits(a + (b - a) * (k / 100.0), .02)) return false; return true; }
    double Light(P2) const override { return 0; }
    void Extent(P2& low, P2& high) const override { low = {0, 0}; high = {8, 16.2}; }
    bool Lamp(P2, double, P2&, double&) const override { return false; }
  } rooms;
  for (Kind kind : {Kind::Faceling, Kind::Stealer, Kind::Hound, Kind::Wretch, Kind::Partygoer, Kind::Clump}) for (double beside : {0.0, .7}) {
    Pack pack(rooms, {}, 3);
    pack.closed = true;
    int id[2];
    const P2 from[2] = {{4, 4.5}, {4 + beside, 11.7}};
    for (int k = 0; k < 2; ++k) {
      Beast& b = pack.Put(kind, from[k], YawTo(from[k], from[1 - k]), static_cast<uint32_t>(k * 7 + 1));
      id[k] = b.id;
      b.path = {{4, 8.1}, from[1 - k]};
      b.goal = b.last = from[1 - k];
      b.pause = 0;
      b.hunger = 0;
    }
    Watcher who;
    who.at = {4, -16}; // on the other side of a wall
    who.stooped = true;
    double through[2] = {-1, -1}, near = 9;
    for (int k = 0; k < 45 * 30 && (through[0] < 0 || through[1] < 0); ++k) {
      pack.Step(who, 1 / 30.0);
      const Beast *a = pack.Find(id[0]), *b = pack.Find(id[1]);
      if (!a || !b) break;
      near = std::min(near, plan::Length(a->at - b->at));
      if (a->at.z > 9.2 && through[0] < 0) through[0] = k / 30.0;
      if (b->at.z < 7.0 && through[1] < 0) through[1] = k / 30.0;
    }
    std::printf("    %-12s %.1f aside: one is through after %.0f s, the other after %.0f; %.2f m apart at the nearest\n", kNames[static_cast<int>(kind)], beside, through[0], through[1], near);
    CHECK((through[0] >= 0) + (through[1] >= 0) >= 1 && near > .29, "%s: they stand in each other's way", kNames[static_cast<int>(kind)]);
  }
}

TEST(moths_keep_to_their_lamp) {
  Hall hall;
  hall.lamp = true;
  Pack pack(hall, {}, 5);
  pack.closed = true;
  std::vector<int> ids;
  for (uint32_t k = 0; k < 4; ++k) ids.push_back(pack.Put(Kind::Moth, {7.0 + .4 * k, 5.5}, k, k + 1).id);
  Watcher who;
  who.at = {50, 35};
  double high = 0, low = 9, far = 0;
  int out = 0;
  for (int k = 0; k < 60 * 30; ++k) {
    pack.Step(who, 1 / 30.0);
    if (k > 10 * 30) for (int id : ids) if (const Beast* b = pack.Find(id)) { high = std::max(high, b->height); low = std::min(low, b->height); far = std::max(far, plan::Length(b->at - hall.lampAt)); out += !hall.Fits(b->at, .05); }
  }
  CHECK(high < hall.lampHigh + .25 && low > .6 && far < 3.2 && !out, "between %.2f and %.2f m high, up to %.2f m off, %d times in a wall", low, high, far, out);
}

int main(int argc, char** argv) { return RunTests(argc, argv, "creatures"); }
