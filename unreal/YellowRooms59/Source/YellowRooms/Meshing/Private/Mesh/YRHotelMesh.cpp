#include "Mesh/YRHotelMesh.h"

#include "Core/YRRng.h"
#include "YRPlanMeshParts.h"

namespace yr {
namespace mesh {

using namespace parts;
using hotel::Level;
using plan::P2;

namespace {

// ------------------------------------------------------------------ colours
constexpr Tint kBrass{.62f, .42f, .16f}, kChina{.86f, .85f, .80f}, kLinen{.93f, .90f, .82f}, kCream{.88f, .80f, .64f}, kBlack{.030f, .028f, .027f};
constexpr int kRooms = -1; // a zone that is none: folded passages all look alike

/** What a wing is done up in. */
struct Decor { Tint paper, wood, carpet, cloth; };
const Decor& DecorOf(const Level& L, int zone) {
  static const Decor all[] = {
      {{.58f, .235f, .27f}, {.44f, .235f, .14f}, {.56f, .66f, .42f}, {.24f, .38f, .24f}},   // wine, moss
      {{.50f, .64f, .46f}, {.36f, .195f, .12f}, {.88f, .33f, .30f}, {.50f, .13f, .13f}},   // bottle green, red
      {{1.0f, .80f, .50f}, {.46f, .245f, .135f}, {.58f, .46f, .72f}, {.30f, .24f, .42f}},  // ochre, plum
      {{.54f, .68f, .78f}, {.50f, .215f, .125f}, {.92f, .60f, .38f}, {.60f, .38f, .16f}}}; // slate blue, rust
  return all[zone >= 0 ? L.zones[static_cast<size_t>(zone)].look & 3 : 0];
}
bool StaffZone(const Level& L, int zone) { return zone >= 0 && L.zones[static_cast<size_t>(zone)].staff; }

/** A wall from its foot up: `low` to `band`, `mid` to `rail`, plaster above; and the floor and ceiling that go with it. */
struct Finish {
  Surface low = Surface::Panelling, mid = Surface::BellPaper, floor = Surface::WovenCarpet;
  Tint lowT, midT, topT, wood, floorT, ceil;
  double band = kPanelHigh, rail = 99;
  bool dado = true, skirt = false, cornice = true, upright = false;
};
Finish FinishOf(const Level& L, int zone, int kind) {
  const Decor& d = DecorOf(L, kind == hotel::Folded ? kRooms : zone);
  Finish f;
  f.lowT = f.wood = d.wood;
  f.midT = d.paper;
  f.topT = kCream;
  f.floorT = d.carpet;
  f.ceil = {.86f, .79f, .66f};
  switch (kind) {
    case hotel::Guest: case hotel::Odd:
      f.low = Surface::BellPaper; f.lowT = d.paper; f.band = .5; f.dado = false; f.skirt = true; f.cornice = kind == hotel::Guest; break;
    case hotel::Bath:
      f.low = f.floor = Surface::Tile; f.lowT = {.84f, .88f, .82f}; f.floorT = {.42f, .50f, .46f}; f.band = 1.5; f.mid = Surface::Plaster; f.midT = {.66f, .72f, .64f}; f.dado = true; f.wood = {.50f, .56f, .50f}; f.cornice = false; break;
    case hotel::Staff: case hotel::Back:
      f.low = f.mid = Surface::Plaster; f.lowT = {.30f, .37f, .31f}; f.midT = {.80f, .75f, .62f}; f.band = 1.2; f.dado = false; f.skirt = true; f.wood = {.24f, .26f, .22f}; f.floor = Surface::Timber; f.floorT = {.58f, .50f, .42f}; f.ceil = {.78f, .75f, .66f}; f.cornice = false; break;
    case hotel::Lounge: f.rail = 2.7; break;
    case hotel::Dining: f.rail = 2.9; f.floor = Surface::Parquet; f.floorT = {.66f, .48f, .32f}; break;
    case hotel::Ball: f.rail = 3.1; f.floor = Surface::Parquet; f.floorT = {.74f, .56f, .38f}; break;
    case hotel::Doorway:
      f.low = f.mid = f.floor = Surface::Wood; f.upright = true; f.dado = f.cornice = false; f.band = .5; break;
    case hotel::WayOut:
      f.low = f.mid = Surface::Plaster; f.lowT = f.midT = {.10f, .085f, .075f}; f.floor = Surface::Wood; f.floorT = {.12f, .08f, .06f}; f.ceil = {.08f, .07f, .06f}; f.dado = f.cornice = false; f.band = .5; break;
    default: break;
  }
  if (kind == hotel::Doorway) {
    f.lowT = f.midT = f.floorT = f.ceil = StaffZone(L, zone) ? Tint{.24f, .26f, .22f} : d.wood;
  }
  return f;
}

// ------------------------------------------------------------------ walls
/** Does the wall turn away from the room at this end, `y` up? Then what sticks out of it has to go round the corner. */
bool TurnsAway(const plan::Plan& m, P2 corner, P2 out, P2 n, double y) {
  constexpr double e = .03;
  return m.HeightAt(corner + out * e - n * e) > y && m.HeightAt(corner + out * e + n * e) > y;
}
bool Pillar(const plan::Plan& m, const plan::Side& s) {
  const int k = m.TopAt((s.a + s.b) * .5 - s.n * .06);
  return k >= 0 && m.shapes[static_cast<size_t>(k)].solid && m.shapes[static_cast<size_t>(k)].p.size() == 8;
}

void Upright(ChunkBuild& out, const Level& L, int side) {
  const plan::Plan& m = L.map;
  const plan::Side& s = m.sides[static_cast<size_t>(side)];
  const plan::Shape& open = m.shapes[static_cast<size_t>(s.shape)];
  Finish f = FinishOf(L, open.zone, open.kind);
  const P2 e = plan::Unit(s.b - s.a);
  const double l = plan::Length(s.b - s.a);
  const int fold = open.kind == hotel::Folded ? FoldAt(m, s.a) : -1;
  double from = plan::Dot(s.a, e);
  if (fold >= 0) { const plan::Fold& o = m.folds[static_cast<size_t>(fold)]; const P2 a = plan::ToFold(o, s.a), b = plan::ToFold(o, s.b); from = plan::Dot(a, plan::Unit(b - a)); }
  const bool pillar = l < .5 && Pillar(m, s);
  if (pillar) {
    f.low = Surface::Wood; f.mid = Surface::Plaster; f.midT = f.topT = {.90f, .84f, .72f}; f.upright = true; f.band = 1.1; f.dado = false; f.rail = 99;
    from = 0;
  }
  const V3 n{s.n.x, 0, s.n.z};
  const auto part = [&](Surface what, Tint t, double y0, double y1, float k0, float k1) {
    y0 = std::max(y0, s.y0);
    y1 = std::min(y1, s.y1);
    if (y1 - y0 < 1e-6) return;
    Writer w = W(out.main, what);
    Paint(w, t);
    const V3 c[4] = {{s.a.x, y0, s.a.z}, {s.b.x, y0, s.b.z}, {s.b.x, y1, s.b.z}, {s.a.x, y1, s.a.z}};
    if (what == Surface::Wood && f.upright) Face(w, c, n, {-y0, from, -y0, from + l, -y1, from + l, -y1, from}, {k0, k0, k1, k1});
    else Face(w, c, n, {from, -y0, from + l, -y0, from + l, -y1, from, -y1}, {k0, k0, k1, k1});
  };
  constexpr double foot = .34;
  const double high = open.height, head = std::max(high - .55, f.band + .02), last = std::min(f.rail, high);
  part(f.low, f.lowT, 0, foot, .60f, .96f);
  part(f.low, f.lowT, foot, f.band, .96f, 1);
  part(f.mid, f.midT, f.band, std::min(last, head), 1, 1);
  if (f.rail < high) { part(Surface::Plaster, f.topT, f.rail, head, 1, 1); part(Surface::Plaster, f.topT, head, high, 1, .74f); }
  else part(f.mid, f.midT, head, high, 1, .74f);

  // what runs along it: skirting, dado rail, picture rail, cornice
  if (open.kind != hotel::Doorway && open.kind != hotel::WayOut) {
    const V3 a{s.a.x, 0, s.a.z}, x{e.x, 0, e.z};
    const auto Run = [&](Surface what, Tint t, double y0, double y1, double deep, bool top, bool under, float shade) {
      if (y0 < s.y0 || y1 > s.y1) return;
      const bool ea = TurnsAway(m, s.a, e * -1, s.n, (y0 + y1) / 2), eb = TurnsAway(m, s.b, e, s.n, (y0 + y1) / 2);
      const double t0 = ea ? -deep : 0, t1 = l + (eb ? deep : 0);
      Writer w = W(out.main, what);
      Paint(w, t, shade);
      const auto At = [&](double u, double y, double z) { V3 q = Add(Add(a, x, u), n, z); q.y = y; return q; };
      const float one[4] = {1, 1, 1, 1};
      Face(w, {At(t0, y0, deep), At(t1, y0, deep), At(t1, y1, deep), At(t0, y1, deep)}, n, {from + t0, -y0, from + t1, -y0, from + t1, -y1, from + t0, -y1}, one);
      if (top) Face(w, {At(t0, y1, 0), At(t1, y1, 0), At(t1, y1, deep), At(t0, y1, deep)}, {0, 1, 0}, {from + t0, 0, from + t1, 0, from + t1, deep, from + t0, deep}, one);
      if (under) Face(w, {At(t0, y0, 0), At(t1, y0, 0), At(t1, y0, deep), At(t0, y0, deep)}, {0, -1, 0}, {from + t0, 0, from + t1, 0, from + t1, deep, from + t0, deep}, one);
      const V3 back{-x.x, 0, -x.z};
      if (ea) Face(w, {At(t0, y0, 0), At(t0, y0, deep), At(t0, y1, deep), At(t0, y1, 0)}, back, {0, -y0, deep, -y0, deep, -y1, 0, -y1}, one);
      if (eb) Face(w, {At(t1, y0, 0), At(t1, y0, deep), At(t1, y1, deep), At(t1, y1, 0)}, x, {0, -y0, deep, -y0, deep, -y1, 0, -y1}, one);
    };
    if (f.skirt) Run(Surface::Wood, f.wood, 0, .13, .014, true, false, .8f);
    if (f.dado) Run(open.kind == hotel::Bath ? Surface::Gloss : Surface::Wood, f.wood, f.band - .012, f.band + .036, .022, true, false, 1.1f);
    if (f.rail < high) Run(Surface::Wood, f.wood, f.rail - .03, f.rail + .02, .022, true, true, 1);
    if (f.cornice && s.y1 >= high - 1e-6 && !pillar) {
      const double deep = high > 3 ? .16 : .075, drop = high > 3 ? .20 : .095, y0 = high - drop;
      if (y0 > s.y0) {
        const double u0 = TurnsAway(m, s.a, e * -1, s.n, high - .02) ? -deep : 0, u1 = l + (TurnsAway(m, s.b, e, s.n, high - .02) ? deep : 0);
        Writer w = W(out.main, Surface::Plaster);
        Paint(w, f.ceil);
        const V3 p[4] = {{s.a.x, y0, s.a.z}, {s.b.x, y0, s.b.z}, Add({s.a.x + e.x * u1, high, s.a.z + e.z * u1}, n, deep), Add({s.a.x + e.x * u0, high, s.a.z + e.z * u0}, n, deep)};
        Face(w, p, Norm({n.x * drop, -deep, n.z * drop}), {from, 0, from + l, 0, from + u1, .2, from + u0, .2}, {.72f, .72f, .9f, .9f});
      }
    }
  }
  if (pillar && s.y0 <= 0) { // a ring at its foot and under the ceiling
    Writer w = W(out.main, Surface::Wood), g = W(out.main, Surface::Plaster);
    Paint(w, f.wood, .9);
    Paint(g, f.topT, .92);
    const Base b = Hanging((s.a + s.b) * .5, 0, s.n);
    for (int k = 0; k < 2; ++k) {
      Writer& q = k ? g : w;
      const double y0 = k ? high - .30 : 1.08, y1 = k ? high : 1.14, d = k ? .06 : .028, half = l / 2 + d * .42;
      Bar(q, b, -half, y0, -.02, half, y1, d, false, 1 | 2 | 16);
    }
    Paint(w, f.wood, .8);
    Bar(w, b, -l / 2 - .012, 0, -.02, l / 2 + .012, .22, .03, false, 1 | 2 | 4 | 16);
  }
  WallSolid(out, m, s);
}

/** Beams under the ceiling of a hall, crossing over its whole width. */
void Beams(Piece& p, const plan::Shape& s, const Finish& f) {
  if (s.p.size() != 4) return;
  P2 u = s.p[1] - s.p[0], v = s.p[3] - s.p[0];
  if (plan::Length(u) < plan::Length(v)) std::swap(u, v);
  const double lu = plan::Length(u), lv = plan::Length(v), deep = s.height > 5 ? .34 : .22, half = s.height > 5 ? .15 : .10;
  const P2 mid = s.p[0] + u * .5 + v * .5;
  const Base b = Standing(mid.x, mid.z, std::atan2(u.z, u.x));
  const int n = std::max(2, static_cast<int>(std::lround(lu / 3.2)));
  Writer w = W(p, Surface::Wood);
  Paint(w, f.wood, .95);
  const double up = s.height - deep;
  for (int k = 1; k < n; ++k) { const double x = lu * (static_cast<double>(k) / n - .5); Bar(w, b.On(0, 0, 0), x - half, up, -lv / 2, x + half, s.height, lv / 2, false, 8 | 16 | 32); }
}

// ------------------------------------------------------------------ doors, casings, pictures
void Casing(Piece& p, const Level& L, const hotel::Opening& o) {
  for (int k = 0; k < 2; ++k) {
    const P2 at = k ? o.b : o.a, n = k ? o.n : o.n * -1;
    const int room = L.map.FloorAt(at + n * .1);
    if (room < 0) continue;
    const plan::Shape& s = L.map.shapes[static_cast<size_t>(room)];
    if (s.kind == hotel::Folded) continue; // those are all alike, with a doorway or without
    const bool staff = s.kind == hotel::Back || s.kind == hotel::Staff;
    Writer w = W(p, Surface::Wood);
    Paint(w, staff ? Tint{.24f, .26f, .22f} : DecorOf(L, s.zone).wood, 1.08);
    const Base b = Hanging(at, 0, n, Hash01(at.x, at.z, 7) * 3);
    const double in = o.w / 2 - .012, wide = o.w > 1.5 ? .12 : .085, d = .030;
    Bar(w, b, -in - wide, 0, -.004, -in, o.h + wide, d, true, 4 | 16);
    Bar(w, b, in, 0, -.004, in + wide, o.h + wide, d, true, 4 | 16);
    Bar(w, b, -in, o.h - .012, -.004, in, o.h + wide, d, false, 1 | 2 | 16);
    Bar(w, b, -in - wide - .014, o.h + wide, -.004, in + wide + .014, o.h + wide + .026, d + .016, false, 16);
  }
}

/** Three figures on a small brass plate. */
void Number(Piece& p, const Base& b, int number) {
  Writer g = W(p, Surface::Gloss), c = W(p, Surface::Plate);
  Paint(g, kBrass);
  Bar(g, b, -.062, -.034, -.002, .062, .034, .005, false, 16);
  Paint(c, kBrass, 1.15);
  for (int k = 0, d = 100; k < 3; ++k, d /= 10) Cell(c, b.At(-.034 + .034 * k, 0, .0062), b.Dir(.0165, 0, 0), b.Dir(0, -.024, 0), b.z, kMarkDigits + number / d % 10, kMarkCols, kMarkRows, .72, .92);
}
void Knob(Piece& p, const Base& b) {
  Writer g = W(p, Surface::Gloss);
  Paint(g, kBrass);
  Lathe(g, b.Tip(kPi / 2), {{.026, 0}, {.024, .008}, {.010, .012}, {.012, .036}, {.029, .054}, {.020, .071}, {0, .074}}, 8);
}
/** A raised panel lying on something upright, its grain running up. */
void Panel(Writer& w, const Base& b, double half, double high, double raise) {
  const double in = raise * 1.8, a = b.off, l = std::hypot(raise, in);
  const float one[4] = {1, 1, 1, 1};
  const V3 lo[4] = {b.At(-half, -high, 0), b.At(half, -high, 0), b.At(half, high, 0), b.At(-half, high, 0)};
  const V3 up[4] = {b.At(-half + in, -high + in, raise), b.At(half - in, -high + in, raise), b.At(half - in, high - in, raise), b.At(-half + in, high - in, raise)};
  Face(w, up, b.z, {a - high, 0, a - high, half * 2, a + high, half * 2, a + high, 0}, one);
  for (int k = 0; k < 4; ++k) {
    const int n = (k + 1) & 3;
    const double e = k & 1 ? high : half, x = k == 1 ? 1 : k == 3 ? -1 : 0, y = k == 0 ? -1 : k == 2 ? 1 : 0;
    Face(w, {lo[k], lo[n], up[n], up[k]}, b.Dir(x * raise / l, y * raise / l, in / l), {a - e, 0, a + e, 0, a + e - in, l, a - e + in, l}, one);
  }
}
/** A door with four raised panels, `w` wide from the middle, standing `z` out of its base. */
void Leaf(Writer& w, const Base& b, double half, double high, double z, double raise) {
  for (int k = 0; k < 4; ++k) {
    const bool right = k & 1, up = k & 2;
    const double x0 = right ? .045 : -half + .11, x1 = right ? half - .11 : -.045, y0 = up ? high * .50 : .20, y1 = up ? high - .15 : high * .50 - .13;
    Panel(w, b.On((x0 + x1) / 2, (y0 + y1) / 2, z), (x1 - x0) / 2, (y1 - y0) / 2, raise);
  }
}

void ShutDoor(Piece& p, const Level& L, const hotel::Shut& d) {
  const plan::Shape& s = L.map.shapes[static_cast<size_t>(d.shape)];
  const bool staff = s.kind == hotel::Back;
  const Tint t = staff ? Tint{.24f, .26f, .22f} : DecorOf(L, s.zone).wood;
  const double off = Hash01(d.at.x, d.at.z, 8) * 5;
  const Base b = Hanging(d.at, 0, d.n, off);
  constexpr double half = .43, high = 2.03;
  Writer w = W(p, Surface::Wood);
  Paint(w, t, .82);
  Bar(w, b, -half, .006, -.004, half, high, .010, true, 1 | 2 | 4 | 8 | 16);
  Paint(w, t, .92);
  Leaf(w, b, half, high, .010, .010);
  Paint(w, t, 1.08);
  for (double q : {-1.0, 1.0}) Bar(w, b, std::min(q * half, q * (half + .085)), 0, -.004, std::max(q * half, q * (half + .085)), high + .085, .034, true, 4 | 16);
  Bar(w, b, -half, high, -.004, half, high + .085, .034, false, 1 | 2 | 16);
  Bar(w, b, -half - .1, high + .085, -.004, half + .1, high + .112, .048, false, 16);
  const double side = Hash01(d.at.z, d.at.x, 9) < .5 ? -1 : 1;
  Knob(p, b.On(side * (half - .055), .98, .010));
  if (!staff) Number(p, b.On(0, 1.70, .0105), d.number);
  // here and there somebody has left a light on
  Writer g = W(p, Surface::KeyGlow);
  const bool lit = Hash01(d.at.x + d.at.z, d.number, 10) < .13;
  Paint(g, {1.0f, .60f, .24f}, lit ? .55 : 0);
  Cell(g, b.At(0, .004, .0106), b.Dir(half - .01, 0, 0), b.Dir(0, -.0035, 0), b.z, kMarkSolid, kMarkCols, kMarkRows, .3, .3);
}

void PicturePiece(Piece& p, const hotel::Picture& i, int index, bool crooked) {
  Rng r(Hash(static_cast<uint32_t>(index), 17, 320));
  const Base b = Hanging(i.at, i.y, i.n, r() * 4).Roll(crooked ? CrookedBy(index) : 0);
  const double w = i.w / 2, h = i.h / 2, f = r.Range(.028, .05);
  const bool gilt = r.Chance(.5);
  Writer m = W(p, gilt ? Surface::Gloss : Surface::Wood);
  Paint(m, gilt ? Tint{.46f, .32f, .13f} : Tint{.20f, .11f, .07f});
  for (double s : {-1.0, 1.0}) {
    Bar(m, b, std::min(s * w, s * (w - f)), -h, .002, std::max(s * w, s * (w - f)), h, .026, true, 16);
    Bar(m, b, -w + f, std::min(s * h, s * (h - f)), .002, w - f, std::max(s * h, s * (h - f)), .024, false, 1 | 2 | 16);
  }
  Writer c = W(p, Surface::Picture);
  const double wide = w - f, high = h - f, a = wide / high; // cut to its shape, but never by much
  Cell(c, b.At(0, 0, .012), b.Dir(wide, 0, 0), b.Dir(0, -high, 0), b.z, i.look, kPictureCols, kPictureRows, a > 1 ? .985 : .985 * std::sqrt(a), a > 1 ? .985 / std::sqrt(a) : .985);
}

// ------------------------------------------------------------------ lamps
const std::vector<Ring>& Bell() { // up the inside is not seen; from its rim down the inside, then up round the outside
  static const std::vector<Ring> v = {{.012, .086}, {.060, .040}, {.070, -.034}, {.087, -.074, .03}, {.122, -.100, .06}, {.128, -.102, .06}, {.098, -.072, .03}, {.079, -.022}, {.058, .074}, {.026, .100}};
  return v;
}
void LampPiece(ChunkBuild& out, const Level& L, int index) {
  const plan::Lamp& l = L.map.lamps[static_cast<size_t>(index)];
  Base b = Standing(l.x, l.z, l.turn);
  b.o.y = l.y;
  const double top = L.map.HeightAt({l.x, l.z}) - l.y;
  Writer m = W(out.main, Surface::Gloss), g = W(out.main, Surface::ShadeGlass);
  Paint(m, kBrass);
  LensRef ref;
  ref.fixture = index;
  ref.first = static_cast<uint32_t>(g.b.Verts());
  const auto Cap = [&](const Base& q) { Lathe(m, q, {{.036, .088}, {.030, .108}, {.008, .128}}, 7); };
  if (l.within) {
    Lathe(g, b, Bell(), 10);
    Cap(b);
    Tube(m, b.At(0, .12, 0), b.At(0, top, 0), .0065, .0065, 5);
    // two leaves on the stem
    for (double s : {-1.0, 1.0}) {
      const V3 q[4] = {b.At(s * .004, .17, 0), b.At(s * .036, .23, .013), b.At(s * .060, .315, 0), b.At(s * .036, .23, -.013)};
      Sheet(m, q);
    }
  } else {
    // a crown of six round one
    constexpr double wide = .46;
    for (int k = 0; k < 6; ++k) Lathe(g, b.On(wide * std::cos(k * kPi / 3), 0, wide * std::sin(k * kPi / 3)), Bell(), 10);
    Lathe(g, b.On(0, -.10, 0), Bell(), 10);
    for (int k = 0; k < 6; ++k) {
      const double c = std::cos(k * kPi / 3), s = std::sin(k * kPi / 3);
      Cap(b.On(wide * c, 0, wide * s));
      const Ring arm[] = {{wide, .12}, {wide * .93, .21}, {wide * .70, .25}, {wide * .36, .20}, {.03, .30}};
      for (int j = 0; j < 4; ++j) Tube(m, b.At(arm[j].r * c, arm[j].y, arm[j].r * s), b.At(arm[j + 1].r * c, arm[j + 1].y, arm[j + 1].r * s), .009, .009, 5);
    }
    Cap(b.On(0, -.10, 0));
    Lathe(m, b, {{.012, .02}, {.045, .10}, {.052, .17}, {.026, .25}, {.040, .32}, {.014, .40}, {.010, top}}, 8);
  }
  ref.count = static_cast<uint32_t>(g.b.Verts()) - ref.first;
  out.warm.push_back(ref);
  Lathe(m, b, {{.050, top - .022}, {.058, top - .010}, {.058, top}}, 10);
}

// ------------------------------------------------------------------ furniture: +z is towards the wall behind it
struct Maker {
  Piece& p;
  const plan::Prop& o;
  const Decor& d;
  Rng r;
  Base b;
  double u, v;
  Tint wood;
  Maker(Piece& piece, const plan::Prop& prop, const Decor& decor) : p(piece), o(prop), d(decor), r(prop.look), b(Standing(prop.x, prop.z, prop.turn, Hash01(prop.x, prop.z, 11) * 7)), u(prop.w / 2), v(prop.d / 2), wood(decor.wood) {}
  Writer Of(Surface s, Tint t, double k = 1) const { Writer w = W(p, s); Paint(w, t, k); return w; }
  Tint Fabric() { static const Tint all[] = {{.46f, .13f, .15f}, {.20f, .32f, .20f}, {.60f, .41f, .17f}, {.24f, .30f, .39f}}; return r.Chance(.5) ? d.cloth : all[r.Int(4)]; }
  /** At a place on its front, seen from the room: z out of it. */
  Base Fore(double x, double y, double z) const { Base q = b.On(x, y, z); q.x = b.Dir(-1, 0, 0); q.z = b.Dir(0, 0, -1); return q; }
  void Leg(Writer& w, double x, double z, double y1, double r0 = .018, double r1 = .024) const { Tube(w, b.At(x, 0, z), b.At(x, y1, z), r0, r1, 6); }

  void Bed() {
    Writer w = Of(Surface::Wood, wood);
    const bool wide = o.w > 1.3;
    Bar(w, b, -u, .10, v - .06, u, 1.12, v - .01, true);            // head
    Bar(w, b, -u - .02, 1.12, v - .07, u + .02, 1.16, v, false, 0);
    Bar(w, b, -u, .10, -v + .01, u, .66, -v + .05, true);           // foot
    Bar(w, b, -u - .02, .66, -v, u + .02, .695, -v + .06, false, 0);
    for (double s : {-1.0, 1.0}) {
      Bar(w, b, std::min(s * u, s * (u - .035)), .20, -v + .05, std::max(s * u, s * (u - .035)), .36, v - .06, false, 0);
      for (double q : {v - .035, -v + .03}) Leg(w, s * (u - .035), q, .12, .02, .03);
    }
    Writer c = Of(Surface::Cloth, kLinen, .92);
    Soft(c, b, -u + .04, .30, -v + .06, u - .04, .52, v - .07, .035);
    const Tint cover = Fabric();
    Writer q = Of(Surface::Cloth, cover);
    Soft(q, b, -u + .015, .27, -v + .055, u - .015, .545, v - .72, .045);
    Paint(c, kLinen);
    Soft(c, b, -u + .012, .30, v - .76, u - .012, .558, v - .52, .03);   // the sheet, folded back
    for (int k = 0; k < (wide ? 2 : 1); ++k) {
      const double x = wide ? (k ? .36 : -.36) : 0;
      Soft(c, b.On(x, .54, v - .27).Tip(.18), -.31, -.05, -.17, .31, .09, .17, .06);
    }
    if (r.Chance(.35)) Soft(q, b, -u + .05, .55, -v + .12, u - .05, .60, -v + .50, .03); // a blanket at the foot
  }
  /** Folded linen in a pile, seen from the front and the sides. */
  void Pile(Writer& c, double x0, double x1, double y0, double y1, double z0, double z1, int folds, Tint t) {
    const V3 fore = b.Dir(0, 0, -1), left = b.Dir(-1, 0, 0), right = b.Dir(1, 0, 0);
    for (int j = 0; j < folds; ++j) {
      const double a = y0 + (y1 - y0) * j / folds, e = y0 + (y1 - y0) * (j + 1) / folds, in = r.Range(0, .012), at = r() * .4;
      Paint(c, t, .94 + .06 * r());
      const float k[4] = {.52f, .52f, 1, 1};
      const double uv[8] = {x0 + at, a, x1 + at, a, x1 + at, e, x0 + at, e}, up[8] = {z0, a, z1, a, z1, e, z0, e};
      Face(c, {b.At(x0, a, z0 + in), b.At(x1, a, z0 + in), b.At(x1, e, z0 + in + .006), b.At(x0, e, z0 + in + .006)}, fore, uv, k);
      Face(c, {b.At(x0, a, z0 + in), b.At(x0, a, z1), b.At(x0, e, z1), b.At(x0, e, z0 + in + .006)}, left, up, k);
      Face(c, {b.At(x1, a, z0 + in), b.At(x1, a, z1), b.At(x1, e, z1), b.At(x1, e, z0 + in + .006)}, right, up, k);
      if (j == folds - 1) Face(c, {b.At(x0, e, z0 + in + .006), b.At(x1, e, z0 + in + .006), b.At(x1, e, z1), b.At(x0, e, z1)}, {0, 1, 0}, {x0, z0, x1, z0, x1, z1, x0, z1}, {1, 1, 1, 1});
    }
  }
  void Drawers(Writer& w, double x0, double x1, double y0, double y1, int n) const {
    Writer g = Of(Surface::Gloss, kBrass);
    for (int k = 0; k < n; ++k) {
      const double a = y0 + (y1 - y0) * k / n + .012, c = y0 + (y1 - y0) * (k + 1) / n - .012;
      Bar(w, b, x0 + .012, a, -v - .012, x1 - .012, c, -v, false, 32);
      Lathe(g, b.On((x0 + x1) / 2, (a + c) / 2, -v - .012).Tip(-kPi / 2), {{.006, 0}, {.006, .012}, {.013, .018}, {.010, .027}, {0, .029}}, 7);
    }
  }
  void Nightstand() {
    Writer w = Of(Surface::Wood, wood, .95);
    for (double x : {-1.0, 1.0}) for (double z : {-1.0, 1.0}) Leg(w, x * (u - .025), z * (v - .025), .2, .012, .02);
    Bar(w, b, -u + .01, .18, -v + .01, u - .01, o.h - .025, v, true, 0);
    Paint(w, wood, 1.08);
    Bar(w, b, -u, o.h - .025, -v, u, o.h, v, false, 0);
    v -= .01;
    Drawers(w, -u + .01, u - .01, .20, o.h - .03, 2);
    v += .01;
    if (r.Chance(.45)) { // a small bell, for whoever wants something
      Writer g = Of(Surface::Gloss, kBrass);
      Lathe(g, b.On(-.08, o.h, .02), {{.036, 0}, {.030, .012}, {.024, .030}, {.010, .042}, {.005, .046}, {.006, .070}, {0, .074}}, 10);
    } else if (r.Chance(.5)) {
      Writer c = Of(Surface::Cloth, Fabric(), .8);
      Bar(c, b.On(.05, o.h, 0), -.055, 0, -.08, .055, .03, .08, false, 4);
    }
  }
  void Wardrobe() {
    Writer w = Of(Surface::Wood, wood, .85);
    Bar(w, b, -u + .02, 0, -v + .03, u - .02, .09, v, false);
    Bar(w, b, -u + .01, .09, -v + .02, u - .01, o.h - .06, v, true);
    Paint(w, wood, 1.05);
    Bar(w, b, -u - .015, o.h - .06, -v, u + .015, o.h, v, false, 0);
    for (int k = 0; k < 2; ++k) {
      const double x0 = k ? .004 : -u + .025, x1 = k ? u - .025 : -.004;
      Paint(w, wood, .95);
      Bar(w, b, x0, .12, -v + .004, x1, o.h - .09, -v + .02, true, 32);
      Paint(w, wood, 1.02);
      for (int j = 0; j < 2; ++j) {
        const double y0 = j ? 1.0 : .20, y1 = j ? o.h - .17 : .90, mx = (x0 + x1) / 2, my = (y0 + y1) / 2;
        Panel(w, Fore(mx, my, -v + .004), (x1 - x0) / 2 - .055, (y1 - y0) / 2, .010);
      }
      Writer g = Of(Surface::Gloss, kBrass);
      Lathe(g, b.On(k ? .035 : -.035, .98, -v + .004).Tip(-kPi / 2), {{.007, 0}, {.007, .014}, {.015, .022}, {.011, .032}, {0, .034}}, 8);
    }
  }
  void Desk() {
    Writer w = Of(Surface::Wood, wood);
    Bar(w, b, -u, o.h - .035, -v, u, o.h, v, false, 0);
    Paint(w, wood, .9);
    Bar(w, b, -u + .03, o.h - .15, -v + .03, u - .03, o.h - .035, v - .02, false);
    for (double x : {-1.0, 1.0}) for (double z : {-1.0, 1.0}) Leg(w, x * (u - .05), z * (v - .05), o.h - .14, .014, .024);
    v -= .03;
    Drawers(w, -u + .06, -.02, o.h - .145, o.h - .04, 1);
    Drawers(w, .02, u - .06, o.h - .145, o.h - .04, 1);
    v += .03;
    Writer c = Of(Surface::Cloth, {.12f, .20f, .13f});
    Bar(c, b, -.26, o.h, -v + .06, .26, o.h + .004, v - .16, false);
    Writer q = Of(Surface::Plaster, {.95f, .91f, .78f});
    Bar(q, b.On(.03, o.h + .004, -.06), -.10, 0, -.14, .10, .002, .14, false); // nothing is written on it
    Writer g = Of(Surface::Gloss, kBlack);
    Lathe(g, b.On(-.36, o.h, .10), {{.034, 0}, {.036, .02}, {.028, .045}, {.016, .05}, {.016, .02}, {0, .02}}, 9);
  }
  void Chair() {
    Writer w = Of(Surface::Wood, wood, .95);
    constexpr double seat = .44;
    for (double x : {-1.0, 1.0}) {
      Leg(w, x * (u - .03), -v + .03, seat, .012, .018);
      Tube(w, b.At(x * (u - .035), 0, v - .03), b.At(x * (u - .035), seat, v - .045), .013, .018, 6);
      Tube(w, b.At(x * (u - .035), seat, v - .045), b.At(x * (u - .045), o.h, v - .005), .017, .012, 6);
      Bar(w, b, x * (u - .035) - .008, .16, -v + .03, x * (u - .035) + .008, .185, v - .035, false, 0);
    }
    Bar(w, b, -u + .015, seat - .05, -v + .015, u - .015, seat, v - .03, false, 0);
    const Base q = b.On(0, seat, v - .045).Tip(.085);
    Bar(w, q, -u + .04, .40, -.012, u - .04, .475, .010, false, 0);
    for (int k = -1; k < 2; ++k) Bar(w, q, k * .085 - .014, .10, -.006, k * .085 + .014, .41, .006, true, 0);
    Bar(w, q, -u + .04, .075, -.008, u - .04, .105, .008, false, 0);
    Writer c = Of(Surface::Cloth, Fabric());
    Soft(c, b, -u + .03, seat - .01, -v + .025, u - .03, seat + .04, v - .06, .025);
  }
  void Seat(int places) { // an armchair, or a sofa for two or three
    const Tint t = Fabric();
    Writer w = Of(Surface::Wood, wood, .8), c = Of(Surface::Cloth, t);
    for (double x : {-1.0, 1.0}) for (double z : {-1.0, 1.0}) Leg(w, x * (u - .06), z * (v - .06), .12, .016, .028);
    Soft(c, b, -u + .02, .10, -v + .03, u - .02, .30, v - .01, .02);
    const double arm = .15, in = u - arm;
    for (double x : {-1.0, 1.0}) Soft(c, b, x < 0 ? -u : in, .12, -v + .02, x < 0 ? -in : u, .62, v - .05, .06);
    Soft(c, b.On(0, .12, v - .20).Tip(.10), -u + .015, 0, -.02, u - .015, o.h - .125, .145, .065);
    Paint(c, t, 1.12);
    for (int k = 0; k < places; ++k) {
      const double x0 = -in + 2 * in * k / places + .006, x1 = -in + 2 * in * (k + 1) / places - .006;
      Soft(c, b, x0, .28, -v + .005, x1, .455, v - .20, .045);
      Soft(c, b.On(0, .44, v - .215).Tip(.14), x0, 0, -.13, x1, o.h - .50, 0, .05);
    }
    if (places > 1 && r.Chance(.6)) { Paint(c, Fabric()); Soft(c, b.On(-in + .22, .46, v - .36).Tip(-1.15), -.19, -.05, -.19, .19, .06, .19, .05); }
  }
  void Lilies(double x, double y, double z) { // the flower of the house in a vase
    Writer g = Of(Surface::Gloss, kChina), l = Of(Surface::Cloth, {.20f, .36f, .13f}), f = Of(Surface::Gloss, {.95f, .93f, .84f});
    const Base q = b.On(x, y, z);
    Lathe(g, q, {{.034, 0}, {.048, .03}, {.044, .08}, {.022, .13}, {.030, .155}, {.024, .150}, {.016, .10}}, 10);
    for (int k = 0; k < 5; ++k) {
      const double t = k * 1.3 + r.Range(-.3, .3), a = r.Range(.05, .12), h = r.Range(.14, .22);
      const V3 s = q.At(0, .13, 0), m = q.At(a * .5 * std::cos(t), .13 + h * .8, a * .5 * std::sin(t)), e = q.At(a * std::cos(t), .13 + h, a * std::sin(t)), w = q.Dir(-std::sin(t) * .02, 0, std::cos(t) * .02);
      if (k & 1) { Sheet(l, {Add(s, w, .4), Add(m, w), Add(m, w, -1), Add(s, w, -.4)}); Sheet(l, {Add(m, w), Add(e, w, .2), Add(e, w, -.2), Add(m, w, -1)}); continue; }
      Tube(l, s, m, .0022, .0020, 3);
      Tube(l, m, e, .0020, .0015, 3);
      for (int j = 0; j < 3; ++j) { const double at = 1 - j * .3; Base bell = q; bell.o = Add(m, Sub(e, m), at); bell.o.y -= .022; Lathe(f, bell, {{.011, 0, .1}, {.009, .008}, {.007, .016}, {0, .021}}, 6); }
    }
  }
  void TablePiece() {
    Writer w = Of(Surface::Wood, wood);
    const double t = .032, in = o.w > .8 ? .07 : .04;
    Bar(w, b, -u, o.h - t, -v, u, o.h, v, false, 0);
    Paint(w, wood, .88);
    Bar(w, b, -u + in, o.h - t - .08, -v + in, u - in, o.h - t, v - in, false);
    for (double x : {-1.0, 1.0}) for (double z : {-1.0, 1.0}) Leg(w, x * (u - in - .01), z * (v - in - .01), o.h - t - .02, .016, .028);
    if (o.h < .5 || o.w < .8) Lilies(0, o.h, 0);
  }
  void RoundTable() {
    Writer w = Of(Surface::Wood, wood, .8), c = Of(Surface::Cloth, kLinen);
    Lathe(w, b, {{.26, 0}, {.24, .04}, {.05, .10}, {.045, .5}}, 10);
    Lathe(c, b, {{u + .030, .30, .035}, {u + .012, .52, .02}, {u - .004, .735}, {u - .02, o.h}, {0, o.h + .001}}, 20);
    Lilies(0, o.h, 0);
    Writer g = Of(Surface::Gloss, kChina);
    for (int k = 0; k < 4; ++k) { // laid for four who are not coming
      const double t = kPi / 4 + k * kPi / 2, x = .38 * std::cos(t), z = .38 * std::sin(t);
      Lathe(g, b.On(x, o.h, z), {{.055, .002}, {.115, .013}, {.112, .016}, {.062, .006}, {0, .006}}, 12);
    }
  }
  void Rug() {
    Writer c = Of(Surface::WovenCarpet, {std::min(1.f, d.cloth.r * 1.7f), std::min(1.f, d.cloth.g * 1.6f), std::min(1.f, d.cloth.b * 1.6f)}), e = Of(Surface::Cloth, d.cloth, .9);
    constexpr double edge = .10;
    Bar(c, b, -u + edge, 0, -v + edge, u - edge, o.h, v - edge, false, 1 | 2 | 4 | 16 | 32);
    for (double s : {-1.0, 1.0}) {
      Bar(e, b, std::min(s * u, s * (u - edge)), 0, -v, std::max(s * u, s * (u - edge)), o.h, v, false);
      Bar(e, b, -u + edge, 0, std::min(s * v, s * (v - edge)), u - edge, o.h, std::max(s * v, s * (v - edge)), false, 1 | 2 | 4);
    }
  }
  void Tub() {
    Writer g = Of(Surface::Gloss, kChina), m = Of(Surface::Gloss, kBrass, .9);
    // an oval, wider at its rim, and hollow
    const std::vector<Ring> cut = {{.80, .10}, {.93, .30}, {.97, o.h - .03}, {1.0, o.h - .015}, {.985, o.h}, {.90, o.h}, {.86, o.h - .03}, {.78, .24}, {.62, .17}, {0, .16}};
    Base q = b;
    Writer raw = g;
    const size_t first = raw.b.Verts();
    Lathe(raw, q, cut, 20);
    for (size_t k = first; k < raw.b.Verts(); ++k) { // drawn out to its length and width
      float* at = &raw.b.pos[k * 3];
      float* n = &raw.b.nrm[k * 3];
      const V3 l = Sub({at[0], at[1], at[2]}, b.o);
      const double x = Dot(l, b.x) * u, z = Dot(l, b.z) * v, a = Dot({n[0], n[1], n[2]}, b.x) / u, c = Dot({n[0], n[1], n[2]}, b.z) / v;
      const V3 w = b.At(x, l.y, z), t = Norm(b.Dir(a, n[1], c));
      at[0] = static_cast<float>(w.x); at[1] = static_cast<float>(w.y); at[2] = static_cast<float>(w.z);
      n[0] = static_cast<float>(t.x); n[1] = static_cast<float>(t.y); n[2] = static_cast<float>(t.z);
    }
    for (double x : {-.62, .62}) for (double z : {-.6, .6}) Tube(m, b.At(x * u, 0, z * v), b.At(x * u * .95, .16, z * v * .95), .022, .034, 6);
    const double side = r.Chance(.5) ? 1 : -1;
    Tube(m, b.At(side * u * .82, o.h - .02, 0), b.At(side * u * .82, o.h + .16, 0), .014, .014, 7);
    Tube(m, b.At(side * u * .82, o.h + .155, 0), b.At(side * u * .60, o.h + .11, 0), .014, .011, 7);
    for (double z : {-.08, .08}) Lathe(m, b.On(side * u * .84, o.h, z), {{.014, 0}, {.012, .05}, {.028, .058}, {.028, .070}, {0, .074}}, 7);
  }
  void Basin() {
    Writer g = Of(Surface::Gloss, kChina), m = Of(Surface::Gloss, kBrass, .9);
    Lathe(g, b.On(0, 0, .04), {{.13, 0}, {.11, .03}, {.075, .12}, {.07, .5}, {.11, .66}}, 12);
    Soft(g, b, -u, o.h - .16, -v, u, o.h - .012, v, .03);
    Soft(g, b, -u, o.h - .02, v - .09, u, o.h + .03, v, .015);
    Paint(g, kChina, .62); // the hollow
    Lathe(g, b.On(0, o.h - .0115, -.035), {{.175, 0}, {.165, .0012}, {.10, .0018}, {0, .002}}, 14);
    Tube(m, b.At(0, o.h, v - .06), b.At(0, o.h + .10, v - .06), .011, .011, 6);
    Tube(m, b.At(0, o.h + .098, v - .06), b.At(0, o.h + .075, v - .17), .010, .008, 6);
    for (double x : {-.12, .12}) Lathe(m, b.On(x, o.h + .02, v - .05), {{.012, 0}, {.010, .03}, {.024, .036}, {.022, .046}, {0, .05}}, 7);
  }
  void Toilet() {
    Writer g = Of(Surface::Gloss, kChina), w = Of(Surface::Wood, wood, .9);
    Soft(g, b, -u + .01, .40, v - .19, u - .01, o.h - .03, v - .01, .025);
    Soft(g, b, -u, o.h - .035, v - .20, u, o.h, v, .015);
    Lathe(g, b.On(0, 0, -.06), {{.13, 0}, {.11, .05}, {.10, .16}, {.16, .30}, {.19, .385}}, 14);
    Bar(g, b, -.09, .02, .02, .09, .40, v - .06, true);
    Lathe(w, b.On(0, .385, -.07), {{.195, 0}, {.20, .012}, {.19, .028}, {0, .032}}, 14);
  }
  void Linen() {
    Writer w = Of(Surface::Wood, {.52f, .44f, .33f}), c = Of(Surface::Cloth, kLinen);
    for (double x : {-1.0, 1.0}) Bar(w, b, std::min(x * u, x * (u - .025)), 0, -v, std::max(x * u, x * (u - .025)), o.h, v, true);
    Bar(w, b, -u + .025, .02, v - .012, u - .025, o.h, v, true, 1 | 2 | 4 | 32);
    constexpr int n = 5;
    for (int k = 0; k <= n; ++k) {
      const double y = .06 + (o.h - .085) * k / n;
      Paint(w, {.52f, .44f, .33f});
      Bar(w, b, -u + .025, y, -v + .005, u - .025, y + .022, v - .012, false, 1 | 2);
      if (k == n) break;
      const double room = (o.h - .085) / n - .05;
      for (double x = -u + .05; x < u - .22;) { // folded, all to one edge
        const double wide = r.Range(.24, .36);
        if (x + wide > u - .03) break;
        const double high = room * r.Range(.45, .95);
        const int folds = std::max(1, static_cast<int>(high / .055));
        const Tint t = r.Chance(.75) ? kLinen : Tint{.70f, .74f, .70f};
        Pile(c, x, x + wide, y + .022, y + .022 + high, -v + .03, v - .05, folds, t);
        x += wide + r.Range(.02, .05);
      }
    }
  }
  void Trolley() {
    Writer m = Of(Surface::Gloss, {.40f, .40f, .37f}), c = Of(Surface::Cloth, kLinen), k = Of(Surface::Gloss, kBlack), g = Of(Surface::Cloth, {.42f, .38f, .28f});
    for (double x : {-1.0, 1.0}) for (double z : {-1.0, 1.0}) {
      Tube(m, b.At(x * (u - .02), .10, z * (v - .02)), b.At(x * (u - .02), o.h - .06, z * (v - .02)), .011, .011, 6);
      Tube(k, b.At(x * (u - .05) - .02, .05, z * (v - .05)), b.At(x * (u - .05) + .02, .05, z * (v - .05)), .05, .05, 10);
      for (double s : {-1.0, 1.0}) Disc(k, b.At(x * (u - .05) + s * .02, .05, z * (v - .05)), b.Dir(s, 0, 0), .05, 10);
    }
    for (double y : {.16, .52, .84}) Bar(m, b, -u + .30, y - .015, -v + .01, u - .01, y, v - .01, false, 0);
    Soft(g, b, -u + .01, .14, -v + .02, -u + .30, .92, v - .02, .04); // the bag
    Tube(m, b.At(-u + .02, o.h - .06, -v + .02), b.At(-u + .02, o.h - .06, v - .02), .012, .012, 6);
    Tube(m, b.At(u - .02, o.h - .06, -v + .02), b.At(u - .02, o.h - .06, v - .02), .012, .012, 6);
    for (double y : {.16, .52, .84}) for (int j = 0; j < 2; ++j) { const double x0 = -u + .34 + j * .34, h = r.Range(.08, y > .8 ? .12 : .26); Pile(c, x0, x0 + .29, y, y + h, -v + .05, v - .05, 1 + static_cast<int>(h / .06), kLinen); }
  }
  void Plant() {
    Writer g = Of(Surface::Gloss, r.Chance(.5) ? kChina : Tint{.16f, .27f, .24f}), s = Of(Surface::Cloth, {.10f, .075f, .05f}), l = Of(Surface::Cloth, {.17f, .34f, .11f});
    const double rad = std::min(u, v);
    Lathe(g, b, {{rad * .62, 0}, {rad * .72, .05}, {rad * .92, .30}, {rad * .98, .36}, {rad, .40}, {rad * .90, .40}, {rad * .86, .35}}, 14);
    Lathe(s, b, {{rad * .88, .35}, {0, .37}}, 10);
    const int n = 11;
    for (int k = 0; k < n; ++k) { // broad leaves, rising and then falling over
      const double t = k * 2.4 + r.Range(-.2, .2), far = (k < 4 ? .12 : .30) * r.Range(.8, 1.1), high = (k < 4 ? .92 : .62) * r.Range(.85, 1.05) * (o.h - .38);
      const double wide = r.Range(.045, .07);
      V3 last{}, side{};
      Paint(l, {.17f, .34f, .11f}, r.Range(.75, 1.2));
      constexpr int m = 5;
      for (int j = 0; j <= m; ++j) {
        const double q = static_cast<double>(j) / m, out = .02 + far * q * q * 1.05, up = .36 + high * (1.55 * q - .55 * q * q) - .10 * q * q * q, w = wide * std::sin(kPi * std::min(.985, .10 + .90 * q));
        const V3 at = b.At(out * std::cos(t), up, out * std::sin(t)), a = b.Dir(-std::sin(t) * w, 0, std::cos(t) * w);
        if (j) Sheet(l, {Add(last, side), Add(at, a), Add(at, a, -1), Add(last, side, -1)});
        last = at;
        side = a;
      }
    }
  }
  void Phonograph() {
    Writer w = Of(Surface::Wood, wood), g = Of(Surface::Gloss, kBrass), k = Of(Surface::Gloss, kBlack);
    for (double x : {-1.0, 1.0}) for (double z : {-1.0, 1.0}) Leg(w, x * (u - .05), z * (v - .05), .16, .014, .026);
    Bar(w, b, -u + .02, .14, -v + .02, u - .02, .74, v - .02, true);
    Bar(w, b, -u, .74, -v, u, .80, v, false, 0);
    Paint(w, wood, 1.1);
    for (double s : {-1.0, 1.0}) Panel(w, Fore(s * (u - .02) / 2, .45, -v + .02), .10, .22, .010);
    Lathe(k, b.On(-.03, .80, -.02), {{.015, 0}, {.015, .014}, {.15, .016}, {.15, .021}, {.045, .0215}}, 20);
    Paint(k, {.42f, .10f, .10f});
    Lathe(k, b.On(-.03, .8215, -.02), {{.045, 0}, {0, .001}}, 12);
    // the horn is one of the house's own flowers
    const Base h = b.On(.10, .86, v - .10);
    Tube(g, b.At(.10, .80, v - .10), h.At(0, .16, 0), .016, .013, 8);
    Base n = b.On(.10, 1.02, v - .10);
    n = n.Tip(-1.12);
    Tube(g, h.At(0, .155, 0), n.At(0, .04, 0), .014, .016, 8);
    Lathe(g, n, {{.013, .02}, {.022, .10}, {.044, .20}, {.088, .30}, {.150, .37, .03}, {.205, .405, .07}, {.196, .402, .07}, {.142, .362, .03}, {.080, .292}, {.036, .19}, {.010, .10}}, 16);
    Tube(g, b.At(.10, .90, v - .10), b.At(-.07, .84, -.06), .007, .007, 5);
    Tube(g, b.At(-.07, .84, -.06), b.At(-.07, .822, -.06), .010, .010, 6);
    Tube(g, b.At(u - .01, .55, 0), b.At(u + .04, .55, 0), .006, .006, 5);
    Tube(g, b.At(u + .04, .55, 0), b.At(u + .04, .46, .02), .006, .006, 5);
  }
  void Counter() {
    Writer q = Of(Surface::Panelling, wood), w = Of(Surface::Wood, wood), g = Of(Surface::Gloss, kBrass);
    const double scale = (o.h - .05) / kPanelHigh;
    const auto Front = [&](double x0, double z0, double x1, double z1, V3 n) {
      const double l = std::hypot(x1 - x0, z1 - z0), most = std::max(1.0, std::round(l / (kPanelHigh / 2))) * kPanelHigh / 2;
      const V3 c[4] = {b.At(x0, 0, z0), b.At(x1, 0, z1), b.At(x1, o.h - .05, z1), b.At(x0, o.h - .05, z0)};
      Face(q, c, n, {0, 0, most, 0, most, -(o.h - .05) / scale, 0, -(o.h - .05) / scale}, {.62f, .62f, 1, 1});
    };
    Front(-u, -v, u, -v, b.Dir(0, 0, -1));
    Front(-u, v, u, v, b.Dir(0, 0, 1));
    Front(-u, -v, -u, v, b.Dir(-1, 0, 0));
    Front(u, -v, u, v, b.Dir(1, 0, 0));
    Bar(w, b, -u - .04, o.h - .05, -v - .04, u + .04, o.h, v + .04, false, 0);
    // the bell, and a book with nobody in it
    Lathe(g, b.On(u * .35, o.h, -.10), {{.060, 0}, {.060, .008}, {.050, .012}, {.046, .034}, {.026, .050}, {.006, .054}, {.006, .064}, {0, .066}}, 12);
    Writer c = Of(Surface::Cloth, {.24f, .07f, .07f}), e = Of(Surface::Plaster, {.93f, .88f, .74f});
    const Base k = b.On(-u * .25, o.h, 0);
    Bar(c, k, -.24, 0, -.17, .24, .010, .17, false);
    Bar(e, k, -.23, .010, -.16, -.006, .026, .16, false);
    Bar(e, k, .006, .010, -.16, .23, .022, .16, false);
  }
  void Radiator() {
    Writer m = Of(Surface::Gloss, {.74f, .70f, .58f}), g = Of(Surface::Gloss, kBrass, .8);
    const int n = std::max(4, static_cast<int>(o.w / .062));
    for (int k = 0; k < n; ++k) { const double x = -u + o.w * (k + .5) / n; Soft(m, b, x - .024, .07, -v, x + .024, o.h, v - .015, .02); }
    for (double y : {.13, o.h - .09}) Tube(m, b.At(-u + .02, y, 0), b.At(u - .02, y, 0), .022, .022, 6);
    for (double x : {-1.0, 1.0}) Bar(m, b, x * (u - .05) - .018, 0, -.04, x * (u - .05) + .018, .08, .04, true);
    Tube(g, b.At(u - .03, .13, 0), b.At(u + .045, .13, 0), .012, .012, 6);
    Tube(g, b.At(u + .045, 0, 0), b.At(u + .045, .17, 0), .010, .010, 6);
  }
};

void Thing(ChunkBuild& out, const Level& L, const plan::Prop& o) {
  Maker k(out.main, o, DecorOf(L, L.map.shapes[static_cast<size_t>(o.shape)].zone));
  double high = o.h;
  bool round = false;
  using hotel::Thing;
  switch (static_cast<Thing>(o.kind)) {
    case Thing::Bed: k.Bed(); break;
    case Thing::Nightstand: k.Nightstand(); break;
    case Thing::Wardrobe: k.Wardrobe(); break;
    case Thing::Desk: k.Desk(); break;
    case Thing::Chair: k.Chair(); break;
    case Thing::Armchair: k.Seat(1); break;
    case Thing::Sofa: k.Seat(2); break;
    case Thing::Table: k.TablePiece(); break;
    case Thing::RoundTable: k.RoundTable(); round = true; break;
    case Thing::Rug: k.Rug(); return;
    case Thing::Tub: k.Tub(); break;
    case Thing::Basin: k.Basin(); break;
    case Thing::Toilet: k.Toilet(); break;
    case Thing::Linen: k.Linen(); break;
    case Thing::Trolley: k.Trolley(); break;
    case Thing::Plant: k.Plant(); round = true; break;
    case Thing::Phonograph: k.Phonograph(); break;
    case Thing::Counter: k.Counter(); break;
    case Thing::Radiator: k.Radiator(); break;
    case Thing::Column: break;
  }
  if (!round) { out.solid.push_back({o.x, o.z, o.turn, o.w / 2, o.d / 2, 0, high}); return; }
  for (int i = 0; i < 4; ++i) out.solid.push_back({o.x, o.z, o.turn + (i + .5) * kPi / 4, o.w * .5 * std::cos(kPi / 8), o.w * .5 * std::sin(kPi / 8), 0, high});
}

/** The sign of the house, in brass: on the way out, and on the lever that opens it. */
void Emblem(Piece& p, const Base& b) {
  Writer g = W(p, Surface::Gloss);
  Paint(g, kBrass, 1.1);
  const V3 stem[] = {b.At(-.035, -.10, .006), b.At(-.040, .02, .010), b.At(-.020, .075, .012), b.At(.020, .088, .012), b.At(.055, .070, .010)};
  for (int k = 0; k < 4; ++k) Tube(g, stem[k], stem[k + 1], .0045, .0042, 6);
  const double at[3][3] = {{-.012, .066, 1}, {.024, .076, .85}, {.055, .062, .7}};
  for (const double (&q)[3] : at) {
    Base bell = b.On(q[0], q[1], .012);
    const double s = q[2];
    Lathe(g, bell, {{.024 * s, -.046 * s, .06}, {.017 * s, -.034 * s}, {.014 * s, -.014 * s}, {.006 * s, -.002 * s}, {0, 0}}, 10);
  }
  for (double s : {-1.0, 1.0}) Sheet(g, {b.At(-.035, -.10, .004), b.At(-.035 + s * .034, -.045, .012), b.At(-.036 + s * .050, .025, .006), b.At(-.036 + s * .014, -.035, .008)});
}

} // namespace

double CrookedBy(int picture) { return (picture & 1 ? 1 : -1) * (.17 + .07 * (picture * 7 % 5) / 4); }

ChunkBuild BuildHotelChunk(const Level& L, int chunk, const hotel::Keeper& keeper) {
  ChunkBuild out;
  out.chunk = chunk;
  out.lens[1] = Surface::ShadeGlass;
  const plan::Chunk& c = L.map.chunks[static_cast<size_t>(chunk)];
  const hotel::Dressing& d = L.dressing[static_cast<size_t>(chunk)];
  for (int k : c.shapes) {
    const plan::Shape& s = L.map.shapes[static_cast<size_t>(k)];
    if (s.solid) continue;
    const Finish f = FinishOf(L, s.zone, s.kind);
    LayFlat(out.main, L.map, k, s.kind == hotel::Folded, {f.floor, f.floorT}, {s.kind == hotel::Doorway ? Surface::Wood : Surface::Plaster, f.ceil});
    if (s.kind == hotel::Lounge || s.kind == hotel::Dining || s.kind == hotel::Ball) Beams(out.main, s, f);
  }
  for (int k : c.sides) Upright(out, L, k);
  for (int k : c.props) Thing(out, L, L.map.props[static_cast<size_t>(k)]);
  for (int k : c.lamps) LampPiece(out, L, k);
  for (int k : d.openings) Casing(out.main, L, L.openings[static_cast<size_t>(k)]);
  for (int k : d.shuts) ShutDoor(out.main, L, L.shuts[static_cast<size_t>(k)]);
  for (int k : d.pictures) PicturePiece(out.main, L.pictures[static_cast<size_t>(k)], k, keeper.Untidy(hotel::PictureThing(k)));
  return out;
}

DoorLeaf BuildHotelDoor(const Level& L) {
  const hotel::DoorOut& d = L.door;
  DoorLeaf out;
  const P2 in{std::cos(d.turn), std::sin(d.turn)}, across = plan::Left(in), at{d.x, d.z};
  const P2 hinge = at - in * .02 - across * (d.w / 2);
  out.x = hinge.x;
  out.z = hinge.z;
  out.swing = -1;
  out.shut = {(at - in * .02).x, (at - in * .02).z, d.turn, .05, d.w / 2, 0, d.h};
  // seen from the corridor, looking along `in`: x runs from the hinge towards the lock
  Base b;
  b.o = {0, 0, 0};
  b.x = {across.x, 0, across.z};
  b.z = {-in.x, 0, -in.z};
  b.off = 2.3;
  Writer w = W(out.piece, Surface::Wood), g = W(out.piece, Surface::Gloss);
  const Tint dark{.17f, .075f, .048f};
  Paint(w, dark, .85);
  Bar(w, b, .006, .008, -.024, d.w - .006, d.h - .006, .024, true, 0);
  Paint(w, dark);
  const Base mid = b.On(d.w / 2, 0, 0);
  Leaf(w, mid, d.w / 2, d.h, .024, .014);
  Knob(out.piece, b.On(d.w - .09, .98, .024));
  Emblem(out.piece, b.On(d.w / 2, 1.60, .040));
  // the hook the bar lies in
  Paint(g, {.30f, .22f, .11f});
  const double x = d.w - .20, y = 1.28;
  Bar(g, b, x - .022, y - .05, .024, x + .022, y - .026, .088, false, 0);
  Bar(g, b, x - .022, y - .05, .076, x + .022, y + .02, .088, false, 0);
  return out;
}

Piece BuildHotelBolt(const Level& L, double drawn) {
  Piece out;
  const hotel::DoorOut& d = L.door;
  const P2 in{std::cos(d.turn), std::sin(d.turn)}, across = plan::Left(in);
  Base b;
  b.o = {d.x, 0, d.z};
  b.x = {across.x, 0, across.z};
  b.z = {-in.x, 0, -in.z};
  Writer w = W(out, Surface::Wood), g = W(out, Surface::Gloss);
  // the frame fills the recess: 1.4 wide and 2.4 high
  const Tint dark{.20f, .09f, .058f};
  Paint(w, dark);
  for (double s : {-1.0, 1.0}) Bar(w, b, std::min(s * d.w / 2, s * .702), 0, -.03, std::max(s * d.w / 2, s * .702), 2.402, .10, true, 4 | 8);
  Bar(w, b, -d.w / 2, d.h, -.03, d.w / 2, 2.402, .10, false, 1 | 2 | 8);
  // the bar turns about a pin in the frame, and a wire takes it up
  const double y = 1.28;
  const Base pin = b.On(d.w / 2 + .10, y, .10);
  Paint(g, {.36f, .26f, .12f});
  Lathe(g, pin.Tip(kPi / 2), {{.055, 0}, {.055, .008}, {.020, .014}, {.020, .050}, {.028, .056}, {0, .062}}, 12);
  const Base bar = pin.Roll(-drawn * 1.45);
  Paint(g, {.50f, .35f, .15f});
  Bar(g, bar, -.44, -.020, .018, .07, .020, .042, false, 0);
  Lathe(g, bar.On(-.44, 0, .030).Roll(kPi / 2), {{.020, 0}, {.030, .012}, {.024, .030}, {0, .036}}, 10);
  Paint(g, {.20f, .16f, .10f});
  const V3 eye = bar.At(.055, 0, .030);
  Tube(g, eye, b.At(d.w / 2 + .15, 2.30, .115), .0022, .0022, 4);
  Tube(g, b.At(d.w / 2 + .15, 2.30, .115), b.At(d.w / 2 + .15, 2.402, .115), .0022, .0022, 4);
  return out;
}

Piece BuildHotelLever(const Level& L, double over, int waiting) {
  Piece out;
  const Base b = Hanging({L.lever.x, L.lever.z}, 0, L.lever.n);
  Writer w = W(out, Surface::Wood), g = W(out, Surface::Gloss), k = W(out, Surface::KeyGlow);
  const Tint dark{.20f, .09f, .058f};
  Paint(w, dark);
  Soft(w, b.On(0, 1.13, -.004).Tip(kPi / 2), -.17, 0, -.30, .17, .034, .30, .02);
  Soft(w, b.On(0, 1.62, -.004).Tip(kPi / 2), -.33, 0, -.055, .33, .030, .055, .015);
  Emblem(out, b.On(0, 1.80, 0));
  Paint(g, kBrass);
  Bar(g, b, -.055, .90, .030, .055, 1.36, .036, true, 16);
  Paint(g, kBlack);
  Bar(g, b, -.010, .93, .0362, .010, 1.33, .0366, true, 1 | 2 | 4 | 8 | 16); // the slot it moves in
  Paint(g, kBrass, 1.1);
  const Base pin = b.On(0, 1.13, .036);
  Tube(g, pin.At(-.045, 0, .012), pin.At(.045, 0, .012), .018, .018, 10);
  for (double s : {-1.0, 1.0}) Disc(g, pin.At(s * .045, 0, .012), pin.Dir(s, 0, 0), .018, 10);
  const Base arm = pin.On(0, 0, .012).Tip(.36 + over * 2.42);
  Tube(g, arm.At(0, .01, 0), arm.At(0, .20, 0), .0105, .0085, 8);
  Paint(g, {.42f, .06f, .055f});
  Base ball = arm.On(0, .195, 0);
  Lathe(g, ball, {{.009, 0}, {.026, .014}, {.031, .034}, {.024, .054}, {0, .064}}, 12);
  // the bulbs
  for (int i = 0; i < kBulbs; ++i) {
    const Base q = b.On((i - (kBulbs - 1) / 2.0) * .050, 1.62, .026);
    Paint(g, kBrass, .8);
    Lathe(g, q.Tip(kPi / 2), {{.015, 0}, {.015, .006}, {.010, .009}}, 8);
    Paint(k, {1.0f, .58f, .22f}, i < waiting ? 1.0 : .012);
    const size_t first = k.b.Verts();
    Lathe(k, q.Tip(kPi / 2), {{.010, .007}, {.0125, .016}, {.009, .025}, {0, .028}}, 8);
    for (size_t j = first; j < k.b.Verts(); ++j) { k.b.uv0[j * 2] = (kMarkSolid % kMarkCols + .5f) / kMarkCols; k.b.uv0[j * 2 + 1] = (kMarkSolid / kMarkCols + .5f) / kMarkRows; }
  }
  // the wires that go off into the wall
  Paint(g, {.20f, .16f, .10f});
  for (double x : {-.30, .30}) Tube(g, b.At(x, 1.67, .008), b.At(x, L.map.HeightAt(P2{L.lever.x, L.lever.z} + L.lever.n * .1), .008), .004, .004, 5);
  return out;
}

} // namespace mesh
} // namespace yr
