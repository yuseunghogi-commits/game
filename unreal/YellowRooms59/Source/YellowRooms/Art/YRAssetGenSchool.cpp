// Level 4, Starling Lane School. All of it original: the tiles, the five signs that stand for the days, the drawings,
// the tune of the reed organ.
#include "YRAssetGenParts.h"

namespace yrart {

using namespace parts;

Image FloorTile() {
  // cement tiles, 20 cm: four of them make a ring of eight petals, a small lozenge sits in the middle of each
  const int S = Px(1024), n = 4;
  return Make(S, S, false, [&](int px, int py, double& r, double& g, double& b) {
    const double u = static_cast<double>(px) / S, v = static_cast<double>(py) / S;
    const int i = static_cast<int>(u * n), j = static_cast<int>(v * n);
    const double fx = u * n - i, fy = v * n - j, m = kFloorTileRepeat / n; // m per tile
    // from the nearest corner of the tile, where the ring has its middle
    const double cx = (fx < .5 ? fx : 1 - fx) * m, cy = (fy < .5 ? fy : 1 - fy) * m, near = std::hypot(cx, cy), way = std::atan2(cy, cx);
    const double mx = std::abs(fx - .5) * m, my = std::abs(fy - .5) * m;
    const double petal = .062 + .010 * std::abs(std::cos(4 * way)), e = .0007;
    double k = .86, warm = 0; // cream
    const auto Ink = [&](double d, double tone, double hue) { const double a = 1 - Smooth(-e, e, d); k += (tone - k) * a; warm += (hue - warm) * a; };
    Ink(near - petal - .012, .40, -.4);           // a dark ring
    Ink(near - petal - .006, .80, 0);
    Ink(near - petal, .56, .9);                   // petals
    Ink(std::max(near - petal + .004, .0030 - near * std::abs(std::sin(4 * way)) / 4), .66, .9);
    Ink(near - .026, .42, -.4);
    Ink(near - .016, .84, 0);
    Ink(mx + my - .021, .44, -.4);                // the lozenge
    Ink(mx + my - .011, .70, .7);
    const double edge = std::min(std::min(fx, 1 - fx), std::min(fy, 1 - fy)) * m, grout = 1 - Smooth(.0009, .0017, edge);
    k *= .90 + .14 * Hash2(i, j, 601);
    // trodden: the pattern pales where feet went, dirt lies in the pores
    const double worn = Smooth(.46, .74, Fbm(u, v, 3, 5, 602));
    k += (.72 - k) * .38 * worn;
    warm *= 1 - .5 * worn;
    const Bit pore = Pores(u, v, 84, .26, .20, 605), prick = Pores(u, v, 240, .22, .34, 611), chip = Stones(u, v, 21, .34, .24, 612);
    const double grain = Grain(u, v, S, 604), scrape = Scratched(u, v, 9, .85, .95, .0006, 613), broken = chip.in * (1 - Smooth(.004, .012, std::min(std::min(fx, 1 - fx), std::min(fy, 1 - fy)) * m));
    k *= 1 + .14 * (Fbm(u, v, 9, 6, 603) - .5) + .06 * (Fbm(u, v, 220, 2, 614) - .5) + .08 * grain;
    k *= 1 - .30 * pore.in * (.5 + .5 * pore.dome) - .13 * prick.in + .10 * scrape;
    k += (.60 - k) * .8 * broken; // a corner gone: the cement below has no colour
    warm *= 1 - broken;
    if (Hash2(i, j, 606) < .14) { const double t = Hash2(i, j, 607) * 3; k *= 1 - .5 * (1 - Smooth(.0004, .0012, std::abs((fx - .5) * std::cos(t) + (fy - .5) * std::sin(t) + .09 * (Fbm(u, v, 24, 3, 608) - .5)) * m)); }
    k = k * (1 - grout) + .34 * grout;
    r = 226 * k * (1 + .10 * warm); g = 218 * k * (1 - .03 * warm); b = 198 * k * (1 - .20 * warm);
    const double lean = (Hash2(i, j, 609) - .5) * (fx - .5) * .7 + (Hash2(i, j, 610) - .5) * (fy - .5) * .7;
    Lay((1 - grout) * (.9 + lean - .25 * worn - .8 * broken) + .08 * grain - .9 * std::sqrt(pore.dome) * std::min(1.0, pore.size * 500) - .25 * prick.dome - .05 * scrape, .60 - .24 * worn + .30 * grout + .20 * broken + .10 * scrape);
  });
}

Image Louvre() {
  // ten slats, each leaning outwards: light on its upper edge, shade under the one above
  const int S = Px(512), n = 10;
  return Make(S, S, false, [&](int px, int py, double& r, double& g, double& b) {
    const double u = static_cast<double>(px) / S, v = static_cast<double>(py) / S;
    const int j = static_cast<int>(v * n);
    const double f = v * n - j;
    double k = .82 + .06 * Hash2(j, 0, 611);
    k *= f < .10 ? .30 + 3 * f : f < .82 ? .70 + .30 * f : f < .93 ? 1.06 : 1.06 - 6 * (f - .93);
    k *= 1 + .07 * (Streak(v, u, 190, 4, 612) - .5) + .06 * (Streak(v, u, 620, 9, 616) - .5) + .08 * (Fbm(u, v, 5, 5, 613) - .5) + .06 * Grain(u, v, S, 614);
    const double chip = Smooth(.668, .683, .8 * Fbm(u, v, 12, 4, 615) + .2 * Fbm(u, v, 90, 3, 617) + .10 * Smooth(.55, .92, f) - .06) * Smooth(.60, .80, f) * (1 - Smooth(.93, .97, f)); // paint gone along the edge
    k *= 1 - .34 * chip;
    r = 226 * k * (1 + .02 * chip); g = (225 - 14 * chip) * k; b = (220 - 34 * chip) * k;
    Lay(9 * Smooth(.02, .12, f) * (.35 + .65 * f) * (1 - Smooth(.93, .995, f)) + .12 * (Streak(v, u, 190, 4, 612) - .5) - .2 * chip, .48 + .35 * chip);
  });
}

Image Books() {
  // four rows of spines, 0.3 m high, their feet at the lower edge of each row
  const int S = Px(1024), rows = 4, per = 40;
  static const Rgb cover[] = {{116, 44, 38}, {52, 72, 92}, {62, 80, 58}, {142, 106, 60}, {84, 58, 44}, {150, 138, 112}, {70, 52, 74}, {42, 46, 50}, {128, 78, 48}};
  // where each book begins, in 40ths of the row and a bit
  double at[rows][per + 1];
  for (int j = 0; j < rows; ++j) { double x = 0; for (int i = 0; i <= per; ++i) { at[j][i] = x; x += .5 + 1.1 * Hash2(i, j, 621); } for (int i = 0; i <= per; ++i) at[j][i] /= at[j][per]; at[j][per] = 1; }
  return Make(S, S, false, [&](int px, int py, double& r, double& g, double& b) {
    const double u = (px + .5) / S, v = static_cast<double>(py) / S;
    const int j = static_cast<int>(v * rows);
    int i = 0;
    while (i + 1 < per && at[j][i + 1] <= u) ++i;
    const double wide = (at[j][i + 1] - at[j][i]) * kBooksRepeat, x = (u - at[j][i]) * kBooksRepeat, y = (1 - (v * rows - j)) * .3; // y up from the shelf
    const double high = .185 + .085 * Hash2(i, j, 622), side = std::min(x, wide - x);
    if (y > high || side < .0009) { r = 26; g = 22; b = 18; Lay(-6, .95); return; }
    Rgb c = cover[static_cast<int>(Hash2(i, j, 623) * 9) % 9];
    const double turn = 2 * x / wide - 1;
    double k = (.72 + .5 * Hash2(i, j, 624)) * (1 - .42 * turn * turn * turn * turn - .10 * turn);
    k *= 1 + .16 * (Fbm(u, v, 30, 3, 625) - .5) + .10 * Grain(u, v, S, 626);
    k *= 1 - .3 * (1 - Smooth(0, .006, high - y)) - .2 * (1 - Smooth(0, .008, y));
    // bands and a label: where a title was there is only a rubbed patch
    const double h = Hash2(i, j, 627), t = y / high;
    const Rgb gold{176, 146, 84};
    double mark = 0;
    if (h < .55) for (double q : {.16, .20, .80, .84}) mark = std::max(mark, 1 - Smooth(.0006, .0016, std::abs(t - q) * high));
    if (h > .35 && h < .75 && t > .55 && t < .74 && side > .003) mark = std::max(mark, .75 * (Streak(u * 7 - std::floor(u * 7), v, 60, 170, 628) > .45 ? 1 : .35));
    c = Mix(c, gold, .8 * mark * (.6 + .4 * Fbm(u, v, 50, 2, 629)));
    r = c.r * k; g = c.g * k; b = c.b * k;
    Lay(6 * Hash2(i, j, 630) - 260 * wide * .5 * (1 - std::sqrt(std::max(0.0, 1 - .9 * turn * turn))) + .15 * Grain(u, v, S, 626), .72 - .30 * mark);
  });
}

Image Ground() {
  // trodden earth: crumbs of it, stones pressed into it or lying on it, twigs, and what the trees let fall
  const int S = Px(1024);
  return Make(S, S, false, [&](int px, int py, double& r, double& g, double& b) {
    const double u = static_cast<double>(px) / S, v = static_cast<double>(py) / S;
    const double lie = Fbm(u, v, 4, 7, 631) - .5, grain = Grain(u, v, S, 632), crumbly = Smooth(.36, .62, Fbm(u, v, 6, 5, 636));
    double k = .62 * (1 + .40 * lie + .16 * grain + .14 * (Fbm(u, v, 300, 2, 637) - .5));
    Rgb c{196, 172, 138};
    c = Mix(c, {168, 156, 138}, Smooth(.45, .70, Fbm(u, v, 3, 4, 633)));
    double high = 0;
    for (int l = 0; l < 2; ++l) { // crumbs: the same earth, each with its own shade under it
      const Bit t = Stones(u, v, l ? 330 : 130, l ? .55 : .42, .46, 650 + 20 * static_cast<uint32_t>(l));
      const double on = t.in * (l ? .35 + .65 * crumbly : crumbly);
      k *= 1 + on * (.30 * (t.tone - .42) + .10 * std::min(1.0, 2 * t.dome) - .05);
      high = std::max(high, on * t.dome * t.size * 2400 * .8); // mm
    }
    static const Rgb stone[] = {{190, 184, 172}, {158, 150, 140}, {206, 196, 178}, {150, 128, 108}, {176, 176, 176}, {212, 206, 196}};
    for (int l = 0; l < 3; ++l) {
      static const int count[] = {170, 76, 30};
      static const double share[] = {.26, .20, .14}, size[] = {.36, .32, .27};
      const Bit t = Stones(u, v, count[l], share[l], size[l], 680 + 20 * static_cast<uint32_t>(l));
      if (t.in <= 0) continue;
      const Rgb own = stone[static_cast<int>(t.kind * 6) % 6];
      const double dirt = .35 + .4 * (1 - t.dome) * t.tone;
      c = Mix(c, Mix(own, c, dirt), t.in);
      k = k * (1 - t.in) + t.in * (.50 + .20 * t.tone + .20 * std::min(1.0, 2 * t.dome)) * (1 + .16 * grain + .18 * (Fbm(u, v, 160, 3, 638) - .5));
      high = std::max(high, t.in * std::sqrt(t.dome) * t.size * 2400 * (.35 + .4 * t.tone));
    }
    const double twig = Scratched(u, v, 9, .50, .85, .0010, 648);
    if (twig > 0) { c = Mix(c, {104, 84, 62}, .9 * twig); k = k * (1 - twig) + .62 * twig; high = std::max(high, 1.6 * twig); }
    // fallen leaves: pointed, their edges uneven, each with its ribs, its spots and its own way of curling as it dried
    double leafy = 0;
    for (int l = 0; l < 2; ++l) {
      const int n = l ? 17 : 11;
      const uint32_t salt = 641 + 70 * static_cast<uint32_t>(l);
      for (int dj = -1; dj <= 1; ++dj) for (int di = -1; di <= 1; ++di) {
        const int i = static_cast<int>(std::floor(u * n)) + di, j = static_cast<int>(std::floor(v * n)) + dj, a = (i + n) % n, d = (j + n) % n;
        if (Hash2(a, d, salt) > (l ? .30 : .36)) continue;
        const double t = 2 * kPi * Hash2(a, d, salt + 3), size = .15 + .11 * Hash2(a, d, salt + 4), px0 = u * n - i - .2 - .6 * Hash2(a, d, salt + 1), py0 = v * n - j - .2 - .6 * Hash2(a, d, salt + 2);
        const double x = (px0 * std::cos(t) + py0 * std::sin(t)) / size, y = (py0 * std::cos(t) - px0 * std::sin(t)) / size + (Hash2(a, d, salt + 5) - .5) * .5 * x * x; // its length being 2
        if (std::abs(x) > 1.45 || std::abs(y) > .8) continue;
        const double at = std::min(1.0, std::max(0.0, (x + 1) / 2)), wide = (.40 + .22 * Hash2(a, d, salt + 6)) * std::pow(std::sin(kPi * std::pow(at, .72)), .85) * (1 + .028 * std::sin(at * 74 + 5 * Hash2(a, d, salt + 7)) + .10 * (Fbm(u, v, 90, 2, 660) - .5));
        const double texel = Texel() * n / size, in = std::abs(x) < 1 ? std::min(1.0, std::max(0.0, .5 + (wide - std::abs(y)) / texel)) : 0, stalk = x < -.9 && x > -1.4 ? Hair(std::abs(y), .035) * .8 : 0;
        const double under = Smooth(.16, -.02, std::max(std::abs(y) - wide, std::abs(x) - 1)) * (1 - in);
        k *= 1 - .24 * under;
        if (in <= 0 && stalk <= 0) continue;
        static const Rgb leaf[] = {{160, 100, 52}, {140, 82, 46}, {182, 142, 74}, {112, 82, 56}, {150, 122, 72}};
        const Rgb own = leaf[static_cast<int>(Hash2(a, d, salt + 8) * 5) % 5];
        const double ribs = std::abs(y) / .16 - x * 3.2 + (y > 0 ? .3 : 0), off = std::abs(ribs - std::floor(ribs) - .5), mid = 1 - Smooth(.012, .030, std::abs(y)), side = Smooth(.44, .49, off) * Smooth(1, .5, std::abs(y) / std::max(.05, wide));
        const double spot = Smooth(.56, .70, Fbm(u + .1 * l, v, 60, 4, 661)), dry = Smooth(.55, 1.0, std::abs(y) / std::max(.05, wide) + .5 * Smooth(.6, 1, at));
        c = Mix(c, Mix(own, {96, 66, 42}, .45 * spot + .35 * dry), std::max(in, stalk));
        const double curl = std::abs(y) * std::abs(y) * (1.2 + 3 * Hash2(a, d, salt + 9)) + .25 * Smooth(.4, 1, at);
        k = k * (1 - in) + in * (.68 + .16 * (Fbm(u, v, 120, 3, 662) - .5) + .10 * side + .16 * mid - .10 * dry);
        leafy = std::max(leafy, std::max(in * (1.2 + size / n * 2400 * .20 * curl + .35 * side + .6 * mid), stalk));
      }
    }
    r = c.r * k; g = c.g * k; b = c.b * k;
    Lay(14 * lie + .6 * grain + std::max(high, leafy), .95 - .10 * std::min(1.0, leafy));
  });
}

namespace {

/** Strokes of one cell of the chalk sheet: how far a spot is from the nearest one, less half its width. x to the right and y down, 0 to 1. */
struct Strokes {
  double x, y, best = 9;
  double fill = 0; // hatched areas
  void L(double ax, double ay, double bx, double by, double w = .012) { best = std::min(best, Segment(x, y, ax, ay, bx, by) - w); }
  void B(Pt a, Pt b, Pt c, double w = .012) { best = std::min(best, ToBow({x, y}, a, b, c) - w); }
  void O(double cx, double cy, double r, double w = .012, double sx = 1) { best = std::min(best, std::abs(std::hypot((x - cx) / sx, y - cy) - r) - w); }
  void Dot(double cx, double cy, double r) { best = std::min(best, std::hypot(x - cx, y - cy) - r); }
  void Box(double x0, double y0, double x1, double y1, double w = .010) { L(x0, y0, x1, y0, w); L(x1, y0, x1, y1, w); L(x1, y1, x0, y1, w); L(x0, y1, x0, y0, w); }
  void Hatch(double inside, double k = 1) { if (inside < 0) fill = std::max(fill, k); }
};
void DrawCell(int cell, Strokes& s, int seed) {
  switch (cell) {
    case 0: // a leaf
      s.B({.22, .80}, {.12, .26}, {.78, .18}); s.B({.22, .80}, {.80, .82}, {.78, .18}); s.L(.14, .90, .64, .34);
      s.L(.36, .65, .35, .46); s.L(.36, .65, .57, .66); s.L(.50, .50, .50, .32); s.L(.50, .50, .69, .50); break;
    case 1: // a moon
      s.B({.62, .14}, {.16, .16}, {.18, .52}); s.B({.18, .52}, {.22, .88}, {.66, .86}); s.B({.62, .14}, {.36, .34}, {.40, .52}); s.B({.40, .52}, {.42, .74}, {.66, .86}); s.Dot(.72, .38, .022); s.Dot(.80, .60, .017); break;
    case 2: // a fish
      s.B({.12, .50}, {.38, .16}, {.70, .50}); s.B({.12, .50}, {.38, .84}, {.70, .50}); s.L(.70, .50, .90, .30); s.L(.90, .30, .84, .50); s.L(.84, .50, .90, .70); s.L(.90, .70, .70, .50); s.Dot(.27, .44, .024); s.B({.40, .34}, {.48, .50}, {.40, .66}); break;
    case 3: // a key
      s.O(.28, .32, .15, .013); s.L(.39, .43, .80, .84, .013); s.L(.66, .70, .76, .60, .013); s.L(.76, .80, .86, .70, .013); s.Dot(.28, .32, .02); break;
    case 4: // a kite
      s.L(.62, .10, .84, .38); s.L(.84, .38, .44, .62); s.L(.44, .62, .36, .26); s.L(.36, .26, .62, .10); s.L(.62, .10, .44, .62, .008); s.L(.36, .26, .84, .38, .008);
      s.B({.44, .62}, {.20, .66}, {.26, .78}); s.B({.26, .78}, {.32, .90}, {.10, .90}); s.L(.30, .66, .24, .72); s.L(.24, .86, .31, .82); break;
    case 5: { // lines of a hand nobody can read
      for (int l = 0; l < 6; ++l) {
        const double base = .16 + .135 * l, end = .60 + .32 * Hash2(l, seed, 651);
        double x = .07;
        for (int k = 0; x < end; ++k) {
          const double w = .022 + .018 * Hash2(k, l, 652), h = Hash2(k, l, 653) < .24 ? .062 : .030;
          if (Hash2(k, l, 654) < .17) { x += .035; continue; }
          s.B({x, base}, {x + w * .2, base - h * 2}, {x + w * .7, base - .004}, .0052); s.B({x + w * .7, base - .004}, {x + w, base + .006}, {x + w * 1.1, base - .012}, .0052);
          x += w * 1.1;
        }
      }
      break;
    }
    case 6: { // a sum in signs that are none
      for (int l = 0; l < 4; ++l) for (int k = 0; k < 4; ++k) {
        const double cx = .24 + .15 * k + .012 * Hash2(k, l, 655), cy = .16 + .165 * l + (l == 3 ? .05 : 0);
        const int what = static_cast<int>(Hash2(k, l, 656) * 5);
        if (k == 0 && l != 1) continue;
        if (what == 0) { s.B({cx - .035, cy - .04}, {cx + .06, cy - .05}, {cx, cy + .01}, .007); s.L(cx, cy + .01, cx + .02, cy + .05, .007); }
        else if (what == 1) { s.O(cx, cy + .018, .026, .007); s.B({cx + .025, cy - .05}, {cx - .04, cy - .04}, {cx - .025, cy + .02}, .007); }
        else if (what == 2) { s.L(cx - .03, cy - .045, cx - .03, cy + .045, .007); s.L(cx - .03, cy, cx + .03, cy - .04, .007); s.L(cx - .02, cy, cx + .03, cy + .045, .007); }
        else if (what == 3) { s.L(cx - .03, cy - .04, cx + .03, cy - .04, .007); s.L(cx + .03, cy - .04, cx - .02, cy + .045, .007); s.L(cx - .015, cy, cx + .025, cy + .004, .007); }
        else { s.B({cx - .03, cy + .045}, {cx - .02, cy - .09}, {cx + .03, cy + .045}, .007); s.L(cx, cy - .03, cx, cy + .02, .007); }
      }
      s.L(.17, .725, .82, .715, .007); s.L(.10, .33, .16, .33, .008); s.L(.13, .30, .13, .36, .008); break;
    }
    case 7: break; // a smear, done below
    case 8: // a house with more windows than it can have
      s.Box(.20, .36, .80, .88); s.L(.14, .38, .50, .12); s.L(.50, .12, .86, .38); s.Box(.45, .68, .56, .88);
      for (int j = 0; j < 3; ++j) for (int i = 0; i < 5; ++i) if (!(j == 2 && i > 1 && i < 4)) s.Box(.245 + .108 * i, .42 + .135 * j, .245 + .108 * i + .066, .42 + .135 * j + .075, .006);
      break;
    case 9: // two hold hands; one is far too tall
      s.O(.30, .52, .058); s.L(.30, .58, .30, .74); s.L(.30, .74, .24, .90); s.L(.30, .74, .36, .90); s.L(.30, .63, .18, .70); s.L(.30, .63, .46, .56);
      s.O(.66, .12, .052); s.L(.66, .17, .66, .56); s.L(.66, .56, .60, .90); s.L(.66, .56, .73, .90); s.L(.66, .26, .46, .56); s.L(.66, .26, .84, .60); s.Dot(.285, .515, .009); s.Dot(.315, .515, .009); break;
    case 10: // the sun in a window, with the bars across it
      s.Box(.14, .12, .86, .86); s.L(.50, .12, .50, .86, .008); s.L(.14, .46, .86, .46, .008); s.O(.62, .60, .13); s.Hatch(std::hypot(s.x - .62, s.y - .60) - .12);
      for (int k = 0; k < 10; ++k) { const double a = k * .6283; s.L(.62 + .16 * std::cos(a), .60 + .16 * std::sin(a), .62 + .21 * std::cos(a), .60 + .21 * std::sin(a), .008); } break;
    case 11: // a corridor
      s.Box(.08, .10, .92, .90); s.Box(.42, .42, .58, .60, .008); s.L(.08, .10, .42, .42, .008); s.L(.92, .10, .58, .42, .008); s.L(.08, .90, .42, .60, .008); s.L(.92, .90, .58, .60, .008);
      s.L(.20, .79, .20, .38, .007); s.L(.20, .38, .29, .42, .007); s.L(.29, .42, .29, .72, .007); s.L(.80, .79, .80, .38, .007); s.L(.80, .38, .71, .42, .007); s.L(.71, .42, .71, .72, .007); s.Hatch(std::max(std::abs(s.x - .5) - .07, std::abs(s.y - .51) - .08)); break;
    case 12: // a tree, and what sits in it
      s.B({.46, .90}, {.50, .70}, {.47, .50}); s.B({.55, .90}, {.53, .70}, {.55, .50}); s.L(.51, .56, .32, .34); s.L(.51, .52, .70, .30); s.L(.52, .50, .50, .22);
      for (int k = 0; k < 9; ++k) s.O(.50 + .25 * std::cos(k * .698), .32 + .17 * std::sin(k * .698), .075, .008);
      s.B({.60, .24}, {.66, .16}, {.72, .24}); s.Dot(.61, .215, .018); break;
    case 13: // a row of desks, one with somebody in it
      for (int k = 0; k < 4; ++k) { const double x = .16 + .21 * k; s.L(x - .07, .60, x + .07, .60); s.L(x - .05, .60, x - .05, .80); s.L(x + .05, .60, x + .05, .80); if (k == 2) { s.O(x, .40, .05); s.L(x, .45, x, .58); } } s.L(.06, .82, .94, .82, .006); s.Box(.28, .10, .72, .30); break;
    case 14: { // a map of nowhere: coasts, rivers, a frame
      s.Box(.05, .05, .95, .95, .005);
      const double c = Fbm(s.x * .8 + .1, s.y * .8 + .1, 5, 5, 661) - .52, slope = .30;
      s.best = std::min(s.best, std::abs(c) * slope * 1.2 - .0045);
      s.best = std::min(s.best, std::abs(c - .055) * slope * 1.6 - .0014); s.best = std::min(s.best, std::abs(c - .11) * slope * 1.6 - .0014);
      if (c > .01) { for (int k = 0; k < 3; ++k) { const double w = s.y - .2 - .28 * k - .16 * (Fbm(s.x, .3 + .2 * k, 4, 3, 662 + static_cast<uint32_t>(k)) - .5) * 2; s.best = std::min(s.best, std::abs(w) - .0022); } for (int k = 0; k < 7; ++k) s.Dot(.16 + .7 * Hash2(k, 1, 663), .16 + .7 * Hash2(k, 2, 663), .009); }
      else s.Hatch(std::fmod(s.y * 40, 1) - .22, .35);
      if (s.x < .05 || s.x > .95 || s.y < .05 || s.y > .95) { s.best = std::max(s.best, .006); s.fill = 0; s.Box(.05, .05, .95, .95, .005); }
      break;
    }
    case 15: // a starling on a branch
      s.B({.30, .30}, {.40, .16}, {.52, .28}, .014); s.B({.30, .30}, {.26, .50}, {.42, .66}, .014); s.B({.52, .28}, {.66, .40}, {.70, .58}, .014); s.L(.70, .58, .88, .84, .014); s.L(.88, .84, .66, .70, .014); s.B({.42, .66}, {.54, .74}, {.66, .70}, .014);
      s.L(.31, .27, .14, .22, .014); s.L(.14, .22, .29, .33, .010); s.Dot(.40, .275, .017); s.B({.44, .40}, {.60, .44}, {.76, .70}, .009); s.L(.46, .69, .44, .82, .009); s.L(.54, .72, .53, .82, .009); s.B({.12, .86}, {.44, .78}, {.92, .90}, .014);
      for (int k = 0; k < 7; ++k) s.Dot(.38 + .05 * (k % 3), .42 + .05 * k * .8, .009);
      break;
    default: break;
  }
}

} // namespace

Image ChalkSheet() {
  // 4 x 4 cells; R says how much chalk (or wax) lies there
  const int S = 1024, n = 4;
  return Make(S, S, true, [&](int px, int py, double& r, double& g, double& b) {
    const double u = static_cast<double>(px) / S, v = static_cast<double>(py) / S;
    const int i = px * n / S, j = py * n / S, cell = j * n + i;
    const double x = u * n - i, y = v * n - j;
    Strokes s{x + .010 * (Fbm(u, v, 24, 3, 671) - .5), y + .010 * (Fbm(u, v, 24, 3, 672) - .5)};
    DrawCell(cell, s, 5);
    const double tooth = Fbm(u, v, 256, 2, 673); // the stick skips over the hollows
    double k = (1 - Smooth(-.003, .005, s.best)) * (.74 + .60 * (tooth - .32));
    if (s.fill > 0) k = std::max(k, s.fill * Smooth(.50, .62, .5 + .5 * std::sin((x + y) * 150 + 3 * Fbm(u, v, 8, 2, 674))) * (.2 + tooth));
    if (cell == 7) { const double q = std::hypot((x - .5) * 1.05, (y - .5) * 1.25), sweep = Streak(.5 + .5 * std::sin(x * 2.1 + y * 1.3), y - .22 * std::sin(x * 5), 9, 60, 675); k = .55 * (1 - Smooth(.22, .46, q)) * (.25 + .75 * sweep) * (.6 + .8 * tooth); }
    const double rim = std::min(std::min(x, 1 - x), std::min(y, 1 - y));
    k *= Smooth(.008, .03, rim);
    r = g = b = 255 * std::max(0.0, k);
  });
}

Image WindowHaze() {
  // what a pane shows: nothing but brightness, and in it something like branches and the edge of a roof
  const int W = 256, H = 256;
  return Make(W, H, false, [&](int px, int py, double& r, double& g, double& b) {
    const double x = static_cast<double>(px) / W, y = static_cast<double>(py) / H;
    double k = .96 - .20 * y + .10 * (Fbm(x, y, 3, 4, 681) - .5);
    const auto Shade = [&](double d, double soft, double by) { k *= 1 - by * (1 - Smooth(-soft, soft, d)); };
    Shade(.70 + .05 * std::sin(x * 5) - y + .13 * Smooth(.44, .60, x), .10, .20);
    struct Bough { Pt a, b, c; double w; };
    static const Bough all[] = {{{.86, 1.02}, {.78, .60}, {.84, .10}, .022}, {{.81, .62}, {.62, .46}, {.40, .40}, .012}, {{.81, .42}, {.94, .30}, {1.0, .12}, .010}, {{.60, .47}, {.50, .34}, {.48, .18}, .008}, {{.82, .30}, {.70, .20}, {.62, .04}, .009}, {{.52, .43}, {.36, .44}, {.22, .34}, .006}};
    double d = 9;
    for (const Bough& q : all) d = std::min(d, ToBow({x, y}, q.a, q.b, q.c) - q.w);
    Shade(d, .035, .26);
    k *= 1 - .16 * (1 - Smooth(0, .10, std::min(std::min(x, 1 - x), std::min(y, 1 - y)))); // dust in the corners
    k *= 1 + .05 * Grain(x, y, W, 682);
    r = 246 * k; g = 244 * k; b = 238 * k;
  });
}

// ------------------------------------------------------------------ sounds

Sound SchoolLoop() {
  // corridors in the late afternoon: air, a pane that trembles now and then
  Sound s;
  const int n = s.rate * 8, fade = s.rate;
  Whiten w{411};
  double a = 0, b = 0, c = 0, d = 0;
  std::vector<double> raw(static_cast<size_t>(n + fade));
  for (double& x : raw) { const double q = w(); a += .006 * (q - a); b += .006 * (a - b); c += .05 * (q - c); d += .05 * (c - d); x = 17 * b + .30 * (c - d); }
  std::vector<double> v(static_cast<size_t>(n));
  double sum = 0;
  for (int i = 0; i < n; ++i) {
    double q = raw[static_cast<size_t>(i)];
    if (i < fade) { const double t = static_cast<double>(i) / fade; q = q * std::sqrt(t) + raw[static_cast<size_t>(n + i)] * std::sqrt(1 - t); }
    const double t = static_cast<double>(i) / s.rate, gust = std::max(0.0, std::sin(2 * kPi * .125 * t + .6));
    v[static_cast<size_t>(i)] = q * (.75 + .45 * gust) + .012 * gust * gust * std::sin(2 * kPi * 57 * t) * std::sin(2 * kPi * 171 * t);
    sum += v[static_cast<size_t>(i)];
  }
  for (double& x : v) x -= sum / n;
  s = Shut(v, s.rate, .5 / Peak(v));
  s.loop = true;
  return s;
}

Sound SchoolChildren() {
  // a playground somewhere behind many walls: calls without words, one ball
  const int rate = 24000;
  const size_t n = static_cast<size_t>(rate) * 16;
  std::vector<double> v(n, 0.0);
  Whiten w{8821};
  const auto R = [&](double lo, double hi) { return lo + (hi - lo) * (w() + .5); };
  static const double vowel[][2] = {{850, 1500}, {480, 2350}, {620, 1100}, {390, 2700}, {720, 1900}};
  for (int k = 0; k < 74; ++k) {
    const double at = R(0, 16), len = R(.10, .42), f0 = R(290, 560), bend = R(-.25, .35), loud = R(.15, 1) * R(.3, 1);
    const int from = static_cast<int>(R(0, 4.99)), to = static_cast<int>(R(0, 4.99));
    double ph = 0;
    for (size_t j = 0, m = static_cast<size_t>(len * rate); j < m; ++j) {
      const double t = static_cast<double>(j) / m, f = f0 * (1 + bend * std::sin(kPi * t * .8)) * (1 + .012 * std::sin(2 * kPi * 6 * t * len));
      ph += f / rate;
      const double f1 = vowel[from][0] + (vowel[to][0] - vowel[from][0]) * t, f2 = vowel[from][1] + (vowel[to][1] - vowel[from][1]) * t;
      double x = 0;
      for (int h = 1; h <= 8; ++h) { const double q = f * h, g = std::exp(-std::pow((q - f1) / 260, 2)) + .5 * std::exp(-std::pow((q - f2) / 380, 2)) + .04; x += g / std::sqrt(h) * std::sin(2 * kPi * h * ph); }
      v[(static_cast<size_t>(at * rate) + j) % n] += loud * x * std::pow(std::sin(kPi * std::min(1.0, t * 1.02)), .6);
    }
  }
  for (int k = 0; k < 5; ++k) { const double at = 3.1 + .62 * k - .05 * k * k; for (size_t j = 0; j < static_cast<size_t>(rate / 5); ++j) { const double t = static_cast<double>(j) / rate; v[(static_cast<size_t>(at * rate) + j) % n] += .9 * std::sin(2 * kPi * 128 * t * (1 - t)) * std::exp(-t * 30); } }
  Far(v, rate, .16, .75);
  Sound s = Shut(v, rate, .62 / Peak(v));
  s.loop = true;
  return s;
}

Sound SchoolOrgan() {
  // a reed organ and sixteen bars written for this game; one reed is flat and nobody will mend it
  struct Note { double at; int note; double beats; };
  static const Note tune[] = {{0, 69, 1}, {1, 72, 1}, {2, 70, 1}, {3, 69, 1}, {4, 67, 2}, {6, 64, 2}, {8, 65, 1}, {9, 67, 1}, {10, 69, 1}, {11, 65, 1}, {12, 62, 3},
                              {16, 70, 1}, {17, 69, 1}, {18, 67, 1}, {19, 70, 1}, {20, 69, 2}, {22, 74, 2}, {24, 72, 1}, {25, 69, 1}, {26, 67, 1}, {27, 64, 1}, {28, 65, 3},
                              {32, 72, 2}, {34, 69, 2}, {36, 74, 1.5}, {37.5, 72, .5}, {38, 70, 2}, {40, 69, 1}, {41, 67, 1}, {42, 65, 1}, {43, 69, 1}, {44, 67, 3},
                              {48, 69, 1}, {49, 70, 1}, {50, 72, 1}, {51, 74, 1}, {52, 72, 2}, {54, 65, 2}, {56, 67, 1}, {57, 70, 1}, {58, 69, 1}, {59, 64, 1}, {60, 65, 3}};
  static const int chord[16][3] = {{53, 57, 60}, {52, 55, 60}, {53, 57, 60}, {50, 53, 57}, {46, 53, 58}, {50, 53, 57}, {48, 55, 58}, {53, 57, 60},
                                   {53, 57, 60}, {46, 53, 58}, {53, 57, 60}, {48, 52, 55}, {53, 57, 60}, {50, 57, 60}, {48, 55, 58}, {53, 57, 60}};
  const int rate = 24000;
  const double beat = .56;
  const size_t n = static_cast<size_t>(std::lround(64 * beat * rate));
  std::vector<double> v(n, 0.0);
  const auto Reed = [&](double at, double len, int note, double loud) {
    const double hz = Hz(note) * (note == 67 ? .986 : 1); // that one
    const size_t m = static_cast<size_t>((len + .12) * rate), from = static_cast<size_t>(at * rate);
    for (size_t j = 0; j < m; ++j) {
      const double t = static_cast<double>(j) / rate, edge = std::min(1.0, t / .055) * std::min(1.0, (m - j) / (.10 * rate));
      double x = 0;
      for (int h = 1; h <= 9; ++h) { if (hz * h > 5200) break; x += std::sin(2 * kPi * hz * h * t + h) / std::pow(h, h % 2 ? 1.05 : 1.45) + .55 * std::sin(2 * kPi * hz * 1.0042 * h * t) / std::pow(h, 1.3); }
      v[(from + j) % n] += loud * edge * edge * x;
    }
  };
  for (const Note& q : tune) Reed(q.at * beat, q.beats * beat - .05, q.note, .30);
  for (int k = 0; k < 16; ++k) for (int c = 0; c < 3; ++c) Reed(k * 4 * beat + .012 * c, 3.8 * beat, chord[k][c], .12);
  // the bellows breathe, and their leather creaks a little
  const int breaths = 26;
  Whiten w{6120};
  double lp = 0;
  for (int pass = 0; pass < 2; ++pass) { w.st = 6120; for (size_t i = 0; i < n; ++i) { const double a = 2 * kPi * breaths * static_cast<double>(i) / n; lp += .10 * (w() - lp); if (pass) v[i] = v[i] * (1 + .13 * std::sin(a)) + .16 * lp * (1 + std::sin(a + .7)); } }
  Far(v, rate, .30, .42);
  Sound s = Shut(v, rate, .66 / Peak(v));
  s.loop = true;
  return s;
}

Sound SchoolBell() {
  // the electric bell over the door: school is out
  const int rate = Sound().rate;
  std::vector<double> v(static_cast<size_t>(rate * 46 / 10), 0.0);
  for (int k = 0; k < 44; ++k) Knock(v, rate, .072 * k + .004 * (k % 3), .52, 1420 + 6 * (k % 2), .34, .08, 131 + static_cast<uint32_t>(k));
  return InHall(v, rate, .8, .34);
}

Sound SchoolStrike() {
  // one dull stroke of the clock: not yet
  const int rate = Sound().rate;
  std::vector<double> v(static_cast<size_t>(rate * 24 / 10), 0.0);
  Knock(v, rate, 0, .9, 164, .46, 1.5, 141);
  Knock(v, rate, .004, .4, 233, .30, .4, 142);
  return InHall(v, rate, .8, .44);
}

Sound SchoolWheel() {
  // a hand wheel turned once: a pawl over the teeth, and the train behind it
  const int rate = Sound().rate;
  std::vector<double> v(static_cast<size_t>(rate * 14 / 10), 0.0);
  for (int k = 0; k < 9; ++k) { const double t = .055 * k + .004 * k * k * .5; Knock(v, rate, t, .52 + .06 * (k % 3), 880 + 60 * (k % 4), .018, .7, 151 + static_cast<uint32_t>(k)); }
  Knock(v, rate, .70, .8, 300, .070, 1.1, 161);
  double under = 0;
  for (double& x : v) { under += .004 * (x - under); x -= under; } // nine knocks in a row add up to a push to one side
  return InHall(v, rate, .7, .46);
}

Sound SchoolDoors() {
  // two tall shutters that have not been opened for a long time
  const int rate = Sound().rate;
  std::vector<double> v(static_cast<size_t>(rate * 34 / 10), 0.0);
  Knock(v, rate, 0, .8, 320, .05, 1.6, 171);
  Knock(v, rate, .11, .5, 270, .06, 1.2, 172);
  Whiten w{90210};
  for (int leaf = 0; leaf < 2; ++leaf) {
    double a = 0, b = 0;
    const double from = .28 + .22 * leaf, len = 1.7 + .3 * leaf;
    for (size_t i = 0; i < static_cast<size_t>(len * rate); ++i) {
      const double t = static_cast<double>(i) / rate, p = t / len, hz = (leaf ? 420 : 560) * (1 + .35 * std::sin(3.1 * p + leaf) + .06 * std::sin(2 * kPi * 7 * t)), f = 2 * kPi * hz / rate;
      const double grip = std::pow(.5 + .5 * std::sin(2 * kPi * (21 - 9 * p) * t), 3);
      a += f * (w() * grip - a * .10 - b);
      b += f * a;
      v[static_cast<size_t>(from * rate) + i] += .15 * a * std::sin(kPi * p) * (1 - .4 * p);
    }
  }
  Knock(v, rate, 2.28, .7, 140, .09, 1.8, 173);
  Knock(v, rate, 2.52, .5, 150, .09, 1.4, 174);
  return InHall(v, rate, .8, .42);
}

} // namespace yrart
