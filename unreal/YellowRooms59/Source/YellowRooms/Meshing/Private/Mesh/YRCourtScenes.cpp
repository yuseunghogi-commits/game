// Windows of Level 13 on the first two levels, and on those from the baths on. Each shows a place as it was before the
// player came, but for up to three things (`marks`); from Level 8 on also in which way they were done (`how`, court::kHows).
#include "YRCourtSet.h"

#include "Mesh/YRMetroMesh.h"
#include "Mesh/YRMuseumMesh.h"
#include "Mesh/YRPortMesh.h"
#include "Mesh/YRSeaMesh.h"
#include "Mesh/YRStairsMesh.h"

namespace yr {
namespace mesh {
namespace scenes {

namespace {
Tint Of3(glow::V3 c, double k = 1) { return {static_cast<float>(c.x * k), static_cast<float>(c.y * k), static_cast<float>(c.z * k)}; }

/** A lamp of tubes under the ceiling, across the room or along it; `on`: how bright. */
void Tubes(Set& s, double x, double high, double deep, bool along, double half, float on) {
  Base l = s.b.On(x, high, -deep);
  if (along) l = l.Turned(kPi / 2);
  Writer m = s.Of(Surface::Metal, {.62f, .62f, .58f}), t = s.Of(Surface::TubeLens, {on, on, on});
  Bar(m, l, -half, -.05, -.11, half, -.002, .11, false, 8);
  for (double z : {-.055, .055}) Tube(t, l.At(-half + .04, -.075, z), l.At(half - .04, -.075, z), .017, .017, 8);
  for (double e : {-1.0, 1.0}) Bar(m, l, std::min(e * half, e * (half - .04)), -.10, -.10, std::max(e * half, e * (half - .04)), -.05, .10, false, 0);
}
/** Four boards round w x h, `bar` wide, standing `out`. */
void Rim(Writer& w, const Base& q, double x, double y, double bar, double out) {
  for (double e : {-1.0, 1.0}) {
    Bar(w, q, std::min(e * x, e * (x + bar)), -y - bar, 0, std::max(e * x, e * (x + bar)), y + bar, out, true, 16);
    Bar(w, q, -x, std::min(e * y, e * (y + bar)), 0, x, std::max(e * y, e * (y + bar)), out, false, 1 | 2 | 16);
  }
}
/** A plain sheet of one colour on something upright. */
void Patch(Writer w, const Base& q, double x0, double y0, double x1, double y1, double z) { Face(w, {q.At(x0, y0, z), q.At(x1, y0, z), q.At(x1, y1, z), q.At(x0, y1, z)}, q.z, {x0, -y0, x1, -y0, x1, -y1, x0, -y1}, kOne); }
void Patch4(Writer w, const Base& q, const double (&p)[8], double z) { Face(w, {q.At(p[0], p[1], z), q.At(p[2], p[3], z), q.At(p[4], p[5], z), q.At(p[6], p[7], z)}, q.z, {p[0], -p[1], p[2], -p[3], p[4], -p[5], p[6], -p[7]}, kOne); }
/** The mark of a sole, its toes towards `turn` (0: away from the window). */
void Sole(Set& s, Writer& w, double x, double d, double y, double turn, double size = 1) {
  const Base q = s.b.On(x, y, -d).Turned(-turn);
  for (int part = 0; part < 2; ++part) { // the ball of the foot, and the heel
    const double z = part ? .085 : -.055, l = part ? .045 : .085, h = part ? .036 : .046;
    constexpr int n = 8;
    std::vector<V3> at;
    for (int k = 0; k < n; ++k) { const double a = 2 * kPi * k / n; at.push_back(q.At(size * h * std::cos(a), 0, size * (z + l * std::sin(a)))); }
    for (int k = 0; k < n / 2 - 1; ++k) { const V3 v[4] = {at[static_cast<size_t>(k)], at[static_cast<size_t>(k + 1)], at[static_cast<size_t>(n - 2 - k)], at[static_cast<size_t>(n - 1 - k)]}; Face(w, v, {0, 1, 0}, {0, 0, .1, 0, .1, .1, 0, .1}, kOne); }
  }
}
} // namespace

// ------------------------------------------------------------------ Level 0: a corridor
void YellowScene(Set& s, int marks) {
  constexpr double half = 1.36, high = 2.58, deep = 6.5, blue = 4.6;
  const Tint paper{1, 1, 1}, pale{.50f, .72f, 1.f};
  const bool gone = marks & 1; // where one gets out the yellow gives way to something else
  for (double e : {-1.0, 1.0}) {
    s.Side(s.Of(Surface::Wallpaper, paper), e, half, 0, blue, 0, high);
    if (gone) s.Side(s.Of(Surface::Plaster, pale), e, half, blue, deep, 0, high);
    else s.Side(s.Of(Surface::Wallpaper, paper), e, half, blue, deep, 0, high);
  }
  if (gone) s.Over(s.Of(Surface::Plaster, pale, 1.1), -half, half, 0, high, deep);
  else s.Over(s.Of(Surface::Wallpaper, paper), -half, half, 0, high, deep);
  s.Level(s.Of(Surface::Carpet, {1, 1, 1}), -half, half, 0, gone ? blue : deep, 0);
  s.Level(s.Of(Surface::CeilingTile, {1, 1, 1}), -half, half, 0, gone ? blue : deep, high, false);
  if (gone) { s.Level(s.Of(Surface::Plaster, pale, .8), -half, half, blue, deep, 0); s.Level(s.Of(Surface::Plaster, pale), -half, half, blue, deep, high, false); }
  const double to = gone ? blue : deep;
  Writer g = s.Of(Surface::CeilingGrid, {1, 1, 1}), f = s.Of(Surface::Baseboard, {1, 1, 1});
  for (double d = .3; d < to; d += .6) Bar(g, s.b, -half, high - .012, -d - .012, half, high - .001, -d + .012, false, 1 | 2 | 8);
  for (double x : {-1.2, -.6, 0.0, .6, 1.2}) for (double d = 0; d < to - .1; d += 1.3) Bar(g, s.b, x - .012, high - .011, -std::min(to, d + 1.3), x + .012, high - .001, -d, false, 8 | 16 | 32);
  for (double e : {-1.0, 1.0}) for (double d = 0; d < to - .1; d += 1.3) Bar(f, s.b, e < 0 ? -half : half - .014, 0, -std::min(to, d + 1.3), e < 0 ? -half + .014 : half, .10, -d, false, 4 | 16 | 32);
  { // a wall that stands into the way: on one side, or, since nobody looked, on the other
    const double e = marks & 2 ? -1 : 1, x0 = std::min(e * .22, e * half), x1 = std::max(e * .22, e * half), d = 3.15, thick = .16;
    Writer w = s.Of(Surface::Wallpaper, paper, .97);
    s.Over(w, x0, x1, 0, high, d);
    const V3 v[4] = {s.b.At(e * .22, 0, -d), s.b.At(e * .22, 0, -d - thick), s.b.At(e * .22, high, -d - thick), s.b.At(e * .22, high, -d)};
    Face(w, v, s.b.Dir(-e, 0, 0), {0, 0, thick, 0, thick, -high, 0, -high}, kOne);
    Bar(f, s.b, x0 - (e > 0 ? .012 : 0), 0, -d - thick, x1 + (e < 0 ? .012 : 0), .10, -d + .013, false, 4 | 16);
  }
  for (double d : {kLampDeep, 4.0}) { // its lamps
    const bool on = d < 3 || !(marks & 4);
    Writer h = s.Of(Surface::CeilingGrid, {.9f, .9f, .9f});
    const Base l = s.b.On(0, high, -d);
    for (double e : {-1.0, 1.0}) { Bar(h, l, std::min(e * .30, e * .27), -.02, -.60, std::max(e * .30, e * .27), -.001, .60, false, 8); Bar(h, l, -.27, -.02, std::min(e * .60, e * .57), .27, -.001, std::max(e * .60, e * .57), false, 1 | 2 | 8); }
    const float k = on ? 1.f : .015f;
    Writer lens = s.Of(Surface::TrofferLens, {k, k, k});
    Cell(lens, l.At(0, -.013, 0), l.Dir(.27, 0, 0), l.Dir(0, 0, .57), {0, -1, 0}, 0, 1, 1);
  }
}

// ------------------------------------------------------------------ Level 1: the end of a parking deck
void GarageScene(Set& s, int marks) {
  constexpr double half = 1.42, high = 2.50, deep = 4.9, band = 1.0;
  const Tint grey{.70f, .69f, .65f}, paint{.62f, .47f, .10f};
  for (double e : {-1.0, 1.0}) { s.Side(s.Of(Surface::ConcreteWall, grey, .92), e, half, 0, deep, 0, high); }
  s.Over(s.Of(Surface::ConcreteWall, {.38f, .40f, .38f}), -half, half, 0, band, deep);
  s.Over(s.Of(Surface::ConcreteWall, grey), -half, half, band, high, deep);
  s.Level(s.Of(Surface::ConcreteFloor, {.62f, .60f, .56f}), -half, half, 0, deep, 0);
  s.Level(s.Of(Surface::ConcreteCeiling, {.70f, .69f, .65f}), -half, half, 0, deep, high, false);
  // a column with its stripes, a stall marked out, a pipe
  Writer c = s.Of(Surface::ConcreteWall, grey, 1.06), g = s.Of(Surface::Gloss, paint), k = s.Of(Surface::Gloss, {.055f, .055f, .06f}), m = s.Of(Surface::RustMetal, {.50f, .16f, .12f});
  const Base q = s.b.On(-.98, 0, -2.75);
  Bar(c, q, -.21, 0, -.21, .21, high, .21, true, 4 | 8 | 16);
  for (int i = 0; i < 6; ++i) Bar(i % 2 ? k : g, q, -.213, .10 + i * .15, -.213, .213, .10 + (i + 1) * .15, .213, false, 16);
  Paint(g, {.72f, .71f, .64f});
  for (double x : {-.42, .95}) s.Level(g, x - .05, x + .05, 1.0, deep - .4, .004);
  for (int i = 0; i < 6; ++i) Tube(m, s.b.At(1.12, 2.30, -deep * i / 6), s.b.At(1.12, 2.30, -deep * (i + 1) / 6), .055, .055, 10);
  Mark(s.t, kStainOil, s.b.At(.25, 0, -2.6), s.b.Dir(.5, 0, 0), s.b.Dir(0, 0, .5), {0, 1, 0}, .7);
  Mark(s.t, kStainTyres, s.b.At(.3, 0, -3.6), s.b.Dir(.5, 0, 0), s.b.Dir(0, 0, .8), {0, 1, 0}, .5);
  // the steel door
  const Base e = s.Back(.12, 0, deep);
  constexpr double w = .48, h = 2.06;
  Writer d = s.Of(Surface::Metal, {.30f, .34f, .33f}), f = s.Of(Surface::Metal, {.18f, .19f, .19f});
  for (double t : {-1.0, 1.0}) Bar(f, e, std::min(t * w, t * (w + .07)), 0, 0, std::max(t * w, t * (w + .07)), h + .07, .07, true, 4 | 16);
  Bar(f, e, -w, h, 0, w, h + .07, .07, false, 1 | 2 | 16);
  const bool open = marks & 2;
  if (open) s.Black(e, -w, 0, w, h, .004);
  const Base leaf = open ? Hinged(s, .12 - w, deep - .06, 1.28, 1) : e.On(-w, 0, .03);
  Bar(d, leaf, .006, .006, -.022, 2 * w - .006, h - .006, .022, true, 0);
  Bar(f, leaf, 2 * w - .16, .94, .022, 2 * w - .06, 1.14, .030, false, 16);
  Tube(f, leaf.At(2 * w - .11, 1.05, .03), leaf.At(2 * w - .11, 1.05, .075), .010, .010, 7);
  Tube(f, leaf.At(2 * w - .11, 1.05, .075), leaf.At(2 * w - .24, 1.05, .075), .011, .011, 7);
  { // the keys beside it, and their lamp
    const Base p = e.On(w + .30, 1.28, 0);
    Bar(f, p, -.085, -.16, 0, .085, .16, .045, true, 16);
    Writer b = s.Of(Surface::Gloss, {.52f, .53f, .50f});
    for (int i = 0; i < 12; ++i) { const double x = (i % 3 - 1) * .046, y = .035 - i / 3 * .042; Bar(b, p, x - .017, y - .015, .045, x + .017, y + .015, .053, false, 16); }
    s.Glow(p.On(0, .110, .0465), .062, .034, marks & 1 ? Tint{.08f, 1.f, .30f} : Tint{1.f, .06f, .03f}, 1);
  }
  { // and a larger one over it, which says the same to whoever stands further off
    const Base p = e.On(0, h + .185, 0);
    Bar(f, p, -.34, -.105, 0, .34, .105, .05, false, 16);
    s.Glow(p.On(0, 0, .052), .30, .075, marks & 1 ? Tint{.08f, 1.f, .30f} : Tint{1.f, .06f, .03f}, 1);
  }
  Tubes(s, .12, high, deep - .75, false, .60, marks & 4 ? 1.f : .015f);
  { Writer r = s.Of(Surface::Metal, {.40f, .40f, .38f}); Tube(r, s.b.At(.12, high - .015, -deep + .86), s.b.At(.12, high - .015, -.02), .013, .013, 6); }
}

// ------------------------------------------------------------------ Level 7: a hall under water
void PoolsScene(Set& s, int marks) {
  constexpr double half = 1.42, high = 2.72, deep = 5.6, edge = 1.75, low = -.30;
  const Tint white{.86f, .90f, .87f}, green{.34f, .58f, .52f}, bed{.40f, .72f, .66f};
  for (double e : {-1.0, 1.0}) {
    s.Side(s.Of(Surface::Tile, green), e, half, 0, edge, 0, .9);
    s.Side(s.Of(Surface::Tile, green), e, half, edge, deep, low, .9);
    s.Side(s.Of(Surface::Tile, white), e, half, 0, deep, .9, high);
  }
  s.Over(s.Of(Surface::Tile, green), -half, half, low, .9, deep);
  s.Over(s.Of(Surface::Tile, white), -half, half, .9, high, deep);
  s.Level(s.Of(Surface::Plaster, {.84f, .87f, .84f}), -half, half, 0, deep, high, false);
  s.Level(s.Of(Surface::Tile, white, .92), -half, half, 0, edge - .22, 0);
  s.Level(s.Of(Surface::Tile, green, 1.2), -half, half, edge - .22, edge, .002);
  s.Level(s.Of(Surface::Tile, bed), -half, half, edge, deep, low);
  // columns that stand in it
  for (double x : {-.98, .98}) {
    Writer t = s.Of(Surface::Tile, white);
    Lathe(t, s.b.On(x, low, -3.0), {{.20, 0}, {.20, 1.0}, {.20, 2.0}, {.20, high - low}}, 16);
    Lathe(t, s.b.On(x, high - .30, -3.0), {{.20, 0}, {.30, .18}, {.30, .30}}, 16);
  }
  { // panes high up at the end, and what day there is in them
    Writer g = s.Of(Surface::WindowGlass, {.62f, .80f, .84f}), f = s.Of(Surface::Gloss, {.80f, .84f, .80f});
    g.a = 0;
    const Base e = s.Back(0, 2.02, deep);
    for (double x : {-.80, 0.0, .80}) { const Base q = e.On(x, 0, 0); Patch(g, q, -.27, -.32, .27, .32, .008); Rim(f, q, .27, .32, .05, .035); Bar(f, q, -.27, -.012, .009, .27, .012, .025, false, 1 | 2 | 16); }
  }
  // the round basin, dark, with a rail on either side; steps lead down in it
  const double at = 4.35, y = low + .004;
  s.Round(s.Of(Surface::HoleDark, {1, 1, 1}), 0, at, y, 0.001, .74, 24);
  s.Round(s.Of(Surface::Tile, white), 0, at, y + .002, .74, .88, 24);
  if (marks & 4) { // one has been down there: a lamp burns below, and shows the steps
    for (int k = 0; k < 4; ++k) { Writer t = s.Of(Surface::ShadeGlass, {1, 1, 1}, .5 - .1 * k); s.Level(t, -.34, .34, at - .42 + k * .20, at - .30 + k * .20, y + .003); }
  }
  Writer r = s.Of(Surface::Metal, {.80f, .80f, .76f});
  for (double x : {-.44, .44}) { Tube(r, s.b.At(x, low, -at + .60), s.b.At(x, .52, -at + .60), .022, .022, 8); Tube(r, s.b.At(x, .52, -at + .60), s.b.At(x, .52, -at + .16), .022, .022, 8); Tube(r, s.b.At(x, .52, -at + .16), s.b.At(x, low, -at - .30), .022, .022, 8); }
  if (marks & 2) { // what ran out from there while one waded
    Writer w = s.Of(Surface::Gloss, {.80f, .95f, .92f});
    for (double o : {1.06, 1.42, 1.86}) s.Round(w, 0, at, low + .010, o, o + .055, 36, o > 1.2 ? 1.0 / o * 1.2 : 1);
  }
  if (marks & 1) { // the water has gone down: the tiles are still wet as far as it stood; and wet soles on the dry side
    const Tint wet{.13f, .27f, .24f}, line{.62f, .70f, .62f};
    s.Over(s.Of(Surface::Tile, wet), -half, half, low, .40, deep - .006);
    s.Over(s.Of(Surface::Plaster, line), -half, half, .40, .425, deep - .006);
    for (double e : {-1.0, 1.0}) { s.Side(s.Of(Surface::Tile, wet), e, half - .005, edge, deep, low, .40); s.Side(s.Of(Surface::Plaster, line), e, half - .005, edge, deep, .40, .425); }
    Writer w = s.Of(Surface::Gloss, {.12f, .19f, .18f});
    for (int k = 0; k < 8; ++k) Sole(s, w, -.30 + (k % 2 ? .14 : -.14) + .09 * k, 1.44 - .165 * k, .005, .5, 1.7);
    s.Round(w, -.34, 1.36, .004, .001, .34, 14, .45);
  }
  Lathe(r, s.b.On(0, kLampHigh, -kLampDeep), {{.05, .10}, {.05, .14}, {.012, .16}, {.012, high - kLampHigh}}, 10);
  Writer sh = s.Of(Surface::ShadeGlass, {1, 1, 1});
  Lathe(sh, s.b.On(0, kLampHigh, -kLampDeep), {{0, -.12}, {.065, -.10}, {.105, -.06}, {.12, 0}, {.105, .06}, {.05, .11}}, 14);
}

// ------------------------------------------------------------------ Level 8: a landing over the well
void StairsScene(Set& s, int marks, int how) {
  constexpr double half = 1.41, high = 2.72, deep = 4.7, gap0 = 2.25, gap1 = 3.05, down = -.42, band = 1.15;
  const Tint low{.25f, .33f, .28f}, top{.66f, .66f, .58f}, iron{.34f, .10f, .07f};
  for (double e : {-1.0, 1.0}) {
    s.Side(s.Of(Surface::PeelPaint, low), e, half, 0, gap0, 0, band);
    s.Side(s.Of(Surface::PeelPaint, low), e, half, gap0, deep, down, band);
    s.Side(s.Of(Surface::PeelPaint, top), e, half, 0, deep, band, high);
  }
  s.Over(s.Of(Surface::PeelPaint, low), -half, half, down, band, deep);
  s.Over(s.Of(Surface::PeelPaint, top), -half, half, band, high, deep);
  s.Level(s.Of(Surface::ConcreteCeiling, {.66f, .65f, .60f}), -half, half, 0, deep, high, false);
  s.Level(s.Of(Surface::ConcreteFloor, {.60f, .58f, .53f}), -half, half, 0, gap0, 0);
  s.Level(s.Of(Surface::HoleDark, {1, 1, 1}), -half, half, gap0, deep, down);
  { // the flight beyond it, up to the right
    Writer c = s.Of(Surface::ConcreteWall, {.62f, .60f, .54f}), t = s.Of(Surface::ConcreteFloor, {.66f, .64f, .58f}), m = s.Of(Surface::Metal, iron);
    constexpr int n = 9;
    const double run = 2 * half / n, rise = .172, y0 = -.40;
    for (int k = 0; k < n; ++k) {
      const double x = -half + k * run, y = y0 + (k + 1) * rise;
      Bar(t, s.b, x, y - .05, -deep, x + run, y, -gap1, false, 16 | (k + 1 < n ? 2 : 0));
      // the side of the flight, a sloping band under the steps
      const V3 q[4] = {s.b.At(x, std::max(down, y - rise - .20), -gap1), s.b.At(x + run, std::max(down, y - .20), -gap1), s.b.At(x + run, y - .05, -gap1), s.b.At(x, y - .05, -gap1)};
      Face(c, q, s.b.z, {x, -(y - rise - .2), x + run, -(y - .2), x + run, -(y - .05), x, -(y - .05)}, kOne);
      Tube(m, s.b.At(x + run / 2, y, -gap1 - .05), s.b.At(x + run / 2, y + .90, -gap1 - .05), .010, .010, 6);
    }
    Tube(m, s.b.At(-half, y0 + rise * .5 + .90, -gap1 - .05), s.b.At(half, y0 + rise * (n + .5) + .90, -gap1 - .05), .024, .024, 9);
    s.Level(s.Of(Surface::HoleDark, {1, 1, 1}), -half, half, gap1 - .002, gap1, down + .001);
  }
  // the rail before the gap, and one length of it that something once bent outwards
  Writer m = s.Of(Surface::Metal, iron, 1.15);
  const double d = gap0 - .06, x0 = -.18, x1 = .52;
  for (double y : {.94, .50}) { Tube(m, s.b.At(-half, y, -d), s.b.At(x0, y, -d), y > .6 ? .025 : .012, y > .6 ? .025 : .012, 8); Tube(m, s.b.At(x1, y, -d), s.b.At(half, y, -d), y > .6 ? .025 : .012, y > .6 ? .025 : .012, 8); }
  const auto Bent = [&](double t, double y) { const double k = std::sin(t * kPi); return s.b.At(x0 + (x1 - x0) * t, y - .30 * k * (y > .6 ? 1 : .4), -d - .26 * k * (y > .6 ? 1 : .6)); };
  for (double y : {.94, .50}) for (int k = 0; k < 6; ++k) Tube(m, Bent(k / 6.0, y), Bent((k + 1) / 6.0, y), y > .6 ? .025 : .012, y > .6 ? .025 : .012, 8);
  for (int k = 0; k < 6; ++k) Ball(m, Bent(k / 6.0, .94), .025, 8, 5);
  for (double x = -half + .10; x < half; x += .14) if (x < x0 - .02 || x > x1 + .02) Tube(m, s.b.At(x, 0, -d), s.b.At(x, .94, -d), .009, .009, 6);
  for (double t : {.2, .4, .6, .8}) Tube(m, s.b.At(x0 + (x1 - x0) * t, 0, -d), Bent(t, .94), .009, .009, 6);
  for (double x : {-half + .03, x0, x1, half - .03}) Tube(m, s.b.At(x, 0, -d), s.b.At(x, .95, -d), .020, .020, 8);
  const uint32_t own = static_cast<uint32_t>(how);
  if (marks & 1) { // the can that caught in it, and what ran out of it
    const Base c = s.b.On(.17, .80, -d - .13);
    s.Put(BuildCan(own), c.Turned(.5).Roll(.9));
    Writer p = s.Of(Surface::Gloss, {.80f, .78f, .70f});
    for (int k = 0; k < 4; ++k) Bar(p, c, -.09 + k * .040, -.38 - .13 * ((k * 5 + 2) % 4), .155, -.062 + k * .040, -.07, .163, true, 16);
    s.Round(p, .12, d - .10, .004, .001, .15, 14, .6);
  }
  { // where it came from others like it stand on a crate; of those on top and at its end only a ring is left
    const double at = 1.72, y = .56;
    Writer w = s.Of(Surface::Timber, {.62f, .54f, .42f});
    const Base c = s.b.On(-1.00, 0, -at).Turned(-.08);
    for (int k = 0; k < 4; ++k) Bar(w, c, -.38, .02 + k * .135, -.20, .38, .14 + k * .135, .20, false, k ? 4 : 0);
    for (double x : {-.36, .30}) Bar(w, c, x, 0, .20, x + .06, y - .02, .222, true, 4 | 16);
    for (int k = 0; k < 3; ++k) s.Put(BuildCan(own), c.On(-.28 + k * .18, y + .095, -.07).Turned(k * 1.9));
    if (!(marks & 2)) { s.Put(BuildCan(own), c.On(-.19, y + .275, -.07).Turned(2.2)); s.Put(BuildCan(own), c.On(.26, y + .095, .08).Turned(.8)); }
    else s.Round(s.Of(Surface::Gloss, {.80f, .78f, .70f}), -1.00 + .26, at - .10, y + .004, .058, .088, 18);
  }
  { // in the wall to the right: nothing, or a door that was not there on any storey
    const Base q = s.Right(half, 0, 1.55);
    constexpr double w = .42, h = 2.05;
    if (marks & 4) {
      Writer f = s.Of(Surface::Metal, {.20f, .21f, .20f}), g = s.Of(Surface::WindowGlass, {.80f, .93f, .90f}), l = s.Of(Surface::Metal, {.30f, .36f, .33f});
      g.a = 0;
      for (double t : {-1.0, 1.0}) Bar(f, q, std::min(t * w, t * (w + .07)), 0, 0, std::max(t * w, t * (w + .07)), h + .07, .06, true, 4 | 16);
      Bar(f, q, -w, h, 0, w, h + .07, .06, false, 1 | 2 | 16);
      Patch(g, q, -w, 0, w, h, .005);
      Bar(l, q, -w - .02, .01, .06, -w + .02, h - .01, .50, true, 0); // its leaf stands out into the landing
    }
    s.Glow(s.Right(half, 2.32, 1.55).On(0, 0, .02), .17, .055, {.10f, 1.f, .36f}, marks & 4 ? 1 : .02);
  }
  Tubes(s, 0, high, kLampDeep, false, .62, 1);
}

// ------------------------------------------------------------------ Level 9: the mud, from the breakwater
void SeaScene(Set& s, int marks, int how) {
  s.pull = kPullOut;
  constexpr double far = 70;
  const auto Out = [&](double d) { return kNear * (1 + s.pull * d); };
  const auto Up = [&](double d) { return kSceneEyeHigh + 1.27 * (1 + s.pull * d); };
  // the sky, all round and overhead: one grey light, paler towards the horizon
  Writer h = s.Of(Surface::WindowGlass, {.50f, .55f, .56f});
  h.a = 0;
  const double cut[] = {0, 1.2, 3.5, 9, 24, far};
  const float pale[] = {.56f, .60f, .66f, .74f, .84f, .92f};
  for (int k = 0; k < 5; ++k) {
    const double a = cut[k], e = cut[k + 1];
    for (double t : {-1.0, 1.0}) Face(h, {s.b.At(t * Out(a), 0, -a), s.b.At(t * Out(e), 0, -e), s.b.At(t * Out(e), Up(e), -e), s.b.At(t * Out(a), Up(a), -a)}, Norm(s.b.Dir(-t, 0, kNear * s.pull)), {0, 0, 1, 0, 1, -1, 0, -1}, {pale[k], pale[k + 1], pale[k + 1], pale[k]});
    Face(h, {s.b.At(-Out(a), Up(a), -a), s.b.At(Out(a), Up(a), -a), s.b.At(Out(e), Up(e), -e), s.b.At(-Out(e), Up(e), -e)}, Norm(s.b.Dir(0, -1, 1.27 * s.pull)), {0, 0, 1, 0, 1, 1, 0, 1}, {pale[k], pale[k], pale[k + 1], pale[k + 1]});
  }
  Face(h, {s.b.At(-Out(far), 0, -far), s.b.At(Out(far), 0, -far), s.b.At(Out(far), Up(far), -far), s.b.At(-Out(far), Up(far), -far)}, s.b.z, {0, 0, 1, 0, 1, -1, 0, -1}, {.98f, .98f, .84f, .84f});
  // mud; and the sea, once it has come back
  const bool back = marks & 2;
  const double shore = 7.2;
  Writer g = s.Of(Surface::Ground, {.74f, .70f, .62f}), w = s.Of(Surface::Gloss, {.30f, .38f, .38f});
  std::vector<double> rows{0, .8, 1.7, 2.8, 4.2, 5.7, 7.2, 10, 14, 20, 30, 46, far};
  for (size_t k = 0; k + 1 < rows.size(); ++k) {
    const double a = rows[k], e = rows[k + 1];
    Writer& c = back && a >= shore - .01 ? w : g;
    for (int i = 0; i < 4; ++i) {
      const double p = -1 + i * .5, q = p + .5;
      Face(c, {s.b.At(p * Out(a), 0, -a), s.b.At(q * Out(a), 0, -a), s.b.At(q * Out(e), 0, -e), s.b.At(p * Out(e), 0, -e)}, {0, 1, 0}, {p * Out(a), a, q * Out(a), a, q * Out(e), e, p * Out(e), e}, kOne);
    }
  }
  if (!back) { Writer p = s.Of(Surface::Gloss, {.44f, .50f, .50f}); const double at[][4] = {{-2.2, 9.5, 1.5, .22}, {3.4, 14, 2.4, .20}, {-6, 22, 4.5, .16}, {5, 30, 6, .15}, {1.3, 5.6, .5, .3}}; for (const auto& o : at) s.Round(p, o[0], o[1], .012, .01, o[2], 18, o[3] * 2); } // pools it has left
  else { Writer p = s.Of(Surface::Gloss, {.58f, .66f, .66f}); for (int k = 0; k < 9; ++k) { const double d = shore + .5 + k * k * .42; const double x = (Hash01(k, 3, 1401) - .5) * 1.2 * Out(d); s.Level(p, x - .12 * d, x + .12 * d, d, d + .05 + .012 * d, .012); } }
  { // the ship: aground and leaning, or afloat
    constexpr double at = 13.5;
    const Piece hull = BuildHull(static_cast<uint32_t>(how), .92);
    s.Put(hull, back ? s.b.On(-1.6, -.75, -at).Turned(.42) : s.b.On(-1.6, -.10, -at).Turned(.42).Tip(.17));
  }
  // a line of prints up to it, deep at the heel; and one's own beside it
  const auto Line = [&](double x0, double x1, double step, Surface of, Tint t, double size) {
    Writer p = s.Of(of, t);
    const double to = back ? shore - .3 : 11.0;
    int k = 0;
    for (double d = 1.3; d < to; d += step, ++k) { const double x = x0 + (x1 - x0) * (d / 11); Sole(s, p, x + (k % 2 ? .10 : -.10), d, .010, x1 < x0 ? .12 : -.05, size); }
  };
  Line(.10, -1.2, .46, Surface::Ground, {.26f, .23f, .19f}, 1.25);
  if (marks & 1) Line(.58, .1, .62, Surface::Gloss, {.60f, .66f, .67f}, 1.35);
  { // the way down in the middle of it: a wall round a hole, and the lamp on its post
    const Base q = s.b.On(3.0, 0, -9.6).Turned(-.25);
    Writer c = s.Of(Surface::ConcreteWall, {.62f, .61f, .57f}), k = s.Of(Surface::Metal, {.16f, .18f, .18f});
    Bar(c, q, -1.4, 0, -1.0, -1.15, 1.0, 1.0, false, 4);
    Bar(c, q, 1.15, 0, -1.0, 1.4, 1.0, 1.0, false, 4);
    Bar(c, q, -1.15, 0, -1.0, 1.15, 1.0, -.75, false, 1 | 2 | 4);
    Patch(s.Of(Surface::HoleDark, {1, 1, 1}), q, -1.15, .02, 1.15, .74, .2);
    Tube(k, q.At(-1.27, 1.0, .85), q.At(-1.27, 2.9, .85), .06, .05, 8);
    const float on = marks & 4 ? 1.f : .04f;
    Ball(k, q.At(-1.27, 2.92, .85), .09, 8, 5);
    Writer b = s.Of(Surface::ShadeGlass, {on, on, on});
    Ball(b, q.At(-1.27, 3.25, .85), .30, 14, 9);
    if (marks & 4) { Writer l = s.Of(Surface::ShadeGlass, {.55f, .55f, .55f}); Patch(l, q, -1.10, .10, 1.10, .60, .22); } // and light from below
  }
  { // the lamp one looks past
    Writer k = s.Of(Surface::Metal, {.14f, .15f, .15f}), l = s.Of(Surface::ShadeGlass, {.75f, .75f, .75f});
    const Base q = s.b.On(-.86, 0, -.95);
    Tube(k, q.At(0, 0, 0), q.At(0, 2.02, 0), .030, .024, 8);
    Lathe(k, q.On(0, 2.02, 0), {{0, 0}, {.05, .001}, {.10, .05}, {.10, .06}, {0, .061}}, 10);
    Lathe(l, q.On(0, 2.08, 0), {{.085, 0}, {.095, .10}, {.075, .20}}, 10);
    Lathe(k, q.On(0, 2.28, 0), {{0, 0}, {.12, .001}, {.06, .06}, {0, .10}}, 10);
  }
}

// ------------------------------------------------------------------ Level 10: the end of a car
void TrainScene(Set& s, int marks, int how) {
  constexpr double half = 1.36, high = 2.28, deep = 5.2, seat = .46, d0 = 3.72, d1 = 4.92, top = 1.98;
  const Tint cream{.80f, .78f, .68f}, cloth = Of3(SeatCloth(how / 2), 1.5), steel{.56f, .57f, .55f};
  const double side = how % 2 ? 1 : -1; // where its doors open, and where the brake hangs
  const bool stands = marks & 4;
  s.Level(s.Of(Surface::FloorTile, {.52f, .50f, .46f}), -half, half, 0, deep, 0);
  s.Level(s.Of(Surface::Gloss, cream, 1.05), -half, half, 0, deep, high, false);
  s.Over(s.Of(Surface::Gloss, cream, .80), -kNear, kNear, high, kSceneEyeHigh + 1.27, .002); // the end one looks in at, over the way through
  Writer m = s.Of(Surface::Metal, steel), k = s.Of(Surface::CarTrim, {.05f, .05f, .05f}), c = s.Of(Surface::Cloth, cloth);
  for (double e : {-1.0, 1.0}) {
    const bool open = stands && e * side > 0;
    Writer w = s.Of(Surface::Gloss, cream, .96);
    const double cut[][2] = {{0, d0}, {d1, deep}};
    for (const auto& o : cut) { // wall, pane, wall; and a seat all along under it
      s.Side(w, e, half, o[0], o[1], 0, .98);
      s.Side(w, e, half, o[0], o[1], 1.76, high);
      s.Side(s.Of(Surface::HoleDark, {1, 1, 1}), e, half + .02, o[0], o[1], .98, 1.76);
      const Base q = e < 0 ? s.Left(half, 0, (o[0] + o[1]) / 2) : s.Right(half, 0, (o[0] + o[1]) / 2);
      const double l = (o[1] - o[0]) / 2;
      Bar(m, q, -l, .95, -.02, l, .985, .03, false, 1 | 2 | 16);
      Bar(m, q, -l, 1.755, -.02, l, 1.79, .03, false, 1 | 2 | 16);
      for (double t : {-l, l - .05}) Bar(m, q, t, .985, -.02, t + .05, 1.755, .03, true, 16);
      if (l < .3) continue;
      Bar(m, q, -l + .06, .08, 0, l - .06, .36, .38, false, 16);
      const int n = std::max(1, static_cast<int>(std::lround((2 * l - .12) / .55)));
      for (int i = 0; i < n; ++i) { const double a = -l + .06 + (2 * l - .12) * i / n, z = -l + .06 + (2 * l - .12) * (i + 1) / n; Soft(c, q, a + .005, .36, .0, z - .005, seat, .46, .03); Soft(c, q, a + .005, seat + .06, .0, z - .005, .92, .10, .03); }
      Tube(m, q.At(-l + .1, 1.86, .42), q.At(l - .1, 1.86, .42), .014, .014, 7);
      for (double t = -l + .35; t < l - .1; t += .42) { Tube(k, q.At(t, 1.86, .42), q.At(t, 1.675, .42), .006, .006, 5); for (int i = 0; i < 6; ++i) { const double a = 2 * kPi * i / 6, z = a + 2 * kPi / 6; Ball(k, q.At(t + .055 * std::cos(a), 1.625 + .055 * std::sin(a), .42), .0092, 5, 3); Tube(k, q.At(t + .055 * std::cos(a), 1.625 + .055 * std::sin(a), .42), q.At(t + .055 * std::cos(z), 1.625 + .055 * std::sin(z), .42), .009, .009, 5); } }
    }
    // the double door
    s.Side(w, e, half, d0, d1, top, high);
    const Base q = e < 0 ? s.Left(half, 0, (d0 + d1) / 2) : s.Right(half, 0, (d0 + d1) / 2);
    const double l = (d1 - d0) / 2;
    if (open) { // on the platform: its tiles and its light
      for (double p : {-l, l}) Bar(m, q, p - .012, 0, -.045, p + .012, top, .004, true, 0);
      Bar(m, q, -l, top - .012, -.045, l, top + .012, .004, false, 0);
      s.Side(s.Of(Surface::WindowGlass, {.86f, .90f, .80f}), e, half + .03, d0, d1, 0, top);
      Buffer& b = s.t.surf[static_cast<size_t>(Surface::WindowGlass)];
      for (size_t v = 3; v < b.col.size(); v += 4) b.col[v] = 0;
      for (double y : {.52, .60}) s.Side(s.Of(Surface::Gloss, {.10f, .20f, .19f}), e, half + .025, d0, d1, y - .02, y + .02);
    } else {
      s.Side(s.Of(Surface::Metal, steel, .86), e, half, d0, d1, 0, .95);
      s.Side(s.Of(Surface::Metal, steel, .86), e, half, d0, d1, 1.72, top);
      s.Side(s.Of(Surface::HoleDark, {1, 1, 1}), e, half + .01, d0, d1, .95, 1.72);
      for (double t : {-l, -.045, l - .07}) Bar(m, q, t, .95, -.01, t + (t < -.1 || t > .1 ? .07 : .09), 1.72, .004, true, 16);
      Bar(k, q, -.012, 0, 0, .012, top, .008, true, 16);
    }
    for (double t : {-l - .10, l + .10}) Tube(m, q.At(t, .1, .52), q.At(t, high, .52), .017, .017, 9);
  }
  // the end of the car: a door to the next, and the brake
  s.Over(s.Of(Surface::Gloss, cream, .92), -half, half, 0, high, deep);
  const Base e = s.Back(0, 0, deep);
  for (double t : {-1.0, 1.0}) Bar(m, e, std::min(t * .42, t * .47), 0, 0, std::max(t * .42, t * .47), 1.97, .05, true, 4 | 16);
  Bar(m, e, -.42, 1.92, 0, .42, 1.97, .05, false, 1 | 2 | 16);
  Paint(m, steel, .8);
  Bar(m, e, -.42, .01, .0, .42, 1.92, .025, true, 1 | 2 | 4 | 8 | 16);
  s.Black(e, -.26, 1.02, .26, 1.74, .028);
  Paint(m, steel);
  Rim(m, e.On(0, 1.38, .024), .26, .36, .03, .015);
  { // the brake: a red plate, a handle, up or pulled down
    const Base q = e.On(side * .92, 1.42, 0);
    Writer r = s.Of(Surface::Gloss, {.74f, .07f, .05f}), y = s.Of(Surface::Gloss, {.88f, .86f, .78f});
    Bar(r, q, -.23, -.27, 0, .23, .27, .025, false, 16);
    Bar(y, q, -.18, -.22, .025, .18, .22, .032, false, 16);
    const Base arm = q.On(0, marks & 1 ? -.02 : .06, .05).Tip(marks & 1 ? 1.25 : 0);
    Tube(m, q.At(-.14, marks & 1 ? -.02 : .06, .05), q.At(.14, marks & 1 ? -.02 : .06, .05), .018, .018, 8);
    for (double x : {-.10, .10}) Tube(r, arm.At(x, 0, .0), arm.At(x, -.18, .02), .022, .022, 8);
    Tube(r, arm.At(-.15, -.19, .02), arm.At(.15, -.19, .02), .034, .034, 10);
    s.Glow(q.On(0, .36, .012), .21, .070, marks & 1 ? Tint{1.f, .08f, .04f} : Tint{.10f, .95f, .30f}, 1);
  }
  // its lamps: all along, or since then only the two for need
  const bool out = marks & 2;
  if (out) for (int q = 0; q < kSurfaces; ++q) { // what they lit has gone dim with them; the platform and the brake's lamp have not
    const Surface of = static_cast<Surface>(q);
    if (of == Surface::WindowGlass || of == Surface::KeyGlow) continue;
    std::vector<float>& all = s.t.surf[static_cast<size_t>(q)].col;
    for (size_t v = 0; v < all.size(); ++v) if (v % 4 != 3) all[v] *= of == Surface::Cloth ? .7f : .42f;
  }
  Writer t = s.Of(Surface::TubeLens, {out ? .015f : 1.f, out ? .015f : 1.f, out ? .015f : 1.f}), f = s.Of(Surface::Metal, {.66f, .66f, .62f});
  for (int i = 0; i < 4; ++i) { const double a = .5 + i * 1.18; Bar(f, s.b, -.16, high - .05, -a - 1.0, .16, high - .002, -a, false, 8); for (double x : {-.07, .07}) { Tube(t, s.b.At(x, high - .07, -a - .96), s.b.At(x, high - .07, -a - .04), .017, .017, 8); Disc(f, s.b.At(x, high - .07, -a - .035), s.b.z, .021, 8); } }
  const float need = out ? 1.f : .03f;
  Writer n = s.Of(Surface::WarmTube, {need, need, need});
  for (double x : {-.62, .62}) { const Base q = e.On(x, 2.08, 0); Bar(f, q, -.13, -.055, 0, .13, .055, .02, false, 16); Tube(n, q.At(-.10, 0, .04), q.At(.10, 0, .04), .022, .022, 8); }
}

// ------------------------------------------------------------------ Level 11: where the baggage comes out
void AirportScene(Set& s, int marks, int how) {
  constexpr double half = 1.42, high = 2.72, deep = 4.7, over = .46;
  const Tint wall{.80f, .81f, .79f}, teal{.10f, .30f, .31f}, steel{.60f, .61f, .60f};
  for (double e : {-1.0, 1.0}) { s.Side(s.Of(Surface::Plaster, wall, .96), e, half, 0, deep, 0, high); }
  s.Over(s.Of(Surface::Plaster, wall), -half, half, 0, high, deep);
  s.Level(s.Of(Surface::Slab, {.80f, .79f, .75f}), -half, half, 0, deep, 0);
  s.Level(s.Of(Surface::Panels, {.88f, .88f, .85f}), -half, half, 0, deep, high, false);
  s.Run(Surface::Gloss, teal, half, deep, 1.06, 1.20, .012);
  s.Run(Surface::Metal, steel, half, deep, 0, .12, .014);
  Writer m = s.Of(Surface::Metal, steel), k = s.Of(Surface::CarTrim, {.06f, .06f, .065f});
  // the belt comes out of the wall, turns, and goes off to the right
  constexpr double bx = -.42, bw = .44, turn = 3.25;
  const Base e = s.Back(bx, 0, deep);
  const auto Belt = [&](double x0, double x1, double a, double b) { // over x, and from a to b away from the window
    Bar(m, s.b, x0, 0, -b, x1, over - .05, -a, false, 4 | 16);
    Bar(k, s.b, x0 + .03, over - .05, -b, x1 - (x1 > half - .01 ? 0 : .03), over, -a - .03, false, 4 | 16);
  };
  Belt(bx - bw, bx + bw, turn + .001, deep);
  Belt(bx - bw, half, turn - 2 * bw, turn);
  for (int i = 0; i < 6; ++i) Bar(m, s.b, bx - bw + .03, over, -deep + .2 + i * .22 - .004, bx + bw - .03, over + .003, -deep + .2 + i * .22 + .004, false, 4);
  for (int i = 0; i < 7; ++i) Bar(m, s.b, bx - bw + .2 + i * .24 - .004, over, -turn + .03, bx - bw + .2 + i * .24 + .004, over + .003, -turn + 2 * bw - .03, false, 4);
  // its hole in the wall, behind a shutter or behind strips
  constexpr double y1 = 1.44;
  for (double t : {-1.0, 1.0}) Bar(m, e, std::min(t * bw, t * (bw + .06)), 0, 0, std::max(t * bw, t * (bw + .06)), y1 + .06, .06, true, 4 | 16);
  Bar(m, e, -bw, y1, 0, bw, y1 + .06, .06, false, 1 | 2 | 16);
  if (marks & 1) {
    s.Black(e, -bw, over, bw, y1, .004);
    for (int i = 0; i < 7; ++i) { const double x = -bw + .01 + i * (2 * bw - .02) / 7, z = .012 + .02 * (i % 2); Bar(k, e, x + .004, over + .02, z, x + (2 * bw - .02) / 7 - .004, y1, z + .006, true, 16); }
  } else {
    Patch(s.Of(Surface::Louvre, {.60f, .61f, .60f}), e, -bw, over, bw, y1, .012);
    Bar(m, e, -bw, over, .012, bw, over + .07, .035, false, 1 | 2 | 16);
  }
  // the case: on the belt, or somebody has stood beside it and left it; and one of somebody else's
  const Piece own = BuildBag(how);
  const double lies = BagLies(how);
  if (marks & 2) s.Put(own, s.b.On(-.62, 0, -2.16).Turned(kPi / 2 + .25)); // its broad side to the window
  else if (lies > 0) { Base q = s.b.On(-.05, over + lies, -turn + bw); q.x = {0, 1, 0}; q.y = s.b.Dir(1, 0, 0); q.z = Cross(q.x, q.y); s.Put(own, q.On(0, -.34, 0)); }
  else s.Put(own, s.b.On(-.10, over, -turn + bw).Turned(kPi / 2 + .2));
  const int next = (how + 5) % kBagLooks;
  s.Put(BuildBag(next), s.b.On(1.02, over, -turn + bw).Turned(kPi / 2 - .2));
  { // a board with nothing on it; or a flight is called
    const Base q = s.b.On(.74, high, -deep + .9);
    Writer b = s.Of(Surface::Gloss, {.06f, .07f, .08f});
    for (double x : {-.36, .36}) Tube(m, q.At(x, 0, 0), q.At(x, -.32, 0), .010, .010, 6);
    Bar(b, q, -.52, -.68, -.05, .52, -.32, .05, false, 0);
    s.Glow(q.On(0, -.50, .052), .46, .13, marks & 4 ? Tint{1.f, .66f, .16f} : Tint{.62f, .80f, .84f}, marks & 4 ? 1.f : .12f);
    if (marks & 4) { // what flies
      const Base o = q.On(0, -.50, .054);
      Writer f = s.Of(Surface::Gloss, {.03f, .025f, .02f});
      Patch4(f, o, {-.16, -.014, .12, -.014, .16, 0, -.16, .014}, 0); Patch4(f, o, {-.16, .014, .16, 0, .12, .014, -.16, .014}, 0);
      Patch4(f, o, {-.05, -.10, -.01, -.10, .05, 0, 0, 0}, .001); Patch4(f, o, {0, 0, .05, 0, -.01, .10, -.05, .10}, .001);
    }
  }
  Tubes(s, 0, high, kLampDeep, false, .72, 1);
}

// ------------------------------------------------------------------ Level 12: across from the glass
void MuseumScene(Set& s, int marks, int how) {
  constexpr double half = 1.42, high = 2.74, deep = 4.6, low = .32;
  const Tint cloth{.58f, .56f, .49f}, oak{.26f, .15f, .085f}, gold{.56f, .40f, .16f}, ivory{.86f, .82f, .72f};
  for (double e : {-1.0, 1.0}) { s.Side(s.Of(Surface::Wood, oak), e, half, 0, deep, 0, low); s.Side(s.Of(Surface::Damask, cloth, .96), e, half, 0, deep, low, high); }
  s.Over(s.Of(Surface::Wood, oak), -half, half, 0, low, deep);
  s.Over(s.Of(Surface::Damask, cloth), -half, half, low, high, deep);
  s.Level(s.Of(Surface::Parquet, {.86f, .74f, .62f}), -half, half, 0, deep, 0);
  s.Level(s.Of(Surface::Plaster, ivory), -half, half, 0, deep, high, false);
  s.Run(Surface::Wood, oak, half, deep, low - .01, low + .04, .025);
  s.Run(Surface::Plaster, ivory, half, deep, high - .16, high, .09);
  // A picture shows a room; `more`: with pictures in it.
  const auto Room = [&](const Base& q, double w, double h, int walls, bool more) {
    const Tint t = Of3(WallColour(walls));
    const auto Oil = [&](Tint c, double k = 1) { return s.Of(Surface::Plaster, c, k); }; // plain colours, as from a brush
    const double x = w * .46, y0 = -h * .22, y1 = h * .30, vx = w * .06;
    Patch(Oil(t, 1.25), q, vx - x, y0, vx + x, y1, .006);
    Patch4(Oil(t, .85), q, {-w, -h, vx - x, y0, vx - x, y1, -w, h}, .006);
    Patch4(Oil(t, 1.05), q, {vx + x, y0, w, -h, w, h, vx + x, y1}, .006);
    Patch4(Oil({.44f, .30f, .19f}), q, {-w, -h, w, -h, vx + x, y0, vx - x, y0}, .006);
    Patch4(Oil(ivory, .95), q, {vx - x, y1, vx + x, y1, w, h, -w, h}, .006);
    if (walls == kWallsSeen - 1) { // painted halfway up, as where only the staff go
      const Tint d{.34f, .42f, .34f};
      const double t0 = y0 + (y1 - y0) * .42;
      Patch(Oil(d, 1.2), q, vx - x, y0, vx + x, t0, .007);
      Patch4(Oil(d, .8), q, {-w, -h, vx - x, y0, vx - x, t0, -w, -h * .16}, .007);
      Patch4(Oil(d), q, {vx + x, y0, w, -h, w, -h * .16, vx + x, t0}, .007);
    }
    Patch(Oil({.09f, .07f, .06f}), q, vx - x * .18, y0, vx + x * .22, y0 + (y1 - y0) * .72, .008);
    if (!more) return;
    const double my = (y0 + y1) / 2 + h * .02;
    for (double e : {-1.0, 1.0}) {
      Patch(Oil(gold, 1.3), q, vx + e * x * .62 - w * .11, my - h * .14, vx + e * x * .62 + w * .11, my + h * .14, .009);
      Patch(Oil({.80f, .78f, .68f}), q, vx + e * x * .62 - w * .085, my - h * .115, vx + e * x * .62 + w * .085, my + h * .115, .010);
    }
    // foreshortened, on the wall to the left and to the right
    Patch4(Oil(gold, 1.2), q, {-w * .93, -h * .36, -w * .62, -h * .22, -w * .62, h * .30, -w * .93, h * .46}, .009);
    Patch4(Oil({.72f, .72f, .64f}), q, {-w * .89, -h * .29, -w * .66, -h * .17, -w * .66, h * .24, -w * .89, h * .38}, .010);
    Patch4(Oil(gold, 1.2), q, {w * .70, -h * .24, w * .95, -h * .38, w * .95, h * .48, w * .70, h * .33}, .009);
    Patch4(Oil({.72f, .72f, .64f}), q, {w * .74, -h * .18, w * .91, -h * .30, w * .91, h * .39, w * .74, h * .27}, .010);
  };
  constexpr double w = .66, h = .80, bar = .085;
  const bool more = marks & 4;
  const Base mid = s.Back(-.42, 1.48, deep);
  Writer g = s.Of(Surface::Gloss, gold), r = s.Of(Surface::Metal, {.58f, .46f, .24f});
  // over the middle a lamp on an arm
  for (double x : {-.16, .16}) Tube(r, mid.At(x, 1.02, 0), mid.At(x, 1.06, .20), .009, .009, 6);
  Tube(r, mid.At(-.30, 1.05, .22), mid.At(.30, 1.05, .22), .026, .026, 9);
  if (marks & 1) { // the odd one hangs there: a sky, a yard with bare trees, a gate that stands open
    Rim(g, mid, w - .03, h - .03, bar, .06);
    const Base q = mid.On(0, 0, .010);
    const double a = w - .03, c = h - .03, floor = -c * .30;
    const auto Oil = [&](Tint t, double k = 1) { return s.Of(Surface::Plaster, t, k); };
    Patch(Oil({.80f, .84f, .86f}), q, -a, c * .30, a, c, .006);
    Patch(Oil({.90f, .89f, .83f}), q, -a, c * .16, a, c * .30, .006);
    Patch(Oil({.46f, .44f, .38f}), q, -a, floor, a, c * .16, .006);
    Patch(Oil({.42f, .43f, .34f}), q, -a, -c, a, floor, .006);
    Patch4(Oil({.60f, .58f, .50f}), q, {-a * .10, -c, a * .50, -c, a * .40, floor, a * .16, floor}, .007);
    Patch(Oil({.10f, .10f, .09f}), q, a * .14, floor, a * .42, c * .04, .008);
    for (double x : {-.74, -.42, .72}) { // trees
      const double foot = floor - c * .10 * (1 + x * .3), top = c * (.62 - .1 * x);
      Patch4(Oil({.14f, .11f, .08f}), q, {a * x - .013, foot, a * x + .013, foot, a * x + .005, top, a * x - .005, top}, .009);
      for (int i = 0; i < 4; ++i) { const double e = i % 2 ? 1 : -1, y = foot + (top - foot) * (.42 + .13 * i); Patch4(Oil({.14f, .11f, .08f}), q, {a * x, y, a * x, y + .012, a * x + e * .105, y + .115, a * x + e * .10, y + .108}, .0095); }
    }
  } else if (marks & 2) { // taken down: the cloth behind it has kept its colour
    Patch(s.Of(Surface::Damask, cloth, 1.35), mid, -w, -h, w, h, .003);
    Tube(r, mid.At(0, h - .06, 0), mid.At(0, h - .06, .05), .012, .012, 7);
  } else {
    Rim(g, mid, w - .03, h - .03, bar, .06);
    Room(mid.On(0, 0, .010), w - .03, h - .03, how, more);
  }
  if (marks & 2) { // it leans against the wall beside it
    Base q = s.b.On(.98, .74, -3.15).Turned(.72).Tip(-.16);
    Writer b = s.Of(Surface::Wood, oak, .8);
    Bar(b, q, -.60, -.72, -.03, .60, .72, -.002, false, 0);
    Rim(g, q, .50, .62, .085, .05);
    Room(q, .50, .62, how, more);
  }
  { // one on the wall to the left, always the same
    const Base q = s.Left(half, 1.48, 2.9);
    Rim(g, q, .52, .62, .08, .05);
    Room(q.On(0, 0, .004), .52, .62, (how + 3) % kWallsSeen, more);
  }
  { // a rope before it, on two posts
    for (double x : {-1.10, .28}) { Lathe(r, s.b.On(x, 0, -deep + .85), {{.13, 0}, {.13, .02}, {.025, .05}, {.020, .80}, {.040, .84}, {.030, .90}, {0, .92}}, 12); }
    Writer c = s.Of(Surface::Cloth, {.36f, .06f, .07f});
    const auto at = [&](double t) { return s.b.At(-1.10 + 1.38 * t, .80 - .26 * std::sin(t * kPi), -deep + .85); };
    for (int k = 0; k < 8; ++k) { Tube(c, at(k / 8.0), at((k + 1) / 8.0), .022, .022, 8); Ball(c, at(k / 8.0), .022, 8, 5); }
  }
  Writer sh = s.Of(Surface::ShadeGlass, {1, 1, 1});
  const Base l = s.b.On(0, kLampHigh, -kLampDeep);
  Lathe(sh, l, {{0, -.12}, {.07, -.10}, {.11, -.06}, {.12, 0}, {.11, .06}, {.05, .11}}, 16);
  Lathe(r, l, {{.055, .10}, {.055, .13}, {.012, .15}, {.012, high - kLampHigh}}, 10);
}

} // namespace scenes
} // namespace mesh
} // namespace yr
