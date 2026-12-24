// Tests for the engine-independent mesh and collision construction (YRMeshing). No Unreal needed.
// They check geometry facts the game relies on: face orientation in both frames, collision that
// matches the core's solids (not the render meshes), walkable floors, passable arches, complete
// boundary stand-ins, troffer lens bookkeeping and determinism.
#include "Core/YRDirector.h"
#include "Core/YRGeom.h"
#include "Mesh/YRRegionMesh.h"
#include "../../Source/YellowRooms/Meshing/Private/Mesh/YRMeshParts.h"
#include "DoubledChecks.h"
#include "UvChecks.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>

using namespace yr;
using namespace yr::mesh;

static int gFails = 0, gChecks = 0;
#define CHECK(cond, ...) do { ++gChecks; if (!(cond)) { ++gFails; std::printf("    FAIL %s:%d: %s  ", __FILE__, __LINE__, #cond); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

struct TestCase { const char* name; std::function<void()> fn; };
static std::vector<TestCase>& Tests() { static std::vector<TestCase> t; return t; }
struct Reg { Reg(const char* n, std::function<void()> f) { Tests().push_back({n, f}); } };
#define TEST(name) static void name(); static Reg reg_##name(#name, name); static void name()

static const World& Base() {
  static World w;
  static bool built = false;
  if (!built) { StartInfo s; built = BuildStartingWorld(w, 20190513, s); }
  return w;
}

static bool InBox(const Box& b, double x, double y, double z, double m = 0) {
  return x >= b.x0 - m && x <= b.x1 + m && y >= b.y0 - m && y <= b.y1 + m && z >= b.z0 - m && z <= b.z1 + m;
}
static bool InAny(const std::vector<Box>& bs, double x, double y, double z, double m = 0) {
  for (const Box& b : bs) if (InBox(b, x, y, z, m)) return true;
  return false;
}
static const Buffer& Surf(const Piece& p, Surface s) { return p.surf[static_cast<int>(s)]; }

/** Count triangles whose (B-A)x(C-A) does not point along the vertex normal (degenerate ones too). */
static int BadWinding(const Buffer& b) {
  int bad = 0;
  for (size_t t = 0; t + 2 < b.idx.size(); t += 3) {
    const float* A = &b.pos[b.idx[t] * 3];
    const float* B = &b.pos[b.idx[t + 1] * 3];
    const float* C = &b.pos[b.idx[t + 2] * 3];
    const float* N = &b.nrm[b.idx[t] * 3];
    const double ux = B[0] - A[0], uy = B[1] - A[1], uz = B[2] - A[2];
    const double vx = C[0] - A[0], vy = C[1] - A[1], vz = C[2] - A[2];
    const double cx = uy * vz - uz * vy, cy = uz * vx - ux * vz, cz = ux * vy - uy * vx;
    const double len = std::sqrt(cx * cx + cy * cy + cz * cz);
    if (len < 1e-12 || (cx * N[0] + cy * N[1] + cz * N[2]) / len < 0.5) ++bad;
  }
  return bad;
}

static bool Consistent(const Buffer& b) {
  const size_t v = b.Verts();
  if (b.pos.size() != v * 3 || b.nrm.size() != v * 3 || b.uv0.size() != v * 2 || b.uv1.size() != v * 2 || b.col.size() != v * 4) return false;
  if (b.idx.size() % 3) return false;
  for (uint32_t i : b.idx) if (i >= v) return false;
  for (size_t k = 0; k < v; ++k) {
    const double l = std::sqrt(b.nrm[k * 3] * b.nrm[k * 3] + b.nrm[k * 3 + 1] * b.nrm[k * 3 + 1] + b.nrm[k * 3 + 2] * b.nrm[k * 3 + 2]);
    if (std::abs(l - 1) > 1e-3) return false;
  }
  for (float f : b.pos) if (!std::isfinite(f)) return false;
  for (float f : b.uv0) if (!std::isfinite(f)) return false;
  return true;
}

static std::vector<const Piece*> Pieces(const RegionBuild& r) { return {&r.main, &r.moving}; }

// ------------------------------------------------------------------ buffers
TEST(buffers_consistent_all_regions) {
  const World& w = Base();
  for (int r = 0; r < kRN * kRN; ++r) {
    const RegionBuild b = BuildRegion(w, r);
    for (const Piece* p : Pieces(b))
      for (int s = 0; s < kSurfaces; ++s) {
        CHECK(Consistent(p->surf[s]), "region %d surface %s", r, SurfaceName(static_cast<Surface>(s)));
        CHECK(uvchecks::UvMoved(p->surf[s]) == 0, "region %d surface %s: texture coordinates", r, SurfaceName(static_cast<Surface>(s)));
      }
    CHECK(!Surf(b.main, Surface::Wallpaper).Empty() || w.Region(r).content.walls.empty(), "region %d has walls but no wallpaper", r);
    CHECK(!Surf(b.main, Surface::Carpet).Empty(), "region %d floor", r);
    CHECK(!Surf(b.main, Surface::CeilingTile).Empty() && !Surf(b.main, Surface::CeilingGrid).Empty(), "region %d ceiling", r);
  }
}

TEST(winding_core_and_engine_frame) {
  const World& w = Base();
  int badCore = 0, badEngine = 0;
  size_t tris = 0;
  for (int r = 0; r < kRN * kRN; ++r) {
    const RegionBuild b = BuildRegion(w, r);
    for (const Piece* p : Pieces(b))
      for (int s = 0; s < kSurfaces; ++s) {
        badCore += BadWinding(p->surf[s]);
        badEngine += BadWinding(EngineFrame(p->surf[s]));
        tris += p->surf[s].Tris();
      }
  }
  std::printf("    %zu triangles in the starting world\n", tris);
  CHECK(badCore == 0, "%d triangles face away from their normal (core frame)", badCore);
  CHECK(badEngine == 0, "%d triangles face away from their normal (engine frame)", badEngine);
}

/** Nothing lies in the place of something else, in a region or where two of them meet: it would flicker. */
TEST(nothing_lies_twice) {
  const World& w = Base();
  std::vector<RegionBuild> built;
  for (int r = 0; r < kRN * kRN; ++r) built.push_back(BuildRegion(w, r));
  const std::string bad = doubled::InSquares(kRN, kRN * kRN, [&](int k) { return &built[static_cast<size_t>(k)].main; });
  CHECK(bad.empty(), "%s", bad.c_str());
}
/** Of two faces in one place the smaller comes out by a quarter of a millimetre, and nothing else moves; doing it again changes nothing. */
TEST(settle_sets_faces_apart) {
  const auto face = [](Piece& p, Surface s, double x0, double x1, double y, double up) {
    Buffer& b = p.surf[static_cast<size_t>(s)];
    const uint32_t at = static_cast<uint32_t>(b.Verts());
    for (int k = 0; k < 4; ++k) {
      const double x = k == 0 || k == 3 ? x0 : x1, z = k < 2 ? x0 : x1;
      for (double v : {x, y, z}) b.pos.push_back(static_cast<float>(v));
      for (double v : {0., up, 0.}) b.nrm.push_back(static_cast<float>(v));
      for (int c = 0; c < 2; ++c) { b.uv0.push_back(0); b.uv1.push_back(0); }
      for (int c = 0; c < 4; ++c) b.col.push_back(1);
    }
    for (uint32_t k : up > 0 ? std::vector<uint32_t>{0, 2, 1, 0, 3, 2} : std::vector<uint32_t>{0, 1, 2, 0, 2, 3}) b.idx.push_back(at + k);
  };
  Piece p;
  face(p, Surface::Carpet, 0, 4, 1, 1);      // a floor
  face(p, Surface::Timber, 1, 2, 1, 1);      // a board let into it
  face(p, Surface::Metal, 2.5, 3, 1, -1);    // seen from below: another side
  face(p, Surface::Plaster, 5, 6, 1, 1);     // beside it
  face(p, Surface::Stain, 3.2, 3.8, 1, 1);   // a stain comes out as well
  CHECK(doubled::Area(p) > .9, "the board lies in the floor: %.3f m2", doubled::Area(p));
  const Piece was = p;
  Settle(p);
  CHECK(doubled::Area(p) == 0, "still %.3f m2", doubled::Area(p));
  for (int s = 0; s < kSurfaces; ++s) for (size_t k = 0; k < p.surf[static_cast<size_t>(s)].pos.size(); ++k) {
    const float a = was.surf[static_cast<size_t>(s)].pos[k], b = p.surf[static_cast<size_t>(s)].pos[k];
    if ((s == static_cast<int>(Surface::Timber) || s == static_cast<int>(Surface::Stain)) && k % 3 == 1) CHECK(std::abs(b - a - .00025f) < 2e-6f, "%s comes out by %.6f", SurfaceName(static_cast<Surface>(s)), static_cast<double>(b - a));
    else CHECK(a == b, "%s moved", SurfaceName(static_cast<Surface>(s)));
  }
  const Piece once = p;
  Settle(p);
  for (int s = 0; s < kSurfaces; ++s) CHECK(once.surf[static_cast<size_t>(s)].pos == p.surf[static_cast<size_t>(s)].pos, "%s moves again", SurfaceName(static_cast<Surface>(s)));
}

TEST(engine_frame_mapping) {
  Buffer b;
  b.pos = {1, 2, 3, 0, 0, 0, 0, 1, 0};
  b.nrm = {0, 1, 0, 0, 1, 0, 0, 1, 0};
  b.uv0 = b.uv1 = {0, 0, 0, 0, 0, 0};
  b.col = std::vector<float>(12, 1.f);
  b.idx = {0, 1, 2};
  const Buffer e = EngineFrame(b);
  CHECK(e.pos[0] == 100 && e.pos[1] == 300 && e.pos[2] == 200, "x->X, z->Y, y->Z in cm");
  CHECK(e.nrm[2] == 1 && e.nrm[1] == 0, "up stays up");
  CHECK(e.idx[0] == 0 && e.idx[1] == 2 && e.idx[2] == 1, "winding reversed");
  double c[3], h[3];
  EngineBox(Box{0, 0, 1, 2, 2.75, 3}, c, h);
  CHECK(c[0] == 100 && c[1] == 200 && std::abs(c[2] - 137.5) < 1e-9, "box centre");
  CHECK(h[0] == 100 && h[1] == 100 && std::abs(h[2] - 137.5) < 1e-9, "box half extent");
}

TEST(determinism) {
  const World& w = Base();
  for (int r : {0, 9, 27, 36, 63}) {
    const RegionBuild a = BuildRegion(w, r), b = BuildRegion(w, r);
    bool same = a.main.collision.size() == b.main.collision.size();
    for (int s = 0; s < kSurfaces && same; ++s)
      same = a.main.surf[s].pos == b.main.surf[s].pos && a.main.surf[s].idx == b.main.surf[s].idx && a.main.surf[s].col == b.main.surf[s].col;
    CHECK(same, "region %d builds identically twice", r);
  }
  World x, y;
  StartInfo sx, sy;
  BuildStartingWorld(x, 5, sx);
  BuildStartingWorld(y, 5, sy);
  for (int r = 0; r < kRN * kRN; ++r) CHECK(BuildRegion(x, r).main.surf[0].pos == BuildRegion(y, r).main.surf[0].pos, "seed 5 region %d", r);
}

// ------------------------------------------------------------------ collision
/** Every core solid is covered by collision at body height, and collision stands only where solids are. */
TEST(collision_matches_core_solids) {
  const World& w = Base();
  int missing = 0, phantom = 0, samples = 0;
  for (int r = 0; r < kRN * kRN; ++r) {
    const RegionBuild b = BuildRegion(w, r);
    std::vector<Box> boxes = b.main.collision;
    boxes.insert(boxes.end(), b.moving.collision.begin(), b.moving.collision.end());
    std::vector<Solid> solids;
    ContentSolids(w.Region(r).content, r, solids);
    for (const Solid& s : solids) {
      std::vector<Rect> rects;
      BlockRects(s, rects);
      for (const Rect& q : rects)
        for (int i = 0; i <= 4; ++i)
          for (int k = 0; k <= 4; ++k) {
            const double x = q.x0 + q.W() * i / 4, z = q.z0 + q.D() * k / 4;
            for (double y : {0.3, 1.0, 1.7}) { ++samples; if (!InAny(boxes, x, y, z, 1e-6)) ++missing; }
          }
    }
    // the converse: sample the region at body height; inside a box means a solid within one cell
    const Rect& rr = w.Region(r).rect;
    for (double x = rr.x0 + 0.05; x < rr.x1; x += 0.37)
      for (double z = rr.z0 + 0.05; z < rr.z1; z += 0.37) {
        if (!InAny(boxes, x, 1.0, z)) continue;
        bool near = false;
        for (double dx : {-kOcc, 0.0, kOcc}) for (double dz : {-kOcc, 0.0, kOcc}) near = near || w.occ.SolidAt(x + dx, z + dz);
        if (!near) ++phantom;
      }
  }
  CHECK(missing == 0, "%d of %d solid samples have no collision", missing, samples);
  CHECK(phantom == 0, "%d collision samples with no solid nearby", phantom);
}

TEST(floor_walkable_holes_lidded) {
  const World& w = Base();
  int gaps = 0, coveredHoles = 0, unlidded = 0, holes = 0;
  for (int r = 0; r < kRN * kRN; ++r) {
    const RegionBuild b = BuildRegion(w, r);
    const RegionState& reg = w.Region(r);
    auto InHole = [&](double x, double z) { for (const Hole& h : reg.content.holes) if (reg.content.holes.size() && h.r.Contains(x, z, 0.0)) return true; return false; };
    for (double x = reg.rect.x0 + 0.03; x < reg.rect.x1; x += 0.29)
      for (double z = reg.rect.z0 + 0.03; z < reg.rect.z1; z += 0.29) {
        const bool floor = InAny(b.main.collision, x, -0.01, z);
        if (InHole(x, z)) { coveredHoles += floor; }
        else gaps += !floor;
        // the ceiling is closed everywhere
        if (!InAny(b.main.collision, x, kCeil + 0.01, z)) ++gaps;
      }
    for (const Hole& h : reg.content.holes) {
      ++holes;
      if (!InAny(b.main.collision, h.r.Cx(), (kLidTop + kLidBottom) / 2, h.r.Cz())) ++unlidded;
    }
  }
  CHECK(gaps == 0, "%d floor/ceiling samples without collision", gaps);
  CHECK(coveredHoles == 0, "%d hole samples covered at floor level", coveredHoles);
  CHECK(unlidded == 0, "%d of %d holes without a lid", unlidded, holes);
}

TEST(arches_passable_spandrels_solid) {
  World w;
  StartInfo s;
  int arches = 0, blocked = 0, open = 0;
  for (uint32_t seed : {20190513u, 7u, 11u, 23u, 42u}) {
    BuildStartingWorld(w, seed, s);
    for (int r = 0; r < kRN * kRN; ++r) {
      const RegionBuild b = BuildRegion(w, r);
      for (const ArchWall& a : w.Region(r).content.archWalls)
        for (const Arch& ar : a.arches) {
          ++arches;
          for (double u : {ar.c, ar.c - ar.w * 0.3, ar.c + ar.w * 0.3}) {
            const double x = a.alongX ? u : a.at, z = a.alongX ? a.at : u;
            // a 1.8 m person in the middle 60 % of the opening touches nothing below the spring line
            for (double y = 0.05; y < std::min(1.8, ar.spring); y += 0.1)
              if (InAny(b.main.collision, x, y, z)) { ++blocked; break; }
          }
          const double x = a.alongX ? ar.c : a.at, z = a.alongX ? a.at : ar.c;
          if (ar.spring + ar.w / 2 < kCeil - 0.05 && !InAny(b.main.collision, x, kCeil - 0.02, z)) ++open;
        }
    }
  }
  std::printf("    %d arches checked\n", arches);
  CHECK(blocked == 0, "%d arch openings blocked at body height", blocked);
  CHECK(open == 0, "%d spandrels with no collision above the crown", open);
}

// ------------------------------------------------------------------ boundaries
TEST(edge_standins_match_owner) {
  const World& w = Base();
  int checked = 0, mismatched = 0;
  for (int r = 0; r < kRN * kRN; ++r)
    for (int side = 0; side < 2; ++side) {
      const int owner = EdgeOwner(r, side);
      const Piece e = BuildEdge(w, r, side);
      if (owner < 0) { CHECK(e.Empty(), "region %d side %d on the map edge has a stand-in", r, side); continue; }
      const std::vector<Wall> walls = EdgeWalls(w, r, side);
      CHECK(e.collision.size() == walls.size(), "region %d side %d: %zu boxes for %zu walls", r, side, e.collision.size(), walls.size());
      // every stand-in box is one of the owner's own boxes (same geometry, so no seam or overlap)
      const RegionBuild ob = BuildRegion(w, owner);
      for (const Box& x : e.collision) {
        ++checked;
        bool found = false;
        for (const Box& y : ob.main.collision)
          found = found || (std::abs(x.x0 - y.x0) < 1e-9 && std::abs(x.x1 - y.x1) < 1e-9 && std::abs(x.z0 - y.z0) < 1e-9 && std::abs(x.z1 - y.z1) < 1e-9 && x.y0 == y.y0 && x.y1 == y.y1);
        for (const Box& y : ob.moving.collision)
          found = found || (std::abs(x.x0 - y.x0) < 1e-9 && std::abs(x.z0 - y.z0) < 1e-9 && std::abs(x.x1 - y.x1) < 1e-9 && std::abs(x.z1 - y.z1) < 1e-9);
        mismatched += !found;
      }
      CHECK(Surf(e, Surface::Wallpaper).Tris() == walls.size() * 8, "stand-in wallpaper: 4 sides per wall");
    }
  std::printf("    %d stand-in boxes compared\n", checked);
  CHECK(mismatched == 0, "%d stand-in boxes differ from the owner's", mismatched);
}

TEST(shell_closes_map) {
  const World& w = Base();
  const Piece s = BuildShell(w);
  CHECK(s.collision.size() == 4, "four shell walls");
  for (double t = -kHalf; t <= kHalf; t += 0.5) {
    CHECK(InAny(s.collision, t, 1.0, -kHalf) && InAny(s.collision, t, 1.0, kHalf), "north/south shell at x=%.1f", t);
    CHECK(InAny(s.collision, -kHalf, 1.0, t) && InAny(s.collision, kHalf, 1.0, t), "west/east shell at z=%.1f", t);
  }
}

// ------------------------------------------------------------------ ceiling and troffers
TEST(troffers_lenses_and_grid) {
  const World& w = Base();
  int fixtures = 0, teeThroughLens = 0, tileUnderLens = 0;
  for (int r = 0; r < kRN * kRN; ++r) {
    const RegionBuild b = BuildRegion(w, r);
    const std::vector<Fixture> all = AllFixtures(w.Region(r).content);
    CHECK(b.lenses.size() == all.size(), "region %d: %zu lenses for %zu fixtures", r, b.lenses.size(), all.size());
    const Buffer& lens = Surf(b.main, Surface::TrofferLens);
    const Buffer& tee = Surf(b.main, Surface::CeilingGrid);
    const Buffer& tile = Surf(b.main, Surface::CeilingTile);
    for (size_t k = 0; k < b.lenses.size() && k < all.size(); ++k) {
      ++fixtures;
      const LensRef& ref = b.lenses[k];
      const Fixture& f = all[k];
      CHECK(ref.fixture == static_cast<int>(k) && ref.count == 4, "lens %zu", k);
      double x0 = 1e9, x1 = -1e9, z0 = 1e9, z1 = -1e9;
      for (uint32_t v = ref.first; v < ref.first + ref.count; ++v) {
        x0 = std::min(x0, static_cast<double>(lens.pos[v * 3])); x1 = std::max(x1, static_cast<double>(lens.pos[v * 3]));
        z0 = std::min(z0, static_cast<double>(lens.pos[v * 3 + 2])); z1 = std::max(z1, static_cast<double>(lens.pos[v * 3 + 2]));
        CHECK(lens.pos[v * 3 + 1] < kCeil && lens.pos[v * 3 + 1] > kCeil - 0.02, "lens just below the tile face");
        CHECK(std::abs(lens.col[v * 4] - (f.off ? 0.f : static_cast<float>(std::min(1.0, f.intensity)))) < 1e-6, "initial brightness");
      }
      const double longSide = f.alongX ? x1 - x0 : z1 - z0, shortSide = f.alongX ? z1 - z0 : x1 - x0;
      CHECK(std::abs(longSide - 1.14) < 1e-4 && std::abs(shortSide - 0.54) < 1e-4, "lens is 1.14 x 0.54 m inside its frame");
      CHECK(std::abs((x0 + x1) / 2 - f.x) < 1e-4 && std::abs((z0 + z1) / 2 - f.z) < 1e-4, "lens centred on its fixture");
      // nothing of the grid or the tiles shows inside the lens
      auto Inside = [&](const Buffer& bb) {
        int n = 0;
        for (size_t t = 0; t + 2 < bb.idx.size(); t += 3) {
          double cx = 0, cz = 0;
          for (int c = 0; c < 3; ++c) { cx += bb.pos[bb.idx[t + c] * 3] / 3.0; cz += bb.pos[bb.idx[t + c] * 3 + 2] / 3.0; }
          if (cx > x0 + 1e-3 && cx < x1 - 1e-3 && cz > z0 + 1e-3 && cz < z1 - 1e-3) ++n;
        }
        return n;
      };
      teeThroughLens += Inside(tee);
      tileUnderLens += Inside(tile);
    }
  }
  std::printf("    %d troffers\n", fixtures);
  CHECK(teeThroughLens == 0, "%d grid triangles cross a lens", teeThroughLens);
  CHECK(tileUnderLens == 0, "%d tile triangles inside a troffer", tileUnderLens);
}

TEST(lens_brightness_update) {
  const World& w = Base();
  RegionBuild b = BuildRegion(w, 27);
  Buffer& lens = b.main.surf[static_cast<int>(Surface::TrofferLens)];
  std::vector<float> v(b.lenses.size());
  for (size_t k = 0; k < v.size(); ++k) v[k] = static_cast<float>(k % 3) * 0.5f;
  SetLensBrightness(lens, b.lenses, v);
  for (const LensRef& r : b.lenses)
    for (uint32_t k = r.first; k < r.first + r.count; ++k)
      CHECK(lens.col[k * 4] == v[static_cast<size_t>(r.fixture)] && lens.col[k * 4 + 1] == 1.f, "fixture %d", r.fixture);
  // out-of-range values are clamped, short arrays ignored
  SetLensBrightness(lens, b.lenses, std::vector<float>(b.lenses.size(), 3.f));
  CHECK(b.lenses.empty() || lens.col[b.lenses[0].first * 4] == 1.f, "clamped to 1");
  SetLensBrightness(lens, b.lenses, {});
  CHECK(b.lenses.empty() || lens.col[b.lenses[0].first * 4] == 1.f, "empty array leaves colours");
}

TEST(ceiling_grid_continuous_across_seams) {
  // tees are owned by the region whose rect holds the line (x0 <= line < x1): no doubles, no gaps
  const World& w = Base();
  int dup = 0, missing = 0;
  for (int j = 0; j < kRN; ++j)
    for (int i = 0; i + 1 < kRN; ++i) {
      const RegionState& a = w.Region(j * kRN + i);
      const double seam = a.rect.x1;
      const RegionBuild ba = BuildRegion(w, j * kRN + i), bb = BuildRegion(w, j * kRN + i + 1);
      // count tee strips of constant x (vertical lines) per region near the seam
      auto Lines = [&](const RegionBuild& b, double lo, double hi) {
        std::vector<double> xs;
        const Buffer& t = Surf(b.main, Surface::CeilingGrid);
        for (size_t v = 0; v < t.Verts(); ++v) {
          const double x = t.pos[v * 3];
          if (std::abs(t.nrm[v * 3]) < 0.5) continue; // side faces of constant-x strips only
          if (std::abs(t.pos[v * 3 + 1] - (kCeil - 0.008)) > 2e-4) continue; // at the tee's own height: the angle along the walls hangs lower
          if (x > lo && x < hi) {
            const double c = std::round(x / kTile) * kTile;
            bool seen = false;
            for (double s : xs) seen = seen || std::abs(s - c) < 1e-6;
            if (!seen && std::abs(x - c) < 0.02) xs.push_back(c);
          }
        }
        return xs;
      };
      const double lo = seam - 0.7, hi = seam + 0.7;
      std::vector<double> la = Lines(ba, lo, hi), lb = Lines(bb, lo, hi);
      for (double x : la) for (double y : lb) dup += std::abs(x - y) < 1e-6;
      for (int k = static_cast<int>(std::ceil((lo + 0.05) / kTile)); k * kTile < hi - 0.05; ++k) {
        bool f = false;
        for (double x : la) f = f || std::abs(x - k * kTile) < 1e-6;
        for (double x : lb) f = f || std::abs(x - k * kTile) < 1e-6;
        missing += !f;
      }
    }
  CHECK(dup == 0, "%d grid lines drawn by both regions at a seam", dup);
  CHECK(missing == 0, "%d grid lines missing at seams", missing);
}

// ------------------------------------------------------------------ motion
/** What the ceiling carries besides its lamps: every thing has a panel to itself, clear of lamps and walls, and stays where it is when the region is drawn again. */
TEST(ceiling_things_have_room) {
  using parts::CeilingThing;
  const World& w = Base();
  int n[4] = {0, 0, 0, 0}, off = 0, lamp = 0, wall = 0, twice = 0, other = 0;
  for (int r = 0; r < kRN * kRN; ++r) {
    const RegionState& reg = w.Region(r);
    std::vector<Rect> lamps;
    for (const Fixture& f : reg.content.fixtures) {
      const double hx = f.alongX ? kTile : kTile / 2, hz = f.alongX ? kTile / 2 : kTile;
      lamps.push_back({f.x - hx, f.z - hz, f.x + hx, f.z + hz});
    }
    std::vector<Solid> solids;
    ContentSolids(reg.content, 0, solids);
    const std::vector<CeilingThing> things = parts::CeilingThings(reg.rect, lamps, reg.content), again = parts::CeilingThings(reg.rect, lamps, reg.content);
    other += things.size() != again.size();
    for (size_t k = 0; k < things.size(); ++k) {
      const CeilingThing& t = things[k];
      ++n[t.kind];
      if (k < again.size()) other += again[k].kind != t.kind || again[k].at.x0 != t.at.x0 || again[k].at.z0 != t.at.z0;
      off += std::abs(t.at.x0 / kTile - std::round(t.at.x0 / kTile)) > 1e-6 || std::abs(t.at.z0 / kTile - std::round(t.at.z0 / kTile)) > 1e-6 || std::abs(t.at.W() - kTile) > 1e-6 || std::abs(t.at.D() - kTile) > 1e-6;
      for (const Rect& l : lamps) lamp += Overlaps(Grow(t.at, -.02), l);
      for (const Solid& s : solids) wall += Overlaps(t.at, RectOf(s));
      for (size_t j = 0; j < k; ++j) twice += Overlaps(Grow(t.at, -.02), things[j].at);
    }
  }
  std::printf("    %d outlets, %d intakes, %d sprinklers, %d detectors\n", n[0], n[1], n[2], n[3]);
  CHECK(n[0] > 100 && n[1] > 40 && n[2] > 400 && n[3] > 40, "too few of them");
  CHECK(off == 0 && lamp == 0 && wall == 0 && twice == 0 && other == 0, "%d off the grid, %d in a lamp, %d in a wall, %d in each other, %d not the same again", off, lamp, wall, twice, other);
}

/** Sockets sit on a wall, 30 cm up, with nothing standing before them. */
TEST(sockets_on_bare_walls) {
  const World& w = Base();
  size_t faces = 0;
  int high = 0, loose = 0, covered = 0;
  for (int r = 0; r < kRN * kRN; ++r) {
    const RegionState& reg = w.Region(r);
    Piece p;
    parts::Sockets(p, reg.rect, reg.content, -1, 0);
    std::vector<Solid> solids;
    ContentSolids(reg.content, 0, solids);
    const auto Within = [&](double x, double z, double by) { for (const Solid& s : solids) { const Rect q = Grow(RectOf(s), -by); if (x > q.x0 && x < q.x1 && z > q.z0 && z < q.z1) return true; } return false; };
    for (const Buffer& b : p.surf)
      for (size_t t = 0; t + 2 < b.idx.size(); t += 3) {
        const float *A = &b.pos[b.idx[t] * 3], *B = &b.pos[b.idx[t + 1] * 3], *C = &b.pos[b.idx[t + 2] * 3], *N = &b.nrm[b.idx[t] * 3];
        const double x = (A[0] + B[0] + C[0]) / 3, y = (A[1] + B[1] + C[1]) / 3, z = (A[2] + B[2] + C[2]) / 3;
        ++faces;
        high += y < .23 || y > .37;
        loose += Within(x, z, .004) || !Within(x, z, -.05); // sunk into a wall, or away from every one
        if (std::max(std::abs(N[0]), std::abs(N[2])) > .999 && Within(x - N[0] * .02, z - N[2] * .02, 0)) covered += Within(x + N[0] * .05, z + N[2] * .05, 0); // the plate's front
      }
  }
  std::printf("    %zu triangles of sockets\n", faces);
  CHECK(faces > 5000, "too few sockets");
  CHECK(high == 0 && loose == 0 && covered == 0, "%d not at their height, %d not on a wall, %d with something before them", high, loose, covered);
}

/** A hole's broken edge stays under the carpet and inside the hole, and closes: no gap shows between the carpet and the dark. */
TEST(holes_are_cut_out_of_a_floor) {
  const World& w = Base();
  int holes = 0, above = 0, out = 0;
  for (int r = 0; r < kRN * kRN; ++r)
    for (const Hole& h : w.Region(r).content.holes) {
      ++holes;
      const Rect at = h.r;
      Piece p;
      parts::HoleSection(p, at);
      const Rect wide = Grow(at, .81);
      for (const Buffer& b : p.surf)
        for (size_t k = 0; k < b.Verts(); ++k) {
          const double x = b.pos[k * 3], y = b.pos[k * 3 + 1], z = b.pos[k * 3 + 2];
          above += y > 1e-6;
          out += x < wide.x0 || x > wide.x1 || z < wide.z0 || z > wide.z1 || (y > -.007 && (x < at.x0 - .002 || x > at.x1 + .002 || z < at.z0 - .002 || z > at.z1 + .002));
        }
      CHECK(!Surf(p, Surface::Carpet).Empty() && !Surf(p, Surface::ConcreteWall).Empty() && !Surf(p, Surface::HoleDark).Empty(), "the pile, the slab and the dark");
    }
  std::printf("    %d holes\n", holes);
  CHECK(holes > 0 && above == 0 && out == 0, "%d above the floor, %d outside", above, out);
}

TEST(moving_wall_is_separate) {
  World w = Base();
  int region = -1;
  for (int r = 0; r < kRN * kRN && region < 0; ++r) if (!w.Region(r).content.walls.empty()) region = r;
  CHECK(region >= 0, "a region with walls");
  if (region < 0) return;
  const RegionBuild still = BuildRegion(w, region);
  RegionState& reg = w.regions[static_cast<size_t>(region)];
  reg.hasMotion = true;
  reg.motion.wall = 0;
  const RegionBuild moving = BuildRegion(w, region);
  CHECK(moving.movingWall == 0, "moving wall index");
  CHECK(moving.moving.collision.size() == 1, "one box moves");
  CHECK(moving.main.collision.size() + 1 == still.main.collision.size(), "the box left the static piece");
  CHECK(!Surf(moving.moving, Surface::Wallpaper).Empty() && !Surf(moving.moving, Surface::Baseboard).Empty(), "its wallpaper and baseboard move with it");
}

TEST(world_triangle_budget) {
  World w;
  StartInfo s;
  size_t worst = 0, total = 0;
  for (uint32_t seed : {20190513u, 3u, 99u}) {
    BuildStartingWorld(w, seed, s);
    for (int r = 0; r < kRN * kRN; ++r) {
      const RegionBuild b = BuildRegion(w, r);
      size_t t = 0;
      for (const Buffer& x : b.main.surf) t += x.Tris();
      worst = std::max(worst, t);
      total += t;
    }
  }
  std::printf("    worst region %zu triangles, mean %zu\n", worst, total / (3 * kRN * kRN));
  CHECK(worst < 60000, "a region stays under 60k triangles (%zu)", worst);
  const auto a = std::chrono::steady_clock::now();
  for (int r = 0; r < kRN * kRN; ++r) (void)BuildRegion(w, r);
  const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count();
  std::printf("    building all 64 regions: %.1f ms (%.2f ms per region, this CPU)\n", ms, ms / 64);
}

TEST(meshes_follow_reconstruction) {
  World w = Base();
  StartInfo s{0, 0, 0, -1};
  Director d(w, 77);
  double x = 0, z = 0;
  {
    World tmp;
    BuildStartingWorld(tmp, 20190513, s);
    x = s.x; z = s.z;
  }
  int rebuilt = 0, broken = 0;
  std::vector<uint32_t> seen(kRN * kRN);
  for (int r = 0; r < kRN * kRN; ++r) seen[static_cast<size_t>(r)] = w.Region(r).version;
  for (int k = 0; k < 60 * 60 * 3; ++k) {
    const double yaw = k * 0.002;
    d.Update(1.0 / 60, Camera2D{x, z, yaw, 1.6}, false);
    if (k % 30) continue;
    for (int r = 0; r < kRN * kRN; ++r) {
      if (w.Region(r).version == seen[static_cast<size_t>(r)]) continue;
      seen[static_cast<size_t>(r)] = w.Region(r).version;
      const RegionBuild b = BuildRegion(w, r);
      ++rebuilt;
      bool ok = b.version == w.Region(r).version;
      for (int si = 0; si < kSurfaces; ++si) ok = ok && Consistent(b.main.surf[si]) && BadWinding(b.main.surf[si]) == 0;
      broken += !ok;
    }
  }
  std::printf("    %d rebuilt regions checked (%d commits)\n", rebuilt, d.commits);
  CHECK(broken == 0, "%d rebuilt regions with bad meshes", broken);
}

int main(int argc, char** argv) {
  const char* only = argc > 1 ? argv[1] : nullptr;
  int failedTests = 0, ran = 0;
  for (const TestCase& t : Tests()) {
    if (only && !std::strstr(t.name, only)) continue;
    const int before = gFails;
    std::printf("[ RUN  ] %s\n", t.name);
    const auto a = std::chrono::steady_clock::now();
    t.fn();
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count();
    ++ran;
    if (gFails != before) { ++failedTests; std::printf("[ FAIL ] %s (%.0f ms)\n", t.name, ms); }
    else std::printf("[  OK  ] %s (%.0f ms)\n", t.name, ms);
  }
  std::printf("\n%d tests, %d checks, %d failed checks, %d failed tests\n", ran, gChecks, gFails, failedTests);
  return failedTests ? 1 : 0;
}
