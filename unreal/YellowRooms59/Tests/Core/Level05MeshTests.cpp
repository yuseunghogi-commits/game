// What Level 0.5 is drawn as, and the corridor in Level 0 that leads there.
#include "Core/YRDrift.h"
#include "Core/YRDriftLight.h"
#include "Core/YRDriftWalk.h"
#include "Core/YRGenerate.h"
#include "Core/YRSeam.h"
#include "Mesh/YRDriftMesh.h"

#include "PlanChecks.h"
#include "UvChecks.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <functional>
#include <queue>
#include <thread>

using namespace yr;
using namespace yr::mesh;
using drift::Unit;
using drift::V3;

namespace {
void Parallel(int n, const std::function<void(int)>& job) {
  std::atomic<int> next{0};
  std::vector<std::thread> t;
  for (int k = 0; k < 4; ++k) t.emplace_back([&] { for (int i; (i = next++) < n;) job(i); });
  for (std::thread& x : t) x.join();
}
V3 Pos(const Buffer& b, uint32_t v) { return {b.pos[v * 3], b.pos[v * 3 + 1], b.pos[v * 3 + 2]}; }
V3 Nrm(const Buffer& b, uint32_t v) { return {b.nrm[v * 3], b.nrm[v * 3 + 1], b.nrm[v * 3 + 2]}; }
/** Whole, with as much of everything as it has vertices, and no face turned away from its normal. */
bool Sound(const Buffer& b, bool sun) {
  const size_t n = b.Verts();
  if (b.nrm.size() != n * 3 || b.uv0.size() != n * 2 || b.uv1.size() != n * 2 || b.col.size() != n * 4 || (sun ? b.sun.size() != n * 4 : !b.sun.empty()) || b.idx.size() % 3) return false;
  for (const std::vector<float>* f : {&b.pos, &b.nrm, &b.uv0, &b.uv1, &b.col, &b.sun}) for (float v : *f) if (!std::isfinite(v)) return false;
  for (size_t t = 0; t < b.idx.size(); t += 3) {
    for (size_t k = 0; k < 3; ++k) if (b.idx[t + k] >= n) return false;
    const V3 c = Cross(Pos(b, b.idx[t + 1]) - Pos(b, b.idx[t]), Pos(b, b.idx[t + 2]) - Pos(b, b.idx[t]));
    if (Length(c) > 1e-6 && Dot(c, Nrm(b, b.idx[t])) <= 0) return false;
  }
  return true;
}
double Area(const Buffer& b) {
  double a = 0;
  for (size_t t = 0; t < b.idx.size(); t += 3) a += Length(Cross(Pos(b, b.idx[t + 1]) - Pos(b, b.idx[t]), Pos(b, b.idx[t + 2]) - Pos(b, b.idx[t]))) / 2;
  return a;
}
/** Where a ray meets the front of a buffer's faces, if before `far`. */
bool Meets(const Buffer& b, V3 o, V3 d, double& far, V3* weights = nullptr, size_t* tri = nullptr) {
  bool any = false;
  for (size_t t = 0; t < b.idx.size(); t += 3) {
    const V3 p = Pos(b, b.idx[t]), e = Pos(b, b.idx[t + 1]) - p, f = Pos(b, b.idx[t + 2]) - p, n = Cross(e, f);
    const double q = Dot(d, n);
    if (q >= -1e-12) continue;
    const double h = Dot(p - o, n) / q;
    if (h < 0 || h >= far) continue;
    const V3 r = o + d * h - p;
    const double nn = Dot(n, n), v = Dot(Cross(r, f), n) / nn, w = Dot(Cross(e, r), n) / nn;
    if (v < -1e-9 || w < -1e-9 || v + w > 1 + 1e-9) continue;
    far = h; any = true;
    if (weights) *weights = {1 - v - w, v, w};
    if (tri) *tri = t;
  }
  return any;
}

struct Scene { drift::Map map; DriftCells cells; std::vector<Piece> built; };
const Scene& All() {
  static const Scene s = [] {
    Scene q;
    CHECK(drift::Build(q.map, 20190513), "no map");
    drift::BakeLight(q.map, Parallel);
    q.cells = CellsOf(q.map);
    q.built.resize(static_cast<size_t>(q.cells.Count()));
    Parallel(q.cells.Count(), [&](int i) { q.built[static_cast<size_t>(i)] = BuildDriftCell(q.map, q.cells, i); });
    return q;
  }();
  return s;
}
} // namespace

TEST(cells_hold_everything) {
  const Scene& s = All();
  size_t facets = 0, verts = 0, tris = 0, most = 0, sections = 0;
  double area = 0, wanted = 0;
  int bad = 0, unused = 0, uv = 0, outside = 0;
  for (int c = 0; c < s.cells.Count(); ++c) {
    const Piece& p = s.built[static_cast<size_t>(c)];
    facets += s.cells.facets[static_cast<size_t>(c)].size();
    size_t here = 0;
    for (int k = 0; k < kSurfaces; ++k) {
      const Buffer& b = p.surf[static_cast<size_t>(k)];
      if (b.Empty()) continue;
      ++sections;
      here += b.Verts(); tris += b.Tris(); area += Area(b);
      bad += !Sound(b, true);
      unused += !Used(static_cast<Surface>(k), Layout::Drift);
      if (c % 7 == 0) uv += uvchecks::UvMoved(b);
      const drift::Box3 in = drift::Grown(s.cells.BoxOf(c), 24);
      for (uint32_t v = 0; v < b.Verts(); ++v) outside += !in.Has(Pos(b, v));
    }
    CHECK(p.collision.empty(), "cell %d has collision", c);
    verts += here; most = std::max(most, here);
  }
  for (const drift::Facet& f : s.map.facets) if (f.look != drift::Look::None) wanted += f.w * f.h;
  std::printf("    %d cells, %zu sections, %zu vertices (at most %zu in one), %zu triangles; light known at %zu places\n", s.cells.Count(), sections, verts, most, tris, s.map.light.size());
  CHECK(facets == s.map.facets.size(), "%zu of %zu facets", facets, s.map.facets.size());
  CHECK(bad == 0 && unused == 0 && uv == 0 && outside == 0, "%d unsound, %d of surfaces it does not load, %d texture coordinates moved, %d far outside", bad, unused, uv, outside);
  CHECK(std::fabs(area / wanted - 1) < .01, "%.0f of %.0f m2", area, wanted);
  CHECK(verts < 700000 && sections < 1100, "%zu vertices in %zu sections", verts, sections);
}

TEST(shows_the_light_that_was_worked_out) {
  // at points strewn over the facets: what the mesh carries there against what is known there
  const Scene& s = All();
  Rng r(5);
  double worst = 0, sum = 0; int n = 0, over = 0;
  for (int c = 0; c < s.cells.Count(); c += 5) {
    const std::vector<int>& list = s.cells.facets[static_cast<size_t>(c)];
    for (int k = 0; k < 24 && !list.empty(); ++k) {
      const drift::Facet& f = s.map.facets[static_cast<size_t>(list[static_cast<size_t>(r.Int(static_cast<int>(list.size())))])];
      if (f.look == drift::Look::None || f.look == drift::Look::Lamp || std::min(f.w, f.h) < .05) continue;
      const Surface with = DrawnWith(f.look);
      const Buffer& b = s.built[static_cast<size_t>(c)].surf[static_cast<size_t>(with)];
      const double x = r.Range(.02, .98) * f.w, y = r.Range(.02, .98) * f.h;
      const V3 n1 = drift::DirOf(f.dir), p = f.At(x, y) + n1 * .003;
      double far = .02; V3 w; size_t t = 0;
      CHECK(Meets(b, p, n1 * -1.0, far, &w, &t), "nothing drawn at a facet");
      V3 got;
      for (int q = 0; q < 3; ++q) for (int a = 0; a < 3; ++a) got[a] += w[q] * b.sun[b.idx[t + static_cast<size_t>(q)] * 4 + static_cast<size_t>(a)];
      const V3 known = LightOn(s.map, f, x, y), al = Albedo(f.look), mean = TextureMean(with);
      double off = 0;
      for (int a = 0; a < 3; ++a) { const double want = known[a] * al[a] * static_cast<double>(f.shade); off = std::max(off, std::fabs(got[a] * mean[a] - want) / (want + 1.5)); }
      worst = std::max(worst, off); sum += off; ++n; over += off > .1;
    }
  }
  std::printf("    %d points: off by %.1f %% on average, %.0f %% at worst, %d by more than a tenth\n", n, 100 * sum / n, 100 * worst, over);
  CHECK(n > 300 && over < n / 50 && worst < .3, "%d of %d points far off", over, n);
}

TEST(no_light_between_faces) {
  // from places one can be in, in every direction: no ray slips between two faces into the inside of a block
  const Scene& s = All();
  Rng r(9);
  int rays = 0, inside = 0;
  for (int k = 0; k < 60; ++k) {
    const drift::Room& room = s.map.rooms[static_cast<size_t>(r.Int(static_cast<int>(s.map.rooms.size())))];
    const V3 o = room.b.Mid();
    if (!s.map.Free({o - V3{.05, .05, .05}, o + V3{.05, .05, .05}})) continue;
    std::vector<int> near;
    for (int c = 0; c < s.cells.Count(); ++c) if (s.cells.Gap(c, o) < 22) near.push_back(c);
    for (int q = 0; q < 24; ++q) {
      const V3 d = Unit({r.Range(-1, 1), r.Range(-1, 1), r.Range(-1, 1)});
      double at = 0;
      if (s.map.Ray(o, d, 20, &at) < 0) continue;
      ++rays;
      double far = at + .02;
      bool hit = false;
      for (int c : near) for (const Buffer& b : s.built[static_cast<size_t>(c)].surf) hit |= Meets(b, o, d, far);
      inside += !hit;
    }
  }
  std::printf("    %d rays that end on something, %d of them on nothing drawn\n", rays, inside);
  CHECK(rays > 300 && inside == 0, "%d of %d rays go into a solid that is not drawn", inside, rays);
}

TEST(pictures_come_together) {
  const Scene& s = All();
  drift::Map m = s.map;
  for (int k = 0; k < static_cast<int>(m.pictures.size()); ++k) {
    drift::Picture& p = m.pictures[static_cast<size_t>(k)];
    for (double set : {0.0, .4, 1.0}) {
      p.set = set;
      const Piece q = BuildDriftPicture(m, k);
      int bad = 0, off = 0; size_t verts = 0;
      for (int i = 0; i < kSurfaces; ++i) {
        const Buffer& b = q.surf[static_cast<size_t>(i)];
        if (b.Empty()) continue;
        verts += b.Verts();
        bad += !Sound(b, true) || !Used(static_cast<Surface>(i), Layout::Drift);
        // every vertex on the skin of a shard as it is now
        for (uint32_t v = 0; v < b.Verts(); ++v) {
          bool on = false;
          for (const drift::Shard& h : p.shards) on |= drift::Grown(PlacedAt(p, h.whole, FarNow(p, h)), .006).Has(Pos(b, v));
          off += !on;
        }
      }
      CHECK(verts > 60 && bad == 0 && off == 0, "picture %d at %.1f: %zu vertices, %d unsound, %d away from the shards", k, set, verts, bad, off);
    }
  }
}

TEST(sheets_and_sky) {
  const Scene& s = All();
  size_t most = 0; int bad = 0, some = 0;
  Rng r(3);
  for (int k = 0; k < 40; ++k) {
    const V3 eye = s.map.rooms[static_cast<size_t>(r.Int(static_cast<int>(s.map.rooms.size())))].b.Mid();
    const Buffer b = BuildDriftSheets(s.map, eye, 60, k * 3.7);
    if (b.Empty()) continue;
    ++some;
    bad += !Sound(b, true);
    most = std::max(most, b.Verts() / 4);
    for (uint32_t v = 0; v < b.Verts(); ++v) bad += Length(Pos(b, v) - eye) > 61;
    for (float u : b.uv0) bad += u < 0 || u > 1;
  }
  std::printf("    at most %zu sheets in sight\n", most);
  CHECK(some > 20 && bad == 0, "%d of 40 with sheets, %d wrong", some, bad);
  const Buffer sky = BuildDriftSky();
  CHECK(Sound(sky, true), "the sky is unsound");
  int gaps = 0;
  for (int k = 0; k < 400; ++k) { double far = 2; gaps += !Meets(sky, {.01, .02, .03}, Unit({r.Range(-1, 1), r.Range(-1, 1), r.Range(-1, 1)}), far); }
  CHECK(gaps == 0, "%d gaps in the sky", gaps);
}

// ------------------------------------------------------------------ Level 0's way there
namespace {
bool Blocked(const std::vector<Box>& boxes, V3 p, double half, double lo, double hi) {
  for (const Box& b : boxes) if (p.x + half > b.x0 && p.x - half < b.x1 && p.z + half > b.z0 && p.z - half < b.z1 && hi > b.y0 && lo < b.y1) return true;
  return false;
}
}

TEST(seam_can_be_walked_into) {
  int sides[4] = {0, 0, 0, 0};
  double nearest = 1e9, mean = 0; int n = 0;
  for (uint32_t seed = 20190513; seed < 20190513 + 10; ++seed) {
    World w; StartInfo start{};
    if (!BuildStartingWorld(w, seed, start)) continue;
    CHECK(!HasSeam(w), "a new world has a way out already");
    for (uint32_t pick = 0; pick < 3; ++pick) {
      ChooseSeam(w, pick);
      CHECK(HasSeam(w), "seed %u: no place for it", seed);
      const SeamLine l = SeamOf(w);
      ++sides[w.seam.side]; ++n;
      const double away = std::hypot(l.x - start.x, l.z - start.z);
      nearest = std::min(nearest, away); mean += away;
      int permanent = 0;
      for (const RegionState& r : w.regions) permanent += r.persistence == Persistence::Permanent;
      CHECK(permanent <= 1 + (w.Region(w.seam.region).persistence != Persistence::Permanent), "%d regions stay for good", permanent);
      CHECK(w.Region(w.seam.region).persistence == Persistence::Permanent && w.RegionAt(l.x - l.dx * .3, l.z - l.dz * .3) == w.seam.region, "its room may change");
      // from the start to the mouth over the free floor
      std::vector<char> seen(static_cast<size_t>(kON) * kON, 0);
      std::queue<int> todo;
      const int from = CellOf(start.z) * kON + CellOf(start.x);
      todo.push(from); seen[static_cast<size_t>(from)] = 1;
      while (!todo.empty()) {
        const int c = todo.front(); todo.pop();
        for (int d : {1, -1, kON, -kON}) if (!w.occ.At((c + d) % kON, (c + d) / kON) && !seen[static_cast<size_t>(c + d)]) { seen[static_cast<size_t>(c + d)] = 1; todo.push(c + d); }
      }
      CHECK(seen[static_cast<size_t>(CellOf(l.z - l.dz * .6) * kON + CellOf(l.x - l.dx * .6))], "seed %u: it cannot be reached", seed);

      // a body goes through the wall there and nowhere beside it
      const Piece shell = BuildShell(w);
      const SeamBuild s = BuildSeam(w);
      std::vector<Box> boxes = shell.collision;
      boxes.insert(boxes.end(), s.main.collision.begin(), s.main.collision.end());
      const auto P = [&](double in, double across) { return V3{l.x + l.dx * in - l.dz * across, 0, l.z + l.dz * in + l.dx * across}; };
      for (double in = -.5; in < seam::kPast + .8; in += .05) {
        CHECK(!Blocked(boxes, P(in, 0), .32, .05, 1.8), "seed %u: something stands in it at %.2f m", seed, in);
        if (in > .3) CHECK(Blocked(boxes, P(in, 0), .1, -.2, .01), "no floor at %.2f m", in);
        if (in > .1) CHECK(Blocked(boxes, P(in, seam::kHalf + .05), .02, 1, 1.1) && Blocked(boxes, P(in, -seam::kHalf - .05), .02, 1, 1.1), "it is open at the side at %.2f m", in);
      }
      CHECK(Blocked(boxes, P(seam::kLong + .1, 0), .1, 1, 1.2), "one can fall off its end");
      CHECK(Blocked(boxes, P(0, 1.1), .1, 1, 1.2) && Blocked(boxes, P(0, -1.1), .1, 1, 1.2), "the wall beside it is gone");
      // the level's outer wall is whole but for the mouth
      double wall = 0;
      for (const Box& b : shell.collision) wall += (b.x1 - b.x0) * (b.z1 - b.z0);
      World closed = w; closed.seam = SeamPlace();
      double whole = 0;
      for (const Box& b : BuildShell(closed).collision) whole += (b.x1 - b.x0) * (b.z1 - b.z0);
      CHECK(std::fabs(whole - wall - 2 * seam::kHalf * kWallT) < 1e-6, "%.3f m2 of the wall are missing", whole - wall);
    }
  }
  std::printf("    %d of them: %d %d %d %d by side, %.0f m from the start on average, %.0f m at least\n", n, sides[0], sides[1], sides[2], sides[3], mean / n, nearest);
  CHECK(n >= 24 && sides[0] && sides[1] && sides[2] && sides[3], "%d places", n);
}

TEST(seam_is_closed_to_the_eye) {
  World w; StartInfo start{};
  CHECK(BuildStartingWorld(w, 20190513, start), "no world");
  for (uint32_t pick = 0; pick < 6; ++pick) {
    ChooseSeam(w, pick);
    const SeamLine l = SeamOf(w);
    const Piece shell = BuildShell(w);
    const SeamBuild s = BuildSeam(w);
    for (int k = 0; k < kSurfaces; ++k) {
      CHECK(Sound(s.main.surf[static_cast<size_t>(k)], false), "%s is unsound", SurfaceName(static_cast<Surface>(k)));
      CHECK(s.main.surf[static_cast<size_t>(k)].Empty() || Used(static_cast<Surface>(k), Layout::Partitions), "Level 0 does not load %s", SurfaceName(static_cast<Surface>(k)));
      CHECK(uvchecks::UvMoved(s.main.surf[static_cast<size_t>(k)]) == 0, "texture coordinates of %s", SurfaceName(static_cast<Surface>(k)));
    }
    CHECK(Sound(s.mist, false) && s.lamps.size() == 3, "its mist is unsound");
    Rng r(pick + 1);
    int gaps = 0, mist = 0, rays = 0;
    for (int k = 0; k < 4000; ++k) {
      const double in = r.Range(-1.5, seam::kPast), across = r.Range(-.4, .4), y = r.Range(1.2, 2.4);
      const V3 o{l.x + l.dx * in - l.dz * across, y, l.z + l.dz * in + l.dx * across}, d = Unit({r.Range(-1, 1), r.Range(-1, 1), r.Range(-1, 1)});
      // rays that go back into the level, or never came through the mouth, are not its business
      const double along = d.x * l.dx + d.z * l.dz, side = -d.x * l.dz + d.z * l.dx;
      if (in < .1) { if (along < .05) continue; const double t = (.1 - in) / along; if (std::fabs(across + side * t) > seam::kHalf - .02 || y + d.y * t < .02 || y + d.y * t > kCeil - .02) continue; }
      else if (along < 0) { const double t = (in - .1) / -along; if (std::fabs(across + side * t) < seam::kHalf + .02 && y + d.y * t > -.02 && y + d.y * t < kCeil + .02) continue; }
      ++rays;
      double far = 60; bool hit = false;
      for (const Buffer& b : s.main.surf) hit |= Meets(b, o, d, far);
      for (const Buffer& b : shell.surf) hit |= Meets(b, o, d, far);
      if (Meets(s.mist, o, d, far)) { hit = true; ++mist; }
      gaps += !hit;
    }
    CHECK(gaps == 0 && rays > 1000 && mist > 60, "pick %u: %d of %d rays see nothing, %d see mist", pick, gaps, rays, mist);
  }
}

TEST(seam_changes_little_by_little) {
  double was = 1, blue = 0;
  for (double in = 0; in <= seam::kPast; in += .1) {
    const double q = SeamWeight(in), b = SeamBlue(in);
    CHECK(q <= was + 1e-9 && was - q < .02 && b >= blue - 1e-9 && b - blue < .03, "a jump at %.1f m", in);
    was = q; blue = b;
  }
  CHECK(SeamWeight(0) == 1 && std::fabs(was - .3) < .02 && SeamBlue(0) == 0 && blue > .999, "from %.2f to %.2f, blue %.2f", SeamWeight(0), was, blue);
  World w; StartInfo start{};
  CHECK(BuildStartingWorld(w, 20190513, start), "no world");
  CHECK(SeamDepth(w, 60, 0) == 0, "depth without a way out");
  ChooseSeam(w, 1);
  const SeamLine l = SeamOf(w);
  CHECK(std::fabs(SeamDepth(w, l.x + l.dx * 5, l.z + l.dz * 5) - 5) < 1e-9 && SeamDepth(w, l.x - l.dx, l.z - l.dz) == 0 && SeamDepth(w, start.x, start.z) == 0, "depths");
  double x = l.x + l.dx * 9, z = l.z + l.dz * 9;
  IntoMap(x, z);
  CHECK(w.RegionAt(x, z) == w.seam.region && !w.occ.SolidAt(x, z), "the eye is brought back into a wall");
}

TEST(seam_is_saved) {
  World w; StartInfo start{};
  CHECK(BuildStartingWorld(w, 20190514, start), "no world");
  ChooseSeam(w, 2);
  const std::string blob = w.Serialize();
  World q;
  CHECK(q.Deserialize(blob), "it cannot be read back");
  CHECK(q.seam.region == w.seam.region && q.seam.side == w.seam.side && q.seam.at == w.seam.at && q.Region(q.seam.region).persistence == Persistence::Permanent && q.Serialize() == blob, "it is somewhere else");
  // a save from before there was one
  World old;
  CHECK(old.Deserialize(blob.substr(0, blob.find("seam,"))) && !HasSeam(old), "an old save cannot be read");
  ChooseSeam(old, 0);
  CHECK(HasSeam(old), "an old save cannot be given one");
  // and one in the wrong place is refused
  CHECK(!World(w).Deserialize(blob.substr(0, blob.find("seam,")) + "seam,999,0,1,"), "a broken save is taken");
  World l1; StartInfo there{};
  CHECK(BuildStartingWorld(l1, 1, there, Level1()), "no Level 1");
  ChooseSeam(l1, 0);
  CHECK(!HasSeam(l1), "Level 1 has one too");
}

int main(int argc, char** argv) { return RunTests(argc, argv, "yr_level05_mesh_tests"); }
