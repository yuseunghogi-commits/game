// Tests for Level 7's meshes and collision (YRPoolsMesh): what every plan level has to pass (PlanMeshChecks.h), and the
// baths' own: the floors at two heights and what carries them, the water and the ripples it holds, the edges of
// the basins, the windows and how surfaces lie to the sun, and the steps that lead on.
#include "PlanMeshChecks.h"

#include "Core/YRSchool.h"
#include "Mesh/YRPoolsMesh.h"

using namespace planchecks;
using namespace yr::mesh;
namespace pools = yr::pools;
namespace school = yr::school;
namespace plan = yr::plan;

struct Sample { pools::Level level; Built built; std::vector<TurnedBox> ground; };
static ChunkBuild Make(int k);
static Sample& The() {
  static Sample s;
  if (s.built.map) return s;
  CHECK(pools::Build(s.level, 20190513u), "the game's own level");
  s.built.map = &s.level.map;
  s.built.Make(s.level.map, Make);
  s.ground = PoolsGround(s.level);
  return s;
}
static ChunkBuild Make(int k) { return BuildPoolsChunk(The().level, k); }
static double Foot(int shape) { const double y = The().level.floor[static_cast<size_t>(shape)]; return y < pools::kWater ? pools::kWater - .02 : y; }
static double Glass(int side) { // m2 of windows in a wall
  static std::map<int, double> of;
  const pools::Level& L = The().level;
  if (of.empty()) for (const pools::Window& w : L.windows) {
    int at = -1;
    for (int k : L.map.chunks[static_cast<size_t>(L.map.ChunkOf(w.shape))].sides) { const plan::Side& s = L.map.sides[static_cast<size_t>(k)]; const double t = plan::Dot(w.at - s.a, plan::Unit(s.b - s.a)); if (s.shape == w.shape && s.y0 <= 0 && plan::Dot(s.n, w.n) > .9999 && std::abs(plan::Dot(w.at - s.a, s.n)) < 1e-3 && t > 0 && t < plan::Length(s.b - s.a)) at = k; }
    CHECK(at >= 0, "a window without a wall");
    of[at] += w.count * school::kPane * (w.head - school::kSill);
  }
  const plan::Side& s = L.map.sides[static_cast<size_t>(side)];
  const int beyond = L.map.TopAt((s.a + s.b) * .5 - s.n * .02), column = beyond >= 0 ? L.columnOf[static_cast<size_t>(beyond)] : -1;
  if (column >= 0 && L.columns[static_cast<size_t>(column)].sides != 4) return plan::Length(s.b - s.a) * (s.y1 - Foot(s.shape)); // a round column covers it: see below
  const auto it = of.find(side);
  return it == of.end() ? 0 : it->second;
}
static bool Soft(int kind) { return kind == static_cast<int>(pools::Thing::Tube) || kind == static_cast<int>(pools::Thing::Rope) || kind == static_cast<int>(pools::Thing::Board); }

TEST(buffers_and_surfaces) {
  BuffersAndSurfaces(The().built, yr::Layout::Pools, {Surface::PoolTile, Surface::Mosaic, Surface::Ripple, Surface::WindowGlass, Surface::Gloss, Surface::Plaster, Surface::Cloth, Surface::Wood, Surface::Louvre, Surface::ShadeGlass}, 44000, 1500);
}
TEST(nothing_lies_twice) { NothingLiesTwice(The().built); }
TEST(floors_ceilings_and_walls_closed) { Closed(The().built, Glass, 0, nullptr, Foot); }
TEST(collision_where_the_walls_are) { CollisionWhereTheWallsAre(The().built); }
TEST(nothing_in_the_way_is_a_ghost) {
  const pools::Level& L = The().level;
  NothingInTheWayIsAGhost(The().built, [&](P2 q, Surface s) { // what is afloat
    for (const plan::Prop& p : L.map.props) if (Soft(p.kind) && plan::Inside(p.Foot(.1), q)) return true;
    if (s == Surface::PoolTile || s == Surface::Mosaic) for (const pools::Opening& o : L.openings) if (o.rise > 0 && plan::Inside(plan::Strip(o.a - o.n * .02, o.b + o.n * .02, o.w + .3), q)) return true; // the round head of a doorway, over 1.6 m
    return false;
  });
}
TEST(lamps_and_lenses) { LampsAndLenses(The().built, .01, .10, [](const plan::Lamp& l) { return l.side; }); }
TEST(folded_passages_alike_inside) { FoldsAlikeInside(The().built, 60); }
TEST(light_pool_covers_the_view) { LightPoolCoversTheView(The().level.map, 9, 40, 4); }
TEST(a_chunk_is_quick) { AChunkIsQuick(The().built, Make); }

/** Wherever one stands, on dry floor, on a step, on the bottom of the water, there is something to stand on, and at the height the map says. */
TEST(one_stands_where_the_map_says) {
  const Sample& s = The();
  const pools::Level& L = s.level;
  std::vector<std::vector<const TurnedBox*>> cell(Solids::n * Solids::n);
  const auto Add = [&](const TurnedBox& b) {
    if (b.y1 > .03 || std::abs(b.y0 - pools::kBed) < 1e-6) return; // a wall, a column, a thing or a rail
    const double r = std::hypot(b.hx, b.hz);
    for (int j = std::max(0, static_cast<int>((b.z - r) / 4)); j <= std::min(Solids::n - 1, static_cast<int>((b.z + r) / 4)); ++j) for (int i = std::max(0, static_cast<int>((b.x - r) / 4)); i <= std::min(Solids::n - 1, static_cast<int>((b.x + r) / 4)); ++i) cell[static_cast<size_t>(j) * Solids::n + static_cast<size_t>(i)].push_back(&b);
  };
  for (const ChunkBuild& c : s.built.chunks) for (const TurnedBox& b : c.solid) Add(b);
  for (const TurnedBox& b : s.ground) Add(b);
  const auto Under = [&](P2 q, double grow = 0) {
    double top = -100;
    for (const TurnedBox* b : cell[static_cast<size_t>(q.z / 4) * Solids::n + static_cast<size_t>(q.x / 4)]) if (In(*b, q.x, b->y1, q.z, grow)) top = std::max(top, b->y1);
    return top;
  };
  Rng r(11);
  int tried = 0, wrong = 0, near = 0, stairs = 0;
  const auto Look = [&](P2 q) {
    const double y = L.FloorHeight(q);
    if (y > 1 || L.map.Clear(q, .25) < .22) return; // no body is ever closer to a wall than its own half width
    ++tried;
    const double got = Under(q);
    if (std::abs(got - y) < .025 || (got < y && std::abs(Under(q, .06) - y) < .025)) return; // a joint narrower than a foot is none
    bool edge = false; // slanting and round edges are carried by upright boxes, to a hand's breadth
    for (int k = 0; k < 12 && !edge; ++k) { const double a = k * kPi / 6; const double o = L.FloorHeight(q + P2{std::cos(a), std::sin(a)} * .16); edge = std::abs(o - got) < .025; }
    if (edge) { ++near; return; }
    if (wrong++ < 8) std::printf("      at %.2f %.2f, on floor of kind %d, one stands at %.2f and not at %.2f\n", q.x, q.z, L.map.shapes[static_cast<size_t>(L.map.FloorAt(q))].kind, got, y);
  };
  for (int k = 0; k < 60000; ++k) { const double x = r.Range(1, L.map.w - 1), z = r.Range(1, L.map.d - 1); Look({x, z}); }
  for (const pools::Flight& f : L.flights) for (int k = 0; k < f.count; ++k) for (double t : {-.8, -.3, .3, .8}) { ++stairs; Look(f.at + f.n * ((k + .5) * f.run) + plan::Left(f.n) * (f.w / 2 * t)); }
  for (const pools::Edge& e : L.edges) for (double t : {.2, .5, .8}) for (double o : {-.2, .2}) Look(e.a + (e.b - e.a) * t + e.n * o);
  const P2 in{std::cos(L.door.turn), std::sin(L.door.turn)}, at{L.door.x, L.door.z};
  for (int k = 0; k < pools::kDown; ++k) for (double t : {-.9, 0.0, .9}) {
    const P2 q = at + in * ((k + .5) * pools::kDownRun) + plan::Left(in) * t;
    CHECK(std::abs(Under(q) - (pools::kBed - pools::kRise * (k + 1))) < 1e-6 && std::abs(L.FloorHeight(q) - Under(q)) < 1e-6, "step %d on: %.2f, the map says %.2f", k, Under(q), L.FloorHeight(q));
  }
  std::printf("    %d places stood on, %d of them on steps; %d within a hand of an edge that is not where the map has it\n", tried, stairs, near);
  CHECK(tried > 40000 && wrong == 0 && near < tried / 60, "%d of %d places are at another height, %d near an edge", wrong, tried, near);
}

/** Water wherever the floor lies lower, once, level, and every step above it shown. */
TEST(water_over_every_low_floor) {
  const Sample& s = The();
  const pools::Level& L = s.level;
  double water = 0, treads = 0, wantWater = 0, wantTreads = 0;
  int level = 0;
  size_t corners = 0;
  std::set<int> heights;
  for (size_t k = 0; k < L.map.shapes.size(); ++k) if (!L.map.shapes[k].solid) for (const Poly& p : L.map.Showing(static_cast<int>(k))) {
    if (L.floor[k] < pools::kWater) wantWater += plan::Area(p);
    else if (L.floor[k] < 0) { wantTreads += plan::Area(p); heights.insert(static_cast<int>(std::lround(L.floor[k] * 1000))); }
  }
  for (const ChunkBuild& c : s.built.chunks) for (int k = 0; k < kSurfaces; ++k) {
    const Buffer& b = c.main.surf[k];
    const bool wet = static_cast<Surface>(k) == Surface::Ripple;
    if (wet) corners += b.Verts();
    for (size_t t = 0; t < b.Tris(); ++t) {
      const Tri q = TriAt(b, t);
      if (b.nrm[b.idx[t * 3] * 3 + 1] < .999) { level += wet; continue; }
      const std::array<double, 3> n = Facing3(q);
      const double a = std::hypot(n[0], n[1], n[2]) / 2;
      if (wet) { water += a; for (int i = 0; i < 3; ++i) level += std::abs(q.p[i][1] - pools::kWater) > 1e-6; }
      else if (heights.count(static_cast<int>(std::lround(q.p[0][1] * 1000)))) treads += a;
    }
  }
  std::printf("    %.0f m2 of water in %zu corners, %.0f m2 of steps above it\n", water, corners, treads);
  CHECK(level == 0, "%d corners of it are not level", level);
  CHECK(std::abs(water - wantWater) < wantWater * 5e-4, "%.1f m2 of water for %.1f", water, wantWater);
  CHECK(std::abs(treads - wantTreads) < wantTreads * .01, "%.1f m2 of steps for %.1f", treads, wantTreads);
}

/** What a corner of the water holds is what the level says of the ripples there: which way, how high, how far they have come. */
TEST(water_carries_the_ripples) {
  const Sample& s = The();
  const pools::Level& L = s.level;
  int bad = 0, tried = 0, moving = 0, second = 0, turned = 0, faint = 0;
  for (const ChunkBuild& c : s.built.chunks) {
    const Buffer& b = Surf(c.main, Surface::Ripple);
    for (size_t t = 0; t < b.Tris(); t += 13) {
      const Tri q = TriAt(b, t);
      const P2 m{(q.p[0][0] + q.p[1][0] + q.p[2][0]) / 3, (q.p[0][2] + q.p[1][2] + q.p[2][2]) / 3};
      const int at = L.map.FloorAt(m);
      if (at < 0) continue;
      const int w = L.waterOf[static_cast<size_t>(at)];
      double way[4] = {0, 0, 0, 0};
      for (int k = 0; k < 3; ++k) {
        const uint32_t v = b.idx[t * 3 + static_cast<size_t>(k)];
        const P2 corner{b.pos[v * 3], b.pos[v * 3 + 2]};
        const pools::Ripples r = pools::At(L, w, corner + plan::Unit(m - corner) * .01); // on the very edge nothing can be said of what is seen
        const double want[4] = {r.first.way.x * r.first.high, r.first.way.z * r.first.high, r.second.way.x * r.second.high, r.second.way.z * r.second.high};
        ++tried;
        bool off = false;
        for (int i = 0; i < 4; ++i) { const double got = b.col[v * 4 + static_cast<size_t>(i)] * 2 - 1; faint += std::abs(got - want[i]) > .02; way[i] += got / 3; }
        if (r.first.high > .02) { ++moving; off = off || std::abs(b.uv0[v * 2] * kRippleRepeat - r.first.gone) > .035; }
        if (r.second.high > .02) { ++second; off = off || std::abs(b.uv0[v * 2 + 1] * kRippleRepeat - r.second.gone) > .035; }
        if (off && bad++ < 5) std::printf("      at %.2f %.2f: %.2f %.2f after %.2f m, the level says %.2f %.2f after %.2f\n", b.pos[v * 3], b.pos[v * 3 + 2], b.col[v * 4] * 2 - 1, b.col[v * 4 + 1] * 2 - 1, b.uv0[v * 2] * kRippleRepeat, want[0], want[1], r.first.gone);
      }
      // the crests stand across the way: what lies further along it was reached later
      const double strong = std::hypot(way[0], way[1]);
      if (strong < .3) continue;
      const P2 to{way[0] / strong, way[1] / strong};
      double lo = 1e9, hi = -1e9, glo = 0, ghi = 0;
      for (int k = 0; k < 3; ++k) { const uint32_t v = b.idx[t * 3 + static_cast<size_t>(k)]; const double u = plan::Dot(P2{b.pos[v * 3], b.pos[v * 3 + 2]}, to), g = b.uv0[v * 2] * kRippleRepeat; if (u < lo) { lo = u; glo = g; } if (u > hi) { hi = u; ghi = g; } }
      if (hi - lo > .15) turned += ghi - glo < (hi - lo) * .4;
    }
  }
  std::printf("    %d corners looked at, %d with ripples, %d with a second set; %d places where they do not run as they stand\n", tried, moving, second, turned);
  CHECK(bad < tried / 300 && faint < tried / 40 && tried > 100000 && moving > tried / 2 && second > 2000, "%d of %d corners say something else, %d are weaker or stronger", bad, tried, faint);
  CHECK(turned < tried / 300, "%d places where the ripples do not run the way they are carried", turned);
}

/** The shaft of a round column stands round it, from the floor or the water to the ceiling. */
TEST(round_columns_are_whole) {
  const Sample& s = The();
  const pools::Level& L = s.level;
  int bad = 0, round = 0;
  std::vector<std::vector<const pools::Column*>> of(s.built.chunks.size());
  for (const pools::Column& c : L.columns) if (c.sides != 4) of[static_cast<size_t>(L.map.ChunkOf(c.shape))].push_back(&c);
  for (const ChunkBuild& c : s.built.chunks) for (const pools::Column* o : of[static_cast<size_t>(c.chunk)]) {
    ++round;
    double area = 0, lo = 1e9, hi = -1e9, off = 0;
    const double r = o->r / std::cos(kPi / o->sides), foot = Foot(o->shape), top = L.map.shapes[static_cast<size_t>(o->shape)].height;
    for (int k = 0; k < kSurfaces; ++k) {
      const Buffer& b = c.main.surf[k];
      if (static_cast<Surface>(k) != Surface::PoolTile && static_cast<Surface>(k) != Surface::Mosaic) continue;
      for (size_t t = 0; t < b.Tris(); ++t) {
        const Tri q = TriAt(b, t);
        bool on = true;
        for (int i = 0; i < 3 && on; ++i) on = std::abs(std::hypot(q.p[i][0] - o->at.x, q.p[i][2] - o->at.z) - r) < .014;
        if (!on || std::abs(b.nrm[b.idx[t * 3] * 3 + 1]) > .1) continue;
        const std::array<double, 3> n = Facing3(q);
        area += std::hypot(n[0], n[1], n[2]) / 2;
        for (int i = 0; i < 3; ++i) { lo = std::min(lo, q.p[i][1]); hi = std::max(hi, q.p[i][1]); off = std::max(off, plan::Dot(P2{q.p[i][0], q.p[i][2]} - o->at, P2{b.nrm[b.idx[t * 3 + static_cast<size_t>(i)] * 3], b.nrm[b.idx[t * 3 + static_cast<size_t>(i)] * 3 + 2]}) < r * .9 ? 1.0 : 0.0); }
      }
    }
    const double want = 2 * kPi * r * (top - foot);
    const bool ok = std::abs(area - want) < want * .03 && std::abs(lo - foot) < 1e-4 && std::abs(hi - top) < 1e-4 && off == 0;
    if (!ok && bad++ < 5) std::printf("      column at %.2f %.2f: %.2f m2 of %.2f, %.2f to %.2f\n", o->at.x, o->at.z, area, want, lo, hi);
  }
  CHECK(round > 1000 && bad == 0, "%d of %d round columns are not whole", bad, round);
}

/** Between a dry floor and the water there is a wall, down into it. */
TEST(edges_have_a_face) {
  const Sample& s = The();
  const pools::Level& L = s.level;
  int open = 0, looked = 0;
  std::multimap<int, std::pair<int, size_t>> by; // upright triangles that begin under the water, by place
  for (const ChunkBuild& c : s.built.chunks) { const Buffer& b = Surf(c.main, Surface::Mosaic); for (size_t t = 0; t < b.Tris(); ++t) { const Tri q = TriAt(b, t); double lo = 1e9, hi = -1e9; for (int k = 0; k < 3; ++k) { lo = std::min(lo, q.p[k][1]); hi = std::max(hi, q.p[k][1]); } if (lo < pools::kWater && hi > -.01 && hi < .01) by.insert({static_cast<int>(q.p[0][0]) * 1000 + static_cast<int>(q.p[0][2]), {c.chunk, t}}); } }
  for (const pools::Edge& e : L.edges) {
    ++looked;
    bool found = false;
    for (P2 q : {e.a, e.b}) for (int i = -1; i <= 1; ++i) for (int j = -1; j <= 1; ++j) {
      const auto here = by.equal_range((static_cast<int>(q.x) + i) * 1000 + static_cast<int>(q.z) + j);
      for (auto it = here.first; it != here.second && !found; ++it) {
        const Buffer& b = Surf(s.built.chunks[static_cast<size_t>(it->second.first)].main, Surface::Mosaic);
        const Tri t = TriAt(b, it->second.second);
        const uint32_t v = b.idx[it->second.second * 3];
        bool on = plan::Dot(P2{b.nrm[v * 3], b.nrm[v * 3 + 2]}, e.n) > .999;
        for (int k = 0; k < 3 && on; ++k) on = plan::SegmentDistance({t.p[k][0], t.p[k][2]}, e.a, e.b) < .005;
        found = on;
      }
    }
    if (!found && open++ < 5) std::printf("      nothing under the edge at %.2f %.2f to %.2f %.2f\n", e.a.x, e.a.z, e.b.x, e.b.z);
  }
  CHECK(looked > 1000 && open == 0, "%d of %d edges are open below", open, looked);
}

TEST(windows_lie_in_their_walls) {
  const pools::Level& L = The().level;
  int thin = 0, panes = 0;
  for (const pools::Window& w : L.windows) for (int i = 0; i < w.count; ++i) for (double e : {-.72, -.35, 0.0, .35, .72}) {
    ++panes;
    const P2 q = w.at + plan::Left(w.n) * ((i - (w.count - 1) / 2.0) * school::kPitch + e);
    const int in = L.map.FloorAt(q + w.n * .02);
    thin += L.map.FloorAt(q - w.n * .078) >= 0 || in < 0 || L.map.shapes[static_cast<size_t>(w.shape)].height < w.head + .05;
  }
  CHECK(thin == 0, "%d of %d places have no wall behind them", thin, panes);
}

/** Every corner knows its place before the windows of its hall, and the sum the material does with that is the one of the level. */
TEST(surfaces_know_the_sun) {
  const Sample& s = The();
  int bad = 0, sunny = 0, lit = 0, panes = 0, sizes = 0, behind = 0;
  const school::Sun sun = pools::Day();
  std::multimap<int, int> rows; // by place, a metre at a time
  for (size_t i = 0; i < s.level.windows.size(); ++i) for (int e : {-1, 0, 1}) rows.insert({static_cast<int>(s.level.windows[i].at.x) + e, static_cast<int>(i)});
  for (const ChunkBuild& c : s.built.chunks) for (int k = 0; k < kSurfaces; ++k) {
    const Buffer& b = c.main.surf[k];
    if (!Sunlit(static_cast<Surface>(k))) continue;
    sizes += b.sun.size() != b.Verts() * 4;
    if (b.sun.size() != b.Verts() * 4) continue;
    for (size_t v = 0; v < b.Verts(); v += 7) {
      const float* t = &b.sun[v * 4];
      const double code = std::hypot(t[2], t[3]);
      if (code == 0) continue;
      if (code < .5) { ++bad; continue; }
      int count = 0;
      double head = 0;
      SunDecode(code, count, head);
      const P2 n{t[2] / code, t[3] / code};
      if (static_cast<Surface>(k) == Surface::WindowGlass) { ++panes; continue; }
      behind += t[1] < -.25;
      ++sunny;
      const P2 q{b.pos[v * 3], b.pos[v * 3 + 2]}, at = q - plan::Left(n) * t[0] - n * t[1]; // the row it names is there
      bool found = false;
      const auto here = rows.equal_range(static_cast<int>(at.x));
      for (auto i = here.first; i != here.second && !found; ++i) {
        const pools::Window& w = s.level.windows[static_cast<size_t>(i->second)];
        found = std::hypot(w.at.x - at.x, w.at.z - at.z) < .01 && w.count == count && w.sun && std::abs(head - w.head) < 1e-9 && plan::Dot(w.n, n) > .9999;
      }
      if (!found && bad++ % 4000 == 0) std::printf("      %s at %.2f %.2f %.2f says %.2f %.2f, %d windows to %.2f, normal %.3f %.3f\n", SurfaceName(static_cast<Surface>(k)), q.x, b.pos[v * 3 + 1], q.z, t[0], t[1], count, head, n.x, n.z);
      lit += school::SunThrough(t[0], t[1], b.pos[v * 3 + 1], n, count, head, sun) > .5;
    }
  }
  std::printf("    %d corners in sunny halls looked at, %d of them in the sun; %d of panes\n", sunny, lit, panes);
  CHECK(sizes == 0 && bad == 0 && behind == 0 && sunny > 50000 && lit > 2000 && panes > 500, "%d buffers without, %d wrong, %d behind their windows, %d %d %d", sizes, bad, behind, sunny, lit, panes);
}

int main(int argc, char** argv) { return RunTests(argc, argv, "yr_level7_mesh_tests"); }
