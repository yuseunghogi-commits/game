// Tests for Level 1's meshes and collision (YRBayMesh): closed floors and slabs, collision exactly
// where the building is, heads over every opening that a person fits under, nothing in the way that
// cannot be bumped into, column numbers and a keypad that read correctly, cars on their wheels, passages that look the same inside, and
// stand-ins that match their owners - at the start and after the level has changed.
#include "Core/YRBays.h"
#include "Core/YRDirector.h"
#include "Core/YRExit.h"
#include "Core/YRLightField.h"
#include "Core/YRLighting.h"
#include "Core/YRPassage.h"
#include "Mesh/YRRegionMesh.h"
#include "DoubledChecks.h"
#include "UvChecks.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <tuple>

using namespace yr;
using namespace yr::mesh;

static int gFails = 0, gChecks = 0;
#define CHECK(cond, ...) do { ++gChecks; if (!(cond)) { ++gFails; std::printf("    FAIL %s:%d: %s  ", __FILE__, __LINE__, #cond); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

struct TestCase { const char* name; std::function<void()> fn; };
static std::vector<TestCase>& Tests() { static std::vector<TestCase> t; return t; }
struct Reg { Reg(const char* n, std::function<void()> f) { Tests().push_back({n, f}); } };
#define TEST(name) static void name(); static Reg reg_##name(#name, name); static void name()

/** The game's own level, two others, and the game's after 220 rebuilds. */
struct Sample { std::string name; World w; std::vector<RegionBuild> built; };
static const std::vector<Sample>& Samples() {
  static std::vector<Sample> all;
  if (!all.empty()) return all;
  for (uint32_t seed : {20190513u, 7u, 4242u}) {
    all.push_back({"seed " + std::to_string(seed), World(), {}});
    StartInfo s;
    CHECK(BuildStartingWorld(all.back().w, seed, s, Level1()), "start world, seed %u", seed);
  }
  const World first = all[0].w;
  all.push_back({"rebuilt", first, {}});
  World& w = all.back().w;
  Rng rng(31);
  int changed = 0;
  for (int k = 0; k < 220; ++k) {
    const int idx = rng.Int(w.grid.Count());
    Recipe rc;
    rc.archetype = w.Region(idx).home;
    if (rc.archetype != "service" && rng() < 0.4) rc.archetype = rng() < 0.5 ? "storage" : "parking";
    if (rng() < 0.2) rc.mods.push_back("empty");
    GenResult g;
    if (!GenerateTx(w, {{idx, rc}}, Hash(w.seed, static_cast<uint32_t>(k), 17), g)) continue;
    w.ApplyAll(g.contents);
    ++changed;
  }
  CHECK(changed > 200, "only %d rebuilds went through", changed);
  for (Sample& q : all) for (int r = 0; r < q.w.grid.Count(); ++r) q.built.push_back(BuildRegion(q.w, r));
  return all;
}
static const Buffer& Surf(const Piece& p, Surface s) { return p.surf[static_cast<int>(s)]; }
/** Everything a wall can be made of. */
static double WallFlat(const Piece& p, double y);
static bool InBox(const Box& b, double x, double y, double z, double m = 0) {
  return x >= b.x0 - m && x <= b.x1 + m && y >= b.y0 - m && y <= b.y1 + m && z >= b.z0 - m && z <= b.z1 + m;
}
static bool InAny(const std::vector<Box>& bs, double x, double y, double z, double m = 0) {
  for (const Box& b : bs) if (InBox(b, x, y, z, m)) return true;
  return false;
}

/** Triangles that face away from their normal, or nearly: they would be left out when drawn. Curved sheets (those of the cars) have it bend along, a tread's grooves most of all. */
static int BadWinding(const Buffer& b, bool curved = false) {
  int bad = 0;
  for (size_t t = 0; t + 2 < b.idx.size(); t += 3) {
    const float *A = &b.pos[b.idx[t] * 3], *B = &b.pos[b.idx[t + 1] * 3], *C = &b.pos[b.idx[t + 2] * 3];
    float N[3] = {b.nrm[b.idx[t] * 3], b.nrm[b.idx[t] * 3 + 1], b.nrm[b.idx[t] * 3 + 2]};
    if (curved) for (size_t k = 1; k < 3; ++k) for (size_t i = 0; i < 3; ++i) N[i] += b.nrm[b.idx[t + k] * 3 + i];
    const double ux = B[0] - A[0], uy = B[1] - A[1], uz = B[2] - A[2], vx = C[0] - A[0], vy = C[1] - A[1], vz = C[2] - A[2];
    const double cx = uy * vz - uz * vy, cy = uz * vx - ux * vz, cz = ux * vy - uy * vx, len = std::sqrt(cx * cx + cy * cy + cz * cz);
    if (len < 1e-12 || (cx * N[0] + cy * N[1] + cz * N[2]) / len < (curved ? 0.15 : 0.5)) ++bad;
  }
  return bad;
}
static bool Consistent(const Buffer& b) {
  const size_t v = b.Verts();
  if (b.pos.size() != v * 3 || b.nrm.size() != v * 3 || b.uv0.size() != v * 2 || b.uv1.size() != v * 2 || b.col.size() != v * 4 || b.idx.size() % 3) return false;
  for (uint32_t i : b.idx) if (i >= v) return false;
  for (size_t k = 0; k < v; ++k) {
    const double l = std::sqrt(b.nrm[k * 3] * b.nrm[k * 3] + b.nrm[k * 3 + 1] * b.nrm[k * 3 + 1] + b.nrm[k * 3 + 2] * b.nrm[k * 3 + 2]);
    if (std::abs(l - 1) > 1e-3) return false;
  }
  for (float f : b.pos) if (!std::isfinite(f)) return false;
  for (float f : b.uv0) if (!std::isfinite(f)) return false;
  for (float f : b.col) if (!(f >= 0.f && f <= 1.f)) return false; // colours travel as 8 bits
  return true;
}
/** Area of the triangles of a buffer that lie flat at height y. */
static double FlatArea(const Buffer& b, double y) {
  double sum = 0;
  for (size_t t = 0; t + 2 < b.idx.size(); t += 3) {
    const float *A = &b.pos[b.idx[t] * 3], *B = &b.pos[b.idx[t + 1] * 3], *C = &b.pos[b.idx[t + 2] * 3];
    if (std::abs(A[1] - y) > 1e-4 || std::abs(B[1] - y) > 1e-4 || std::abs(C[1] - y) > 1e-4) continue;
    sum += std::abs((B[0] - A[0]) * (C[2] - A[2]) - (B[2] - A[2]) * (C[0] - A[0])) / 2.0;
  }
  return sum;
}

static double WallFlat(const Piece& p, double y) { return FlatArea(Surf(p, Surface::ConcreteWall), y) + FlatArea(Surf(p, Surface::BlockWall), y); }

TEST(buffers_and_surfaces) {
  for (const Sample& q : Samples()) {
    size_t tris = 0, most = 0;
    int bad = 0, badEngine = 0;
    for (const RegionBuild& b : q.built) {
      size_t n = 0;
      for (const Piece* p : {&b.main, &b.moving}) {
        CHECK(uvchecks::CoatsUnclear(*p) == 0, "%s region %d: painted corners that do not say how whole their coat is", q.name.c_str(), b.region);
        for (int s = 0; s < kSurfaces; ++s) {
          const Buffer& f = p->surf[s];
          CHECK(Consistent(f), "%s region %d %s", q.name.c_str(), b.region, SurfaceName(static_cast<Surface>(s)));
          CHECK(uvchecks::UvMoved(f) == 0, "%s region %d %s: texture coordinates", q.name.c_str(), b.region, SurfaceName(static_cast<Surface>(s)));
          CHECK(f.Empty() || Used(static_cast<Surface>(s), Layout::Bays), "%s region %d uses %s", q.name.c_str(), b.region, SurfaceName(static_cast<Surface>(s)));
          const Surface of = static_cast<Surface>(s);
          const bool curved = of == Surface::CarPaint || of == Surface::CarGlass || of == Surface::CarTrim || of == Surface::Cloth || of == Surface::Gloss;
          bad += BadWinding(f, curved);
          badEngine += BadWinding(EngineFrame(f), curved);
          n += f.Tris();
        }
      }
      tris += n;
      most = std::max(most, n);
    }
    std::printf("    %s: %zu triangles, at most %zu in a region\n", q.name.c_str(), tris, most);
    CHECK(bad == 0 && badEngine == 0, "%s: %d and %d triangles face away from their normal", q.name.c_str(), bad, badEngine);
    CHECK(tris < 2800000 && most < 160000, "%s: triangle budget", q.name.c_str());
  }
  // the first two levels share no surface but the dark (in Level 0's holes, behind Level 1's way out) and the concrete (of the slab those holes are broken through)
  for (int s = 0; s < kSurfaces; ++s) if (Used(static_cast<Surface>(s), Layout::Bays) || Used(static_cast<Surface>(s), Layout::Partitions)) CHECK((Used(static_cast<Surface>(s), Layout::Bays) != Used(static_cast<Surface>(s), Layout::Partitions)) == (static_cast<Surface>(s) != Surface::HoleDark && static_cast<Surface>(s) != Surface::ConcreteWall), "%s", SurfaceName(static_cast<Surface>(s)));
}

/** Nothing lies in the place of something else, in a region or where two of them meet: it would flicker. */
TEST(nothing_lies_twice) {
  for (const Sample& s : Samples()) {
    const std::string bad = doubled::InSquares(s.w.grid.cols, s.w.grid.Count(), [&](int k) { return &s.built[static_cast<size_t>(k)].main; });
    CHECK(bad.empty(), "%s: %s", s.name.c_str(), bad.c_str());
  }
}

TEST(floor_and_slab_closed) {
  for (const Sample& q : Samples())
    for (const RegionBuild& b : q.built) {
      const RegionState& reg = q.w.Region(b.region);
      double want = reg.rect.W() * reg.rect.D();
      for (const Rect& k : reg.content.blocks) want -= k.W() * k.D();
      const double floor = FlatArea(Surf(b.main, Surface::ConcreteFloor), 0) + FlatArea(Surf(b.main, Surface::RoadPaint), 0);
      const double slab = FlatArea(Surf(b.main, Surface::ConcreteCeiling), bays::kHeight);
      CHECK(std::abs(floor - want) < 0.01, "%s region %d: %.3f m2 of floor for %.3f", q.name.c_str(), b.region, floor, want);
      CHECK(std::abs(slab - want) < 0.01, "%s region %d: %.3f m2 of slab for %.3f", q.name.c_str(), b.region, slab, want);
      int gaps = 0;
      for (double x = reg.rect.x0 + 0.03; x < reg.rect.x1; x += 0.61)
        for (double z = reg.rect.z0 + 0.03; z < reg.rect.z1; z += 0.61) gaps += !InAny(b.main.collision, x, -0.01, z) + !InAny(b.main.collision, x, bays::kHeight + 0.01, z);
      CHECK(gaps == 0, "%s region %d: %d floor or slab samples without collision", q.name.c_str(), b.region, gaps);
    }
}

/** Collision at body height stands exactly where walls, columns, closed rooms, passages, crates and cars are. */
TEST(collision_matches_the_building) {
  for (const Sample& q : Samples()) {
    int missing = 0, phantom = 0, samples = 0;
    for (const RegionBuild& b : q.built) {
      const RegionState& reg = q.w.Region(b.region);
      std::vector<Solid> solids;
      ContentSolids(reg.content, b.region, solids);
      std::vector<Rect> rects;
      for (const Solid& s : solids) BlockRects(s, rects);
      for (const Rect& r : rects)
        for (double x : {r.x0 + 0.01, r.Cx(), r.x1 - 0.01}) for (double z : {r.z0 + 0.01, r.Cz(), r.z1 - 0.01}) for (double y : {0.1, 1.0, 1.9, 3.2}) { ++samples; missing += !InAny(b.main.collision, x, y, z); }
      for (const Crate& k : reg.content.crates) {
        ++samples;
        missing += !InAny(b.main.collision, k.r.Cx(), k.h - 0.02, k.r.Cz());
        rects.push_back(k.r);
      }
      for (const Car& k : reg.content.cars) {
        samples += 2;
        missing += !InAny(b.main.collision, k.x, bays::SizeOf(k.kind).height - 0.02, k.z) + !InAny(b.main.collision, k.x + 1.5, 0.3, k.z + 0.6);
        rects.push_back(CarRect(k));
      }
      for (double x = reg.rect.x0 + 0.05; x < reg.rect.x1; x += 0.31)
        for (double z = reg.rect.z0 + 0.05; z < reg.rect.z1; z += 0.31) {
          if (!InAny(b.main.collision, x, 1.0, z)) { if (!InAny(b.main.collision, x, 2.1, z)) continue; }
          bool known = false;
          for (const Rect& r : rects) known = known || r.Contains(x, z, 1e-6);
          phantom += !known;
        }
    }
    CHECK(missing == 0, "%s: %d of %d samples have no collision", q.name.c_str(), missing, samples);
    CHECK(phantom == 0, "%s: %d places blocked below 2.1 m with nothing standing there", q.name.c_str(), phantom);
  }
}

/** Along every line between two areas: solid from floor to slab, or an opening one can walk under. */
TEST(heads_close_every_wall_line) {
  for (const Sample& q : Samples()) {
    int openings = 0, holes = 0, low = 0, unseen = 0;
    for (int r = 0; r < q.w.grid.Count(); ++r)
      for (int side = 0; side < 2; ++side) {
        const RegionState& reg = q.w.Region(r);
        const int other = side == 0 ? q.w.Neighbour(r, -1, 0) : q.w.Neighbour(r, 0, -1);
        if (other < 0 || q.w.Region(other).area == reg.area) continue;
        const std::vector<Box>& boxes = q.built[static_cast<size_t>(r)].main.collision;
        const double line = side == 0 ? reg.rect.x0 : reg.rect.z0, a = side == 0 ? reg.rect.z0 : reg.rect.x0, b = side == 0 ? reg.rect.z1 : reg.rect.x1;
        bool inside = false;
        for (double t = a + 0.05; t < b; t += 0.1) {
          const double x = side == 0 ? line : t, z = side == 0 ? t : line;
          holes += !InAny(boxes, x, bays::kHeight - 0.05, z) || !InAny(boxes, x, bays::kGateHead + 0.05, z);
          const bool open = !InAny(boxes, x, 1.0, z);
          if (open) low += InAny(boxes, x, bays::kDoorHead - 0.05, z) || InAny(boxes, x, 0.05, z);
          if (open && !inside) ++openings;
          inside = open;
        }
        // and one sees the head: its underside is there
        for (const Box& k : boxes) if (std::abs(k.y0 - bays::kDoorHead) < 1e-9 || std::abs(k.y0 - bays::kGateHead) < 1e-9) unseen += WallFlat(q.built[static_cast<size_t>(r)].main, k.y0) < 0.01;
      }
    std::printf("    %s: %d openings between areas\n", q.name.c_str(), openings);
    CHECK(openings > 20, "%s: %d openings", q.name.c_str(), openings);
    CHECK(holes == 0, "%s: %d samples of a wall line are open above its openings", q.name.c_str(), holes);
    CHECK(low == 0, "%s: %d samples of an opening are blocked", q.name.c_str(), low);
    CHECK(unseen == 0, "%s: %d heads without an underside", q.name.c_str(), unseen);
  }
}

/** What one could walk into has collision; the rest is flat on a wall, on the floor or overhead. */
TEST(nothing_in_the_way_is_a_ghost) {
  for (const Sample& q : Samples()) {
    int ghosts = 0, overhead = 0;
    for (const RegionBuild& b : q.built)
      for (int s = 0; s < kSurfaces; ++s) {
        const Buffer& f = b.main.surf[s];
        for (size_t v = 0; v < f.Verts(); ++v) {
          const double x = f.pos[v * 3], y = f.pos[v * 3 + 1], z = f.pos[v * 3 + 2];
          if (y < 0.13 || y > 2.15) continue;
          if (!InAny(b.main.collision, x, y, z, 0.2)) { // an extinguisher on a column stands out less than half a body's width
            ++ghosts; if (ghosts < 4) std::printf("    %s region %d %s at %.2f %.2f %.2f\n", q.name.c_str(), b.region, SurfaceName(static_cast<Surface>(s)), x, y, z); }
        }
      }
    // pipes, ducts, lamps and beams stay above the doors
    for (const RegionBuild& b : q.built)
      for (Surface s : {Surface::ConcreteCeiling, Surface::TubeLens}) {
        const Buffer& f = Surf(b.main, s);
        for (size_t v = 0; v < f.Verts(); ++v) overhead += f.pos[v * 3 + 1] < 2.3f;
      }
    CHECK(ghosts == 0, "%s: %d vertices in a walker's way without collision", q.name.c_str(), ghosts);
    CHECK(overhead == 0, "%s: %d vertices of beams or lamps too low", q.name.c_str(), overhead);
  }
}

using Key = std::array<float, 15>;
static std::multiset<Key> Verts(const Buffer& b) {
  std::multiset<Key> out;
  for (size_t v = 0; v < b.Verts(); ++v) {
    Key k{};
    for (size_t i = 0; i < 3; ++i) { k[i] = b.pos[v * 3 + i]; k[3 + i] = b.nrm[v * 3 + i]; }
    for (size_t i = 0; i < 2; ++i) { k[6 + i] = b.uv0[v * 2 + i]; k[8 + i] = b.uv1[v * 2 + i]; }
    for (size_t i = 0; i < 4; ++i) k[10 + i] = b.col[v * 4 + i];
    out.insert(k);
  }
  return out;
}
/** A stand-in is drawn in the owner's place: it must be a part of the owner's own mesh, to the bit or to the hair Settle moves things by. */
TEST(edge_standins_match_owner) {
  const Sample& q = Samples()[3];
  int checked = 0, differ = 0, open = 0, far = 0;
  for (int r = 0; r < q.w.grid.Count(); ++r)
    for (int side = 0; side < 2; ++side) {
      const int owner = EdgeOwner(q.w, r, side);
      const Piece e = BuildEdge(q.w, r, side);
      if (owner < 0) { CHECK(e.Empty(), "region %d side %d on the map edge has a stand-in", r, side); continue; }
      const RegionBuild& o = q.built[static_cast<size_t>(owner)];
      for (int s = 0; s < kSurfaces; ++s) {
        if (e.surf[s].Empty()) continue;
        const std::multiset<Key> mine = Verts(e.surf[s]), theirs = Verts(o.main.surf[s]);
        ++checked;
        std::vector<Key> other;
        std::set_difference(mine.begin(), mine.end(), theirs.begin(), theirs.end(), std::back_inserter(other));
        for (const Key& k : other) { // set apart from something that only the owner has there: the same, a hair further out
          bool near = false;
          for (const Key& t : theirs) near = near || (std::equal(k.begin() + 3, k.end(), t.begin() + 3) && std::abs(k[0] - t[0]) + std::abs(k[1] - t[1]) + std::abs(k[2] - t[2]) < .0011f);
          far += !near;
        }
      }
      for (const Box& k : e.collision) {
        bool found = false;
        for (const Box& m : o.main.collision) found = found || std::memcmp(&k, &m, sizeof(Box)) == 0;
        differ += !found;
      }
      // and it is all of the owner's line: closed above every opening
      if (q.w.Region(owner).area == q.w.Region(r).area) continue;
      const Rect& o1 = q.w.Region(owner).rect;
      for (double t = 0.05; t < (side == 0 ? o1.D() : o1.W()); t += 0.2)
        open += !InAny(e.collision, side == 0 ? o1.x0 : o1.x0 + t, bays::kGateHead + 0.1, side == 0 ? o1.z0 + t : o1.z0);
    }
  std::printf("    %d stand-in buffers compared\n", checked);
  CHECK(open == 0, "%d samples above the openings are missing from a stand-in", open);
  CHECK(checked > 60 && differ == 0 && far == 0, "%d walls of %d stand-ins, and %d corners of them, differ from the owner's", differ, checked, far);
}

TEST(shell_closes_map) {
  const Piece s = BuildShell(Samples()[0].w);
  CHECK(s.collision.size() == 4, "four shell walls");
  for (double t = -kHalf; t <= kHalf; t += 0.5)
    for (double y : {0.05, 1.0, bays::kHeight - 0.05})
      CHECK(InAny(s.collision, t, y, -kHalf) && InAny(s.collision, t, y, kHalf) && InAny(s.collision, -kHalf, y, t) && InAny(s.collision, kHalf, y, t), "shell at %.1f, %.2f m up", t, y);
  CHECK(!Surf(s, Surface::ConcreteWall).Empty() && Surf(s, Surface::Wallpaper).Empty(), "concrete");
}

TEST(tubes_and_lenses) {
  for (const Sample& q : Samples()) {
    int lit = 0;
    for (const RegionBuild& b : q.built) {
      const RegionContent& c = q.w.Region(b.region).content;
      const std::vector<Fixture> all = AllFixtures(c);
      CHECK(b.lens == Surface::TubeLens && b.lens == LensSurface(LevelOf(q.w).layout), "lens surface");
      CHECK(b.lenses.size() == all.size(), "%s region %d: %zu lenses for %zu fixtures", q.name.c_str(), b.region, b.lenses.size(), all.size());
      const Buffer& lens = Surf(b.main, b.lens);
      const double lamp = LampHeight(q.w, b.region);
      size_t covered = 0;
      for (size_t k = 0; k < b.lenses.size() && k < all.size(); ++k) {
        const LensRef& ref = b.lenses[k];
        const Fixture& f = all[k];
        double lo[3] = {1e9, 1e9, 1e9}, hi[3] = {-1e9, -1e9, -1e9};
        const float want = f.off ? 0.f : static_cast<float>(std::min(1.0, f.intensity * (k < c.fixtures.size() ? 1 : LevelOf(q.w).passageLight)));
        for (uint32_t v = ref.first; v < ref.first + ref.count; ++v) {
          for (int i = 0; i < 3; ++i) { lo[i] = std::min<double>(lo[i], lens.pos[v * 3 + i]); hi[i] = std::max<double>(hi[i], lens.pos[v * 3 + i]); }
          CHECK(std::abs(lens.col[v * 4] - want) < 1e-6, "initial brightness");
        }
        covered += ref.count;
        lit += want > 0;
        const double lng = f.alongX ? hi[0] - lo[0] : hi[2] - lo[2], thick = f.alongX ? hi[2] - lo[2] : hi[0] - lo[0];
        CHECK(ref.fixture == static_cast<int>(k) && std::abs(lng - 1.17) < 1e-4 && thick < 0.05, "tube %zu is %.2f x %.3f m", k, lng, thick);
        CHECK(std::abs((lo[0] + hi[0]) / 2 - f.x) < 1e-3 && std::abs((lo[2] + hi[2]) / 2 - f.z) < 1e-3, "tube over its fixture");
        CHECK(lo[1] >= lamp && hi[1] < lamp + 0.05, "tube at the lamp height");
      }
      CHECK(covered == lens.Verts(), "every tube vertex belongs to a lens");
    }
    CHECK(lit > 40, "%s: %d tubes lit", q.name.c_str(), lit);
  }
}

/** One steps from one passage into another without noticing, so their insides are equal - texture included. */
TEST(passages_alike_inside) {
  std::vector<std::vector<Key>> insides;
  int turned = 0;
  for (const Sample& q : Samples())
    for (const RegionBuild& b : q.built)
      for (const Passage& p : q.w.Region(b.region).content.passages) {
        const Rect f = Footprint(p);
        std::vector<Key> in;
        for (int s = 0; s < kSurfaces; ++s) {
          const Buffer& m = b.main.surf[s];
          for (size_t v = 0; v < m.Verts(); ++v) {
            const double x = m.pos[v * 3], z = m.pos[v * 3 + 2];
            // faces whose middle is inside; the outer faces of the passage's shell belong to the corridor
            const size_t face = v / 4 * 4;
            if (!f.Contains((m.pos[face * 3] + m.pos[(face + 2) * 3]) / 2.0, (m.pos[face * 3 + 2] + m.pos[(face + 2) * 3 + 2]) / 2.0, -0.02)) continue;
            Key k{};
            double lx, lz, nx, nz;
            ToLocal(p, x, z, lx, lz);
            ToLocal(p, x + m.nrm[v * 3], z + m.nrm[v * 3 + 2], nx, nz);
            // (off-centre steps: a value that sits between two of them would fall either way)
            auto round = [](double a) { const double r = std::round(a * 400 + 0.31) / 400; return static_cast<float>(r == 0 ? 0 : r); };
            const float vals[15] = {static_cast<float>(s), round(lx), round(m.pos[v * 3 + 1]), round(lz), round(nx - lx), round(m.nrm[v * 3 + 1]), round(nz - lz),
                                    round(m.uv0[v * 2]), round(m.uv0[v * 2 + 1]), round(m.uv1[v * 2]), round(m.uv1[v * 2 + 1]), round(m.col[v * 4]), round(m.col[v * 4 + 1]), round(m.col[v * 4 + 2]), round(m.col[v * 4 + 3])};
            // steel and tubes are far smaller than their texture: only their shape matters
            const bool small = s == static_cast<int>(Surface::Metal) || s == static_cast<int>(Surface::TubeLens);
            for (size_t i = 0; i < 15; ++i) k[i] = small && i >= 7 ? 0.f : vals[i];
            in.push_back(k);
          }
        }
        std::sort(in.begin(), in.end());
        insides.push_back(in);
        turned += p.rot != 0;
      }
  std::printf("    %zu passages, %d turned round, %zu vertices inside each\n", insides.size(), turned, insides.empty() ? 0 : insides[0].size());
  CHECK(insides.size() >= 8 && turned > 0, "enough passages to compare");
  int differ = 0;
  for (size_t k = 1; k < insides.size(); ++k) {
    if (insides[k] == insides[0]) continue;
    if (++differ > 2) continue;
    std::printf("    passage %zu: %zu vertices", k, insides[k].size());
    for (size_t v = 0; v < std::min(insides[k].size(), insides[0].size()); ++v)
      if (insides[k][v] != insides[0][v]) { for (int i = 0; i < 15; ++i) std::printf(" %g/%g", insides[0][v][i], insides[k][v][i]); break; }
    std::printf("\n");
  }
  CHECK(differ == 0 && !insides.empty() && insides[0].size() > 60, "%d passages look different inside", differ);
}

/** Read the numbers off the columns as a visitor would. */
TEST(column_numbers) {
  int columns = 0, wrong = 0, sidesDiffer = 0, mirrored = 0, outOfAtlas = 0;
  std::map<std::string, int> seen;
  const Sample& q = Samples()[0];
  for (const Sample& sample : Samples())
    for (const RegionBuild& b : sample.built) {
      const RegionState& reg = sample.w.Region(b.region);
      const Buffer& m = Surf(b.main, Surface::ColumnMark);
      for (float u : m.uv0) outOfAtlas += u < -1e-6 || u > 1 + 1e-6;
      for (const Pillar& pl : reg.content.pillars) {
        std::set<std::string> reads;
        for (int side = 0; side < 4; ++side) {
          const double nx = side == 0 ? 1 : side == 1 ? -1 : 0, nz = side == 2 ? 1 : side == 3 ? -1 : 0;
          std::vector<std::pair<double, int>> glyphs;
          for (size_t v = 0; v + 3 < m.Verts(); v += 4) {
            const double x = (m.pos[v * 3] + m.pos[(v + 2) * 3]) / 2 - pl.x, z = (m.pos[v * 3 + 2] + m.pos[(v + 2) * 3 + 2]) / 2 - pl.z;
            if (std::abs(x) > 0.41 || std::abs(z) > 0.41 || m.nrm[v * 3] * nx + m.nrm[v * 3 + 2] * nz < 0.9) continue;
            // a viewer looking at the face along -n has (nz, -nx) on the right
            const double right = x * nz - z * nx;
            const double u = (m.uv0[v * 2] + m.uv0[(v + 2) * 2]) / 2, t = (m.uv0[v * 2 + 1] + m.uv0[(v + 2) * 2 + 1]) / 2;
            const double du = m.uv0[(v + 1) * 2] - m.uv0[v * 2], dr = (m.pos[(v + 1) * 3] - m.pos[v * 3]) * nz - (m.pos[(v + 1) * 3 + 2] - m.pos[v * 3 + 2]) * nx;
            mirrored += du * dr <= 0;
            mirrored += (m.uv0[(v + 2) * 2 + 1] - m.uv0[(v + 1) * 2 + 1]) * (m.pos[(v + 2) * 3 + 1] - m.pos[(v + 1) * 3 + 1]) >= 0; // v runs down
            glyphs.emplace_back(right, static_cast<int>(t * kMarkRows) * kMarkCols + static_cast<int>(u * kMarkCols));
          }
          std::sort(glyphs.begin(), glyphs.end());
          std::string text;
          for (const auto& g : glyphs) if (g.second < kMarkBlank) text += g.second < kMarkDigits ? static_cast<char>('A' + g.second) : static_cast<char>('0' + g.second - kMarkDigits);
          reads.insert(text);
        }
        ++columns;
        sidesDiffer += reads.size() != 1;
        const std::string want = std::string(1, static_cast<char>('A' + 2 * reg.i + (pl.x > reg.rect.Cx() ? 1 : 0))) + std::to_string(reg.j + 1);
        if (*reads.begin() != want) ++wrong;
        if (&sample == &q) ++seen[*reads.begin()];
      }
    }
  std::printf("    %d columns read, %d with a wrong number, e.g. %s\n", columns, wrong, seen.empty() ? "-" : seen.rbegin()->first.c_str());
  CHECK(columns > 300 && sidesDiffer == 0, "%d columns read differently from another side", sidesDiffer);
  CHECK(mirrored == 0 && outOfAtlas == 0, "%d mirrored characters, %d off the sheet", mirrored, outOfAtlas);
  CHECK(wrong > columns / 50 && wrong < columns / 8, "%d of %d numbers are wrong: now and then, not often", wrong, columns);
}

/** The leaf of the way out: a steel door like the others there, where it hangs and how it swings. */
TEST(the_way_out_swings) {
  int bad = 0, outside = 0, leaves = 0;
  for (uint32_t pick : {0u, 1u, 2u, 3u, 5u, 9u}) {
    World w = Samples()[0].w;
    ChooseExit(w, pick);
    const ExitDoor e = ExitDoorOf(w);
    const ExitLeaf leaf = BuildExitLeaf(w);
    for (int s = 0; s < kSurfaces; ++s) { const Buffer& f = leaf.piece.surf[s]; bad += !Consistent(f) || BadWinding(f) || BadWinding(EngineFrame(f)) || (!f.Empty() && static_cast<Surface>(s) != Surface::Metal); }
    bad += !leaf.piece.collision.empty() || Surf(leaf.piece, Surface::Metal).Empty();
    ++leaves;
    // shut it fills the frame, a lever's depth proud at most; swung in, it stays inside the dark
    for (const double turn : {0.0, kExitSwingDeg}) {
      const double t = turn * leaf.swing * 3.14159265358979 / 180, c = std::cos(t), n = std::sin(t);
      const Buffer& m = Surf(leaf.piece, Surface::Metal);
      for (size_t v = 0; v < m.Verts(); ++v) {
        const float* p = &m.pos[v * 3];
        const double x = leaf.x + p[0] * c - p[2] * n, z = leaf.z + p[0] * n + p[2] * c, in = (e.x - x) * e.nx;
        outside += std::abs(z - e.z) > exitdoor::kLeafHalf + (turn > 0 ? 0.05 : 1e-6) || in < -0.08 || in > (turn > 0 ? 1.05 : 0.04);
        if (turn > 0) outside += z < e.z + exitdoor::kLeafHalf - 0.2; // against the side away from the keypad
      }
    }
  }
  CHECK(bad == 0, "%d bad buffers", bad);
  CHECK(outside == 0 && leaves == 6, "%d corners out of place", outside);
}

/** The keypad: small, on the wall beside the door, and what one reads on it is what the lock takes. */
TEST(the_keypad) {
  int bad = 0, astray = 0, misread = 0, unlike = 0, pads = 0, inTheWay = 0;
  std::set<std::vector<float>> looks;
  for (uint32_t pick : {0u, 1u, 2u, 3u, 5u, 9u}) {
    World w = Samples()[0].w;
    ChooseExit(w, pick);
    const ExitDoor e = ExitDoorOf(w);
    const double pz = e.z - exitpad::kOff;
    for (const std::string& typed : {std::string(), std::string("K"), std::string("A10")})
      for (const PadLamp lamp : {PadLamp::Locked, PadLamp::Wrong, PadLamp::Dead, PadLamp::Open})
        for (int key : {-1, 0, 13, exitpad::kEnterKey}) {
          PadLook look;
          look.typed = typed; look.lamp = lamp; look.pressed = key; look.aimed = key < 0 ? 7 : -1;
          const Piece p = BuildExitPad(w, look);
          ++pads;
          for (int s = 0; s < kSurfaces; ++s) {
            const Buffer& f = p.surf[s];
            bad += !Consistent(f) || BadWinding(f) || BadWinding(EngineFrame(f)) || !(f.Empty() || Used(static_cast<Surface>(s), Layout::Bays));
            for (size_t v = 0; v < f.Verts(); ++v) {
              const double out = (f.pos[v * 3] - e.x) * e.nx, up = f.pos[v * 3 + 1], off = std::abs(f.pos[v * 3 + 2] - pz);
              const bool cable = off < 0.011 && up >= exitpad::kPadHigh - 1e-3; // (a hair to spare: Settle)
              astray += out < -3e-4 || out > 0.05 || off > 0.1 || (!cable && (up < exitpad::kPadLow - 0.01 || up > exitpad::kPadHigh + 0.01));
            }
          }
          bad += !p.collision.empty();
          // read it: every character by its place on the wall; the keys as ExitAim finds them, the display from left to right
          const Buffer& g = Surf(p, Surface::KeyGlow);
          std::vector<std::pair<double, int>> shown;
          std::map<int, int> keys;
          for (size_t v = 0; v + 3 < g.Verts(); v += 4) {
            const int cell = static_cast<int>((g.uv0[v * 2 + 1] + g.uv0[(v + 2) * 2 + 1]) / 2 * kMarkRows) * kMarkCols + static_cast<int>((g.uv0[v * 2] + g.uv0[(v + 2) * 2]) / 2 * kMarkCols);
            const double y = (g.pos[v * 3 + 1] + g.pos[(v + 2) * 3 + 1]) / 2, z = (g.pos[v * 3 + 2] + g.pos[(v + 2) * 3 + 2]) / 2;
            if (cell == kMarkSolid) continue; // the lamp
            if (y > exitpad::kPadHigh - exitpad::kEdge - exitpad::kScreenHigh) { shown.emplace_back((z - pz) * -e.nx, cell); continue; }
            const int hit = ExitAim(w, e.x + e.nx * 0.6, y, z, -e.nx, 0, 0);
            ++keys[hit];
            unlike += hit < 0 || cell != (hit == exitpad::kClearKey ? kMarkCross : hit == exitpad::kEnterKey ? kMarkEnter : hit);
          }
          unlike += keys.size() != static_cast<size_t>(exitpad::kKeys);
          std::sort(shown.begin(), shown.end());
          std::string text;
          for (const auto& q : shown) text += q.second < kMarkDigits ? static_cast<char>('A' + q.second) : static_cast<char>('0' + q.second - kMarkDigits);
          misread += text != typed;
          if (pick == 0) { std::vector<float> all = g.col; all.insert(all.end(), g.pos.begin(), g.pos.end()); looks.insert(all); }
        }
    // nothing else hangs there
    const RegionBuild b = BuildRegion(w, w.exit.region);
    for (int s = 0; s < kSurfaces; ++s) {
      const Buffer& f = b.main.surf[s];
      if (static_cast<Surface>(s) == Surface::Stain) continue;
      for (size_t v = 0; v < f.Verts(); ++v) {
        const double out = (f.pos[v * 3] - e.x) * e.nx;
        inTheWay += out > 1e-3 && out < 0.3 && f.pos[v * 3 + 1] > exitpad::kPadLow && f.pos[v * 3 + 1] < exitpad::kPadHigh && std::abs(f.pos[v * 3 + 2] - pz) < 0.15;
      }
    }
  }
  std::printf("    %d pads read\n", pads);
  CHECK(bad == 0 && astray == 0, "%d bad buffers, %d corners astray", bad, astray);
  CHECK(misread == 0 && unlike == 0, "%d displays misread, %d keys that say something else than they type", misread, unlike);
  CHECK(looks.size() == 3 * 4 * 4, "%zu of 48 looks can be told apart", looks.size());
  CHECK(inTheWay == 0, "%d corners in front of the pad", inTheWay);
}

/** Cars: whole, on their wheels, inside the floor they are said to take up, and not all alike. */
TEST(cars_stand_where_they_should) {
  int cars = 0, out = 0, floating = 0, most = 0, bad = 0;
  std::map<int, int> kinds;
  std::set<std::string> looks;
  for (const Sample& q : Samples())
    for (const RegionBuild& b : q.built) {
      World bare = q.w;
      const std::vector<Car> all = q.w.Region(b.region).content.cars;
      if (all.empty() || (&q != &Samples()[0] && b.region % 4)) continue;
      size_t with = 0;
      for (int s = 0; s < kSurfaces; ++s) with += b.main.surf[s].Tris();
      for (const Car& c : all) {
        bare.Region(b.region).content.cars = {c};
        const Piece one = BuildRegion(bare, b.region).main;
        bare.Region(b.region).content.cars.clear();
        const Piece none = BuildRegion(bare, b.region).main;
        const Rect f = CarRect(c);
        const double high = bays::SizeOf(c.kind).height;
        double low = 9, top = 0;
        size_t tris = 0;
        std::string look = std::to_string(static_cast<int>(c.kind));
        for (const Surface s : {Surface::CarPaint, Surface::CarGlass, Surface::CarTrim, Surface::Cloth, Surface::Gloss}) {
          const Buffer &x = Surf(one, s), &y = Surf(none, s);
          tris += x.Tris() - y.Tris();
          bad += !Consistent(x) || x.Verts() < y.Verts();
          for (size_t v = y.Verts(); v < x.Verts(); ++v) { // the car's own come last
            const double py = x.pos[v * 3 + 1];
            low = std::min(low, py); top = std::max(top, py);
            out += !f.Contains(x.pos[v * 3], x.pos[v * 3 + 2], 0.03) || py > high + 0.02 || py < -0.005;
          }
          if (s == Surface::CarPaint && x.Verts() > y.Verts()) for (int i = 0; i < 3; ++i) look += ' ' + std::to_string(static_cast<int>(20 * x.col[y.Verts() * 4 + static_cast<size_t>(i)]));
        }
        ++cars;
        ++kinds[static_cast<int>(c.kind)];
        looks.insert(look);
        floating += low > 0.05 || low < 0 || top < 0.8 * high;
        most = std::max(most, static_cast<int>(tris));
      }
      CHECK(with > 0, "region %d", b.region);
    }
  std::printf("    %d cars of %zu kinds, %zu different to look at, at most %d triangles each\n", cars, kinds.size(), looks.size(), most);
  CHECK(cars > 80 && kinds.size() == static_cast<size_t>(CarKind::Count) && looks.size() > 12, "%d cars, %zu kinds, %zu looks", cars, kinds.size(), looks.size());
  CHECK(out == 0 && floating == 0 && bad == 0, "%d corners outside, %d floating or cut off, %d bad buffers", out, floating, bad);
  CHECK(most < 32000, "%d triangles in one car", most);
}

/** Halls differ from one another, and none is one tone from end to end. */
TEST(halls_do_not_look_alike) {
  const Sample& q = Samples()[0];
  std::map<int, std::array<double, 6>> tone; // by area: walls and columns, floor
  std::map<int, std::array<double, 2>> weight;
  std::map<int, std::set<int>> stains;
  int loose = 0, spilt = 0, blocks = 0, marks = 0;
  std::vector<Box> solid; // of the whole building, without crates and cars: they stand on some of the stains
  std::vector<Rect> under;
  for (const RegionState& r : q.w.regions) { for (const Car& k : r.content.cars) under.push_back(CarRect(k)); for (const Crate& k : r.content.crates) under.push_back(k.r); }
  for (const RegionBuild& b : q.built)
    for (const Box& k : b.main.collision) {
      bool placed = false;
      for (const Rect& r : under) placed = placed || (k.x0 == r.x0 && k.z0 == r.z0 && k.x1 == r.x1);
      if (!placed) solid.push_back(k);
    }
  for (const RegionBuild& b : q.built) {
    const int area = q.w.Region(b.region).area;
    for (const Surface s : {Surface::ConcreteWall, Surface::BlockWall, Surface::ConcreteFloor}) {
      const Buffer& f = Surf(b.main, s);
      const size_t at = s == Surface::ConcreteFloor ? 3 : 0;
      for (size_t t = 0; t + 2 < f.idx.size(); t += 3) {
        const float *A = &f.pos[f.idx[t] * 3], *B = &f.pos[f.idx[t + 1] * 3], *C = &f.pos[f.idx[t + 2] * 3];
        const double u[3] = {B[0] - A[0], B[1] - A[1], B[2] - A[2]}, v[3] = {C[0] - A[0], C[1] - A[1], C[2] - A[2]};
        const double m = std::sqrt(std::pow(u[1] * v[2] - u[2] * v[1], 2) + std::pow(u[2] * v[0] - u[0] * v[2], 2) + std::pow(u[0] * v[1] - u[1] * v[0], 2)) / 2;
        for (size_t i = 0; i < 3; ++i) tone[area][at + i] += m * f.col[f.idx[t] * 4 + i];
        weight[area][at / 3] += m;
      }
      blocks += s == Surface::BlockWall && !f.Empty();
    }
    // every stain lies on something (maybe with something else before it), and takes up one cell of the sheet
    const Buffer& m = Surf(b.main, Surface::Stain);
    for (size_t v = 0; v + 3 < m.Verts(); v += 4) {
      ++marks;
      double lo[2] = {9, 9}, hi[2] = {-9, -9}, c[3] = {};
      for (size_t k = 0; k < 4; ++k) {
        for (size_t i = 0; i < 2; ++i) { lo[i] = std::min<double>(lo[i], m.uv0[(v + k) * 2 + i]); hi[i] = std::max<double>(hi[i], m.uv0[(v + k) * 2 + i]); }
        for (size_t i = 0; i < 3; ++i) c[i] += m.pos[(v + k) * 3 + i] / 4.0;
      }
      const int cell = static_cast<int>((lo[1] + hi[1]) / 2 * kStainRows) * kStainCols + static_cast<int>((lo[0] + hi[0]) / 2 * kStainCols);
      spilt += lo[0] < static_cast<double>(cell % kStainCols) / kStainCols - 1e-5 || hi[0] > static_cast<double>(cell % kStainCols + 1) / kStainCols + 1e-5 || lo[1] < static_cast<double>(cell / kStainCols) / kStainRows - 1e-5 || hi[1] > static_cast<double>(cell / kStainCols + 1) / kStainRows + 1e-5;
      stains[area].insert(cell);
      const float* n = &m.nrm[v * 3];
      const bool off = !InAny(solid, c[0] - n[0] * 0.03, c[1] - n[1] * 0.03, c[2] - n[2] * 0.03);
      if (off && loose++ < 4) std::printf("    region %d: stain %d at %.2f %.2f %.2f\n", b.region, cell, c[0], c[1], c[2]);
    }
  }
  std::set<std::string> walls, floors;
  size_t fewest = 99;
  for (auto& kv : tone) {
    std::string a, f;
    for (size_t i = 0; i < 3; ++i) { a += ' ' + std::to_string(static_cast<int>(33 * kv.second[i] / weight[kv.first][0])); f += ' ' + std::to_string(static_cast<int>(33 * kv.second[3 + i] / weight[kv.first][1])); }
    walls.insert(a); floors.insert(f);
    fewest = std::min(fewest, stains[kv.first].size());
  }
  std::printf("    %zu areas: %zu tones of wall, %zu of floor, %d regions with blockwork, %d stains, at least %zu kinds of them in an area\n", tone.size(), walls.size(), floors.size(), blocks, marks, fewest);
  CHECK(walls.size() * 3 >= tone.size() * 2 && floors.size() >= 3, "%zu tones of wall and %zu of floor for %zu areas", walls.size(), floors.size(), tone.size());
  CHECK(blocks > 5 && marks > 300 && fewest >= 4, "%d regions with blockwork, %d stains", blocks, marks);
  CHECK(loose == 0 && spilt == 0, "%d stains in mid-air, %d showing two cells", loose, spilt);
}

/** A region is put together while the player walks: it must not hold the game up. */
TEST(building_is_quick) {
  const World& w = Samples()[3].w;
  double sum = 0;
  std::vector<double> ms;
  for (int round = 0; round < 3; ++round) for (int r = 0; r < w.grid.Count(); ++r) {
    const auto t0 = std::chrono::steady_clock::now();
    const RegionBuild b = BuildRegion(w, r);
    ms.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
    sum += ms.back();
    CHECK(b.region == r, "region %d", r);
  }
  std::sort(ms.begin(), ms.end());
  std::printf("    %.2f ms on average, %.2f ms for 1 in 20, %.2f ms at most\n", sum / static_cast<double>(ms.size()), ms[ms.size() * 19 / 20], ms.back());
  CHECK(ms[ms.size() / 2] < 10, "half of them take longer than %.1f ms", ms[ms.size() / 2]);
}

/** Shut, the way out is a wall like any other; open, one can walk into it and nowhere else. */
TEST(the_way_out_opens) {
  for (uint32_t pick : {0u, 1u, 4u, 7u}) {
    World w = Samples()[0].w;
    ChooseExit(w, pick);
    const ExitDoor e = ExitDoorOf(w);
    const RegionBuild shut = BuildRegion(w, w.exit.region);
    const auto in = [&](const RegionBuild& b, double deep, double a, double y) { return InAny(b.main.collision, e.x - e.nx * deep, y, e.z + a); };
    CHECK(in(shut, 0.01, 0, 1) && in(shut, 1, 0.3, 1) && Surf(shut.main, Surface::HoleDark).Empty(), "shut: solid");
    w.exit.open = true;
    const RegionBuild open = BuildRegion(w, w.exit.region);
    const Box shutBox = BuildExitLeaf(w).shut;
    for (double a = -0.49; a < 0.5; a += 0.07) for (double y = 0.05; y < 2.09; y += 0.2) CHECK(InBox(shutBox, e.x - e.nx * 0.01, y, e.z + a) && !InBox(shutBox, e.x + e.nx * 0.01, y, e.z + a), "the leaf fills the doorway");
    int blocked = 0, leaks = 0, changed = 0;
    for (double deep = -0.5; deep < exitdoor::kDepth - 0.01; deep += 0.05) for (double a = -0.49; a < 0.5; a += 0.07) for (double y = 0.05; y < 2.09; y += 0.2) blocked += in(open, deep, a, y);
    for (double a = -0.6; a < 0.61; a += 0.05) for (double y = 0.05; y < 3.3; y += 0.2) {
      leaks += !in(open, exitdoor::kDepth + 0.02, a, y); // the back
      if (std::abs(a) > 0.51 || y > 2.11) leaks += !in(open, 0.7, a, y);
    }
    const Rect& r = w.Region(w.exit.region).rect;
    for (double x = r.x0 + 0.05; x < r.x1; x += 0.21) for (double z = r.z0 + 0.05; z < r.z1; z += 0.21) for (double y : {-0.05, 0.4, 1.5, 2.5, 3.31}) {
      const double deep = (e.x - x) * e.nx;
      if (deep > 0 && deep < exitdoor::kDepth && std::abs(z - e.z) < exitdoor::kLeafHalf && y > 0 && y < exitdoor::kLeafTop) continue;
      changed += InAny(open.main.collision, x, y, z) != InAny(shut.main.collision, x, y, z);
    }
    CHECK(blocked == 0 && leaks == 0 && changed == 0, "open: %d samples blocked, %d holes, %d changed elsewhere", blocked, leaks, changed);
    // seen from the corridor, the dark is closed all round, and the wall about it is whole
    const Buffer& k = Surf(open.main, Surface::HoleDark);
    double dark = 0;
    for (size_t t = 0; t + 2 < k.idx.size(); t += 3) {
      const float *A = &k.pos[k.idx[t] * 3], *B = &k.pos[k.idx[t + 1] * 3], *C = &k.pos[k.idx[t + 2] * 3];
      const double u[3] = {B[0] - A[0], B[1] - A[1], B[2] - A[2]}, v[3] = {C[0] - A[0], C[1] - A[1], C[2] - A[2]};
      dark += std::sqrt(std::pow(u[1] * v[2] - u[2] * v[1], 2) + std::pow(u[2] * v[0] - u[0] * v[2], 2) + std::pow(u[0] * v[1] - u[1] * v[0], 2)) / 2;
    }
    const double wd = 2 * exitdoor::kLeafHalf, want = 2 * exitdoor::kDepth * exitdoor::kLeafTop + 2 * exitdoor::kDepth * wd + wd * exitdoor::kLeafTop;
    CHECK(std::abs(dark - want) < 1e-3 && BadWinding(k) == 0 && Consistent(k), "%.2f m2 of dark for %.2f", dark, want);
    const auto wall = [&](const RegionBuild& b) { double sum = 0; for (const Surface s : {Surface::ConcreteWall, Surface::BlockWall}) { const Buffer& f = Surf(b.main, s); for (size_t v = 0; v + 3 < f.Verts(); v += 4) if (std::abs(f.pos[v * 3] - e.x) < 1e-4 && std::abs(f.nrm[v * 3]) > 0.9) sum += std::abs((f.pos[(v + 2) * 3 + 2] - f.pos[v * 3 + 2]) * (f.pos[(v + 2) * 3 + 1] - f.pos[v * 3 + 1])); } return sum; };
    CHECK(std::abs(wall(shut) - wall(open) - wd * exitdoor::kLeafTop) < 1e-3, "%.2f m2 of wall gone", wall(shut) - wall(open));
  }
}

/** Doors that do not open stand on a closed room, not on open floor or in a passage's way. */
TEST(fake_doors_and_pipes_in_place) {
  int doors = 0, bad = 0, inside = 0;
  for (const Sample& q : Samples())
    for (const RegionBuild& b : q.built) {
      const RegionState& reg = q.w.Region(b.region);
      const Buffer& m = Surf(b.main, Surface::Metal);
      std::vector<Rect> solid = reg.content.blocks;
      for (const Passage& p : reg.content.passages) solid.push_back(Footprint(p));
      // pipes (the only long steel up there) stop at closed rooms and passages
      for (const Surface s : {Surface::Metal, Surface::ConcreteCeiling})
        for (size_t v = 0; v + 3 < Surf(b.main, s).Verts(); v += 4) {
          const float *A = &Surf(b.main, s).pos[v * 3], *C = A + 6;
          if (std::min(A[1], C[1]) < 2.45f || std::max(A[1], C[1]) > (s == Surface::Metal ? 3.1f : 3.29f)) continue;
          if (std::hypot(C[0] - A[0], C[2] - A[2]) < 1.5) continue;
          for (double t = 0.05; t < 1; t += 0.05) for (const Rect& r : solid) inside += r.Contains(A[0] + (C[0] - A[0]) * t, A[2] + (C[2] - A[2]) * t, -0.02);
        }
      for (size_t v = 0; v + 3 < m.Verts(); v += 4) { // door leaves: 1.0 x 2.1 m, 12 mm proud
        const float *A = &m.pos[v * 3], *C = &m.pos[(v + 2) * 3], *N = &m.nrm[v * 3];
        const double wide = std::hypot(C[0] - A[0], C[2] - A[2]);
        if (std::abs(wide - 1.0) > 1e-3 || std::abs(std::abs(C[1] - A[1]) - 2.1) > 1e-3) continue;
        const double x = (A[0] + C[0]) / 2, z = (A[2] + C[2]) / 2;
        bool room = false;
        for (const Rect& r : reg.content.blocks) room = room || (r.Contains(x - N[0] * 0.1, z - N[2] * 0.1) && !r.Contains(x, z));
        const bool front = !InAny(b.main.collision, x + N[0] * 0.5, 1.0, z + N[2] * 0.5);
        if (room) { ++doors; bad += !front; }
      }
    }
  std::printf("    %d locked doors\n", doors);
  CHECK(doors > 20 && bad == 0, "%d of %d doors face something solid", bad, doors);
  CHECK(inside == 0, "%d samples of pipes or beams inside a closed room or passage", inside);
}

/**
 * Free cells a troffer cannot see: the most of its floor light that arrives there at any height, with
 * the cone and with the sphere used before. `arcs`: cones that end on the lower half of a wall.
 */
struct Behind { int cells = 0, lit = 0, litBefore = 0, arcs = 0; double most = 0; };
static void AddBehind(const World& w, const Fixture& f, const TrofferReach& t, double fullR, double ceiling, Behind& b) {
  const double low = 0.1, rise = ceiling - low, plan = std::min(fullR, t.leakR);
  const BounceCone cone = BounceFor(t, fullR, rise);
  if (cone.Share(t.clearR, 0.5 * rise) > 0) ++b.arcs;
  const int n = static_cast<int>(std::ceil(std::hypot(fullR, rise) / kOcc)), ci = CellOf(f.x), cj = CellOf(f.z);
  for (int v = -n; v <= n; ++v)
    for (int u = -n; u <= n; ++u) {
      if (w.occ.At(ci + u, cj + v)) continue;
      const double x = (ci + u - 1 + 0.5) * kOcc - kHalf, z = (cj + v - 1 + 0.5) * kOcc - kHalf, r = std::hypot(x - f.x, z - f.z);
      if (r >= std::hypot(fullR, rise) || LineOfSight(w.occ, f.x, f.z, x, z)) continue;
      ++b.cells;
      double now = 0, before = 0;
      for (double up = 0.05; up < rise; up += 0.1) {
        now = std::max(now, cone.Share(r, up));
        const double q = (r * r + up * up) / (plan * plan + rise * rise);
        if (q < 1) before = std::max(before, (1 - q * q) * (1 - q * q));
      }
      b.most = std::max(b.most, now);
      b.lit += now > 0.02;
      b.litBefore += before > 0.02;
    }
}

TEST(floor_light_stays_on_its_own_side_of_walls) {
  const World& w = Samples()[3].w;
  const double ceiling = LevelOf(w).height;
  LightField field(11.0);
  Behind b;
  int tubes = 0, on = 0;
  for (const RegionState& reg : w.regions) {
    const std::vector<Fixture> all = AllFixtures(reg.content);
    for (size_t k = 0; k < all.size(); ++k) {
      const Fixture& f = all[k];
      if (f.off || w.occ.SolidAt(f.x, f.z)) continue;
      ++tubes;
      const TrofferReach& t = *field.Get(w, TrofferKey(reg.index, static_cast<int>(k)));
      on += BounceFor(t, 11.0, ceiling - 0.1).On();
      AddBehind(w, f, t, 11.0, ceiling, b);
    }
  }
  std::printf("    %d tubes, %d with floor light; of %d cells behind walls %d get some (strongest %.4f of full), %d did before\n", tubes, on, b.cells, b.lit, b.most, b.litBefore);
  CHECK(b.lit == 0, "%d cells behind walls lit from the floor, up to %.3f of full strength", b.lit, b.most);
  CHECK(b.arcs == 0, "%d cones draw an arc on the lower half of a wall", b.arcs);
  CHECK(b.litBefore > 1000, "the check would have caught the light used before (%d cells)", b.litBefore);
  CHECK(on * 100 >= tubes * 97, "%d of %d tubes light the ceiling", on, tubes);
}

/** The game's 40 lights, 11 m of reach and 40 m of view are enough for Level 1, and cheap to work out. */
TEST(light_pool_covers_the_view) {
  const World& w = Samples()[3].w;
  LightField field(11);
  std::vector<uint64_t> lit;
  double slowGet = 0;
  int tooShort = 0;
  for (int r = 0; r < w.grid.Count(); ++r) {
    const std::vector<Fixture> all = AllFixtures(w.Region(r).content);
    for (size_t k = 0; k < all.size(); ++k) {
      if (all[k].off) continue;
      lit.push_back(TrofferKey(r, static_cast<int>(k)));
      const auto t0 = std::chrono::steady_clock::now();
      const TrofferReach* t = field.Get(w, lit.back());
      slowGet = std::max(slowGet, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
      CHECK(t != nullptr, "a reach for every tube");
      int cells = 0;
      if (t) for (uint64_t b : t->bits) for (; b; b &= b - 1) ++cells;
      if (cells < 60) ++tooShort; // 2.4 m2: a tube inside a wall
    }
  }
  Rng rng(77);
  int most = 0, places = 0;
  double slowLook = 0;
  while (places < 200) {
    const double x = rng.Range(-49, 49), z = rng.Range(-49, 49), yaw = rng.Range(-3.1, 3.1);
    if (w.occ.SolidAt(x, z)) continue;
    ++places;
    const auto t0 = std::chrono::steady_clock::now();
    field.Look(w, x, z, yaw, 1.57, 40);
    slowLook = std::max(slowLook, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
    int n = 0;
    for (uint64_t key : lit) {
      const Fixture f = AllFixtures(w.Region(TrofferRegion(key)).content)[static_cast<size_t>(TrofferIndex(key))];
      n += std::hypot(f.x - x, f.z - z) < 40 && field.Lights(*field.Find(key));
    }
    most = std::max(most, n);
  }
  std::printf("    %zu lit tubes, at most %d light what is in view; reach %.2f ms, look %.2f ms at most\n", lit.size(), most, slowGet, slowLook);
  CHECK(tooShort == 0, "%d tubes light next to nothing", tooShort);
  CHECK(most <= 40, "%d lights wanted, the pool has 40", most);
  CHECK(slowGet < 20 && slowLook < 60, "reach %.1f ms, look %.1f ms", slowGet, slowLook);
}

TEST(deterministic_and_quick) {
  const World& w = Samples()[3].w;
  int differ = 0;
  double worst = 0, sum = 0;
  for (int r = 0; r < w.grid.Count(); ++r) {
    double best = 1e9;
    for (int k = 0; k < 3; ++k) {
      const auto t0 = std::chrono::steady_clock::now();
      const RegionBuild b = BuildRegion(w, r);
      best = std::min(best, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
      for (int s = 0; s < kSurfaces; ++s) {
        const Buffer &x = b.main.surf[s], &y = Samples()[3].built[static_cast<size_t>(r)].main.surf[s];
        differ += x.pos != y.pos || x.col != y.col || x.uv0 != y.uv0 || x.idx != y.idx;
      }
    }
    worst = std::max(worst, best);
    sum += best;
  }
  std::printf("    a region takes %.2f ms on average, %.2f ms at most\n", sum / w.grid.Count(), worst);
  CHECK(differ == 0, "%d buffers differ between two builds", differ);
  CHECK(worst < 12, "a region takes %.1f ms", worst); // the game waits for it; a car is made once and kept (YRCarMesh.cpp)
}

int main(int argc, char** argv) {
  int failed = 0, run = 0;
  for (const TestCase& t : Tests()) {
    if (argc > 1 && !std::strstr(t.name, argv[1])) continue;
    const int before = gFails;
    const auto t0 = std::chrono::steady_clock::now();
    std::printf("[ RUN  ] %s\n", t.name);
    std::fflush(stdout);
    t.fn();
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    ++run;
    if (gFails != before) ++failed;
    std::printf("[ %s ] %s (%.0f ms)\n", gFails == before ? " OK " : "FAIL", t.name, ms);
  }
  std::printf("%d tests, %d checks, %d failed checks, %d failed tests\n", run, gChecks, gFails, failed);
  return gFails ? 1 : 0;
}
