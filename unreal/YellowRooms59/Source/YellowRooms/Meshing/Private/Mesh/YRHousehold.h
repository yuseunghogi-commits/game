// The plain furniture of the levels people might have lived in (Level 3 and later).
// Private to the meshing module.
#pragma once

#include "YRPlanMeshParts.h"

namespace yr {
namespace mesh {
namespace parts {

constexpr Tint kChina{.86f, .85f, .80f}, kLinen{.93f, .90f, .82f}, kBlack{.030f, .028f, .027f};

struct Household : Stock {
  Tint cloth; // what most of it is covered with
  Household(Piece& piece, const plan::Prop& prop, Tint stock, Tint stuff) : Stock(piece, prop, stock), cloth(stuff) {}
  Tint Fabric() { static const Tint all[] = {{.46f, .13f, .15f}, {.20f, .32f, .20f}, {.60f, .41f, .17f}, {.24f, .30f, .39f}}; return r.Chance(.5) ? cloth : all[r.Int(4)]; }

  void Bed() {
    Writer w = Of(Surface::Wood, wood);
    const bool wide = o.w > 1.3;
    // a board at each end between two turned posts, with a rail along its top
    for (int end = 0; end < 2; ++end) {
      const double z = end ? -v + .035 : v - .035, top = end ? .66 : 1.10, x1 = u - .035;
      Paint(w, wood);
      Bar(w, b, -x1, end ? .16 : .24, z - .014, x1, top - .035, z + .014, true, 3);
      for (double face : {-1.0, 1.0}) {
        if (!end && face > 0) break; // this side stands at a wall
        Base q = b.On(0, (top + (end ? .20 : .52)) / 2, z + face * .014);
        q.x = b.Dir(face, 0, 0);
        q.z = b.Dir(0, 0, face);
        const int n = wide ? 3 : 2;
        const double w1 = 2 * x1 / n;
        Paint(w, wood, 1.04);
        for (int k = 0; k < n; ++k) Panel(w, q.On((k - (n - 1) / 2.0) * w1, 0, 0), w1 / 2 - .055, (top - (end ? .20 : .52)) / 2 - .070, .009);
      }
      Paint(w, wood, 1.06);
      Soft(w, b, -x1, top - .045, z - .024, x1, top, z + .024, .016);
      Bar(w, b, -x1, end ? .155 : .235, z - .020, x1, end ? .195 : .275, z + .020, false, 3);
      for (double s : {-1.0, 1.0}) Lathe(w, b.On(s * (u - .030), 0, z), {{.016, 0}, {.021, .03}, {.026, .09}, {.029, .12}, {.029, top - .06}, {.024, top - .045}, {.032, top - .020}, {.032, top + .005}, {.018, top + .022}, {.026, top + .048}, {.022, top + .070}, {0, top + .082}}, 14);
    }
    for (double s : {-1.0, 1.0}) Bar(w, b, std::min(s * u, s * (u - .035)), .20, -v + .05, std::max(s * u, s * (u - .035)), .36, v - .06, false, 0);
    Writer c = Of(Surface::Cloth, kLinen, .92);
    Soft(c, b, -u + .04, .30, -v + .06, u - .04, .515, v - .07, .035);
    const Tint cover = Fabric(), over = Fabric();
    const uint32_t look = static_cast<uint32_t>(r() * 4294967295.0);
    const bool blanket = r.Chance(.35);
    Writer q = Of(Surface::Cloth, cover);
    Spread(q, b, u - .030, .27, .545, -v + .066, v - .60, look);
    Paint(c, kLinen);
    Spread(c, b, u - .021, .33, .560, v - .74, v - .47, look + 1); // the sheet, folded back
    for (int k = 0; k < (wide ? 2 : 1); ++k) Pillow(c, b.On(wide ? (k ? .36 : -.36) : 0, .590, v - .265).Tip(.20).Turned(.06 * (Hash01(look % 9973u, k, 152) - .5)), .66, .42, .19);
    if (blanket) { Paint(q, over); Spread(q, b, u - .020, .36, .566, -v + .14, -v + .54, look + 2); } // at the foot
  }
  /** Folded linen in a pile, seen from the front and the sides. */
  void Pile(Writer& c, double x0, double x1, double y0, double y1, double z0, double z1, int folds, Tint t) {
    const V3 fore = b.Dir(0, 0, -1), left = b.Dir(-1, 0, 0), right = b.Dir(1, 0, 0);
    double under = -1; // how far back the one below it begins
    for (int j = 0; j < folds; ++j) {
      const double a = y0 + (y1 - y0) * j / folds, e = y0 + (y1 - y0) * (j + 1) / folds, in = r.Range(0, .012), at = r() * .4;
      Paint(c, t, .94 + .06 * r());
      const float k[4] = {.52f, .52f, 1, 1};
      const double h = e - a, bow = std::min(.014, h * .45), y[4] = {a, a + h * .22, a + h * .78, e}, z[4] = {bow, 0, 0, bow}, lean[4] = {-.75, -.18, .18, .75};
      for (int q = 0; q < 3; ++q) { // round where it is folded
        const double g0 = z0 + in + z[q], g1 = z0 + in + z[q + 1];
        const float s0 = k[0] + (1 - k[0]) * static_cast<float>(q) / 3, s1 = k[0] + (1 - k[0]) * static_cast<float>(q + 1) / 3;
        const V3 n0 = b.Dir(0, lean[q], -1), n1 = b.Dir(0, lean[q + 1], -1);
        c.Push(b.At(x0, y[q], g0), n0, x0 + at, y[q], s0); c.Push(b.At(x1, y[q], g0), n0, x1 + at, y[q], s0); c.Push(b.At(x1, y[q + 1], g1), n1, x1 + at, y[q + 1], s1); c.Push(b.At(x0, y[q + 1], g1), n1, x0 + at, y[q + 1], s1);
        c.Close(b.At(x0, y[q], g0), b.At(x1, y[q], g0), b.At(x1, y[q + 1], g1), fore);
        for (int side = 0; side < 2; ++side) Face(c, {b.At(side ? x1 : x0, y[q], g0), b.At(side ? x1 : x0, y[q], z1), b.At(side ? x1 : x0, y[q + 1], z1), b.At(side ? x1 : x0, y[q + 1], g1)}, side ? right : left, {g0, y[q], z1, y[q], z1, y[q + 1], g1, y[q + 1]}, {s0, s0, s1, s1});
      }
      if (j && in + bow < under - 1e-4) Face(c, {b.At(x0, a, z0 + in + bow), b.At(x1, a, z0 + in + bow), b.At(x1, a, z0 + under), b.At(x0, a, z0 + under)}, {0, -1, 0}, {x0, z0, x1, z0, x1, z0 + .01, x0, z0 + .01}, {.4f, .4f, .4f, .4f});
      under = in + bow;
      Face(c, {b.At(x0, e, z0 + in + bow), b.At(x1, e, z0 + in + bow), b.At(x1, e, z1), b.At(x0, e, z1)}, {0, 1, 0}, {x0, z0, x1, z0, x1, z1, x0, z1}, {1, 1, 1, 1});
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
  void Seat(int places) { // an armchair, or a sofa for two or three: arms that roll outwards, loose cushions sewn round with a cord
    const Tint t = Fabric();
    Writer w = Of(Surface::Wood, wood, .8), c = Of(Surface::Cloth, t);
    for (double x : {-1.0, 1.0}) for (double z : {-1.0, 1.0}) Lathe(w, b.On(x * (u - .06), 0, z * (v - .06)), {{.015, 0}, {.017, .012}, {.024, .05}, {.030, .075}, {.026, .11}}, 12);
    Soft(c, b, -u + .02, .10, -v + .03, u - .02, .30, v - .01, .02);
    constexpr double kArm = .15, kRoll = .076;
    const double in = u - kArm, front = -v + .026;
    std::vector<plan::P2> cut{{.054, .12}, {.054, .42}, {.056, .455}, {.063, .485}};
    for (int k = 0; k <= 8; ++k) { const double a = kPi * (-.22 + .72 * k / 8.0); cut.push_back({kRoll * std::cos(a), .556 + kRoll * std::sin(a)}); }
    for (double s : {-1.0, 1.0}) {
      const Base q = b.On(s * (u - kRoll), 0, 0).Turned(kPi / 2);
      const double way = Dot(q.x, b.z) > 0 ? 1 : -1, a0 = way * front, a1 = way * (v - .07);
      Paint(c, t);
      Shaped(c, q, std::min(a0, a1), std::max(a0, a1), cut);
      std::vector<V3> cord; // up one side of its front, over the roll and down the other
      for (size_t k = 0; k < cut.size(); ++k) cord.push_back(q.At(a0, cut[k].z, cut[k].x));
      for (size_t k = cut.size() - 1; k-- > 0;) cord.push_back(q.At(a0, cut[k].z, -cut[k].x));
      Paint(c, t, .86);
      Winding(c, cord, std::vector<double>(cord.size(), .0055), 6);
    }
    Paint(c, t);
    Soft(c, b.On(0, .12, v - .20).Tip(.10), -u + .030, 0, -.02, u - .030, o.h - .125, .145, .065);
    Paint(c, t, 1.12);
    for (int k = 0; k < places; ++k) {
      const double x0 = -in + 2 * in * k / places + .008, x1 = -in + 2 * in * (k + 1) / places - .008, tilt = r.Range(-.012, .012);
      Puffed(c, b, x0, .28, front - .010, x1, .440, v - .19, .042, .026, true);
      Puffed(c, b.On(0, .448, v - .205).Tip(.14 + tilt - kPi / 2), x0, 0, 0, x1, .115, o.h - .49, .045, .034, true);
    }
    if (places > 1 && r.Chance(.6)) {
      Paint(c, Fabric());
      const double side = r.Chance(.5) ? 1 : -1, lean = r.Range(-.12, .12);
      Pillow(c, b.On(side * (in - .20), .640, v - .425).Tip(-1.22).Turned(lean), .42, .42, .17);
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
};

} // namespace parts
} // namespace mesh
} // namespace yr
