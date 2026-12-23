// Building blocks for the meshers of the later levels (Core/YRPlan.h: walls at any angle).
// Private to the meshing module.
#pragma once

#include "Mesh/YRPlanMesh.h"
#include "YRMeshParts.h"

#include <vector>

namespace yr {
namespace mesh {
namespace parts {

constexpr double kPi = 3.14159265358979323846;


struct Tint { float r, g, b; };
inline void Paint(Writer& w, Tint t, double k = 1) {
  const auto c = [&](float v) { return static_cast<float>(std::min(1.0, v * k)); }; // colours travel as 8 bits
  w.r = c(t.r);
  w.g = c(t.g);
  w.bl = c(t.b);
}
inline V3 Add(V3 a, V3 b, double k = 1) { return {a.x + b.x * k, a.y + b.y * k, a.z + b.z * k}; }

/** The upright frame of something turned about the vertical: u along it, v across, y up. */
struct Frame {
  double x, z, c, s;
  Frame(double px, double pz, double turn) : x(px), z(pz), c(std::cos(turn)), s(std::sin(turn)) {}
  V3 At(double u, double y, double v) const { return {x + c * u - s * v, y, z + s * u + c * v}; }
  V3 Dir(double u, double y, double v) const { return {c * u - s * v, y, s * u + c * v}; }
};

/** Four corners with texture coordinates of their own (m). */
inline void Face(Writer& w, const V3 (&p)[4], V3 n, const double (&uv)[8], const float (&k)[4]) {
  for (int i = 0; i < 4; ++i) w.Push(p[i], n, uv[i * 2], uv[i * 2 + 1], k[i]);
  w.Close(p[0], p[1], p[2], n);
}
/** A box in a frame, its texture running with it. */
inline void Block(Writer& w, const Frame& f, double u0, double y0, double v0, double u1, double y1, double v1, bool top = true, bool bottom = false) {
  const float one[4] = {1, 1, 1, 1};
  const auto side = [&](double au, double av, double bu, double bv, V3 n) {
    const V3 p[4] = {f.At(au, y0, av), f.At(bu, y0, bv), f.At(bu, y1, bv), f.At(au, y1, av)};
    const double l0 = std::abs(n.x) + std::abs(n.z) > 0 ? au + av : 0, l1 = bu + bv;
    Face(w, p, n, {l0, -y0, l1, -y0, l1, -y1, l0, -y1}, one);
  };
  side(u0, v0, u1, v0, f.Dir(0, 0, -1));
  side(u0, v1, u1, v1, f.Dir(0, 0, 1));
  side(u0, v0, u0, v1, f.Dir(-1, 0, 0));
  side(u1, v0, u1, v1, f.Dir(1, 0, 0));
  for (int e = 0; e < 2; ++e) {
    if (!(e ? top : bottom)) continue;
    const double y = e ? y1 : y0;
    const V3 p[4] = {f.At(u0, y, v0), f.At(u1, y, v0), f.At(u1, y, v1), f.At(u0, y, v1)};
    Face(w, p, {0, e ? 1.0 : -1.0, 0}, {u0, v0, u1, v0, u1, v1, u0, v1}, one);
  }
}

/** Two directions square to a line and to each other; `spin` turns those of an upright one. */
void Across(V3 d, V3& a, V3& b, double spin = 0);
/** Round (or, with few sides, square) stock from a to b, `r0` thick there and `r1` here. */
void Tube(Writer& w, V3 a, V3 b, double r0, double r1, int sides, double along = 0, double spin = 0);
/** A flat round end. */
void Disc(Writer& w, V3 m, V3 n, double r, int sides, double spin = 0);
/** A round lump where two lengths of pipe meet. */
void Ball(Writer& w, V3 m, double r, int around, int up, double spin = 0);

/** A frame that may lean any way: x along, y up, z out of it. `off` shifts the texture, so that no two pieces show the same part of it. */
struct Base {
  V3 o, x{1, 0, 0}, y{0, 1, 0}, z{0, 0, 1};
  double off = 0;
  V3 At(double a, double b, double c) const { return Add(Add(Add(o, x, a), y, b), z, c); }
  V3 Dir(double a, double b, double c) const { return Add(Add(V3{x.x * a, x.y * a, x.z * a}, y, b), z, c); }
  Base On(double a, double b, double c) const { Base q = *this; q.o = At(a, b, c); return q; }
  /** Turned about its own z, x towards y. */
  Base Roll(double t) const { Base q = *this; q.x = Dir(std::cos(t), std::sin(t), 0); q.y = Dir(-std::sin(t), std::cos(t), 0); return q; }
  /** Turned about its own x, y towards z. */
  Base Tip(double t) const { Base q = *this; q.y = Dir(0, std::cos(t), std::sin(t)); q.z = Dir(0, -std::sin(t), std::cos(t)); return q; }
};
/** On the floor at (x, z): x along `turn`, z across it. */
Base Standing(double x, double z, double turn, double off = 0);
/** On a wall at `at`, seen from in front: x to the right, z out of it. */
Base Hanging(plan::P2 at, double y, plan::P2 n, double off = 0);

/** A box in such a frame. The grain runs along x, or up it. `hidden`: faces left out, 1 -x, 2 +x, 4 bottom, 8 top, 16 back, 32 front. */
void Bar(Writer& w, const Base& b, double x0, double y0, double z0, double x1, double y1, double z1, bool up = false, int hidden = 4);
/** A box with its edges taken off by `r` and shaded round, but for its underside. */
void Soft(Writer& w, const Base& b, double x0, double y0, double z0, double x1, double y1, double z1, double r);
/** Something turned: its outline from below, round the outside, to the top (and on down the inside); `wave` makes every other corner stand out. */
struct Ring { double r, y, wave = 0; };
void Lathe(Writer& w, const Base& b, const std::vector<Ring>& outline, int sides);
/** A thin sheet with two sides. */
void Sheet(Writer& w, const V3 (&p)[4]);
/** One cell of a sheet of pictures, `u` and `v` from its middle to its right edge and its foot; the share `cu`, `cv` of the cell round its middle. */
void Cell(Writer& w, V3 at, V3 u, V3 v, V3 n, int cell, int cols, int rows, double cu = 1, double cv = 1);

/** Darker towards whatever stands on the floor: there is no ambient occlusion in the game. */
inline float Contact(double gap) { const double t = std::max(0.0, 1 - gap / 0.55); return static_cast<float>(1 - 0.5 * t * t); }

/** Which folded passage a point lies in, or -1: inside one everything counts in its own frame. */
int FoldAt(const plan::Plan& m, plan::P2 q);

/** What a floor or a ceiling is made of. */
struct Coat { Surface s; Tint t; float a = 1; };
/** The floor and the ceiling of what shows of a shape, darker along the walls. `folded`: it is part of a folded passage. */
void LayFlat(Piece& p, const plan::Plan& m, int shape, bool folded, const Coat& under, const Coat& over);
/** A stain, its middle at `at`, `u` and `v` from there to its right edge and its foot; just off the surface. */
void Mark(Piece& p, int cell, V3 at, V3 u, V3 v, V3 n, double strength);
/** The collision of a wall that stands on the floor: it reaches into the wall, but not out of the far side of a sharp corner. */
void WallSolid(ChunkBuild& out, const plan::Plan& m, const plan::Side& s);

} // namespace parts
} // namespace mesh
} // namespace yr
