// Outside: the lawn lies under everything, roads and paths are laid on it, and houses, fences and trees are drawn whole from
// their lists; the walls of the plan give only their collision there. Inside, houses are rooms like those of the other levels.
#include "Mesh/YRSuburbMesh.h"

#include "Core/YRBays.h"
#include "YRDressing.h"
#include "YRFurniture.h"
#include "YRHousehold.h"

namespace yr {
namespace mesh {

using namespace parts;
using parts::V3;
using plan::P2;
using plan::Poly;
using suburb::House;
using suburb::Level;
using suburb::Line;
using suburb::Thing;

namespace {

// ------------------------------------------------------------------ colours
constexpr Tint kWhite{.84f, .83f, .78f}, kIron{.070f, .075f, .080f}, kGalvanised{.40f, .42f, .42f}, kStone{.60f, .58f, .53f}, kBark{.20f, .165f, .13f}, kPlastic{.78f, .78f, .74f};
constexpr float kOne[4] = {1, 1, 1, 1};
Tint Near(Tint t, double by) { const auto c = [&](float v) { return static_cast<float>(std::min(1.0, v * by)); }; return {c(t.r), c(t.g), c(t.b)}; }

/** What a house is done up in, outside. */
struct Dress { Tint wall, trim, door, roof; int stuff; /* 0 boards, 1 brick, 2 plaster */ bool hip, dormer, shutters; double slope; };
Dress DressOf(const House& h) {
  static const Tint walls[10] = {{.80f, .77f, .66f}, {.50f, .57f, .60f}, {.55f, .60f, .49f}, {.80f, .72f, .48f}, {.82f, .81f, .77f}, {.62f, .53f, .42f}, {.68f, .52f, .47f}, {.44f, .49f, .53f}, {.72f, .74f, .66f}, {.60f, .57f, .54f}};
  static const Tint bricks[3] = {{.92f, .80f, .74f}, {.74f, .66f, .60f}, {1.0f, .92f, .80f}};
  static const Tint doors[6] = {{.42f, .10f, .085f}, {.09f, .20f, .155f}, {.10f, .15f, .27f}, {.56f, .40f, .12f}, {.30f, .165f, .09f}, {.62f, .60f, .54f}};
  static const Tint roofs[4] = {{.36f, .33f, .31f}, {.30f, .33f, .36f}, {.44f, .32f, .26f}, {.32f, .34f, .29f}};
  const uint32_t k = h.look;
  Dress d;
  const uint32_t stuff = (k >> 27) % 8;
  d.stuff = stuff < 5 ? 0 : stuff < 7 ? 1 : 2;
  d.wall = d.stuff == 1 ? bricks[(k >> 16) % 3] : walls[(k >> 16) % 10];
  d.trim = (k >> 20) & 3 ? kWhite : Tint{.23f, .20f, .165f};
  d.door = doors[((k >> 22) + (h.differs == 5 ? 3 : 0)) % 6];
  d.roof = roofs[(k >> 25) & 3];
  d.hip = ((k >> 30) & 3) == 3 && h.grown < 0 && h.w - h.d > 1.4;
  d.dormer = ((k >> 29) & 1) && !d.hip && !h.joined[suburb::Front] && h.w > 9.5;
  d.shutters = ((k >> 24) & 3) == 1;
  d.slope = h.grown >= 0 ? .52 : .42 + .09 * ((k >> 18) & 3);
  return d;
}
/** And inside. */
struct Decor { Tint paper, trim, wood, cloth, carpet; };
const Decor& DecorOf(const Level& L, int zone) {
  static const Decor all[] = {
      {{.84f, .74f, .54f}, {.70f, .66f, .56f}, {.46f, .27f, .15f}, {.42f, .30f, .16f}, {.74f, .60f, .42f}},
      {{.64f, .70f, .58f}, {.72f, .70f, .62f}, {.40f, .24f, .14f}, {.25f, .32f, .22f}, {.56f, .60f, .46f}},
      {{.86f, .68f, .62f}, {.76f, .72f, .66f}, {.50f, .29f, .16f}, {.47f, .24f, .22f}, {.74f, .52f, .48f}},
      {{.62f, .70f, .76f}, {.74f, .74f, .72f}, {.42f, .28f, .17f}, {.22f, .29f, .38f}, {.52f, .56f, .62f}},
      {{.90f, .84f, .68f}, {.44f, .28f, .17f}, {.44f, .25f, .14f}, {.52f, .38f, .17f}, {.62f, .48f, .34f}},
      {{.74f, .66f, .74f}, {.70f, .66f, .64f}, {.38f, .23f, .15f}, {.34f, .26f, .38f}, {.60f, .50f, .58f}}};
  return all[zone >= 0 ? L.zones[static_cast<size_t>(zone)].look % 6 : 0];
}

// ------------------------------------------------------------------ outer walls
/** Three corners with texture coordinates of their own. */
void Tri(Writer& w, V3 a, V3 b, V3 c, V3 n, const double (&uv)[6]) {
  const uint32_t base = static_cast<uint32_t>(w.b.Verts());
  const V3 p[3] = {a, b, c};
  for (int i = 0; i < 3; ++i) w.Push(p[i], n, uv[i * 2], uv[i * 2 + 1]);
  if (Dot(Cross(Sub(b, a), Sub(c, a)), n) >= 0) w.b.idx.insert(w.b.idx.end(), {base, base + 1, base + 2});
  else w.b.idx.insert(w.b.idx.end(), {base, base + 2, base + 1});
}
/** Part of a wall seen from in front, `z` out of its base. */
void Flat(Writer& w, const Base& b, double x0, double y0, double x1, double y1, double z) {
  if (x1 - x0 < 1e-4 || y1 - y0 < 1e-4) return;
  Face(w, {b.At(x0, y0, z), b.At(x1, y0, z), b.At(x1, y1, z), b.At(x0, y1, z)}, b.z, {x0 + b.off, -y0, x1 + b.off, -y0, x1 + b.off, -y1, x0 + b.off, -y1}, kOne);
}
struct Hole { double x0, x1, top; }; // all of them stand on the ground
/** What lies between the holes, up to `most`, and what lies over them. */
template <class Fn> void Between(const std::vector<Hole>& holes, double x0, double x1, double y0, double y1, Fn fn) {
  double at = x0;
  for (const Hole& h : holes) {
    fn(at, h.x0, y0, y1);
    if (h.top < y1) fn(h.x0, h.x1, std::max(y0, h.top), y1);
    at = h.x1;
  }
  fn(at, x1, y0, y1);
}
/** Parts of one house stand against each other, their walls in line: each a hair fuller than the next, so that nothing flickers. */
House Seated(const House& of) {
  House h = of;
  h.w += .0016 * h.seat;
  h.d += .0016 * h.seat;
  return h;
}
Base WallBase(const House& h, int side) {
  const P2 n = suburb::Normal(h, static_cast<suburb::Face>(side));
  return Hanging(h.at + n * ((side < 2 ? h.d : h.w) / 2), .0006 * h.seat, n, Hash01(h.at.x + side, h.at.z, 3) * 2);
}
/** Along such a wall, x as its base counts it. */
double Along(const Base& b, P2 q) { return (q.x - b.o.x) * b.x.x + (q.z - b.o.z) * b.x.z; }

void PlateNumber(Piece& p, const Base& b, int number, double size, Tint plate = {.90f, .88f, .80f}) { // its middle at the base
  int digits[4], n = 0;
  for (int k = number; n < 4 && (k > 0 || n == 0); k /= 10) digits[n++] = k % 10;
  Writer c = W(p, Surface::Plate);
  Paint(c, plate);
  const double w = size * .66;
  for (int k = 0; k < n; ++k) Cell(c, b.At((k - (n - 1) / 2.0) * w, 0, 0), b.Dir(w / 2, 0, 0), b.Dir(0, -size / 2, 0), b.z, kMarkDigits + digits[n - 1 - k], kMarkCols, kMarkRows, .72, .92);
}
void Handle(Piece& p, const Base& b) {
  Writer g = W(p, Surface::Gloss);
  Paint(g, kBrass);
  Lathe(g, b.Tip(kPi / 2), {{.030, 0}, {.028, .008}, {.011, .012}, {.013, .036}, {.030, .054}, {.022, .070}, {0, .073}}, 8);
}
/** The frame round a doorway, seen from one side. */
void Around(Piece& p, const Base& b, double w, double h, Tint t, double deep, double wide = .10) {
  Writer c = W(p, Surface::Wood);
  Paint(c, t);
  const double in = w / 2 - .010;
  Bar(c, b, -in - wide, 0, -.004, -in, h + wide, deep, true, 4); // its back shows a little from the other side
  Bar(c, b, in, 0, -.004, in + wide, h + wide, deep, true, 4);
  Bar(c, b, -in, h - .010, -.004, in, h + wide, deep, false, 1 | 2);
}
/** A front door from its hinge side at x0 to x1, its middle plane at z = 0; the street is towards +z. */
void DoorBody(Piece& p, const Base& b, double x0, double x1, double high, Tint t, bool both) {
  Writer w = W(p, Surface::Wood);
  const double mid = (x0 + x1) / 2, half = (x1 - x0) / 2;
  Paint(w, t, .9);
  Bar(w, b, x0, .008, -.020, x1, high, .020, true, both ? 0 : 1 | 2 | 4 | 8 | 16);
  Paint(w, t);
  for (int side = 0; side < (both ? 2 : 1); ++side) {
    Base f = b.On(mid, 0, 0);
    if (side) { f.x = b.Dir(-1, 0, 0); f.z = b.Dir(0, 0, -1); }
    for (double e : {-1.0, 1.0}) {
      Panel(w, f.On(e * half * .45, .52, .020), half * .34, .34, .010);
      Panel(w, f.On(e * half * .45, 1.27, .020), half * .34, .30, .010);
    }
    // a small pane at the height of the eyes that shows nothing
    Writer g = W(p, Surface::Gloss);
    Paint(g, {.035f, .042f, .045f});
    Bar(g, f, -half * .74, 1.68, .018, half * .74, 1.92, .024, false, 1 | 2 | 4 | 8 | 16);
    for (double x : {-half * .25, half * .25}) Bar(w, f, x - .012, 1.68, .018, x + .012, 1.92, .034, true, 4 | 8 | 16);
  }
}
/** One that stays shut, on the face of the wall. */
void ShutDoor(Piece& p, const Base& b, Tint t, Tint trim) {
  constexpr double w = 1.06, h = 2.08;
  DoorBody(p, b.On(0, 0, .030), -w / 2, w / 2, h, t, false);
  Around(p, b, w + .02, h, trim, .075);
  Handle(p, b.On(w / 2 - .08, 1.02, .050));
}

void OuterWalls(Piece& p, const Level& L, int index, const Dress& d) {
  const House h = Seated(L.houses[static_cast<size_t>(index)]);
  const double E = suburb::EavesOf(h);
  const Surface stuff = d.stuff == 0 ? Surface::Siding : d.stuff == 1 ? Surface::BrickWall : Surface::Plaster;
  std::vector<const suburb::Opening*> near;
  const int col = h.chunk % L.map.cols, row = h.chunk / L.map.cols;
  for (int j = std::max(0, row - 1); j <= std::min(L.map.rows - 1, row + 1); ++j)
    for (int i = std::max(0, col - 1); i <= std::min(L.map.cols - 1, col + 1); ++i)
      for (int k : L.dressing[static_cast<size_t>(j * L.map.cols + i)].openings) if (L.openings[static_cast<size_t>(k)].house >= 0) near.push_back(&L.openings[static_cast<size_t>(k)]); // of its neighbour too: some stand where two parts meet
  for (int f = 0; f < 4; ++f) {
    const Base b = WallBase(h, f);
    const double l = f < 2 ? h.w : h.d, half = l / 2;
    Writer w = W(p, stuff);
    Paint(w, d.wall);
    if (h.joined[f]) { // seen only where the other part is lower
      if (h.storeys > 1) Flat(w, b, -half, 2.7, half, E, .02);
      continue;
    }
    std::vector<Hole> holes;
    for (const suburb::Opening* o : near) {
      const P2 q = o->a - P2{b.o.x, b.o.z};
      if (o->n.x * b.z.x + o->n.z * b.z.z > -.9 || std::abs(q.x * b.z.x + q.z * b.z.z) > .1) continue;
      const double x = Along(b, o->a);
      if (std::abs(x) < half + o->w / 2 - .01) holes.push_back({x - o->w / 2 < -half + .15 ? -half - .06 : x - o->w / 2, x + o->w / 2 > half - .15 ? half + .06 : x + o->w / 2, o->h});
    }
    std::sort(holes.begin(), holes.end(), [](const Hole& x, const Hole& y) { return x.x0 < y.x0; });
    Between(holes, -half - .03, half + .03, .16, E, [&](double x0, double x1, double y0, double y1) { Flat(w, b, x0, y0, x1, y1, .03); });
    Writer c = W(p, Surface::ConcreteWall);
    Paint(c, {.56f, .55f, .52f});
    Between(holes, -half - .045, half + .045, -.06, .20, [&](double x0, double x1, double y0, double y1) { if (x1 - x0 > .001 && y0 < 0) Bar(c, b, x0, y0, 0, x1, y1, .045, false, 4 | 16); });
    Writer t = W(p, Surface::Wood);
    Paint(t, d.trim);
    if (d.stuff != 1) for (double s : {-1.0, 1.0}) {
      double foot = .20;
      for (const Hole& o : holes) if (o.x0 < s * half && o.x1 > s * half) foot = o.top;
      Bar(t, b, s < 0 ? -half - .052 : half - .10, foot, 0, s < 0 ? -half + .10 : half + .052, E - .15, .056, true, foot > .3 ? 8 | 16 : 4 | 8 | 16);
    }
    Bar(t, b, -half - .05, E - .16, 0, half + .05, E + .02, .060, false, 8 | 16);
    if (h.storeys > 1) Bar(t, b, -half - .05, 2.86, 0, half + .05, 2.98, .062, false, 16);
    // doors nobody has opened; the grown houses have them too
    if (f < 2) {
      const double at = Along(b, f == suburb::Front ? suburb::At(h, h.doorU, -h.d / 2) : suburb::At(h, h.backU, h.d / 2));
      bool open = false;
      for (const Hole& o : holes) open = open || (o.x0 < at + 1.4 && o.x1 > at - 1.4);
      if (!open) ShutDoor(p, b.On(at, 0, 0), f == suburb::Front ? d.door : Near(d.trim, .85), d.trim);
      if (f == suburb::Front && h.number > 0) PlateNumber(p, b.On(at, 2.158, open ? .0785 : .0765), h.number, .085, {.56f, .40f, .15f});
    }
    if (f == suburb::Front && h.garage) {
      const Base g = b.On(Along(b, suburb::At(h, h.garageU, -h.d / 2)), 0, .03);
      Writer m = W(p, Surface::Gloss);
      Paint(m, Near(d.trim, .95));
      for (int k = 0; k < 4; ++k) {
        Bar(m, g, -1.28, .012 + .53 * k, 0, 1.28, .535 + .53 * k, .018, false, 1 | 2 | 4 | 8 | 16);
        for (int i = 0; i < 4; ++i) Panel(m, g.On(-.96 + .64 * i, .272 + .53 * k, .018), .27, .19, .010);
      }
      Around(p, g, 2.58, 2.14, d.trim, .045, .12);
      Writer i = W(p, Surface::Gloss);
      Paint(i, kIron);
      Bar(i, g, -.09, .30, .018, .09, .33, .045, false, 16);
    }
  }
}

// ------------------------------------------------------------------ roofs
void Roof(Piece& p, const House& h, const Dress& d) {
  Base b = Standing(h.at.x, h.at.z, h.turn, Hash01(h.at.x, h.at.z, 4) * 2);
  b.o.y = .0006 * h.seat;
  constexpr double over = .42, rake = .34, thick = .11;
  const double E = suburb::EavesOf(h), t = d.slope, hz = h.d / 2, hx = h.w / 2, ridge = E + hz * t, len = std::sqrt(1 + t * t);
  const double x0 = -hx - (h.joined[suburb::West] ? 0 : rake), x1 = hx + (h.joined[suburb::East] ? 0 : rake);
  Writer s = W(p, Surface::Shingle), w = W(p, Surface::Wood), g = W(p, d.stuff == 0 ? Surface::Siding : d.stuff == 1 ? Surface::BrickWall : Surface::Plaster);
  Paint(s, d.roof);
  Paint(g, d.wall);
  const double in = d.hip ? hz : 0;                      // how far the ridge ends from the walls
  const double r0 = d.hip ? -hx + in : x0, r1 = d.hip ? hx - in : x1;
  for (double e : {-1.0, 1.0}) {
    const double o = h.joined[e < 0 ? suburb::Front : suburb::Back] ? 0 : over, z = e * (hz + o), y = E - o * t, l = (hz + o) * len;
    const double a = d.hip ? -hx - o : x0, c = d.hip ? hx + o : x1;
    Face(s, {b.At(a, y, z), b.At(c, y, z), b.At(r1, ridge, 0), b.At(r0, ridge, 0)}, Norm(b.Dir(0, 1, e * t)), {a, l, c, l, r1, 0, r0, 0}, kOne);
    Paint(w, d.trim, .8);
    Face(w, {b.At(a, y - thick, z), b.At(c, y - thick, z), b.At(r1, ridge - thick, 0), b.At(r0, ridge - thick, 0)}, Norm(b.Dir(0, -1, -e * t)), {a, l, c, l, r1, 0, r0, 0}, kOne);
    Paint(w, d.trim);
    if (o > 0) Bar(w, b, a, y - thick - .04, std::min(z, z + e * .02), c, y + .012, std::max(z, z + e * .02), false, 0);
  }
  if (d.hip) for (double e : {-1.0, 1.0}) {
    const double x = e * (hx + over), y = E - over * t;
    const double l = (hz + over) * len, q = hz + over;
    Tri(s, b.At(x, y, -q), b.At(x, y, q), b.At(e * (hx - in), ridge, 0), Norm(b.Dir(e * t, 1, 0)), {-q, l, q, l, 0, 0});
    Tri(w, b.At(x, y - thick, -q), b.At(x, y - thick, q), b.At(e * (hx - in), ridge - thick, 0), Norm(b.Dir(-e * t, -1, 0)), {-q, l, q, l, 0, 0});
    Bar(w, b, std::min(x, x + e * .02), y - thick - .04, -q, std::max(x, x + e * .02), y + .012, q, false, 0);
  }
  for (double e : {-1.0, 1.0}) { // gables, and the boards along their edge
    const bool joined = h.joined[e < 0 ? suburb::West : suburb::East];
    if (d.hip) break;
    if (!joined || h.storeys > 1) Tri(g, b.At(e * (hx + .03), E - .02, -hz - .03), b.At(e * (hx + .03), E - .02, hz + .03), b.At(e * (hx + .03), ridge - .01, 0), b.Dir(e, 0, 0), {-hz, -E, hz, -E, 0, -ridge});
    if (joined) continue;
    const double x = e * (hx + rake);
    for (double q : {-1.0, 1.0}) {
      const double o = h.joined[q < 0 ? suburb::Front : suburb::Back] ? 0 : over, z = q * (hz + o), y = E - o * t, l = (hz + o) * len;
      Face(w, {b.At(x, y - .17, z), b.At(x, ridge - .17, 0), b.At(x, ridge + .02, 0), b.At(x, y + .02, z)}, b.Dir(e, 0, 0), {0, .19, l, .19, l, 0, 0, 0}, kOne);
      Face(w, {b.At(x - e * .03, y + .02, z), b.At(x, y + .02, z), b.At(x, ridge + .02, 0), b.At(x - e * .03, ridge + .02, 0)}, Norm(b.Dir(0, 1, q * t)), {0, 0, 0, .03, l, .03, l, 0}, kOne);
      Face(w, {b.At(x - e * .03, y - .17, z), b.At(x, y - .17, z), b.At(x, ridge - .17, 0), b.At(x - e * .03, ridge - .17, 0)}, Norm(b.Dir(0, -1, -q * t)), {0, .19, 0, .22, l, .22, l, .19}, kOne);
      Face(w, {b.At(x - e * .03, y - .17, z), b.At(x - e * .03, ridge - .17, 0), b.At(x - e * .03, ridge, 0), b.At(x - e * .03, y, z)}, b.Dir(-e, 0, 0), {0, .19, l, .19, l, .02, 0, .02}, kOne);
    }
    if (ridge - E > 1.5) { // a small window under the roof
      const Base v = Hanging(suburb::At(h, e * (hx + .03), 0), E + .62, suburb::Normal(h, e < 0 ? suburb::West : suburb::East));
      Writer q = W(p, Surface::Panes);
      Paint(q, {.8f, .8f, .8f});
      q.a = 0;
      Cell(q, v.At(0, 0, .012), v.Dir(.26, 0, 0), v.Dir(0, -.30, 0), v.z, kPaneBare, kPaneCols, kPaneRows, .98, .98);
      for (double a : {-1.0, 1.0}) Bar(w, v, a < 0 ? -.33 : .25, -.31, 0, a < 0 ? -.25 : .33, .31, .035, true, 4 | 8 | 16);
      Bar(w, v, -.36, -.38, 0, .36, -.30, .055, false, 16);
      Bar(w, v, -.36, .30, 0, .36, .38, .045, false, 16);
      Bar(w, v, -.015, -.30, 0, .015, .30, .025, true, 4 | 8 | 16);
    }
  }
  Paint(s, d.roof, .82);
  Bar(s, b, r0, ridge - .03, -.13, r1, ridge + .035, .13, false);
  if (d.dormer) { // a second gable, to the street
    const double c = h.garage ? h.garageU : -h.doorU * .8, half = 2.1, up = E + half * t, z0 = -hz - over, y = E - over * t, q = half + over, l = q * len;
    if (std::abs(c) + q < hx + .2) {
      Paint(s, d.roof);
      for (double e : {-1.0, 1.0}) {
        Tri(s, b.At(c + e * q, y + .015, z0 - .02), b.At(c, up + .015, z0 - .02), b.At(c, up + .015, -hz + half), Norm(b.Dir(e * t, 1, 0)), {z0, l, z0, 0, -hz + half, 0});
        Face(w, {b.At(c + e * q, y - .15, z0 - .021), b.At(c, up - .15, z0 - .021), b.At(c, up + .03, z0 - .021), b.At(c + e * q, y + .03, z0 - .021)}, b.Dir(0, 0, -1), {0, .18, l, .18, l, 0, 0, 0}, kOne);
        Face(w, {b.At(c + e * q, y - .15, z0 - .021), b.At(c, up - .15, z0 - .021), b.At(c, up - .10, z0 - .021), b.At(c + e * q, y - .10, z0 - .021)}, b.Dir(0, 0, 1), {0, .18, l, .18, l, .13, 0, .13}, kOne);
        Tri(w, b.At(c + e * q, y - .10, z0 - .02), b.At(c, up - .10, z0 - .02), b.At(c, up - .10, -hz + half), Norm(b.Dir(-e * t, -1, 0)), {0, 0, l, 0, l, 2});
      }
      Tri(g, b.At(c - half, E - .02, -hz - .03), b.At(c + half, E - .02, -hz - .03), b.At(c, up - .01, -hz - .03), b.Dir(0, 0, -1), {-half, -E, half, -E, 0, -up});
    }
  }
  if (h.chimney && h.differs != 2) {
    const double x = ((h.look >> 12) & 1 ? .27 : -.27) * h.w, z = hz * .28, top = ridge + .75;
    Writer k = W(p, Surface::BrickWall), c = W(p, Surface::ConcreteWall), q = W(p, Surface::Gloss);
    Paint(k, {.82f, .70f, .64f});
    Bar(k, b, x - .36, E, z - .28, x + .36, top, z + .28, false, 4 | 8);
    Paint(c, {.50f, .49f, .46f});
    Bar(c, b, x - .43, top, z - .35, x + .43, top + .09, z + .35, false, 0);
    Paint(q, {.42f, .25f, .17f});
    for (double e : {-.17, .17}) Lathe(q, b.On(x + e, top + .09, z), {{.10, 0}, {.085, .24}, {.10, .26}, {.10, .30}, {.075, .30}, {.07, .10}}, 8);
  }
  if (h.porch) {
    const bool posts = h.grown < 0;
    const double u = h.doorU, half = posts ? 1.62 : 1.0, out_ = posts ? 1.72 : .95, y0 = 2.62, y1 = posts ? 2.48 : 2.50, z = -hz, l = std::hypot(out_, y0 - y1);
    if (h.joined[suburb::Front]) return;
    Paint(s, d.roof);
    Face(s, {b.At(u - half, y1 + .06, z - out_), b.At(u + half, y1 + .06, z - out_), b.At(u + half, y0 + .06, z), b.At(u - half, y0 + .06, z)}, Norm(b.Dir(0, out_, -(y0 - y1))), {-half, l, half, l, half, 0, -half, 0}, kOne);
    Paint(w, d.trim);
    Face(w, {b.At(u - half, y1, z - out_), b.At(u + half, y1, z - out_), b.At(u + half, y0, z), b.At(u - half, y0, z)}, Norm(b.Dir(0, -out_, y0 - y1)), {-half, l, half, l, half, 0, -half, 0}, kOne);
    Bar(w, b, u - half, y1 - .07, z - out_ - .025, u + half, y1 + .075, z - out_, false, 0);
    for (double e : {-1.0, 1.0}) {
      const double x = u + e * half;
      Face(w, {b.At(x, y1 - .06, z - out_), b.At(x, y0 - .06, z), b.At(x, y0 + .07, z), b.At(x, y1 + .07, z - out_)}, b.Dir(e, 0, 0), {0, .13, l, .13, l, 0, 0, 0}, kOne);
      Face(w, {b.At(x, y1 - .06, z - out_), b.At(x, y0 - .06, z), b.At(x, y0, z), b.At(x, y1, z - out_)}, b.Dir(-e, 0, 0), {0, .13, l, .13, l, .07, 0, .07}, kOne); // what hangs under the ceiling, from inside
    }
    if (posts) Bar(w, b, u - 1.42, 2.36, z - 1.51, u + 1.42, y1 - .005, z - 1.39, false, 0);
  }
}

void Leaves(Piece& p, Rng& r, V3 at, double half, V3 from, int cell, Tint t);
/** What is on the outer walls: all of it follows from the look of the house alone, so that two like houses stay alike. */
void OnTheHouse(Piece& p, const Level& L, int index, const Dress& d) {
  const House h = Seated(L.houses[static_cast<size_t>(index)]);
  const double E = suburb::EavesOf(h);
  std::vector<const suburb::Window*> own;
  for (const suburb::Window& w : L.windows) if (w.house == index) own.push_back(&w);
  for (int f = 0; f < 4; ++f) {
    if (h.joined[f]) continue;
    Rng r(Hash(h.look, static_cast<uint32_t>(f), 351));
    const Base b = WallBase(h, f);
    const double half = (f < 2 ? h.w : h.d) / 2;
    std::vector<std::pair<double, double>> busy; // along it, near the ground
    if (f < 2) busy.push_back({Along(b, f == suburb::Front ? suburb::At(h, h.doorU, -h.d / 2) : suburb::At(h, h.backU, h.d / 2)), 1.0});
    if (f == suburb::Front && h.garage) busy.push_back({Along(b, suburb::At(h, h.garageU, -h.d / 2)), 1.6});
    if (h.grown >= 0) for (const suburb::Opening& o : L.openings) if (o.house == index) busy.push_back({Along(b, o.a), o.w / 2 + .2});
    std::vector<std::pair<double, double>> panes; // where windows are, whatever the floor
    const bool alike = h.twin >= 0 && f == suburb::Front; // a window may be what is different there: nothing else may follow from it
    for (const suburb::Window* w : own) if (std::abs(w->n.x * b.z.x + w->n.z * b.z.z - 1) < .01) panes.push_back({Along(b, w->at), w->w / 2 + .22});
    const auto Free = [&](double x, double wide, bool low) {
      if (std::abs(x) > half - wide - .12) return false;
      if (h.grown >= 0) for (double e : {-1.0, 1.0}) { const V3 in = b.At(x + e * (std::abs(wide) + .05), 0, -.08); if (L.map.FloorAt({in.x, in.z}) >= 0) return false; } // no wall here: a wing was let into it
      for (const auto& q : busy) if (std::abs(q.first - x) < q.second + wide) return false;
      if (!low && alike) return false;
      if (!low) for (const auto& q : panes) if (std::abs(q.first - x) < q.second + wide) return false;
      return true;
    };
    // water from the roof
    if (f < 2 || d.hip) for (double e : {-1.0, 1.0}) {
      const double chance = r(), x = e * (half - .20);
      if (chance > (e < 0 ? .85 : .45) || !Free(x + e * -.02, .06, true)) continue;
      Writer m = W(p, Surface::Gloss);
      Paint(m, Near(d.trim, .82));
      const double z = .085;
      Tube(m, b.At(x, E - .34, z), b.At(x, .16, z), .036, .036, 7);
      Tube(m, b.At(x, E - .34, z), b.At(x, E - .06, .40), .036, .036, 7);
      Tube(m, b.At(x, .17, z), b.At(x, .06, .20), .036, .040, 7);
      for (double y : {.7, 1.9, E - .5}) Bar(m, b, x - .05, y - .015, .03, x + .05, y + .015, z + .042, true, 16);
      busy.push_back({x, .10});
    }
    double x = 0;
    const auto Place = [&](double wide, bool low) { for (int k = 0; k < 6; ++k) { x = r.Range(-half, half); if (Free(x, wide, low)) { busy.push_back({x, wide}); return true; } } return false; };
    if (r.Chance(f < 2 ? .35 : .6) && Place(.24, false)) { // the meter
      Writer m = W(p, Surface::Gloss), g = W(p, Surface::Gloss);
      Paint(m, {.42f, .44f, .43f});
      Bar(m, b, x - .15, 1.10, .03, x + .15, 1.52, .15, true, 16);
      Paint(g, {.10f, .11f, .11f});
      Lathe(g, b.On(x, 1.36, .15).Tip(kPi / 2), {{.085, 0}, {.080, .035}, {.05, .05}, {0, .052}}, 12);
      Tube(m, b.At(x + .08, 1.10, .08), b.At(x + .08, .02, .08), .018, .018, 6);
      Tube(m, b.At(x - .07, 1.52, .08), b.At(x - .07, std::min(E - .2, 3.4), .08), .013, .013, 6);
    }
    for (int k = 0; k < 2; ++k) if (r.Chance(.55) && Place(.20, false)) Vent(p, b.On(x, .55 + 1.6 * k, .032), .26, .18, Near(d.trim, .8));
    if (r.Chance(f == suburb::Back ? .5 : .2) && Place(.34, true)) { // a hose on its hook, a tap under it
      Writer m = W(p, Surface::Gloss), c = W(p, Surface::Gloss);
      Paint(m, kBrass, .8);
      Tube(m, b.At(x, .52, .03), b.At(x, .52, .12), .012, .012, 6);
      Tube(m, b.At(x, .52, .11), b.At(x, .46, .13), .012, .012, 6);
      Paint(c, {.16f, .30f, .16f});
      const V3 mid = b.At(x + .20, .82, .085);
      V3 last{};
      for (int i = 0; i <= 26; ++i) { const double a = i * kPi / 6, q = .15 + .0016 * i; const V3 at = Add(Add(mid, b.x, q * std::cos(a)), {0, 1, 0}, q * std::sin(a)); if (i) Tube(c, last, at, .011, .011, 4); last = at; }
      Tube(c, last, b.At(x, .47, .13), .011, .011, 4);
    }
    // something climbs it
    if (!alike && r.Chance(f == suburb::Front ? .10 : .26) && Place(.7, true)) {
      const double wide = r.Range(.6, 1.15), high = std::min(E - .3, r.Range(1.7, 3.4));
      static const Tint tone[3] = {{.32f, .42f, .20f}, {.40f, .46f, .22f}, {.62f, .28f, .14f}};
      const Tint t = tone[r.Int(3)];
      for (int k = 0; k < 24; ++k) {
        const double y = (k + .5) / 24, off = r.Range(-1, 1) * wide * (.35 + .65 * std::sqrt(y)), out = r.Range(.05, .11), size = r.Range(.24, .36);
        if (std::abs(x + off) > half - .1 || !Free(x + off, -.55, false)) continue;
        Leaves(p, r, b.At(x + off, .1 + high * y, .03 + out), size, b.z, k % 5 == 4 ? kCrownSparse : kCrownFull, t);
      }
      Writer w = W(p, Surface::Timber);
      Paint(w, kBark, 1.2);
      Tube(w, b.At(x, 0, .05), b.At(x + .12, high * .5, .045), .022, .014, 5);
      Tube(w, b.At(x + .12, high * .5, .045), b.At(x - .2, high * .9, .045), .014, .006, 5);
    }
    // where the rain runs down
    for (int k = 0; k < 2; ++k) if (r.Chance(.5)) {
      const double at = r.Range(-half + .5, half - .5), wide = r.Range(.25, .5), tall = r.Range(.5, 1.0);
      if (Free(at, wide, false)) Mark(p, kStainRun, b.At(at, E - .2 - tall, .034), b.Dir(wide, 0, 0), b.Dir(0, -tall, 0), b.z, .45);
    }
  }
}

void HousePiece(Piece& p, const Level& L, int index) {
  const House h = Seated(L.houses[static_cast<size_t>(index)]);
  const Dress d = DressOf(h);
  OuterWalls(p, L, index, d);
  Roof(p, h, d);
  OnTheHouse(p, L, index, d);
  if (h.grown >= 0) return;
  const Base b = Standing(h.at.x, h.at.z, h.turn).On(h.doorU, 0, -h.d / 2 - .42);
  Writer c = W(p, Surface::Cloth); // a mat
  Paint(c, {.20f, .15f, .10f});
  Bar(c, b, -.40, 0, -.25, .40, .014, .25, false);
}

// ------------------------------------------------------------------ windows
void WindowPiece(Piece& p, const Level& L, const suburb::Window& o) {
  const House& h = L.houses[static_cast<size_t>(o.house)];
  const Dress d = DressOf(h);
  static const Tint glow[6] = {{1.0f, .72f, .38f}, {1.0f, .80f, .50f}, {1.0f, .66f, .30f}, {.96f, .88f, .66f}, {.60f, .76f, .98f}, {.78f, .92f, .60f}};
  const Base b = Hanging(o.at, o.y, o.n, o.look * .013);
  const double u = o.w / 2, v = o.h / 2;
  Writer g = W(p, Surface::Panes), w = W(p, Surface::Wood);
  const uint32_t k = static_cast<uint32_t>(o.look);
  Paint(g, o.lit ? glow[(k >> 3) % 6] : Tint{.62f, .64f, .66f});
  g.a = o.lit ? static_cast<float>(.55 + .4 * ((k >> 6) & 7) / 7.0) : 0.f;
  Cell(g, b.At(0, 0, .036), b.Dir(u, 0, 0), b.Dir(0, -v, 0), b.z, static_cast<int>(k % (o.lit ? 6 : 8)), kPaneCols, kPaneRows, .97, .97);
  Paint(w, d.trim);
  for (double e : {-1.0, 1.0}) Bar(w, b, e < 0 ? -u - .085 : u - .012, -v, 0, e < 0 ? -u + .012 : u + .085, v, .075, true, 4 | 8 | 16);
  Bar(w, b, -u - .10, v - .012, 0, u + .10, v + .10, .085, false, 16);
  Bar(w, b, -u - .12, -v - .06, 0, u + .12, -v + .012, .11, false, 16);
  Bar(w, b, -u, -.018, .030, u, .018, .062, false, 1 | 2 | 16);
  if (o.w > 1) Bar(w, b, -.012, .018, .030, .012, v - .01, .055, true, 4 | 8 | 16);
  if (d.shutters && o.w < 1.2) {
    Writer s = W(p, Surface::Siding);
    Paint(s, Near(d.door, .8));
    const bool front = std::abs(plan::Dot(o.n, P2{std::cos(h.turn), std::sin(h.turn)})) < .5;
    const P2 wall = front ? P2{std::cos(h.turn), std::sin(h.turn)} : P2{-std::sin(h.turn), std::cos(h.turn)};
    for (double e : {-1.0, 1.0}) {
      if (std::abs(plan::Dot(o.at - h.at, wall) + e * (u + .46) * (b.x.x * wall.x + b.x.z * wall.z)) > (front ? h.w : h.d) / 2) continue; // the wall ends here
      bool way = false; // or somebody goes in and out there
      for (double x : {u + .13, u + .285, u + .44}) { const V3 in = b.At(e * x, 0, -.08); way = way || L.map.FloorAt({in.x, in.z}) >= 0; }
      if (front && o.y < 2.5) { const bool back = plan::Dot(o.n, P2{-std::sin(h.turn), std::cos(h.turn)}) > 0; way = way || std::abs(plan::Dot(o.at - h.at, wall) + e * (u + .285) * (b.x.x * wall.x + b.x.z * wall.z) - (back ? h.backU : h.doorU)) < .80; }
      if (way) continue;
      Bar(s, b, e < 0 ? -u - .46 : u + .11, -v + .01, .03, e < 0 ? -u - .11 : u + .46, v - .01, .058, false, 16);
    }
  }
  // and from inside, where there is a room
  if (o.y > 2.5 || !h.open) return;
  const P2 from = o.at - o.n * .7, along = plan::Left(o.n);
  const int room = L.map.FloorAt(from);
  if (room < 0 || suburb::Outdoors(L.map.shapes[static_cast<size_t>(room)].kind)) return;
  double deep = 0;
  for (double e : {-1.0, 0.0, 1.0}) {
    const P2 q = from + along * (e * (u + .16));
    const double t = L.map.FloorAt(q) == room ? L.map.Ray(q, o.n, 1.5) : 9;
    if (e < 0) deep = t; else if (std::abs(t - deep) > 1e-4) return;
  }
  if (deep > 1.4) return;
  const Decor& c = DecorOf(L, L.map.shapes[static_cast<size_t>(room)].zone);
  const Base i = Hanging(from + o.n * deep, o.y, o.n * -1, o.look * .017);
  Paint(g, {.16f, .18f, .20f});
  g.a = 0;
  Cell(g, i.At(0, 0, .006), i.Dir(u, 0, 0), i.Dir(0, -v, 0), i.z, kPaneBare, kPaneCols, kPaneRows, .97, .97);
  Paint(w, c.trim);
  for (double e : {-1.0, 1.0}) Bar(w, i, e < 0 ? -u - .07 : u - .01, -v, -.004, e < 0 ? -u + .01 : u + .07, v, .035, true, 4 | 8 | 16);
  Bar(w, i, -u - .07, v - .01, -.004, u + .07, v + .07, .040, false, 16);
  Bar(w, i, -u - .10, -v - .05, -.004, u + .10, -v + .01, .075, false, 16);
  Bar(w, i, -u, -.016, 0, u, .016, .025, false, 1 | 2 | 16);
  if (k & 512) return;
  Writer q = W(p, Surface::Cloth); // curtains, drawn aside or not
  Paint(q, Near(c.cloth, 1.5));
  const double drawn = ((k >> 7) & 3) == 0 ? u + .02 : u * .55, top = v + .12, foot = -v - .16;
  for (double e : {-1.0, 1.0}) {
    const int folds = drawn > u ? 8 : 5;
    const double x0 = e * (u + .13);
    for (int f = 0; f < folds; ++f) {
      const double a = x0 - e * drawn * f / folds, z = x0 - e * drawn * (f + 1) / folds, za = f & 1 ? .080 : .050, zb = f & 1 ? .050 : .080, s = std::hypot(z - a, zb - za);
      const V3 n = Norm(i.Dir(-(zb - za) * (z > a ? 1 : -1), 0, std::abs(z - a)));
      const float k0 = f & 1 ? 1.f : .62f, k1 = f & 1 ? .62f : 1.f;
      Face(q, {i.At(a, foot, za), i.At(z, foot, zb), i.At(z, top, zb), i.At(a, top, za)}, n, {f * s, -foot, (f + 1) * s, -foot, (f + 1) * s, -top, f * s, -top}, {k0, k1, k1, k0});
    }
  }
  Writer m = W(p, Surface::Gloss);
  Paint(m, kBrass, .9);
  Tube(m, i.At(-u - .19, top + .02, .066), i.At(u + .19, top + .02, .066), .011, .011, 6);
}

// ------------------------------------------------------------------ what grows
/** Leaves on a sheet seen from both sides, lit as the round thing they belong to: `from` points out of it. */
void Card(Piece& p, V3 at, V3 u, V3 v, int cell, Tint t, V3 from) {
  Writer w = W(p, Surface::Crown);
  Paint(w, t);
  const V3 n = Norm(Cross(u, v));
  for (double s : {1.0, -1.0}) {
    const V3 m{n.x * s, n.y * s, n.z * s};
    Cell(w, at, u, v, m, cell, kCrownCols, kCrownRows, .98, .98);
    const double back = std::min(0.0, Dot(from, m));
    const V3 lit = Norm(Add({m.x * .5, m.y * .5, m.z * .5}, Add(from, m, -back)));
    for (size_t k = w.b.nrm.size() - 12; k < w.b.nrm.size(); k += 3) { w.b.nrm[k] = static_cast<float>(lit.x); w.b.nrm[k + 1] = static_cast<float>(lit.y); w.b.nrm[k + 2] = static_cast<float>(lit.z); }
  }
}
V3 Anywhere(Rng& r) {
  const double y = r.Range(-1, 1), a = r.Range(0, 2 * kPi), s = std::sqrt(std::max(0.0, 1 - y * y));
  return {s * std::cos(a), y, s * std::sin(a)};
}
/** A sheet about `at` that faces more or less `from`. */
void Leaves(Piece& p, Rng& r, V3 at, double half, V3 from, int cell, Tint t) {
  const V3 lean = Anywhere(r);
  const V3 n = Norm(Add(from, lean, .8));
  V3 a, b;
  Across(n, a, b, r.Range(0, 6));
  const double turn = r.Range(0, 2 * kPi), c = std::cos(turn), s = std::sin(turn), k = r.Range(.82, 1.12);
  const V3 u = Add({a.x * c, a.y * c, a.z * c}, b, s), v = Add({b.x * c, b.y * c, b.z * c}, a, -s);
  Card(p, at, {u.x * half, u.y * half, u.z * half}, {v.x * half, v.y * half, v.z * half}, cell, Near(t, k), from);
}
/** A crown is a round, a tall, a wide or a pointed thing first, and leaves second: sheets all over its skin, lumpy, fewer below. */
void TreePiece(Piece& p, const plan::Prop& o) {
  Rng r(o.look);
  static const Tint green[4] = {{.40f, .50f, .22f}, {.46f, .52f, .26f}, {.34f, .46f, .24f}, {.52f, .54f, .28f}}, autumn[3] = {{.86f, .50f, .18f}, {.78f, .62f, .24f}, {.70f, .32f, .18f}};
  const bool small = o.h < 3;
  const int kind = small ? 0 : static_cast<int>(o.look >> 4) % 12; // most are green, some have turned, few are bare
  const bool bare = kind == 11, fir = kind == 10 || kind == 9;
  const Tint t = fir ? Tint{.24f, .34f, .20f} : kind < 6 ? green[(o.look >> 9) & 3] : autumn[(o.look >> 9) % 3];
  const Base b = Standing(o.x, o.z, o.turn, Hash01(o.x, o.z, 5) * 3);
  Writer w = W(p, Surface::Timber);
  Paint(w, kBark, small ? 1.6 : 1.3);
  const double H = o.h, lx = fir ? 0 : r.Range(-.05, .05) * H, lz = fir ? 0 : r.Range(-.05, .05) * H, foot = o.w * .5;
  struct Form { double from, wide, round; }; // of its height; how far down it reaches, how wide it is, and where it is widest
  static const Form forms[4] = {{.30, .30, .50}, {.24, .20, .46}, {.38, .38, .42}, {.33, .27, .62}};
  const Form& form = forms[(o.look >> 14) & 3];
  const double low = small ? .22 : fir ? std::max(.14, 1.25 / H) : std::max(form.from, 2.0 / H), wide = (small ? .34 : fir ? .21 : form.wide) * H;
  const double tip = fir ? .985 : .97;
  const auto Skin = [&](double y) { // how far out it goes at a height, 0 to 1 from its lower edge to its top
    if (fir) return (1 - y) * (.80 + .20 * std::cos(y * 38)) + .02;
    const double k = y < form.round ? (form.round - y) / form.round : (y - form.round) / (1 - form.round);
    return std::sqrt(std::max(.0, 1 - k * k * (y < form.round ? .80 : 1)));
  };
  const V3 k0 = b.At(0, 0, 0), k1 = b.At(0, H * .06, 0), k2 = b.At(lx * .15, H * (low + .05), lz * .15), k3 = b.At(lx, H * (fir ? .96 : .74), lz);
  Tube(w, k0, k1, foot, foot * .74, 7);
  Tube(w, k1, k2, foot * .74, foot * .58, 7);
  Tube(w, k2, k3, foot * .58, foot * (fir ? .08 : .20), 6);
  const int limbs = small ? 4 : fir ? 0 : bare ? 9 : 6;
  const double from = r.Range(0, 6);
  for (int k = 0; k < limbs; ++k) {
    const double a = from + 2.4 * k, y = .16 + .66 * (k + .5) / limbs, out = Skin(y) * wide * (bare ? .95 : .72), up = low + (tip - low) * y;
    const V3 at = Add(k2, Sub(k3, k2), .02 + .75 * k / limbs), end = b.At(lx * y + out * std::cos(a), H * up, lz * y + out * std::sin(a)), mid = Add(Add(at, Sub(end, at), .5), {0, 1, 0}, .02 * H);
    Tube(w, at, mid, foot * .32, foot * .20, 5);
    Tube(w, mid, end, foot * .20, foot * .05, 5);
    if (!bare) continue;
    for (int i = 0; i < 3; ++i) { const V3 d = Anywhere(r); Tube(w, Add(mid, Sub(end, mid), .3 + .3 * i), Add(end, {d.x, std::abs(d.y) * .8, d.z}, .10 * H), foot * .09, foot * .02, 4); }
  }
  // the lumps it is made of
  const double lump = r.Range(0, 6), many = r.Range(2.4, 3.6);
  const int n = bare ? 9 : small ? 26 : fir ? 58 : 62;
  const V3 core = b.At(lx * .5, H * (low + tip) / 2, lz * .5);
  for (int i = 0; i < n; ++i) {
    // evenly over the skin, by the golden angle
    const double y = fir ? 1 - std::sqrt((i + .5) / n) : (i + .5) / n, a = 2.39996 * i + r.Range(-.3, .3), in = i % 4 == 3 ? r.Range(.35, .65) : r.Range(.80, .96), ragged = 1 + (fir ? .05 : .15) * std::sin(a * many + lump) * std::sin(y * 7 + lump);
    const double out = Skin(y) * wide * in * ragged, up = low + (tip - low) * y - (fir ? .02 : 0);
    const V3 q = b.At(lx * y + out * std::cos(a), H * up, lz * y + out * std::sin(a));
    const V3 way = fir ? Norm(b.Dir(std::cos(a), .75, std::sin(a))) : Norm(Add(Sub(q, core), {0, 1, 0}, .10 * H));
    const double size = H * (small ? .17 : fir ? .050 + .085 * (1 - y) : .125) * r.Range(.88, 1.14);
    Leaves(p, r, q, size, way, bare || i % 7 == 6 ? kCrownSparse : kCrownFull, Near(t, .72 + .36 * y));
  }
}
void BushPiece(Piece& p, V3 at, double turn, double w, double d, double h, uint32_t look) {
  Rng r(look);
  static const Tint all[4] = {{.38f, .46f, .24f}, {.32f, .42f, .22f}, {.48f, .50f, .28f}, {.42f, .40f, .24f}};
  const Tint t = all[(look >> 5) & 3];
  Base b = Standing(at.x, at.z, turn, Hash01(at.x, at.z, 6) * 3);
  b.o.y = at.y;
  Writer c = W(p, Surface::Hedge);
  Paint(c, t, .75);
  const double q = std::min(w, d);
  Lathe(c, b, {{q * .22, 0}, {q * .37, h * .24}, {q * .36, h * .55}, {q * .20, h * .80}, {0, h * .88}}, 7);
  for (int k = 0; k < 10; ++k) {
    const double a = k * 2.4 + r.Range(-.4, .4), y = r.Range(.22, .84), s = std::sqrt(std::max(.05, 1 - (y - .4) * (y - .4) * 3.2));
    const V3 way = Norm(b.Dir(std::cos(a) * s, (y - .3) * 1.4, std::sin(a) * s));
    Leaves(p, r, b.At(std::cos(a) * s * w * .36, y * h, std::sin(a) * s * d * .36), h * .30, way, k % 4 == 3 ? kCrownSparse : kCrownFull, t);
  }
}
/** Grass that stands up where no mower gets to, and leaves the wind has left. */
void Growth(Piece& p, const Level& L, int chunk) {
  Rng r(Hash(L.seed, static_cast<uint32_t>(chunk), 91));
  const double x0 = chunk % L.map.cols * plan::kChunk, z0 = chunk / L.map.cols * plan::kChunk;
  Writer w = W(p, Surface::Foliage);
  int tufts = 0, fallen = 0;
  for (int k = 0; k < 420 && (tufts < 46 || fallen < 16); ++k) {
    const double x = x0 + r() * plan::kChunk, z = z0 + r() * plan::kChunk, a = r.Range(0, kPi), size = r.Range(.8, 1.25);
    const int s = L.map.FloorAt({x, z});
    if (s < 0) continue;
    const int kind = L.map.shapes[static_cast<size_t>(s)].kind;
    if (kind == suburb::Lawn && tufts < 46) {
      const double clear = L.map.Clear({x, z}, .8);
      if (clear > .30 && k % 5) continue;
      ++tufts;
      const double shade = .7 + .4 * r();
      Paint(w, {.50f, .56f, .27f}, shade);
      for (int c = 0; c < 2; ++c) {
        const double t = a + c * kPi / 2, half = .19 * size, high = .32 * size;
        const V3 u{std::cos(t) * half, 0, std::sin(t) * half};
        for (double e : {1.0, -1.0}) {
          const V3 n{-std::sin(t) * e, 0, std::cos(t) * e};
          Cell(w, {x, high / 2 - kLawnDepth - .01, z}, u, {0, -high / 2, 0}, n, kLeafGrass, kLeafCols, kLeafRows, .98, .98);
          const V3 lit = Norm({n.x * .35, .9, n.z * .35});
          for (size_t i = w.b.nrm.size() - 12; i < w.b.nrm.size(); i += 3) { w.b.nrm[i] = static_cast<float>(lit.x); w.b.nrm[i + 1] = static_cast<float>(lit.y); w.b.nrm[i + 2] = static_cast<float>(lit.z); }
        }
      }
    } else if (suburb::Outdoors(kind) && fallen < 16 && r.Chance(.35)) {
      const double half = .34 * size, y = (kind == suburb::Lawn ? .006 - kLawnDepth : .0058) + .0009 * ((chunk % L.map.cols & 1) + 2 * (chunk / L.map.cols & 1)); // not at the height of what lies in the next chunk
      if (L.map.Clear({x, z}, .6) < half * 1.42) continue;
      ++fallen;
      static const Tint tone[3] = {{.62f, .42f, .20f}, {.54f, .32f, .16f}, {.66f, .54f, .26f}};
      Paint(w, tone[k % 3]);
      Cell(w, {x, y, z}, {std::cos(a) * half, 0, std::sin(a) * half}, {-std::sin(a) * half, 0, std::cos(a) * half}, {0, 1, 0}, kLeafFallen, kLeafCols, kLeafRows, .98, .98);
    }
  }
}

// ------------------------------------------------------------------ the ground
double Damp(P2 q) { return .5 + .32 * std::sin(q.x * .21 + 1.7 * std::sin(q.z * .13)) + .18 * std::sin(q.z * .37 + q.x * .11); }
void LawnPiece(Piece& p, const Level& L, int chunk) {
  constexpr int n = 8;
  constexpr double step = plan::kChunk / n;
  const double x0 = chunk % L.map.cols * plan::kChunk, z0 = chunk / L.map.cols * plan::kChunk;
  Writer w = W(p, Surface::Lawn);
  for (int j = 0; j < n; ++j) for (int i = 0; i < n; ++i) {
    const V3 c[4] = {{x0 + i * step, -kLawnDepth, z0 + j * step}, {x0 + (i + 1) * step, -kLawnDepth, z0 + j * step}, {x0 + (i + 1) * step, -kLawnDepth, z0 + (j + 1) * step}, {x0 + i * step, -kLawnDepth, z0 + (j + 1) * step}};
    for (const V3& q : c) {
      const double dry = .5 + .3 * std::sin(q.x * .13 + 2 * std::sin(q.z * .07)) + .2 * std::sin(q.z * .31 - q.x * .17);
      Paint(w, {static_cast<float>(.62 + .26 * dry), static_cast<float>(.68 + .12 * dry), static_cast<float>(.40 + .10 * dry)});
      w.Push(q, {0, 1, 0}, q.x, q.z);
    }
    w.Close(c[0], c[1], c[2], {0, 1, 0});
  }
}
/** What is laid on it, without a ceiling. */
void Laid(Piece& p, const Level& L, int shape) {
  const plan::Shape& s = L.map.shapes[static_cast<size_t>(shape)];
  Surface of = Surface::Paving;
  Tint t{.62f, .61f, .58f};
  double wet = .35, turn = 0;
  switch (s.kind) {
    case suburb::Road: of = Surface::Asphalt; t = {.80f, .80f, .80f}; wet = .9; break;
    case suburb::Path: t = {.74f, .69f, .60f}; break;
    case suburb::Drive: of = Surface::Asphalt; t = {1, .97f, .92f}; wet = .5; break;
    case suburb::Gap: of = Surface::Ground; t = {.52f, .50f, .44f}; wet = 1; break;
    default: break;
  }
  const P2 along = plan::Unit(s.p[1] - s.p[0]);
  if (s.kind == suburb::Path || s.kind == suburb::Pave) turn = std::atan2(along.z, along.x);
  Writer w = W(p, of);
  Paint(w, t);
  const double c = std::cos(turn), e = std::sin(turn);
  for (const Poly& q : L.map.Showing(shape)) {
    const uint32_t base = static_cast<uint32_t>(w.b.Verts());
    for (P2 v : q) { w.a = static_cast<float>(of == Surface::Ground ? 1 : wet * (.55 + .45 * Damp(v))); w.Push({v.x, 0, v.z}, {0, 1, 0}, (v.x - s.p[0].x) * c + (v.z - s.p[0].z) * e, (v.z - s.p[0].z) * c - (v.x - s.p[0].x) * e); }
    for (uint32_t k = 1; k + 1 < q.size(); ++k) if (std::abs(plan::Cross(q[k] - q[0], q[k + 1] - q[0])) > 2e-5) w.b.idx.insert(w.b.idx.end(), {base, base + k + 1, base + k}); // no slivers
  }
}
int KindAt(const Level& L, P2 q) { const int s = L.map.FloorAt(q); return s < 0 ? -1 : L.map.shapes[static_cast<size_t>(s)].kind; }
/** Kerb stones between a street and its pavement, and what is let into the street. */
void Kerbs(Piece& p, const Level& L, int chunk) {
  const double x0 = chunk % L.map.cols * plan::kChunk, z0 = chunk / L.map.cols * plan::kChunk;
  const double next = .0003 * ((chunk % L.map.cols & 1) + 2 * (chunk / L.map.cols & 1)); // where one runs into another chunk's
  Writer w = W(p, Surface::ConcreteWall), m = W(p, Surface::Metal);
  for (size_t s = 0; s < L.streets.size(); ++s) {
    const suburb::Street& t = L.streets[s];
    for (size_t k = 0; k + 1 < t.line.size(); ++k) {
      const P2 a = t.line[k], b = t.line[k + 1], mid = (a + b) * .5;
      if (mid.x < x0 || mid.z < z0 || mid.x >= x0 + plan::kChunk || mid.z >= z0 + plan::kChunk) continue;
      const P2 e = plan::Unit(b - a), n = plan::Left(e);
      const double l = plan::Length(b - a);
      for (double side : {-1.0, 1.0}) {
        constexpr double stone = .98;
        for (double at = 0; at < l - .3; at += stone) {
          const double to = std::min(l, at + stone);
          bool on = true;
          for (double q : {at + .02, (at + to) / 2, to - .02}) on = on && KindAt(L, a + e * q + n * (side * (t.w / 2 - .12))) == suburb::Road && KindAt(L, a + e * q + n * (side * (t.w / 2 + .16))) == suburb::Pave;
          if (!on) continue;
          const P2 c = a + e * ((at + to) / 2) + n * (side * (t.w / 2 + .055));
          Paint(w, {.74f, .73f, .69f}, .82 + .25 * Hash01(c.x, c.z, 31));
          Bar(w, Standing(c.x, c.z, std::atan2(e.z, e.x), Hash01(c.x, c.z, 32) * 3), -(to - at) / 2 + .006, -.01, -.065, (to - at) / 2 - .006, .024 + .0015 * std::floor(4 * Hash01(c.x, c.z, 33)) + next, .065, false);
        }
      }
      // a grating at the kerb where the water goes
      for (double side : {-1.0, 1.0}) {
        const P2 g = a + e * (l * .5) + n * (side * (t.w / 2 - .19));
        if (Hash01(g.x, g.z, 36) > .15 || KindAt(L, g) != suburb::Road || KindAt(L, g + n * (side * .34)) != suburb::Pave) continue;
        const Base q = Standing(g.x, g.z, std::atan2(e.z, e.x));
        Writer h = W(p, Surface::HoleDark);
        Face(h, {q.At(-.24, .004, -.13), q.At(.24, .004, -.13), q.At(.24, .004, .13), q.At(-.24, .004, .13)}, {0, 1, 0}, {0, 0, .48, 0, .48, .26, 0, .26}, kOne);
        Paint(m, {.16f, .16f, .155f});
        for (double z : {-.145, .145}) Bar(m, q, -.26, 0, z - .018, .26, .011, z + .018, false, 4);
        for (int i = 0; i <= 8; ++i) Bar(m, q, -.255 + .0638 * i - .011, .001, -.13, -.255 + .0638 * i + .011, .010, .13, false, 4 | 16 | 32);
        Mark(p, kStainShade, {g.x, .003, g.z}, q.Dir(.55, 0, 0), q.Dir(0, 0, .42), {0, 1, 0}, .55);
      }
      // where it has been opened and filled again
      if (Hash01(mid.x, mid.z, 37) < .16) {
        const double off = (Hash01(mid.x, mid.z, 38) - .5) * (t.w - 2.6), pl = .7 + 1.3 * Hash01(mid.x, mid.z, 39), pw = .45 + .45 * Hash01(mid.x, mid.z, 40);
        const P2 c = mid + n * off;
        bool on = true;
        for (double x : {-1.0, 1.0}) for (double z : {-1.0, 1.0}) on = on && KindAt(L, c + e * (x * pl) + n * (z * pw)) == suburb::Road;
        if (on) {
          const Base q = Standing(c.x, c.z, std::atan2(e.z, e.x));
          Writer g = W(p, Surface::Asphalt);
          Paint(g, {.46f, .46f, .47f});
          g.a = .35f;
          Face(g, {q.At(-pl, .003, -pw), q.At(pl, .003, -pw), q.At(pl, .003, pw), q.At(-pl, .003, pw)}, {0, 1, 0}, {0, 0, 2 * pl, 0, 2 * pl, 2 * pw, 0, 2 * pw}, kOne);
          g.a = 1;
          Paint(g, {.16f, .16f, .165f});
          for (double z : {-pw, pw}) Bar(g, q, -pl - .03, .001, z - .03, pl + .03, .005, z + .03, false, 1 | 2 | 4 | 16 | 32);
          for (double x : {-pl, pl}) Bar(g, q, x - .03, .001, -pw, x + .03, .005, pw, false, 1 | 2 | 4 | 16 | 32);
        }
      }
      if (Hash01(mid.x, mid.z, 34) < .16 && KindAt(L, mid) == suburb::Road && L.map.Clear(mid, .6) > .5) {
        Paint(m, {.20f, .20f, .195f});
        const Base q = Standing(mid.x, mid.z, Hash01(mid.x, mid.z, 35) * 6);
        Lathe(m, q, {{.34, 0}, {.33, .008}, {.29, .008}, {.285, .004}, {0, .005}}, 14);
        for (int i = -2; i < 3; ++i) Bar(m, q, -.20 + .02 * std::abs(i), .004, i * .09 - .014, .20 - .02 * std::abs(i), .009, i * .09 + .014, false);
      }
    }
  }
}

// ------------------------------------------------------------------ fences, sheds
void FencePiece(Piece& p, const suburb::Fence& f, int index) {
  const P2 e = plan::Unit(f.b - f.a);
  const double l = plan::Length(f.b - f.a);
  Base b = Standing(f.a.x, f.a.z, std::atan2(e.z, e.x), f.kind == Line::Hedge ? plan::Dot(f.a, e) : Hash01(f.a.x, f.a.z, 41) * 5); // hedges run on into each other
  const double fat = .0006 * f.seat; // where two meet nothing is to lie in one place
  b.o = b.At(0, fat, 0);
  Rng r(Hash(f.look, static_cast<uint32_t>(index), 42));
  const auto Posts = [&](Writer& w, double half, double high, double step) {
    half += fat;
    const int n = std::max(1, static_cast<int>(std::ceil(l / step)));
    for (int k = 0; k <= n; ++k) { const double x = std::min(l - half, std::max(half, l * k / n)); Bar(w, b, x - half, 0, -half, x + half, high, half, true); }
  };
  switch (f.kind) {
    case Line::Boards: case Line::Pickets: {
      const bool low = f.kind == Line::Pickets;
      static const Tint tone[4] = {{.62f, .52f, .40f}, {.50f, .46f, .40f}, {.70f, .56f, .38f}, {.42f, .37f, .31f}};
      const Tint t = low ? kWhite : tone[f.look & 3];
      Writer w = W(p, low ? Surface::Wood : Surface::Timber);
      Paint(w, t, .8);
      Posts(w, low ? .035 : .05, f.high + (low ? .02 : .06), low ? 2.2 : 2.4);
      for (double y : low ? std::vector<double>{.22, .70} : std::vector<double>{.35, f.high - .30}) Bar(w, b, 0, y - .04, low ? -.026 : -.045, l, y + .04, low ? -.006 : -.012, false, 0);
      const double wide = low ? .07 : .145, step = low ? .125 : .15;
      const int n = std::max(1, static_cast<int>(l / step));
      for (int k = 0; k < n; ++k) {
        const double x = l * (k + .5) / n, shade = r.Range(.82, 1.12), high = f.high + (low ? 0 : r.Range(-.035, .01)), lean = r.Chance(.04) ? r.Range(-.035, .035) : 0;
        Paint(w, t, shade);
        Bar(w, b.On(x, 0, 0).Roll(lean), -wide / 2, low ? .06 : .03, low ? -.006 : -.012, wide / 2, high, low ? .014 : .012, true, 4);
      }
      break;
    }
    case Line::Hedge: {
      static const Tint tone[4] = {{.40f, .50f, .26f}, {.36f, .46f, .24f}, {.46f, .52f, .30f}, {.38f, .44f, .26f}};
      const Tint t = tone[f.look & 3];
      Writer w = W(p, Surface::Hedge);
      Paint(w, t);
      const double half = f.thick / 2 - .04, slope = f.thick > 1 ? 0 : .04;
      // a little narrower at the top
      const V3 up = Norm({0, slope, f.high});
      for (double s : {-1.0, 1.0}) Face(w, {b.At(0, -.03, s * half), b.At(l, -.03, s * half), b.At(l, f.high, s * (half - slope)), b.At(0, f.high, s * (half - slope))}, b.Dir(0, up.y, s * up.z), {b.off, .03, b.off + l, .03, b.off + l, -f.high, b.off, -f.high}, {.55f, .55f, 1, 1});
      for (double s : {-1.0, 1.0}) { const double x = s < 0 ? 0 : l; Face(w, {b.At(x, -.03, -half), b.At(x, -.03, half), b.At(x, f.high, half - slope), b.At(x, f.high, -half + slope)}, b.Dir(s, 0, 0), {-half, .03, half, .03, half, -f.high, -half, -f.high}, {.55f, .55f, 1, 1}); }
      Face(w, {b.At(0, f.high, -half + slope), b.At(l, f.high, -half + slope), b.At(l, f.high, half - slope), b.At(0, f.high, half - slope)}, {0, 1, 0}, {0, -half, l, -half, l, half, 0, half}, kOne);
      const int n = std::max(1, static_cast<int>(l / .62));
      for (int k = 0; k < n; ++k) for (double s : {-1.0, 1.0}) {
        const double x = l * (k + .5) / n, y = f.high + r.Range(-.08, .05), size = r.Range(.34, .46);
        Card(p, b.At(x, y, s * (half - slope) * .8), b.Dir(size, 0, 0), b.Dir(0, -size * .55, s * size * .16), kCrownFringe, Near(t, .95), Norm(b.Dir(0, .8, s * .6)));
        if (f.thick > 1 || k % 2) continue;
        const double q = r.Range(.25, .8) * f.high;
        Card(p, b.At(x, q, s * (half + .02)), b.Dir(size, 0, 0), b.Dir(0, -size, -s * .05), kCrownFull, t, Norm(b.Dir(0, .3, s)));
      }
      break;
    }
    case Line::Bricks: {
      Writer w = W(p, Surface::BrickWall), c = W(p, Surface::ConcreteWall);
      Paint(w, {.84f, .74f, .68f}, .85 + .06 * (f.look & 3));
      Bar(w, b, 0, -.03, -.085, l, f.high - .07, .085, false, 4 | 8);
      Paint(c, {.58f, .57f, .53f});
      Bar(c, b, -.02, f.high - .07, -.11, l + .02, f.high, .11, false, 0);
      break;
    }
    case Line::Wire: {
      Writer w = W(p, Surface::Metal), n = W(p, Surface::Crown);
      Paint(w, kGalvanised);
      const int posts = std::max(1, static_cast<int>(std::ceil(l / 2.6)));
      for (int k = 0; k <= posts; ++k) { const double x = std::min(l - .025, std::max(.025, l * k / posts)); Tube(w, b.At(x, 0, 0), b.At(x, f.high + .03, 0), .024, .024, 6); }
      Tube(w, b.At(0, f.high - .01, 0), b.At(l, f.high - .01, 0), .016, .016, 5);
      Paint(n, {.62f, .64f, .63f});
      const int cells = std::max(1, static_cast<int>(std::lround(l / 1.5)));
      for (int k = 0; k < cells; ++k) {
        const double x0 = l * k / cells, x1 = l * (k + 1) / cells;
        for (double s : {1.0, -1.0}) Cell(n, b.At((x0 + x1) / 2, f.high / 2, 0), b.Dir((x1 - x0) / 2, 0, 0), b.Dir(0, -f.high / 2, 0), b.Dir(0, 0, s), kCrownWire, kCrownCols, kCrownRows, .97, .97);
      }
      break;
    }
  }
}
void ShedPiece(Piece& p, const suburb::Shed& s) {
  static const Tint tone[4] = {{.44f, .36f, .27f}, {.34f, .39f, .33f}, {.52f, .46f, .37f}, {.36f, .28f, .22f}};
  const Tint t = tone[s.look & 3];
  const Base b = Standing(s.at.x, s.at.z, s.turn, Hash01(s.at.x, s.at.z, 51) * 3);
  Writer w = W(p, Surface::Siding), g = W(p, Surface::Wood), r = W(p, Surface::Shingle);
  Paint(w, t);
  const double u = s.w / 2, v = s.d / 2, E = s.h - .35, ridge = s.h + .08;
  Bar(w, b, -u, -.03, -v, u, E, v, false, 4 | 8);
  for (double e : {-1.0, 1.0}) Tri(w, b.At(e * u, E, -v), b.At(e * u, E, v), b.At(e * u, ridge - .02, 0), b.Dir(e, 0, 0), {-v, -E, v, -E, 0, -ridge});
  Paint(r, {.30f, .30f, .29f});
  Paint(g, t, 1.3);
  const double k = (ridge - E) / v, o = .16, len = std::sqrt(1 + k * k);
  for (double e : {-1.0, 1.0}) {
    const double z = e * (v + o), y = E - o * k;
    Face(r, {b.At(-u - .14, y + .03, z), b.At(u + .14, y + .03, z), b.At(u + .14, ridge + .03, 0), b.At(-u - .14, ridge + .03, 0)}, Norm(b.Dir(0, 1, e * k)), {-u, (v + o) * len, u, (v + o) * len, u, 0, -u, 0}, kOne);
    Face(g, {b.At(-u - .14, y, z), b.At(u + .14, y, z), b.At(u + .14, ridge, 0), b.At(-u - .14, ridge, 0)}, Norm(b.Dir(0, -1, -e * k)), {-u, 0, u, 0, u, 1, -u, 1}, kOne);
    Bar(g, b, -u - .14, y - .02, std::min(z, z + e * .015), u + .14, y + .035, std::max(z, z + e * .015), false, e < 0 ? 32 : 16);
    for (double q : {-1.0, 1.0}) Face(g, {b.At(q * (u + .14), y - .03, z), b.At(q * (u + .14), ridge - .03, 0), b.At(q * (u + .14), ridge + .035, 0), b.At(q * (u + .14), y + .035, z)}, b.Dir(q, 0, 0), {0, .06, 1, .06, 1, 0, 0, 0}, kOne);
  }
  // its door, in the long side
  const Base d = Hanging(s.at + plan::Left(P2{std::cos(s.turn), std::sin(s.turn)}) * -v, 0, plan::Left(P2{std::cos(s.turn), std::sin(s.turn)}) * -1, .3);
  Writer q = W(p, Surface::Timber), m = W(p, Surface::Metal);
  for (int i = 0; i < 5; ++i) { Paint(q, Near(t, 1.5), .85 + .25 * Hash01(i, s.at.x, 52)); Bar(q, d, -.40 + .16 * i, .02, 0, -.40 + .16 * i + .155, 1.78, .022, true, 4 | 16); }
  Paint(q, Near(t, 1.4));
  for (double y : {.35, 1.45}) Bar(q, d, -.38, y - .05, .022, .38, y + .05, .044, false, 16);
  Paint(m, kIron, 1.6);
  Bar(m, d, .22, .93, .022, .37, .97, .050, false, 16);
  Lathe(m, d.On(.30, .905, .046).Tip(kPi / 2), {{.022, -.010}, {.022, .010}, {0, .011}}, 8);
}

// ------------------------------------------------------------------ signs, letter boxes
void SignPiece(Piece& p, const suburb::Post& o) {
  Writer m = W(p, Surface::Metal);
  Paint(m, kGalvanised, .9);
  Tube(m, {o.at.x, 0, o.at.z}, {o.at.x, 2.9, o.at.z}, .034, .034, 8);
  Disc(m, {o.at.x, 2.9, o.at.z}, {0, 1, 0}, .034, 8);
  constexpr double l = 1.24, h = l / kWayAspect, z = .040;
  for (size_t k = 0; k < o.boards.size() && k < 3; ++k) {
    const suburb::Board& s = o.boards[k];
    const Base b = Standing(o.at.x, o.at.z, s.turn).On(s.what == suburb::Shows::Street ? 0 : l / 2 - .10, 2.70 - .33 * static_cast<double>(k), 0);
    const Tint t = s.what == suburb::Shows::Street ? Tint{.16f, .30f, .22f} : Tint{.80f, .78f, .70f};
    Writer g = W(p, Surface::Gloss), w = W(p, Surface::Waysign);
    Paint(g, t, .55);
    Bar(g, b, -l / 2, -h / 2, -z, l / 2, h / 2, z, false, 16 | 32);
    Paint(w, {1, 1, 1});
    w.a = .16f; // they throw back what light there is
    const int cell = s.what == suburb::Shows::Twins ? kWayTwins : s.what == suburb::Shows::Swings ? kWaySwings : s.name % suburb::kNames;
    // the arrow points along the board's own turn, seen from either side
    const bool arrow = s.what != suburb::Shows::Street;
    Cell(w, b.At(0, 0, z), b.Dir(l / 2, 0, 0), b.Dir(0, -h / 2, 0), b.z, cell, kWayCols, kWayRows, .99, .98);
    Cell(w, b.At(0, 0, -z), b.Dir(arrow ? l / 2 : -l / 2, 0, 0), b.Dir(0, -h / 2, 0), b.Dir(0, 0, -1), cell, kWayCols, kWayRows, .99, .98);
  }
}
/** Its frame: z towards the street, x to the right of whoever stands before it; the middle of the box at the origin. */
Base BoxBase(const suburb::Letterbox& o) {
  const P2 e{std::cos(o.turn), std::sin(o.turn)};
  return Hanging(o.at, suburb::kBoxHigh, plan::Left(e) * -1, Hash01(o.at.x, o.at.z, 61));
}
void BoxPiece(Piece& p, const Level& L, int index) {
  const suburb::Letterbox& o = L.boxes[static_cast<size_t>(index)];
  const House& h = L.houses[static_cast<size_t>(o.house)];
  static const Tint tone[4] = {{.50f, .51f, .50f}, {.075f, .08f, .085f}, {.66f, .65f, .60f}, {.16f, .22f, .20f}};
  const Tint t = tone[(h.look >> 13) & 3];
  const Base b = BoxBase(o);
  Writer w = W(p, Surface::Timber), g = W(p, Surface::Gloss);
  Paint(w, {.60f, .54f, .46f});
  Bar(w, b, -.045, -suburb::kBoxHigh - .03, -.045, .045, -.13, .045, true, 4);
  Bar(w, b, -.075, -.13, -.20, .075, -.11, .20, false, 0);
  Paint(g, t);
  // a box with a round lid, its door to the street
  constexpr double u = .095, y0 = -.11, y1 = .03, z0 = -.225, z1 = .225;
  Bar(g, b, -u, y0, z0, u, y1, z1, false, 8);
  constexpr int n = 8;
  for (int k = 0; k < n; ++k) {
    const double a = kPi * k / n, c = kPi * (k + 1) / n;
    const V3 na = b.Dir(std::cos(a), std::sin(a), 0), nc = b.Dir(std::cos(c), std::sin(c), 0), mid = Norm(Add(na, nc));
    const V3 q[4] = {b.At(u * std::cos(a), y1 + u * std::sin(a), z0), b.At(u * std::cos(c), y1 + u * std::sin(c), z0), b.At(u * std::cos(c), y1 + u * std::sin(c), z1), b.At(u * std::cos(a), y1 + u * std::sin(a), z1)};
    const V3 m[4] = {na, nc, nc, na};
    for (int i = 0; i < 4; ++i) g.Push(q[i], m[i], i == 1 || i == 2 ? c * u : a * u, i > 1 ? z1 : z0);
    g.Close(q[0], q[1], q[2], mid);
    for (double z : {z0, z1}) Tri(g, b.At(0, y1, z), b.At(u * std::cos(a), y1 + u * std::sin(a), z), b.At(u * std::cos(c), y1 + u * std::sin(c), z), b.Dir(0, 0, z < 0 ? -1 : 1), {0, 0, u * std::cos(a), u * std::sin(a), u * std::cos(c), u * std::sin(c)});
  }
  Paint(g, t, 1.25);
  Bar(g, b, -.018, y1 + .045, z1, .018, y1 + .070, z1 + .022, false, 16); // to pull it open
  if (h.number > 0) for (double s : {-1.0, 1.0}) {
    Base q = b.On(s * (u + .0015), -.035, 0);
    q.x = b.Dir(0, 0, -s);
    q.z = b.Dir(s, 0, 0);
    PlateNumber(p, q, h.number, .11);
  }
  PlateNumber(p, b.On(0, -.030, z1 + .0015), h.number, .075);
  Lathe(g, b.On(u, y1 - .02, .08).Roll(-kPi / 2), {{.016, 0}, {.016, .006}, {0, .008}}, 8); // where the flag turns
}

// ------------------------------------------------------------------ inside
struct Finish { WallLook wall; Coat under, over; double turn = 0; };
Finish FinishOf(const Level& L, int shape) {
  const plan::Shape& s = L.map.shapes[static_cast<size_t>(shape)];
  const bool fold = s.kind == suburb::Folded;
  const Decor& d = DecorOf(L, fold ? -1 : s.zone);
  Finish f;
  f.over = {Surface::Plaster, {.80f, .77f, .70f}};
  f.turn = fold || s.zone < 0 ? 0 : L.zones[static_cast<size_t>(s.zone)].turn;
  WallLook& w = f.wall;
  w.trim = d.trim;
  w.top = {.80f, .77f, .70f};
  w.skirt = .11;
  w.mid = w.low = Surface::Plaster;
  w.midT = w.lowT = Near(d.paper, .95);
  switch (s.kind) {
    case suburb::Living:
      w.mid = w.low = Surface::BellPaper;
      w.cornice = .07;
      f.under = {Surface::WovenCarpet, d.carpet};
      break;
    case suburb::Hall:
      w.low = Surface::Panelling;
      w.lowT = d.trim;
      w.band = kPanelHigh;
      w.rail = .035;
      f.under = {Surface::Parquet, Near(d.wood, 1.7)};
      break;
    case suburb::Bedroom:
      w.mid = w.low = Surface::BellPaper;
      w.midT = w.lowT = {d.paper.r * .96f, d.paper.g, d.paper.b * 1.02f};
      f.under = {Surface::WovenCarpet, Near(d.carpet, .88)};
      break;
    case suburb::Kitchen:
      w.low = Surface::Tile;
      w.lowT = {.86f, .84f, .74f};
      w.band = 1.2;
      w.rail = .025;
      f.under = {Surface::FloorTile, {.86f, .80f, .66f}};
      break;
    case suburb::Bath:
      w.low = Surface::Tile;
      w.lowT = {.72f, .80f, .76f};
      w.band = 1.6;
      w.rail = .02;
      w.skirt = 0;
      f.under = {Surface::Tile, {.60f, .68f, .66f}};
      break;
    case suburb::Store:
      f.under = {Surface::Parquet, Near(d.wood, 1.2)};
      break;
    case suburb::Odd: // the outside, inside
      w.mid = w.low = Surface::Siding;
      f.under = {Surface::WovenCarpet, {.50f, .62f, .34f}};
      break;
    case suburb::Passage: case suburb::Folded: { // where the houses met: their outer walls on both sides, and the path between them
      static const Tint paint[4] = {{.80f, .77f, .66f}, {.55f, .60f, .49f}, {.62f, .53f, .42f}, {.68f, .52f, .47f}};
      w.mid = w.low = Surface::Siding;
      w.midT = w.lowT = paint[fold ? 0 : L.zones[static_cast<size_t>(s.zone)].look & 3];
      w.trim = kWhite;
      w.cornice = .06;
      f.under = {Surface::Paving, {.62f, .61f, .58f}, .1f};
      break;
    }
    case suburb::WayOut: // it smells of chlorine
      w.mid = w.low = Surface::Tile;
      w.midT = w.lowT = {.84f, .87f, .84f};
      w.skirt = 0;
      f.under = {Surface::Tile, {.74f, .80f, .78f}};
      f.over = {Surface::Tile, {.80f, .83f, .80f}};
      break;
    default: { // doorways; those to the street are lined alike everywhere
      bool street = false;
      for (size_t k = 0; k < s.p.size(); ++k) { const P2 a = s.p[k], c = s.p[(k + 1) % s.p.size()], n = plan::Unit(plan::Left(c - a)); for (double e : {-.12, .12}) { const int q = L.map.FloorAt((a + c) * .5 + n * e); street = street || (q >= 0 && suburb::Outdoors(L.map.shapes[static_cast<size_t>(q)].kind)); } }
      const Tint lining = street ? Tint{.70f, .67f, .59f} : d.trim;
      f.under = {Surface::Wood, street ? Tint{.36f, .30f, .24f} : d.wood};
      w.midT = w.lowT = lining;
      w.mid = w.low = Surface::Wood;
      w.upright = true;
      w.skirt = 0;
      f.over = {Surface::Wood, lining};
      break;
    }
  }
  return f;
}
void Casing(Piece& p, const Level& L, const suburb::Opening& o) {
  if (suburb::Outdoors(o.from) && suburb::Outdoors(o.to)) return;
  for (int k = 0; k < 2; ++k) {
    const P2 at = k ? o.b : o.a, n = k ? o.n : o.n * -1;
    const int room = L.map.FloorAt(at + n * .1);
    if (room < 0) continue;
    const plan::Shape& r = L.map.shapes[static_cast<size_t>(room)];
    if (r.kind == suburb::Folded || r.kind == suburb::WayOut || r.kind == suburb::Doorway) continue;
    const bool out = suburb::Outdoors(r.kind);
    if (out && o.house < 0) continue;
    Around(p, Hanging(at, 0, n, Hash01(at.x, at.z, 71) * 3), o.w, o.h, out ? DressOf(L.houses[static_cast<size_t>(o.house)]).trim : DecorOf(L, r.zone).trim, out ? .077 : .030, out ? .10 : .075);
  }
}
void LampPiece(ChunkBuild& out, const Level& L, int index) {
  const plan::Lamp& l = L.map.lamps[static_cast<size_t>(index)];
  Base b = Standing(l.x, l.z, l.turn);
  b.o.y = l.y;
  Writer m = W(out.main, Surface::Gloss), g = W(out.main, l.warm ? Surface::ShadeGlass : Surface::TubeLens);
  LensRef ref;
  ref.fixture = index;
  ref.first = static_cast<uint32_t>(g.b.Verts());
  Paint(m, kBrass, .8);
  if (l.zone == 1) { // under the head of a street lamp
    Bar(g, b, -.085, -.030, -.20, .085, .030, .20, false, 8);
  } else if (l.zone == 2) { // by a front door
    Lathe(g, b, {{.035, -.075}, {.070, -.055}, {.085, .055}, {.070, .075}}, 10);
    ref.count = static_cast<uint32_t>(g.b.Verts()) - ref.first;
    Paint(m, kIron, 1.4);
    Lathe(m, b, {{.095, .070}, {.095, .085}, {.020, .125}}, 10);
    Disc(m, b.At(0, -.075, 0), {0, -1, 0}, .036, 10);
    Tube(m, b.At(0, .11, 0), b.At(0, .20, 0), .010, .010, 5);
    bool porch = false;
    for (const House& h : L.houses) porch = porch || (h.porch && plan::Length(suburb::At(h, h.doorU, -h.d / 2 - .75) - P2{l.x, l.z}) < .3);
    if (!porch) Tube(m, b.At(0, .19, 0), b.At(0, .19, .75), .012, .012, 5); // on an arm out of the wall
  } else if (!l.warm) { // a tube in its batten
    const double top = L.map.HeightAt({l.x, l.z}) - l.y;
    Tube(g, b.At(-.55, 0, 0), b.At(.55, 0, 0), .016, .016, 7);
    ref.count = static_cast<uint32_t>(g.b.Verts()) - ref.first;
    Paint(m, {.78f, .78f, .74f});
    Bar(m, b, -.62, .032, -.045, .62, top, .045, false, 8);
    for (double e : {-1.0, 1.0}) Bar(m, b, std::min(e * .55, e * .59), -.026, -.022, std::max(e * .55, e * .59), .032, .022, false, 8);
  } else { // a bowl close under the ceiling
    const double top = L.map.HeightAt({l.x, l.z}) - l.y;
    Lathe(g, b, {{0, -.055}, {.09, -.050}, {.155, -.020}, {.175, .035}, {.175, .055}}, 14);
    ref.count = static_cast<uint32_t>(g.b.Verts()) - ref.first;
    Lathe(m, b, {{.190, .045}, {.190, .075}, {.08, top}}, 14);
  }
  if (ref.count == 0) ref.count = static_cast<uint32_t>(g.b.Verts()) - ref.first;
  (l.warm ? out.warm : out.cold).push_back(ref);
}

// ------------------------------------------------------------------ things
struct Maker : Household {
  const Level& L;
  Maker(Piece& piece, const plan::Prop& prop, const Level& level, const Decor& d) : Household(piece, prop, d.wood, d.cloth), L(level) {}

  void LampPost() {
    const bool warm = o.look & 2;
    Writer m = Of(Surface::Metal, warm ? Tint{.30f, .32f, .31f} : kGalvanised, 1);
    Tube(m, b.At(0, 0, 0), b.At(0, .75, 0), .095, .085, 8);
    Tube(m, b.At(0, .75, 0), b.At(0, 4.86, 0), .068, .046, 8);
    const V3 way[4] = {b.At(0, 4.86, 0), b.At(0, 5.06, .12), b.At(0, 5.12, .40), b.At(0, 5.06, .86)};
    for (int k = 0; k < 3; ++k) { Tube(m, way[k], way[k + 1], .040, .036, 7); if (k) Ball(m, way[k], .041, 7, 4); }
    Ball(m, way[0], .046, 8, 4);
    Paint(m, warm ? Tint{.26f, .28f, .27f} : kGalvanised, .9);
    Soft(m, b, -.12, 4.93, .80, .12, 5.10, 1.46, .035);
    Bar(m, b, -.12, 4.915, .80, .12, 4.932, 1.46, false, 8);
    if (o.look & 1) return;
    Writer g = Of(Surface::Gloss, {.30f, .31f, .29f}); // it has gone out
    Bar(g, b, -.085, 4.87, .95, .085, 4.93, 1.35, false, 8);
  }
  void PolePiece() {
    Writer w = Of(Surface::Timber, {.30f, .25f, .20f}, r.Range(.9, 1.15)), m = Of(Surface::Metal, kGalvanised, .8), c = Of(Surface::Gloss, {.52f, .46f, .38f});
    Tube(w, b.At(0, 0, 0), b.At(0, 3.8, 0), .135, .118, 9);
    Tube(w, b.At(0, 3.8, 0), b.At(0, o.h, 0), .118, .098, 9);
    Disc(w, b.At(0, o.h, 0), {0, 1, 0}, .098, 9);
    Bar(w, b, .09, o.h - .54, -.95, .19, o.h - .42, .95, false, 0); // along the way over which the wires do not go
    for (double e : {-1.0, 1.0}) Tube(m, b.At(.14, o.h - .50, e * .62), b.At(.09, o.h - 1.05, 0), .012, .012, 5);
    for (double z : {-.72, .72}) Lathe(c, b.On(.14, o.h - .42, z), {{.012, 0}, {.012, .03}, {.036, .04}, {.040, .07}, {.022, .08}, {.036, .09}, {.032, .125}, {0, .135}}, 8);
    Lathe(c, b.On(0, o.h, 0), {{.012, 0}, {.012, .03}, {.036, .04}, {.040, .07}, {.022, .08}, {.036, .09}, {.032, .125}, {0, .135}}, 8);
    const uint32_t k = o.look & 4095;
    if (k % 4 == 1) { // a transformer
      Paint(m, {.40f, .43f, .42f});
      const Base q = b.On(-.36, 5.35, 0);
      Lathe(m, q, {{0, 0}, {.20, 0}, {.21, .03}, {.21, .74}, {.225, .76}, {.21, .80}, {0, .84}}, 12);
      for (double y : {.18, .60}) Bar(m, b, -.22, 5.35 + y - .03, -.05, -.10, 5.35 + y + .03, .05, false, 0);
      for (double z : {-.09, .09}) Lathe(c, q.On(0, .83, z), {{.02, 0}, {.034, .05}, {.020, .07}, {.032, .11}, {.012, .16}, {0, .17}}, 7);
    }
    Paint(m, {.62f, .60f, .54f});
    Bar(m, b, -.055, 1.70, -.140, .055, 1.84, -.124, true, 0); // its number, long worn off
    for (int i = 0; i < 7; ++i) Tube(m, b.At(0, 2.6 + .34 * i, i & 1 ? .11 : -.11), b.At(0, 2.6 + .34 * i, i & 1 ? .24 : -.24), .009, .009, 5);
  }
  void CarLeft() {
    Car c;
    const uint32_t k = (o.look >> 3) % 20;
    c.kind = k < 8 ? CarKind::Hatchback : k < 14 ? CarKind::Saloon : k < 18 ? CarKind::Estate : CarKind::Covered;
    c.look = o.look >> 8;
    Piece raw;
    CarPiece(raw, c);
    const bays::CarSize s = bays::SizeOf(c.kind);
    const double a = -bays::CarTurn(c), ca = std::cos(a), sa = std::sin(a), sx = std::min(1.0, (o.w - .02) / s.length), sz = std::min(1.0, (o.d - .02) / s.width);
    for (int i = 0; i < kSurfaces; ++i) {
      Buffer& from = raw.surf[static_cast<size_t>(i)];
      if (from.Empty()) continue;
      Buffer& to = p.surf[static_cast<size_t>(i)];
      const uint32_t first = static_cast<uint32_t>(to.Verts());
      for (size_t v_ = 0; v_ < from.Verts(); ++v_) {
        const double x = from.pos[v_ * 3], z = from.pos[v_ * 3 + 2], nx = from.nrm[v_ * 3], nz = from.nrm[v_ * 3 + 2];
        const V3 at = b.At((x * ca - z * sa) * sx, from.pos[v_ * 3 + 1], (x * sa + z * ca) * sz), n = Norm(b.Dir((nx * ca - nz * sa) / sx, from.nrm[v_ * 3 + 1], (nx * sa + nz * ca) / sz));
        for (double q : {at.x, at.y, at.z}) to.pos.push_back(static_cast<float>(q));
        for (double q : {n.x, n.y, n.z}) to.nrm.push_back(static_cast<float>(q));
      }
      to.uv0.insert(to.uv0.end(), from.uv0.begin(), from.uv0.end());
      to.uv1.insert(to.uv1.end(), from.uv1.begin(), from.uv1.end());
      to.col.insert(to.col.end(), from.col.begin(), from.col.end());
      for (uint32_t q : from.idx) to.idx.push_back(q + first);
    }
  }
  void BinPiece() {
    static const Tint tone[3] = {{.10f, .16f, .12f}, {.09f, .10f, .12f}, {.26f, .16f, .08f}};
    Writer w = Of(Surface::CarTrim, tone[o.look % 3], 1);
    const Base q = b;
    const double top = o.h - .08;
    // narrower at the foot
    const auto Ring4 = [&](double y, double k) { return std::vector<V3>{q.At(-u * k, y, -v * k), q.At(u * k, y, -v * k), q.At(u * k, y, v * k), q.At(-u * k, y, v * k)}; };
    const std::vector<V3> lo = Ring4(.07, .78), hi = Ring4(top, .96);
    const V3 n[4] = {b.Dir(0, 0, -1), b.Dir(1, 0, 0), b.Dir(0, 0, 1), b.Dir(-1, 0, 0)};
    for (int k = 0; k < 4; ++k) { const int j = (k + 1) & 3; Face(w, {lo[static_cast<size_t>(k)], lo[static_cast<size_t>(j)], hi[static_cast<size_t>(j)], hi[static_cast<size_t>(k)]}, Norm(Add(n[k], {0, -.08, 0})), {0, 1, .5, 1, .55, 0, 0, 0}, kOne); }
    Bar(w, q, -u, top, -v, u, top + .03, v, false, 0);
    Soft(w, q, -u * .97, top + .03, -v * .98, u * .97, o.h, v * .9, .03);
    for (double x : {-1.0, 1.0}) Lathe(w, q.On(x * (u - .06), .10, v - .10).Roll(-x * kPi / 2), {{.10, -.02}, {.10, .03}, {.05, .035}, {0, .03}}, 12);
    Tube(w, q.At(-u + .06, top - .02, v), q.At(u - .06, top - .02, v), .016, .016, 6);
  }
  void SwingPiece() {
    Writer m = Of(Surface::Metal, {.44f, .17f, .12f}, 1), s = Of(Surface::CarTrim, {.05f, .05f, .05f});
    const double top = o.h - .04;
    for (double x : {-1.0, 1.0}) for (double z : {-1.0, 1.0}) Tube(m, b.At(x * (u - .03), 0, z * (v - .03)), b.At(x * (u - .12), top, 0), .026, .024, 7);
    Tube(m, b.At(-u + .08, top, 0), b.At(u - .08, top, 0), .028, .028, 8);
    Paint(m, kGalvanised, .8);
    for (double x : {-.55, .55}) {
      const Base q = b.On(x, top, 0).Tip(r.Chance(.3) ? .14 : 0); // as if someone had just got off
      for (double e : {-.20, .20}) Tube(m, q.At(e, 0, 0), q.At(e, -1.56, 0), .006, .006, 4);
      Bar(s, q, -.22, -1.60, -.08, .22, -1.56, .08, false, 0);
    }
  }
  void WashingPiece() {
    Writer m = Of(Surface::Metal, kGalvanised, .9), c = Of(Surface::Cloth, kLinen);
    for (double x : {-1.0, 1.0}) { Tube(m, b.At(x * (u - .03), 0, 0), b.At(x * (u - .03), o.h, 0), .022, .022, 7); Tube(m, b.At(x * (u - .03), o.h - .03, -v + .02), b.At(x * (u - .03), o.h - .03, v - .02), .014, .014, 6); }
    for (double z : {-v + .03, v - .03}) Tube(m, b.At(-u + .03, o.h - .025, z), b.At(u - .03, o.h - .025, z), .003, .003, 3);
    static const Tint tone[4] = {{.90f, .88f, .82f}, {.62f, .68f, .74f}, {.80f, .66f, .58f}, {.86f, .86f, .84f}};
    double x = -u + .18;
    while (x < u - .5) {
      const double wide = r.Range(.45, .95), drop = r.Range(.75, 1.25), z = r.Chance(.5) ? -v + .03 : v - .03, to = std::min(u - .1, x + wide);
      Paint(c, tone[r.Int(4)], .9);
      const double y0 = o.h - .03, y1 = y0 - drop, lean = r.Range(-.03, .03);
      Sheet(c, {b.At(x, y0, z), b.At(to, y0, z), b.At(to - .02, y1, z + lean), b.At(x + .02, y1, z + lean)});
      x = to + r.Range(.06, .3);
    }
  }
  void StatuePiece() { // a house, as someone keeps one in the garden
    Writer s = Of(Surface::ConcreteWall, kStone), g = Of(Surface::Gloss, {.045f, .045f, .040f});
    Soft(s, b, -u, 0, -v, u, .10, v, .015);
    Soft(s, b, -u * .72, .10, -v * .72, u * .72, .66, v * .72, .02);
    Soft(s, b, -u * .92, .66, -v * .92, u * .92, .74, v * .92, .015);
    const double hu = u * .74, hv = v * .56, y0 = .74, y1 = .92, ry = o.h;
    Bar(s, b, -hu, y0, -hv, hu, y1, hv, false, 4 | 8);
    for (double e : {-1.0, 1.0}) {
      Tri(s, b.At(e * hu, y1, -hv), b.At(e * hu, y1, hv), b.At(e * hu, ry - .02, 0), b.Dir(e, 0, 0), {-hv, -y1, hv, -y1, 0, -ry});
      const double slope = (ry - y1) / hv, z = e * (hv + .03), y = y1 - .03 * slope;
      Paint(s, kStone, .72);
      Face(s, {b.At(-hu - .03, y, z), b.At(hu + .03, y, z), b.At(hu + .03, ry, 0), b.At(-hu - .03, ry, 0)}, Norm(b.Dir(0, 1, e * slope)), {0, .2, .4, .2, .4, 0, 0, 0}, kOne);
      Face(s, {b.At(-hu - .03, y - .012, z), b.At(hu + .03, y - .012, z), b.At(hu + .03, ry - .012, 0), b.At(-hu - .03, ry - .012, 0)}, Norm(b.Dir(0, -1, -e * slope)), {0, .2, .4, .2, .4, 0, 0, 0}, kOne);
      Paint(s, kStone);
    }
    for (double x : {-.09, .09}) Bar(g, b, x - .022, y0 + .07, -hv - .003, x + .022, y0 + .13, -hv, false, 32);
    Bar(g, b, -.022, y0 + .002, -hv - .003, .022, y0 + .11, -hv, false, 32);
  }
  void GrillPiece() {
    Writer g = Of(Surface::Gloss, kBlack, 1.5), m = Of(Surface::Metal, kGalvanised);
    for (int k = 0; k < 3; ++k) { const double a = k * 2 * kPi / 3 + .4; Tube(m, b.At(u * .86 * std::cos(a), 0, v * .86 * std::sin(a)), b.At(.12 * std::cos(a), .56, .12 * std::sin(a)), .012, .012, 5); }
    Lathe(g, b, {{0, .48}, {.16, .51}, {.255, .60}, {.285, .72}, {.285, .735}, {.25, .83}, {.14, .905}, {0, .925}}, 16);
    Tube(g, b.At(0, .91, 0), b.At(0, o.h, 0), .012, .020, 6);
  }
  void GardenTablePiece() {
    Writer g = Of(Surface::Gloss, kPlastic, .95);
    Lathe(g, b, {{.24, 0}, {.22, .03}, {.045, .07}, {.035, o.h - .05}, {.20, o.h - .025}, {u, o.h - .022}, {u, o.h}, {0, o.h + .001}}, 18);
  }
  void GardenChairPiece() {
    Writer g = Of(Surface::Gloss, kPlastic);
    for (double x : {-1.0, 1.0}) for (double z : {-1.0, 1.0}) Tube(g, b.At(x * (u - .02), 0, z * (v - .02)), b.At(x * (u - .07), .42, z * (v - .07)), .016, .020, 5);
    Soft(g, b, -u + .03, .40, -v + .02, u - .03, .435, v - .04, .012);
    const Base q = b.On(0, .42, v - .07).Tip(.12);
    for (int k = -2; k < 3; ++k) Bar(g, q, k * .075 - .024, .03, -.008, k * .075 + .024, .40, .008, true, 0);
    Bar(g, q, -.20, .38, -.012, .20, .425, .012, false, 0);
    for (double x : {-1.0, 1.0}) { Bar(g, b, x * (u - .035) - .022, .60, -v + .06, x * (u - .035) + .022, .622, v - .06, false, 0); Tube(g, b.At(x * (u - .035), .40, -v + .09), b.At(x * (u - .035), .61, -v + .09), .014, .014, 5); }
  }
  void RailPiece() {
    Writer w = Of(Surface::Wood, kWhite);
    Bar(w, b, -u, o.h - .05, -v, u, o.h, v, false, 0);
    Bar(w, b, -u, .10, -.022, u, .15, .022, false, 0);
    const int n = static_cast<int>(o.w / .13);
    for (int k = 0; k < n; ++k) { const double x = -u + o.w * (k + .5) / n; Bar(w, b, x - .015, .15, -.015, x + .015, o.h - .05, .015, true, 4 | 8); }
  }

  // ---- inside
  void TvPiece() {
    Writer w = Of(Surface::Wood, wood, .9), k = Of(Surface::Gloss, {.05f, .048f, .045f});
    Bar(w, b, -u, .10, -v, u, .46, v, false, 0);
    for (double x : {-1.0, 1.0}) for (double z : {-1.0, 1.0}) Leg(w, x * (u - .06), z * (v - .06), .11, .012, .02);
    const double sx = std::min(u - .08, .42);
    Soft(k, b, -sx, .46, -v + .03, sx, o.h, v - .05, .03);
    const Base f = Fore(0, 0, -v + .03);
    const double cx = -.06, half = sx - .11, y0 = .54, y1 = o.h - .07;
    const bool on = Hash01(o.x, o.z, 81) < .34;
    if (on) { Writer g = Of(Surface::KeyGlow, {.42f, .52f, .66f}); Cell(g, f.At(cx, (y0 + y1) / 2, .004), f.Dir(half, 0, 0), f.Dir(0, -(y1 - y0) / 2, 0), f.z, kMarkSolid, kMarkCols, kMarkRows, .3, .3); }
    else { Writer g = Of(Surface::Gloss, {.10f, .115f, .11f}); Bar(g, f, cx - half, y0, 0, cx + half, y1, .004, false, 1 | 2 | 4 | 8 | 16); }
    Writer t = Of(Surface::Gloss, {.40f, .38f, .34f});
    for (int i = 0; i < 2; ++i) Lathe(t, f.On(sx - .045, o.h - .12 - .09 * i, 0).Tip(kPi / 2), {{.022, 0}, {.020, .018}, {0, .020}}, 8);
    if (o.h > 1) for (double e : {-1.0, 1.0}) Tube(t, b.At(e * .02, o.h - .01, .02), b.At(e * .17, o.h + .28, .03), .003, .002, 4);
  }
  void TableLow() {
    Writer w = Of(Surface::Wood, wood);
    const double in = .05;
    Bar(w, b, -u, o.h - .032, -v, u, o.h, v, false, 0);
    Paint(w, wood, .88);
    Bar(w, b, -u + in, o.h - .10, -v + in, u - in, o.h - .032, v - in, false);
    for (double x : {-1.0, 1.0}) for (double z : {-1.0, 1.0}) Leg(w, x * (u - in - .01), z * (v - in - .01), o.h - .05, .016, .026);
    if (o.h > .6) return;
    Writer c = Of(Surface::Plaster, {.86f, .82f, .72f}), g = Of(Surface::Gloss, kChina);
    Bar(c, b.On(-.22, o.h, .05).Turned(.3), -.105, 0, -.14, .105, .012, .14, false);
    Lathe(g, b.On(.24, o.h, -.06), {{.030, 0}, {.040, .02}, {.042, .085}, {.036, .085}, {.034, .02}, {0, .018}}, 10);
  }
  void ShelfPiece() {
    Writer w = Of(Surface::Wood, wood, .92);
    if (o.h < .7) { Nightstand(); return; }
    if (o.h < 1.2) { // a chest by the door
      Bar(w, b, -u + .01, .08, -v + .01, u - .01, o.h - .03, v, true, 0);
      Paint(w, wood, 1.08);
      Bar(w, b, -u, o.h - .03, -v, u, o.h, v, false, 0);
      for (double x : {-1.0, 1.0}) for (double z : {-1.0, 1.0}) Leg(w, x * (u - .04), z * (v - .04), .09, .014, .022);
      v -= .01;
      Drawers(w, -u + .01, u - .01, .10, o.h - .035, 3);
      v += .01;
      Writer g = Of(Surface::Gloss, kChina);
      Lathe(g, b.On(u * .4, o.h, 0), {{.05, 0}, {.075, .05}, {.06, .12}, {.03, .17}, {.036, .19}, {.028, .185}, {.02, .12}}, 10);
      return;
    }
    for (double x : {-1.0, 1.0}) Bar(w, b, x < 0 ? -u : u - .022, 0, -v, x < 0 ? -u + .022 : u, o.h, v, true);
    Bar(w, b, -u + .022, .02, v - .012, u - .022, o.h, v, true, 1 | 2);
    const int n = 5;
    for (int k = 0; k <= n; ++k) { const double y = .06 + (o.h - .085) * k / n; Bar(w, b, -u + .022, y, -v + .004, u - .022, y + .022, v - .012, false, 1 | 2); }
    for (int k = 0; k < n; ++k) {
      const double y = .082 + (o.h - .085) * k / n, x0 = -u + .03, wide = 2 * u - .06, part = r.Range(.45, 1.0);
      if (r.Chance(.2)) continue;
      const double high = (o.h - .085) / n - .022;
      BookRow(p, Fore(0, y, -v + .03), -x0 - wide * part, -x0, high, 2 * v - .05, .92, r, {.94f, .90f, .84f});
    }
  }
  void CookerPiece() {
    Writer g = Of(Surface::Gloss, {.80f, .79f, .74f}), k = Of(Surface::Gloss, kBlack);
    Bar(g, b, -u + .005, .06, -v + .02, u - .005, o.h - .03, v, false, 0);
    Bar(k, b, -u + .03, 0, -v + .06, u - .03, .06, v - .02, false);
    Bar(g, b, -u, o.h - .03, -v, u, o.h, v, false, 0);
    Bar(g, b, -u, o.h, v - .05, u, o.h + .14, v, false);
    for (double x : {-.14, .14}) for (double z : {-.15, .11}) Lathe(k, b.On(x, o.h, z), {{x < 0 ? .095 : .075, 0}, {x < 0 ? .090 : .070, .010}, {0, .011}}, 12);
    const Base f = Fore(0, 0, -v + .02);
    Bar(k, f, -u + .09, .30, 0, u - .09, .58, .006, false, 16);
    Writer m = Of(Surface::Gloss, {.55f, .55f, .53f});
    Tube(m, f.At(-u + .07, .66, .035), f.At(u - .07, .66, .035), .009, .009, 6);
    for (int i = 0; i < 5; ++i) Lathe(k, f.On(-.20 + .10 * i, .78, 0).Tip(kPi / 2), {{.020, 0}, {.017, .022}, {0, .023}}, 8);
  }
  void FridgePiece() {
    static const Tint tone[3] = {{.82f, .81f, .76f}, {.74f, .77f, .68f}, {.80f, .72f, .52f}};
    Writer g = Of(Surface::Gloss, tone[(o.look >> 3) % 3]), m = Of(Surface::Gloss, {.56f, .56f, .54f});
    Soft(g, b, -u + .01, .05, -v + .05, u - .01, o.h, v, .03);
    const Base f = Fore(0, 0, -v + .05);
    const double cut = o.h * .70;
    Soft(g, f.On(0, 0, 0).Tip(0), -u + .01, .07, 0, u - .01, cut - .006, .045, .012);
    Soft(g, f, -u + .01, cut + .006, 0, u - .01, o.h - .01, .045, .012);
    for (double y : {cut - .34, cut + .06}) Bar(m, f, -u + .05, y, .045, -u + .07, y + .24, .075, true, 16);
  }
  void SinkPiece() {
    Writer w = Of(Surface::Gloss, {.72f, .72f, .62f}), t = Of(Surface::Gloss, {.44f, .36f, .27f}), m = Of(Surface::Gloss, {.60f, .60f, .58f});
    Writer k = Of(Surface::Gloss, kBlack);
    Bar(k, b, -u + .01, 0, -v + .06, u - .01, .09, v, false);
    Bar(w, b, -u, .09, -v + .02, u, o.h - .035, v, false, 0);
    Bar(t, b, -u, o.h - .035, -v, u, o.h, v, false, 0);
    const int n = std::max(2, static_cast<int>(o.w / .48));
    const Base f = Fore(0, 0, -v + .02);
    for (int i = 0; i < n; ++i) {
      const double x0 = -u + o.w * i / n + .008, x1 = -u + o.w * (i + 1) / n - .008;
      Bar(w, f, x0, .11, 0, x1, o.h - .055, .016, true, 16);
      Bar(m, f, (x0 + x1) / 2 - .05, o.h - .12, .016, (x0 + x1) / 2 + .05, o.h - .108, .034, false, 16);
    }
    if (o.w < 1.4) return;
    const double x = -u * .35;
    Paint(m, {.36f, .37f, .36f});
    Bar(m, b, x - .24, o.h, -.17, x + .24, o.h + .003, .15, false);
    Paint(m, {.68f, .68f, .66f});
    for (double e : {-1.0, 1.0}) { Bar(m, b, x + e * .25 - .012, o.h, -.182, x + e * .25 + .012, o.h + .008, .162, false); Bar(m, b, x - .238, o.h, e * .166 - .022, x + .238, o.h + .008, e * .166 + .002, false, 1 | 2 | 4); }
    Tube(m, b.At(x, o.h, v - .08), b.At(x, o.h + .22, v - .08), .012, .012, 7);
    Tube(m, b.At(x, o.h + .215, v - .08), b.At(x, o.h + .17, v - .26), .011, .009, 7);
  }
  void StairPiece() { // up to the ceiling, and no further
    Writer w = Of(Surface::Wood, wood), c = Of(Surface::WovenCarpet, Near(cloth, 1.7));
    constexpr int n = 11;
    const double rise = o.h / n, run = o.d / n;
    for (int k = 0; k < n; ++k) {
      const double z = -v + run * k, y = rise * k;
      Paint(w, kWhite, .8);
      Bar(w, b, -u + .03, y, z, u - .03, y + rise - .03, z + .02, false, 1 | 2 | 4 | 8 | 32);
      Paint(w, wood, 1.15);
      Bar(w, b, -u + .03, y + rise - .03, z - .02, u - .03, y + rise, z + run, false, 1 | 2);
      Bar(c, b, -u * .62, y + rise, z - .022, u * .62, y + rise + .006, z + run, false, 4 | 32);
    }
    // closed at the sides
    for (double e : {-1.0, 1.0}) {
      const double x = e * (u - .03);
      Paint(w, kWhite, .85);
      for (int k = 0; k < n; ++k) { const Base q = b.On(x, 0, 0); Face(w, {q.At(0, 0, -v + run * k), q.At(0, 0, -v + run * (k + 1)), q.At(0, rise * (k + 1), -v + run * (k + 1)), q.At(0, rise * (k + 1), -v + run * k)}, b.Dir(e, 0, 0), {0, 0, run, 0, run, rise * (k + 1), 0, rise * (k + 1)}, kOne); }
    }
    Paint(w, wood, .9);
    const double x = u - .05;
    for (int k = 0; k < n - 2; k += 2) Bar(w, b, x - .015, rise * (k + 1), -v + run * (k + .5) - .015, x + .015, rise * (k + 1) + .80, -v + run * (k + .5) + .015, true, 4);
    Tube(w, b.At(x, rise + .82, -v + run * .4), b.At(x, rise * (n - 2) + .30, -v + run * (n - 4)), .024, .024, 7);
  }
  void BoxPiece_() {
    Writer c = Of(Surface::Plaster, {.56f, .42f, .27f}, r.Range(.85, 1.1)), t = Of(Surface::Gloss, {.62f, .52f, .36f});
    const Base q = b.Turned(r.Range(-.04, .04));
    const double k = .94;
    Bar(c, q, -u * k, 0, -v * k, u * k, o.h, v * k, false);
    Bar(t, q, -.03, o.h, -v * k, .03, o.h + .001, v * k, false);
    Bar(t, q, -.03, o.h - .12, -v * k - .001, .03, o.h, -v * k, true, 1 | 2 | 4 | 8 | 32);
  }
  void FloorlampPiece() {
    Writer m = Of(Surface::Gloss, kBrass, .8), c = Of(Surface::Cloth, Near(cloth, 1.9));
    Lathe(m, b, {{.15, 0}, {.145, .02}, {.03, .035}, {.012, .06}}, 12);
    Tube(m, b.At(0, .05, 0), b.At(0, o.h - .18, 0), .011, .011, 6);
    Lathe(c, b, {{u - .005, o.h - .30}, {u * .58, o.h}, {u * .54, o.h}, {u - .02, o.h - .295}}, 14);
  }
  void PotPiece() {
    Writer g = Of(Surface::Gloss, r.Chance(.5) ? kChina : Tint{.40f, .22f, .14f}), s = Of(Surface::Cloth, {.09f, .07f, .05f});
    Lathe(g, b, {{.11, 0}, {.15, .10}, {.165, .26}, {.175, .28}, {.155, .28}, {.15, .23}}, 12);
    Lathe(s, b, {{.152, .24}, {0, .245}}, 12);
    for (int k = 0; k < 9; ++k) {
      const double a = k * 2.4, y = r.Range(.45, .9) * o.h, q = r.Range(.04, .12);
      Leaves(p, r, b.At(std::cos(a) * q, y, std::sin(a) * q), .17, Norm(b.Dir(std::cos(a), .7, std::sin(a))), k & 1 ? kCrownSparse : kCrownFull, {.36f, .52f, .24f});
    }
  }
  void ClockPiece() { // they all say the same
    Writer w = Of(Surface::Wood, wood, .8), g = Of(Surface::Gloss, {.88f, .85f, .74f}), k = Of(Surface::Gloss, kBlack), m = Of(Surface::Gloss, kBrass);
    Bar(w, b, -u, 0, -v, u, .34, v, true);
    Bar(w, b, -u + .05, .34, -v + .04, u - .05, 1.42, v, true, 0);
    Bar(w, b, -u, 1.42, -v, u, o.h - .06, v, true, 0);
    Paint(w, wood, 1.05);
    Bar(w, b, -u - .02, o.h - .06, -v - .02, u + .02, o.h, v, false, 0);
    const Base f = Fore(0, 1.68, -v);
    Lathe(g, f.Tip(kPi / 2), {{.175, 0}, {.170, .006}, {0, .007}}, 24);
    for (int i = 0; i < 12; ++i) Bar(k, f.On(0, 0, .007).Roll(i * kPi / 6), -.005, .135, 0, .005, .160, .002, true, 16);
    Bar(k, f.On(0, 0, .009).Roll(-.21), -.007, -.02, 0, .007, .095, .002, true, 16);
    Bar(k, f.On(0, 0, .011).Roll(-2.51), -.005, -.02, 0, .005, .140, .002, true, 16);
    const Base q = Fore(0, 0, -v + .04);
    Paint(k, {.05f, .045f, .04f});
    Bar(k, q, -.10, .50, 0, .10, 1.30, .003, true, 16);
    Tube(m, q.At(.02, 1.26, .012), q.At(.05, .72, .012), .004, .004, 5);
    Lathe(m, q.On(.05, .70, .006).Tip(kPi / 2), {{.055, 0}, {.050, .010}, {0, .012}}, 14);
  }
};

void Furnish(ChunkBuild& out, const Level& L, const plan::Prop& o) {
  const plan::Shape& s = L.map.shapes[static_cast<size_t>(o.shape)];
  const bool outside = suburb::Outdoors(s.kind);
  Maker k(out.main, o, L, DecorOf(L, outside ? -1 : s.zone));
  bool round = false;
  switch (static_cast<Thing>(o.kind)) {
    case Thing::Tree: TreePiece(out.main, o); round = true; break;
    case Thing::Bush: BushPiece(out.main, {o.x, 0, o.z}, o.turn, o.w, o.d, o.h, o.look); break;
    case Thing::Letterbox: BoxPiece(out.main, L, static_cast<int>(o.look)); break;
    case Thing::Signpost: SignPiece(out.main, L.posts[o.look]); round = true; break;
    case Thing::Streetlamp: k.LampPost(); round = true; break;
    case Thing::Car: k.CarLeft(); break;
    case Thing::Bin: k.BinPiece(); break;
    case Thing::Swing: k.SwingPiece(); break;
    case Thing::Washing: k.WashingPiece(); break;
    case Thing::Statue: k.StatuePiece(); break;
    case Thing::Grill: k.GrillPiece(); round = true; break;
    case Thing::Porchpost: { Writer w = k.Of(Surface::Wood, kWhite); Bar(w, k.b, -.055, 0, -.055, .055, o.h - .10, .055, true); Bar(w, k.b, -.075, 0, -.075, .075, .12, .075, true); break; }
    case Thing::GardenTable: k.GardenTablePiece(); round = true; break;
    case Thing::GardenChair: k.GardenChairPiece(); break;
    case Thing::Sofa: k.Seat(o.w > 1.7 ? 3 : 2); break;
    case Thing::Armchair: k.Seat(1); break;
    case Thing::Tv: k.TvPiece(); break;
    case Thing::Table: k.TableLow(); break;
    case Thing::Chair: k.Chair(); break;
    case Thing::Bed: k.Bed(); break;
    case Thing::Shelf: k.ShelfPiece(); break;
    case Thing::Wardrobe: k.Wardrobe(); break;
    case Thing::Cooker: k.CookerPiece(); break;
    case Thing::Fridge: k.FridgePiece(); break;
    case Thing::Sink: k.SinkPiece(); break;
    case Thing::Tub: k.Tub(); break;
    case Thing::Basin: k.Basin(); break;
    case Thing::Stair: k.StairPiece(); break;
    case Thing::Box: k.BoxPiece_(); break;
    case Thing::Floorlamp: k.FloorlampPiece(); round = true; break;
    case Thing::Pot: k.PotPiece(); round = true; break;
    case Thing::Clock: k.ClockPiece(); break;
    case Thing::Rail: k.RailPiece(); break;
    case Thing::Pole: k.PolePiece(); round = true; break;
    case Thing::Dresser: Dresser(k, o.look % 3 != 0); break;
    case Thing::Sideboard: Sideboard(k); break;
    case Thing::SideTable: SideTable(k); round = true; break;
    case Thing::Cartons: Cartons(k); break;
    case Thing::Basket: Basket(k); round = true; break;
  }
  if (!outside) Mark(out.main, kStainShade, {o.x, .002, o.z}, k.b.Dir(o.w / 2 + .16, 0, 0), k.b.Dir(0, 0, o.d / 2 + .16), {0, 1, 0}, .6);
  ThingSolid(out, o, round);
}

/** What hangs on the walls of the rooms, and what has become of them. */
void OnTheWall(Piece& p, const Level& L, int side, const std::vector<int>& props) {
  const plan::Side& s = L.map.sides[static_cast<size_t>(side)];
  const plan::Shape& o = L.map.shapes[static_cast<size_t>(s.shape)];
  if (s.y0 > 0) return;
  switch (o.kind) { case suburb::Hall: case suburb::Living: case suburb::Kitchen: case suburb::Bedroom: case suburb::Bath: case suburb::Store: case suburb::Passage: break; default: return; }
  WallSpace w(L.map, side);
  if (w.l < .6) return;
  w.Rails(FinishOf(L, s.shape).wall);
  const P2 mid = (s.a + s.b) * .5;
  const int col = std::min(L.map.cols - 1, static_cast<int>(mid.x / plan::kChunk)), row = std::min(L.map.rows - 1, static_cast<int>(mid.z / plan::kChunk));
  for (int j = std::max(0, row - 2); j <= std::min(L.map.rows - 1, row + 2); ++j) for (int i = std::max(0, col - 2); i <= std::min(L.map.cols - 1, col + 2); ++i)
    for (int k : L.dressing[static_cast<size_t>(j * L.map.cols + i)].windows) { // the wall is as thick as it is
      const suburb::Window& q = L.windows[static_cast<size_t>(k)];
      if (plan::Dot(q.n, s.n) < -.99) w.Take(q.at - q.n * .25, q.w / 2 + .32, q.y - q.h / 2 - .2, q.y + q.h / 2 + .4, .3);
    }
  w.Take({L.latch.x, L.latch.z}, 1.3, 0, 2.6, .6);
  w.Take({L.door.x, L.door.z}, 1.5, 0, 2.6, .6);
  w.TakeThings(props);
  Rng r(Hash(L.seed, static_cast<uint32_t>(side), 353));
  const Decor& c = DecorOf(L, o.zone);
  const bool paper = o.kind == suburb::Living || o.kind == suburb::Bedroom, out = o.kind == suburb::Passage, wet = o.kind == suburb::Bath;
  Wear age;
  age.damp = wet ? .2 : out ? .5 : .32;
  age.cracks = paper || out ? .04 : .24;
  age.scuffs = .2;
  age.strong = .40;
  age.gaps = paper ? .13 : wet ? .16 : 0;
  if (wet) { age.gap[0] = age.gap[1] = kSheetTiles; age.from = .4; age.to = 1.2; }
  AgeWall(p, w, r, age);
  Gaps(p, w, r, age);
  double t = 0;
  static const int kViews[] = {kSheetGroup, kSheetPhoto, kSheetPostcard, kSheetPlant, kSheetMap, kSheetDiploma, kSheetMusic};
  for (int k = std::max(1, static_cast<int>(w.l / 1.6)); k > 0; --k) {
    const double skip = r(), x = r(), a = r(), roll = r.Range(-.035, .035);
    const int view = r.Int(7);
    if (skip < .24) continue;
    if (out) { // these were outside once
      if (x < .3) { const double vw = .24 + .2 * a; if (w.Find(r, vw + .06, .4, .8, &t)) Vent(p, w.Hang(t, .6), vw, .18, {.62f, .60f, .54f}); }
      else if (x < .55) { if (w.Find(r, .16, 0, w.high - .02, &t)) Riser(p, w.Foot(t, 0), w.high, .034, {.66f, .64f, .58f}); }
      else if (x < .8) { if (w.Find(r, .5, 1.2, 1.9, &t)) FramedSheet(p, w.Hang(t, 1.56).Roll(roll), kViews[view], .32, .40, c.wood); }
      else if (w.Find(r, .7, .72, 1.76, &t)) Hooks(p, w.Hang(t, 1.68), .6, c.wood, .6, r);
      continue;
    }
    if (o.kind == suburb::Kitchen) {
      if (x < .36) { const double bw = .6 + .6 * a; if (w.Find(r, bw + .1, 1.42, 1.98, &t)) WallShelf(p, w.Hang(t, 1.58), bw, .22, c.wood, .9, r); }
      else if (x < .5) { if (w.Find(r, .42, 1.86, 2.3, &t)) WallClock(p, w.Hang(t, 2.08), .16, c.wood, r); }
      else if (x < .64) { if (w.Find(r, .7, .72, 1.76, &t)) Hooks(p, w.Hang(t, 1.66), .6, c.wood, .8, r); }
      else if (x < .76) { if (w.Find(r, .40, 1.36, 1.92, &t)) Leaflet(p, w.At(t, 1.62, .004).Roll(roll), a < .5 ? kSheetCalendar : kSheetMenu, 0, {.86f, .83f, .74f}); }
      else if (x < .88) { if (w.Find(r, .12, 1.26, 1.42, &t, .08)) Switch(p, w.Hang(t, 1.33), {.80f, .77f, .68f}); }
      else if (w.Find(r, .30, 0, 1.5, &t)) Broom(p, w.Foot(t, 0), {.52f, .42f, .28f});
      continue;
    }
    if (wet) {
      if (x < .4) { if (w.Find(r, .56, 1.12, 1.9, &t)) BlindMirror(p, w.Hang(t, 1.52), .42, .56, {.62f, .60f, .52f}); }
      else if (x < .65) { if (w.Find(r, .6, .75, 1.72, &t)) Hooks(p, w.Hang(t, 1.64), .5, {.60f, .58f, .50f}, .6, r); }
      else if (x < .85) { if (w.Find(r, .5, 1.3, 1.86, &t)) WallShelf(p, w.Hang(t, 1.45), .42, .14, {.62f, .60f, .52f}, .8, r); }
      else if (w.Find(r, .12, 0, w.high - .02, &t)) Riser(p, w.Foot(t, 0), w.high, .022, {.66f, .60f, .46f});
      continue;
    }
    if (o.kind == suburb::Store) {
      if (x < .4) { const double bw = .7 + .5 * a; if (w.Find(r, bw + .1, 1.40, 1.98, &t)) WallShelf(p, w.Hang(t, 1.58), bw, .24, {.44f, .37f, .28f}, .85, r); }
      else if (x < .6) { if (w.Find(r, .5, 0, .8, &t)) LeaningFrames(p, w.Foot(t, .02), c.wood, r); }
      else if (x < .8) { if (w.Find(r, .30, 0, 1.5, &t)) Broom(p, w.Foot(t, 0), {.52f, .42f, .28f}); }
      else if (w.Find(r, .5, 0, .4, &t)) PaperPile(p, w.Foot(t, .03), .10 + .25 * a, r);
      continue;
    }
    if (x < .52) { // pictures of people nobody knows
      const bool wide = view == 0 || view == 2 || view == 4;
      const double fw = wide ? .52 : .34, fh = wide ? .38 : .44, y = o.kind == suburb::Hall ? 1.72 : 1.62;
      if (w.Find(r, fw + .16, y - fh / 2 - .08, y + fh / 2 + .08, &t)) FramedSheet(p, w.Hang(t, y).Roll(roll), kViews[view], fw, fh, c.wood);
    }
    else if (x < .62) { if (w.Find(r, .12, 1.16, 1.32, &t, .08)) Switch(p, w.Hang(t, 1.24), {.80f, .77f, .68f}); }
    else if (x < .70) { if (w.Find(r, .12, .24, .38, &t)) Outlet(p, w.At(t, .31, o.kind == suburb::Hall ? .02 : 0), {.80f, .77f, .68f}); }
    else if (x < .80) { const double gw = .4 + .3 * a, gh = .55 + .3 * a; if (w.Find(r, gw + .1, 1.62 - gh / 2 - .05, 1.62 + gh / 2 + .05, &t)) BlindMirror(p, w.Hang(t, 1.62), gw, gh, c.wood); }
    else if (x < .90) { if (w.Find(r, .8, .72, 1.78, &t)) Hooks(p, w.Hang(t, 1.68), .7, c.wood, o.kind == suburb::Hall ? .8 : .4, r); }
    else if (x < .95) { if (w.Find(r, .3, 0, .4, &t)) Boots(p, w.Foot(t, .02), {.16f, .10f, .07f}); }
    else if (w.Find(r, .5, 0, .62, &t)) Umbrellas(p, w.Foot(t, .02), r);
  }
}

} // namespace

ChunkBuild BuildSuburbChunk(const Level& L, int chunk) {
  ChunkBuild out;
  out.chunk = chunk;
  out.lens[1] = Surface::ShadeGlass;
  const plan::Chunk& c = L.map.chunks[static_cast<size_t>(chunk)];
  const suburb::Dressing& d = L.dressing[static_cast<size_t>(chunk)];
  LawnPiece(out.main, L, chunk);
  Kerbs(out.main, L, chunk);
  Growth(out.main, L, chunk);
  for (int k : c.shapes) {
    const plan::Shape& o = L.map.shapes[static_cast<size_t>(k)];
    if (o.solid || o.kind == suburb::Lawn) continue;
    if (suburb::Outdoors(o.kind)) {
      Laid(out.main, L, k);
      if (o.kind == suburb::Road || o.kind == suburb::Drive) AgeFloor(out.main, L.map, k, o.kind == suburb::Road ? 26 : 9, .5);
      else if (o.kind == suburb::Pave) { AgeFloor(out.main, L.map, k, 20, .4); Litter(out.main, L.map, k, 60, {kSheetNews, kSheetCrumpled, kSheetReceipt, kSheetTag}, 357); }
      continue;
    }
    const Finish f = FinishOf(L, k);
    LayFlat(out.main, L.map, k, o.kind == suburb::Folded, f.under, f.over, f.turn);
    if (o.kind == suburb::Folded || o.kind == suburb::Doorway || o.kind == suburb::WayOut) continue;
    AgeCeiling(out.main, L.map, k, 9, .4);
    AgeFloor(out.main, L.map, k, 9, .35);
    if (o.kind == suburb::Passage) Litter(out.main, L.map, k, 16, {kSheetNews, kSheetLetter, kSheetCrumpled, kSheetReceipt}, 355);
    else if (o.kind != suburb::Bath) Litter(out.main, L.map, k, o.kind == suburb::Store ? 5 : 12, {kSheetLetter, kSheetPostcard, kSheetNews, kSheetMagazine, kSheetPhoto, kSheetCrumpled}, 356);
  }
  for (int k : c.sides) {
    const plan::Side& w = L.map.sides[static_cast<size_t>(k)];
    const plan::Shape& o = L.map.shapes[static_cast<size_t>(w.shape)];
    if (suburb::Outdoors(o.kind)) WallSolid(out, L.map, w);
    else { DressWall(out, L.map, k, FinishOf(L, w.shape).wall, {}, o.kind == suburb::Folded); OnTheWall(out.main, L, k, c.props); }
  }
  for (int k : c.props) Furnish(out, L, L.map.props[static_cast<size_t>(k)]);
  for (int k : c.lamps) LampPiece(out, L, k);
  for (int k : d.openings) Casing(out.main, L, L.openings[static_cast<size_t>(k)]);
  for (int k : d.houses) HousePiece(out.main, L, k);
  for (int k : d.windows) WindowPiece(out.main, L, L.windows[static_cast<size_t>(k)]);
  for (int k : d.fences) FencePiece(out.main, L.fences[static_cast<size_t>(k)], k);
  if (!d.wires.empty()) {
    Writer w = W(out.main, Surface::Gloss);
    Paint(w, {.035f, .036f, .038f});
    for (int k : d.wires) { const suburb::WireBit& i = L.wires[static_cast<size_t>(k)]; Tube(w, {i.a.x, i.a.y, i.a.z}, {i.b.x, i.b.y, i.b.z}, .013, .013, 4); }
  }
  for (int k : d.sheds) ShedPiece(out.main, L.sheds[static_cast<size_t>(k)]);
  Settle(out.main);
  return out;
}

namespace {
void FlagPiece(Piece& p, const Level& L, int box, double up) {
  const suburb::Letterbox& o = L.boxes[static_cast<size_t>(box)];
  const Base b = BoxBase(o);
  Writer g = W(p, Surface::Gloss);
  Paint(g, {.66f, .085f, .060f});
  // it lies along the box and swings up about its foot
  Base q = b.On(.105, .010, .08);
  q.x = b.z;           // along the box
  q.z = b.Dir(1, 0, 0); // out of its side
  const double a = kPi - std::clamp(up, 0.0, 1.0) * kPi / 2;
  const V3 along = q.Dir(std::cos(a), std::sin(a), 0), over = q.Dir(-std::sin(a), std::cos(a), 0);
  Base f = q;
  f.x = along;
  f.y = over;
  Bar(g, f, -.012, -.011, -.003, .175, .011, .003, false, 0);
  Bar(g, f, .105, .011, -.003, .175, .062, .003, false, 4);
}
} // namespace

Piece BuildSuburbFlag(const Level& L, int box, double up) {
  Piece p;
  FlagPiece(p, L, box, up);
  return p;
}
Piece BuildSuburbFlags(const Level& L, const std::vector<int>& boxes, const std::vector<double>& up) {
  Piece p;
  for (size_t k = 0; k < boxes.size(); ++k) FlagPiece(p, L, boxes[k], up[k]);
  return p;
}

DoorLeaf BuildSuburbDoor(const Level& L, bool in) {
  const suburb::DoorOut& d = in ? L.latch : L.door;
  DoorLeaf out;
  const House& h = L.houses[static_cast<size_t>(in ? L.in : L.out)];
  const P2 to{std::cos(d.turn), std::sin(d.turn)}, across = plan::Left(to), at = P2{d.x, d.z} + to * .05;
  const P2 hinge = at + across * (d.w / 2);
  out.x = hinge.x;
  out.z = hinge.z;
  out.swing = 1;
  out.shut = {at.x, at.z, d.turn, .05, d.w / 2, 0, d.h};
  Base b; // seen from the street
  b.x = {-across.x, 0, -across.z};
  b.z = {-to.x, 0, -to.z};
  b.off = .4;
  DoorBody(out.piece, b, .006, d.w - .006, d.h - .008, DressOf(h).door, true);
  Handle(out.piece, b.On(d.w - .09, 1.02, .020));
  Base i = b.On(d.w - .09, 1.02, -.020);
  i.x = b.Dir(-1, 0, 0);
  i.z = b.Dir(0, 0, -1);
  Handle(out.piece, i);
  Writer g = W(out.piece, Surface::Gloss); // the latch, inside
  Paint(g, kBrass);
  Bar(g, i, -.045, .13, 0, .055, .20, .020, false, 16);
  Lathe(g, i.On(.005, .165, .020).Tip(kPi / 2), {{.016, 0}, {.014, .012}, {.022, .016}, {.022, .024}, {0, .026}}, 8);
  Settle(out.piece);
  return out;
}

} // namespace mesh
} // namespace yr
