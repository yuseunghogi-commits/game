#include "Mesh/YRSchoolMesh.h"

#include "YRFurniture.h"
#include "YRPlants.h"

namespace yr {
namespace mesh {

using namespace parts;
using plan::P2;
using school::Level;
using school::Thing;

namespace {

// ------------------------------------------------------------------ colours
constexpr Tint kWhite{.90f, .87f, .79f}, kPaper{.93f, .88f, .74f}, kIron{.085f, .095f, .09f}, kSlate{.046f, .062f, .054f}, kInk{.12f, .11f, .20f}, kStone{.52f, .49f, .43f}, kEnamel{.90f, .88f, .80f}, kSky{.6f, .6f, .6f};

/** What a wing is painted: the lower part of its walls, its doors, its corridor's tiles, its floorboards. */
struct Decor { Tint low, door, tile, board, wood; };
const Decor& DecorOf(const Level& L, int zone) {
  static const Decor all[] = {
      {{.44f, .55f, .44f}, {.30f, .40f, .33f}, {.95f, .90f, .80f}, {.72f, .52f, .34f}, {.52f, .33f, .18f}},  // sage
      {{.40f, .52f, .60f}, {.27f, .37f, .45f}, {.80f, .90f, .98f}, {.62f, .46f, .32f}, {.44f, .27f, .15f}},  // dusty blue
      {{.80f, .62f, .36f}, {.46f, .27f, .15f}, {1.0f, .86f, .66f}, {.78f, .56f, .34f}, {.56f, .36f, .19f}},  // ochre
      {{.68f, .41f, .34f}, {.40f, .20f, .16f}, {.98f, .80f, .72f}, {.66f, .44f, .30f}, {.40f, .22f, .13f}},  // brick
      {{.60f, .53f, .41f}, {.42f, .36f, .27f}, {.88f, .88f, .80f}, {.58f, .47f, .36f}, {.36f, .24f, .15f}}}; // umber
  return all[zone >= 0 ? L.zones[static_cast<size_t>(zone)].look % 5 : 0];
}
Tint Near(Tint t, double by) { const auto c = [&](float v) { return static_cast<float>(std::min(1.0, v * by)); }; return {c(t.r), c(t.g), c(t.b)}; }

struct Finish { WallLook wall; Coat under, over; };
Finish FinishOf(const Level& L, int shape) {
  const plan::Shape& s = L.map.shapes[static_cast<size_t>(shape)];
  const Decor& d = DecorOf(L, s.kind == school::Folded ? -1 : s.zone);
  // no two rooms were painted in the same year
  const auto H = [&](uint32_t salt) { return s.kind == school::Folded || s.kind == school::Hall ? .5 : Hash01(shape, s.zone, salt); };
  const double age = .90 + .16 * H(41);
  Finish f;
  WallLook& w = f.wall;
  w.lowT = Near(d.low, age);
  w.midT = {static_cast<float>(kWhite.r * (.95 + .05 * H(42))), static_cast<float>(kWhite.g * (.94 + .06 * H(43))), static_cast<float>(kWhite.b * (.86 + .14 * H(44)))};
  w.band = 1.25;
  w.rail = .035;
  w.skirt = .14;
  w.trim = Near(d.wood, .9);
  w.top = {.90f, .88f, .82f};
  f.under = {Surface::Parquet, Near(d.board, .9 + .2 * H(45))};
  f.over = {Surface::Plaster, {.86f, .84f, .77f}};
  switch (s.kind) {
    case school::Hall: f.under = {Surface::FloorTile, d.tile}; w.cornice = .09; break;
    case school::Folded: f.under = {Surface::FloorTile, d.tile}; break;
    case school::Class: case school::Odd:
      if (H(46) < .34) f.under = {Surface::Timber, Near(d.board, 1.05)};
      if (H(47) < .16) w.lowT = w.midT;                                                 // white all over
      else if (H(47) < .30) { w.low = Surface::Panelling; w.lowT = d.wood; w.band = kPanelHigh; } // boarded
      else if (H(47) < .42) { w.lowT = Near(DecorOf(L, -1).low, age); }                    // left over from another wing
      w.cornice = H(48) < .4 ? .10 : 0;
      break;
    case school::Store: f.under = {Surface::Timber, Near(d.board, .8)}; w.lowT = w.midT = Near(w.midT, .86); w.rail = 0; break;
    case school::Staff: case school::Library: case school::Assembly: w.low = Surface::Panelling; w.lowT = d.wood; w.band = kPanelHigh; w.cornice = .14; break;
    case school::Clock: w.lowT = {.34f, .30f, .25f}; w.cornice = 0; f.under = {Surface::Timber, {.50f, .40f, .30f}}; break;
    case school::Gym: w.band = 1.9; f.under = {Surface::Parquet, {.86f, .64f, .40f}}; break;
    case school::Yard:
      w.lowT = {.56f, .50f, .42f}; w.midT = {.86f, .80f, .68f}; w.band = .8; w.rail = 0; w.skirt = 0; w.trim = kStone;
      f.under = {Surface::Ground, {.80f, .77f, .70f}};
      f.over = {Surface::WindowGlass, kSky};
      break;
    case school::Doorway:
      w.low = Surface::Wood; w.lowT = w.midT = Near(d.door, 1.1); w.mid = Surface::Plaster; w.upright = true; w.rail = w.skirt = 0; w.band = 2.2;
      f.under = {Surface::Wood, Near(d.wood, .8)}; f.over = {Surface::Wood, Near(d.door, 1.1)};
      break;
    case school::WayOut: w.lowT = w.midT = {.94f, .94f, .92f}; w.rail = w.skirt = 0; f.under = {Surface::Plaster, {.80f, .80f, .78f}}; f.over = {Surface::Plaster, {.94f, .94f, .92f}}; break;
    default: break;
  }
  return f;
}

// ------------------------------------------------------------------ sunlight
/** Writes how whatever was added since the last call lies to the windows of its room. */
struct Tagger {
  Piece& p;
  const Level& L;
  std::array<size_t, kSurfaces> done{};
  void To(int shape) {
    const int k = shape >= 0 ? L.windowOf[static_cast<size_t>(shape)] : -1;
    const school::Window* w = k >= 0 && L.windows[static_cast<size_t>(k)].sun ? &L.windows[static_cast<size_t>(k)] : nullptr;
    // what stands across the corner of a slanting doorway may reach behind the windows
    if (w) for (size_t s = 0; s < done.size() && w; ++s) for (size_t v = done[s]; v < p.surf[s].Verts() && w; ++v) if (plan::Dot(P2{p.surf[s].pos[v * 3], p.surf[s].pos[v * 3 + 2]} - w->at, w->n) < -.2) w = nullptr;
    const double code = w ? SunCode(w->count, school::HeadOf(L.map.shapes[static_cast<size_t>(w->shape)].kind)) : 0;
    const P2 side = w ? plan::Left(w->n) : P2{};
    const bool yard = shape >= 0 && L.map.shapes[static_cast<size_t>(shape)].kind == school::Yard;
    for (size_t s = 0; s < done.size(); ++s) {
      Buffer& b = p.surf[s];
      for (size_t v = done[s]; v < b.Verts(); ++v) {
        if (b.sun.size() / 4 > v) continue; // it brought its own
        if (!w) { b.sun.insert(b.sun.end(), {0.f, 0.f, yard ? static_cast<float>(kOpenSky) : 0.f, 0.f}); continue; }
        const P2 q = P2{b.pos[v * 3], b.pos[v * 3 + 2]} - w->at;
        for (double x : {plan::Dot(q, side), plan::Dot(q, w->n), w->n.x * code, w->n.z * code}) b.sun.push_back(static_cast<float>(x));
      }
      done[s] = b.Verts();
    }
  }
};

// ------------------------------------------------------------------ windows
constexpr double kDeepIn = .075, kUpper = 4.35, kUpperHead = 6.15; // m the panes lie in the wall; the upper row of a yard
std::vector<WallHole> HolesOf(const Level& L, const plan::Side& s) {
  std::vector<WallHole> out;
  if (s.y0 > 0) return out;
  const P2 e = plan::Unit(s.b - s.a);
  const double l = plan::Length(s.b - s.a);
  for (int k : L.dressing[static_cast<size_t>(L.map.ChunkOf(s.shape))].windows) {
    const school::Window& w = L.windows[static_cast<size_t>(k)];
    const double t = plan::Dot(w.at - s.a, e);
    if (w.shape != s.shape || plan::Dot(w.n, s.n) < .9999 || std::abs(plan::Dot(w.at - s.a, s.n)) > 1e-4 || t < 0 || t > l) continue;
    const int kind = L.map.shapes[static_cast<size_t>(s.shape)].kind;
    for (int i = 0; i < w.count; ++i) {
      const double m = t + (i - (w.count - 1) / 2.0) * school::kPitch, a = m - school::kPane / 2, b = m + school::kPane / 2;
      out.push_back({a, b, school::kSill, school::HeadOf(kind)});
      if (kind == school::Yard) out.push_back({a, b, kUpper, kUpperHead});
    }
  }
  std::sort(out.begin(), out.end(), [](const WallHole& a, const WallHole& b) { return a.t0 < b.t0; });
  return out;
}

void Shutter(Piece& p, const Base& b, double x0, double x1, double y0, double y1, Tint t) {
  Writer w = W(p, Surface::Wood), s = W(p, Surface::Louvre);
  Paint(w, t);
  Paint(s, t);
  constexpr double r = .042;
  for (double z : {.004, .036}) { // two leaves folded on each other; the back one shows its edge
    if (z < .03) { Bar(w, b, x0, y0, z, x1, y1, z + .026, true, 16 | 32); continue; }
    Bar(w, b, x0, y0, z, x0 + r, y1, z + .028, true, 16);
    Bar(w, b, x1 - r, y0, z, x1, y1, z + .028, true, 16);
    for (double y : {y0, (y0 + y1) / 2 - r / 2, y1 - r}) Bar(w, b, x0 + r, y, z, x1 - r, y + r, z + .026, false, 1 | 2 | 16);
    const double in = z + .012, off = b.off;
    for (int k = 0; k < 2; ++k) {
      const double a = k ? (y0 + y1) / 2 + r / 2 : y0 + r, c = k ? y1 - r : (y0 + y1) / 2 - r / 2;
      const V3 q[4] = {b.At(x0 + r, a, in), b.At(x1 - r, a, in), b.At(x1 - r, c, in), b.At(x0 + r, c, in)};
      const float one[4] = {1, 1, 1, 1};
      Face(s, q, b.z, {off + x0, -a, off + x1, -a, off + x1, -c, off + x0, -c}, one);
    }
  }
}

void WindowPiece(Piece& p, const Level& L, int index) {
  const school::Window& w = L.windows[static_cast<size_t>(index)];
  const plan::Shape& room = L.map.shapes[static_cast<size_t>(w.shape)];
  const Decor& d = DecorOf(L, room.zone);
  const bool yard = room.kind == school::Yard, day = L.windowOf[static_cast<size_t>(w.shape)] == index;
  const Base row = Hanging(w.at, 0, w.n, Hash01(w.at.x, w.at.z, 51) * 3);
  const double code = SunCode(w.count, school::HeadOf(room.kind));
  for (int level = 0; level < (yard ? 2 : 1); ++level) {
    const double y0 = level ? kUpper : school::kSill, y1 = level ? kUpperHead : school::HeadOf(room.kind);
    for (int i = 0; i < w.count; ++i) {
      const double m = (i - (w.count - 1) / 2.0) * school::kPitch, half = school::kPane / 2, high = y1 - y0;
      const Base b = row.On(m, 0, 0);
      const double chance = Hash01(b.o.x + level * 7, b.o.z, 52);
      Writer g = W(p, Surface::WindowGlass);
      g.a = day ? 1.f : 0.f;
      if (day) Paint(g, {1, 1, 1});
      else if (chance < .10) Paint(g, {.95f, .60f, .26f}, .8); // somebody is in there, or a lamp was left on
      else Paint(g, {.10f, .11f, .12f}, .5 + chance * .6);
      const V3 q[4] = {b.At(-half, y0, -kDeepIn), b.At(half, y0, -kDeepIn), b.At(half, y1, -kDeepIn), b.At(-half, y1, -kDeepIn)};
      const float one[4] = {1, 1, 1, 1};
      Face(g, q, b.z, {0, 1, 1, 1, 1, 0, 0, 0}, one);
      // a pane knows only which way it looks
      for (int k = 0; k < 4; ++k) for (double x : {0.0, -1.0, w.n.x * code, w.n.z * code}) g.b.sun.push_back(static_cast<float>(x));
      // what it is set in
      Writer r = W(p, Surface::Plaster);
      Paint(r, {.90f, .86f, .76f});
      const double z = -kDeepIn;
      const float in[4] = {.72f, .72f, 1, 1};
      Face(r, {b.At(-half, y0, z), b.At(-half, y1, z), b.At(-half, y1, 0), b.At(-half, y0, 0)}, b.x, {0, -y0, 0, -y1, .1, -y1, .1, -y0}, in);
      Face(r, {b.At(half, y0, z), b.At(half, y1, z), b.At(half, y1, 0), b.At(half, y0, 0)}, b.Dir(-1, 0, 0), {0, -y0, 0, -y1, .1, -y1, .1, -y0}, in);
      Face(r, {b.At(-half, y1, z), b.At(half, y1, z), b.At(half, y1, 0), b.At(-half, y1, 0)}, {0, -1, 0}, {-half, 0, half, 0, half, .1, -half, .1}, in);
      Face(r, {b.At(-half, y0, z), b.At(half, y0, z), b.At(half, y0, 0), b.At(-half, y0, 0)}, {0, 1, 0}, {-half, 0, half, 0, half, .1, -half, .1}, in);
      // bars: where the sun finds them too (school::SunThrough)
      Writer f = W(p, Surface::Wood);
      const Tint frame = yard ? Near(d.door, 1.2) : Tint{.78f, .74f, .62f};
      Paint(f, frame);
      Bar(f, b, -.03, y0, z, .03, y1, z + .034, true, 4 | 8 | 16);
      for (int k = 0; k < 2; ++k) { const double y = y0 + (k ? .70 : .36) * high, t = k ? .035 : .02; for (double s : {-1.0, 1.0}) Bar(f, b, std::min(s * .03, s * half), y - t, z, std::max(s * .03, s * half), y + t, z + .030, false, 1 | 2 | 16); }
      for (double s : {-1.0, 1.0}) Bar(f, b, std::min(s * half, s * (half - .045)), y0, z, std::max(s * half, s * (half - .045)), y1, z + .028, true, 4 | 8 | 16);
      Paint(f, yard ? kStone : Near(d.wood, 1.05));
      Bar(f, b, -half - .06, y0 - .032, -.004, half + .06, y0, .052, false, 16);
      // shutters: folded back beside it, or drawn over it in the yards
      const Tint t = Near(d.door, .92 + .2 * Hash01(b.o.z, b.o.x, 53));
      if (yard && chance > .62) { Shutter(p, b, -half - .02, -.004, y0 + .004, y1 + .03, t); Shutter(p, b, .004, half + .02, y0 + .004, y1 + .03, t); }
      else for (double s : {-1.0, 1.0}) Shutter(p, b, std::min(s * (half + .02), s * (half + .35)), std::max(s * (half + .02), s * (half + .35)), y0 + .004, y1 + .03, t);
    }
  }
}

// ------------------------------------------------------------------ doors
void Casing(Piece& p, const Level& L, const school::Opening& o, Tagger& tag) {
  for (int k = 0; k < 2; ++k) {
    const P2 at = k ? o.b : o.a, n = k ? o.n : o.n * -1;
    const int room = L.map.FloorAt(at + n * .1);
    if (room < 0) continue;
    const plan::Shape& s = L.map.shapes[static_cast<size_t>(room)];
    if (s.kind == school::Folded) continue;
    Writer w = W(p, Surface::Wood);
    Paint(w, Near(DecorOf(L, s.zone).door, 1.2));
    const Base b = Hanging(at, 0, n, Hash01(at.x, at.z, 7) * 3);
    const double in = o.w / 2 - .012, wide = o.w > 1.5 ? .13 : .10, d = .032;
    Bar(w, b, -in - wide, 0, -.004, -in, o.h + wide, d, true, 4); // its back shows a little from the other side
    Bar(w, b, in, 0, -.004, in + wide, o.h + wide, d, true, 4);
    Bar(w, b, -in, o.h - .012, -.004, in, o.h + wide, d, false, 1 | 2);
    tag.To(room);
  }
}

void ShutDoor(Piece& p, const Level& L, const school::Shut& d) {
  const plan::Shape& s = L.map.shapes[static_cast<size_t>(d.shape)];
  const Tint t = Near(DecorOf(L, s.zone).door, .9 + .22 * Hash01(d.at.x, d.at.z, 54));
  const Base b = Hanging(d.at, 0, d.n, Hash01(d.at.x, d.at.z, 8) * 5);
  constexpr double half = .45, high = 2.26, glass = 1.42;
  Writer w = W(p, Surface::Wood);
  Paint(w, t, .8);
  Bar(w, b, -half, .006, -.004, half, high, .010, true, 1 | 2 | 4 | 8 | 16);
  Paint(w, t);
  for (int k = 0; k < 2; ++k) { const double x = k ? .225 : -.225; Panel(w, b.On(x, .52, .010), .155, .34, .012); }
  Panel(w, b.On(0, 1.08, .010), .38, .12, .012);
  // panes over it, too high to look through
  Writer g = W(p, Surface::WindowGlass);
  g.a = 0;
  const bool lit = Hash01(d.at.x + d.at.z, d.number, 10) < .11;
  Paint(g, lit ? Tint{.90f, .58f, .28f} : Tint{.09f, .09f, .085f}, lit ? .6 : 1);
  for (int k = 0; k < 2; ++k) {
    const double x0 = k ? .02 : -half + .09, x1 = k ? half - .09 : -.02;
    const V3 q[4] = {b.At(x0, glass, .0106), b.At(x1, glass, .0106), b.At(x1, high - .12, .0106), b.At(x0, high - .12, .0106)};
    const float one[4] = {1, 1, 1, 1};
    Face(g, q, b.z, {k * .5, 1, k * .5 + .5, 1, k * .5 + .5, 0, k * .5, 0}, one);
    Bar(w, b, x0 - .012, glass - .018, .008, x1 + .012, glass, .020, false, 16);
    Bar(w, b, x0 - .012, high - .12, .008, x1 + .012, high - .102, .020, false, 16);
  }
  for (double x : {-half + .075, -.02, .005, half - .09}) Bar(w, b, x, glass, .008, x + .015, high - .12, .020, true, 4 | 8 | 16);
  Paint(w, t, 1.18);
  for (double q : {-1.0, 1.0}) Bar(w, b, std::min(q * half, q * (half + .10)), 0, -.004, std::max(q * half, q * (half + .10)), high + .10, .034, true, 4 | 16);
  Bar(w, b, -half, high, -.004, half, high + .10, .034, false, 1 | 2 | 16);
  const double side = Hash01(d.at.z, d.at.x, 9) < .5 ? -1 : 1;
  Writer i = W(p, Surface::Gloss);
  Paint(i, kIron);
  Bar(i, b, side * (half - .055) - .02, .90, .009, side * (half - .055) + .02, 1.10, .013, true, 16);
  Lathe(i, b.On(side * (half - .055), 1.03, .012).Tip(kPi / 2), {{.010, 0}, {.010, .030}, {.027, .045}, {.024, .064}, {0, .070}}, 8);
  // two figures on enamel
  Writer c = W(p, Surface::Plate);
  Paint(i, kEnamel);
  const Base plate = b.On(0, high + .05, .034);
  Lathe(i, plate.Tip(kPi / 2), {{.058, 0}, {.054, .005}, {0, .006}}, 14);
  Paint(c, kEnamel);
  for (int k = 0; k < 2; ++k) Cell(c, plate.At(k ? .019 : -.019, 0, .0072), plate.Dir(.0185, 0, 0), plate.Dir(0, -.027, 0), plate.z, kMarkDigits + (k ? d.number % 10 : d.number / 10), kMarkCols, kMarkRows, .72, .92);
}

// ------------------------------------------------------------------ on the walls
/** A clock face with its hands, `r` from its middle to its rim. */
void DialPiece(Piece& p, const Base& b, double r, double minutes, Tint face, int sides) {
  Writer g = W(p, Surface::Gloss), f = W(p, Surface::Plaster), k = W(p, Surface::Gloss);
  Paint(g, kIron, 1.3);
  const Base out = b.Tip(kPi / 2);
  Lathe(g, out, {{r, 0}, {r, .026 + r * .03}, {r * .97, .034 + r * .04}, {r * .90, .030 + r * .03}, {r * .89, .018}}, sides);
  Paint(f, face);
  Disc(f, b.At(0, 0, .019), b.z, r * .90, sides);
  Paint(k, {.05f, .045f, .05f});
  for (int i = 0; i < 12; ++i) { const double w = (i % 3 ? .012 : .024) * r / .9; Bar(k, b.Roll(-i * kPi / 6), -w, r * .70, .017, w, r * .84, .021, true, 1 | 2 | 4 | 8 | 16); }
  const auto Hand = [&](double a, double l, double w, double z) { Bar(k, b.Roll(-a), -w, -l * .22, z, w, l, z + .003 + r * .006, true, 16); };
  Hand(HourHand(minutes), r * .48, r * .045, .023);
  Hand(MinuteHand(minutes), r * .76, r * .028, .029 + r * .006);
  Lathe(k, b.On(0, 0, .022).Tip(kPi / 2), {{r * .07, 0}, {r * .07, .014 + r * .014}, {0, .016 + r * .016}}, 8);
}
/** A sheet of paper that hangs, `t` its colour. */
void Sheet1(Piece& p, const Base& b, double w, double h, Tint t, double z = .004) { Writer c = W(p, Surface::Plaster); Paint(c, t); Bar(c, b, -w / 2, -h / 2, .001, w / 2, h / 2, z, false, 16); }
void Drawn(Piece& p, const Base& b, double x, double y, double w, double h, double z, int cell, Tint t, double cu = 1, double cv = 1) {
  Writer c = W(p, Surface::Chalk);
  Paint(c, t);
  Cell(c, b.At(x, y, z), b.Dir(w / 2, 0, 0), b.Dir(0, -h / 2, 0), b.z, cell, kChalkCols, kChalkRows, cu, cv);
}
Tint Crayon(Rng& r) {
  static const Tint all[] = {{.62f, .12f, .10f}, {.12f, .24f, .55f}, {.16f, .40f, .18f}, {.70f, .38f, .06f}, {.36f, .16f, .42f}, {.16f, .13f, .12f}, {.48f, .28f, .12f}};
  return all[r.Int(7)];
}
void HungPiece(Piece& p, const Level& L, const school::OnWall& o, int minutes) {
  static const Tint subject[kSubjects] = {{.74f, .30f, .24f}, {.26f, .42f, .62f}, {.36f, .56f, .34f}, {.86f, .66f, .28f}, {.55f, .38f, .58f}, {.62f, .62f, .58f}};
  Rng r(static_cast<uint32_t>(o.look) * 7919u + 11u);
  const Decor& d = DecorOf(L, L.map.shapes[static_cast<size_t>(o.shape)].zone);
  const Base b = Hanging(o.at, o.y, o.n, r() * 4);
  const double w = o.w / 2, h = o.h / 2;
  const auto Frame = [&](double t, double z, Tint c) {
    Writer f = W(p, Surface::Wood);
    Paint(f, c);
    for (double s : {-1.0, 1.0}) {
      Bar(f, b, std::min(s * w, s * (w - t)), -h, .001, std::max(s * w, s * (w - t)), h, z, true, 16);
      Bar(f, b, -w + t, std::min(s * h, s * (h - t)), .001, w - t, std::max(s * h, s * (h - t)), z - .002, false, 1 | 2 | 16);
    }
  };
  using school::Hung;
  switch (o.kind) {
    case Hung::Board: {
      Frame(.055, .034, Near(d.wood, 1.1));
      Writer s = W(p, Surface::Plaster), f = W(p, Surface::Wood);
      Paint(s, kSlate, .85 + .4 * r());
      Bar(s, b, -w + .05, -h + .05, .001, w - .05, h - .05, .014, false, 1 | 2 | 4 | 8 | 16);
      Paint(f, Near(d.wood, 1.1));
      Bar(f, b, -w, -h - .012, .001, w, -h + .010, .085, false, 16); // the ledge for the chalk
      const Tint chalk{.86f, .86f, .80f}, faint{.40f, .42f, .39f};
      Drawn(p, b, w - .27, h - .25, .30, .30, .0150, kChalkDay + L.week.today, chalk); // which day it is
      const double sx = r.Range(-.4, .4) * w, sy = r.Range(-.2, .2) * h;
      Drawn(p, b, sx, sy, std::min(w * 1.2, 1.5), .8, .0145, kChalkSmear, faint);
      const double room = 2 * w - .75;
      for (int k = 0, n = static_cast<int>(room / .8); k < n; ++k) if (r.Chance(.6)) { const double x = -w + .5 + .8 * k; const bool sums = r.Chance(.35); const double y = r.Range(-.10, .14); Drawn(p, b, x, y, .72, .62, .0155, sums ? kChalkSums : kChalkWriting, Near(chalk, r.Range(.55, .95))); }
      Paint(s, {.92f, .92f, .88f});
      for (int k = 0; k < 3; ++k) { const double x = r.Range(-.8, .8) * w, l = r.Range(.02, .05); Bar(s, b, x, -h + .010, .040, x + l, -h + .020, .050, false, 4); }
      Paint(f, {.30f, .22f, .16f});
      { const double x = r.Range(-.6, .6) * w; Bar(f, b, x, -h + .010, .030, x + .13, -h + .045, .080, false, 4); }
      break;
    }
    case Hung::Timetable: {
      Frame(.028, .022, Near(d.wood, .9));
      Sheet1(p, b, o.w - .05, o.h - .05, kPaper, .008);
      const double cw = (o.w - .12) / 5, ch = (o.h - .20) / 8, x0 = -w + .06, top = h - .15;
      Writer c = W(p, Surface::Plaster);
      for (int day = 0; day < 5; ++day) {
        const double x = x0 + cw * (day + .5);
        Drawn(p, b, x, h - .088, .105, .105, .0095, kChalkDay + day, kInk);
        for (int k = 0; k < L.week.lessons[day]; ++k) { // one field for every lesson of that day
          Paint(c, subject[Hash(L.seed, static_cast<uint32_t>(day * 8 + k), 96) % kSubjects]);
          const double y = top - ch * (k + 1);
          Bar(c, b, x - cw / 2 + .006, y + .005, .001, x + cw / 2 - .006, y + ch - .005, .010, false, 1 | 2 | 4 | 8 | 16);
        }
      }
      break;
    }
    case Hung::Lessons: { // eight small dials: when each lesson ends
      Writer f = W(p, Surface::Wood), g = W(p, Surface::Gloss);
      Paint(f, Near(d.wood, .8));
      Bar(f, b, -w, -h, .001, w, h, .020, false, 16);
      Paint(g, kBrass);
      for (int k = 0; k < 8; ++k) {
        const double x = -w + .13 + (o.w - .26) * k / 7;
        DialPiece(p, b.On(x, .045, .020), .105, L.week.ends[k], kEnamel, 16);
        for (int j = 0; j <= k; ++j) Lathe(g, b.On(x + (j % 4 - (std::min(k, j / 4 * 4 + 3) % 4) / 2.0) * .036, -.112 - j / 4 * .036, .020).Tip(kPi / 2), {{.010, 0}, {.007, .006}, {0, .008}}, 6);
      }
      break;
    }
    case Hung::Dial: DialPiece(p, b, w, minutes, kEnamel, 20); break;
    case Hung::Drawing: {
      const Base q = b.Roll(r.Range(-.07, .07));
      Sheet1(p, q, o.w, o.h, Near(kPaper, r.Range(.92, 1.05)), .002);
      const int cell = kChalkDrawing + r.Int(kDrawings);
      const Tint t = Crayon(r);
      Drawn(p, q, 0, 0, o.w * .94, o.h * .94, .0030, cell, t);
      Writer g = W(p, Surface::Gloss);
      Paint(g, kBrass);
      Lathe(g, q.On(0, o.h / 2 - .014, .002).Tip(kPi / 2), {{.006, 0}, {.004, .004}, {0, .005}}, 6);
      break;
    }
    case Hung::Map: {
      Sheet1(p, b, o.w - .04, o.h - .06, {.84f, .76f, .56f}, .006);
      Drawn(p, b, 0, 0, o.w - .10, o.h - .12, .0075, kChalkMap, {.32f, .20f, .11f});
      Writer f = W(p, Surface::Wood);
      Paint(f, {.20f, .12f, .07f});
      for (double s : {-1.0, 1.0}) Tube(f, b.At(-w, s * (h - .02), .016), b.At(w, s * (h - .02), .016), .015, .015, 8);
      break;
    }
  }
}

// ------------------------------------------------------------------ lamps
void LampPiece(ChunkBuild& out, const Level& L, int index) {
  const plan::Lamp& l = L.map.lamps[static_cast<size_t>(index)];
  if (!l.warm) return; // a window, or the sky
  Base b = Standing(l.x, l.z, l.turn);
  b.o.y = l.y;
  const double top = L.map.HeightAt({l.x, l.z}) - l.y, r = l.power > .75 ? .21 : .135;
  Writer m = W(out.main, Surface::Gloss), g = W(out.main, Surface::ShadeGlass);
  LensRef ref;
  ref.fixture = index;
  ref.first = static_cast<uint32_t>(g.b.Verts());
  std::vector<Ring> ball;
  for (int k = 0; k <= 8; ++k) { const double a = -kPi / 2 + (kPi * .90) * k / 8; ball.push_back({k ? r * std::cos(a) : 0, r * std::sin(a)}); }
  Lathe(g, b, ball, 14);
  ref.count = static_cast<uint32_t>(g.b.Verts()) - ref.first;
  out.warm.push_back(ref);
  Paint(m, kIron, 1.4);
  Lathe(m, b, {{r * .36, r * .86}, {r * .40, r * 1.02}, {r * .22, r * 1.14}, {.016, r * 1.24}}, 10);
  Tube(m, b.At(0, r * 1.2, 0), b.At(0, top - .03, 0), .008, .008, 6);
  Lathe(m, b, {{.030, top - .05}, {.052, top - .02}, {.052, top}}, 10);
}

// ------------------------------------------------------------------ furniture: +z is towards the wall behind it, or the board it faces
struct Maker : Stock {
  const Decor& d;
  bool lib;
  Maker(Piece& piece, const plan::Prop& prop, const Decor& decor, bool library) : Stock(piece, prop, decor.wood), d(decor), lib(library) {}

  void Page(double x, double y, double z) { // paper left lying
    Writer c = Of(Surface::Plaster, kPaper, r.Range(.94, 1.04));
    Bar(c, b.On(x, y, z).Turned(r.Range(-.5, .5)), -.10, 0, -.14, .10, .0016, .14, false);
  }
  void Volume(double x, double y, double z) {
    static const Tint all[] = {{.36f, .10f, .09f}, {.10f, .19f, .28f}, {.14f, .24f, .15f}, {.40f, .28f, .12f}};
    Writer c = Of(Surface::Cloth, all[r.Int(4)]), e = Of(Surface::Plaster, kPaper, .9);
    const Base q = b.On(x, y, z).Turned(r.Range(-.4, .4));
    const double t = r.Range(.016, .034);
    Bar(e, q, -.078, .003, -.112, .080, t - .003, .112, false, 1 | 4 | 8);
    Bar(c, q, -.084, 0, -.118, .084, .003, .118, false, 0);
    Bar(c, q, -.084, t - .003, -.118, .084, t, .118, false, 0);
    Bar(c, q, -.084, .003, -.118, -.078, t - .003, .118, false, 4 | 8);
  }
  /** Two pupils' desk and bench in one: cast sides, a sloping lid, a bench behind it. `k`: how large. */
  void SchoolDesk(const Base& q, double k, bool dressed) {
    const double x = u, s = k; // measures along z and y shrink with it
    Writer i = Of(Surface::Gloss, kIron), w = Of(Surface::Wood, wood, r.Range(.88, 1.1));
    const double z1 = v, z0 = -v, top = o.h, lip = top - .07 * s;
    for (double e : {-1.0, 1.0}) {
      const double a = e * (x - .06);
      Tube(i, q.At(a, .02, z0 + .05 * s), q.At(a, .02, z1 - .02 * s), .016, .016, 6);
      for (double end : {z0 + .05 * s, z1 - .02 * s}) Ball(i, q.At(a, .02, end), .0175, 6, 4);
      Tube(i, q.At(a, .02, z1 - .10 * s), q.At(a, top - .05 * s, z1 - .16 * s), .020, .016, 6);
      Ball(i, q.At(a, top - .05 * s, z1 - .16 * s), .0175, 6, 4);
      Tube(i, q.At(a, .02, z1 - .40 * s), q.At(a, lip - .03, z1 - .38 * s), .016, .014, 6);
      Tube(i, q.At(a, .25 * s, z1 - .13 * s), q.At(a, .32 * s, z1 - .40 * s), .010, .010, 5);
      Tube(i, q.At(a, .02, z0 + .16 * s), q.At(a, .42 * s, z0 + .16 * s), .018, .016, 6);
    }
    // the lid, leaning towards whoever sits there
    const double deep = .40 * s, lean = std::atan2(top - .012 - lip, deep);
    Bar(w, q, -x, top - .024, z1 - .11 * s, x, top, z1, false, 0);
    const Base lid = q.On(0, top - .012, z1 - .11 * s).Tip(lean);
    Bar(w, lid, -x, -.012, -deep, x, .010, 0, false, 0);
    Paint(w, wood, .72);
    Bar(w, q, -x + .05, lip - .10 * s, z1 - .47 * s, x - .05, lip - .02, z1 - .03, false, 0);
    Paint(w, wood, .95);
    Bar(w, q, -x + .02, .40 * s, z0, x - .02, .43 * s, z0 + .27 * s, false, 0);
    if (!dressed) return;
    Writer g = Of(Surface::Gloss, {.82f, .80f, .74f});
    Lathe(g, q.On(0, top, z1 - .05), {{.024, 0}, {.024, .003}, {.017, .003}, {.017, -.006}, {0, -.006}}, 9); // the ink has dried
    if (r.Chance(.22)) { Base b0 = b; b = lid; if (r.Chance(.5)) Page(r.Range(-.35, .35) * x * 1.6, .011, -deep * .5); else Volume(r.Range(-.4, .4) * x * 1.4, .011, -deep * .5); b = b0; }
  }
  void SchoolChair(const Base& q) { // the back is away from +z
    Writer w = Of(Surface::Wood, wood, r.Range(.9, 1.1));
    constexpr double seat = .43;
    for (double e : {-1.0, 1.0}) {
      const double x = e * (u - .035);
      Tube(w, q.At(x, 0, v - .03), q.At(x * .96, seat, v - .05), .013, .017, 6);
      Tube(w, q.At(x, 0, -v + .02), q.At(x * .97, seat, -v + .06), .013, .018, 6);
      Tube(w, q.At(x * .97, seat, -v + .06), q.At(x * .92, o.h, -v + .015), .017, .011, 6);
      Bar(w, q, x - .008, .18, -v + .05, x + .008, .205, v - .05, false, 0);
    }
    Soft(w, q, -u + .015, seat - .012, -v + .045, u - .015, seat + .016, v - .01, .014);
    const Base back = q.On(0, seat, -v + .055).Tip(-.09);
    Bar(w, back, -u + .05, .29, -.010, u - .05, o.h - seat - .015, .008, false, 0);
    Bar(w, back, -u + .05, .15, -.007, u - .05, .19, .006, false, 0);
  }
  void TeacherDesk() {
    Writer w = Of(Surface::Wood, wood, .9);
    Bar(w, b, -u, o.h - .035, -v, u, o.h, v, false, 0);
    Paint(w, wood, .8);
    for (double e : {-1.0, 1.0}) Bar(w, b, e < 0 ? -u + .03 : u - .43, .06, -v + .03, e < 0 ? -u + .43 : u - .03, o.h - .035, v - .03, true, 0);
    Bar(w, b, -u + .43, .25, v - .07, u - .43, o.h - .035, v - .045, true, 1 | 2 | 8);
    for (double e : {-1.0, 1.0}) for (double z : {-1.0, 1.0}) Bar(w, b, e * (u - .05) - .02, 0, z * (v - .06) - .02, e * (u - .05) + .02, .06, z * (v - .06) + .02, true, 8);
    Paint(w, wood, .95);
    for (double e : {-1.0, 1.0}) { Base f = b.On(e * (u - .23), .40, v - .03); Panel(w, f, .15, .26, .010); }
    v -= .03;
    for (double e : {-1.0, 1.0}) Drawers(w, e < 0 ? -u + .03 : u - .43, e < 0 ? -u + .43 : u - .03, .08, o.h - .04, 3);
    v += .03;
    if (r.Chance(.7)) { const double x = r.Range(-.4, .1); Volume(x, o.h, .02); }
    if (r.Chance(.5)) Page(r.Range(-.1, .3), o.h, -.08);
    Writer g = Of(Surface::Gloss, kBrass);
    if (r.Chance(.5)) Lathe(g, b.On(u - .18, o.h, .14), {{.045, 0}, {.040, .010}, {.032, .036}, {.018, .052}, {.007, .056}, {.007, .076}, {.014, .086}, {.012, .100}, {0, .106}}, 10); // a hand bell
    if (r.Chance(.25)) { const Base old = b; b = b.On(-u + .22, o.h, .10); Sphere(.10, .30); b = old; }
  }
  /** A globe on its foot, standing on whatever `b` is; its middle `y` up. */
  void Sphere(double rad, double y) {
    Writer m = Of(Surface::Gloss, kIron), g = Of(Surface::Plaster, {.38f, .52f, .52f}), l = Of(Surface::Chalk, {.60f, .47f, .22f});
    Lathe(m, b, {{rad * .8, 0}, {rad * .74, .012}, {rad * .16, .03}, {.010, y - rad - .01}}, 10);
    const Base tilt = b.On(0, y, 0).Roll(.41);
    std::vector<Ring> ball;
    for (int k = 0; k <= 8; ++k) { const double a = -kPi / 2 + kPi * k / 8; ball.push_back({k && k < 8 ? rad * std::cos(a) : 0, rad * std::sin(a)}); }
    Lathe(g, tilt, ball, 14);
    Tube(m, tilt.At(0, -rad - .012, 0), tilt.At(0, -rad + .004, 0), .006, .006, 5);
    Tube(m, tilt.At(0, rad - .004, 0), tilt.At(0, rad + .012, 0), .006, .006, 5);
    for (int k = 0; k < 8; ++k) { // the brass half ring it turns in
      const double a = -kPi / 2 + kPi * k / 8, c = a + kPi / 8, q = rad + .012;
      Tube(m, tilt.At(q * std::cos(a), q * std::sin(a), 0), tilt.At(q * std::cos(c), q * std::sin(c), 0), .005, .005, 4);
    }
    (void)l;
  }
  void Cupboard() {
    Writer w = Of(Surface::Wood, wood, r.Range(.72, .95));
    const double plinth = .09, top = o.h - .05;
    Bar(w, b, -u + .02, 0, -v + .03, u - .02, plinth, v, false, 8);
    Bar(w, b, -u + .01, plinth, -v + .02, u - .01, top, v, true, 32);
    Bar(w, b, -u - .012, top, -v, u + .012, o.h, v, false, 0);
    const bool glass = r.Chance(.35);
    for (int k = 0; k < 2; ++k) {
      const double x0 = k ? .003 : -u + .012, x1 = k ? u - .012 : -.003, mid = (x0 + x1) / 2, half = (x1 - x0) / 2, split = glass ? .85 : 1.0;
      Paint(w, wood, .92);
      if (glass) {
        Bar(w, b, x0, plinth + .01, -v + .002, x1, split, -v + .02, true, 32);
        for (double e : {-1.0, 1.0}) Bar(w, b, mid + (e < 0 ? -half : half - .05), split, -v + .002, mid + (e < 0 ? -half + .05 : half), top - .01, -v + .02, true, 4 | 32);
        Bar(w, b, x0 + .05, top - .07, -v + .002, x1 - .05, top - .01, -v + .02, false, 1 | 2 | 32);
        Shelves(x0 + .05, x1 - .05, split, top - .07, -v + .035, 3, o.d - .07);
      } else {
        Bar(w, b, x0, plinth + .01, -v + .002, x1, top - .01, -v + .02, true, 32);
        Panel(w, Fore(mid, (split + top) / 2 + .02, -v + .002), half - .05, (top - split) / 2 - .07, .010);
      }
      Panel(w, Fore(mid, (plinth + split) / 2, -v + .002), half - .05, (split - plinth) / 2 - .07, .010);
      Writer g = Of(Surface::Gloss, kBrass, .8);
      Lathe(g, b.On(k ? .032 : -.032, .98, -v + .002).Tip(-kPi / 2), {{.007, 0}, {.007, .014}, {.014, .020}, {.011, .030}, {0, .032}}, 7);
    }
    if (r.Chance(.4)) { const double x = r.Range(-.5, .3) * u; Writer c = Of(Surface::Timber, {.62f, .52f, .38f}); Bar(c, b, x, o.h, -v + .08, x + .34, o.h + .22, v - .06, false, 4); } // a box on it
  }
  /** `n` shelves of books whose spines stand at z, `deep` behind them; what is behind that is somebody else's. */
  void Shelves(double x0, double x1, double y0, double y1, double z, int n, double deep) {
    Writer s = Of(Surface::Wood, wood, .8);
    const bool far = z > 0; // seen from the other side
    for (int j = 0; j < n; ++j) {
      const double a = y0 + (y1 - y0) * j / n, c = y0 + (y1 - y0) * (j + 1) / n;
      if (far) Bar(s, b, x0, a, z - deep, x1, a + .018, z + .02, false, 1 | 2 | 16);
      else Bar(s, b, x0, a, z - .02, x1, a + .018, z + deep, false, 1 | 2 | 32);
      BookRow(p, far ? b.On(0, a + .018, z - .004) : Fore(0, a + .018, z + .004), far ? x0 : -x1, far ? x1 : -x0, c - a - .018, deep - .006, .82, r);
    }
  }
  void ShelfPiece() {
    Writer w = Of(Surface::Wood, wood, r.Range(.72, .95));
    const bool both = lib && o.d > .44;
    for (double e : {-1.0, 1.0}) Bar(w, b, e < 0 ? -u : u - .025, 0, -v, e < 0 ? -u + .025 : u, o.h, v, true);
    Bar(w, b, -u + .025, o.h - .03, -v, u - .025, o.h, v, false, 1 | 2);
    Bar(w, b, -u + .025, 0, -v + .01, u - .025, .07, v - .01, false, 1 | 2 | 4 | 8);
    Shelves(-u + .025, u - .025, .07, o.h - .03, -v + .03, 6, (both ? v : o.d) - .05);
    if (both) Shelves(-u + .025, u - .025, .07, o.h - .03, v - .03, 6, v - .05);
    Paint(w, wood, .6);
    Bar(w, b, -u + .025, .07, both ? -.012 : v - .02, u - .025, o.h - .03, both ? .012 : v - .005, true, 1 | 2 | 4 | 8);
  }
  void BenchPiece() {
    Writer w = Of(Surface::Wood, wood, r.Range(.85, 1.05));
    Bar(w, b, -u, o.h - .035, -v, u, o.h, v, false, 0);
    for (double e : {-1.0, 1.0}) Bar(w, b, e * (u - .16) - .02, 0, -v + .03, e * (u - .16) + .02, o.h - .035, v - .03, true, 8);
    Bar(w, b, -u + .18, .14, -.02, u - .18, .19, .02, false, 1 | 2);
  }
  void RailPiece() { // hooks in a row over a low bench
    Writer w = Of(Surface::Wood, wood), m = Of(Surface::Gloss, kIron);
    Bar(w, b, -u, .36, -v, u, .39, v - .02, false, 0);
    for (double e : {-1.0, 0.0, 1.0}) Bar(w, b, e * (u - .08) - .02, 0, -v + .04, e * (u - .08) + .02, .36, v - .02, true, 8);
    Bar(w, b, -u, 1.42, v - .022, u, 1.52, v, false, 0);
    Bar(w, b, -u, o.h - .03, v - .20, u, o.h, v, false, 0);
    for (double e : {-1.0, 1.0}) Bar(w, b, e * (u - .10) - .012, o.h - .16, v - .16, e * (u - .10) + .012, o.h - .03, v, true, 8);
    static const Tint coat[] = {{.18f, .22f, .30f}, {.36f, .16f, .13f}, {.28f, .30f, .22f}, {.44f, .34f, .20f}};
    const int n = static_cast<int>(o.w / .2);
    for (int k = 0; k < n; ++k) {
      const double x = -u + .1 + (o.w - .2) * k / (n - 1);
      Tube(m, b.At(x, 1.48, v - .02), b.At(x, 1.46, v - .075), .006, .005, 5);
      Tube(m, b.At(x, 1.46, v - .075), b.At(x, 1.49, v - .092), .005, .004, 5);
      Ball(m, b.At(x, 1.49, v - .092), .0062, 6, 4);
      if (!r.Chance(.16)) continue;
      const Tint t = coat[r.Int(4)];
      Writer c = Of(Surface::Cloth, t);
      if (r.Chance(.6)) { // a coat too small for anyone who comes by
        const double l = r.Range(.50, .66);
        const Worn what = r.Chance(.6) ? Worn::Coat : Worn::Jacket;
        const double size = r.Range(.62, .72);
        Hangs(p, Fore(-x, 1.475, v - .080), what, l, size, -.056, t, r);
      } else { // a satchel
        Soft(c, b.On(x, 0, v - .085), -.11, 1.02, -.04, .11, 1.22, .05, .02);
        for (double e : {-1.0, 1.0}) Tube(c, b.At(x + e * .08, 1.2, v - .085), b.At(x, 1.47, v - .08), .007, .007, 4);
      }
    }
    if (r.Chance(.5)) { // indoor shoes under it, side by side
      const double x = r.Range(-.7, .7) * u;
      Rng own(static_cast<uint32_t>((x + 2) * 1e6));
      Shoes(p, b.On(x, 0, -.02), .205, false, own.Chance(.5) ? Tint{.62f, .61f, .57f} : Tint{.12f, .13f, .16f}, 1, own);
    }
  }
  void TablePiece() {
    Writer w = Of(Surface::Wood, wood);
    Bar(w, b, -u, o.h - .035, -v, u, o.h, v, false, 0);
    Paint(w, wood, .85);
    Bar(w, b, -u + .08, o.h - .13, -v + .08, u - .08, o.h - .035, v - .08, false, 8);
    for (double x : {-1.0, 1.0}) for (double z : {-1.0, 1.0}) Bar(w, b, x * (u - .10) - .03, 0, z * (v - .10) - .03, x * (u - .10) + .03, o.h - .10, z * (v - .10) + .03, true, 8);
    for (int k = 0; k < 3; ++k) { const double x = r.Range(-.8, .8) * u, z = r.Range(-.5, .5) * v; if (r.Chance(.5)) Page(x, o.h, z); else Volume(x, o.h, z); }
    Writer g = Of(Surface::Gloss, kEnamel);
    for (int k = 0; k < 2; ++k) { const double x = r.Range(-.7, .7) * u, z = (k ? 1 : -1) * v * .72; Lathe(g, b.On(x, o.h, z), {{.030, 0}, {.040, .03}, {.042, .078}, {.038, .078}, {.036, .03}, {0, .02}}, 9); } // cups
  }
  void Horse() {
    Writer c = Of(Surface::Cloth, {.40f, .22f, .11f}), w = Of(Surface::Wood, wood);
    Soft(c, b, -u + .02, o.h - .34, -.17, u - .02, o.h, .17, .09);
    for (double x : {-1.0, 1.0}) for (double z : {-1.0, 1.0}) Tube(w, b.At(x * (u - .06), 0, z * (v - .03)), b.At(x * (u - .28), o.h - .28, z * .10), .024, .034, 6);
    Paint(c, {.22f, .12f, .07f});
    for (double x : {-.25, .25}) { Tube(w, b.At(x, o.h - .02, -.08), b.At(x, o.h + .10, -.05), .012, .014, 6); Tube(w, b.At(x, o.h - .02, .08), b.At(x, o.h + .10, .05), .012, .014, 6); Tube(w, b.At(x, o.h + .10, -.055), b.At(x, o.h + .10, .055), .014, .014, 6); }
  }
  void BarsPiece() {
    Writer w = Of(Surface::Wood, wood, 1.1);
    for (double x : {-u + .02, 0.0, u - .02}) Bar(w, b, x - .02, 0, v - .10, x + .02, o.h, v, true);
    for (int k = 0; k < 15; ++k) { const double y = .12 + k * (o.h - .22) / 14, z = k == 14 ? -v + .02 : v - .085; Tube(w, b.At(-u + .02, y, z), b.At(u - .02, y, z), .017, .017, 6); }
    for (double x : {-u + .02, u - .02}) Bar(w, b, x - .015, o.h - .14, -v, x + .015, o.h - .08, v - .10, false, 0);
  }
  void OrganPiece() { // a reed organ: two pedals, one row of keys
    Writer w = Of(Surface::Wood, wood, .72), k = Of(Surface::Gloss, kEnamel);
    Bar(w, b, -u, 0, -.04, u, o.h, v, true);
    Bar(w, b, -u, .58, -v + .02, u, .68, -.04, false, 0);
    for (double e : {-1.0, 1.0}) Bar(w, b, e < 0 ? -u : u - .05, 0, -v + .02, e < 0 ? -u + .05 : u, .58, -.04, true, 8);
    Paint(w, wood, .85);
    Bar(w, b, -u - .012, o.h, -.05, u + .012, o.h + .025, v, false, 0);
    for (double e : {-1.0, 1.0}) Panel(w, Fore(e * u * .48, .92, -.04), u * .40, .16, .010);
    for (double e : {-1.0, 1.0}) Bar(w, b, e < 0 ? -u : u - .05, .68, -v + .02, e < 0 ? -u + .05 : u, .80, -.04, true, 4);
    const double in = u - .06;
    Bar(k, b, -in, .68, -v + .03, in, .700, -v + .17, false, 4);
    Writer s = Of(Surface::Gloss, {.03f, .03f, .035f});
    const int n = static_cast<int>(2 * in / .0235);
    for (int i = 0; i < n; ++i) {
      const double x = -in + 2 * in * i / n;
      if (i) Bar(s, b, x - .0012, .700, -v + .03, x + .0012, .7008, -v + .17, false, 4 | 16 | 32);
      const int step = i % 7;
      if (step != 2 && step != 6 && i + 1 < n) { const double m = x + 2 * in / n; Bar(s, b, m - .0065, .700, -v + .085, m + .0065, .711, -v + .17, false, 4); }
    }
    for (double e : {-1.0, 1.0}) { const Base q = b.On(e * .17, .05, -.10).Tip(-.45); Bar(w, q, -.11, -.01, -.15, .11, .01, .10, false, 0); }
    Page(-.02, o.h + .025, .08);
  }
  void StovePiece() {
    Writer m = Of(Surface::Gloss, kIron), g = Of(Surface::Gloss, kIron, 2);
    for (double x : {-1.0, 1.0}) for (double z : {-1.0, 1.0}) Tube(m, b.At(x * .17, 0, z * .17), b.At(x * .13, .16, z * .13), .012, .02, 5);
    Lathe(m, b, {{.17, .14}, {.21, .17}, {.21, .22}, {.18, .25}, {.18, .72}, {.21, .75}, {.21, .79}, {.13, .84}, {.07, .86}, {.07, .88}}, 14);
    Tube(m, b.At(0, .86, 0), b.At(0, o.h - .06, 0), .062, .062, 10);
    Ball(m, b.At(0, o.h - .06, 0), .066, 10, 5);
    Tube(m, b.At(0, o.h - .06, 0), b.At(0, o.h - .06, v - .01), .062, .062, 10);
    Bar(g, b, -.085, .36, -.195, .085, .54, -.165, false, 32);
    Bar(g, b, -.10, .20, -.215, .10, .24, -.17, false, 32);
  }
  void TreePiece() { // bare, in a ring of stone, its leaves below it
    Writer s = Of(Surface::Plaster, kStone, .9), g = Of(Surface::Ground, {.55f, .48f, .40f});
    Lathe(s, b, {{u, 0}, {u, .30}, {u - .10, .30}, {u - .10, .24}}, 24);
    Disc(g, b.At(0, .24, 0), {0, 1, 0}, u - .10, 24);
    Growing t;
    t.kind = Growing::Kind::Bare;
    t.high = o.h - .24; t.thick = .11; t.low = .34; t.wide = .34; t.bark = {.60f, .55f, .49f}; t.leaf = {.60f, .55f, .50f};
    t.look = static_cast<uint32_t>(r() * 4294967295.0);
    Tree(p, b.On(0, .24, 0), t);
    for (int k = 0; k < 4; ++k) { const double a = kPi / 2 * k + r.Range(-.3, .3); Fallen(p, b.At(.20 * std::cos(a), .2445 + .001 * k, .20 * std::sin(a)), .15, r.Range(0, 6), {.86f, .76f, .66f}); }
  }
  void Heap() { // desks and chairs somebody piled up
    for (int k = 0; k < 2; ++k) {
      const double off = k ? r.Range(-.03, .06) : 0, turn = k ? r.Range(-.12, .12) : 0;
      Base q = b.On(off, k ? .78 : 0, 0).Turned(turn);
      const double u0 = u, v0 = v;
      u = .56; v = .44;
      const double h = .74;
      if (k) { q.o.y += h; q.x = {-q.x.x, 0, -q.x.z}; q.y = {0, -1, 0}; } // upside down on the other
      Writer w = Of(Surface::Wood, wood, r.Range(.85, 1.05)), i = Of(Surface::Gloss, kIron);
      Bar(w, q, -u, h - .03, -v, u, h, v - .28, false, 0);
      Bar(w, q, -u + .03, h - .14, -v + .03, u - .03, h - .03, v - .31, false, 8);
      Bar(w, q, -u + .02, .42, v - .24, u - .02, .45, v, false, 0);
      for (double e : {-1.0, 1.0}) { const double x = e * (u - .07); Tube(i, q.At(x, 0, -v + .08), q.At(x, h - .1, -v + .1), .02, .016, 6); Tube(i, q.At(x, 0, v - .10), q.At(x, .42, v - .12), .02, .016, 6); Tube(i, q.At(x, .02, -v + .06), q.At(x, .02, v - .04), .014, .014, 5); }
      u = u0; v = v0;
    }
    const double u0 = u, v0 = v;
    u = .21; v = .22;
    Base q = b.On(-.30, 1.56, .05).Turned(1.9);
    q = q.Roll(kPi / 2 + .1);
    Writer w = Of(Surface::Wood, wood);
    Bar(w, q, -.20, -.20, -.02, .20, .20, .012, false, 0); // a seat without its legs
    u = u0; v = v0;
    Writer c = Of(Surface::Timber, {.60f, .50f, .37f});
    Bar(c, b, u - .42, 0, v - .40, u - .06, .30, v - .06, false);
  }
  /** Pigeonholes for shoes, bags and boxes. */
  void Pigeonholes() {
    static const Tint things[] = {{.18f, .22f, .30f}, {.36f, .16f, .13f}, {.28f, .30f, .22f}, {.44f, .34f, .20f}, {.52f, .48f, .40f}};
    Writer w = Of(Surface::Wood, wood, r.Range(.85, 1.05));
    const int cols = std::max(3, static_cast<int>(o.w / .27)), rows = std::max(2, static_cast<int>((o.h - .1) / .27));
    const double cw = (o.w - .04) / cols, rh = (o.h - .11) / rows;
    Bar(w, b, -u, o.h - .028, -v, u, o.h, v, false, 0);
    for (int k = 0; k <= cols; ++k) { const double x = -u + .012 + k * cw; Bar(w, b, x - .010, .06, -v + .012, x + .014, o.h - .028, v - .012, true, 4 | 8 | 32); }
    for (int k = 0; k <= rows; ++k) { const double y = .06 + k * rh; if (k < rows) Bar(w, b, -u + .012, y, -v + .014, u - .012, y + .016, v - .014, false, 1 | 2 | 32); }
    Bar(w, b, -u + .02, 0, -v + .03, u - .02, .06, v - .02, false, 4 | 8 | 32);
    Paint(w, wood, .35);
    Bar(w, b, -u + .012, .06, v - .026, u - .012, o.h - .028, v - .012, true, 1 | 2 | 4 | 8);
    for (int i = 0; i < cols; ++i) for (int j = 0; j < rows; ++j) {
      if (!r.Chance(.42)) continue;
      const double x = -u + .017 + (i + .5) * cw, y = .06 + j * rh + .016;
      const int what = r.Int(3);
      const Tint its = things[r.Int(5)];
      Writer c = Of(Surface::Cloth, its);
      if (what == 0) { Rng own(static_cast<uint32_t>((x + 9) * 1e5 + y * 1e7)); const double ahead = own.Range(-.01, .01); const bool round = own.Chance(.5), pale = own.Chance(.4); Shoes(p, b.On(x, y, ahead).Turned(round ? kPi : 0), std::min(.205, o.d - .08), false, pale ? Tint{.62f, .61f, .57f} : its, 1, own); }
      else if (what == 1) { const double h = r.Range(.10, .17); Soft(c, b, x - cw * .38, y, -v + .05, x + cw * .38, y + h, v - .06, .03); }
      else { Writer q = Of(Surface::Timber, {.60f, .50f, .36f}, r.Range(.8, 1.05)); const double h = r.Range(.07, .15); Bar(q, b, x - cw * .36, y, -v + .04, x + cw * .36, y + h, v - .06, false, 4 | 32); }
    }
  }
  /** An easel with a sheet nobody finished. */
  void Easel() {
    Writer w = Of(Surface::Wood, wood, r.Range(.85, 1.1));
    for (double e : {-1.0, 1.0}) Tube(w, b.At(e * (u - .06), 0, -v + .05), b.At(e * .05, o.h, -.02), .016, .014, 6);
    Tube(w, b.At(0, 0, v - .04), b.At(0, o.h - .06, .01), .016, .014, 6);
    Bar(w, b, -u + .02, .62, -v + .10, u - .02, .65, -v + .20, false, 0);
    const Base q = b.On(0, .66, -v + .14).Tip(.12);
    Bar(w, q, -.30, 0, 0, .30, .78, .012, true, 0);
    const Base front = Fore(0, 0, 0);
    Base sheet = q.On(0, .40, -.003);
    sheet.x = front.x;
    sheet.z = {-q.z.x, -q.z.y, -q.z.z};
    Sheet1(p, sheet, .50, .66, kPaper, .002);
    const int cell = kChalkDrawing + r.Int(kDrawings);
    if (r.Chance(.7)) Drawn(p, sheet, 0, .02, .42, .42, .0035, cell, Crayon(r));
  }
  /** Behind glass, what the lower classes were shown: jars, shells, a stuffed bird. */
  void Showcase() {
    Writer w = Of(Surface::Wood, wood, r.Range(.8, .95));
    const bool tall = o.h > 1.5;
    const double foot = tall ? .55 : .30, top = o.h - .05;
    Bar(w, b, -u, 0, -v, u, foot, v, true, 4);
    Panel(w, Fore(-u / 2, foot / 2, -v), u / 2 - .05, foot / 2 - .05, .010);
    Panel(w, Fore(u / 2, foot / 2, -v), u / 2 - .05, foot / 2 - .05, .010);
    Bar(w, b, -u - .01, top, -v, u + .01, o.h, v, false, 0);
    for (double e : {-1.0, 0.0, 1.0}) Bar(w, b, e * (u - .018) - .018, foot, -v + .002, e * (u - .018) + .018, top, -v + .026, true, 4 | 8);
    for (double e : {-1.0, 1.0}) Bar(w, b, e < 0 ? -u : u - .02, foot, -v + .026, e < 0 ? -u + .02 : u, top, v, true, 4 | 8);
    Paint(w, {.56f, .52f, .42f});
    Bar(w, b, -u + .02, foot, v - .03, u - .02, top, v - .012, true, 1 | 2 | 4 | 8);
    const int n = tall ? 3 : 1;
    for (int k = 0; k < n; ++k) {
      const double y = foot + (top - foot) * k / n;
      Paint(w, wood, .9);
      if (k) Bar(w, b, -u + .02, y - .018, -v + .03, u - .02, y, v - .03, false, 1 | 2);
      Clutter(p, b.On(0, y + .001, .01), -u + .10, u - .10, o.d * .55, .9, r);
    }
  }
  /** Chairs stood one in the other. */
  void Stacked() {
    const int n = std::max(2, static_cast<int>((o.h - .86) / .13));
    for (int k = 0; k < n; ++k) { const double lean = r.Range(-.03, .03); SchoolChair(b.On(0, k * .13, -.05 + k * .008).Turned(lean)); }
  }
  void WasteBin() {
    Writer w = Of(Surface::Timber, {.62f, .48f, .30f});
    Lathe(w, b, {{.100, 0}, {.135, .30}, {.142, .315}, {.135, .33}, {.125, .315}, {.095, .03}, {0, .028}}, 12);
    Writer c = Of(Surface::Plaster, kPaper, .9);
    for (int k = r.Int(5); k > 0; --k) { const double x = r.Range(-.05, .05), z = r.Range(-.05, .05), h = r.Range(.10, .24); Ball(c, b.At(x, h, z), r.Range(.03, .045), 6, 4); }
  }
  void TroughPiece() {
    Writer s = Of(Surface::Plaster, kStone), m = Of(Surface::Gloss, {.36f, .34f, .28f}), t = Of(Surface::FloorTile, {.86f, .90f, .92f});
    Bar(s, b, -u, 0, -v, u, .62, -v + .07, false, 0);
    Bar(s, b, -u, 0, v - .06, u, .62, v, false);
    for (double e : {-1.0, 1.0}) Bar(s, b, e < 0 ? -u : u - .07, 0, -v + .07, e < 0 ? -u + .07 : u, .62, v - .06, false, 4 | 16 | 32);
    Paint(s, kStone, .5);
    Bar(s, b, -u + .07, .36, -v + .07, u - .07, .40, v - .06, false, 1 | 2 | 4 | 16 | 32);
    Bar(t, b, -u, .62, v - .035, u, o.h, v, false);
    for (int k = 0; k < 4; ++k) {
      const double x = -u + o.w * (k + .5) / 4;
      Tube(m, b.At(x, .78, v - .035), b.At(x, .78, v - .15), .012, .012, 6);
      Tube(m, b.At(x, .78, v - .15), b.At(x, .72, v - .16), .012, .010, 6);
      Tube(m, b.At(x, .79, v - .10), b.At(x, .83, v - .10), .007, .007, 5);
      Tube(m, b.At(x - .025, .83, v - .10), b.At(x + .025, .83, v - .10), .007, .007, 5);
    }
  }
};

void Furnish(ChunkBuild& out, const Level& L, const plan::Prop& o) {
  const plan::Shape& s = L.map.shapes[static_cast<size_t>(o.shape)];
  Maker k(out.main, o, DecorOf(L, s.zone), s.kind == school::Library);
  bool round = false;
  switch (static_cast<Thing>(o.kind)) {
    case Thing::Desk: k.SchoolDesk(k.b, 1, true); break;
    case Thing::SmallDesk: k.SchoolDesk(k.b, .62, false); break;
    case Thing::TeacherDesk: k.TeacherDesk(); break;
    case Thing::Cupboard: k.Cupboard(); break;
    case Thing::Shelf: k.ShelfPiece(); break;
    case Thing::Bench: k.BenchPiece(); break;
    case Thing::Rail: k.RailPiece(); break;
    case Thing::Chair: k.SchoolChair(k.b); break;
    case Thing::Table: k.TablePiece(); break;
    case Thing::Horse: k.Horse(); break;
    case Thing::Bars: k.BarsPiece(); break;
    case Thing::Organ: k.OrganPiece(); break;
    case Thing::Stove: k.StovePiece(); break;
    case Thing::Tree: k.TreePiece(); round = true; break;
    case Thing::Radiator: k.Radiator(); break;
    case Thing::Globe: k.Sphere(.19, .82); round = true; break;
    case Thing::Piled: k.Heap(); break;
    case Thing::Trough: k.TroughPiece(); break;
    case Thing::Pigeonholes: k.Pigeonholes(); break;
    case Thing::Easel: k.Easel(); break;
    case Thing::Showcase: k.Showcase(); break;
    case Thing::Stacked: k.Stacked(); break;
    case Thing::WasteBin: k.WasteBin(); round = true; break;
    case Thing::Cartons: { Household h(out.main, o, k.wood, k.wood); Cartons(h); break; }
  }
  ThingSolid(out, o, round);
}

// ------------------------------------------------------------------ wear
/** Chalk dust, stains, what is pinned up and left hanging. None of it tells anything, and no clock hangs here that is not on the works. */
void OnTheWall(Piece& p, const Level& L, int side, const school::Dressing& d, const std::vector<WallHole>& holes, const std::vector<int>& props) {
  const plan::Side& s = L.map.sides[static_cast<size_t>(side)];
  const plan::Shape& o = L.map.shapes[static_cast<size_t>(s.shape)];
  if (s.y0 > 0 || o.kind == school::Doorway || o.kind == school::Folded || o.kind == school::WayOut) return;
  WallSpace w(L.map, side);
  if (w.l < .8) return;
  Rng r(Hash(static_cast<uint32_t>(side), 5, 341));
  const Decor& c = DecorOf(L, o.zone);
  const Finish f = FinishOf(L, s.shape);
  if (holes.empty()) w.Rails(f.wall);
  for (const WallHole& h : holes) w.Take(w.Spot((h.t0 + h.t1) / 2), (h.t1 - h.t0) / 2 + .48, h.y0 - .15, h.y1 + .2); // the shutters too
  for (int k : d.hung) { const school::OnWall& i = L.hung[static_cast<size_t>(k)]; w.Take(i.at, i.w / 2 + .08, i.y - i.h / 2 - .08, i.y + i.h / 2 + .08, .1); }
  for (int k : d.shuts) w.Take(L.shuts[static_cast<size_t>(k)].at, .66, 0, 2.9, .1);
  w.Take({L.clock.x, L.clock.z}, 2.0, 0, 9, .4);
  w.Take({L.door.x, L.door.z}, 1.5, 0, 3.3, .6);
  w.TakeThings(props);
  const bool yard = o.kind == school::Yard, plain = f.wall.low == Surface::Plaster;
  Wear age;
  age.damp = yard ? .5 : .38;
  age.cracks = .30;
  age.scuffs = o.kind == school::Hall ? .5 : .28;
  age.strong = .42;
  age.gaps = yard ? .16 : .06;
  age.gap[0] = age.gap[1] = kSheetBricks;
  age.bare = {.80f, .66f, .56f};
  age.from = plain ? .4 : f.wall.band + .3;
  age.to = std::min(2.3, w.high - .5);
  AgeWall(p, w, r, age);
  Gaps(p, w, r, age);
  double t = 0;
  if (yard) {
    for (int k = static_cast<int>(w.l / 5); k > 0; --k) {
      const double x = r();
      if (x < .45) { if (w.Find(r, .16, 0, w.high - .3, &t)) Riser(p, w.Foot(t, 0), w.high - .02, .042, {.40f, .42f, .38f}); }
      else if (x < .7) { if (w.Find(r, .32, 0, .34, &t)) Bucket(p, w.Foot(t, .02), {.42f, .46f, .46f}); }
      else if (w.Find(r, .30, 0, 1.5, &t)) Broom(p, w.Foot(t, 0), {.52f, .42f, .28f});
    }
    return;
  }
  static const Tint cork{.44f, .32f, .19f};
  const bool lessons = o.kind == school::Class || o.kind == school::Odd;
  const std::vector<int> pinned{kSheetNotice, kSheetNote, kSheetGroup, kSheetRules, kSheetMenu, kSheetPostcard, kSheetCard, kSheetMusic, kSheetPlant};
  for (int k = std::max(1, static_cast<int>(w.l / (o.kind == school::Hall ? 1.9 : 1.7))); k > 0; --k) {
    if (r.Chance(.26)) continue;
    const double x = r();
    if (o.kind == school::Hall) {
      if (x < .20) { const double bw = r.Range(1.0, 1.7); if (w.Find(r, bw + .1, 1.16, 1.98, &t)) NoticeBoard(p, w.Hang(t, 1.58), bw, .74, Near(c.wood, .9), cork, r, pinned); }
      else if (x < .40) { const int n = 1 + r.Int(4); const double fw = .46, all = n * (fw + .10); if (w.Find(r, all, 1.44, 1.90, &t)) for (int j = 0; j < n; ++j) { const double at = t - all / 2 + (j + .5) * (fw + .10); FramedSheet(p, w.At(at, 1.67), kSheetGroup, fw, .34, {.16f, .10f, .07f}); } } // one class after the other
      else if (x < .58) { const double bw = r.Range(.8, 1.7); if (w.Find(r, bw + .1, .74, 1.58, &t)) Hooks(p, w.Hang(t, 1.46), bw, Near(c.wood, .95), .30, r); }
      else if (x < .66) { if (w.Find(r, .32, .85, 1.55, &t)) Extinguisher(p, w.Hang(t, 1.15)); }
      else if (x < .72) { if (w.Find(r, .70, .95, 1.75, &t)) HoseReel(p, w.Hang(t, 1.35), {.44f, .12f, .09f}); }
      else if (x < .80) { if (w.Find(r, .14, 0, w.high - .10, &t)) Riser(p, w.Foot(t, 0), w.high - .02, .030, Near(f.wall.lowT, 1.1)); }
      else if (x < .88) { if (w.Find(r, .10, 1.32, 1.48, &t, .08)) Switch(p, w.Hang(t, 1.40), {.16f, .13f, .11f}); }
      else if (x < .95) { if (w.Find(r, .42, 1.42, 1.96, &t)) FramedSheet(p, w.Hang(t, 1.70), r.Chance(.5) ? kSheetDiploma : kSheetPlan, .38, .50, {.18f, .11f, .07f}); }
      else if (w.Find(r, .32, 0, .34, &t)) Bucket(p, w.Foot(t, .02), {.62f, .60f, .54f});
      continue;
    }
    if (o.kind == school::Store || o.kind == school::Clock) {
      if (x < .30) { const double bw = r.Range(.7, 1.3); if (w.Find(r, bw + .1, 1.40, 1.98, &t)) WallShelf(p, w.Hang(t, 1.58), bw, .24, {.40f, .30f, .20f}, .85, r); }
      else if (x < .48) { if (w.Find(r, .30, 0, 1.5, &t)) Broom(p, w.Foot(t, 0), {.52f, .42f, .28f}); }
      else if (x < .60) { if (w.Find(r, .32, 0, .34, &t)) Bucket(p, w.Foot(t, .02), {.42f, .46f, .46f}); }
      else if (x < .74) { if (w.Find(r, .62, 0, .5, &t)) PaperPile(p, w.Foot(t, .03), r.Range(.12, .40), r); }
      else if (x < .84) { if (w.Find(r, .7, 0, .8, &t)) LeaningFrames(p, w.Foot(t, .01), {.30f, .20f, .12f}, r); }
      else if (w.Find(r, .9, .74, 1.58, &t)) Hooks(p, w.Hang(t, 1.46), .8, {.36f, .26f, .16f}, .5, r);
      continue;
    }
    if (x < .24) { // charts on a roller, for looking at
      static const int cells[] = {kSheetPlant, kSheetPlant, kSheetMusic, kSheetPlan, kSheetMind};
      const double ch = r.Range(.80, 1.05), cw = ch * .70, y = std::max(1.72, f.wall.band + .12 + ch / 2);
      if (y + ch / 2 < w.high - .1 && w.Find(r, cw + .1, y - ch / 2 - .04, y + ch / 2 + .04, &t)) {
        const Base b = w.At(t, y);
        Leaflet(p, b.On(0, 0, .010), cells[r.Int(5)], ch, {.94f, .88f, .74f});
        Writer rod = W(p, Surface::Wood);
        Paint(rod, {.20f, .12f, .07f});
        for (double e : {-1.0, 1.0}) Tube(rod, b.At(-cw / 2 - .03, e * ch / 2, .014), b.At(cw / 2 + .03, e * ch / 2, .014), .013, .013, 7);
      }
    }
    else if (x < .42) { const double bw = r.Range(.9, 1.6); if (w.Find(r, bw + .1, 1.36, 2.08, &t)) NoticeBoard(p, w.Hang(t, 1.72), bw, .66, Near(c.wood, .9), cork, r, pinned); }
    else if (x < .54) { const double bw = r.Range(.8, 1.5); if (w.Find(r, bw + .1, 1.44, 2.02, &t)) WallShelf(p, w.Hang(t, 1.60), bw, .22, Near(c.wood, .9), .85, r); }
    else if (x < .66) { const double bw = r.Range(.8, 1.5); if (w.Find(r, bw + .1, .74, 1.58, &t)) Hooks(p, w.Hang(t, 1.46), bw, Near(c.wood, .95), .30, r); }
    else if (x < .74) { if (w.Find(r, .10, 1.32, 1.48, &t, .08)) Switch(p, w.Hang(t, 1.40), {.16f, .13f, .11f}); }
    else if (x < .84) { const int n = 2 + r.Int(4); if (w.Find(r, n * .30, 1.35, 2.1, &t)) for (int j = 0; j < n; ++j) { const double at = t + (j - (n - 1) / 2.0) * .29, y = 1.70 + r.Range(-.16, .16), roll = r.Range(-.08, .08); const int cell = r.Chance(.5) ? kSheetPostcard : r.Chance(.5) ? kSheetCard : kSheetNote; Leaflet(p, w.At(at, y, .003).Roll(roll), cell, 0, {.88f, .84f, .74f}); } }
    else if (x < .92) { if (w.Find(r, .5, 1.42, 1.96, &t)) FramedSheet(p, w.Hang(t, 1.70), lessons ? kSheetGroup : kSheetDiploma, .46, .36, {.18f, .11f, .07f}); }
    else if (w.Find(r, .5, 0, .4, &t)) PaperPile(p, w.Foot(t, .03), r.Range(.08, .26), r);
  }
}

/** A starling on a branch, in brass: over the way out, and on the works of the clock. */
void Bird(Piece& p, const Base& b, double size) { Drawn(p, b, 0, 0, size, size, .004, kChalkBird, {.80f, .58f, .24f}); }

} // namespace

double HourHand(double minutes) { return std::fmod(6 + minutes / 60, 12) / 12 * 2 * kPi; }
double MinuteHand(double minutes) { return std::fmod(minutes, 60) / 60 * 2 * kPi; }

/** Grass and weeds along the walls of a yard, where nobody treads, and what its trees had on: under them, and where the wind has left it. */
static void YardGrowth(Piece& p, const Level& L, int shape) {
  const plan::Shape& s = L.map.shapes[static_cast<size_t>(shape)];
  Rng r(Hash(static_cast<uint32_t>(shape), 5, 611));
  P2 lo{1e9, 1e9}, hi{-1e9, -1e9};
  for (P2 q : s.p) { lo.x = std::min(lo.x, q.x); lo.z = std::min(lo.z, q.z); hi.x = std::max(hi.x, q.x); hi.z = std::max(hi.z, q.z); }
  static const Tint dry[3] = {{.86f, .76f, .66f}, {.98f, .86f, .72f}, {.70f, .62f, .54f}};
  for (int k = static_cast<int>(plan::Area(s.p) / 26); k > 0; --k) { // darker where it dries last
    const double x = r.Range(lo.x, hi.x), z = r.Range(lo.z, hi.z), a = r.Range(0, 2 * kPi), long_ = r.Range(1.2, 2.8), wide = long_ * r.Range(.5, .9), strong = r.Range(.25, .55);
    if (L.map.TopAt({x, z}) != shape || L.map.Clear({x, z}, long_) < long_) continue;
    Mark(p, kStainPatch, {x, .0012, z}, {long_ * std::cos(a), 0, long_ * std::sin(a)}, {-wide * std::sin(a), 0, wide * std::cos(a)}, {0, 1, 0}, strong);
  }
  Leaffall leaves(p);
  const auto Lies = [&](P2 q, double size, double luck) {
    if (L.map.TopAt(q) != shape) return;
    const double clear = L.map.Clear(q, .9), turn = 6.2832 * luck;
    const Tint t = dry[static_cast<int>(luck * 997) % 3];
    if (clear > .24 && clear < .48) leaves.Sweep({q.x, .0045, q.z}, std::min(.34, clear * .74), .045 * size, turn, t);
    else if (clear > .32 * size * 1.42) leaves.Lay({q.x, .0045, q.z}, .32 * size, turn, t);
  };
  for (const plan::Prop& o : L.map.props) if (o.kind == static_cast<int>(Thing::Tree) && o.shape == shape)
    for (int k = 0; k < 90; ++k) {
      const double a = r.Range(0, 2 * kPi), far = std::sqrt(r()), near = r.Range(.25, 1), out = .72 + 4.6 * far * near, size = r.Range(.7, 1.4), luck = r();
      Lies({o.x + out * std::cos(a), o.z + out * std::sin(a)}, size, luck);
    }
  const int tries = static_cast<int>(plan::Area(s.p) * 4);
  for (int k = 0; k < tries; ++k) {
    const double x = r.Range(lo.x, hi.x), z = r.Range(lo.z, hi.z), size = r.Range(.7, 1.3), luck = r(), clear = L.map.TopAt({x, z}) == shape ? L.map.Clear({x, z}, .9) : 0;
    if (clear <= .05) continue;
    if (clear < .62 ? k % 9 == 0 : k % 43 == 0) { Lies({x, z}, size, luck); continue; }
    if (clear > .30 && (clear > .55 || k % 4)) continue;
    const bool weeds = luck < .2;
    Tuft(p, OfFoliage(weeds ? kLeafWeeds : kLeafGrass), {x, 0, z}, (weeds ? .22 : .13 + .13 * r()) * size, 3, .34, weeds ? Tint{.84f, .86f, .70f} : Tint{.92f, .84f, .58f}, r);
  }
}

ChunkBuild BuildSchoolChunk(const Level& L, int chunk, int minutes) {
  ChunkBuild out;
  out.chunk = chunk;
  out.lens[1] = Surface::ShadeGlass;
  const plan::Chunk& c = L.map.chunks[static_cast<size_t>(chunk)];
  const school::Dressing& d = L.dressing[static_cast<size_t>(chunk)];
  Tagger tag{out.main, L};
  for (int k : c.shapes) {
    const plan::Shape& s = L.map.shapes[static_cast<size_t>(k)];
    if (s.solid) continue;
    const Finish f = FinishOf(L, k);
    LayFlat(out.main, L.map, k, s.kind == school::Folded, f.under, f.over);
    if (s.kind == school::Library || s.kind == school::Assembly || s.kind == school::Gym) Beams(out.main, s, DecorOf(L, s.zone).wood);
    if (s.kind != school::Folded && s.kind != school::Doorway && s.kind != school::WayOut) {
      const bool yard = s.kind == school::Yard, store = s.kind == school::Store;
      if (!yard) AgeCeiling(out.main, L.map, k, 30, .45);
      AgeFloor(out.main, L.map, k, yard ? 30 : 22, .38);
      if (yard) YardGrowth(out.main, L, k);
      Litter(out.main, L.map, k, yard ? 60 : store ? 9 : s.kind == school::Hall ? 22 : 14, {kSheetNote, kSheetNote, kSheetMusic, kSheetCard, kSheetCrumpled, kSheetReceipt}, 342);
    }
    tag.To(k);
  }
  for (int k : c.sides) {
    const plan::Side& s = L.map.sides[static_cast<size_t>(k)];
    const plan::Shape& o = L.map.shapes[static_cast<size_t>(s.shape)];
    const std::vector<WallHole> holes = HolesOf(L, s);
    Finish f = FinishOf(L, s.shape);
    if (!holes.empty()) f.wall.rail = 0; // it would run across the panes
    DressWall(out, L.map, k, f.wall, holes, o.kind == school::Folded);
    OnTheWall(out.main, L, k, d, holes, c.props);
    tag.To(s.shape);
  }
  for (int k : c.props) { const plan::Prop& o = L.map.props[static_cast<size_t>(k)]; Furnish(out, L, o); tag.To(o.shape); }
  for (int k : c.lamps) LampPiece(out, L, k);
  tag.To(-1);
  for (int k : d.openings) Casing(out.main, L, L.openings[static_cast<size_t>(k)], tag);
  for (int k : d.shuts) { ShutDoor(out.main, L, L.shuts[static_cast<size_t>(k)]); tag.To(L.shuts[static_cast<size_t>(k)].shape); }
  for (int k : d.windows) { WindowPiece(out.main, L, k); const int room = L.windows[static_cast<size_t>(k)].shape; tag.To(L.map.shapes[static_cast<size_t>(room)].kind == school::Yard ? room : -1); }
  for (int k : d.hung) { HungPiece(out.main, L, L.hung[static_cast<size_t>(k)], minutes); tag.To(L.hung[static_cast<size_t>(k)].shape); }
  // over the way out: the bell, the dial that ought to be right, the bird
  const school::DoorOut& w = L.door;
  const P2 in{std::cos(w.turn), std::sin(w.turn)};
  const int before = L.map.FloorAt(P2{w.x, w.z} - in * .7);
  if (before >= 0 && L.map.ChunkOf(before) == chunk) {
    const P2 face = P2{w.x, w.z} - in * .36;
    const Base b = Hanging(face, 0, in * -1, 1.7);
    Writer f = W(out.main, Surface::Wood), g = W(out.main, Surface::Gloss);
    const Tint t{.19f, .27f, .22f};
    Paint(f, t);
    for (double s : {-1.0, 1.0}) Bar(f, b, std::min(s * .95, s * 1.12), 0, -.004, std::max(s * .95, s * 1.12), 2.80, .045, true, 4 | 16);
    Bar(f, b, -1.12, 2.75, -.004, 1.12, 2.90, .055, false, 16);
    // its frame, in the recess
    const Base deep = Hanging(P2{w.x, w.z}, 0, in * -1, .4);
    for (double s : {-1.0, 1.0}) Bar(f, deep, std::min(s * w.w / 2, s * .952), 0, -.03, std::max(s * w.w / 2, s * .952), 2.752, .09, true, 4 | 8);
    Bar(f, deep, -w.w / 2, w.h, -.03, w.w / 2, 2.752, .09, false, 1 | 2 | 8);
    tag.To(before);
    DialPiece(out.main, b.On(-.45, 3.045, 0), .125, minutes, kEnamel, 18);
    Paint(g, kBrass);
    const Base bell = b.On(.45, 2.94, .13);
    Lathe(g, bell, {{.105, .000}, {.098, .012}, {.075, .055}, {.062, .11}, {.036, .145}, {.012, .155}, {.012, .185}}, 14);
    Paint(g, kIron);
    Tube(g, bell.At(0, .18, 0), bell.At(0, .18, -.135), .011, .011, 6);
    Bar(g, b, .42, 3.07, 0, .48, 3.17, .012, true, 16);
    Bird(out.main, b.On(0, 3.045, 0), .22);
    tag.To(-1);
  }
  Settle(out.main);
  return out;
}

DoorLeaf BuildSchoolDoor(const Level& L, int leaf) {
  const school::DoorOut& d = L.door;
  DoorLeaf out;
  const P2 in{std::cos(d.turn), std::sin(d.turn)}, across = plan::Left(in), at{d.x, d.z};
  const double s = leaf ? 1 : -1, wide = d.w / 2;
  const P2 hinge = at - in * .02 + across * (s * wide), mid = at - in * .02 + across * (s * wide / 2);
  out.x = hinge.x;
  out.z = hinge.z;
  out.swing = s;
  out.shut = {mid.x, mid.z, d.turn, .05, wide / 2, 0, d.h};
  // seen from the corridor, looking along `in`; x runs along `across`, from the hinge or towards it
  Base b;
  b.o = {0, 0, 0};
  b.x = {across.x, 0, across.z};
  b.z = {-in.x, 0, -in.z};
  b.off = 1.1 + leaf;
  // a frame is right-handed, x to the right: seen from the corridor `across` runs to the left
  b.x = {-b.x.x, 0, -b.x.z};
  const double x0 = leaf ? .004 : -wide + .004, x1 = leaf ? wide - .004 : -.004; // leaf 1: from its hinge towards the middle
  Writer w = W(out.piece, Surface::Wood), v = W(out.piece, Surface::Louvre), g = W(out.piece, Surface::Gloss);
  const Tint t{.24f, .36f, .29f};
  Paint(w, t);
  Paint(v, t);
  constexpr double r = .085, z = .024;
  for (double a : {x0, x1 - r}) Bar(w, b, a, .008, -z, a + r, d.h - .006, z, true, 0);
  const double y[] = {.008, .95, 1.75, d.h - .006 - r};
  for (double a : y) Bar(w, b, x0 + r, a, -z, x1 - r, a + r, z, false, 1 | 2);
  for (int k = 0; k < 3; ++k) for (double e : {-1.0, 1.0}) {
    const double a = y[k] + r, c = y[k + 1];
    const V3 q[4] = {b.At(x0 + r, a, e * .008), b.At(x1 - r, a, e * .008), b.At(x1 - r, c, e * .008), b.At(x0 + r, c, e * .008)};
    Face(v, q, b.Dir(0, 0, e), {x0, -a, x1, -a, x1, -c, x0, -c}, {1, 1, 1, 1});
  }
  Paint(g, kIron, 1.2);
  const double h = leaf ? x1 - .045 : x0 + .045;
  Bar(g, b, h - .022, .98, z, h + .022, 1.20, z + .006, true, 16);
  Tube(g, b.At(h, 1.02, z), b.At(h, 1.02, z + .045), .008, .008, 6);
  Tube(g, b.At(h, 1.16, z), b.At(h, 1.16, z + .045), .008, .008, 6);
  Tube(g, b.At(h, 1.01, z + .045), b.At(h, 1.17, z + .045), .010, .010, 6);
  Settle(out.piece);
  return out;
}

Piece BuildSchoolClock(const Level& L, double shown) {
  Piece out;
  const Base b = Hanging({L.clock.x, L.clock.z}, 0, L.clock.n, .6);
  Writer w = W(out, Surface::Wood), g = W(out, Surface::Gloss), f = W(out, Surface::Plaster), c = W(out, Surface::Plate);
  const double y = school::PlaceOf(L, school::Part::None).y;
  // the case that holds it
  const Tint dark{.30f, .18f, .10f};
  Paint(w, dark);
  for (double s : {-1.0, 1.0}) Bar(w, b, std::min(s * 1.22, s * 1.42), 0, 0, std::max(s * 1.22, s * 1.42), 4.10, .16, true, 4 | 16);
  Bar(w, b, -1.50, 4.10, 0, 1.50, 4.24, .20, false, 16);
  Bar(w, b, -1.22, 0, 0, 1.22, .14, .14, false, 1 | 2 | 4 | 16);
  Bar(w, b, -1.22, .74, 0, 1.22, .82, .14, false, 1 | 2 | 16);
  Bar(w, b, -1.22, 1.40, 0, 1.22, 1.48, .14, false, 1 | 2 | 16);
  Paint(w, dark, .5);
  Bar(w, b, -1.22, .14, 0, 1.22, 4.10, .010, true, 1 | 2 | 4 | 8 | 16);
  // cog wheels in the case, taken along by the hands
  const auto Cog = [&](double x, double h, double r, int teeth, double turn, double z, Tint t) {
    Paint(g, t);
    const Base q = b.On(x, h, z).Roll(turn);
    Lathe(g, q.Tip(kPi / 2), {{r * .82, 0}, {r, .002, .10}, {r, .020, .10}, {r * .82, .022}}, teeth * 2);
    for (int k = 0; k < 3; ++k) Bar(g, q.Roll(k * kPi / 3), -r * .84, -r * .07, .006, r * .84, r * .07, .016, false, 0);
    Lathe(g, q.Tip(kPi / 2), {{r * .16, 0}, {r * .16, .034}, {0, .036}}, 8);
  };
  const double go = shown / 60 * 2 * kPi;
  Cog(-.62, .44, .25, 16, -go / 2, .040, {.50f, .35f, .14f});
  Cog(-.23, .40, .15, 10, go / 2 * 1.6, .040, {.40f, .30f, .15f});
  Cog(.10, .47, .19, 12, -go / 2 * 1.33, .040, {.52f, .38f, .17f});
  Cog(.56, .43, .27, 18, go / 2 * .9, .040, {.44f, .31f, .13f});
  // the dial
  const Base face = b.On(0, y, .10);
  Paint(g, kIron, 1.2);
  Lathe(g, b.On(0, y, 0).Tip(kPi / 2), {{kBigDial, 0}, {kBigDial, .13}, {kBigDial - .03, .16}, {kBigDial - .09, .15}, {kBigDial - .10, .10}}, 48);
  Paint(f, {.92f, .89f, .78f});
  Disc(f, face.At(0, 0, .002), face.z, kBigDial - .09, 48);
  Paint(c, {.92f, .89f, .78f});
  Paint(g, {.06f, .055f, .06f});
  for (int i = 0; i < 60; ++i) { const double t = i % 5 ? .005 : .014; Bar(g, face.Roll(-i * kPi / 30), -t, i % 5 ? 1.03 : 1.00, .002, t, 1.08, .006, true, 1 | 2 | 4 | 8 | 16); }
  for (int i = 1; i <= 12; ++i) {
    const double a = i * kPi / 6, x = .86 * std::sin(a), h = .86 * std::cos(a);
    for (int k = 0, n = i > 9 ? 2 : 1; k < n; ++k) { const int figure = n == 1 ? i : k ? i % 10 : 1; Cell(c, face.At(x + (n == 1 ? 0 : k ? .058 : -.058), h, .0045), face.Dir(.062, 0, 0), face.Dir(0, -.095, 0), face.z, kMarkDigits + figure, kMarkCols, kMarkRows, .72, .92); }
  }
  const auto Hand = [&](double a, double l, double wide, double z) {
    const Base q = face.Roll(-a);
    Bar(g, q, -wide * .5, -l * .20, z, wide * .5, l * .72, z + .010, true, 16);
    const V3 tip[4] = {q.At(-wide, l * .70, z + .010), q.At(wide, l * .70, z + .010), q.At(0, l, z + .010), q.At(0, l, z + .010)};
    g.Push(tip[0], q.z, 0, 0); g.Push(tip[1], q.z, .1, 0); g.Push(tip[2], q.z, .05, .2); g.Push(tip[3], q.z, .05, .2);
    g.Close(tip[0], tip[1], tip[2], q.z);
  };
  Hand(HourHand(shown), .62, .055, .014);
  Hand(MinuteHand(shown), .98, .036, .032);
  Paint(g, kBrass);
  Lathe(g, face.On(0, 0, .006).Tip(kPi / 2), {{.060, 0}, {.060, .050}, {.030, .060}, {0, .062}}, 14);
  Bird(out, face.On(0, -.40, .002), .30);
  // the two hand wheels, each with the hand it moves over it
  for (int k = 0; k < 2; ++k) {
    const double x = k ? .62 : -.62, h = school::PlaceOf(L, k ? school::Part::Minutes : school::Part::Hours).y, r = .20;
    const Base hub = b.On(x, h, .14), q = b.On(x, h, .22).Roll(k ? -MinuteHand(shown) : -HourHand(shown));
    Paint(g, kIron, 1.4);
    Tube(g, b.At(x, h, .01), b.At(x, h, .235), .022, .022, 10);
    Paint(g, {.55f, .12f, .08f});
    constexpr int n = 18;
    for (int i = 0; i < n; ++i) { const double a = i * 2 * kPi / n, e = (i + 1) * 2 * kPi / n; Tube(g, q.At(r * std::cos(a), r * std::sin(a), 0), q.At(r * std::cos(e), r * std::sin(e), 0), .015, .015, 6); }
    for (int i = 0; i < 5; ++i) Tube(g, q.At(0, 0, 0), q.At(r * std::sin(i * .4 * kPi), r * std::cos(i * .4 * kPi), 0), .010, .009, 6);
    Lathe(g, q.On(0, 0, -.012).Tip(kPi / 2), {{.040, 0}, {.040, .022}, {.018, .034}, {0, .036}}, 12);
    Paint(g, kBrass);
    Lathe(g, q.On(0, r, .010).Tip(kPi / 2), {{.012, 0}, {.016, .02}, {.013, .055}, {0, .060}}, 8); // its handle
    Paint(g, {.06f, .055f, .06f});
    const Base sign = b.On(x, h + .27, .14); // a short thick hand, a long thin one
    Bar(g, sign.Roll(-kPi / 2), k ? -.006 : -.014, k ? -.10 : -.06, .001, k ? .006 : .014, k ? .10 : .06, .008, true, 16);
    (void)hub;
  }
  Settle(out);
  return out;
}

} // namespace mesh
} // namespace yr
