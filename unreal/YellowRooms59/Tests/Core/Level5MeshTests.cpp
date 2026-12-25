// Tests for Level 5's meshes and collision (YRMallMesh): what every plan level has to pass (PlanMeshChecks.h), in each of
// the four ages, and the mall's own: collision that does not age, what grows and what goes, the bars, the gate and the handles.
#include "PlanMeshChecks.h"

#include "Mesh/YRMallMesh.h"

using namespace planchecks;
using namespace yr::mesh;
namespace mall = yr::mall;
namespace plan = yr::plan;

static mall::Level& Map() {
  static mall::Level l;
  static const bool ok = mall::Build(l, 20190513u);
  CHECK(ok, "the game's own level");
  return l;
}
/** What is kept of an age: its collision, the pictures in its floor, how many m2 there are of everything and how many of them glow. */
struct Kept { Built few; std::array<double, kSurfaces> area{}, lit{}; };
static Kept& Keep(int age) { static Kept all[mall::kAges]; return all[age]; }
/** The mall in one age, all of it. Only the one asked for last is held: the first alone fills six gigabytes. */
static const Built& In(int age) {
  static Built one;
  static int is = -1;
  if (is == age) return one;
  one = Built{};
  one.Make(Map().map, [&](int k) { return BuildMallChunk(Map(), k, age); });
  is = age;
  Kept& kept = Keep(age);
  if (kept.few.map) return one;
  kept.few.map = one.map;
  for (const ChunkBuild& c : one.chunks) {
    for (size_t s = 0; s < kSurfaces; ++s) {
      const Buffer& b = c.main.surf[s];
      for (size_t t = 0; t < b.Tris(); ++t) { const std::array<double, 3> n = Facing3(TriAt(b, t)); const double a = std::hypot(n[0], n[1], n[2]) / 2; kept.area[s] += a; kept.lit[s] += a * b.col[b.idx[t * 3] * 4 + 3]; }
    }
    ChunkBuild few;
    few.chunk = c.chunk;
    few.solid = c.solid;
    few.main.surf[static_cast<size_t>(Surface::Inlay)] = Surf(c.main, Surface::Inlay);
    kept.few.chunks.push_back(std::move(few));
  }
  return one;
}
static const Kept& Of(int age) { if (!Keep(age).few.map) In(age); return Keep(age); }
static double Overhead(int age) { // m2 of ceiling that are open to the sky
  double sum = 0;
  for (const mall::Sky& s : Map().skies) if (!s.hole) sum += s.l * s.w;
  if (age < 3) return sum;
  // the torn ones: measured by what is left of their rooms' ceilings is what is tested, so their outline is taken from the panes
  for (const ChunkBuild& c : In(3).chunks) {
    const Buffer& g = Surf(c.main, Surface::WindowGlass);
    for (size_t t = 0; t < g.Tris(); ++t) sum += std::abs(Facing3(TriAt(g, t))[1]) / 2;
  }
  for (const mall::Sky& s : Map().skies) if (!s.hole) sum -= s.l * s.w;
  return sum;
}

/** m2 of a wall that a shop window is let into: what it shows stands behind the wall's face. */
static double LetIn(int side) {
  static const std::vector<double> all = [] {
    const mall::Level& L = Map();
    std::vector<double> open(L.map.sides.size(), 0.0);
    int astray = 0;
    for (const mall::Shut& s : L.shuts) {
      if (s.kind != mall::Closed::Window || s.deep < .04) continue;
      const mall::Pane g = mall::PaneOf(s);
      const P2 right{s.n.z, -s.n.x};
      int on = 0;
      for (size_t k = 0; k < open.size(); ++k) {
        const plan::Side& w = L.map.sides[k];
        if (w.shape != s.shape || w.y0 > 0 || plan::Dot(w.n, s.n) < .9999 || std::abs(plan::Dot(s.at - w.a, w.n)) > 1e-3) continue;
        const P2 e = plan::Unit(w.b - w.a);
        const double a = plan::Dot(s.at + right * g.x0 - w.a, e), b = plan::Dot(s.at + right * g.x1 - w.a, e);
        if (std::min(a, b) < -1e-6 || std::max(a, b) > plan::Length(w.b - w.a) + 1e-6) continue;
        open[k] += (g.x1 - g.x0) * (mall::kPaneHead - mall::kPaneFoot);
        ++on;
      }
      astray += on != 1;
    }
    CHECK(astray == 0, "%d windows are let into no wall, or into two", astray);
    return open;
  }();
  return all[static_cast<size_t>(side)];
}

template <int Age> static void Age_() {
  const Built& all = In(Age);
  std::vector<Surface> needed{Surface::Terrazzo, Surface::Panels, Surface::Foliage, Surface::Goods, Surface::Display, Surface::SignBox, Surface::Inlay, Surface::Poster, Surface::Water, Surface::ConcreteFloor, Surface::BlockWall,
                              Surface::WovenCarpet, Surface::Parquet, Surface::FloorTile, Surface::Tile, Surface::Panelling, Surface::Louvre, Surface::WindowGlass, Surface::Cloth, Surface::Books, Surface::Ground, Surface::Metal};
  if (Age > 1) needed.push_back(Surface::Moss);
  if (Age > 0) needed.push_back(Surface::Timber);
  if (Age == 2) needed.erase(std::find(needed.begin(), needed.end(), Surface::Water)); // the fountains are dry
  constexpr size_t kMost[] = {1600000, 1350000, 730000, 800000}; // the shelves empty as it grows older, and at last green comes up everywhere
  BuffersAndSurfaces(all, yr::Layout::Mall, needed, kMost[Age], 500);
  NothingLiesTwice(all);
  Closed(all, LetIn, Overhead(Age));
  CollisionWhereTheWallsAre(all, [](P2 q) { return Map().map.shapes[static_cast<size_t>(Map().map.FloorAt(q))].kind == mall::WayOut; }); // the escalator
  NothingInTheWayIsAGhost(all, [](P2 q, Surface s) { return s == Surface::Foliage || s == Surface::Bark || Map().map.FloorAt(q) < 0; }); // leaves and twigs give way; what stands in a window is behind its glass
  TwigsGiveWay(all);
  LampsAndLenses(all, .02, .06, [](const plan::Lamp& l) { const size_t k = static_cast<size_t>(&l - Map().map.lamps.data()); return Map().skyOf[k] >= 0 || Map().thingOf[k] >= 0; }); // the day, and what shines of itself
  FoldsAlikeInside(all, 60);
  AChunkIsQuick(all, [&](int k) { return BuildMallChunk(Map(), k, Age); }, Age < 2 ? 80 : 45, Age < 2 ? 500 : 170);
}
TEST(new_) { Age_<0>(); }
TEST(worn) { Age_<1>(); }
TEST(left_behind) { Age_<2>(); }
TEST(in_ruins) { Age_<3>(); }
TEST(each_level_has_its_own) { CHECK(!Used(Surface::Chalk, yr::Layout::Mall) && !Used(Surface::Moss, yr::Layout::School) && !Used(Surface::Terrazzo, yr::Layout::Pipes) && !Used(Surface::Display, yr::Layout::Inn), "surfaces"); }
TEST(light_pool_covers_the_view) { // the lamps of the first ages, and those of the last; those in windows, machines and booths give way to them
  for (int age : {1, 3}) {
    plan::Plan m = Map().map;
    std::vector<plan::Lamp> kept;
    std::vector<int> to(m.lamps.size(), -1);
    for (size_t k = 0; k < m.lamps.size(); ++k) if (m.lamps[k].zone < 3 && ((Map().skyOf[k] >= 0) == (age == 3) || m.lamps[k].zone == 2)) { to[k] = static_cast<int>(kept.size()); kept.push_back(m.lamps[k]); }
    m.lamps = kept;
    for (plan::Chunk& c : m.chunks) { std::vector<int> l; for (int k : c.lamps) if (to[static_cast<size_t>(k)] >= 0) l.push_back(to[static_cast<size_t>(k)]); c.lamps = l; }
    LightPoolCoversTheView(m, 8, 40, 5);
  }
}

TEST(collision_does_not_age) {
  int differ = 0;
  for (size_t k = 0; k < Map().map.chunks.size(); ++k) for (int age = 1; age < mall::kAges; ++age) {
    const std::vector<TurnedBox>& a = Of(0).few.chunks[k].solid, &b = Of(age).few.chunks[k].solid;
    bool same = a.size() == b.size();
    for (size_t i = 0; same && i < a.size(); ++i) same = a[i].x == b[i].x && a[i].z == b[i].z && a[i].turn == b[i].turn && a[i].hx == b[i].hx && a[i].hz == b[i].hz && a[i].y0 == b[i].y0 && a[i].y1 == b[i].y1;
    differ += !same;
  }
  CHECK(differ == 0, "%d chunks collide differently in another age", differ);
}
TEST(furniture_keeps_to_its_place) {
  int out = 0;
  for (const ChunkBuild& c : Of(0).few.chunks) {
    for (const TurnedBox& b : c.solid) for (int k : Map().map.chunks[static_cast<size_t>(c.chunk)].props) { const plan::Prop& p = Map().map.props[static_cast<size_t>(k)]; if (std::hypot(b.x - p.x, b.z - p.z) < 1e-6) out += b.hx > std::max(p.w, p.d) / 2 + .001 || b.hz > std::max(p.w, p.d) / 2 + .001; }
  }
  CHECK(out == 0, "%d boxes are larger than what they stand for", out);
}

static double AreaOf(int age, Surface s) { return Of(age).area[static_cast<size_t>(s)]; }
static double Lit(int age, Surface s) { return Of(age).lit[static_cast<size_t>(s)]; } // m2 that glow
TEST(what_each_age_brings) {
  double goods[4], moss[4], signs[4], shown[4], leaves[4], dark[4];
  for (int a = 0; a < 4; ++a) {
    goods[a] = AreaOf(a, Surface::Goods); moss[a] = Lit(a, Surface::Moss); signs[a] = Lit(a, Surface::SignBox); shown[a] = Lit(a, Surface::Display); leaves[a] = AreaOf(a, Surface::Foliage); dark[a] = AreaOf(a, Surface::HoleDark);
    std::printf("    age %d: goods %.0f m2, moss %.0f, signs that glow %.0f, windows that glow %.0f, leaves %.0f, holes %.0f\n", a, goods[a], moss[a], signs[a], shown[a], leaves[a], dark[a]);
  }
  CHECK(goods[0] > goods[1] && goods[1] > 2 * goods[2] && goods[2] > 2 * goods[3], "the shelves empty");
  CHECK(moss[0] == 0 && moss[1] == 0 && moss[2] > 500 && moss[3] > 4 * moss[2], "it grows over");
  CHECK(signs[0] > signs[1] && signs[1] > 5 * signs[2] && signs[3] == 0 && shown[0] > shown[1] && shown[3] == 0, "the lights go out");
  CHECK(leaves[3] > leaves[0] && dark[0] < dark[1] && dark[1] < dark[2] && dark[2] < dark[3], "leaves and holes");
  // it lies thickest where the day comes in
  double under = 0, away = 0;
  int n = 0, m = 0;
  Rng r(9);
  for (const mall::Sky& s : Map().skies) { under += MossAt(Map(), s.at, 3); ++n; }
  while (m < 3000) { const P2 q{r.Range(2, mall::kWide - 2), r.Range(2, mall::kDeep - 2)}; if (Map().map.FloorAt(q) < 0) continue; double near = 9; for (const mall::Sky& s : Map().skies) near = std::min(near, plan::Length(s.at - q)); if (near < 6) continue; away += MossAt(Map(), q, 3); ++m; }
  std::printf("    moss under the open sky %.2f, away from it %.2f\n", under / n, away / m);
  CHECK(under / n > .75 && away / m > .05 && away / m < .45, "%.2f, %.2f", under / n, away / m);
}
TEST(the_pictures_in_the_floor) { // acorn, sapling, tree, stump, one in each side, and leaves pointing the way things grow older
  const mall::Level& L = Map();
  for (int age : {0, 3}) {
    int seen[8] = {}, wrong = 0;
    for (const ChunkBuild& c : Of(age).few.chunks) {
      const Buffer& b = Surf(c.main, Surface::Inlay);
      for (size_t v = 0; v + 4 <= b.Verts(); v += 4) {
        double u = 0, w = 0, x = 0, z = 0;
        for (size_t k = v; k < v + 4; ++k) { u += b.uv0[k * 2] / 4; w += b.uv0[k * 2 + 1] / 4; x += b.pos[k * 3] / 4; z += b.pos[k * 3 + 2] / 4; }
        const int cell = static_cast<int>(w * kInlayRows) * kInlayCols + static_cast<int>(u * kInlayCols);
        ++seen[cell];
        if (cell > kInlayLeaf) continue;
        // its top: where v is least
        size_t top = v;
        for (size_t k = v; k < v + 4; ++k) if (b.uv0[k * 2 + 1] < b.uv0[top * 2 + 1] - 1e-6f) top = k;
        P2 up{0, 0};
        for (size_t k = v; k < v + 4; ++k) if (std::abs(b.uv0[k * 2 + 1] - b.uv0[top * 2 + 1]) < 1e-5f) up = up + (P2{b.pos[k * 3], b.pos[k * 3 + 2]} - P2{x, z});
        wrong += plan::Cross(P2{x, z} - L.middle, up) <= 0; // round the Well the way angles grow
      }
    }
    std::printf("    %d %d %d %d, %d leaves, %d pieces of the lines\n", seen[0], seen[1], seen[2], seen[3], seen[kInlayLeaf], seen[kInlayStripe]);
    CHECK(wrong == 0 && seen[0] == 1 && seen[1] == 1 && seen[2] == 1 && seen[3] == 1 && seen[kInlayRing] == 4 && seen[kInlayLeaf] > 30 && seen[kInlayStripe] > 100, "%d point the other way", wrong);
  }
}

TEST(what_bars_the_way) {
  const mall::Level& L = Map();
  const Solids solid(Of(0).few);
  for (mall::Bar what : {mall::Bar::Grille, mall::Bar::Roller, mall::Bar::Boards}) {
    const BarBuild b = BuildMallBar(L, what);
    PieceIsSound(b.piece, "bar");
    const mall::Opening& o = what == mall::Bar::Grille ? L.grille : L.shutOff[what == mall::Bar::Boards ? 1 : 0];
    const P2 mid = (o.a + o.b) * .5, across = plan::Left(o.n);
    int open = 0, stuck = 0;
    double x0 = 1e9, x1 = -1e9, y1 = -1e9, deep = 0;
    for (double t = -o.w / 2 - .05; t <= o.w / 2 + .05; t += .02) { const P2 q = mid + across * t; open += !planchecks::In(b.solid, q.x, 1, q.z) && !solid.Has(q.x, 1, q.z); if (std::abs(t) < o.w / 2 - .06) for (double n = -1; n <= 1; n += .1) { const P2 a = q + o.n * n; stuck += solid.Has(a.x, 1, a.z); } }
    for (const Buffer& p : b.piece.surf) for (size_t v = 0; v < p.Verts(); ++v) { const P2 q = P2{p.pos[v * 3], p.pos[v * 3 + 2]} - mid; x0 = std::min(x0, plan::Dot(q, across)); x1 = std::max(x1, plan::Dot(q, across)); deep = std::max(deep, std::abs(plan::Dot(q, o.n))); y1 = std::max<double>(y1, p.pos[v * 3 + 1]); }
    CHECK(open == 0 && stuck == 0, "%d gaps beside it, %d places blocked without it", open, stuck);
    CHECK(x0 > -o.w / 2 - .02 && x1 < o.w / 2 + .02 && x1 - x0 > o.w - .1 && y1 < o.h + .001 && y1 > o.h - .15 && deep < .12, "it reaches from %.2f to %.2f, %.2f high, %.2f deep in an opening of %.2f x %.2f", x0, x1, y1, deep, o.w, o.h);
  }
}
TEST(the_gate) {
  const mall::Level& L = Map();
  const mall::DoorOut& d = L.door;
  const Solids solid(Of(3).few);
  const P2 sill{d.x, d.z}, in{std::cos(d.turn), std::sin(d.turn)}, across = plan::Left(in);
  const DoorLeaf leaf[2] = {BuildMallGate(L, 0), BuildMallGate(L, 1)};
  int open = 0;
  for (double v = -d.w / 2 - .1; v <= d.w / 2 + .1; v += .01) { const P2 q = sill + in * -.04 + across * v; open += !planchecks::In(leaf[0].shut, q.x, 1, q.z, 1e-6) && !planchecks::In(leaf[1].shut, q.x, 1, q.z, 1e-6) && !solid.Has(q.x, 1, q.z) && std::abs(v) < d.w / 2 - .01; }
  CHECK(open == 0, "%d gaps beside the leaves", open);
  for (const DoorLeaf& l : leaf) {
    PieceIsSound(l.piece, "leaf");
    const double side = plan::Dot(P2{l.x, l.z} - sill, across), to = side > 0 ? -1 : 1;
    double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
    for (const Buffer& b : l.piece.surf) for (size_t v = 0; v < b.Verts(); ++v) { const double x = to * plan::Dot(P2{b.pos[v * 3], b.pos[v * 3 + 2]}, across); x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min<double>(y0, b.pos[v * 3 + 1]); y1 = std::max<double>(y1, b.pos[v * 3 + 1]); }
    CHECK(std::abs(std::abs(side) - d.w / 2) < 1e-6 && x0 > 0 && x0 < .02 && x1 < d.w / 2 && x1 > d.w / 2 - .02 && y0 >= 0 && y0 < .03 && y1 < d.h && y1 > d.h - .03, "leaf at %.2f: %.3f to %.3f, %.3f to %.3f", side, x0, x1, y0, y1);
    const double a = l.swing * 80 * kPi / 180;
    const P2 e = across * to, tip = P2{l.x, l.z} + P2{e.x * std::cos(a) - e.z * std::sin(a), e.x * std::sin(a) + e.z * std::cos(a)} * (d.w / 2);
    CHECK(plan::Dot(tip - sill, in) > .6, "it opens towards what is behind it");
  }
  // free as far as where the level ends, then steps that lead up
  for (double u = .3; u < 2.1; u += .1) for (double v : {-.6, 0.0, .6}) { const P2 q = sill + in * u + across * v; CHECK(L.map.FloorAt(q) >= 0 && !solid.Has(q.x, 1, q.z), "blocked %.1f m behind the gate", u); }
  CHECK(mall::PastDoor(L, (sill + in * 1.5).x, (sill + in * 1.5).z), "the level ends before the steps");
  double last = 0;
  for (double u = 2.65; u < 6; u += .3) { const P2 q = sill + in * u; double top = 0; for (double y = .05; y < 4; y += .05) if (solid.Has(q.x, y, q.z)) top = y; CHECK(top > last && top - last < .3, "a step from %.2f to %.2f m", last, top); last = top; }
  // the bolts stand before the leaves, and rise when they are drawn
  for (double a : {0.0, 1.0}) for (double b : {0.0, 1.0}) {
    const Piece p = BuildMallBolts(L, a, b);
    PieceIsSound(p, "bolts");
    double foot[2] = {9, 9};
    const Buffer& g = Surf(p, Surface::Gloss);
    for (size_t v = 0; v < g.Verts(); ++v) {
      const P2 q = P2{g.pos[v * 3], g.pos[v * 3 + 2]} - sill;
      CHECK(plan::Dot(q, in) < -.06 && plan::Dot(q, in) > -.34, "%.2f m before the gate", plan::Dot(q, in));
      if (g.col[v * 4] > .6f) { const int k = plan::Dot(q, across) > 0; foot[k] = std::min<double>(foot[k], g.pos[v * 3 + 1]); }
    }
    // the first of them is on the left, seen from the Well
    CHECK(std::abs(foot[0] - (.012 + .58 * a)) < .001 && std::abs(foot[1] - (.012 + .58 * b)) < .001, "%.2f %.2f", foot[0], foot[1]);
  }
}
TEST(the_handles_themselves) {
  const mall::Level& L = Map();
  for (int w = 0; w < 2; ++w) for (int age : {0, 1, 2, 3}) for (double t : {0.0, .5, 1.0}) {
    const Piece p = BuildMallHandle(L, w, t, age);
    PieceIsSound(p, "handle");
    const mall::V3 at = mall::PlaceOf(L, w);
    double near = 9, out = 0, back = 0, wide = 0;
    for (const Buffer& b : p.surf) for (size_t v = 0; v < b.Verts(); ++v) {
      const P2 q = P2{b.pos[v * 3], b.pos[v * 3 + 2]} - P2{L.handle[w].x, L.handle[w].z};
      out = std::max(out, plan::Dot(q, L.handle[w].n)); back = std::min(back, plan::Dot(q, L.handle[w].n)); wide = std::max(wide, std::abs(plan::Cross(q, L.handle[w].n)));
      near = std::min(near, std::hypot(b.pos[v * 3] - at.x, b.pos[v * 3 + 1] - at.y, b.pos[v * 3 + 2] - at.z));
    }
    CHECK(near < .12 && out < .25 && back > -.02 && wide < .40, "handle %d turned %.1f: %.2f m from where it is taken hold of, %.2f out, %.2f wide", w, t, near, out, wide);
    const float g = Surf(p, Surface::Metal).col[1] / Surf(p, Surface::Metal).col[0];
    CHECK((g < .7f) == (age >= 2), "rust shows from the third age on");
  }
}

int main(int argc, char** argv) { return RunTests(argc, argv, "yr_level5_mesh_tests"); }
