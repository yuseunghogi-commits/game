// Building blocks for the meshers of the later levels (Core/YRPlan.h: walls at any angle).
// Private to the meshing module.
#pragma once

#include "Core/YRRng.h"
#include "Mesh/YRPlanMesh.h"
#include "YRMeshParts.h"

#include <functional>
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
/** Round stock along a bent way in one skin, `r` thick at each of its points; where that is nothing it is closed. */
void Winding(Writer& w, const std::vector<V3>& way, const std::vector<double>& r, int sides);
/** A flat round end. */
void Disc(Writer& w, V3 m, V3 n, double r, int sides, double spin = 0);
/** A round lump where two lengths of pipe meet. */
void Ball(Writer& w, V3 m, double r, int around, int up, double spin = 0);

/** A frame that may lean any way: x along, y up, z out of it. `off` shifts the texture, so that no two pieces show the same part of it. */
struct Base {
  V3 o{0, 0, 0}, x{1, 0, 0}, y{0, 1, 0}, z{0, 0, 1};
  double off = 0;
  V3 At(double a, double b, double c) const { return Add(Add(Add(o, x, a), y, b), z, c); }
  V3 Dir(double a, double b, double c) const { return Add(Add(V3{x.x * a, x.y * a, x.z * a}, y, b), z, c); }
  Base On(double a, double b, double c) const { Base q = *this; q.o = At(a, b, c); return q; }
  /** Turned about its own z, x towards y. */
  Base Roll(double t) const { Base q = *this; q.x = Dir(std::cos(t), std::sin(t), 0); q.y = Dir(-std::sin(t), std::cos(t), 0); return q; }
  /** Turned about its own y, x towards z. */
  Base Turned(double t) const { Base q = *this; q.x = Dir(std::cos(t), 0, std::sin(t)); q.z = Dir(-std::sin(t), 0, std::cos(t)); return q; }
  /** Turned about its own x, y towards z. */
  Base Tip(double t) const { Base q = *this; q.y = Dir(0, std::cos(t), std::sin(t)); q.z = Dir(0, -std::sin(t), std::cos(t)); return q; }
};
/** All that is drawn of one piece, in a frame, into another. */
void Into(Piece& to, const Piece& from, const Base& b);
/** On the floor at (x, z): x along `turn`, z across it. */
Base Standing(double x, double z, double turn, double off = 0);
/** On a wall at `at`, seen from in front: x to the right, z out of it. */
Base Hanging(plan::P2 at, double y, plan::P2 n, double off = 0);

/** A box in such a frame. The grain runs along x, or up it. `hidden`: faces left out, 1 -x, 2 +x, 4 bottom, 8 top, 16 back, 32 front. */
void Bar(Writer& w, const Base& b, double x0, double y0, double z0, double x1, double y1, double z1, bool up = false, int hidden = 4);
/** A pane of clear glass across such a frame, `z` out of it; the other side of it too unless something else has that. */
void Glazing(Piece& p, const Base& b, double x0, double y0, double x1, double y1, double z, bool back = true);
/** A box with its edges taken off by `r` and shaded round, but for its underside. */
void Soft(Writer& w, const Base& b, double x0, double y0, double z0, double x1, double y1, double z1, double r);
/** A stuffed box: its edges are round by `r`, its faces swell by up to `crown`; no underside. `cord`: sewn round the edge of its top. */
void Puffed(Writer& w, const Base& b, double x0, double y0, double z0, double x1, double y1, double z1, double r, double crown, bool cord = false);
/** A block with one outline all along it from x0 to x1, the same before and behind: `cut` is half its depth and its height, from its foot upwards. */
void Shaped(Writer& w, const Base& b, double x0, double x1, const std::vector<plan::P2>& cut);
/** What is spread over a bed from z0 to z1 and hangs down at its sides: `half` wide on top, which lies at y1, its hems at y0. */
void Spread(Writer& w, const Base& b, double half, double y0, double y1, double z0, double z1, uint32_t look);
/** A pillow round the middle of the frame, flat in its x and z: thin where it is sewn, its corners pulled out. */
void Pillow(Writer& w, const Base& b, double wide, double deep, double high);
/** Something turned: its outline from below, round the outside, to the top (and on down the inside); `wave` makes every other corner stand out. */
struct Ring { double r, y, wave = 0; };
void Lathe(Writer& w, const Base& b, const std::vector<Ring>& outline, int sides);
/** The head of a bolt, six-sided, `r` from its middle to a corner, standing `high` along n. */
void Bolt(Writer& w, V3 at, V3 n, double r, double high, double spin = 0);
/** `n` of them about the frame's own y, `ring` from it, standing along it. */
void Bolts(Writer& w, const Base& b, double ring, int n, double r, double high, double start = 0);
/** A rivet's low round head. */
void Rivet(Writer& w, V3 at, V3 n, double r);
/** `n` of them round a drum about the frame's own y, `ring` thick. */
void Rivets(Writer& w, const Base& b, double ring, int n, double r, double start = 0);
/** A ring about the frame's own y, `ring` from it to the middle of what it is made of, which is `r` thick. */
void Hoop(Writer& w, const Base& b, double ring, double r, int round, int about);
/** An instrument with a needle, z out of what it is on; `at`: where that stands, 0 to 1. */
void Gauge(Piece& p, const Base& b, double r, double at, Tint rim);
/** A sheet `thick` strong pressed into shape: `at` are points of its front in the frame, `across` to a row, that side in front from where
    across x along the rows points. Its back and its worn round rim go with it. */
void Moulded(Writer& w, const Base& b, const std::vector<V3>& at, int across, double thick);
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
/** The floor and the ceiling of what shows of a shape, darker along the walls. `folded`: it is part of a folded passage.
    `turn`: which way the textures run; `open`: left out of the ceiling; `floor`: how high it lies, kNoFloor for none. */
constexpr double kNoFloor = -1e6;
void LayFlat(Piece& p, const plan::Plan& m, int shape, bool folded, const Coat& under, const Coat& over, double turn = 0, const std::vector<plan::Poly>* open = nullptr, double floor = 0);
/** Some outlines cut along lines `every` metres apart, square to `u` and along it, but for crumbs. */
void Slice(std::vector<plan::Poly>& parts, plan::P2 u, double every);
/** A stain, its middle at `at`, `u` and `v` from there to its right edge and its foot; just off the surface. */
void Mark(Piece& p, int cell, V3 at, V3 u, V3 v, V3 n, double strength);
/** A raised panel lying on something upright, its grain running up. */
void Panel(Writer& w, const Base& b, double half, double high, double raise);
/** A door with four raised panels, `half` wide to each side, standing `z` out of its base. */
void Leaf(Writer& w, const Base& b, double half, double high, double z, double raise);
/** Does the wall turn away from the room at this end, `y` up? Then what sticks out of it has to go round the corner. */
bool TurnsAway(const plan::Plan& m, plan::P2 corner, plan::P2 out, plan::P2 n, double y);

/** A wall from its foot up: `low` to `band`, `mid` above; and what runs along it (0: nothing). */
struct WallLook {
  Surface low = Surface::Plaster, mid = Surface::Plaster;
  Tint lowT{1, 1, 1}, midT{1, 1, 1}, trim{1, 1, 1}, top{1, 1, 1};
  double band = .5, skirt = 0, rail = 0, cornice = 0;
  bool upright = false; // the grain of a wooden wall runs up
  /** Instead of `low` and `mid`: what it is covered with from its foot up, each as far as `to`. */
  struct Course { double to; Surface s; Tint t; };
  std::vector<Course> courses;
  double foot = 0, solid = 0; // where it is seen from, and where what one runs into starts
};
/** An opening in a wall: along it from its corner `a`, and up. In order, and apart from each other. */
struct WallHole { double t0, t1, y0, y1; };
/** All of a wall but for its holes, and its collision (which has none). */
void DressWall(ChunkBuild& out, const plan::Plan& m, int side, const WallLook& look, const std::vector<WallHole>& holes, bool folded);
/** What closes an opening `w` wide, its middle at `mid` in a wall that faces `n`, as if there had never been one: the wall over it
    carried down to the floor. */
std::vector<plan::Side> Blanks(const plan::Plan& m, plan::P2 mid, plan::P2 n, double w);
/** Nobody gets through it. */
void BlankSolid(ChunkBuild& out, const plan::Side& blank);
/** Beams under the ceiling of a hall, crossing over its whole width. */
void Beams(Piece& p, const plan::Shape& s, Tint wood);

constexpr Tint kBrass{.62f, .42f, .16f};
/** Something that stands about, as its mesh is made: x along its width, z towards the wall behind it. */
struct Stock {
  Piece& p;
  const plan::Prop& o;
  Rng r;
  Base b;
  double u, v; // half its width and depth
  Tint wood;
  Stock(Piece& piece, const plan::Prop& prop, Tint stock) : p(piece), o(prop), r(prop.look), b(Standing(prop.x, prop.z, prop.turn, Hash01(prop.x, prop.z, 11) * 7)), u(prop.w / 2), v(prop.d / 2), wood(stock) {}
  Writer Of(Surface s, Tint t, double k = 1) const { Writer w = W(p, s); Paint(w, t, k); return w; }
  /** At a place on its front, seen from the room: z out of it. */
  Base Fore(double x, double y, double z) const { Base q = b.On(x, y, z); q.x = b.Dir(-1, 0, 0); q.z = b.Dir(0, 0, -1); return q; }
  void Leg(Writer& w, double x, double z, double y1, double r0 = .018, double r1 = .024) const { Tube(w, b.At(x, 0, z), b.At(x, y1, z), r0, r1, 6); }
  void Drawers(Writer& w, double x0, double x1, double y0, double y1, int n) const;
  void Radiator();
};
/** The collision `o` has as a box, or `round`. */
void ThingSolid(ChunkBuild& out, const plan::Prop& o, bool round = false);
/** The collision of a wall that stands on the floor: it reaches into the wall, but not out of the far side of a sharp corner. */
void WallSolid(ChunkBuild& out, const plan::Plan& m, const plan::Side& s, double foot = 0);

} // namespace parts
} // namespace mesh
} // namespace yr
