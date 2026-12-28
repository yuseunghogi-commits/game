// Checks the meshes and collision of every level laid out on a Plan have to pass: all of it built once, then looked at from
// every side. Used by the later levels' mesh tests, with PlanChecks.h.
#pragma once

#include "DoubledChecks.h"
#include "PlanChecks.h"
#include "UvChecks.h"

#include "Mesh/YRPlanMesh.h"

#include <array>
#include <map>

namespace planchecks {
using yr::mesh::Buffer;
using yr::mesh::ChunkBuild;
using yr::mesh::Piece;
using yr::mesh::Surface;
using yr::mesh::TurnedBox;

/** Every chunk of a level, built. */
struct Built {
  const Plan* map = nullptr;
  std::vector<ChunkBuild> chunks;
  std::vector<double> ms;
  template <class Fn> void Make(const Plan& m, Fn build) {
    map = &m;
    for (size_t k = 0; k < m.chunks.size(); ++k) {
      const std::clock_t t0 = std::clock(); // time worked, not time gone by: other programs must not count
      chunks.push_back(build(static_cast<int>(k)));
      ms.push_back(1000.0 * static_cast<double>(std::clock() - t0) / CLOCKS_PER_SEC);
      for (Buffer& b : chunks.back().main.surf) { b.pos.shrink_to_fit(); b.nrm.shrink_to_fit(); b.uv0.shrink_to_fit(); b.uv1.shrink_to_fit(); b.col.shrink_to_fit(); b.idx.shrink_to_fit(); } // a level fills gigabytes
    }
  }
};
inline const Buffer& Surf(const Piece& p, Surface s) { return p.surf[static_cast<size_t>(s)]; }
struct Tri { double p[3][3]; };
inline Tri TriAt(const Buffer& b, size_t t) { Tri o; for (int k = 0; k < 3; ++k) for (int c = 0; c < 3; ++c) o.p[k][c] = b.pos[b.idx[t * 3 + static_cast<size_t>(k)] * 3 + static_cast<size_t>(c)]; return o; }
/** Twice its area along each axis. */
inline std::array<double, 3> Facing3(const Tri& q) {
  double e[2][3];
  for (int c = 0; c < 3; ++c) { e[0][c] = q.p[1][c] - q.p[0][c]; e[1][c] = q.p[2][c] - q.p[0][c]; }
  return {e[0][1] * e[1][2] - e[0][2] * e[1][1], e[0][2] * e[1][0] - e[0][0] * e[1][2], e[0][0] * e[1][1] - e[0][1] * e[1][0]};
}

inline bool Consistent(const Buffer& b) {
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
/** Triangles whose front does not face the way their normals say (slivers too small to see left out: under .05 cm2, `unit` to the metre). */
inline int Backwards(const Buffer& b, double unit = 1) {
  int bad = 0;
  for (size_t t = 0; t < b.Tris(); ++t) {
    const std::array<double, 3> n = Facing3(TriAt(b, t));
    double m[3] = {0, 0, 0};
    for (int c = 0; c < 3; ++c) for (int k = 0; k < 3; ++k) m[c] += b.nrm[b.idx[t * 3 + static_cast<size_t>(k)] * 3 + static_cast<size_t>(c)];
    const double area = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    if (area < 1e-5 * unit * unit) continue;
    bad += (n[0] * m[0] + n[1] * m[1] + n[2] * m[2]) / area < .15;
  }
  return bad;
}
/** Looked at from every side but steeply from above (a cap covers that), does a shape ever show its back? Then something that ought to lie inside it sticks out. */
inline int ShowsItsBack(const Buffer& b, uint32_t first, uint32_t count, double x, double y, double z, double far) {
  std::vector<Tri> of;
  for (size_t t = 0; t < b.Tris(); ++t) if (b.idx[t * 3] >= first && b.idx[t * 3] < first + count) of.push_back(TriAt(b, t));
  int bad = 0;
  for (int up = -7; up <= 4; ++up) for (int k = 0; k < 24; ++k) for (int a = 0; a < 9; ++a) {
    const double e = up * .19, t = k * .2618 + up * .1, eye[3] = {x + far * std::cos(e) * std::cos(t), y + far * std::sin(e), z + far * std::cos(e) * std::sin(t)};
    const double at[3] = {x + .04 * (a % 3 - 1) + .003, y - .03 + .04 * (a / 3 - 1), z + .04 * ((a + a / 3) % 3 - 1) + .002};
    double d[3], near = 1e9, side = 1;
    for (int c = 0; c < 3; ++c) d[c] = at[c] - eye[c];
    for (const Tri& q : of) {
      const std::array<double, 3> n = Facing3(q);
      const double nd = n[0] * d[0] + n[1] * d[1] + n[2] * d[2];
      if (std::abs(nd) < 1e-12) continue;
      const double h = (n[0] * (q.p[0][0] - eye[0]) + n[1] * (q.p[0][1] - eye[1]) + n[2] * (q.p[0][2] - eye[2])) / nd;
      if (h <= 0 || h >= near) continue;
      const double m[3] = {eye[0] + d[0] * h, eye[1] + d[1] * h, eye[2] + d[2] * h};
      bool in = true;
      for (int i = 0; i < 3 && in; ++i) {
        const double* u = q.p[i], *v = q.p[(i + 1) % 3];
        const double ex[3] = {v[0] - u[0], v[1] - u[1], v[2] - u[2]}, w[3] = {m[0] - u[0], m[1] - u[1], m[2] - u[2]};
        in = (ex[1] * w[2] - ex[2] * w[1]) * n[0] + (ex[2] * w[0] - ex[0] * w[2]) * n[1] + (ex[0] * w[1] - ex[1] * w[0]) * n[2] >= 0;
      }
      if (in) { near = h; side = nd; }
    }
    bad += near < 1e8 && side > 0;
  }
  return bad;
}
inline void PieceIsSound(const Piece& p, const char* what) {
  for (int k = 0; k < yr::mesh::kSurfaces; ++k) CHECK(Consistent(p.surf[k]) && Backwards(p.surf[k]) == 0, "%s: %s, %d backwards", what, yr::mesh::SurfaceName(static_cast<Surface>(k)), Backwards(p.surf[k]));
}
inline bool In(const TurnedBox& b, double x, double y, double z, double grow = 0) {
  if (y < b.y0 - grow || y > b.y1 + grow) return false;
  const double dx = x - b.x, dz = z - b.z, c = std::cos(b.turn), s = std::sin(b.turn);
  return std::abs(c * dx + s * dz) <= b.hx + grow && std::abs(-s * dx + c * dz) <= b.hz + grow;
}
/** Every box of the level that comes near a point. */
struct Solids {
  static constexpr int n = 180;
  std::vector<std::vector<const TurnedBox*>> cell = std::vector<std::vector<const TurnedBox*>>(n * n);
  explicit Solids(const Built& all) {
    for (const ChunkBuild& c : all.chunks) for (const TurnedBox& b : c.solid) {
      const double r = std::hypot(b.hx, b.hz) + .6;
      for (int j = static_cast<int>((b.z - r) / 4); j <= static_cast<int>((b.z + r) / 4); ++j) for (int i = static_cast<int>((b.x - r) / 4); i <= static_cast<int>((b.x + r) / 4); ++i) if (i >= 0 && j >= 0 && i < n && j < n) cell[static_cast<size_t>(j) * n + static_cast<size_t>(i)].push_back(&b);
    }
  }
  bool Has(double x, double y, double z, double grow = 0) const {
    if (x < 0 || z < 0 || x >= 4 * n - 1 || z >= 4 * n - 1) return false;
    for (const TurnedBox* b : cell[static_cast<size_t>(z / 4) * n + static_cast<size_t>(x / 4)]) if (In(*b, x, y, z, grow)) return true;
    return false;
  }
};
/** What stands about, sought by place. */
struct Things {
  std::vector<std::vector<int>> cell = std::vector<std::vector<int>>(Solids::n * Solids::n);
  const Plan& m;
  explicit Things(const Plan& plan) : m(plan) {
    for (size_t k = 0; k < m.props.size(); ++k) {
      const yr::plan::Prop& p = m.props[k];
      const double r = std::hypot(p.w, p.d) / 2 + .1;
      for (int j = static_cast<int>((p.z - r) / 4); j <= static_cast<int>((p.z + r) / 4); ++j) for (int i = static_cast<int>((p.x - r) / 4); i <= static_cast<int>((p.x + r) / 4); ++i) if (i >= 0 && j >= 0 && i < Solids::n && j < Solids::n) cell[static_cast<size_t>(j) * Solids::n + static_cast<size_t>(i)].push_back(static_cast<int>(k));
    }
  }
  bool At(P2 q, double grow) const {
    if (q.x < 0 || q.z < 0) return false;
    for (int k : cell[static_cast<size_t>(q.z / 4) * Solids::n + static_cast<size_t>(q.x / 4)]) if (yr::plan::Inside(m.props[static_cast<size_t>(k)].Foot(grow), q)) return true;
    return false;
  }
};

/** Numbers that fit together, fronts outside, only the level's own surfaces (each of `needed` at least somewhere), within budget. */
inline void BuffersAndSurfaces(const Built& all, yr::Layout layout, const std::vector<Surface>& needed, size_t mostTris, size_t mostBoxes) {
  size_t sum = 0, most = 0, boxes = 0;
  int bad = 0, engine = 0, strange = 0, broken = 0, moved = 0, coats = 0, blind = 0, mirrors = 0;
  std::set<int> used;
  for (const ChunkBuild& c : all.chunks) {
    size_t n = 0;
    coats += uvchecks::CoatsUnclear(c.main);
    for (int s = 0; s < yr::mesh::kSurfaces; ++s) {
      const Buffer& b = c.main.surf[s];
      const char* name = yr::mesh::SurfaceName(static_cast<Surface>(s));
      if (b.Empty()) continue;
      used.insert(s);
      if (!Consistent(b) && broken++ < 5) std::printf("      chunk %d %s does not fit together\n", c.chunk, name);
      if (!yr::mesh::Used(static_cast<Surface>(s), layout) && strange++ < 5) std::printf("      chunk %d uses %s\n", c.chunk, name);
      const int k = Backwards(b);
      if (k && bad < 5) std::printf("      chunk %d %s: %d backwards\n", c.chunk, name, k);
      bad += k;
      if (c.chunk % 10 == 0) engine += Backwards(yr::mesh::EngineFrame(b), 100);
      if (c.chunk % 5 == 0) moved += uvchecks::UvMoved(b);
      if (static_cast<Surface>(s) == Surface::Mirror) { // silver that is gone at the rim and sound in the middle
        size_t gone = 0, sound = 0;
        for (size_t v = 0; v < b.Verts(); ++v) { gone += b.col[v * 4 + 3] < .02f; sound += b.col[v * 4 + 3] > .98f; } // between them: where the glass is ground at a slant
        blind += gone * 5 < b.Verts() || sound * 9 < b.Verts() || !std::all_of(b.col.begin(), b.col.end(), [](float part) { return part >= 0 && part <= 1; });
        mirrors += b.Verts() > 0;
      }
      n += b.Tris();
    }
    sum += n;
    most = std::max(most, n);
    boxes = std::max(boxes, c.solid.size());
  }
  std::printf("    %zu triangles, at most %zu and %zu collision boxes in a chunk\n", sum, most, boxes);
  CHECK(bad == 0 && engine == 0, "%d and %d triangles face away from their normal", bad, engine);
  CHECK(moved == 0, "%d texture coordinates do not survive as 16 bit floats", moved);
  CHECK(broken == 0 && strange == 0, "%d broken buffers, %d of another level's surfaces", broken, strange);
  CHECK(coats == 0, "%d painted corners do not say how whole their coat is", coats);
  CHECK(blind == 0, "%d of %d chunks with mirrors do not say how sound their silver is", blind, mirrors);
  CHECK(most < mostTris && boxes < mostBoxes, "budget: %zu triangles, %zu boxes", most, boxes);
  for (Surface s : needed) CHECK(used.count(static_cast<int>(s)), "nothing is made of %s", yr::mesh::SurfaceName(s));
}

/** Nothing lies in the place of something else, in a chunk or where two of them meet: it would flicker. */
inline void NothingLiesTwice(const Built& all) {
  const std::string bad = doubled::InSquares(all.map->cols, static_cast<int>(all.chunks.size()), [&](int k) { return &all.chunks[static_cast<size_t>(k)].main; });
  CHECK(bad.empty(), "%s", bad.c_str());
}

/** What a level under the open sky has of a room: all of it; a floor only; not even that at the height of 0. */
enum class Walled : int { Room, Laid, Bare };
/** Floor under every open spot, a ceiling over it, and every wall covered from its foot to its top, once. `open`: m2 of a wall that are windows; `overhead`: m2 of ceiling that are open;
    `foot`: how high the walls of a shape begin where not at 0, and its floor is then not looked at here. */
inline void Closed(const Built& all, const std::function<double(int)>& open = nullptr, double overhead = 0, const std::function<Walled(int)>& is = nullptr, const std::function<double(int)>& foot = nullptr) {
  const Plan& m = *all.map;
  double floor = 0, roof = 0, want = 0, over = 0;
  for (size_t k = 0; k < m.shapes.size(); ++k) if (!m.shapes[k].solid) for (const Poly& p : m.Showing(static_cast<int>(k))) {
    const Walled w = is ? is(static_cast<int>(k)) : Walled::Room;
    if (w != Walled::Bare && (!foot || foot(static_cast<int>(k)) == 0)) want += yr::plan::Area(p);
    if (w == Walled::Room) over += yr::plan::Area(p);
  }
  int gaps = 0;
  double missing = 0;
  for (const ChunkBuild& c : all.chunks) {
    const yr::plan::Chunk& chunk = m.chunks[static_cast<size_t>(c.chunk)];
    std::set<int> heights;
    for (int k : chunk.shapes) if (!is || is(k) == Walled::Room) heights.insert(static_cast<int>(std::lround(m.shapes[static_cast<size_t>(k)].height * 1000)));
    std::map<std::pair<int, int>, std::vector<std::pair<int, Tri>>> upright; // by direction and distance of their plane
    for (int s = 0; s < yr::mesh::kSurfaces; ++s) {
      if (static_cast<Surface>(s) == Surface::Stain) continue; // lies on what is there
      const Buffer& b = c.main.surf[s];
      for (size_t t = 0; t < b.Tris(); ++t) {
        const Tri q = TriAt(b, t);
        const std::array<double, 3> n = Facing3(q);
        const double a = std::hypot(n[0], n[1], n[2]), up = b.nrm[b.idx[t * 3] * 3 + 1];
        if (a < 1e-9) continue;
        if (up > .999 && std::abs(q.p[0][1]) + std::abs(q.p[1][1]) + std::abs(q.p[2][1]) < 1e-6) {
          const int under = foot ? m.FloorAt({(q.p[0][0] + q.p[1][0] + q.p[2][0]) / 3, (q.p[0][2] + q.p[1][2] + q.p[2][2]) / 3}) : -1;
          if (under < 0 || foot(under) == 0) floor += a / 2; // and not the top of what stands lower
        }
        else if (up < -.999 && foot && m.FloorAt({(q.p[0][0] + q.p[1][0] + q.p[2][0]) / 3, (q.p[0][2] + q.p[1][2] + q.p[2][2]) / 3}) < 0) continue; // the head of a window
        else if (up < -.999 && std::abs(q.p[0][1] - q.p[1][1]) + std::abs(q.p[0][1] - q.p[2][1]) < 1e-6 && heights.count(static_cast<int>(std::lround(q.p[0][1] * 1000)))) roof += a / 2;
        else if (std::abs(up) < .001) {
          const double nx = b.nrm[b.idx[t * 3] * 3], nz = b.nrm[b.idx[t * 3] * 3 + 2], turn = std::atan2(nz, nx);
          upright[{static_cast<int>(std::floor(turn * 200)), static_cast<int>(std::floor((nx * q.p[0][0] + nz * q.p[0][2]) * 50))}].push_back({s, q});
        }
      }
    }
    for (int k : chunk.sides) {
      const yr::plan::Side& w = m.sides[static_cast<size_t>(k)];
      if (is && is(w.shape) != Walled::Room) continue;
      const double l = yr::plan::Length(w.b - w.a), turn = std::atan2(w.n.z, w.n.x), off = yr::plan::Dot(w.n, w.a);
      const P2 e = yr::plan::Unit(w.b - w.a);
      const double low = foot && w.y0 <= 0 ? foot(w.shape) : w.y0;
      double got = 0;
      const int i0 = static_cast<int>(std::floor(turn * 200)), j0 = static_cast<int>(std::floor(off * 50));
      for (int i = i0 - 1; i <= i0 + 1; ++i) for (int j = j0 - 1; j <= j0 + 1; ++j) for (int wrap : {0, 1}) {
        if (wrap && i < 627 && i > -627) continue;
        const auto it = upright.find({wrap ? (i > 0 ? i - 1257 : i + 1257) : i, j});
        if (it == upright.end()) continue;
        for (const std::pair<int, Tri>& t : it->second) {
          bool on = true;
          for (int p = 0; p < 3 && on; ++p) {
            const P2 q{t.second.p[p][0], t.second.p[p][2]};
            const double u = yr::plan::Dot(q - w.a, e);
            on = std::abs(yr::plan::Dot(w.n, q) - off) < 2e-4 && u > -2e-4 && u < l + 2e-4 && t.second.p[p][1] > low - 2e-4 && t.second.p[p][1] < w.y1 + 2e-4;
          }
          if (on) { const std::array<double, 3> n = Facing3(t.second); got += std::hypot(n[0], n[1], n[2]) / 2; }
        }
      }
      const double whole = l * (w.y1 - low) - (open ? open(k) : 0);
      if (std::abs(got - whole) > .004 + whole * .002) { if (gaps++ < 6) std::printf("      wall at %.2f %.2f to %.2f %.2f, %.2f to %.2f: %.3f m2 of %.3f\n", w.a.x, w.a.z, w.b.x, w.b.z, low, w.y1, got, whole); missing += whole - got; }
    }
  }
  CHECK(std::abs(floor - want) < want * 2e-5 + 1 && std::abs(roof + overhead - over) < over * 2e-5 + 1, "%.1f m2 of floor for %.1f, %.1f of ceiling for %.1f", floor, want, roof + overhead, over);
  CHECK(gaps == 0, "%d walls are not covered once, %.2f m2 missing", gaps, missing);
}

/** Whoever walks stops where the wall is seen, not before and not behind it. */
inline void CollisionWhereTheWallsAre(const Built& all, const std::function<bool(P2)>& stands = nullptr, const std::function<bool(P2)>& shut = nullptr) { // `stands`: something is built there; `shut`: open to the eye, but nobody gets in
  const Plan& m = *all.map;
  const Solids solid(all);
  const Things things(m);
  Rng r(4);
  int through = 0, early = 0, inside = 0, tried = 0;
  while (tried < 9000) {
    const P2 q{r.Range(1, m.w - 1), r.Range(1, m.d - 1)};
    if (m.FloorAt(q) < 0 || m.Clear(q, .1) < .06) continue;
    ++tried;
    if (things.At(q, .05) || (stands && stands(q))) continue;
    inside += solid.Has(q.x, 1, q.z);
    const double a = r.Range(0, 2 * kPi);
    const P2 d{std::cos(a), std::sin(a)};
    double to = m.Ray(q, d, 12);
    if (shut) for (double t = .02; t < std::min(to, 12.0); t += .02) if (shut(q + d * t)) { to = t; break; }
    if (to >= 12) continue;
    if (shut && shut(q + d * (to + .02))) { if (!solid.Has(q.x + d.x * (to + .02), 1, q.z + d.z * (to + .02), .025) && through++ < 5) std::printf("      no collision in the opening at %.3f %.3f\n", q.x + d.x * to, q.z + d.z * to); }
    else if (m.FloorAt(q + d * (to + .02)) < 0 && !solid.Has(q.x + d.x * (to + .02), 1, q.z + d.z * (to + .02), .025) && through++ < 5) std::printf("      no collision at %.3f %.3f\n", q.x + d.x * to, q.z + d.z * to);
    const P2 e = q + d * (to * r.Range(0, .97)); // nothing stands before the wall but what can be seen there
    if (m.Clear(e, .1) < .03 || !solid.Has(e.x, 1, e.z) || things.At(e, .02) || (shut && shut(e))) continue;
    if (early++ < 5) std::printf("      collision only at %.3f %.3f, %.3f m from the wall\n", e.x, e.z, m.Clear(e, .3));
  }
  CHECK(through == 0 && early == 0 && inside == 0, "%d walls without collision, %d places with collision only, %d of them on open floor", through, early, inside);
}

/** Whatever reaches into the way at walking height can be bumped into, and nothing hangs at the height of a head. `soft`: may be walked through (leaves, cloth). */
inline void NothingInTheWayIsAGhost(const Built& all, const std::function<bool(P2, Surface)>& soft = nullptr) {
  const Plan& m = *all.map;
  const Solids solid(all);
  int ghosts = 0, low = 0, shown = 0;
  for (const ChunkBuild& c : all.chunks)
    for (int k = 0; k < yr::mesh::kSurfaces; ++k) {
      const Surface s = static_cast<Surface>(k);
      if (s == Surface::Stain) continue;
      const Buffer& b = c.main.surf[k];
      for (size_t v = 0; v < b.Verts(); ++v) {
        const double x = b.pos[v * 3], y = b.pos[v * 3 + 1], z = b.pos[v * 3 + 2];
        if (y < .08 || y > 1.85 || solid.Has(x, std::min(y, .5), z, .12)) continue;
        const double clear = m.Clear({x, z}, .5);
        // along a wall: whoever walks keeps 0.32 m from it, and sees from 1.45 m
        if (clear < (y > 1.2 ? .27 : .36) || (soft && soft({x, z}, s))) continue;
        (y > 1.2 ? low : ghosts)++;
        if (shown++ % 40 == 0 && shown < 400) std::printf("      %s at %.2f %.2f %.2f, %.2f m from the wall\n", yr::mesh::SurfaceName(s), x, y, z, clear);
      }
    }
  CHECK(ghosts == 0 && low == 0, "%d corners in the way without collision, %d at the height of a head", ghosts, low);
}

/** Wood one can walk through is no thicker than a finger or two: what is thicker has something to bump into. */
inline void TwigsGiveWay(const Built& all) {
  const Solids solid(all);
  int thick = 0, thin = 0;
  double most = 0;
  for (const ChunkBuild& c : all.chunks) {
    const Buffer& b = Surf(c.main, Surface::Bark);
    for (size_t v = 0; v + 1 < b.Verts(); ++v) {
      const double x = b.pos[v * 3], y = b.pos[v * 3 + 1], z = b.pos[v * 3 + 2];
      if (y < .08 || y > 1.85 || std::abs(b.uv0[v * 2] - b.uv0[v * 2 + 2]) > 1e-5f || solid.Has(x, std::min(y, .5), z, .12) || all.map->FloorAt({x, z}) < 0) continue;
      double apart = 0, turned = 0; // from one corner of a stem's ring to the next: how far, and how much its face has turned
      for (size_t k = 0; k < 3; ++k) { apart += std::pow(b.pos[v * 3 + 3 + k] - b.pos[v * 3 + k], 2); turned += std::pow(b.nrm[v * 3 + 3 + k] - b.nrm[v * 3 + k], 2); }
      if (turned < .01) continue;
      const double r = std::sqrt(apart / turned);
      ++(r < .025 ? thin : thick);
      most = std::max(most, r);
    }
  }
  std::printf("    twigs one brushes against: %d corners, the thickest %.0f mm\n", thin, most * 2000);
  CHECK(thick == 0, "%d corners of thick wood in the way without collision", thick);
}

/** Each lamp once, where the map says, with what glows about its middle. */
inline void LampsAndLenses(const Built& all, double across, double up, const std::function<bool(const yr::plan::Lamp&)>& bare = nullptr) { // `bare`: has nothing that glows of its own
  const Plan& m = *all.map;
  std::set<int> seen;
  int wrong = 0, away = 0;
  for (const ChunkBuild& c : all.chunks)
    for (int warm = 0; warm < 2; ++warm)
      for (const yr::mesh::LensRef& q : warm ? c.warm : c.cold) {
        const yr::plan::Lamp& l = m.lamps[static_cast<size_t>(q.fixture)];
        wrong += l.warm != (warm == 1) || !seen.insert(q.fixture).second;
        const Buffer& b = Surf(c.main, c.lens[warm]);
        double lo[3] = {1e9, 1e9, 1e9}, hi[3] = {-1e9, -1e9, -1e9};
        for (uint32_t v = q.first; v < q.first + q.count; ++v) for (int k = 0; k < 3; ++k) { lo[k] = std::min<double>(lo[k], b.pos[v * 3 + static_cast<size_t>(k)]); hi[k] = std::max<double>(hi[k], b.pos[v * 3 + static_cast<size_t>(k)]); }
        away += q.count == 0 || std::hypot((lo[0] + hi[0]) / 2 - l.x, (lo[2] + hi[2]) / 2 - l.z) > across || std::abs((lo[1] + hi[1]) / 2 - l.y) > up;
      }
  if (bare) for (size_t k = 0; k < m.lamps.size(); ++k) if (bare(m.lamps[k])) wrong += !seen.insert(static_cast<int>(k)).second;
  CHECK(wrong == 0 && away == 0 && seen.size() == m.lamps.size(), "%d lamps wrong, %d elsewhere, %zu of %zu there", wrong, away, seen.size(), m.lamps.size());
}

/** Everything well inside a folded passage, in its own frame and in order. */
inline std::vector<std::array<float, 14>> InsideOf(const Built& all, const yr::plan::Fold& f) {
  std::vector<std::array<float, 14>> out;
  std::set<int> chunks;
  const Plan& m = *all.map;
  for (double u : {-3.0, 0.0, 3.0}) for (double v : {-2.0, 0.0, 2.0}) { const int k = m.FloorAt(yr::plan::FromFold(f, {u, v})); if (k >= 0) chunks.insert(m.ChunkOf(k)); }
  const auto R = [](double v) { return static_cast<float>(std::round(v * 200) / 200); };
  const double high = m.HeightAt({f.x, f.z}) + .001;
  for (int c : chunks)
    for (int k = 0; k < yr::mesh::kSurfaces; ++k) {
      const Buffer& b = all.chunks[static_cast<size_t>(c)].main.surf[k];
      for (size_t v = 0; v < b.Verts(); ++v) {
        const P2 q = yr::plan::ToFold(f, {b.pos[v * 3], b.pos[v * 3 + 2]});
        if (std::abs(q.x) > yr::plan::kFoldTurn + yr::plan::kFoldWidth / 2 + .001 || std::abs(q.z) > yr::plan::kFoldPitch - yr::plan::kFoldWidth / 2 - .15) continue; // the middle lane and the turns into it
        if (b.pos[v * 3 + 1] < -.001 || b.pos[v * 3 + 1] > high) continue; // not what lies under it or over it
        const P2 n = yr::plan::ToFold(f, P2{f.x, f.z} + P2{b.nrm[v * 3], b.nrm[v * 3 + 2]});
        out.push_back({static_cast<float>(k), R(q.x), R(b.pos[v * 3 + 1]), R(q.z), R(n.x), R(n.z), R(b.uv0[v * 2]), R(b.uv0[v * 2 + 1]), R(b.uv1[v * 2]), R(b.uv1[v * 2 + 1]), R(b.col[v * 4]), R(b.col[v * 4 + 1]), R(b.col[v * 4 + 2]), R(b.col[v * 4 + 3])});
      }
    }
  std::sort(out.begin(), out.end());
  return out;
}
inline void FoldsAlikeInside(const Built& all, size_t atLeast) {
  const std::vector<std::array<float, 14>> first = InsideOf(all, all.map->folds[0]);
  CHECK(first.size() > atLeast, "%zu corners", first.size());
  for (size_t k = 1; k < all.map->folds.size(); ++k) {
    const std::vector<std::array<float, 14>> o = InsideOf(all, all.map->folds[k]);
    CHECK(o.size() == first.size(), "passage %zu has %zu corners inside, the first %zu", k, o.size(), first.size());
    int differ = 0; // each corner has one like it within a rounding step
    for (size_t v = 0; v < o.size(); ++v) {
      bool found = false;
      const std::array<float, 14> from{o[v][0], o[v][1] - .011f};
      for (auto it = std::lower_bound(first.begin(), first.end(), from); it != first.end() && (*it)[0] == o[v][0] && (*it)[1] <= o[v][1] + .011f && !found; ++it) {
        found = true;
        for (size_t c = 1; c < 14 && found; ++c) found = std::abs((*it)[c] - o[v][c]) < .011f;
      }
      if (!found && differ++ == 0) std::printf("      passage %zu: %s at %.3f %.3f %.3f normal %.2f %.2f uv %.3f %.3f / %.3f %.3f colour %.3f %.3f\n", k, yr::mesh::SurfaceName(static_cast<Surface>(static_cast<int>(o[v][0]))), o[v][1], o[v][2], o[v][3], o[v][4], o[v][5], o[v][6], o[v][7], o[v][8], o[v][9], o[v][10], o[v][13]);
    }
    CHECK(differ == 0, "passage %zu differs from the first in %d of %zu corners", k, differ, o.size());
  }
}

/** A way out: shut, its leaf fills the opening; it swings away from whoever comes; the way behind it is free. */
inline void TheDoor(const Built& all, const yr::mesh::DoorLeaf& leaf, P2 sill, double turn, double w, double h) {
  const Solids solid(all);
  const P2 in{std::cos(turn), std::sin(turn)}, across = yr::plan::Left(in);
  int open = 0;
  for (double v = -w / 2 - .1; v <= w / 2 + .1; v += .02) { const P2 q = sill + in * -.02 + across * v; open += !In(leaf.shut, q.x, 1, q.z) && !solid.Has(q.x, 1, q.z) && std::abs(v) < w / 2 - .01; }
  CHECK(open == 0, "%d gaps beside the leaf", open);
  PieceIsSound(leaf.piece, "leaf");
  double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
  for (const Buffer& b : leaf.piece.surf) for (size_t v = 0; v < b.Verts(); ++v) { const P2 q{b.pos[v * 3], b.pos[v * 3 + 2]}; x0 = std::min(x0, yr::plan::Dot(q, across)); x1 = std::max(x1, yr::plan::Dot(q, across)); y0 = std::min<double>(y0, b.pos[v * 3 + 1]); y1 = std::max<double>(y1, b.pos[v * 3 + 1]); }
  CHECK(x0 > -.001 && x1 < w && x1 > w - .03 && y0 >= 0 && y0 < .03 && y1 < h && y1 > h - .03, "leaf %.3f to %.3f, %.3f to %.3f", x0, x1, y0, y1);
  const P2 hinge{leaf.x, leaf.z};
  const double a = leaf.swing * 80 * kPi / 180;
  const P2 tip = hinge + P2{across.x * std::cos(a) - across.z * std::sin(a), across.x * std::sin(a) + across.z * std::cos(a)} * w;
  CHECK(yr::plan::Dot(tip - sill, in) > .7, "it opens towards what is behind it");
  for (double u = .3; u < 4; u += .1) for (double v : {-.33, 0.0, .33}) { const P2 q = sill + in * u + across * v; CHECK(all.map->FloorAt(q) >= 0 && !solid.Has(q.x, 1, q.z), "blocked %.1f m behind the door", u); }
}

/** The wall that stands in an opening while there is no way out: it closes it from the floor to the wall over it, in the wall's plane, and nobody gets through. */
inline void TheBlank(const Built& all, const yr::mesh::ChunkBuild& blank, P2 mid, P2 n, double w, double h) {
  PieceIsSound(blank.main, "blank");
  const P2 e = yr::plan::Left(n);
  double got = 0, off = 0;
  for (int s = 0; s < yr::mesh::kSurfaces; ++s) {
    const Buffer& b = blank.main.surf[s];
    for (size_t t = 0; t < b.Tris(); ++t) {
      const Tri q = TriAt(b, t);
      const std::array<double, 3> f = Facing3(q);
      double far = 0;
      for (const auto& p : q.p) { far = std::max(far, std::abs(yr::plan::Dot(P2{p[0], p[2]} - mid, n))); off = std::max({off, std::abs(yr::plan::Dot(P2{p[0], p[2]} - mid, e)) - w / 2, p[1] - h, -p[1]}); }
      if (far < 1e-4) got += std::hypot(f[0], f[1], f[2]) / 2;
    }
  }
  CHECK(std::abs(got - w * h) < .01 && off < .03, "%.3f m2 of wall in an opening of %.3f, %.3f m beyond it", got, w * h, off);
  const Solids solid(all);
  int open = 0, before = 0;
  for (double v = -w / 2 + .01; v < w / 2; v += .02) {
    const P2 q = mid + e * v;
    bool in = false, out = false;
    for (const yr::mesh::TurnedBox& b : blank.solid) { in = in || In(b, q.x - n.x * .03, 1, q.z - n.z * .03); out = out || In(b, q.x + n.x * .05, 1, q.z + n.z * .05); }
    open += !in; before += out;
  }
  CHECK(open == 0 && before == 0, "%d gaps in it, %d places before it", open, before);
}

/** Lights as the game hands them out: 40, 24 of them with shadows. Where more are wanted, the farthest go without. `over`: lamps that shine over the walls. */
inline void LightPoolCoversTheView(const Plan& m, double reach, double far, int mayFallShort = 0, bool (*over)(const yr::plan::Lamp&) = nullptr) {
  yr::plan::LampField field(reach);
  Rng r(19);
  int short_ = 0, most = 0, cut = 0, leaky = 0;
  std::vector<uint64_t> prev;
  for (int places = 0; places < 300; ++places) {
    const P2 eye = OpenPoint(m, r, .4);
    const double yaw = r.Range(-3.1, 3.1);
    field.Look(m, eye, yaw, 1.5708, far);
    const P2 ahead{-std::sin(yaw), -std::cos(yaw)};
    std::vector<yr::LightCandidate> c;
    for (size_t k = 0; k < m.lamps.size(); ++k) {
      const double d = std::hypot(m.lamps[k].x - eye.x, m.lamps[k].z - eye.z);
      if (d > far + 5) continue;
      const yr::plan::LampReach& e = field.Get(m, static_cast<int>(k));
      const bool above = over && over(m.lamps[k]) && m.lamps[k].power > 0;
      if (above ? yr::plan::Dot(P2{m.lamps[k].x, m.lamps[k].z} - eye, ahead) > -reach : field.Lights(e)) c.push_back({k, d, e.leakR});
    }
    const std::vector<yr::LightSlot> on = yr::AssignLights(c, 24, 40, reach, 2, prev);
    int n = 0;
    prev.clear();
    for (const yr::LightSlot& q : on) {
      prev.push_back(q.key);
      if (q.key == yr::kNoFixture) continue;
      ++n;
      cut += q.radius < reach;
      const yr::plan::LampReach& e = field.Get(m, static_cast<int>(q.key));
      leaky += !q.shadowed && q.radius > e.leakR;
      const yr::BounceCone b = yr::plan::BounceOf(e, q.radius, m.HeightAt({m.lamps[q.key].x, m.lamps[q.key].z}) - .1);
      leaky += b.On() && std::sin(b.outer) * b.reach > std::min(e.leakR, e.clearR + .3) + 1e-6;
    }
    short_ += n < static_cast<int>(c.size());
    most = std::max(most, static_cast<int>(c.size()));
  }
  std::printf("    at most %d lamps wanted at once; %d of 300 places want more than there are\n", most, short_);
  CHECK(short_ <= mayFallShort && cut <= 4 * mayFallShort && leaky == 0, "%d places short of lights, %d lights cut, %d leak", short_, cut, leaky);
}

template <class Fn> inline void AChunkIsQuick(const Built& all, Fn build, double typical = 45, double nearly = 170) {
  std::vector<double> ms = all.ms;
  std::sort(ms.begin(), ms.end());
  std::printf("    a chunk takes %.2f ms at the median, %.2f ms at most\n", ms[ms.size() / 2], ms.back());
  // the game builds them on worker threads, some way ahead of whoever walks; the limits leave room for another test beside this one
  CHECK(ms[ms.size() / 2] < typical && ms[ms.size() * 99 / 100] < nearly, "%.1f ms, %.1f ms", ms[ms.size() / 2], ms[ms.size() * 99 / 100]);
  const size_t k = all.chunks.size() / 2;
  const ChunkBuild again = build(static_cast<int>(k));
  int differ = 0;
  for (int s = 0; s < yr::mesh::kSurfaces; ++s) differ += again.main.surf[s].pos != all.chunks[k].main.surf[s].pos || again.main.surf[s].col != all.chunks[k].main.surf[s].col;
  CHECK(differ == 0, "two builds differ");
}

} // namespace planchecks
