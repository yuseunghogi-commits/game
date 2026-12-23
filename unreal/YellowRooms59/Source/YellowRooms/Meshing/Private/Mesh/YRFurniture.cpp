#include "YRFurniture.h"

namespace yr {
namespace mesh {
namespace parts {

void Folded(Piece& p, const Base& b, double w, double d, double h, Tint t) {
  Writer c = W(p, Surface::Cloth);
  Paint(c, t);
  Soft(c, b, -w / 2, 0, -d / 2, w / 2, h, d / 2, std::min(h * .45, .03));
}
void Telephone(Piece& p, const Base& b) {
  Writer g = W(p, Surface::Gloss);
  Paint(g, kBlack);
  Soft(g, b, -.085, 0, -.075, .085, .055, .075, .02);
  Lathe(g, b.On(0, .05, .01), {{.055, 0}, {.040, .03}, {.032, .05}, {0, .052}}, 12);
  Lathe(g, b.On(0, .03, -.075).Tip(-.9), {{.042, 0}, {.042, .008}, {.036, .012}, {0, .013}}, 14);
  Tube(g, b.At(-.085, .125, .01), b.At(.085, .125, .01), .012, .012, 8);
  for (double s : {-1.0, 1.0}) { Lathe(g, b.On(s * .088, .085, .01), {{.024, 0}, {.027, .012}, {.018, .04}, {0, .046}}, 10); Tube(g, b.At(s * .035, .09, .01), b.At(s * .035, .120, .01), .008, .008, 6); }
}

void Dresser(Household& k, bool glass) {
  const double u = k.u, v = k.v, h = std::min(k.o.h, .90);
  Writer w = k.Of(Surface::Wood, k.wood);
  for (double x : {-1.0, 1.0}) for (double z : {-1.0, 1.0}) k.Leg(w, x * (u - .035), z * (v - .035), .14, .014, .026);
  Bar(w, k.b, -u + .01, .12, -v + .014, u - .01, h - .03, v, true, 0);
  Bar(w, k.b, -u - .0, h - .03, -v - .0, u, h, v, false, 0);
  Paint(w, k.wood, 1.08);
  const int rows = h > .8 ? 3 : 2;
  k.v -= .014;
  if (u > .4) { k.Drawers(w, -u + .03, -.006, h - .24, h - .045, 1); k.Drawers(w, .006, u - .03, h - .24, h - .045, 1); k.Drawers(w, -u + .03, u - .03, .14, h - .24, rows - 1); }
  else k.Drawers(w, -u + .03, u - .03, .14, h - .045, rows);
  k.v += .014;
  if (glass) {
    const double gh = .72, gw = std::min(u * 1.5, .84);
    const Base m = k.Fore(0, h + .06 + gh / 2, v - .055).Tip(.07);
    Paint(w, k.wood);
    for (double s : {-1.0, 1.0}) Bar(w, k.b, s * (gw / 2 + .05) - .018, h, v - .075, s * (gw / 2 + .05) + .018, h + gh * .75, v - .045, true, 4);
    BlindMirror(k.p, m, gw, gh, k.wood);
    Bar(w, m, -gw / 2 - .035, -gh / 2 - .035, -.012, gw / 2 + .035, gh / 2 + .035, 0, true, 32);
  }
  Clutter(k.p, k.Fore(0, h, v - (glass ? .20 : .14)), -u + .05, u - .05, .20, .45, k.r);
}
void Floorlamp(Household& k) {
  Writer g = k.Of(Surface::Gloss, k.r.Chance(.5) ? kBrass : kBlack), c = k.Of(Surface::Cloth, k.r.Chance(.5) ? Tint{.72f, .62f, .44f} : k.Fabric());
  const double h = k.o.h, r = k.u - .01;
  Lathe(g, k.b, {{r * .86, 0}, {r * .84, .015}, {r * .30, .035}, {.013, .06}, {.013, h - .30}, {.022, h - .28}, {.010, h - .26}}, 14);
  Lathe(c, k.b, {{r, h - .30}, {r * .58, h - .01}}, 16);
  Lathe(c, k.b, {{r * .57, h - .012}, {r * .985, h - .298}}, 16); // inside
  Tube(g, k.b.At(0, h - .26, 0), k.b.At(0, h - .02, 0), .008, .008, 6);
  for (int i = 0; i < 3; ++i) { const double a = i * 2 * kPi / 3; Tube(g, k.b.At(0, h - .02, 0), k.b.At(r * .57 * std::cos(a), h - .012, r * .57 * std::sin(a)), .003, .003, 4); }
}
void SideTable(Household& k) {
  Writer w = k.Of(Surface::Wood, k.wood);
  const double h = k.o.h, r = k.u;
  Lathe(w, k.b.On(0, h - .022, 0), {{r - .015, 0}, {r, .006}, {r, .016}, {r - .008, .022}, {0, .022}}, 18);
  Disc(w, k.b.At(0, h - .022, 0), {0, -1, 0}, r - .015, 18);
  Lathe(w, k.b, {{.045, .10}, {.030, .14}, {.024, .28}, {.034, h * .7}, {.022, h - .08}, {.06, h - .022}}, 10);
  for (int i = 0; i < 3; ++i) { const double a = .5 + i * 2 * kPi / 3; Tube(w, k.b.At(0, .14, 0), k.b.At(r * .55 * std::cos(a), .09, r * .55 * std::sin(a)), .018, .015, 6); Tube(w, k.b.At(r * .55 * std::cos(a), .09, r * .55 * std::sin(a)), k.b.At(r * .86 * std::cos(a), .012, r * .86 * std::sin(a)), .015, .013, 6); }
  if (k.r.Chance(.3)) Telephone(k.p, k.b.On(0, h, 0)); else Clutter(k.p, k.b.On(0, h, 0), -r * .62, r * .62, r * .9, .8, k.r);
}
void Trunk(Household& k) {
  static const Tint hides[] = {{.30f, .19f, .12f}, {.16f, .20f, .19f}, {.36f, .27f, .17f}};
  const Tint t = hides[k.r.Int(3)];
  const double u = k.u, v = k.v, h = k.o.h;
  Writer c = k.Of(Surface::Cloth, t), w = k.Of(Surface::Wood, k.wood, .8), g = k.Of(Surface::Gloss, kBrass, .8);
  Soft(c, k.b, -u + .01, .02, -v + .01, u - .01, h - .01, v - .01, .02);
  for (double x : {-u * .6, 0.0, u * .6}) Bar(w, k.b, x - .028, .012, -v, x + .028, h, v, true, 0);
  for (double y : {.02, h * .66, h - .05}) Bar(w, k.b, -u, y, -v + .002, u, y + .035, v - .002, false, 0);
  for (double x : {-u, u - .05}) for (double z : {-v - .003, v - .047}) for (double y : {.012, h - .055}) Bar(g, k.b, x - .002, y, z, x + .052, y + .055, z + .05, false, 0);
  Bar(g, k.b, -.04, h * .6, -v - .008, .04, h * .74, -v, true, 0);
  if (k.r.Chance(.5)) { const double x = k.r.Range(-.15, .15), a = k.r.Range(-.2, .2); Folded(k.p, k.b.On(x, h, 0).Turned(a), .46, .34, .07, k.r.Chance(.5) ? kLinen : k.Fabric()); }
}
void Screen(Household& k) {
  Writer w = k.Of(Surface::Wood, k.wood, .9), c = k.Of(Surface::Cloth, k.Fabric());
  const double h = k.o.h, lw = 2 * k.u / 3, deep = 2 * k.v - .03, len = std::hypot(lw, deep), lean = std::asin(deep / len);
  for (int i = 0; i < 3; ++i) {
    const double x0 = -k.u + lw * i, z0 = i % 2 ? k.v - .015 : -k.v + .015, turn = i % 2 ? -lean : lean;
    const Base b = k.b.On(x0, 0, z0).Turned(turn);
    Bar(w, b, .0, .0, -.012, .035, h, .012, true, 4);
    Bar(w, b, len - .035, .0, -.012, len, h, .012, true, 4);
    for (double y : {.10, h * .5, h - .04}) Bar(w, b, .035, y, -.012, len - .035, y + .04, .012, false, 1 | 2);
    for (int e = 0; e < 2; ++e) Bar(c, b, .035, e ? h * .5 + .04 : .14, -.004, len - .035, e ? h - .04 : h * .5, .004, true, 1 | 2 | 4 | 8);
  }
}
void Sideboard(Household& k) {
  Writer w = k.Of(Surface::Wood, k.wood);
  const double u = k.u, v = k.v, h = k.o.h;
  for (double x : {-1.0, 1.0}) for (double z : {-1.0, 1.0}) k.Leg(w, x * (u - .05), z * (v - .05), .16, .016, .03);
  Bar(w, k.b, -u + .01, .15, -v + .016, u - .01, h - .03, v, true, 0);
  Bar(w, k.b, -u, h - .03, -v, u, h, v, false, 0);
  Paint(w, k.wood, 1.08);
  const int n = std::max(2, static_cast<int>(2 * u / .5));
  k.v -= .016;
  for (int i = 0; i < n; ++i) {
    const double x0 = -u + .03 + (2 * u - .06) * i / n, x1 = -u + .03 + (2 * u - .06) * (i + 1) / n;
    k.Drawers(w, x0, x1, h - .20, h - .045, 1);
    Panel(w, k.Fore(-(x0 + x1) / 2, .17 + (h - .39) / 2, v - .016), (x1 - x0) / 2 - .02, (h - .39) / 2, .010);
  }
  k.v += .016;
  // plates in piles, a tureen, glasses upside down
  Writer g = k.Of(Surface::Gloss, kChina);
  for (double x = -u + .18; x < u - .14; x += k.r.Range(.26, .42)) {
    const int what = k.r.Int(4);
    const double z = k.r.Range(-.04, .06);
    if (what == 0) { const int m = 3 + k.r.Int(7); for (int i = 0; i < m; ++i) Lathe(g, k.b.On(x, h + .009 * i, z), {{.06, 0}, {.115, .010}, {.112, .013}, {.06, .006}}, 12); Disc(g, k.b.At(x, h + .009 * (m - 1) + .007, z), {0, 1, 0}, .064, 12); }
    else if (what == 1) Lathe(g, k.b.On(x, h, z), {{.06, 0}, {.05, .02}, {.12, .08}, {.13, .12}, {.09, .16}, {.02, .18}, {.022, .20}, {0, .205}}, 14);
    else if (what == 2) for (int i = 0; i < 5; ++i) { const double a = i * 1.3, q = i ? .062 : 0; Lathe(g, k.b.On(x + q * std::cos(a), h, z + q * std::sin(a)), {{.028, 0}, {.024, .09}, {0, .091}}, 8); }
    else Folded(k.p, k.b.On(x, h, z), .24, .24, .05, kLinen);
  }
}
void Bookcase(Household& k, double fill) {
  static const Tint spine[] = {{.50f, .15f, .13f}, {.20f, .34f, .26f}, {.22f, .27f, .42f}, {.66f, .48f, .24f}, {.74f, .68f, .55f}, {.36f, .22f, .15f}};
  Writer w = k.Of(Surface::Wood, k.wood), c = k.Of(Surface::Cloth, kLinen);
  const double u = k.u, v = k.v, h = k.o.h;
  for (double s : {-1.0, 1.0}) Bar(w, k.b, std::min(s * u, s * (u - .025)), 0, -v, std::max(s * u, s * (u - .025)), h - .03, v, true);
  Bar(w, k.b, -u + .025, .02, v - .012, u - .025, h - .03, v, true, 1 | 2 | 4 | 32);
  Bar(w, k.b, -u - .0, h - .03, -v - .0, u, h, v, false, 0);
  const int n = std::max(2, static_cast<int>(h / .36));
  for (int i = 0; i < n; ++i) {
    const double y = .07 + (h - .10) * i / n, room = (h - .10) / n - .03;
    Paint(w, k.wood, .95);
    Bar(w, k.b, -u + .025, y - .02, -v + .005, u - .025, y, v - .012, false, 1 | 2);
    for (double x = -u + .035; x < u - .06;) {
      if (!k.r.Chance(fill)) { x += k.r.Range(.06, .24); continue; }
      const int m = 2 + k.r.Int(8);
      for (int j = 0; j < m; ++j) {
        const double t = k.r.Range(.018, .045), bh = room * k.r.Range(.62, .92), bd = k.r.Range(.14, .19), dim = k.r.Range(.7, 1.1);
        if (x + t > u - .03) break;
        Paint(c, spine[k.r.Int(6)], dim);
        Bar(c, k.b, x, y, -v + .03, x + t - .001, y + bh, -v + .03 + bd, true, 4 | 16);
        x += t;
      }
      x += k.r.Range(.0, .05);
    }
  }
}
void Basket(Household& k) {
  Writer c = k.Of(Surface::Cloth, {.50f, .37f, .20f}), l = k.Of(Surface::Cloth, kLinen);
  const double h = k.o.h, q = std::min(k.u, k.v);
  Lathe(c, k.b, {{q * .80, 0}, {q * .88, h * .3, .012}, {q * .96, h * .8, .012}, {q, h * .86}, {q * .94, h * .87}, {q * .86, h * .7}}, 18);
  Lathe(l, k.b.On(0, h * .66, 0), {{q * .86, 0}, {q * .74, h * .14, .05}, {q * .4, h * .26, .08}, {0, h * .29}}, 14);
}
void Ironing(Household& k) {
  Writer c = k.Of(Surface::Cloth, {.62f, .60f, .52f}), m = k.Of(Surface::Gloss, {.40f, .40f, .37f}), g = k.Of(Surface::Gloss, {.14f, .14f, .14f});
  const double u = k.u, v = k.v, h = k.o.h;
  Soft(c, k.b, -u, h - .045, -v, u * .55, h, v, .02);
  Soft(c, k.b, u * .50, h - .045, -v * .72, u * .84, h, v * .72, .02);
  Soft(c, k.b, u * .78, h - .045, -v * .40, u, h, v * .40, .02);
  for (double s : {-1.0, 1.0}) { Tube(m, k.b.At(s * u * .62, 0, -v * .8), k.b.At(-s * u * .45, h - .04, -v * .3), .011, .011, 6); Tube(m, k.b.At(s * u * .62, 0, v * .8), k.b.At(-s * u * .45, h - .04, v * .3), .011, .011, 6); Tube(m, k.b.At(s * u * .62, .012, -v * .8), k.b.At(s * u * .62, .012, v * .8), .011, .011, 6); }
  const Base i = k.b.On(-u * .55, h, 0);
  Soft(g, i, -.10, .0, -.055, .11, .05, .055, .018);
  Tube(g, i.At(-.07, .11, 0), i.At(.06, .11, 0), .014, .014, 8);
  for (double x : {-.06, .05}) Tube(g, i.At(x, .045, 0), i.At(x, .11, 0), .007, .007, 6);
  if (k.r.Chance(.7)) Folded(k.p, k.b.On(u * .1, h, 0), .34, .24, k.r.Range(.05, .16), kLinen);
}
void Console(Household& k) {
  Writer w = k.Of(Surface::Wood, k.wood);
  const double u = k.u, v = k.v, h = k.o.h;
  Bar(w, k.b, -u, h - .03, -v, u, h, v, false, 0);
  Bar(w, k.b, -u + .03, h - .13, -v + .02, u - .03, h - .03, v, false, 8);
  for (double x : {-1.0, 1.0}) for (double z : {-1.0, 1.0}) k.Leg(w, x * (u - .05), z * (v - .04), h - .13, .012, .022);
  Bar(w, k.b, -u + .04, .16, -v + .04, u - .04, .18, v - .02, false, 0);
  k.Drawers(w, -.16, .16, h - .125, h - .035, 1);
  if (k.r.Chance(.4)) Telephone(k.p, k.b.On(k.r.Range(-.1, .1), h, .02)); else Clutter(k.p, k.Fore(0, h, 0), -u + .06, u - .06, .20, .5, k.r);
}
void Cartons(Household& k) {
  double y = 0;
  while (y < k.o.h - .18) {
    const double w = k.r.Range(.74, .96) * 2 * k.u, d = k.r.Range(.74, .96) * 2 * k.v, h = std::min(k.o.h - y, k.r.Range(.24, .40)), a = k.r.Range(-.05, .05);
    Carton(k.p, k.b.On(0, y, 0).Turned(a).On(0, 0, -d / 2), w, d, h, k.r);
    y += h + .001;
  }
}

} // namespace parts
} // namespace mesh
} // namespace yr
