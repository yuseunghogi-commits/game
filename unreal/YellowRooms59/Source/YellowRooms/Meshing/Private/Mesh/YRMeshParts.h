// Building blocks shared by the level meshers (YRRegionMesh.cpp: Level 0, YRBayMesh.cpp: Level 1).
// Private to the meshing module.
#pragma once

#include "Mesh/YRRegionMesh.h"
#include "Core/YRGeom.h"
#include "Core/YRPassage.h"

#include <algorithm>
#include <cmath>

namespace yr {
namespace mesh {
namespace parts {

struct V3 { double x, y, z; };
inline V3 Sub(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V3 Cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline double Dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 Norm(V3 a) { const double l = std::sqrt(Dot(a, a)); return l > 0 ? V3{a.x / l, a.y / l, a.z / l} : a; }

/** Less than a fiftieth of a millimetre from edge to edge, as where a net runs into one point: nobody misses such a triangle,
    and far from the start the engine's rounding could turn it over. */
inline bool Thin(V3 a, V3 b, V3 c) {
  const V3 p = Sub(b, a), q = Sub(c, a), s = Sub(c, b), way = Cross(p, q);
  return Dot(way, way) <= std::max({Dot(p, p), Dot(q, q), Dot(s, s)}) * 4e-10;
}

/** How many sides something round needs, `r` thick, so that its outline is nowhere more than .8 mm off: at least the `sides` asked for.
    Fewer than five of them mean something that is not round. */
inline int RoundEnough(double r, int sides) {
  constexpr double kOff = .0008, kHalfTurn = 3.14159265358979323846;
  constexpr int kMost = 72;
  if (sides < 5 || r <= kOff) return sides;
  return std::max(sides, std::min(kMost, static_cast<int>(std::ceil(kHalfTurn / std::acos(1 - kOff / r)))));
}

/** Small deterministic hash -> [0, 1). */
inline double Hash01(double a, double b, uint32_t salt) {
  uint32_t h = salt * 0x9E3779B9u;
  h ^= static_cast<uint32_t>(static_cast<int64_t>(std::floor(a * 64.0))) * 0x85EBCA6Bu;
  h = (h << 13) | (h >> 19);
  h ^= static_cast<uint32_t>(static_cast<int64_t>(std::floor(b * 64.0))) * 0xC2B2AE35u;
  h ^= h >> 16; h *= 0x7FEB352Du; h ^= h >> 15; h *= 0x846CA68Bu; h ^= h >> 16;
  return (h & 0xFFFFFF) / 16777216.0;
}

/**
 * Walls of neighbouring regions run into each other where they meet. Each region's stand a hair fuller than those of the
 * regions beside it, so that no two faces fall into one place and flicker.
 */
inline double OwnSkin(const RegionState& r) { return .0008 * ((r.i & 1) + 2 * (r.j & 1)); }

/** Appends geometry to one buffer: world-aligned UVs, one colour per call site. */
struct Writer {
  Buffer& b;
  double repeat;
  float r = 1, g = 1, bl = 1, a = 1;
  /** Texture coordinates follow this passage's own frame, so that every passage looks the same. */
  const Passage* frame = nullptr;

  static void Uv(V3 p, V3 n, double& u, double& v) {
    // floors and ceilings: plan (x, z); walls: (along, -height), so the texture's top is up
    if (std::abs(n.y) > 0.5) { u = p.x; v = p.z; }
    else if (std::abs(n.x) > std::abs(n.z)) { u = p.z; v = -p.y; }
    else { u = p.x; v = -p.y; }
  }
  /** One vertex: texture coordinates in metres, `k` darkens its colour. The normal may be given a little too long or short. */
  void Push(V3 p, V3 n, double u, double v, float k = 1) {
    const double l = Dot(n, n);
    if (std::abs(l - 1) > 1e-7 && l > 1e-12) { const double by = 1 / std::sqrt(l); n = {n.x * by, n.y * by, n.z * by}; }
    b.pos.insert(b.pos.end(), {static_cast<float>(p.x), static_cast<float>(p.y), static_cast<float>(p.z)});
    b.nrm.insert(b.nrm.end(), {static_cast<float>(n.x), static_cast<float>(n.y), static_cast<float>(n.z)});
    b.uv0.insert(b.uv0.end(), {static_cast<float>(u / repeat), static_cast<float>(v / repeat)});
    b.uv1.insert(b.uv1.end(), {static_cast<float>(u / kMacroRepeat), static_cast<float>(v / kMacroRepeat)});
    b.col.insert(b.col.end(), {r * k, g * k, bl * k, a});
  }
  void Vert(V3 p, V3 n, float k = 1) {
    double u, v;
    if (frame) {
      V3 q = p, m = n;
      ToLocal(*frame, p.x, p.z, q.x, q.z);
      ToLocal(*frame, p.x + n.x, p.z + n.z, m.x, m.z);
      m.x -= q.x; m.z -= q.z;
      Uv(q, m, u, v);
    } else {
      Uv(p, n, u, v);
    }
    Push(p, n, u, v, k);
  }
  /** Two triangles over the last four vertices, front face where (B-A)x(C-A) points along n. */
  void Close(V3 p0, V3 p1, V3 p2, V3 n) {
    const uint32_t base = static_cast<uint32_t>(b.Verts()) - 4;
    V3 way = Cross(Sub(p1, p0), Sub(p2, p0));
    if (Dot(way, way) < 1e-14) { // two of its corners are one: the other half tells
      const float* last = &b.pos[(base + 3) * 3];
      way = Cross(Sub(p2, p0), Sub(V3{last[0], last[1], last[2]}, p0));
    }
    const bool flip = Dot(way, n) < 0;
    if (!flip) b.idx.insert(b.idx.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
    else b.idx.insert(b.idx.end(), {base, base + 2, base + 1, base, base + 3, base + 2});
  }
  /** Two triangles for every mesh of a net: the last `rows` x `across` vertices, pushed row by row. They face where their
      normals do: each of them by itself, or with `whole` all of them the way most of the net does (a surface that is steep in
      places, whose normals say little about a single triangle). */
  void Net(size_t across, size_t rows, bool whole = false) {
    const auto first = static_cast<uint32_t>(b.Verts() - across * rows), wide = static_cast<uint32_t>(across);
    const auto At = [&](const std::vector<float>& of, uint32_t k) { return V3{of[k * 3], of[k * 3 + 1], of[k * 3 + 2]}; };
    const size_t from = b.idx.size();
    double most = 0;
    for (uint32_t j = 0; j + 1 < rows; ++j) for (uint32_t i = 0; i + 1 < across; ++i) {
      const uint32_t k[4] = {first + j * wide + i, first + j * wide + i + 1, first + (j + 1) * wide + i + 1, first + (j + 1) * wide + i};
      for (int half = 0; half < 2; ++half) {
        const uint32_t p = k[0], q = k[half + 1], s = k[half + 2];
        const V3 o = At(b.pos, p), e = At(b.pos, q), f = At(b.pos, s), way = Cross(Sub(e, o), Sub(f, o)), n0 = At(b.nrm, p), n1 = At(b.nrm, q), n2 = At(b.nrm, s);
        if (Thin(o, e, f)) continue;
        const double out = Dot(way, V3{n0.x + n1.x + n2.x, n0.y + n1.y + n2.y, n0.z + n1.z + n2.z});
        most += out;
        if (whole || out >= 0) b.idx.insert(b.idx.end(), {p, q, s});
        else b.idx.insert(b.idx.end(), {p, s, q});
      }
    }
    if (whole && most < 0) for (size_t k = from; k < b.idx.size(); k += 3) std::swap(b.idx[k + 1], b.idx[k + 2]);
  }
  /** Quad p0..p3 (either winding) facing n. */
  void Quad(V3 p0, V3 p1, V3 p2, V3 p3, V3 n) {
    for (V3 p : {p0, p1, p2, p3}) Vert(p, n);
    Close(p0, p1, p2, n);
  }
  /** The same with a shade per corner. */
  void Shaded(const V3 (&p)[4], V3 n, float k0, float k1, float k2, float k3) {
    const float k[4] = {k0, k1, k2, k3};
    for (int i = 0; i < 4; ++i) Vert(p[i], n, k[i]);
    Close(p[0], p[1], p[2], n);
  }
  /** Axis-aligned box (x, y, z ranges); top and bottom faces optional. */
  void BoxFaces(double x0, double y0, double z0, double x1, double y1, double z1, bool top, bool bottom) {
    const V3 A{x0, y0, z0}, B{x1, y0, z0}, C{x1, y0, z1}, D{x0, y0, z1};
    const V3 E{x0, y1, z0}, F{x1, y1, z0}, G{x1, y1, z1}, H{x0, y1, z1};
    Quad(A, B, F, E, {0, 0, -1});
    Quad(C, D, H, G, {0, 0, 1});
    Quad(D, A, E, H, {-1, 0, 0});
    Quad(B, C, G, F, {1, 0, 0});
    if (top) Quad(E, F, G, H, {0, 1, 0});
    if (bottom) Quad(A, D, C, B, {0, -1, 0});
  }
  void Down(double x0, double z0, double x1, double z1, double y) { Quad({x0, y, z0}, {x1, y, z0}, {x1, y, z1}, {x0, y, z1}, {0, -1, 0}); }
  void Up(double x0, double z0, double x1, double z1, double y) { Quad({x0, y, z0}, {x1, y, z0}, {x1, y, z1}, {x0, y, z1}, {0, 1, 0}); }
};

inline Writer W(Piece& p, Surface s) { return Writer{p.surf[static_cast<size_t>(s)], RepeatMetres(s)}; }

inline void Collide(Piece& p, const Rect& r, double y0, double y1) { p.collision.push_back({r.x0, y0, r.z0, r.x1, y1, r.z1}); }

/** What is left of a rectangle after cutting others out of it. */
inline std::vector<Rect> FloorPieces(const Rect& r, const std::vector<Rect>& holes) {
  std::vector<Rect> out{r};
  for (const Rect& h : holes) {
    std::vector<Rect> next;
    for (const Rect& a : out) {
      if (!Overlaps(a, h)) { next.push_back(a); continue; }
      if (h.z0 > a.z0) next.push_back({a.x0, a.z0, a.x1, std::min(a.z1, h.z0)});
      if (h.z1 < a.z1) next.push_back({a.x0, std::max(a.z0, h.z1), a.x1, a.z1});
      const double z0 = std::max(a.z0, h.z0), z1 = std::min(a.z1, h.z1);
      if (h.x0 > a.x0) next.push_back({a.x0, z0, std::min(a.x1, h.x0), z1});
      if (h.x1 < a.x1) next.push_back({std::max(a.x0, h.x1), z0, a.x1, z1});
    }
    out.clear();
    for (const Rect& a : next) if (a.W() > 1e-6 && a.D() > 1e-6) out.push_back(a);
  }
  return out;
}

// ------------------------------------------------------------------ Level 0's smaller things (YRRoomFittings.cpp)
/** Something the ceiling carries besides its lamps, in the middle of a panel or in place of one. */
struct CeilingThing {
  enum Kind : uint8_t { Outlet, Intake, Sprinkler, Detector } kind;
  Rect at; // its panel
  double luck;
  bool InPlace() const { return kind == Outlet || kind == Intake; } // of the panel
};
std::vector<CeilingThing> CeilingThings(const Rect& rect, const std::vector<Rect>& lamps, const RegionContent& c);
/** `y`: how high the panel lies there. */
void CeilingThingPiece(Piece& p, const CeilingThing& t, double y);
/** Sockets low on some of the walls. `own`: how much fuller they stand. */
void Sockets(Piece& p, const Rect& rect, const RegionContent& c, int moving, double own);
/** What one sees at the edge of a hole, and down in it. */
void HoleSection(Piece& p, const Rect& h);

} // namespace parts

// ------------------------------------------------------------------ Level 1 (YRBayMesh.cpp)
RegionBuild BuildBayRegion(const World& w, int region);
Piece BuildBayEdge(const World& w, int region, int side);
Piece BuildBayShell(const World& w);
// ------------------------------------------------------------------ its cars (YRCarMesh.cpp)
void CarPiece(Piece& p, const Car& c);

} // namespace mesh
} // namespace yr
