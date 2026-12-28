// Tests for Level 2's meshes and collision (YRPipeMesh): floors, ceilings and walls closed, collision exactly
// where the walls stand, nothing in the way that cannot be bumped into, lamps with their lenses, folded passages
// that look the same inside, the iron door and its lock, and what a chunk costs.
#include "Core/YRPlanLight.h"
#include "Core/YRRng.h"
#include "Mesh/YRPipeMesh.h"
#include "DoubledChecks.h"
#include "UvChecks.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <set>
#include <string>
#include <vector>

using namespace yr;
using namespace yr::mesh;
using pipes::Level;
using plan::P2;

static int gFails = 0, gChecks = 0;
#define CHECK(cond, ...) do { ++gChecks; if (!(cond)) { ++gFails; std::printf("    FAIL %s:%d: %s  ", __FILE__, __LINE__, #cond); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

struct TestCase { const char* name; std::function<void()> fn; };
static std::vector<TestCase>& Tests() { static std::vector<TestCase> t; return t; }
struct Reg { Reg(const char* n, std::function<void()> f) { Tests().push_back({n, f}); } };
#define TEST(name) static void name(); static Reg reg_##name(#name, name); static void name()

static constexpr double kPi = 3.14159265358979323846;

struct Sample { Level level; std::vector<ChunkBuild> built; std::vector<double> ms; };
static const Sample& The() {
  static Sample s;
  if (!s.built.empty()) return s;
  CHECK(pipes::Build(s.level, 20190513u), "the game's own level");
  for (size_t k = 0; k < s.level.map.chunks.size(); ++k) {
    const auto t0 = std::chrono::steady_clock::now();
    s.built.push_back(BuildPipeChunk(s.level, static_cast<int>(k), {}));
    s.ms.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
    for (Buffer& b : s.built.back().main.surf) { b.pos.shrink_to_fit(); b.nrm.shrink_to_fit(); b.uv0.shrink_to_fit(); b.uv1.shrink_to_fit(); b.col.shrink_to_fit(); b.idx.shrink_to_fit(); } // the level fills gigabytes
  }
  return s;
}
static const Buffer& Surf(const Piece& p, Surface s) { return p.surf[static_cast<size_t>(s)]; }
struct Tri { double p[3][3]; };
static Tri At(const Buffer& b, size_t t) { Tri o; for (int k = 0; k < 3; ++k) for (int c = 0; c < 3; ++c) o.p[k][c] = b.pos[b.idx[t * 3 + static_cast<size_t>(k)] * 3 + static_cast<size_t>(c)]; return o; }

static bool Consistent(const Buffer& b) {
  const size_t v = b.Verts();
  if (b.pos.size() != v * 3 || b.nrm.size() != v * 3 || b.uv0.size() != v * 2 || b.uv1.size() != v * 2 || b.col.size() != v * 4 || b.idx.size() % 3) return false;
  for (uint32_t i : b.idx) if (i >= v) return false;
  for (size_t k = 0; k < v; ++k) if (std::abs(std::sqrt(b.nrm[k * 3] * b.nrm[k * 3] + b.nrm[k * 3 + 1] * b.nrm[k * 3 + 1] + b.nrm[k * 3 + 2] * b.nrm[k * 3 + 2]) - 1) > 1e-3) return false;
  for (float f : b.pos) if (!std::isfinite(f)) return false;
  for (float f : b.uv0) if (!std::isfinite(f)) return false;
  for (float f : b.uv1) if (!std::isfinite(f)) return false;
  for (float f : b.col) if (!(f >= 0.f && f <= 1.f)) return false; // colours travel as 8 bits
  return true;
}
/** Triangles whose front does not face the way their normals say (slivers too small to see left out). */
static int Backwards(const Buffer& b) {
  int bad = 0;
  for (size_t t = 0; t < b.Tris(); ++t) {
    const Tri q = At(b, t);
    double e[2][3], n[3], m[3] = {0, 0, 0};
    for (int c = 0; c < 3; ++c) { e[0][c] = q.p[1][c] - q.p[0][c]; e[1][c] = q.p[2][c] - q.p[0][c]; for (int k = 0; k < 3; ++k) m[c] += b.nrm[b.idx[t * 3 + static_cast<size_t>(k)] * 3 + static_cast<size_t>(c)]; }
    for (int c = 0; c < 3; ++c) n[c] = e[0][(c + 1) % 3] * e[1][(c + 2) % 3] - e[0][(c + 2) % 3] * e[1][(c + 1) % 3];
    const double area = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    if (area < 2e-6) continue;
    bad += (n[0] * m[0] + n[1] * m[1] + n[2] * m[2]) / area < .2;
  }
  return bad;
}
static bool In(const TurnedBox& b, double x, double y, double z, double grow = 0) {
  if (y < b.y0 - grow || y > b.y1 + grow) return false;
  const double dx = x - b.x, dz = z - b.z, c = std::cos(b.turn), s = std::sin(b.turn);
  return std::abs(c * dx + s * dz) <= b.hx + grow && std::abs(-s * dx + c * dz) <= b.hz + grow;
}
/** Every box of the level that comes near a point. */
struct Solids {
  std::vector<std::vector<const TurnedBox*>> cell = std::vector<std::vector<const TurnedBox*>>(130 * 130);
  Solids() {
    for (const ChunkBuild& c : The().built) for (const TurnedBox& b : c.solid) {
      const double r = std::hypot(b.hx, b.hz) + .6;
      for (int j = static_cast<int>((b.z - r) / 4); j <= static_cast<int>((b.z + r) / 4); ++j) for (int i = static_cast<int>((b.x - r) / 4); i <= static_cast<int>((b.x + r) / 4); ++i) if (i >= 0 && j >= 0 && i < 130 && j < 130) cell[static_cast<size_t>(j) * 130 + i].push_back(&b);
    }
  }
  bool Has(double x, double y, double z, double grow = 0) const {
    if (x < 0 || z < 0 || x >= 519 || z >= 519) return false;
    for (const TurnedBox* b : cell[static_cast<size_t>(z / 4) * 130 + static_cast<size_t>(x / 4)]) if (In(*b, x, y, z, grow)) return true;
    return false;
  }
};

TEST(buffers_and_surfaces) {
  size_t all = 0, most = 0, boxes = 0;
  int bad = 0, engine = 0;
  for (const ChunkBuild& c : The().built) {
    size_t n = 0;
    for (int s = 0; s < kSurfaces; ++s) {
      const Buffer& b = c.main.surf[s];
      CHECK(Consistent(b), "chunk %d %s", c.chunk, SurfaceName(static_cast<Surface>(s)));
      CHECK(b.Empty() || Used(static_cast<Surface>(s), Layout::Pipes), "chunk %d uses %s", c.chunk, SurfaceName(static_cast<Surface>(s)));
      const int k = Backwards(b);
      if (k && bad < 5) std::printf("      chunk %d %s: %d backwards\n", c.chunk, SurfaceName(static_cast<Surface>(s)), k);
      bad += k;
      if (c.chunk % 10 == 0) engine += Backwards(EngineFrame(b));
      if (c.chunk % 5 == 0) CHECK(uvchecks::UvMoved(b) == 0, "chunk %d %s: texture coordinates", c.chunk, SurfaceName(static_cast<Surface>(s)));
      n += b.Tris();
    }
    CHECK(c.main.collision.empty(), "collision comes as turned boxes");
    CHECK(uvchecks::CoatsUnclear(c.main) == 0, "chunk %d: painted corners that do not say how whole their coat is", c.chunk);
    all += n;
    most = std::max(most, n);
    boxes = std::max(boxes, c.solid.size());
  }
  std::printf("    %zu triangles, at most %zu and %zu collision boxes in a chunk\n", all, most, boxes);
  CHECK(bad == 0 && engine == 0, "%d and %d triangles face away from their normal", bad, engine);
  CHECK(most < 300000 && boxes < 260, "budget: %zu triangles, %zu boxes", most, boxes);
  for (Surface s : {Surface::PeelPaint, Surface::BrickWall, Surface::PipeWrap, Surface::RustMetal, Surface::WarmTube, Surface::TubeLens, Surface::Metal, Surface::Timber, Surface::Stain, Surface::CarTrim}) {
    bool any = false;
    for (const ChunkBuild& c : The().built) any |= !Surf(c.main, s).Empty();
    CHECK(any, "nothing is made of %s", SurfaceName(s));
  }
  CHECK(!Used(Surface::PeelPaint, Layout::Bays) && !Used(Surface::PeelPaint, Layout::Partitions) && Used(Surface::KeyGlow, Layout::Bays) && !Used(Surface::Wallpaper, Layout::Pipes), "each level has its own");
}

/** Nothing lies in the place of something else, in a chunk or where two of them meet: it would flicker. */
TEST(nothing_lies_twice) {
  const Sample& s = The();
  const std::string bad = doubled::InSquares(s.level.map.cols, static_cast<int>(s.built.size()), [&](int k) { return &s.built[static_cast<size_t>(k)].main; });
  CHECK(bad.empty(), "%s", bad.c_str());
}

TEST(floors_ceilings_and_walls_closed) {
  const plan::Plan& m = The().level.map;
  double floor = 0, slab = 0, wall = 0, wantFlat = 0, wantWall = 0;
  int dark = 0;
  for (size_t k = 0; k < m.shapes.size(); ++k) if (!m.shapes[k].solid) for (const plan::Poly& p : m.Showing(static_cast<int>(k))) wantFlat += plan::Area(p);
  for (const plan::Side& s : m.sides) wantWall += plan::Length(s.b - s.a) * (s.y1 - s.y0);
  const auto Flat = [](const Buffer& b) { double sum = 0; for (size_t t = 0; t < b.Tris(); ++t) { const Tri q = At(b, t); sum += std::abs((q.p[1][0] - q.p[0][0]) * (q.p[2][2] - q.p[0][2]) - (q.p[1][2] - q.p[0][2]) * (q.p[2][0] - q.p[0][0])) / 2; } return sum; };
  for (const ChunkBuild& c : The().built) {
    floor += Flat(Surf(c.main, Surface::ConcreteFloor));
    slab += Flat(Surf(c.main, Surface::ConcreteCeiling));
    for (Surface s : {Surface::PeelPaint, Surface::BrickWall}) {
      const Buffer& b = Surf(c.main, s);
      for (size_t t = 0; t < b.Tris(); ++t) { const Tri q = At(b, t); double lo = 1e9, hi = -1e9, l = 0; for (int k = 0; k < 3; ++k) { lo = std::min(lo, q.p[k][1]); hi = std::max(hi, q.p[k][1]); for (int o = 0; o < k; ++o) l = std::max(l, std::hypot(q.p[k][0] - q.p[o][0], q.p[k][2] - q.p[o][2])); } wall += l * (hi - lo) / 2; }
    }
    for (float f : Surf(c.main, Surface::ConcreteFloor).col) dark += f < 0;
  }
  CHECK(std::abs(floor - wantFlat) < 3 && std::abs(slab - wantFlat) < 3, "%.1f and %.1f m2 of %.1f", floor, slab, wantFlat);
  CHECK(std::abs(wall - wantWall) < 5, "%.1f m2 of wall for %.1f", wall, wantWall);
}

TEST(collision_where_the_walls_are) {
  const plan::Plan& m = The().level.map;
  const Solids solid;
  Rng r(4);
  int through = 0, early = 0, inside = 0, tried = 0;
  while (tried < 8000) {
    const P2 q{r.Range(1, 499), r.Range(1, 499)};
    if (m.FloorAt(q) < 0 || m.Clear(q, .1) < .06) continue;
    ++tried;
    bool prop = false;
    for (const plan::Prop& p : m.props) prop |= std::hypot(p.x - q.x, p.z - q.z) < 6 && plan::Inside(p.Foot(.05), q);
    if (prop) continue;
    inside += solid.Has(q.x, 1, q.z);
    const double a = r.Range(0, 2 * kPi);
    const P2 d{std::cos(a), std::sin(a)};
    const double to = m.Ray(q, d, 12);
    if (to >= 12) continue;
    if (m.FloorAt(q + d * (to + .02)) < 0 && !solid.Has(q.x + d.x * (to + .02), 1, q.z + d.z * (to + .02), .025)) { ++through; std::printf("      no collision at %.3f %.3f, seen along %.2f %.2f, %.3f m free there\n", q.x + d.x * to, q.z + d.z * to, d.x, d.z, m.Clear(q + d * (to - .01), .3)); }
    // nothing stands before the wall but machines
    const double t = to * r.Range(0, .97);
    const P2 e = q + d * t;
    if (m.Clear(e, .1) < .03 || !solid.Has(e.x, 1, e.z)) continue;
    bool own = false;
    for (const plan::Prop& p : m.props) own |= std::hypot(p.x - e.x, p.z - e.z) < 6 && plan::Inside(p.Foot(.02), e);
    early += !own;
    if (!own) std::printf("      collision only at %.3f %.3f, %.3f m from the wall\n", e.x, e.z, m.Clear(e, .3));
  }
  CHECK(through == 0 && early == 0 && inside == 0, "%d walls without collision, %d places with collision only, %d of them on open floor", through, early, inside);
}

/** Whatever reaches into the way at walking height can be bumped into, and nothing hangs at the height of a head. */
TEST(nothing_in_the_way_is_a_ghost) {
  const Sample& s = The();
  const plan::Plan& m = s.level.map;
  const Solids solid;
  const pipes::V3 loose = s.level.wires[0].at.front();
  int ghosts = 0, low = 0, shown = 0;
  for (const ChunkBuild& c : s.built)
    for (int k = 0; k < kSurfaces; ++k) {
      if (static_cast<Surface>(k) == Surface::Stain) continue;
      const Buffer& b = c.main.surf[k];
      for (size_t v = 0; v < b.Verts(); ++v) {
        const double x = b.pos[v * 3], y = b.pos[v * 3 + 1], z = b.pos[v * 3 + 2];
        if (y < .08 || y > 1.85 || solid.Has(x, std::min(y, .6), z, .12)) continue;
        const double clear = m.Clear({x, z}, .5);
        // pipes along a wall: whoever walks keeps 0.32 m from it, and sees from 1.45 m
        if (clear < (y > 1.2 ? .27 : .36)) continue;
        if (std::hypot(x - loose.x, y - loose.y, z - loose.z) < .5) continue; // the end of the first wire, hanging down where one sees it
        (y > 1.2 ? low : ghosts)++;
        if (shown++ % 12 == 0) std::printf("      %s at %.2f %.2f %.2f, %.2f m from the wall\n", SurfaceName(static_cast<Surface>(k)), x, y, z, clear);
      }
    }
  CHECK(ghosts == 0 && low == 0, "%d corners in the way without collision, %d at the height of a head", ghosts, low);
}

TEST(lamps_and_lenses) {
  const Sample& s = The();
  const plan::Plan& m = s.level.map;
  std::set<int> seen;
  for (const ChunkBuild& c : s.built)
    for (int warm = 0; warm < 2; ++warm)
      for (const LensRef& q : warm ? c.warm : c.cold) {
        const plan::Lamp& l = m.lamps[static_cast<size_t>(q.fixture)];
        CHECK(l.warm == (warm == 1), "lamp %d has the wrong tube", q.fixture);
        CHECK(seen.insert(q.fixture).second, "lamp %d twice", q.fixture);
        const Buffer& b = Surf(c.main, warm ? Surface::WarmTube : Surface::TubeLens);
        double x = 0, y = 0, z = 0;
        for (uint32_t v = q.first; v < q.first + q.count; ++v) { x += b.pos[v * 3]; y += b.pos[v * 3 + 1]; z += b.pos[v * 3 + 2]; }
        CHECK(q.count > 0 && std::hypot(x / q.count - l.x, z / q.count - l.z) < .01 && std::abs(y / q.count - l.y) < .01, "lamp %d hangs elsewhere", q.fixture);
      }
  CHECK(seen.size() == m.lamps.size(), "%zu of %zu lamps", seen.size(), m.lamps.size());
  // taken out: its holder stays, its tube is gone, all else is as before
  pipes::Fuses f;
  f.Turn(s.level.keyLamp);
  const int chunk = m.ChunkOf(m.lamps[static_cast<size_t>(s.level.keyLamp)].shape);
  const ChunkBuild out = BuildPipeChunk(s.level, chunk, f);
  const ChunkBuild& in = s.built[static_cast<size_t>(chunk)];
  CHECK(out.warm.size() + out.cold.size() + 1 == in.warm.size() + in.cold.size(), "one tube less");
  CHECK(Surf(out.main, Surface::Metal).pos == Surf(in.main, Surface::Metal).pos && Surf(out.main, Surface::ConcreteFloor).pos == Surf(in.main, Surface::ConcreteFloor).pos, "the rest stays");
}

/** Everything well inside a folded passage, in its own frame and in order. */
static std::vector<std::array<float, 14>> InsideOf(const Sample& s, const plan::Fold& f) {
  std::vector<std::array<float, 14>> out;
  std::set<int> chunks;
  for (double u : {-3.0, 0.0, 3.0}) for (double v : {-2.0, 0.0, 2.0}) { const int k = s.level.map.FloorAt(plan::FromFold(f, {u, v})); if (k >= 0) chunks.insert(s.level.map.ChunkOf(k)); }
  const auto R = [](double v) { return static_cast<float>(std::round(v * 200) / 200); };
  for (int c : chunks)
    for (int k = 0; k < kSurfaces; ++k) {
      const Buffer& b = s.built[static_cast<size_t>(c)].main.surf[k];
      for (size_t v = 0; v < b.Verts(); ++v) {
        const P2 q = plan::ToFold(f, {b.pos[v * 3], b.pos[v * 3 + 2]});
        if (std::abs(q.x) > plan::kFoldTurn + plan::kFoldWidth / 2 + .001 || std::abs(q.z) > plan::kFoldPitch - plan::kFoldWidth / 2 - .15) continue; // the middle lane and the turns into it
        const P2 n = plan::ToFold(f, P2{f.x, f.z} + P2{b.nrm[v * 3], b.nrm[v * 3 + 2]});
        out.push_back({static_cast<float>(k), R(q.x), R(b.pos[v * 3 + 1]), R(q.z), R(n.x), R(n.z), R(b.uv0[v * 2]), R(b.uv0[v * 2 + 1]), R(b.uv1[v * 2]), R(b.uv1[v * 2 + 1]), R(b.col[v * 4]), R(b.col[v * 4 + 1]), R(b.col[v * 4 + 2]), R(b.col[v * 4 + 3])});
      }
    }
  std::sort(out.begin(), out.end());
  return out;
}
TEST(folded_passages_alike_inside) {
  const Sample& s = The();
  const std::vector<std::array<float, 14>> first = InsideOf(s, s.level.map.folds[0]);
  CHECK(first.size() > 800, "%zu corners", first.size());
  for (size_t k = 1; k < s.level.map.folds.size(); ++k) {
    const std::vector<std::array<float, 14>> o = InsideOf(s, s.level.map.folds[k]);
    CHECK(o.size() == first.size(), "passage %zu has %zu corners inside, the first %zu", k, o.size(), first.size());
    // each corner has one like it within a rounding step
    int differ = 0;
    for (size_t v = 0; v < o.size(); ++v) {
      bool found = false;
      const std::array<float, 14> from{o[v][0], o[v][1] - .011f};
      for (auto it = std::lower_bound(first.begin(), first.end(), from); it != first.end() && (*it)[0] == o[v][0] && (*it)[1] <= o[v][1] + .011f && !found; ++it) {
        found = true;
        for (size_t c = 1; c < 14 && found; ++c) found = std::abs((*it)[c] - o[v][c]) < .011f;
      }
      if (!found && differ++ == 0) std::printf("      passage %zu: %s at %.3f %.3f %.3f uv %.3f %.3f / %.3f %.3f colour %.3f %.3f\n", k, SurfaceName(static_cast<Surface>(static_cast<int>(o[v][0]))), o[v][1], o[v][2], o[v][3], o[v][6], o[v][7], o[v][8], o[v][9], o[v][10], o[v][13]);
    }
    CHECK(differ == 0, "passage %zu differs from the first in %d of %zu corners", k, differ, o.size());
  }
}

TEST(the_iron_door) {
  const Sample& s = The();
  const pipes::DoorOut& d = s.level.door;
  const IronLeaf leaf = BuildIronLeaf(s.level);
  const Solids solid;
  const P2 in{std::cos(d.turn), std::sin(d.turn)}, across = plan::Left(in);
  int open = 0;
  // shut, it fills the opening; what the walls leave is no wider than a finger
  for (double v = -.62; v <= .62; v += .02) { const P2 q = P2{d.x, d.z} + in * -.02 + across * v; open += !In(leaf.shut, q.x, 1, q.z) && !solid.Has(q.x, 1, q.z) && std::abs(v) < d.w / 2 - .01; }
  CHECK(open == 0, "%d gaps beside the leaf", open);
  double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
  for (Surface k : {Surface::RustMetal}) {
    const Buffer& b = Surf(leaf.piece, k);
    CHECK(Consistent(b) && Backwards(b) == 0, "leaf");
    for (size_t v = 0; v < b.Verts(); ++v) { const P2 q{b.pos[v * 3], b.pos[v * 3 + 2]}; x0 = std::min(x0, plan::Dot(q, across)); x1 = std::max(x1, plan::Dot(q, across)); y0 = std::min<double>(y0, b.pos[v * 3 + 1]); y1 = std::max<double>(y1, b.pos[v * 3 + 1]); }
  }
  CHECK(x0 > -.001 && x1 < d.w && x1 > d.w - .03 && y0 >= 0 && y0 < .03 && y1 < d.h && y1 > d.h - .03, "leaf %.3f to %.3f, %.3f to %.3f", x0, x1, y0, y1);
  // it swings away from whoever comes: into the dark, clear of the frame
  const P2 hinge{leaf.x, leaf.z};
  const double a = leaf.swing * 80 * kPi / 180;
  const P2 tip = hinge + P2{across.x * std::cos(a) - across.z * std::sin(a), across.x * std::sin(a) + across.z * std::cos(a)} * d.w;
  CHECK(plan::Dot(tip - P2{d.x, d.z}, in) > .8, "it opens towards the tunnel");
  // the way behind it
  for (double u = .3; u < 4; u += .1) for (double v : {-.33, 0.0, .33}) { const P2 q = P2{d.x, d.z} + in * u + across * v; CHECK(s.level.map.FloorAt(q) >= 0 && !solid.Has(q.x, 1, q.z), "blocked %.1f m behind the door", u); }
  const Piece frame = BuildIronFrame(s.level);
  for (int k = 0; k < kSurfaces; ++k) CHECK(Consistent(frame.surf[k]) && Backwards(frame.surf[k]) == 0, "frame");
  // while the lamp burns there is wall, as far as the wall over it, and nobody gets through
  const pipes::Level::Place& p = s.level.place;
  const ChunkBuild blank = BuildIronBlank(s.level);
  const P2 e = plan::Unit(p.b - p.a);
  const double wide = plan::Length(p.b - p.a);
  double area = 0, beyond = 0;
  for (int k = 0; k < kSurfaces; ++k) {
    const Buffer& b = blank.main.surf[k];
    CHECK(Consistent(b) && Backwards(b) == 0, "blank");
    for (size_t t = 0; t < b.Tris() && static_cast<Surface>(k) != Surface::Stain; ++t) {
      double q[3][2];
      for (size_t c = 0; c < 3; ++c) { const uint32_t v = b.idx[t * 3 + c]; q[c][0] = plan::Dot(P2{b.pos[v * 3], b.pos[v * 3 + 2]} - p.a, e); q[c][1] = b.pos[v * 3 + 1]; beyond = std::max({beyond, -q[c][0], q[c][0] - wide, -q[c][1], q[c][1] - p.h}); }
      area += std::abs((q[1][0] - q[0][0]) * (q[2][1] - q[0][1]) - (q[2][0] - q[0][0]) * (q[1][1] - q[0][1])) / 2;
    }
  }
  CHECK(std::abs(area - wide * p.h) < .01 && beyond < .03, "%.3f m2 of wall in an opening of %.3f, %.3f m beyond it", area, wide * p.h, beyond);
  int through = 0;
  for (double t = .01; t < wide; t += .02) { const P2 q = p.a + e * t - p.n * .03; bool held = false; for (const TurnedBox& b : blank.solid) held = held || In(b, q.x, 1, q.z); through += !held; }
  CHECK(through == 0, "%d gaps in the blank", through);
}

/** Lights as the game hands them out: 40, 24 of them with shadows. */
TEST(light_pool_covers_the_view) {
  const plan::Plan& m = The().level.map;
  plan::LampField field(9);
  Rng r(19);
  int places = 0, short_ = 0, most = 0, cut = 0;
  std::vector<uint64_t> prev;
  while (places < 300) {
    const P2 eye{r.Range(1, 499), r.Range(1, 499)};
    if (m.FloorAt(eye) < 0 || m.Clear(eye, .5) < .4) continue;
    ++places;
    field.Look(m, eye, r.Range(-3.1, 3.1), 1.5708, 40);
    std::vector<LightCandidate> c;
    for (size_t k = 0; k < m.lamps.size(); ++k) {
      const double d = std::hypot(m.lamps[k].x - eye.x, m.lamps[k].z - eye.z);
      if (d > 45) continue;
      const plan::LampReach& e = field.Get(m, static_cast<int>(k));
      if (field.Lights(e)) c.push_back({k, d, e.leakR});
    }
    const std::vector<LightSlot> on = AssignLights(c, 24, 40, 9, 2, prev);
    int n = 0;
    prev.clear();
    for (const LightSlot& q : on) {
      prev.push_back(q.key);
      if (q.key == kNoFixture) continue;
      ++n;
      cut += q.radius < 9;
      const plan::LampReach& e = field.Get(m, static_cast<int>(q.key));
      CHECK(q.shadowed || q.radius <= e.leakR, "a light without shadows leaks");
      const BounceCone b = plan::BounceOf(e, q.radius, m.HeightAt({m.lamps[q.key].x, m.lamps[q.key].z}) - .1);
      if (b.On()) CHECK(std::sin(b.outer) * b.reach <= std::min(e.leakR, e.clearR + .3) + 1e-6, "the floor's light leaks");
    }
    short_ += n < static_cast<int>(c.size());
    most = std::max(most, static_cast<int>(c.size()));
  }
  std::printf("    at most %d lamps wanted at once; %d of %d places want more than there are\n", most, short_, places);
  CHECK(short_ == 0 && cut == 0, "%d places short of lights, %d lights cut", short_, cut);
}

TEST(a_chunk_is_quick) {
  std::vector<double> ms = The().ms;
  std::sort(ms.begin(), ms.end());
  std::printf("    a chunk takes %.2f ms at the median, %.2f ms at most\n", ms[ms.size() / 2], ms.back());
  CHECK(ms[ms.size() / 2] < 45 && ms[ms.size() * 99 / 100] < 170, "%.1f ms, %.1f ms", ms[ms.size() / 2], ms.back()); // on worker threads, some way ahead of whoever walks
  const ChunkBuild again = BuildPipeChunk(The().level, 312, {});
  int differ = 0;
  for (int s = 0; s < kSurfaces; ++s) differ += again.main.surf[s].pos != The().built[312].main.surf[s].pos || again.main.surf[s].col != The().built[312].main.surf[s].col;
  CHECK(differ == 0, "two builds differ");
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
  std::printf("\n%d tests, %d checks, %d failed checks, %d failed tests\n", run, gChecks, gFails, failed);
  return failed ? 1 : 0;
}
