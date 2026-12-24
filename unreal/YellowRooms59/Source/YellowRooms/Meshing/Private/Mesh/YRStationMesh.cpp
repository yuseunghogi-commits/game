// Level 10: the interchange station (Core/YRMetro.h), and the light in it.
#include "Mesh/YRMetroMesh.h"

#include "YRDressing.h"
#include "YRPlantRoom.h"
#include "YRStationThing.h"

#include <algorithm>
#include <cmath>

namespace yr {
namespace mesh {

using namespace parts;
using namespace metro;
using plan::P2;

namespace {

glow::V3 G(V3 v) { return {v.x, v.y, v.z}; }
glow::V3 Tone(Tint t, double k = 1) { return {t.r * k, t.g * k, t.b * k}; }
Writer Of(Piece& p, Surface s, Tint t, double k = 1) { Writer w = W(p, s); Paint(w, t, k); return w; }
P2 Mid(const plan::Shape& s) { P2 q{}; for (P2 v : s.p) q = q + v * (1.0 / static_cast<double>(s.p.size())); return q; }

const Tint kLines[] = {{.13f, .34f, .33f}, {.42f, .13f, .10f}, {.56f, .38f, .11f}, {.13f, .21f, .38f}, {.20f, .36f, .17f}}; // the colours of the lines
const Tint kGlaze{.76f, .76f, .69f};

/** The colour of the line whose platform is nearest. */
int ToneAt(const Level& L, P2 q) {
  double least = 1e9;
  int tone = 0;
  for (const Platform& p : L.halls) { const P2 o = p.Of(q); const double d = std::hypot(std::max(0.0, std::fabs(o.x) - p.half), o.z); if (d < least) { least = d; tone = p.tone; } }
  return tone;
}

struct Finish {
  Surface wall = Surface::Tile, floor = Surface::Terrazzo, over = Surface::Plaster;
  Tint low = kGlaze, band = kLines[0], top{.70f, .69f, .62f}, ground{.60f, .59f, .54f}, lid{.70f, .69f, .63f};
  double bandAt = 1.30, bandTo = 1.45, glaze = 2.15; // the tiles end there
  bool tiled = true;
};
Finish FinishOf(const Level& L, int storey, int kind, P2 at) {
  Finish f;
  const double own = Hash01(at.x, at.z, 1221), more = Hash01(at.z, at.x, 1222);
  f.band = kLines[ToneAt(L, at)];
  switch (kind) {
    case Hall: f.glaze = 3.2; f.bandAt = 2.35; f.bandTo = 2.75; f.ground = {.56f, .55f, .50f}; break;
    case Track: f.wall = Surface::Tile; f.glaze = 3.2; f.bandAt = 1.95; f.bandTo = 2.35; f.floor = Surface::ConcreteFloor; f.ground = {.20f, .19f, .17f}; break;
    case Tunnel: f.tiled = false; f.wall = Surface::ConcreteWall; f.low = f.top = {.34f, .32f, .29f}; f.floor = Surface::ConcreteFloor; f.ground = {.18f, .17f, .15f}; f.over = Surface::ConcreteCeiling; f.lid = {.30f, .28f, .25f}; break;
    case Concourse: f.over = Surface::Panels; f.glaze = 2.5; f.bandAt = 0; f.bandTo = .9; f.lid = {.74f, .73f, .67f}; f.ground = {.63f, .62f, .56f}; break;
    case Waiting: f.tiled = false; f.wall = Surface::Plaster; f.low = own < .5 ? Tint{.36f, .42f, .38f} : Tint{.46f, .37f, .25f}; f.top = {.70f, .68f, .59f}; f.over = Surface::Panels; f.lid = {.68f, .67f, .60f}; f.floor = more < .5 ? Surface::FloorTile : Surface::Terrazzo; f.ground = {.55f, .52f, .45f}; break;
    case Staff: f.tiled = false; f.wall = Surface::PeelPaint; f.low = {.34f, .41f, .39f}; f.top = {.66f, .65f, .57f}; f.floor = Surface::ConcreteFloor; f.ground = {.46f, .44f, .39f}; break;
    case Store: f.tiled = false; f.wall = own < .55 ? Surface::BlockWall : Surface::PeelPaint; f.low = own < .55 ? Tint{.58f, .57f, .51f} : Tint{.42f, .40f, .33f}; f.top = own < .55 ? f.low : Tint{.63f, .62f, .55f}; f.floor = Surface::ConcreteFloor; f.ground = {.42f, .41f, .37f}; f.over = Surface::ConcreteCeiling; f.lid = {.50f, .48f, .43f}; break;
    case Wash: f.low = {.70f, .72f, .67f}; f.bandAt = 1.6; f.bandTo = 1.7; f.floor = Surface::FloorTile; f.ground = {.50f, .51f, .47f}; break;
    case Shop: f.tiled = false; f.wall = Surface::Plaster; f.low = more < .5 ? Tint{.62f, .53f, .38f} : Tint{.56f, .58f, .53f}; f.top = {.72f, .70f, .61f}; f.floor = Surface::FloorTile; f.ground = {.56f, .52f, .45f}; f.over = Surface::Panels; break;
    case metro::Tube: f.glaze = 2.5; f.bandAt = 1.15; f.bandTo = 1.30; break;
    case Last: f.tiled = false; f.wall = Surface::Gloss; f.low = f.top = {.86f, .87f, .85f}; f.ground = {.80f, .80f, .77f}; f.over = Surface::Panels; f.lid = {.86f, .86f, .84f}; break;
    case Airport: f.tiled = false; f.wall = Surface::Gloss; f.low = f.top = {.88f, .89f, .88f}; f.ground = {.82f, .82f, .80f}; f.over = Surface::Panels; f.lid = {.88f, .88f, .87f}; break;
    default: { // ways: not one long one like the other
      const double part = Hash01(std::floor(at.x / 46), std::floor(at.z / 46) + storey * 40, 1223);
      if (part < .22) f.low = {.70f, .73f, .68f};
      else if (part < .40) { f.low = {.74f, .68f, .52f}; f.top = {.66f, .62f, .52f}; }
      else if (part < .52) { f.bandAt = 0; f.bandTo = 1.05; }
      if (part > .70) { f.over = Surface::Panels; f.lid = {.70f, .69f, .62f}; }
      break;
    }
  }
  return f;
}
WallLook LookOf(const Finish& f, double height, double foot) {
  WallLook w;
  w.low = w.mid = f.wall;
  w.lowT = f.low;
  w.midT = f.top;
  w.foot = foot;
  if (f.tiled) {
    if (f.bandAt > .2) w.courses = {{foot + .14, Surface::Gloss, {.16f, .16f, .15f}}, {f.bandAt, f.wall, f.low}, {f.bandTo, f.wall, f.band}, {f.glaze, f.wall, f.low}};
    else w.courses = {{.12, Surface::Gloss, {.16f, .16f, .15f}}, {f.bandTo, f.wall, f.band}, {f.bandTo + .04, Surface::Gloss, {.20f, .20f, .18f}}, {f.glaze, f.wall, f.low}};
    if (height > f.glaze) w.courses.push_back({f.glaze + .05, f.wall, f.band});
    w.courses.push_back({99, Surface::Plaster, f.top});
  } else if (f.wall == Surface::PeelPaint || f.wall == Surface::Plaster) w.courses = {{.12, Surface::Gloss, {.18f, .17f, .15f}}, {1.25, f.wall, f.low}, {1.28, Surface::Gloss, {.20f, .19f, .16f}}, {99, f.wall, f.top}};
  else w.courses = {{99, f.wall, f.low}};
  return w;
}

// ---------------------------------------------------------------------------------------------------- things

/** A seat pressed out of one sheet, on what holds it `.40` above the floor: it dips where one sits and bends up into its back; seen from its front. */
void SeatShell(Writer& w, const Base& b, double half) {
  static const double run[][3] = { // out in front, up, how wide
      {.262, .386, .80}, {.254, .407, .93}, {.226, .421, .985}, {.170, .421, 1}, {.090, .413, 1}, {.005, .409, 1}, {-.080, .415, 1}, {-.140, .436, .99},
      {-.176, .474, .97}, {-.197, .530, .955}, {-.215, .600, .96}, {-.234, .680, .97}, {-.254, .755, .95}, {-.270, .803, .88}, {-.286, .826, .74}};
  static const double over[] = {-1, -.86, -.55, 0, .55, .86, 1};
  std::vector<V3> at;
  for (const auto& q : run)
    for (double t : over) {
      const double edge = std::pow(std::fabs(t), 5), back = std::max(0.0, std::min(1.0, (q[1] - .43) / .12));
      at.push_back({t * half * q[2], q[1] + .012 * edge * (1 - back), q[0] + .020 * edge * back}); // its sides turn up, and in at the back
    }
  Moulded(w, b, at, 7, .009);
}
struct Maker {
  const Tint line;
  const Tint* shell;
  ChunkBuild& out;
  const plan::Prop& o;
  Piece& p;
  Rng r;
  Base b, f; // f: seen from its front
  double u, v;
  Maker(ChunkBuild& c, const plan::Prop& q, Tint of, const Tint* seats) : line(of), shell(seats), out(c), o(q), p(c.main), r(q.look), b(Standing(q.x, q.z, q.turn, Hash01(q.x, q.z, 12) * 7)), f(b), u(q.w / 2), v(q.d / 2) {
    f.x = b.Dir(-1, 0, 0);
    f.z = b.Dir(0, 0, -1);
  }
  Writer Of(Surface s, Tint t, double k = 1) { return mesh::Of(p, s, t, k); }
  Base Fore(double x, double y, double z) const { Base q = f; q.o = f.At(x, y, z); return q; }
  Tint Line() const { return line; }

  void Bench_() {
    Writer w = Of(Surface::Wood, {.52f, .36f, .21f}), i = Of(Surface::Metal, {.22f, .23f, .22f});
    for (int k = 0; k < 5; ++k) { Paint(w, {.52f, .36f, .21f}, r.Range(.82, 1.05)); const double z = -v + .03 + k * (o.d - .06) / 5; Bar(w, b, -u, .43, z, u, .46, z + (o.d - .06) / 5 - .012, false, 0); }
    for (double x : {-u + .25, u - .25}) { Bar(i, b, x - .03, 0, -v + .06, x + .03, .43, -v + .11, true, 0); Bar(i, b, x - .03, 0, v - .11, x + .03, .43, v - .06, true, 0); Bar(i, b, x - .03, .39, -v + .06, x + .03, .43, v - .06, false, 0); }
    if (r.Chance(.10)) Leaflet(p, Lying(o.x, .464, o.z, o.turn + r.Range(-.4, .4)), kSheetNews, 0, {.76f, .73f, .64f});
  }
  void Seats_() { // three seats of bent wood on one bar
    static const Tint shells[] = {{.50f, .29f, .13f}, {.16f, .30f, .30f}, {.44f, .15f, .10f}};
    Writer w = Of(Surface::Gloss, shell ? *shell : shells[static_cast<int>(Hash01(std::floor(o.x / 30), std::floor(o.z / 30), 1224) * 3)]), i = Of(Surface::Metal, {.46f, .47f, .46f});
    Bar(i, f, -u + .1, .30, -.03, u - .1, .35, .03, false, 0);
    for (double x : {-u + .45, u - .45}) { Bar(i, f, x - .02, .03, -.03, x + .02, .30, .03, true, 0); Bar(i, f, x - .025, 0, -.27, x + .025, .03, .27, false, 0); }
    const int n = 4, gone = r.Chance(.14) ? r.Int(n) : -1;
    for (int k = 0; k < n; ++k) {
      if (k == gone) continue;
      const double x = -u + (k + .5) * o.w / n;
      SeatShell(w, f.On(x, 0, 0), .245);
      Bar(i, f, x - .04, .34, -.12, x + .04, .404, .12, false, 0);
    }
  }
  void Bin_() {
    Writer m = Of(Surface::Metal, {.40f, .41f, .39f}), d = Of(Surface::HoleDark, {1, 1, 1}), g = Of(Surface::Gloss, Line());
    Lathe(m, b, {{u - .03, 0}, {u - .02, .02}, {u - .02, .64}}, 18);
    Lathe(g, b, {{u - .02, .64}, {u - .01, .65}, {u - .01, .72}, {u - .03, .76}, {.12, .79}}, 18);
    Disc(d, b.At(0, .791, 0), {0, 1, 0}, .12, 14);
  }
  void Booth_() { // a kiosk with its shutter down, or a counter inside a shop
    if (o.h < 1.5) {
      Writer w = Of(Surface::Wood, {.36f, .23f, .13f}), t = Of(Surface::Gloss, {.66f, .62f, .52f});
      Bar(w, b, -u, .06, -v + .03, u, o.h - .04, v, false, 0);
      Bar(t, b, -u - .02, o.h - .04, -v - .02, u + .02, o.h, v, false, 0);
      if (r.Chance(.5)) { const Base q = b.On(r.Range(-u * .5, u * .5), o.h, 0); PaperPile(p, q, .06, r); }
      return;
    }
    Writer g = Of(Surface::Gloss, Line(), .9), m = Of(Surface::Metal, {.50f, .50f, .46f}), c = Of(Surface::Gloss, {.76f, .74f, .64f}), s = Of(Surface::Louvre, {.50f, .50f, .45f});
    Bar(g, b, -u, 0, -v, u, .92, v, false, 0);
    Bar(c, b, -u, 1.96, -v, u, o.h, v, false, 0);
    for (double x : {-u + .06, u - .06}) for (double z : {-v + .06, v - .06}) Bar(m, b, x - .06, .92, z - .06, x + .06, 1.96, z + .06, true, 0);
    Bar(s, b, -u + .12, .92, -v + .05, u - .12, 1.96, v - .05, false, 4 | 8);
    Bar(m, b, -u - .06, .92, -v - .10, u + .06, .95, v + .02, false, 0);
    for (double z : {-v - .006, v + .006}) { Base q = z < 0 ? Fore(0, 2.16, v) : b.On(0, 2.16, v); Writer w = Of(Surface::WindowGlass, {.20f, .20f, .18f}); Bar(w, q, -u + .15, -.11, 0, u - .15, .11, .008, false, 16); }
  }
  void Tickets_() { // a machine that sells what one no longer needs
    Writer g = Of(Surface::Gloss, {.56f, .56f, .50f}), l = Of(Surface::Gloss, Line()), d = Of(Surface::Gloss, {.07f, .08f, .08f}), m = Of(Surface::Metal, {.62f, .62f, .60f});
    Bar(g, b, -u, .04, -v + .05, u, o.h, v, true, 0);
    const Base q = Fore(0, 0, v - .05);
    Bar(l, q, -u, 1.52, 0, u, o.h, .012, false, 16);
    Bar(d, q, -u + .10, 1.02, 0, u - .34, 1.42, .008, false, 16);
    Writer s = Of(Surface::WindowGlass, r.Chance(.6) ? Tint{.34f, .44f, .42f} : Tint{.05f, .06f, .06f});
    Bar(s, q, -u + .13, 1.05, .008, u - .37, 1.39, .010, false, 16);
    for (int k = 0; k < 3; ++k) for (int j = 0; j < 4; ++j) Bar(m, q, u - .27 + k * .07, 1.33 - j * .07, 0, u - .22 + k * .07, 1.38 - j * .07, .010, false, 16);
    Bar(d, q, -u + .14, .62, 0, -u + .46, .80, .01, false, 16);
    Bar(m, q, u - .30, .84, 0, u - .10, .90, .014, false, 16);
  }
  void Gate_() {
    Writer g = Of(Surface::Gloss, {.52f, .53f, .50f}), l = Of(Surface::Gloss, Line()), m = Of(Surface::Metal, {.60f, .60f, .58f}), d = Of(Surface::Gloss, {.08f, .08f, .08f});
    Soft(g, b, -u, 0, -v, u, o.h - .06, v, .05);
    Bar(m, b, -u + .03, o.h - .06, -v + .02, u - .03, o.h, v - .02, false, 0);
    Bar(l, b, -u + .1, .45, -v - .003, u - .1, .60, v + .003, false, 0);
    Bar(d, b, -u + .10, o.h, -.05, -u + .26, o.h + .004, .05, false, 0);
    // its arm: given way
    const double t = r.Range(.2, 1.2);
    const Base q = b.On(.1, o.h - .22, v).Turned(kPi / 2 - t);
    Tube(m, q.At(0, 0, 0), q.At(.52, -.02, 0), .017, .017, 8);
    Writer s = Of(Surface::WindowGlass, r.Chance(.5) ? Tint{.9f, .12f, .06f} : Tint{.06f, .06f, .06f});
    for (double e : {-1.0, 1.0}) Bar(s, b, e * u - .004, o.h - .26, -.05, e * u + .004, o.h - .16, .05, false, 0);
  }
  void Column_() {
    const double h = o.h, foot = .0;
    if (o.w > .58) { // the halls above: round, in small tiles
      Writer t = Of(Surface::Mosaic, Line()), c = Of(Surface::Plaster, {.70f, .69f, .62f}), s = Of(Surface::Gloss, {.14f, .14f, .13f});
      Lathe(s, b, {{u, foot}, {u, .14}, {u - .008, .14}}, 24);
      Lathe(t, b, {{u - .01, .14}, {u - .01, 2.6}}, 24);
      Lathe(c, b, {{u, 2.6}, {u, 2.66}, {u - .02, 2.67}, {u - .02, h - .25}, {u + .12, h}}, 24);
      return;
    }
    Writer t = Of(Surface::Tile, kGlaze), l = Of(Surface::Tile, Line()), s = Of(Surface::Gloss, {.14f, .14f, .13f}), c = Of(Surface::Plaster, {.68f, .67f, .60f});
    const double top = std::min(3.0, h - .1);
    Bar(s, b, -u - .01, 0, -v - .01, u + .01, .14, v + .01, false, 0);
    Bar(t, b, -u, .14, -v, u, 1.30, v, false, 4 | 8);
    Bar(l, b, -u, 1.30, -v, u, 1.70, v, false, 4 | 8);
    Bar(t, b, -u, 1.70, -v, u, top, v, false, 4 | 8);
    Bar(c, b, -u - .03, top, -v - .03, u + .03, h, v + .03, false, 8);
    if (o.w > .5) for (double z : {-1.0, 1.0}) { // a plate that should say where one is
      Base q = z < 0 ? Fore(0, 1.98, v) : b.On(0, 1.98, v);
      Writer w = Of(Surface::Gloss, {.80f, .79f, .72f}), d = Of(Surface::Gloss, Line());
      Bar(d, q, -.24, -.13, 0, .24, .13, .012, false, 16);
      Bar(w, q, -.22, -.11, .012, .22, .11, .015, false, 16);
    }
  }
  void Case_() { // on its wheels, left standing, its handle out behind it: x is where it was going
    static const Tint hides[] = {{.34f, .22f, .13f}, {.12f, .17f, .25f}, {.38f, .10f, .09f}, {.16f, .16f, .15f}, {.22f, .30f, .26f}, {.52f, .44f, .30f}};
    const Tint t = hides[o.look % 6];
    const double k = .82 + .3 * r(), h = .56 * k, w = .20 * k, d = .13;
    const bool down = r.Chance(.24); // or fallen over
    Base q = b;
    if (down) { q = b.On(0, d + .005, 0).Tip(-kPi / 2); q.o = b.At(0, .015, .0); q.y = b.Dir(1, 0, 0); q.x = b.Dir(0, 0, 1); q.z = b.Dir(0, 1, 0); q.o = b.At(-h / 2, d / 2 + .012, 0); }
    else { q.x = b.Dir(0, 0, 1); q.z = b.Dir(1, 0, 0); q = q.On(0, .04, 0).Tip(r.Range(-.03, .03)); }
    Writer c = Of(Surface::Cloth, t), e = Of(Surface::Cloth, t, .55), m = Of(Surface::Metal, {.50f, .50f, .48f}), g = Of(Surface::CarTrim, {.08f, .08f, .08f});
    Soft(c, q, -w, 0, -d / 2, w, h, d / 2, .03);
    for (double x : {-w * .6, w * .6}) Bar(e, q, x - .015, .01, -d / 2 - .004, x + .015, h + .004, d / 2 + .004, true, 0);
    for (double x : {-w + .04, w - .04}) Ball(g, q.At(x, -.018, 0), .022, 8, 5);
    for (double x : {-.07, .07}) Tube(m, q.At(x, h - .02, -d / 2 + .02), q.At(x, h + .42, -d / 2 + .02), .006, .006, 6);
    Tube(g, q.At(-.08, h + .42, -d / 2 + .02), q.At(.08, h + .42, -d / 2 + .02), .012, .012, 8);
    // a tag from somewhere: white, with nothing on it
    if (r.Chance(.5)) Leaflet(p, q.On(-w * .2, h + .02, d / 2 - .02).Roll(.4).Tip(-.5), kSheetTag, .10);
    parts::Mark(p, kStainShade, b.At(0, .002, 0), b.Dir(.26, 0, 0), b.Dir(0, 0, .30), {0, 1, 0}, .55);
  }
  void Board_() { // a plan of the lines, under glass
    Writer m = Of(Surface::Metal, {.34f, .35f, .33f});
    for (double x : {-u + .06, u - .06}) Bar(m, b, x - .03, 0, -.03, x + .03, o.h, .03, true, 0);
    Bar(m, b, -u, .62, -v, u, o.h - .02, v, false, 0);
    for (double z : {-1.0, 1.0}) {
      const Base q = z < 0 ? Fore(0, (.62 + o.h) / 2, v) : b.On(0, (.62 + o.h) / 2, v);
      LineMap(p, q, u - .07, (o.h - .62) / 2 - .08, r);
    }
  }
  void Vending_() {
    static const Tint bodies[] = {{.30f, .07f, .06f}, {.07f, .15f, .20f}, {.46f, .44f, .37f}};
    Writer m = Of(Surface::Gloss, bodies[o.look % 3]), k = Of(Surface::Gloss, {.05f, .05f, .05f}), g = Of(Surface::Display, {1, 1, 1});
    const bool lit = o.look % 5 < 2;
    Paint(g, {1, 1, 1}, lit ? 1 : .35);
    g.a = 0;
    Bar(m, b, -u, .06, -v + .03, u, o.h, v, true, 0);
    const Base q = Fore(0, 0, v - .03);
    const double x0 = -u + .04, x1 = u - .24, y0 = .62, y1 = o.h - .10;
    Cell(g, q.At((x0 + x1) / 2, (y0 + y1) / 2, .008), q.Dir((x1 - x0) / 2, 0, 0), q.Dir(0, -(y1 - y0) / 2, 0), q.z, kDisplayVending, kDisplayCols, kDisplayRows, .60, .98);
    Writer s1 = Of(Surface::Louvre, {.30f, .30f, .28f});
    for (double e : {-1.0, 1.0}) { const Base h = parts::Hanging({b.At(e * u, 0, 0).x, b.At(e * u, 0, 0).z}, 0, {b.Dir(e, 0, 0).x, b.Dir(e, 0, 0).z}); Bar(s1, h, -v + .12, .30, 0, v - .12, .78, .006, false, 16); Bar(m, h, -v + .05, 1.0, 0, v - .05, o.h - .08, .010, true, 16); }
    Bar(k, q, -u + .10, .22, 0, u - .34, .40, .006, false, 16);
    Bar(k, q, u - .19, 1.18, 0, u - .06, 1.24, .008, false, 16);
    if (lit) { Writer s = Of(Surface::WindowGlass, {.55f, .60f, .56f}); Bar(s, q, x0, y1 + .01, 0, x1, y1 + .06, .010, false, 16); }
  }
  void Coins_() { // lockers for luggage
    Writer c = Of(Surface::Metal, {.34f, .37f, .36f}), d = Of(Surface::Gloss, Line(), .9), i = Of(Surface::HoleDark, {1, 1, 1}), m = Of(Surface::Metal, {.60f, .58f, .50f});
    Bar(c, b, -u, 0, -v + .04, u, o.h, v, true, 0);
    const Base q = Fore(0, 0, v - .04);
    const int nx = std::max(2, static_cast<int>(std::lround(o.w / .38))), ny = 4;
    for (int x = 0; x < nx; ++x) for (int y = 0; y < ny; ++y) {
      const double x0 = -u + .02 + x * (o.w - .04) / nx, x1 = x0 + (o.w - .04) / nx - .02, y0 = .08 + y * (o.h - .12) / ny, y1 = y0 + (o.h - .12) / ny - .02;
      if (r.Chance(.12)) { Bar(i, q, x0, y0, 0, x1, y1, .003, false, 16); const Base h = q.On(x0, 0, .003).Turned(r.Range(.9, 1.9)); Bar(d, h, 0, y0, 0, x1 - x0, y1, .014, true, 0); continue; }
      Paint(d, Line(), r.Range(.8, 1.0));
      Bar(d, q, x0, y0, 0, x1, y1, .014, true, 16);
      Bar(m, q, x1 - .07, y0 + .16, .014, x1 - .03, y0 + .22, .024, false, 16);
    }
  }
  void Basin_() {
    Writer g = Of(Surface::Gloss, {.82f, .83f, .79f}), m = Of(Surface::Gloss, {.60f, .60f, .57f}), d = Of(Surface::Gloss, {.09f, .10f, .10f});
    const Base q = b.On(0, .80, .02);
    Lathe(g, q, {{.03, -.16}, {.16, -.14}, {.235, -.02}, {.245, .02}, {.235, .035}, {.21, .03}, {.17, -.06}, {.03, -.10}}, 18);
    Disc(d, q.At(0, -.098, 0), {0, 1, 0}, .03, 10);
    Tube(m, b.At(0, .82, .19), b.At(0, .96, .17), .012, .012, 8);
    Tube(m, b.At(0, .96, .17), b.At(0, .94, .06), .011, .010, 8);
    Tube(m, b.At(0, .64, .04), b.At(0, .42, .20), .018, .018, 8);
    Bar(g, b, -.27, .78, .16, .27, .86, v, false, 0);
    BlindMirror(p, Fore(0, 1.52, -v + .01), .46, .60, {.55f, .54f, .50f});
  }
  void Stall_() {
    static const Tint c[] = {{.28f, .37f, .33f}, {.52f, .46f, .34f}};
    Writer w = Of(Surface::Gloss, c[static_cast<int>(Hash01(std::floor(o.x / 20), std::floor(o.z / 20), 1225) * 2)]), g = Of(Surface::Gloss, {.84f, .84f, .79f}), m = Of(Surface::Metal, {.56f, .56f, .53f});
    for (double x : {-u, u - .03}) Bar(w, b, x, .15, -v, x + .03, o.h, v, true, 0);
    for (double x : {-u + .12, u - .12}) Bar(w, b, std::min(x, x < 0 ? -u : u), .15, -v, std::max(x, x < 0 ? -u : u), o.h, -v + .03, true, 0);
    // its door, ajar
    const double t = r.Chance(.35) ? 0 : r.Range(.3, 1.4);
    const Base q = b.On(-u + .12, 0, -v + .03).Turned(t);
    Bar(w, q, .005, .18, -.03, o.w - .245, o.h - .06, 0, true, 0);
    Bar(m, q, o.w - .33, 1.0, -.05, o.w - .28, 1.05, .02, false, 0);
    Lathe(g, b.On(0, 0, v - .42), {{.12, 0}, {.11, .05}, {.10, .20}, {.19, .36}, {.20, .39}, {.15, .40}, {.11, .30}}, 16);
    Bar(g, b, -.19, .40, v - .20, .19, .78, v - .02, false, 0);
  }
  void Table_() {
    Writer w = Of(Surface::Wood, {.42f, .29f, .17f}), m = Of(Surface::Metal, {.30f, .31f, .30f});
    Bar(w, b, -u, o.h - .035, -v, u, o.h, v, false, 0);
    for (double x : {-u + .05, u - .05}) for (double z : {-v + .05, v - .05}) Tube(m, b.At(x, 0, z), b.At(x, o.h - .03, z), .016, .016, 7);
    if (r.Chance(.6)) { const Base q = b.On(r.Range(-u * .5, u * .5), o.h, 0); PaperPile(p, q, .05, r); }
    if (r.Chance(.5)) { Writer c = Of(Surface::Gloss, {.70f, .68f, .60f}); Lathe(c, b.On(u * .5, o.h, -v * .3), {{0, 0}, {.034, 0}, {.040, .085}, {.036, .085}, {.030, .01}}, 12); }
  }
  /** Lines and stops, and no name at any of them. */
  static void LineMap(Piece& p, const Base& q, double w, double h, Rng& r) {
    Writer s = mesh::Of(p, Surface::Gloss, {.84f, .83f, .76f}), d = mesh::Of(p, Surface::Gloss, {.08f, .08f, .08f}), k = mesh::Of(p, Surface::Gloss, {.88f, .87f, .82f});
    Bar(s, q, -w, -h, 0, w, h, .006, false, 16);
    for (int n = 0; n < 5; ++n) {
      Writer l = mesh::Of(p, Surface::Gloss, kLines[n]);
      double x = -w * .9, y = h * r.Range(-.8, .8);
      const double z = .0075 + n * .0012;
      while (x < w * .88) {
        const double dx = w * r.Range(.25, .6), x2 = std::min(w * .9, x + dx), y2 = std::max(-h * .85, std::min(h * .85, y + (r.Int(3) - 1) * (x2 - x) * .6));
        const double len = std::hypot(x2 - x, y2 - y);
        const Base e = q.On(x, y, 0).Roll(std::atan2(y2 - y, x2 - x));
        Bar(l, e, -.006, -.011, z - .001, len + .006, .011, z, false, 16);
        for (double t = .12; t < len; t += .19) { Disc(d, e.At(t, 0, z + .001), q.z, .019, 10); Disc(k, e.At(t, 0, z + .002), q.z, .012, 10); }
        x = x2; y = y2;
      }
    }
  }
  void Make() {
    bool solid = true, round = false;
    if (o.kind < 20) { PlantThing(out, o); return; }
    switch (o.kind) {
      case Bench: Bench_(); break;
      case Bin: Bin_(); round = true; break;
      case Booth: Booth_(); break;
      case Tickets: Tickets_(); break;
      case Gate: Gate_(); break;
      case Column: Column_(); round = o.w > .58; break;
      case Case: Case_(); break;
      case Board: Board_(); break;
      case Vending: Vending_(); break;
      case Coins: Coins_(); break;
      case Seats: Seats_(); break;
      case Basin: Basin_(); break;
      case Stall: Stall_(); break;
      case Table: Table_(); break;
      default: solid = false; break;
    }
    if (o.kind != Case && o.kind != Column && o.kind != Rope) parts::Mark(p, kStainShade, {o.x, .002, o.z}, b.Dir(u + .14, 0, 0), b.Dir(0, 0, v + .14), {0, 1, 0}, .5);
    if (solid) ThingSolid(out, o, round);
  }
};

} // namespace

void parts::StationThing(ChunkBuild& out, const plan::Prop& o, Tint line, const Tint* shell) { Maker(out, o, line, shell).Make(); }

void parts::TubeFitting(Piece& p, const plan::Lamp& l, double top, bool wide) {
  const Base b = Standing(l.x, l.z, l.turn).On(0, l.y, 0);
  const bool lit = l.power > 0;
  Writer c = Of(p, Surface::Gloss, {.74f, .73f, .67f}), t = W(p, lit ? Surface::TubeLens : Surface::Gloss);
  if (lit) t.r = static_cast<float>(std::min(1.0, .55 + .45 * l.power)); else Paint(t, {.44f, .45f, .42f});
  const double up = top - l.y, w = wide ? .30 : .11;
  if (up > .3) for (double x : {-.5, .5}) { Writer m = Of(p, Surface::Metal, {.36f, .36f, .34f}); Tube(m, b.At(x, .04, 0), b.At(x, up, 0), .008, .008, 5); }
  Bar(c, b, -.64, 0, -w, .64, up > .3 ? .05 : up, w, false, up > .3 ? 0 : 8);
  Bar(t, b, -.61, -.018, -w + .025, .61, 0, w - .025, false, 8);
}

namespace {

void OnTheWall(Piece& p, const Level& L, int storey, int side, const plan::Chunk& c) {
  const plan::Plan& m = L.storeys[storey].map;
  const plan::Side& s = m.sides[static_cast<size_t>(side)];
  const plan::Shape& o = m.shapes[static_cast<size_t>(s.shape)];
  if (s.y0 > 0 || o.kind == Doorway || o.kind == Tunnel || o.kind == metro::Tube || o.kind == Track || o.kind == Last || o.kind == Airport) return;
  WallSpace w(m, side);
  if (w.l < .7) return;
  Rng r(Hash(L.seed, static_cast<uint32_t>(side * 4 + storey), 1231));
  const Finish f = FinishOf(L, storey, o.kind, Mid(o));
  w.TakeThings(c.props);
  const bool ways = o.kind == metro::Passage || o.kind == Hall || o.kind == Concourse, back = o.kind == Staff || o.kind == Store;
  Wear age;
  age.damp = back ? .34 : .17; age.cracks = back ? .26 : .12; age.scuffs = .22; age.strong = back ? .6 : .42;
  age.gaps = f.wall == Surface::PeelPaint ? .16 : f.tiled ? .055 : 0;
  age.gap[0] = age.gap[1] = f.tiled ? kSheetTiles : kSheetBricks;
  age.from = .4; age.to = 1.9;
  age.bare = {.72f, .69f, .62f};
  Gaps(p, w, r, age);
  AgeWall(p, w, r, age);
  double t = 0;
  bool reel = false, bottle = false; // one to a wall
  if (ways) {
    const double y = o.kind == Hall ? 1.42 : 1.36;
    for (int k = std::max(1, static_cast<int>(w.l / 3.2)); k > 0; --k) {
      if (r.Chance(.26)) continue;
      const int what = r.Int(12);
      if (what < 6) { // frames in a row, most of them empty
        const int n = 1 + r.Int(3);
        for (int j = 0; j < n; ++j) if (w.Find(r, 1.0, y - .76, y + .76, &t, .4)) {
          const Base b = w.At(t, y);
          const Tint bar{.42f, .43f, .41f};
          const double luck = r();
          if (luck < .34) { Framed(p, b, .92, 1.38, .035, bar); Writer q = Of(p, Surface::Poster, {.80f, .76f, .66f}); const int cell = r.Int(kPosterCols * kPosterRows); Cell(q, b.At(0, 0, .012), b.Dir(.45, 0, 0), b.Dir(0, -.68, 0), b.z, cell, kPosterCols, kPosterRows, .98, .98); }
          else { Framed(p, b, .92, 1.38, .035, bar); static const Tint gone[] = {{.72f, .70f, .62f}, {.62f, .66f, .64f}, {.70f, .60f, .46f}, {.50f, .49f, .45f}}; Writer q = Of(p, Surface::Plaster, gone[r.Int(4)]); Bar(q, b, -.45, -.68, 0, .45, .68, .010, false, 16); if (luck > .8) Leaflet(p, b.On(r.Range(-.1, .1), r.Range(-.2, .2), .0125), kSheetTorn, 0, {.66f, .62f, .52f}); }
        }
      } else if (what == 6) { if (w.Find(r, 1.6, .85, 1.95, &t, .4)) { const Base b = w.At(t, 1.40); Framed(p, b, 1.5, .98, .035, {.42f, .43f, .41f}); Maker::LineMap(p, b.On(0, 0, .003), .73, .47, r); } }
      else if (what == 7) { if (!bottle && w.Find(r, .32, .85, 1.55, &t)) { bottle = true; Extinguisher(p, w.At(t, 1.15)); } }
      else if (what == 8) { if (!reel && r.Chance(.6) && w.Find(r, .74, .80, 1.56, &t)) { reel = true; HoseReel(p, w.At(t, 1.18), {.46f, .08f, .06f}); } }
      else if (what == 9) { const double vw = r.Range(.4, .7); if (w.Find(r, vw + .06, 2.18, 2.50, &t)) Vent(p, w.At(t, 2.34), vw, .26, {.46f, .47f, .44f}); }
      else if (what == 10) { if (w.Find(r, .5, 2.0, 2.5, &t, .4)) WallClock(p, w.At(t, 2.26), .19, {.20f, .20f, .19f}, r); }
      else if (w.Find(r, .36, 1.25, 1.75, &t)) Leaflet(p, w.At(t, 1.5, .004).Roll(r.Range(-.05, .05)), r.Chance(.5) ? kSheetNotice : kSheetRules, 0, {.86f, .84f, .76f});
    }
    return;
  }
  for (int k = std::max(1, static_cast<int>(w.l / 1.9)); k > 0; --k) {
    if (r.Chance(.24)) continue;
    const int what = r.Int(12);
    if (what <= 1) { const bool big = r.Chance(.4); const double bw = big ? .30 : .16, bh = big ? .40 : .20; if (w.Find(r, bw + .04, 1.35 - bh / 2, w.high - .03, &t)) JunctionBoxOn(p, w.At(t, 1.35), bw, bh, w.high - 1.35, r); }
    else if (what == 2) { if (!bottle && r.Chance(.5) && w.Find(r, .32, .85, 1.55, &t)) { bottle = true; Extinguisher(p, w.At(t, 1.15)); } }
    else if (what == 3) { const double vw = r.Range(.3, .6), y = w.high - .4; if (w.Find(r, vw + .06, y - .17, y + .17, &t)) Vent(p, w.At(t, y), vw, .26, {.40f, .41f, .39f}); }
    else if (what == 4) { if (w.Find(r, .36, 1.25, 1.75, &t)) Leaflet(p, w.At(t, 1.5, .004).Roll(r.Range(-.05, .05)), r.Chance(.5) ? kSheetHours : kSheetNotice, 0, {.86f, .84f, .76f}); }
    else if (what == 5) { if (back && w.Find(r, .32, 0, .34, &t)) Bucket(p, w.Foot(t, .02), {.34f, .36f, .36f}); }
    else if (what == 6) { if (w.Find(r, .5, 0, .5, &t)) { const double a = r.Range(.22, .3), b = r.Range(.2, .26), h = r.Range(.18, .3); Carton(p, w.Foot(t, .02), a, b, h, r); } }
    else if (what == 7) { const double bw = r.Range(.8, 1.3); if (back && w.Find(r, bw, 1.15, 1.85, &t)) ToolBoardOn(p, w.At(t, 1.5), bw, .64, r); }
    else if (what == 8) { const double bw = r.Range(.6, 1.0); if (w.Find(r, bw + .1, .72, 1.72, &t)) Hooks(p, w.At(t, 1.64), bw, {.42f, .30f, .18f}, .5, r); }
    else if (what == 9) { if (w.Find(r, .5, 1.75, 2.25, &t, .3)) WallClock(p, w.At(t, 2.0), .17, {.20f, .20f, .19f}, r); }
    else { if (w.Find(r, .80, 1.12, 1.84, &t)) NoticeBoard(p, w.At(t, 1.48), .72, .56, {.42f, .30f, .18f}, {.46f, .33f, .19f}, r, {kSheetNotice, kSheetNote, kSheetPlan, kSheetHours, kSheetRules}); }
  }
}

/** A box of light over the way, that says nothing but which line. */
void Sign(Piece& p, const Level& L, const metro::Hanging& s) {
  const plan::Plan& m = L.storeys[s.storey].map;
  const double top = m.HeightAt(s.at), y = std::min(top - .32, 2.72);
  const Base b = Standing(s.at.x, s.at.z, s.turn).On(0, y, 0);
  Writer c = Of(p, Surface::Gloss, {.16f, .16f, .15f}), l = Of(p, Surface::Gloss, kLines[s.tone]), r = Of(p, Surface::Metal, {.36f, .36f, .34f});
  Bar(c, b, -1.05, -.17, -.09, 1.05, .17, .09, false, 0);
  for (double x : {-.8, .8}) Tube(r, b.At(x, .17, 0), b.At(x, top - y, 0), .012, .012, 6);
  for (double z : {-1.0, 1.0}) {
    Base q = b.On(0, 0, z * .09);
    if (z < 0) { q.x = b.Dir(-1, 0, 0); q.z = b.Dir(0, 0, -1); }
    Writer g = Of(p, Surface::WindowGlass, {.52f, .52f, .47f});
    Bar(g, q, -.72, -.13, 0, 1.01, .13, .006, false, 16);
    Bar(l, q, -1.01, -.13, 0, -.76, .13, .008, false, 16);
  }
}

/** The last passage is newer than all the rest: panels, a rail to each side, and nothing on its walls. */
void LastWay(Piece& p, const Level& L) {
  const P2 u{std::cos(L.lastTurn), std::sin(L.lastTurn)}, v = plan::Left(u);
  const double l = plan::Dot(L.airport - L.last, u) - 16;
  Writer j = Of(p, Surface::Metal, {.60f, .61f, .61f}), m = Of(p, Surface::Metal, {.68f, .69f, .69f}), g = Of(p, Surface::WindowGlass, {.80f, .95f, 1.f});
  for (double e : {-1.0, 1.0}) {
    const Base b = parts::Hanging(L.last + u * (l / 2) + v * (e * 2), 0, v * -e);
    for (double x = -l / 2 + 2.4; x < l / 2 - .5; x += 2.4) Bar(j, b, x - .012, .16, 0, x + .012, 3.0, .006, true, 16 | 4 | 8);
    for (double y : {1.05, 2.30}) Bar(j, b, -l / 2, y - .006, 0, l / 2, y + .006, .005, false, 16);
    Bar(j, b, -l / 2, 0, 0, l / 2, .16, .02, false, 16 | 4);
    Bar(g, b, -l / 2, .165, .002, l / 2, .19, .018, false, 16);
    Tube(m, b.At(-l / 2 + .4, .92, .09), b.At(l / 2 - .4, .92, .09), .021, .021, 10);
    for (double x = -l / 2 + 1; x < l / 2; x += 2.4) { Tube(m, b.At(x, .92, .09), b.At(x, .86, .0), .010, .010, 6); }
  }
}

/** The gates that stand open in a row in the last hall: how far from its middle, how far apart. */
constexpr double kOpenGate = 5, kOpenGateStep = 1.7;

/** One of them: its wings are drawn in, its light says go. One comes from its -x. */
void OpenGate(Piece& p, const Base& b) {
  constexpr double kLong = .8, kThick = .13, kHigh = 1.0;
  Writer w = Of(p, Surface::Gloss, {.76f, .77f, .76f}), m = Of(p, Surface::Metal, {.58f, .59f, .59f}), d = Of(p, Surface::Gloss, {.055f, .06f, .065f}), go = Of(p, Surface::WindowGlass, {.20f, 1.f, .42f}), g = Of(p, Surface::Glass, {.80f, .88f, .87f});
  Bar(m, b, -kLong + .02, 0, -kThick + .012, kLong - .02, .07, kThick - .012, false, 8);
  Soft(w, b, -kLong, .07, -kThick, kLong, kHigh, kThick, .035);
  Bar(w, b, -kLong + .04, .068, -kThick + .035, kLong - .04, .074, kThick - .035, false, 8); // seen from below nothing is open
  // a dark band round its shoulders with the light in it, and what covers its works
  for (double e : {-1.0, 1.0}) {
    const double z = e * kThick, to = z + e * .0015, up = z + e * .0028;
    Bar(d, b, -kLong + .06, .80, std::min(z, to), kLong - .06, .90, std::max(z, to), false, 0);
    Bar(go, b, -kLong + .10, .846, std::min(to, up), -.12, .856, std::max(to, up), false, 0);
    for (double x : {-.34, .34}) Bar(d, b, x - .0015, .12, std::min(z, z + e * .0006), x + .0015, .77, std::max(z, z + e * .0006), false, 0);
    // the slit its wing has gone into, and the edge of the wing
    Bar(d, b, -.014, .20, std::min(z, z + e * .0008), .014, .78, std::max(z, z + e * .0008), false, 0);
    Bar(g, b, -.005, .22, std::min(z, z + e * .034), .005, .76, std::max(z, z + e * .034), false, 0);
  }
  // the reader, tipped towards whoever comes, and the sign at its end
  const Base q = b.On(-.50, kHigh, 0);
  Bar(m, q, -.10, -.002, -.085, .10, .012, .085, false, 4);
  Bar(d, q, -.088, .012, -.074, .088, .015, .074, false, 4);
  for (double e : {-.022, .022}) Bar(go, q, e - .004, .015, -.03, e + .004, .0165, .03, false, 4);
  Bar(d, b, -kLong - .0015, .62, -.075, -kLong, .77, .075, false, 0);
  { // go: an arrow
    const double x = -kLong - .0022, y = .695;
    const V3 head[4] = {b.At(x, y + .045, -.002), b.At(x, y + .045, .002), b.At(x, y, .045), b.At(x, y, -.045)};
    parts::Face(go, head, b.Dir(-1, 0, 0), {0, 0, 1, 0, 1, 1, 0, 1}, {1, 1, 1, 1});
    Bar(go, b, x, y - .045, -.016, x + .0004, y, .016, false, 2);
  }
}

/** Where the last passage ends: light, and a wall of glass with nothing behind it. */
void AirportEnd(Piece& p, const Level& L) {
  const P2 u{std::cos(L.lastTurn), std::sin(L.lastTurn)}, v = plan::Left(u);
  const P2 end = L.airport + u * 16;
  const Base b = parts::Hanging(end, 0, u * -1);
  Writer m = Of(p, Surface::Metal, {.70f, .71f, .71f}), g = Of(p, Surface::WindowGlass, {1.f, 1.f, .99f});
  Bar(g, b, -8.8, .35, .02, 8.8, 5.0, .04, false, 16);
  for (int k = 0; k <= 8; ++k) Bar(m, b, -8.8 + k * 2.2 - .05, .3, .02, -8.8 + k * 2.2 + .05, 5.05, .16, true, 16);
  for (double y : {.3, 2.6, 5.0}) Bar(m, b, -8.85, y - .05, .02, 8.85, y + .05, .14, false, 16);
  for (int k = -4; k <= 4; ++k) { const P2 q = L.airport - u * kOpenGate + v * (k * kOpenGateStep); OpenGate(p, Standing(q.x, q.z, L.lastTurn)); }
}

} // namespace

ChunkBuild BuildMetroChunk(const Level& L, int storey, int chunk) {
  ChunkBuild out;
  out.chunk = chunk;
  const Storey& st = L.storeys[storey];
  const plan::Plan& m = st.map;
  const plan::Chunk& c = m.chunks[static_cast<size_t>(chunk)];
  Rng r(Hash(L.seed, static_cast<uint32_t>(chunk * 4 + storey), 1232));
  for (int k : c.shapes) {
    const plan::Shape& s = m.shapes[static_cast<size_t>(k)];
    if (s.solid) continue;
    const P2 at = Mid(s);
    const Finish f = FinishOf(L, storey, s.kind, at);
    const bool deep = s.kind == Track || s.kind == Tunnel;
    double turn = st.turn;
    if (s.p.size() == 4) { P2 e = s.p[1] - s.p[0]; if (plan::Length(s.p[3] - s.p[0]) > plan::Length(e)) e = s.p[3] - s.p[0]; turn = std::atan2(e.z, e.x); }
    LayFlat(out.main, m, k, false, {f.floor, f.ground, deep ? .7f : .22f}, {f.over, f.lid, .3f}, turn, nullptr, deep ? kBed : 0);
    if (s.kind == Doorway || deep || s.kind == Airport || s.kind == Last) continue;
    const bool ways = s.kind == metro::Passage || s.kind == Hall || s.kind == Concourse;
    AgeFloor(out.main, m, k, ways ? 17 : 13, .6);
    AgeCeiling(out.main, m, k, ways ? 34 : 24, .45);
    Litter(out.main, m, k, ways ? 34 : 18, {kSheetNews, kSheetCrumpled, kSheetReceipt, kSheetCard, kSheetNote, kSheetTag}, 1233);
    if (s.kind == metro::Passage && r.Chance(.10)) { const P2 e = plan::Unit(s.p[1] - s.p[0]); if (m.TopAt(at) == k && m.Clear(at, 1) > .5) DrainAt(out.main, at, std::atan2(e.z, e.x), .5, .24); }
  }
  for (int k : c.sides) {
    const plan::Side& s = m.sides[static_cast<size_t>(k)];
    if (Open(L, storey, s)) continue;
    const plan::Shape& o = m.shapes[static_cast<size_t>(s.shape)];
    const bool deep = o.kind == Track || o.kind == Tunnel;
    const Finish f = FinishOf(L, storey, o.kind, Mid(o));
    WallLook look = LookOf(f, o.height, deep ? kBed : 0);
    if (o.kind == Tunnel) { // the far end of what one sees of it
      bool end = false;
      for (size_t h = 1; h < L.halls.size(); ++h) end = end || (std::fabs(std::fabs(L.halls[h].Of((s.a + s.b) * .5).x) - L.halls[h].half - 10) < .05);
      if (end) look.courses = {{99, Surface::HoleDark, {1, 1, 1}}};
    }
    DressWall(out, m, k, look, {}, false);
    if (s.y0 <= 0) OnTheWall(out.main, L, storey, k, c);
  }
  for (int k : c.props) StationThing(out, m.props[static_cast<size_t>(k)], kLines[ToneAt(L, {m.props[static_cast<size_t>(k)].x, m.props[static_cast<size_t>(k)].z})]);
  for (int k : c.lamps) { const plan::Lamp& l = m.lamps[static_cast<size_t>(k)]; const int kind = m.shapes[static_cast<size_t>(m.TopAt({l.x, l.z}))].kind; TubeFitting(out.main, l, m.HeightAt({l.x, l.z}), kind == Concourse || kind == Airport || kind == Last || kind == Waiting); }
  const auto Mine = [&](P2 q) { const int k = m.TopAt(q); return k >= 0 && m.ChunkOf(k) == chunk; };
  for (const metro::Hanging& s : L.signs) if (s.storey == storey && Mine(s.at)) Sign(out.main, L, s);
  if (storey == 1 && Mine(L.airport)) AirportEnd(out.main, L);
  if (storey == 1 && Mine(L.last + P2{std::cos(L.lastTurn), std::sin(L.lastTurn)} * 20)) LastWay(out.main, L);
  // ---- the edges of the platforms
  if (storey == 0) for (size_t h = 0; h < L.halls.size(); ++h) {
    const Platform& f = L.halls[h];
    const int n = static_cast<int>(std::lround(f.half * 2 / 3));
    for (int e = 0; e < (f.both ? 2 : 1); ++e) for (int k = 0; k < n; ++k) {
      const double u0 = -f.half + 2 * f.half * k / n, u1 = -f.half + 2 * f.half * (k + 1) / n, z = (e ? 1 : -1) * f.deep / 2;
      if (!Mine(f.At((u0 + u1) / 2, z * .98))) continue;
      const P2 at = f.At((u0 + u1) / 2, z);
      const Base b = parts::Hanging(at, 0, f.V() * (e ? 1.0 : -1.0), (u0 + u1) / 2);
      const double l = (u1 - u0) / 2;
      Writer s = Of(out.main, Surface::ConcreteWall, {.36f, .35f, .31f}), w = Of(out.main, Surface::Paving, {.70f, .69f, .63f}), y = Of(out.main, Surface::Paving, {.74f, .56f, .12f});
      Bar(s, b, -l, kBed, -.05, l, -.08, 0, false, 1 | 2 | 4 | 8 | 16);
      Bar(w, b, -l, -.08, -.42, l, .006, .03, false, 1 | 2 | 16);
      Bar(y, b, -l, 0, -.86, l, .008, -.46, false, 1 | 2 | 4);
      for (int j = 0; j < 14; ++j) for (int i = 0; i < 2; ++i) { const double x = -l + (j + .5) * 2 * l / 14, q = -.76 + i * .20; Paint(y, {.74f, .56f, .12f}, .82); Disc(y, b.At(x, .0095, q), {0, 1, 0}, .05, 8); Paint(y, {.74f, .56f, .12f}); }
    }
  }
  return out;
}

// ---------------------------------------------------------------------------------------------------- stairs

namespace {
/** Where lamps hang over the stairs: along them, under the ceiling. */
constexpr double kStairLamps[] = {2.4, 5.6, 8.9};
double LidAt(double u) { // straight over the flights, level over the landing
  const double a = kStub, f = 14 * kTread, b = a + f + kRest;
  const double half = 15 * kRiser;
  if (u < a) return 2.5;
  if (u < a + f) return 2.5 + half * (u - a) / f;
  if (u < b) return 2.5 + half;
  if (u < b + f) return 2.5 + half + (kUp - half) * (u - b) / f;
  return kUp + 2.5;
}
}

Piece BuildMetroStairs(const Level& L, int index) {
  const Stairs& s = L.stairs[static_cast<size_t>(index)];
  StairsLook look;
  look.band = kLines[ToneAt(L, s.At(kStairsLong / 2, 0))];
  return StairsPiece(s, look, Hash(L.seed, static_cast<uint32_t>(index), 1234));
}

Piece parts::StairsPiece(const Stairs& s, const StairsLook& look, uint32_t salt) {
  Piece p;
  Rng r(salt);
  const Base b = Standing(s.foot.x, s.foot.z, s.turn, Hash01(s.foot.x, s.foot.z, 1235) * 7);
  const double w = s.wide / 2;
  Writer t = Of(p, look.wall, look.glaze), l = Of(p, look.wall, look.band), c = Of(p, Surface::Plaster, look.lid), st = Of(p, Surface::Terrazzo, look.step), m = Of(p, Surface::Metal, {.52f, .52f, .50f}), dark = Of(p, Surface::CarTrim, {.07f, .07f, .07f});
  // ---- steps
  double u = kStub;
  for (int k = 1; k <= kRisers; ++k) {
    const double next = k == 15 ? u + kRest : k == kRisers ? kStairsLong - kStub : u + kTread, y = k * kRiser;
    if (s.still) {
      Writer g = Of(p, Surface::Metal, {.44f, .44f, .42f});
      Bar(g, b, u, y - kRiser, -w + .30, next, y, w - .30, false, 1 * 0 | 2 | 4 | 16 | 32);
      for (int q = 0; q < 14; ++q) { const double z = -w + .34 + q * (s.wide - .68) / 14; Bar(dark, b, u + .02, y, z, next - .01, y + .002, z + (s.wide - .68) / 28, false, 4); }
      Writer e = Of(p, Surface::Gloss, {.72f, .55f, .12f});
      Bar(e, b, u, y, -w + .30, u + .03, y + .004, w - .30, false, 4);
    } else {
      Bar(st, b, u, y - kRiser, -w, next, y, w, false, 2 | 4 | 16 | 32);
      Writer e = Of(p, Surface::Gloss, {.15f, .15f, .14f});
      Bar(e, b, u - .012, y - .03, -w, u + .05, y + .003, w, false, 2 | 16 | 32);
    }
    u = next;
  }
  // ---- walls in upright strips, and the ceiling over them
  const int n = 26;
  for (int k = 0; k < n; ++k) {
    const double a = kStub + (kStairsLong - 2 * kStub) * k / n, e = kStub + (kStairsLong - 2 * kStub) * (k + 1) / n;
    const auto foot = [&](double x) { const double f = 14 * kTread, half = 15 * kRiser; const double q = x - kStub; return q < f ? half * q / f : q < f + kRest ? half : half + half * (q - f - kRest) / f; };
    const double fa = foot(a), fe = foot(e), la = LidAt(a), le = LidAt(e);
    for (double z : {-1.0, 1.0}) {
      const auto strip = [&](Writer& q, double y0, double y1) { // heights above the steps
        const auto At = [&](double x, double f, double h, double lid) { return b.At(x, std::min(lid, f + h), z * w); };
        const V3 v[4] = {At(a, fa, y0, la), At(e, fe, y0, le), At(e, fe, y1, le), At(a, fa, y1, la)};
        Face(q, v, b.Dir(0, 0, -z), {a, -fa - y0, e, -fe - y0, e, -fe - y1, a, -fa - y1}, {1, 1, 1, 1});
      };
      strip(t, -.2, 1.12); strip(l, 1.12, 1.27); strip(t, 1.27, 2.6);
    }
    const V3 v[4] = {b.At(a, la, -w), b.At(e, le, -w), b.At(e, le, w), b.At(a, la, w)};
    Face(c, v, b.Dir(le - la > 1e-6 ? .45 : 0, -.9, 0), {a, -w, e, -w, e, w, a, w}, {1, 1, 1, 1});
  }
  // ---- what one holds on to
  const double f = 14 * kTread, half = 15 * kRiser;
  const double us[] = {kStub - .3, kStub, kStub + f, kStub + f + kRest, kStub + 2 * f + kRest, kStairsLong - .1}, ys[] = {0, 0, half, half, kUp, kUp};
  if (s.still) for (double z : {-1.0, 1.0}) {
    Writer pan = Of(p, Surface::Metal, {.60f, .60f, .57f});
    for (int k = 0; k < 5; ++k) {
      const V3 a = b.At(us[k], ys[k] + .92, z * (w - .16)), e = b.At(us[k + 1], ys[k + 1] + .92, z * (w - .16));
      Tube(dark, a, e, .035, .035, 9);
      for (double q : {w - .30, w - .02}) { const V3 v[4] = {b.At(us[k], ys[k] - .1, z * q), b.At(us[k + 1], ys[k + 1] - .1, z * q), b.At(us[k + 1], ys[k + 1] + .88, z * q), b.At(us[k], ys[k] + .88, z * q)}; if (q < w - .1) Face(pan, v, b.Dir(0, 0, -z), {us[k], 0, us[k + 1], 0, us[k + 1], 1, us[k], 1}, {1, 1, 1, 1}); }
      const V3 v[4] = {b.At(us[k], ys[k] + .88, z * (w - .30)), b.At(us[k + 1], ys[k + 1] + .88, z * (w - .30)), b.At(us[k + 1], ys[k + 1] + .88, z * w), b.At(us[k], ys[k] + .88, z * w)};
      Face(pan, v, b.Dir(0, 1, 0), {us[k], 0, us[k + 1], 0, us[k + 1], .3, us[k], .3}, {1, 1, 1, 1});
    }
  } else for (double z : {-w + .07, 0.0, w - .07}) {
    if (z == 0.0 && s.wide < 2.5) continue;
    for (int k = 0; k < 5; ++k) { const V3 a = b.At(us[k], ys[k] + .90, z), e = b.At(us[k + 1], ys[k + 1] + .90, z); Tube(m, a, e, .021, .021, 9); Ball(m, e, .021, 8, 5); }
    for (int k = 0; k < 5; ++k) for (double q = .5; q < 1; q += 1) { const double x = us[k] + (us[k + 1] - us[k]) * q, y = ys[k] + (ys[k + 1] - ys[k]) * q; if (z == 0.0) Tube(m, b.At(x, y - .05, z), b.At(x, y + .90, z), .017, .017, 7); else Tube(m, b.At(x, y + .90, z), b.At(x, y + .84, z > 0 ? w : -w), .010, .010, 6); }
  }
  // ---- lamps along the ceiling
  for (double x : kStairLamps) {
    const double y = LidAt(x) - .02, lean = std::atan2(LidAt(x + .5) - LidAt(x - .5), 1);
    const Base q = b.On(x, y, 0).Roll(lean);
    Writer g = Of(p, Surface::Gloss, {.74f, .73f, .67f}), e = W(p, Surface::TubeLens);
    Bar(g, q, -.55, -.07, -.11, .55, .03, .11, false, 8);
    Bar(e, q, -.52, -.09, -.085, .52, -.07, .085, false, 8);
  }
  // frames on the wall, going up with it
  for (double z : {-1.0, 1.0}) for (double x : {1.9, 3.6, 7.6, 9.2}) {
    if (r.Chance(.4)) continue;
    const double y = LidAt(x) - 2.5 + 1.72;
    Base q = b.On(x, y, z * w);
    if (z > 0) { q.x = b.Dir(-1, 0, 0); q.z = b.Dir(0, 0, -1); }
    Framed(p, q, .52, .72, .025, {.42f, .43f, .41f});
    static const Tint gone[] = {{.72f, .70f, .62f}, {.62f, .66f, .64f}, {.70f, .60f, .46f}, {.50f, .49f, .45f}};
    Writer h = Of(p, Surface::Plaster, gone[r.Int(4)]);
    Bar(h, q, -.25, -.35, 0, .25, .35, .010, false, 16);
  }
  return p;
}

// ---------------------------------------------------------------------------------------------------- light

void parts::StairsLight(const Stairs& s, glow::Field& out, double candela, glow::V3 white) {
  const Frame f(s.foot.x, s.foot.z, s.turn);
  std::vector<yr::Upright> all;
  StairsSolids(s, all);
  for (size_t k = 0; k < all.size(); ++k) out.Add(all[k], k < 2 ? glow::V3{.58, .58, .52} : glow::V3{.38, .37, .33});
  for (int k = 0; k < 12; ++k) { // the ceiling, in steps
    const double a = kStub + (kStairsLong - 2 * kStub) * k / 12, e = kStub + (kStairsLong - 2 * kStub) * (k + 1) / 12, y = std::max(LidAt(a), LidAt(e));
    const P2 q = s.At((a + e) / 2, 0);
    out.Add({q.x, q.z, s.turn, (e - a) / 2, s.wide / 2, y, y + .3}, {.5, .49, .44});
  }
  for (double x : kStairLamps) {
    glow::Source q;
    q.at = G(f.At(x, LidAt(x) - .14, 0));
    q.along = G(f.Dir(.5, 0, 0));
    q.power = white * candela;
    q.round = .4;
    q.reach = 10;
    out.lamps.push_back(q);
  }
}

void MetroLight(const Level& L, glow::Field& out) {
  constexpr double kCandela = 780;
  const glow::V3 white{1.0, .985, .90}, cold{.88, .98, 1.0};
  for (int s = 0; s < 2; ++s) {
    const plan::Plan& m = L.storeys[s].map;
    const double up = s * kUp;
    const glow::Walls walls(m, [&](const plan::Side& w) { return !Open(L, s, w); });
    for (size_t side = 0; side < m.sides.size(); ++side) {
      const plan::Side& w = m.sides[side];
      if (Open(L, s, w)) continue;
      const plan::Shape& o = m.shapes[static_cast<size_t>(w.shape)];
      const Finish f = FinishOf(L, s, o.kind, Mid(o));
      const double foot = o.kind == Track || o.kind == Tunnel ? kBed : 0;
      out.Add(walls.Of(side), up + (w.y0 > 0 ? w.y0 : foot - .1), up + w.y1 + .1, {(f.low.r * 2 + f.top.r) * .27, (f.low.g * 2 + f.top.g) * .27, (f.low.b * 2 + f.top.b) * .27});
    }
    for (size_t k = 0; k < m.shapes.size(); ++k) {
      const plan::Shape& o = m.shapes[k];
      if (o.solid) continue;
      const Finish f = FinishOf(L, s, o.kind, Mid(o));
      const double foot = o.kind == Track || o.kind == Tunnel ? kBed : 0;
      for (const plan::Poly& q : m.Showing(static_cast<int>(k))) { out.Add(q, up + o.height, up + o.height + .1, Tone(f.lid, .8)); out.Add(q, up + foot - .1, up + foot, Tone(f.ground, .7)); }
    }
    for (const plan::Prop& o : m.props) if (o.kind != Rope && o.kind != Case) {
      const double legs = o.kind == Table ? .84 : o.kind == Bench ? .6 : o.kind == Seats ? .4 : 0; // light goes by under it
      const double thin = o.kind == Bin || (o.kind == Column && o.w > .58) ? .34 : .43; // what is round stays round
      out.Add({o.x, o.z, o.turn, o.w * thin, o.d * thin, up + o.h * legs, up + o.h * .94}, {.30, .29, .25}, true);
    }
    for (const plan::Lamp& l : m.lamps) {
      if (l.power <= 0) continue;
      const int kind = m.shapes[static_cast<size_t>(m.TopAt({l.x, l.z}))].kind;
      glow::Source q;
      q.at = {l.x, up + l.y - .05, l.z};
      q.along = {std::cos(l.turn) * .58, 0, std::sin(l.turn) * .58};
      q.power = (kind == Last || kind == Airport ? cold : white) * (kCandela * l.power * (kind == Last ? .42 : kind == Airport ? .21 : 1));
      q.round = .4;
      q.reach = 10 + 3 * std::max(0.0, l.power - 1);
      out.lamps.push_back(q);
    }
  }
  for (const Stairs& s : L.stairs) StairsLight(s, out, kCandela * .95, white);
  // the trains that rush by: a wall that is never still, lit from within
  for (size_t h = 0; h < L.halls.size(); ++h) {
    const Platform& p = L.halls[h];
    for (int e = 0; e < (p.both ? 2 : 1); ++e) {
      const P2 q = p.At(0, p.Track(e));
      out.Add({q.x, q.z, p.turn, p.half + 9, kCarHalf + .1, -.2, kRoof - .1}, {.45, .45, .40});
      if (h) out.blocks.back().shine = {5, 4.9, 4.4};
    }
  }
  { // day, or something like it
    const P2 u{std::cos(L.lastTurn), std::sin(L.lastTurn)}, v = plan::Left(u);
    for (int k = -4; k <= 4; ++k) { const P2 q = L.airport - u * kOpenGate + v * (k * kOpenGateStep); out.Add({q.x, q.z, L.lastTurn, .77, .115, kUp, kUp + .97}, {.42, .43, .42}, true); }
    for (double x : {-6.6, -2.2, 2.2, 6.6}) for (double y : {1.4, 3.8}) { const P2 q = L.airport + u * 15.7 + v * x; glow::Source s; s.at = {q.x, kUp + y, q.z}; s.power = cold * 300.0; s.wide = .9; s.face = {-u.x, 0, -u.z}; s.round = .15; s.reach = 26; out.lamps.push_back(s); }
  }
  out.Finish();
}

} // namespace mesh
} // namespace yr
