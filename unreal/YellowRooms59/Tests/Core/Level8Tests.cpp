// Tests for Level 8 (YRStairs, YRStairsMesh, the stage that runs it), and for what it shares with the levels after it:
// walking (YRFoot), the light that comes with the meshes (YRGlow) and cutting meshes finer for it.
#include "StageChecks.h"

#include <map>

#include "Core/YRStairs.h"
#include "Mesh/YRStairsMesh.h"

using namespace yr;
using namespace yr::stairs;
using namespace stagechecks;
using foot::Ground;
using foot::Walker;
using foot::Wish;

namespace {
/** The game's own map and others. */
const std::vector<Level>& Samples() {
  static std::vector<Level> all;
  if (!all.empty()) return all;
  all.resize(4);
  const uint32_t seeds[] = {20190512u, 7u, 11u, 2024u};
  for (size_t k = 0; k < 4; ++k) CHECK(Build(all[k], seeds[k], OnThreads), "level, seed %u", seeds[k]);
  return all;
}
std::unique_ptr<Stage> Laid(uint32_t seed) {
  std::unique_ptr<Stage> st = stage::MakeStairs();
  st->each = OnThreads;
  CHECK(st->Build(seed), "the level itself, seed %u", seed);
  return st;
}
double Facing(P2 d) { return std::atan2(-d.x, -d.z); }
} // namespace

// ------------------------------------------------------------------------------------------------ walking
TEST(walking_on_boxes) {
  Ground g;
  g.Add(Upright{0, 0, 0, 10, 10, -.2, 0});
  g.Add(Upright{0, 4.2, .3, 6, .2, 0, 3});                        // a wall, askew
  for (int k = 0; k < 10; ++k) g.Add(Upright{5 + .28 * k + 1.4, -3, 0, 1.4 - .14 * k + .7, .6, .17 * k, .17 * (k + 1)}); // steps
  g.Add(Upright{-4, -3, 0, .5, .5, 0, .6});                      // too high to step onto
  g.Finish();
  const double kPi = 3.14159265358979323846;
  Walker w;
  w.Put({0, 0, 0}, kPi); // looks along +z
  Wish go;
  go.ahead = 1;
  for (int k = 0; k < 400; ++k) w.Step(g, go, .02);
  CHECK(w.standing && std::fabs(w.at.y) < 1e-6 && w.at.z > 3.2, "one walks (z %.2f)", w.at.z);
  Upright wall{0, 4.2, .3, 6, .2, 0, 3};
  CHECK(foot::Apart(wall, w.at.x, w.at.z) > w.radius - .01, "and stops, or slides along, where a wall is");
  // up the steps, without a jump, and at the walking pace
  w.Put({3.6, 0, -3}, -kPi / 2);
  double top = 0, jump = 0, before = w.Eye().y;
  for (int k = 0; k < 260 && w.at.x < 7.6; ++k) { w.Step(g, go, .02); top = std::max(top, w.at.y); jump = std::max(jump, std::fabs(w.Eye().y - before)); before = w.Eye().y; }
  CHECK(top > 1.3, "one walks up steps (%.2f m)", top);
  CHECK(jump < .07, "and the eye glides (%.3f m a step)", jump);
  w.Put({-2, 0, -3}, kPi / 2);
  for (int k = 0; k < 200; ++k) w.Step(g, go, .02);
  CHECK(w.at.x > -3.3 && w.at.y < 1e-6, "a box as high as a table is walked round (x %.2f)", w.at.x);
  // off the edge
  w.Put({9.5, 0, 6}, -kPi / 2);
  for (int k = 0; k < 60; ++k) w.Step(g, go, .02);
  CHECK(!w.standing && w.at.y < -.5, "over the edge one falls");
  // the pace does not depend on the frame rate
  double far[3];
  int n = 0;
  for (double dt : {1 / 144.0, 1 / 60.0, 1 / 15.0}) { w.Put({-8, 0, -8}, -kPi / 2); for (double t = 0; t < 3 - 1e-9; t += dt) w.Step(g, go, dt); far[n++] = w.at.x + 8; }
  CHECK(std::fabs(far[0] - far[2]) < .12 && far[1] > 4 && far[1] < 4.6, "three seconds are %.2f, %.2f and %.2f m", far[0], far[1], far[2]);
  // carried by what one stands on
  g.loose.push_back({-8, 8, 0, 1, 1, 0, .2});
  g.looseTag.push_back(77);
  w.Put({-8, .2, 8}, 0);
  for (int k = 0; k < 50; ++k) { w.Step(g, {}, .02, [](int tag) { return tag == 77 ? V3{.5, 0, 0} : V3{}; }); g.loose[0].x += .01; }
  CHECK(w.on == 77 && std::fabs(w.at.x + 7.5) < .06, "what one stands on takes one along (%.2f)", w.at.x);
}

TEST(walking_in_a_ring) {
  Ground g;
  g.Add(Upright{0, 0, 0, 5, 5, -.2, 0});
  g.Add(Upright{0, 0, 0, 1, 1, 3, 3.2});
  g.period = 10;
  g.Finish();
  Walker w;
  for (int turn : {-3, 0, 4}) {
    w.Put({2, turn * 10.0, 2}, 0);
    for (int k = 0; k < 20; ++k) w.Step(g, {}, .02);
    CHECK(w.standing && std::fabs(w.at.y - turn * 10) < 1e-6, "there is floor on every turn");
    CHECK(std::fabs(g.Under(0, 0, .2, turn * 10 + 5) - (turn * 10 + 3.2)) < 1e-9, "and all else");
  }
  int tag = 0;
  CHECK(std::fabs(g.Ray({3, 5, 3}, {0, -1, 0}, 40, &tag) - 5) < 1e-6 && std::fabs(g.Ray({3, 5, 3}, {0, 1, 0}, 40) - 4.8) < 1e-6, "a ray meets the next floor either way");
  g.low = 9;
  g.high = 11;
  CHECK(g.Under(3, 3, .2, 5) < -1e8, "cut open, it ends");
}

// -------------------------------------------------------------------------------------------------- light
TEST(light_and_its_shadows) {
  glow::Field f;
  f.Add(Upright{0, 0, 0, 4, 4, -.2, 0}, {.6, .6, .6});
  f.Add(Upright{0, 0, 0, 4, 4, 3, 3.2}, {.6, .6, .6});
  for (int k = 0; k < 4; ++k) f.Add(Upright{k == 0 ? 4.1 : k == 1 ? -4.1 : 0, k == 2 ? 4.1 : k == 3 ? -4.1 : 0, 0, k < 2 ? .1 : 4.2, k < 2 ? 4.2 : .1, 0, 3}, {.7, .6, .4});
  f.Add(Upright{1, 0, 0, .1, 2.4, 0, 3}, {.6, .6, .6}); // stands across the middle of the room
  glow::Source l;
  l.at = {-1.5, 2.8, 0};
  l.along = {.6, 0, 0};
  l.power = {800, 900, 700};
  f.lamps.push_back(l);
  f.Finish();
  const V3 up{0, 1, 0};
  const V3 under = f.Direct({-1.5, 0, 0}, up), behind = f.Direct({2, 0, 0}, up), beside = f.Direct({-3.5, 0, 0}, up), open = f.Direct({1.6, 0, 3.8}, up);
  CHECK(under.y > beside.y * 1.4 && beside.y > 0, "brightest under the lamp (%.1f, %.1f)", under.y, beside.y);
  CHECK(under.y > under.x && under.x > under.z, "in the lamp's own colour");
  CHECK(behind.y == 0 && open.y > 0, "none behind the wall, some past its end (%.2f)", open.y);
  CHECK(Length(f.Direct({-1.5, 3, 0}, {0, 1, 0})) == 0, "nor on what faces away");
  // what is thrown back reaches where the lamp does not
  glow::Probes p(f);
  p.rays = 200;
  const V3 more = p.At({2, .01, 0}, up), dark = p.At({2, 0.01, 40}, up);
  V3 sum;
  constexpr int kAsked = 6000;
  for (int k = 0; k < kAsked; ++k) { // the same asked for one by one: directions as close together as a flat surface sees them
    const double t = 2.399963 * k, r = std::sqrt((k + .5) / kAsked);
    sum = sum + f.Seen({2, .01, 0}, {r * std::cos(t), std::sqrt(1 - r * r), r * std::sin(t)}, 40) * (1.0 / kAsked);
  }
  CHECK(more.y > 0 && more.y < under.y && more.y > sum.y * .4 && more.y < sum.y * 2.5, "light thrown back gets behind it (%.3f, looked for %.3f; the lamp gives %.2f)", more.y, sum.y, under.y);
  CHECK(Length(dark) < 1e-6, "but not out of the room");
  glow::Probes q(f);
  q.rays = 200;
  CHECK(Length(q.At({2, .01, 0}, up) - more) < 1e-12, "and always comes to the same");
  // a pillar's shadow
  CHECK(!f.Clear({0, 1, 0}, {2, 1, 0}) && f.Clear({0, 1, 0}, {-2, 1, 1}), "one sees round no corner");
}

/** A flight of stairs stops the light as the slope it is, not as the box round it. */
TEST(blocks_may_lean) {
  constexpr double kUp = .6;
  glow::Field f;
  f.Add(plan::Poly{{0, 0}, {4, 0}, {4, 2}, {0, 2}}, 1.0, 1.2, {.5, .5, .5}, {kUp, 0}, {0, 0});
  f.Add(plan::Poly{{10, 0}, {10, 2}, {14, 2}, {14, 0}}, 1.0, 1.2, {.5, .5, .5}, {-kUp, 0}, {14, 0}); // the other way, and its outline the other way round
  f.Finish();
  const auto Under = [](double x) { return x < 5 ? 1 + kUp * x : 1 + kUp * (14 - x); };
  int wrong = 0, ray = 0, level = 0;
  for (double from : {0.0, 10.0})
    for (double x = from + .1; x < from + 4; x += .1) {
      for (double y = 0; y < 5; y += .05) {
        const double in = std::min(y - Under(x), Under(x) + .2 - y);
        if (std::fabs(in) > 1e-6) wrong += f.Within({x, y, 1}) != (in > 0);
      }
      double far = 10;
      V3 n;
      const bool down = f.Ray({x, 6, 1}, {0, -1, 0}, &far, &n) >= 0 && std::fabs(6 - far - Under(x) - .2) < 1e-6 && n.y > 0 && std::fabs(std::fabs(n.x / n.y) - kUp) < 1e-6 && (n.x < 0) == (from == 0.0);
      far = 10;
      const bool up = f.Ray({x, 0, 1}, {0, 1, 0}, &far, &n) >= 0 && std::fabs(far - Under(x)) < 1e-6 && n.y < 0;
      ray += !down || !up;
      level += std::fabs(f.Until({x, 5, 1}, {x, 0, 1}) - (5 - Under(x) - .2) / 5) > 1e-6;
    }
  CHECK(wrong == 0 && ray == 0 && level == 0, "%d points on the wrong side of a slope, %d rays that miss its faces, %d ends in the wrong place", wrong, ray, level);
  CHECK(f.Clear({.1, 1.31, 1}, {3.9, 1.31 + 3.8 * kUp, 1}), "one sees along it, right over it");
  CHECK(!f.Clear({.1, 1.16, 1}, {3.9, 1.16 + 3.8 * kUp, 1}), "not through it");
  CHECK(!f.Clear({.1, 2.2, 1}, {3.9, 2.2, 1}) && f.Until({.1, 2.2, 1}, {3.9, 2.2, 1}) < (10.0 / 6 + .01) / 3.8, "nor level across it");
  CHECK(f.Until({0, 6, 1}, {4, 6, 1}) == 1, "nothing in the way: all of it");
  for (const glow::Block& b : f.blocks) {
    const drift::Box3 r = b.Room();
    CHECK(std::fabs(r.lo.y - 1) < 1e-9 && std::fabs(r.hi.y - 1.2 - 4 * kUp) < 1e-9, "the box round it holds all of it (%.2f to %.2f)", r.lo.y, r.hi.y);
  }
}

TEST(cut_finer_where_it_matters) {
  using namespace yr::mesh;
  Buffer b;
  // two triangles that share an edge, of a very different size from the first
  const auto Put = [&](double x, double y) { b.pos.insert(b.pos.end(), {static_cast<float>(x), 0, static_cast<float>(y)}); b.nrm.insert(b.nrm.end(), {0, 1, 0}); b.uv0.insert(b.uv0.end(), {static_cast<float>(x), static_cast<float>(y)}); b.uv1.insert(b.uv1.end(), {0, 0}); b.col.insert(b.col.end(), {1, 1, 1, 1}); };
  Put(0, 0); Put(6, 0); Put(6, 4); Put(0, 4);
  b.idx = {0, 2, 1, 0, 3, 2};
  const auto Area = [&] { double a = 0; for (size_t t = 0; t < b.idx.size(); t += 3) a += Length(Cross(Pos(b, b.idx[t + 1]) - Pos(b, b.idx[t]), Pos(b, b.idx[t + 2]) - Pos(b, b.idx[t]))) / 2; return a; };
  const auto Longest = [&] { double a = 0; for (size_t t = 0; t < b.idx.size(); t += 3) for (size_t k = 0; k < 3; ++k) a = std::max(a, Length(Pos(b, b.idx[t + k]) - Pos(b, b.idx[t + (k + 1) % 3]))); return a; };
  const auto Holes = [&] { // every edge inside has exactly two triangles
    std::map<std::pair<uint32_t, uint32_t>, int> n;
    for (size_t t = 0; t < b.idx.size(); t += 3) for (size_t k = 0; k < 3; ++k) { const uint32_t i = b.idx[t + k], j = b.idx[t + (k + 1) % 3]; ++n[{std::min(i, j), std::max(i, j)}]; }
    int bad = 0;
    for (const auto& e : n) {
      const V3 m = (Pos(b, e.first.first) + Pos(b, e.first.second)) * .5;
      const bool rim = m.x < 1e-5 || m.x > 6 - 1e-5 || m.z < 1e-5 || m.z > 4 - 1e-5;
      bad += e.second != (rim ? 1 : 2);
    }
    return bad;
  };
  const Buffer was = b;
  Refine(b, .7);
  CHECK(Longest() <= .7 + 1e-6 && std::fabs(Area() - 24) < 1e-3 && Holes() == 0, "every side is short (%.2f), nothing is lost (%.3f), nothing gapes (%d)", Longest(), Area(), Holes());
  const size_t all = b.Tris();
  b = was;
  Refine(b, 2.1, .7, [&](uint32_t i, uint32_t j) { return Pos(b, i).x + Pos(b, j).x < 3; });
  CHECK(b.Tris() < all * 2 / 3 && Longest() <= 2.1 + 1e-6 && std::fabs(Area() - 24) < 1e-3 && Holes() == 0, "only where it is worth it: %zu instead of %zu, sides up to %.2f, %d gaps", b.Tris(), all, Longest(), Holes());
  // where something hides the rest from x = 2.3 on, every side that goes on under it is cut right there
  b = was;
  const auto hidden = [&](double x) { return x > 2.3 + 1e-4; };
  Refine(b, 2.1, .7, [](uint32_t, uint32_t) { return false; }, [&](uint32_t i, uint32_t j) {
    const double p = Pos(b, i).x, q = Pos(b, j).x;
    return hidden(p) == hidden(q) || std::fabs(p - 2.3) < 1e-4 || std::fabs(q - 2.3) < 1e-4 ? 0 : (2.3 - p) / (q - p);
  });
  int across = 0;
  for (size_t t = 0; t < b.idx.size(); t += 3) {
    double lo = 1e9, hi = -1e9;
    for (size_t k = 0; k < 3; ++k) { const double x = Pos(b, b.idx[t + k]).x; lo = std::min(lo, x); hi = std::max(hi, x); }
    across += lo < 2.3 - 1e-3 && hi > 2.3 + 1e-3;
  }
  CHECK(across == 0 && std::fabs(Area() - 24) < 1e-3 && Holes() == 0, "%d faces lie on both sides of where something begins, %.3f m2, %d gaps", across, Area(), Holes());
}

// ------------------------------------------------------------------------------------------------ the map
TEST(nine_wells_twenty_storeys) {
  std::set<uint64_t> prints;
  for (const Level& l : Samples()) {
    int rooms[8] = {}, doors = 0, barred = 0, most = 0, bent = 0;
    double corridor = 0;
    for (const Storey& s : l.storeys) { for (const plan::Shape& o : s.map.shapes) if (!o.solid && o.kind < 8) ++rooms[o.kind]; for (const Run& r : s.runs) corridor += plan::Length(r.b - r.a); most = std::max(most, static_cast<int>(s.map.shapes.size())); }
    for (const Well& w : l.wells) for (int s = 0; s < kStoreys; ++s) { doors += w.Opens(s); barred += w.Barred(s); bent += w.bend[s] != Bend::None; }
    std::printf("    seed %u: %.1f km of corridors, rooms %d %d %d %d, %d doors from the wells, %d flights barred, %d rails bent, %zu cans, starts in well %d, right is %d at %d\n", l.seed, corridor / 1000, rooms[Machine], rooms[TankRoom],
                rooms[Store], rooms[Lockers], doors, barred, bent, l.cans.size(), l.startWell, l.right, l.crook);
    CHECK(static_cast<int>(l.storeys.size()) == kStoreys && corridor > 6000, "how large it is (%.0f m)", corridor);
    CHECK(rooms[Machine] > 30 && rooms[TankRoom] > 12 && rooms[Store] > 60 && rooms[Lockers] > 20, "rooms of every kind");
    CHECK(doors > 90 && doors < 170 && barred >= 10, "a well has not a door on every storey");
    CHECK(bent > 8 && l.cans.size() > 20, "bent rails in many places, and cans");
    const Well& r = l.wells[l.right];
    int into = 0;
    for (const Well& w : l.wells) for (int s = 0; s < kStoreys; ++s) into += w.bend[s] == Bend::Into;
    CHECK(r.bend[l.crook] == Bend::Into && into == 1, "only one rail is bent into the gap (%d)", into);
    CHECK(l.right != l.startWell && plan::Length(r.at - l.wells[l.startWell].at) > 80, "and not where one starts");
    CHECK(l.wells[l.startWell].Opens(l.startStorey), "one can leave where one starts");
    for (size_t a = 0; a < static_cast<size_t>(kWells); ++a) for (size_t b = a + 1; b < static_cast<size_t>(kWells); ++b) CHECK(plan::Length(l.wells[a].at - l.wells[b].at) > 25, "the wells keep apart");
    prints.insert(PrintOf(l));
  }
  CHECK(prints.size() == Samples().size(), "every number has its own map");
  Level again;
  CHECK(Build(again, 7, [](int n, const std::function<void(int)>& j) { for (int k = n - 1; k >= 0; --k) j(k); }) && PrintOf(again) == PrintOf(Samples()[1]), "the same number the same one, whoever does the work in whatever order");
}

/** Landings with a door that cannot be reached from where one starts, if one flight is missing (-1: none is). */
static int Lost(const Level& l, int well, int flight) {
  std::vector<uint8_t> seen(static_cast<size_t>(kWells * kStoreys), 0);
  std::vector<int> todo{l.startWell * kStoreys + l.startStorey};
  seen[static_cast<size_t>(todo[0])] = 1;
  const auto to = [&](int w, int s) { uint8_t& q = seen[static_cast<size_t>(w * kStoreys + Mod(s))]; if (!q) { q = 1; todo.push_back(w * kStoreys + Mod(s)); } };
  const auto open = [&](int w, int s) { return !l.wells[w].Barred(Mod(s)) && !(w == well && Mod(s) == flight); };
  while (!todo.empty()) {
    const int w = todo.back() / kStoreys, s = todo.back() % kStoreys;
    todo.pop_back();
    if (open(w, s)) to(w, s + 1);
    if (open(w, s - 1)) to(w, s - 1);
    if (l.wells[w].Opens(s)) for (int k = 0; k < kWells; ++k) if (l.wells[k].Opens(s)) to(k, s);
  }
  int lost = 0;
  for (int w = 0; w < kWells; ++w) for (int s = 0; s < kStoreys; ++s) lost += l.wells[w].Opens(s) && !seen[static_cast<size_t>(w * kStoreys + s)];
  return lost;
}

TEST(every_way_twice) {
  for (const Level& l : Samples()) {
    CHECK(AllJoined(l) && Lost(l, -1, -1) == 0, "seed %u: every landing can be reached", l.seed);
    int only = 0;
    for (int w = 0; w < kWells; ++w) for (int s = 0; s < kStoreys; ++s) if (!l.wells[w].Barred(s)) only += Lost(l, w, s) > 0;
    CHECK(only == 0, "seed %u: %d flights are the only way to a door", l.seed, only);
    // once the ring is broken it is cut open under the lowest storey: wherever the can came from that is one of these
    for (int above = 0; above < kStoreys; ++above) {
      const int below = BelowCrook(above);
      CHECK(below >= 0 && below <= 4 && AllJoined(l, Mod(l.crook - below - 1)), "seed %u: cut open %d storeys below the bent rail it still hangs together", l.seed, below);
    }
  }
}

// ----------------------------------------------------------------------------------------------- the rule
namespace {
struct Play {
  std::unique_ptr<Stage> st;
  Level l;
  Guide g;
  explicit Play(uint32_t seed) : st(Laid(seed)), g(*st) { CHECK(Build(l, seed, OnThreads), "map"); }
  const Well& Right() const { return l.wells[l.right]; }
  void StandAt(const Well& w, double u, double v, double y, P2 way, double lift) { const P2 p = w.At(u, v), d = w.U() * way.x + w.V() * way.z; st->Stand({p.x, y, p.z}, Facing(d), lift); st->Step({}, .02); }
  bool Take(size_t k) {
    const CanAt& c = l.cans[k];
    for (int n = 0; n < 8; ++n) { // from a side where one can stand
      const P2 d{std::cos(n * .785), std::sin(n * .785)};
      st->Stand({c.at.x + d.x * .7, c.storey * kHigh, c.at.z + d.z * .7}, Facing(d * -1), -1.1);
      st->Step({}, .02);
      if (st->Hint() == "take the can") { st->Use(); g.Listen(); return true; }
    }
    return false;
  }
  /** From the landing with the doors (or the half landing: `half`) of the right well, `up` storeys above the bent rail. */
  void Over(bool half, int up) {
    const double y = (l.crook + up) * kHigh;
    if (half) StandAt(Right(), 0, kGapV + .45, y + kHigh / 2, {0, -1}, -.95);
    else StandAt(Right(), 0, -kGapV - .45, y, {0, 1}, -1.0);
    g.Wait(.5);
  }
};
} // namespace

TEST(a_can_that_comes_again) {
  Play p(20190512);
  CHECK(!p.st->WayOutOpen() && p.st->Hint().empty(), "at first there is nothing to do");
  CHECK(p.Take(0), "a can is taken");
  p.Over(true, 2);
  CHECK(p.st->Hint() == "let go of the can", "and held over the gap (%s)", p.st->Hint().c_str());
  p.st->Use();
  double first = -1, last = -1, gap = 0;
  int times = 0;
  const V3 at = p.st->ViewNow().eye;
  std::vector<stage::Loop> loops;
  bool loud = false;
  for (int k = 0; k < 60 * 50; ++k) { // is it seen passing?
    p.g.Wait(.02);
    double near = 1e9;
    for (int m = 0; m < p.st->Movers(); ++m) { const stage::Moved o = p.st->MoverAt(m); if (o.piece == 0) near = std::min(near, std::fabs(o.at.y - at.y)); }
    if (near < .35 && p.g.spent - last > 1) { ++times; if (first < 0) first = p.g.spent; gap = std::max(gap, p.g.spent - last); last = p.g.spent; }
    p.st->Hear(loops);
    for (const auto& s : loops) loud = loud || (std::string(s.name) == "CanFallLoop" && s.volume > .5);
  }
  CHECK(times >= 5 && loud, "it comes by again from above: %d times, and is heard", times);
  CHECK(p.g.Heard("CanTing") >= 4 && p.g.Heard("CanLand") == 1, "it touches the rail (%d) and in the end lands (%d)", p.g.Heard("CanTing"), p.g.Heard("CanLand"));
  CHECK(!p.st->WayOutOpen() && p.g.Heard("RingBreak") == 0, "at this end nothing is broken by it");
  // it can be had again
  int lying = 0;
  for (int m = 0; m < p.st->Movers(); ++m) lying += p.st->MoverAt(m).piece == 0;
  CHECK(lying >= 1, "it lies near by");
}

TEST(the_ring_is_broken) {
  for (uint32_t seed : {20190512u, 11u}) {
    Play p(seed);
    const std::unique_ptr<Stage> twin = Laid(seed);
    Kept(*p.st, *twin, "at the start");
    CHECK(p.Take(1), "a can is taken");
    Kept(*p.st, *twin, "with a can in the hand");
    p.Over(false, 2);
    CHECK(p.st->Hint() == "let go of the can", "held over the right end (%s)", p.st->Hint().c_str());
    p.st->Use();
    Wants(*p.st, "in the ring", 90);
    p.g.Wait(6);
    CHECK(p.g.Heard("CanClang") == 1 && p.g.Heard("RingBreak") == 1 && p.st->WayOutOpen(), "seed %u: caught, and the ring is broken", seed);
    CHECK(!p.st->PastWayOut(), "one is not out yet");
    Kept(*p.st, *twin, "once it is broken");
    Wants(*p.st, "once it is broken", 90);
    // down the right well on foot to its lowest landing
    const Well& r = p.Right();
    const double um = (kGapU + kHalfU) / 2, vl = (kGapV + kHalfV) / 2;
    const P2 round[] = {r.At(um, -vl), r.At(um, vl), r.At(-um, vl), r.At(-um, -vl)};
    double low = 1e9;
    int legs = 0;
    for (; legs < 200; ++legs) {
      const P2 to = round[static_cast<size_t>(legs) % 4];
      if (!p.g.Go(to.x, to.z, .25, 9)) break; // the end of it is a wall
      const double y = p.st->ViewNow().eye.y;
      if (y > low + .5) break;                 // from the lowest landing it only goes up again
      low = std::min(low, y);
    }
    const double feet = low - foot::kEyeHigh;
    CHECK(legs > 8 && legs < 60, "seed %u: down to y %.2f in %d legs", seed, feet, legs);
    CHECK(p.st->Doing().find("of") != std::string::npos, "%s", p.st->Doing().c_str());
    p.StandAt(r, -.4, -vl, feet, {1, 0}, 0);
    const P2 out = r.At(kHalfU + 7, -vl);
    Meshes(*p.st, Layout::Stairs, 0, 1, 340000);
    p.g.Go(out.x, out.z, .2, 14);
    CHECK(p.st->PastWayOut(), "seed %u: and out at the door (%s)", seed, p.st->Doing().c_str());
    LeftAs(*p.st, yr::court::Scene::Stairs, static_cast<int>(p.l.cans[1].look % mesh::kCanLooks));
    p.st->Restart();
    CHECK(!p.st->WayOutOpen() && !p.st->PastWayOut(), "begun again it is whole again");
  }
}

TEST(what_is_put_down_stays) {
  Play p(7);
  CHECK(p.Take(2), "a can is taken");
  const CanAt& c = p.l.cans[2];
  p.st->Stand({c.at.x, c.storey * kHigh, c.at.z}, .4, -.9);
  p.g.Wait(.3);
  CHECK(p.st->Hint() == "put the can down", "it can be put down (%s)", p.st->Hint().c_str());
  p.st->Use();
  p.g.Wait(.2);
  CHECK(p.st->Hint() == "take the can" && p.g.Heard("CanDown") == 1, "and taken again (%s)", p.st->Hint().c_str());
}

TEST(shapes_with_their_light) {
  const std::unique_ptr<Stage> st = Laid(20190512);
  Wants(*st, "at the start", 90);
  Meshes(*st, Layout::Stairs, 40, 5, 340000);
  const mesh::Piece a = st->Part(3, 0), b = st->Part(3, 0);
  bool same = true;
  for (size_t s = 0; s < a.surf.size(); ++s) same = same && a.surf[s].pos == b.surf[s].pos && a.surf[s].sun == b.surf[s].sun && a.surf[s].idx == b.surf[s].idx;
  CHECK(same, "a part is made the same every time");
}

int main(int argc, char** argv) { return RunTests(argc, argv, "yr_level8_tests"); }
