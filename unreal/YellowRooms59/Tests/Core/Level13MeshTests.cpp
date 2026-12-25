// Tests for Level 13's meshes and collision (YRCourtMesh): what every plan level has to pass (PlanMeshChecks.h), and the
// court's own: the windows of four storeys, that nobody gets through one, and what the ones with scenes show: that it
// stays in its niche, leaves no gap to look through, looks as deep as it says, and that what was done there can be seen.
#include "PlanMeshChecks.h"

#include "Mesh/YRCourtMesh.h"

using namespace planchecks;
using namespace yr::mesh;
namespace court = yr::court;
namespace plan = yr::plan;

struct Sample { court::Level level; Built built; };
static ChunkBuild Make(int k);
static Sample& The() {
  static Sample s;
  if (s.built.map) return s;
  CHECK(court::Build(s.level, 20190513u), "the game's own level");
  s.built.map = &s.level.map;
  s.built.Make(s.level.map, Make);
  return s;
}
static ChunkBuild Make(int k) { return BuildCourtChunk(The().level, k); }
static int KindAt(P2 q) { const int s = The().level.map.FloorAt(q); return s < 0 ? -1 : The().level.map.shapes[static_cast<size_t>(s)].kind; }
static double Foot(int shape) { return The().level.floor[static_cast<size_t>(shape)]; }
static double Glass(int side) { // m2 of windows in a wall
  static std::map<int, double> of;
  const court::Level& L = The().level;
  if (of.empty()) for (size_t c = 0; c < L.map.chunks.size(); ++c) for (int k : L.map.chunks[c].sides) {
    const plan::Side& s = L.map.sides[static_cast<size_t>(k)];
    if (s.y0 < 1) continue;
    for (const court::Bay& b : L.bays) if (plan::Dot(b.n, s.n) > .9 && std::abs(plan::Dot((s.a + s.b) * .5 - b.at, b.n)) < .05 && std::abs(plan::Dot((s.a + s.b) * .5 - b.at, plan::Left(b.n))) < court::kPaneW / 2) of[k] = 3 * plan::Length(s.b - s.a) * (court::kHead - court::kSillHigh);
  }
  const auto it = of.find(side);
  return it == of.end() ? 0 : it->second;
}

TEST(buffers_and_surfaces) {
  BuffersAndSurfaces(The().built, yr::Layout::Court, {Surface::LimeWall, Surface::MossBed, Surface::Drape, Surface::Moss, Surface::Paving, Surface::Wood, Surface::Plaster, Surface::BellPaper, Surface::Tile, Surface::PeelPaint, Surface::Panelling, Surface::Parquet, Surface::WovenCarpet, Surface::FloorTile, Surface::ConcreteFloor, Surface::ShadeGlass, Surface::Cloth, Surface::Gloss, Surface::Foliage, Surface::Crown, Surface::Bark, Surface::Stain}, 310000, 700);
}
TEST(nothing_lies_twice) { NothingLiesTwice(The().built); }
TEST(floors_ceilings_and_walls_closed) { Closed(The().built, Glass, 0, [](int s) { return The().level.map.shapes[static_cast<size_t>(s)].kind == court::Niche ? Walled::Bare : Walled::Room; }, Foot); }
TEST(collision_where_the_walls_are) { const auto window = [](P2 q) { const int k = KindAt(q); return k == court::Sill || k == court::Niche; }; CollisionWhereTheWallsAre(The().built, window, window); }
TEST(nothing_in_the_way_is_a_ghost) { 
  NothingInTheWayIsAGhost(The().built, [](P2 q, Surface s) { // moss may be walked on, and leaves brushed aside
    if (s == Surface::Foliage || s == Surface::Crown) return true;
    if (s == Surface::MossBed) for (const plan::Prop& p : The().level.map.props) if (p.kind == static_cast<int>(court::Thing::Heap) && plan::Inside(p.Foot(.2), q)) return true;
    return false;
  });
}
TEST(lamps_and_lenses) { LampsAndLenses(The().built, .01, .08, [](const plan::Lamp& l) { return l.side || l.zone == 3; }); }
TEST(folded_passages_alike_inside) { FoldsAlikeInside(The().built, 60); }
TEST(light_pool_covers_the_view) { LightPoolCoversTheView(The().level.map, 9, 40, 4); }
TEST(a_chunk_is_quick) { AChunkIsQuick(The().built, Make, 45, 300); } // the swell of the moss is felt out point by point

/** What grows at the walls and up them leaves every window to be looked into, and every gate to be gone through. */
TEST(plants_leave_windows_and_gates_free) {
  const Sample& s = The();
  std::map<std::pair<int, int>, std::vector<const court::Bay*>> near;
  const auto cell = [](double v) { return static_cast<int>(std::floor(v / 4)); };
  for (const court::Bay& b : s.level.bays) near[{cell(b.at.x), cell(b.at.z)}].push_back(&b);
  int before = 0, across = 0;
  size_t leaves = 0, climbing = 0;
  for (const ChunkBuild& c : s.built.chunks) for (Surface what : {Surface::Foliage, Surface::Crown}) {
    const Buffer& b = c.main.surf[static_cast<size_t>(what)];
    leaves += b.Verts();
    for (size_t k = 0; k < b.Verts(); ++k) {
      const P2 q{b.pos[k * 3], b.pos[k * 3 + 2]};
      const double y = b.pos[k * 3 + 1], up = std::fmod(std::max(0.0, y), court::kStorey);
      climbing += what == Surface::Crown && y > 2;
      for (int i = -1; i < 2; ++i) for (int j = -1; j < 2; ++j) {
        const auto at = near.find({cell(q.x) + i, cell(q.z) + j});
        if (at == near.end()) continue;
        for (const court::Bay* o : at->second) {
          const P2 d = q - o->at;
          const double x = std::abs(plan::Dot(d, plan::Left(o->n))), z = plan::Dot(d, o->n);
          if (z < -.3 || z > .7) continue;
          if (o->what == court::Pane::Gate && y < 2.3) across += x < .55; // a leaf's tip at its side is in nobody's way
          else before += x < court::kPaneW / 2 - .15 && up > court::kSillHigh + .10 && up < court::kHead - .10;
        }
      }
    }
  }
  std::printf("    %zu corners of leaves, %zu of them high up on the walls\n", leaves, climbing);
  CHECK(leaves > 20000 && climbing > 1000, "%zu corners of leaves, %zu high up", leaves, climbing);
  CHECK(before == 0 && across == 0, "%d corners of leaves before windows, %d in gates", before, across);
}

/** Boxes in every window of the ground floor, and none in a gate. */
TEST(nobody_gets_through_a_window) {
  const Sample& s = The();
  const Solids solid(s.built);
  int open = 0, shut = 0, gates = 0;
  for (const court::Bay& b : s.level.bays) {
    const P2 e = plan::Left(b.n);
    if (b.what == court::Pane::Gate) { ++gates; for (double t : {-.5, 0.0, .5}) for (double y : {.3, 1.0, 2.0}) shut += solid.Has(b.at.x - b.n.x * .18 + e.x * t, y, b.at.z - b.n.z * .18 + e.z * t); continue; }
    for (double t : {-.7, -.3, 0.0, .3, .7}) for (double y : {.1, .5, 1.0, 1.7, 2.4}) open += !solid.Has(b.at.x - b.n.x * .08 + e.x * t, y, b.at.z - b.n.z * .08 + e.z * t);
  }
  CHECK(open == 0 && shut == 0 && gates > 40, "%d places in windows to walk through, %d in %d gates not to", open, shut, gates);
}

// ------------------------------------------------------------------ looking at it
struct Seen { double far = 1e9; int surface = -1; bool front = true, side = false; float r = 0, g = 0, b = 0, a = 0; };
static Seen Look(const Piece& p, const double (&eye)[3], const double (&d)[3]) {
  Seen best;
  for (int s = 0; s < kSurfaces; ++s) {
    if (static_cast<Surface>(s) == Surface::Glass) continue; // one sees through it
    const Buffer& b = p.surf[s];
    for (size_t t = 0; t < b.Tris(); ++t) {
      const Tri q = TriAt(b, t);
      const std::array<double, 3> n = Facing3(q);
      const double nd = n[0] * d[0] + n[1] * d[1] + n[2] * d[2];
      if (std::abs(nd) < 1e-14) continue;
      const double h = (n[0] * (q.p[0][0] - eye[0]) + n[1] * (q.p[0][1] - eye[1]) + n[2] * (q.p[0][2] - eye[2])) / nd;
      if (h <= 1e-6 || h >= best.far + (nd < 0 && !best.front ? 1e-6 : 0)) continue; // of two sides of one cloth the front counts
      const double m[3] = {eye[0] + d[0] * h, eye[1] + d[1] * h, eye[2] + d[2] * h};
      bool in = true;
      for (int i = 0; i < 3 && in; ++i) {
        const double* u = q.p[i], *v = q.p[(i + 1) % 3];
        const double ex[3] = {v[0] - u[0], v[1] - u[1], v[2] - u[2]}, w[3] = {m[0] - u[0], m[1] - u[1], m[2] - u[2]};
        in = (ex[1] * w[2] - ex[2] * w[1]) * n[0] + (ex[2] * w[0] - ex[0] * w[2]) * n[1] + (ex[0] * w[1] - ex[1] * w[0]) * n[2] >= -1e-12;
      }
      if (!in) continue;
      if (nd >= 0 && best.front && best.surface >= 0 && h > best.far - 1e-6) continue;
      const float* c = &b.col[b.idx[t * 3] * 4];
      best = {h, s, nd < 0, false, c[0], c[1], c[2], c[3]};
    }
  }
  return best;
}
/** A stage in its own frame: x to the right as one looks at it from the yard, z towards the yard from the face of its wall. */
struct Place {
  P2 at, n;
  void Of(double x, double z, double (&out)[3], double y) const { out[0] = at.x + n.z * x + n.x * z; out[1] = y; out[2] = at.z - n.x * x + n.z * z; }
};
static Place At(int stage) { const court::Bay& b = The().level.bays[static_cast<size_t>(The().level.stages[static_cast<size_t>(stage)])]; return {b.at, b.n}; }
/** Everything through a window as it is seen from (x, y, z), `cols` by `rows` looks. */
static std::vector<Seen> Through(const Piece& p, const Place& w, double x, double y, double z, int cols, int rows) {
  std::vector<Seen> out;
  double eye[3];
  w.Of(x, z, eye, y);
  for (int j = 0; j < rows; ++j) for (int i = 0; i < cols; ++i) {
    double at[3];
    w.Of((-.5 + (i + .5) / cols) * (court::kPaneW - .02), 0, at, court::kSillHigh + .01 + (j + .5) / rows * (court::kHead - court::kSillHigh - .02));
    const double d[3] = {at[0] - eye[0], at[1] - eye[1], at[2] - eye[2]};
    const double t = (z + court::kWall) / z, bx = x + (((-.5 + (i + .5) / cols) * (court::kPaneW - .02)) - x) * t, by = y + (at[1] - y) * t;
    Seen q = Look(p, eye, d);
    q.side = std::abs(bx) > court::kPaneW / 2 - .001 || by < court::kSillHigh + .001 || by > court::kHead - .001; // that is as far as one sees: the opening's own sides
    out.push_back(q);
  }
  return out;
}

/** Pressed together, every point stays where an eye before the window saw it. */
TEST(scenes_look_as_deep_as_they_are) {
  Rng r(3);
  double worst = 0;
  for (int k = 0; k < 2000; ++k) {
    const double x = r.Range(-3, 3), y = r.Range(0, 4), d = r.Range(0, kSceneDeep);
    double a = x, b = y, c = d;
    PressScene(a, b, c);
    worst = std::max({worst, std::abs(a / (kSceneEye + c) - x / (kSceneEye + d)), std::abs((b - kSceneEyeHigh) / (kSceneEye + c) - (y - kSceneEyeHigh) / (kSceneEye + d))});
    CHECK(c >= 0 && c <= court::kNicheDeep, "%.2f m deep ends up at %.2f", d, c);
  }
  double a = 1, b = 1, c = kSceneDeep;
  PressScene(a, b, c);
  CHECK(worst < 1e-9 && c > court::kNicheDeep - .25, "off by %g; the end wall lies at %.2f", worst, c);
}

TEST(scenes_are_sound_and_stay_in_their_niche) {
  const Sample& s = The();
  size_t most = 0, least = 1u << 30;
  for (int k = 0; k < 6 * court::kScenes; ++k) {
    const int stage = k * 3 % static_cast<int>(s.level.stages.size());
    const Place w = At(stage);
    const court::Show show{k % court::kScenes, k / court::kScenes % 2 ? court::kAll : k % 8, k / 3 % court::kHows[k % court::kScenes]};
    const Piece p = BuildCourtScene(s.level, stage, show);
    PieceIsSound(p, "a scene");
    size_t tris = 0;
    int out = 0;
    for (int j = 0; j < kSurfaces; ++j) {
      const Buffer& b = p.surf[j];
      tris += b.Tris();
      CHECK(b.Empty() || Used(static_cast<Surface>(j), yr::Layout::Court), "%s is not this level's", SurfaceName(static_cast<Surface>(j)));
      for (size_t v = 0; v < b.Verts(); ++v) {
        const P2 q = P2{b.pos[v * 3], b.pos[v * 3 + 2]} - w.at;
        const double x = q.x * w.n.z - q.z * w.n.x, z = plan::Dot(q, w.n), y = b.pos[v * 3 + 1];
        const bool in = z < -court::kWall + 1e-3 ? std::abs(x) < court::kNicheW / 2 + 1e-3 && z > -court::kWall - court::kNicheDeep - 1e-3 && y > -1e-3 && y < court::kNicheHigh + 1e-3 : std::abs(x) < court::kPaneW / 2 + 1e-3 && z < 1e-3 && y > court::kSillHigh - 1e-3 && y < court::kHead + 1e-3;
        if (!in && out++ < 3) std::printf("      scene %d: %s at %.3f %.3f %.3f\n", show.scene, SurfaceName(static_cast<Surface>(j)), x, y, z);
      }
    }
    CHECK(out == 0, "%d corners of scene %d stick out of its niche", out, show.scene);
    most = std::max(most, tris);
    least = std::min(least, tris);
  }
  std::printf("    %zu to %zu triangles each\n", least, most);
  CHECK(most < 17000, "%zu triangles", most);
}

/** From wherever one can look in, there is something to be seen, and never its back. */
TEST(scenes_have_no_gaps) {
  const Sample& s = The();
  for (int scene = 0; scene < court::kScenes; ++scene) for (int marks : {0, court::kAll}) {
    const int stage = scene * 7 + marks;
    const Piece p = BuildCourtScene(s.level, stage, {scene, marks, marks % court::kHows[scene]});
    int gaps = 0, looks = 0;
    std::map<int, int> backs;
    for (double z : {.35, 1.0, 3.0, 7.0}) for (double a : {-1.1, -.6, -.2, 0.0, .2, .6, 1.1}) for (double y : {.95, 1.45}) for (const Seen& q : Through(p, At(stage), z * std::tan(a), y, z, 16, 18)) {
      if (q.side) continue;
      ++looks;
      gaps += q.surface < 0;
      if (q.surface >= 0 && !q.front) { backs[q.surface]++; if (backs[q.surface] < 4) std::printf("      from %.2f %.2f %.2f, %.3f there, %.2f %.2f %.2f\n", z * std::tan(a), y, z, q.far, q.r, q.g, q.b); }
    }
    for (const auto& q : backs) std::printf("      scene %d (%d): %d looks at the back of %s\n", scene, marks, q.second, SurfaceName(static_cast<Surface>(q.first)));
    CHECK(gaps == 0 && backs.empty() && looks > 6000, "scene %d (%d): %d of %d looks into nothing", scene, marks, gaps, looks);
  }
}

static const char* const names[] = {"yellow", "garage", "tunnel", "inn", "school", "mall", "street", "pools", "stairs", "sea", "train", "airport", "museum"};

/** Each of the three things that were done, or not, in each place changes what one sees from in front of the window, near and across the path (and, for the record, from aside). */
TEST(what_was_done_can_be_seen) {
  const Sample& s = The();
  for (int scene = 0; scene < court::kScenes; ++scene) {
    const int stage = 11 + scene * 5;
    constexpr int cols = 100, rows = 126;
    std::printf("    %-7s", names[scene]);
    for (double z : {2.0, 5.0}) for (double x : {0.0, .8}) {
      const std::vector<Seen> none = Through(BuildCourtScene(s.level, stage, {scene, 0, 0}), At(stage), x * z / 2, 1.45, z, cols, rows);
      for (int bit = 0; bit < 3; ++bit) {
        const std::vector<Seen> one = Through(BuildCourtScene(s.level, stage, {scene, 1 << bit, 0}), At(stage), x * z / 2, 1.45, z, cols, rows);
        double other = 0;
        const auto Glows = [](const Seen& q) { switch (static_cast<Surface>(q.surface)) { case Surface::WarmTube: case Surface::WindowGlass: return true; case Surface::KeyGlow: return q.r + q.g + q.b > .5f; case Surface::Panes: return q.a > .3f; default: return false; } };
        for (size_t k = 0; k < one.size(); ++k) other += (Glows(one[k]) != Glows(none[k]) ? 4 : 1) * (one[k].surface != none[k].surface || std::abs(one[k].far - none[k].far) * z > .01 || std::abs(one[k].r - none[k].r) + std::abs(one[k].g - none[k].g) + std::abs(one[k].b - none[k].b) > .15f); // what glows or no longer does catches the eye
        const double share = 100.0 * other / static_cast<double>(one.size());
        std::printf(" %.2f%%", share);
        if (x == 0) CHECK(share > (z < 3 ? .12 : .20), // on a screen of 1920 by 1080 some 28 by 28, and 15 by 15 points
                             "%s: the %d. thing changes %.3f %% of the view from %.0f m", names[scene], bit + 1, share, z);
      }
      std::printf(x == 0 ? " |" : " ||");
    }
    std::printf("\n");
  }
}

/** Two windows that show the same place done in two ways can be told apart, wherever the level hangs them side by side. */
TEST(in_which_way_can_be_seen) {
  const Sample& s = The();
  for (int scene = 0; scene < court::kScenes; ++scene) {
    const int ways = court::kHows[scene], stage = 9 + scene * 4;
    if (ways < 2) continue;
    std::vector<std::vector<Seen>> all;
    for (int how = 0; how < ways; ++how) all.push_back(Through(BuildCourtScene(s.level, stage, {scene, court::kAll, how}), At(stage), 0, 1.45, 2, 100, 126));
    double least = 100;
    int alike = 0;
    for (int a = 0; a < ways; ++a) {
      int others = 0;
      for (int b = 0; b < ways; ++b) {
        if (a == b) continue;
        double off = 0;
        for (size_t k = 0; k < all[0].size(); ++k) {
          const Seen &p = all[static_cast<size_t>(a)][k], &q = all[static_cast<size_t>(b)][k];
          const auto D = [](float u, float v) { return std::abs(std::sqrt(u) - std::sqrt(v)); };
          off += p.surface != q.surface || D(p.r, q.r) + D(p.g, q.g) + D(p.b, q.b) > .22f;
        }
        const double share = 100 * off / static_cast<double>(all[0].size());
        if (!court::Unlike(scene, a, b)) { alike += a < b; if (a < b) std::printf("      %s %d and %d: %.2f %%, never side by side\n", names[scene], a, b, share); continue; }
        ++others;
        least = std::min(least, share);
        CHECK(share > .30, "%s: %d and %d differ in %.3f %% of the view", names[scene], a, b, share);
      }
      CHECK(others >= 2, "%s: %d has %d to be mixed up with", names[scene], a, others);
    }
    std::printf("    %-7s %d ways, %d pairs too much alike; the others differ in %.2f %% of the view at least\n", names[scene], ways, alike, least);
  }
}

/** A window that is shut has its pane: one, all across it, its front to the yard. One that shows a place, or can be climbed through, has none. */
TEST(shut_windows_have_a_pane) {
  const Sample& s = The();
  const auto Near = [](const Buffer& g, P2 at, P2 n) { // corners of panes in the lowest window there
    int c = 0;
    for (size_t v = 0; v < g.Verts(); ++v) { const P2 q = P2{g.pos[v * 3], g.pos[v * 3 + 2]} - at; c += g.pos[v * 3 + 1] < court::kHead && std::abs(plan::Dot(q, n)) < .25 && std::abs(plan::Cross(q, n)) < court::kPaneW / 2; }
    return c;
  };
  int none = 0, wrong = 0, looks = 0, panes = 0, through = 0;
  for (int stage = 0; stage < 26; ++stage) {
    const Piece p = BuildCourtScene(s.level, stage, court::Show{});
    const Buffer& g = Surf(p, Surface::Glass);
    const Place w = At(stage);
    panes += Near(Surf(BuildCourtScene(s.level, stage, {stage % court::kScenes, stage < 13 ? 0 : court::kAll, 0}), Surface::Glass), w.at, w.n);
    for (double x = -.68; x < .7; x += .08) for (double y = court::kSillHigh + .07; y < court::kHead - .06; y += .11) {
      const P2 q = w.at + P2{w.n.z, -w.n.x} * x;
      int over = 0;
      ++looks;
      for (size_t t = 0; t < g.Tris(); ++t) {
        const Tri a = TriAt(g, t);
        bool in = true, turned = false;
        for (int k = 0; k < 3; ++k) {
          const double* u = a.p[k], *v = a.p[(k + 1) % 3];
          const double ux = plan::Dot(P2{u[0], u[2]} - q, P2{w.n.z, -w.n.x}), vx = plan::Dot(P2{v[0], v[2]} - q, P2{w.n.z, -w.n.x}), side = ux * (v[1] - y) - vx * (u[1] - y);
          if (k == 0) turned = side < 0;
          in = in && (side < 0) == turned;
        }
        if (!in) continue;
        ++over;
        const std::array<double, 3> n = Facing3(a);
        wrong += plan::Dot(P2{n[0], n[2]}, w.n) < .99 * std::hypot(n[0], n[1], n[2]);
      }
      none += over != 1;
    }
  }
  std::printf("    %d looks at the panes of 26 windows\n", looks);
  CHECK(none == 0 && wrong == 0 && looks > 5000, "%d places without a pane or with two, %d panes turned away", none, wrong);
  for (const court::Bay& b : s.level.bays) if (b.what == court::Pane::Through) {
    ++through;
    for (const ChunkBuild& c : s.built.chunks) panes += Near(Surf(c.main, Surface::Glass), b.at, b.n);
  }
  CHECK(panes == 0 && through > 10, "%d corners of panes in open windows, of which one can climb through %d", panes, through);
}

/** With its curtains drawn a window shows nothing but them, and the next time they hang another way. */
TEST(drawn_curtains_hide_it) {
  const Sample& s = The();
  int past = 0;
  for (int stage = 0; stage < 30; ++stage) {
    const Piece p = BuildCourtScene(s.level, stage, court::Show{});
    PieceIsSound(p, "a drawn window");
    for (const Seen& q : Through(p, At(stage), .3, 1.45, 3, 20, 24)) { const bool fine = q.surface == static_cast<int>(Surface::Drape) || q.surface == static_cast<int>(Surface::Wood) || q.surface == static_cast<int>(Surface::HoleDark); past += !fine; }
    for (int k = 0; k < kSurfaces; ++k) for (size_t v = 0; v < p.surf[k].Verts(); ++v) { const P2 q{p.surf[k].pos[v * 3], p.surf[k].pos[v * 3 + 2]}; const double z = plan::Dot(q - At(stage).at, At(stage).n); past += z < -.17 || z > .001; }
  }
  CHECK(past == 0, "%d looks past the curtains", past);
}

/** Changing a yard is a matter of milliseconds, and its scenes together are no more than a chunk or two. */
TEST(a_yard_changes_quickly) {
  const Sample& s = The();
  court::State state = court::Begin(s.level);
  size_t most = 0;
  double slowest = 0;
  int pieces = 0;
  for (int k = 0; k < static_cast<int>(s.level.yards.size()); ++k) {
    if (s.level.yards[static_cast<size_t>(k)].stages.empty()) continue;
    const auto t0 = std::chrono::steady_clock::now();
    const Piece p = BuildCourtScenes(s.level, state, k);
    slowest = std::max(slowest, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
    size_t tris = 0;
    for (int j = 0; j < kSurfaces; ++j) tris += p.surf[j].Tris();
    most = std::max(most, tris);
    pieces++;
  }
  std::printf("    %d yards, at most %zu triangles and %.1f ms\n", pieces, most, slowest);
  CHECK(pieces > 15 && most < 80000 && slowest < 60, "%zu triangles, %.1f ms", most, slowest);
}

int main(int argc, char** argv) { return RunTests(argc, argv, "yr_level13_mesh_tests"); }
