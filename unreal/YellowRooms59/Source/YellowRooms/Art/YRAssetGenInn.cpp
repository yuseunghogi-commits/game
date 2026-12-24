// Level 3, the Lily Bell Inn, and plain stock that later levels use too (wood, plaster, tiles, cloth).
// All of it original: the wallpaper's sprig of bells, the carpet, the twelve pictures and the waltz.
#include "YRAssetGenParts.h"

namespace yrart {

using namespace parts;

namespace {

/** Below 0 inside a bell hanging from (0, 0), y down, `s` high. */
double Bell(double x, double y, double s) {
  x = std::abs(x) / s;
  y /= s;
  if (y < 0 || y > 1.08) return std::hypot(std::max(0.0, x - .2), y < 0 ? -y : y - 1.08) * s;
  const double half = y < .72 ? .46 * std::sqrt(std::max(0.0, 1 - (1 - y / .72) * (1 - y / .72))) + .04 * y : .49 + .9 * (y - .72) * (y - .72) * 4;
  return std::max(x - half, y - 1 - .07 * std::cos(x * 11)) * s * .8;
}
/** The sprig in a cell .15 m wide and .20 m high: 1 on it, its darker lines, and how much of it is flower and stem. */
void Sprig(double x, double y, double& on, double& line, double* flower = nullptr) {
  constexpr double e = .0006;
  const auto Ink = [&](double d) { on = std::max(on, 1 - Smooth(-e, e, d)); line = std::max(line, 1 - Smooth(.0004, .0013, std::abs(d + .0006))); };
  double t = 0;
  // two long leaves
  double d = ToBow({x, y}, {.062, .182}, {.014, .145}, {.026, .066}, &t);
  Ink(d - .0115 * std::pow(std::sin(kPi * (.06 + .94 * t)), .8));
  line = std::max(line, (1 - Smooth(.0003, .0010, d)) * (t < .93));
  d = ToBow({x, y}, {.066, .184}, {.110, .172}, {.122, .118}, &t);
  Ink(d - .0090 * std::pow(std::sin(kPi * (.06 + .94 * t)), .8));
  line = std::max(line, (1 - Smooth(.0003, .0010, d)) * (t < .93));
  // the stem, bent over by its bells
  const Pt a{.064, .183}, b{.052, -.012}, c{.124, .040};
  const double leaves = on;
  d = ToBow({x, y}, a, b, c);
  on = std::max(on, 1 - Smooth(.0007, .0016, d));
  for (int k = 0; k < 5; ++k) {
    const double at = .50 + .122 * k;
    const Pt p = Bow(a, b, c, at);
    const double side = k < 2 ? .013 - .005 * k : .001, s = .0255 - .0026 * k, hang = .006;
    d = Segment(x, y, p.x, p.y, p.x + side, p.y + hang);
    on = std::max(on, 1 - Smooth(.0004, .0012, d));
    const double was = on;
    if (Bell(x - p.x - side, y - p.y - hang, s) < 0) line = 0; // it hangs before the leaves
    Ink(Bell(x - p.x - side, y - p.y - hang, s));
    if (flower) *flower = std::max(*flower, on - was);
  }
  if (flower) *flower = std::max(*flower, on - leaves);
}

} // namespace

Image BellPaper() {
  const int S = Px(1024);
  return Make(S, S, false, [&](int px, int py, double& r, double& g, double& b) {
    const double u = static_cast<double>(px) / S, v = static_cast<double>(py) / S, x = u * kBellRepeat, y = v * kBellRepeat;
    constexpr double w = .15, h = .20;
    const int col = static_cast<int>(x / w);
    const double cx = x - col * w;
    double on = 0, line = 0;
    double cy = y + (col & 1 ? h / 2 : 0);
    cy -= std::floor(cy / h) * h;
    Sprig(col & 1 ? w - cx : cx, cy, on, line); // every other row looks the other way
    double k = .80;
    // a watered ground: fine vertical ribs, wandering
    k *= 1 + .055 * (Streak(u, v, 170, 6, 401) - .5) + .05 * (Streak(u, v, 60, 9, 402) - .5);
    const double edge = std::min(cx, w - cx);
    k *= 1 + .10 * (1 - Smooth(.0009, .0018, std::abs(edge - .0035))) - .10 * (1 - Smooth(.0006, .0014, edge)); // a pair of thin stripes between the rows
    const double lit = on * (1 - .55 * line);
    k += .20 * lit - .10 * line * (1 - on * .3);
    k *= 1 + .06 * (Fbm(u, v, 4, 5, 403) - .5) + .05 * Grain(u, v, S, 404);
    r = 238 * k; g = (232 + 2 * lit) * k; b = (222 - 14 * lit) * k;
    const double seam = std::min(u, 1 - u) * 600; // mm
    Lay(.13 * on - .09 * line + .05 * (Streak(u, v, 170, 6, 401) - .5) + .55 * (Fbm(u, v, 4, 3, 405) - .5) + .03 * Grain(u, v, S, 404) - .22 * (1 - Smooth(.2, 1.0, seam)), .62 - .14 * lit);
  });
}

Image WovenCarpet() {
  const int S = Px(1024), n = 240; // tufts, each of one colour: the drawing is only as sharp as they are
  return Make(S, S, false, [&](int px, int py, double& r, double& g, double& b) {
    const double u = (px + .5) / S, v = (py + .5) / S;
    // the tuft that stands highest here
    const double tx = (u + .0016 * (Fbm(u, v, 20, 3, 414) - .5)) * n, ty = (v + .0016 * (Fbm(u, v, 20, 3, 415) - .5)) * n;
    const int ci = static_cast<int>(std::floor(tx)), cj = static_cast<int>(std::floor(ty));
    double high = 0, dx = 0, dy = 0;
    int ti = ci, tj = cj;
    for (int j = cj - 1; j <= cj + 1; ++j) for (int i = ci - 1; i <= ci + 1; ++i) {
      const int a = (i % n + n) % n, d = (j % n + n) % n;
      const double qx = tx - i - .5 - .36 * (Hash2(a, d, 416) - .5), qy = ty - j - .5 - .36 * (Hash2(a, d, 417) - .5), rx = .66 * (.85 + .3 * Hash2(a, d, 418)), ry = .66 * (.85 + .3 * Hash2(a, d, 419));
      const double e = qx * qx / (rx * rx) + qy * qy / (ry * ry);
      if (e >= 1) continue;
      const double h = (.74 + .26 * Hash2(a, d, 420)) * std::sqrt(1 - e);
      if (h > high) { high = h; dx = qx; dy = qy; ti = i; tj = j; }
    }
    const double x = (ti + .5) / n * kWovenRepeat, y = (tj + .5) / n * kWovenRepeat;
    constexpr double c = .25, h = 1.0 / 3;
    const double wave = c / 2 * std::sin(kPi * y / h), slope = c / 2 * kPi / h * std::cos(kPi * y / h), lean = 1 / std::sqrt(1 + slope * slope);
    const auto Off = [&](double q) { q -= std::floor(q / c + .5) * c; return std::abs(q) * lean; };
    const double net = std::min(Off(x - wave - c / 2), Off(x + wave - c / 2)); // two families of waves make a net of lozenges with bent sides
    // from the middle of the lozenge
    const double bx = x - std::floor(x / c + .5) * c, by = y - std::floor(y / h + .5) * h, near = std::hypot(bx, by);
    const double way = std::atan2(by, bx), petal = .056 * (.62 + .38 * std::abs(std::cos(2.5 * way + (by > 0 ? .3 : 0))));
    double k = .43, warm = .1;
    if (net < .0135) { k = net < .0065 ? .74 : .27; warm = net < .0065 ? .8 : 0; }
    else if (near < petal) { k = near < .013 ? .30 : near < .019 ? .95 : near > petal - .007 ? .58 : .80; warm = near < .013 ? 0 : 1; }
    else if (near < petal + .008) { k = .28; warm = 0; }
    else if (std::abs(net - .030) < .0032) { k = .56; warm = .6; }
    else if (std::abs(bx) < .010 - .16 * std::abs(std::abs(by) - .098)) { k = .72; warm = .8; } // a bud above and below
    const int a = (ti % n + n) % n, d = (tj % n + n) % n;
    // cut ends of wool: they spread from the middle of the tuft
    const double fibre = TileNoise(std::atan2(dy, dx) * 5 + 40, std::hypot(dx, dy) * 3 + 9, 4096, 2000u + static_cast<uint32_t>(a * n + d)) - .5;
    k *= (.90 + .22 * Hash2(a, d, 421)) * (.44 + .68 * std::pow(high, .75)) * (1 + .22 * fibre);
    k *= 1 + .20 * Grain(u, v, S, 411) + .10 * (Fbm(u, v, 4, 5, 412) - .5) + .06 * (Streak(u, v, 120, 3, 413) - .5);
    r = 226 * k * (1 + .06 * warm); g = 222 * k * (1 - .02 * warm); b = 214 * k * (1 - .20 * warm);
    Lay(2.2 * high + .3 * warm + .20 * fibre + .25 * Grain(u, v, S, 411) + 1.5 * (Fbm(u, v, 4, 5, 412) - .5), .95);
  });
}

namespace {
/** Polished wood, its grain along `a` (it closes at 1, which is `length` mm), `b` mm from the middle of the piece: about 1. */
double Figure(double a, double b, double length, uint32_t seed, double* pore = nullptr) {
  const Sawn w = SawnFace(a, b, length, 1300, seed, 0);
  const double open = Scratched(a, .5 + b / length, static_cast<int>(length / 11), .85, .95, .22 / length, seed + 11, 0, .05); // the vessels it drank through, cut open
  if (pore) *pore = open;
  return 1 - .20 * w.ring + .20 * w.fibre - .24 * open;
}
} // namespace

Image Wood() {
  // veneer, cut leaf after leaf from one log and laid open like a book, polished
  const int S = Px(1024), leaves = 6;
  return Make(S, S, false, [&](int px, int py, double& r, double& g, double& b) {
    const double u = (px + .5) / S, v = (py + .5) / S, wide = 1000 * kWoodRepeat / leaves;
    const int leaf = static_cast<int>(v * leaves);
    const double e = v * leaves - leaf, off = (e - .5) * wide * (leaf & 1 ? -1 : 1), seam = std::min(e, 1 - e) * wide;
    double pore = 0;
    const double cloud = Fbm(u, v, 3, 4, 429) - .5, red = Fbm(u, v, 5, 3, 428) - .5;
    const double k = .799 * Figure(u, off, 1000 * kWoodRepeat, 421 + 23 * static_cast<uint32_t>(leaf / 2), &pore) * (1 + .12 * cloud) * (1 - .10 * (1 - Smooth(.05, .35, seam)));
    r = 226 * k; g = (206 - 12 * red) * k; b = (184 - 16 * red) * k;
    const double worn = Smooth(.50, .72, Fbm(u, v, 5, 5, 426)), scrape = Scratched(u, v, 7, .8, .9, .00025, 430);
    Lay(-.06 * pore + .12 * (Fbm(u, v, 6, 3, 427) - .5) - .02 * scrape, .27 + .16 * pore + .15 * worn + .14 * scrape);
  });
}

Image Panelling() {
  // two raised panels between stiles and rails; its foot is on the floor
  const int S = Px(1024);
  return Make(S, S, false, [&](int px, int py, double& r, double& g, double& b) {
    const double u = (px + .5) / S, v = (py + .5) / S, w = kPanelRepeat / 2, mm = 1000;
    const int field = static_cast<int>(u * 2);
    const double x = u * kPanelRepeat, y = v * kPanelRepeat, cx = x - field * w;
    const double x0 = .055, x1 = w - .055, y0 = .115, y1 = kPanelRepeat - .20; // the opening of one panel, y down
    const double dl = cx - x0, dr = x1 - cx, dt = y - y0, db = y1 - y, in = std::min(std::min(dl, dr), std::min(dt, db));
    const bool upright = in > 0 || (cx < x0 || cx > x1);
    // every piece was cut from another board
    const double side = cx < w / 2 ? cx : cx - w;
    double pore = 0;
    double k = .813 * (in > 0 ? Figure(v, (cx - w / 2) * mm, mm * kPanelRepeat, 431 + 9 * static_cast<uint32_t>(field), &pore)
                       : upright ? Figure(v, side * mm + 20, mm * kPanelRepeat, 451 + 9 * static_cast<uint32_t>((field + (cx > w / 2)) % 2), &pore)
                                 : Figure(u, (y < y0 ? y - y0 / 2 : y - (y1 + kPanelRepeat) / 2) * mm, mm * kPanelRepeat, y < y0 ? 471 : 481, &pore));
    if (in <= 0 && !upright) { const double seam = std::min(std::abs(cx - x0), std::abs(cx - x1)); k *= 1 - .45 * (1 - Smooth(.0002, .0009, seam)); }
    if (in > 0) {
      // which edge is nearest says which way the slope faces: light comes from above
      const double face = in == dt ? -1 : in == db ? 1 : in == dl ? -.35 : .25;
      const double groove = Smooth(0, .003, in) * (1 - Smooth(.010, .014, in)), slope = Smooth(.014, .018, in) * (1 - Smooth(.044, .048, in));
      k *= 1 - .42 * groove + .20 * groove * face;
      k *= 1 + .20 * slope * face;
      k *= 1 - .30 * (1 - Smooth(.0003, .0014, std::abs(in - .0465)));
    }
    k *= 1 + .10 * (Fbm(u, v, 4, 4, 455) - .5);
    const double scrape = Scratched(u, v, 9, .45 + .5 * v, .7, .0004, 456, 0, 1.2) * Smooth(.45, 1, v);
    k *= (1 - .25 * Smooth(kPanelRepeat - .03, kPanelRepeat, y)) * (1 + .12 * scrape); // scuffed and mopped along the foot
    r = 226 * k; g = 205 * k; b = 183 * k;
    double high = .06 * (Fbm(u, v, 9, 4, 452) - .5) - .05 * pore - .05 * scrape;
    if (in > 0) high += -5.5 * Smooth(0, .003, in) + 6.5 * Smooth(.014, .046, in); // a groove, and the field that rises from it
    else if (!upright) high -= .35 * (1 - Smooth(.0002, .0012, std::min(std::abs(cx - x0), std::abs(cx - x1))));
    Lay(high, .32 + .14 * (Fbm(u, v, 5, 4, 454) - .5) + .18 * Smooth(kPanelRepeat - .10, kPanelRepeat, y) + .14 * pore + .15 * scrape);
  });
}

Image Parquet() {
  // herringbone: blocks .0625 x .25 m
  const int S = Px(1024), n = 4, all = 16;
  return Make(S, S, false, [&](int px, int py, double& r, double& g, double& b) {
    const double u = (px + .5) / S, v = (py + .5) / S, x = u * all, y = v * all;
    const int i = static_cast<int>(x), j = static_cast<int>(y), m = (((i - j) % (2 * n)) + 2 * n) % (2 * n);
    const bool flat = m < n;
    const int bi = (flat ? i - m + all : i) % all, bj = (flat ? j : j + m - n) % all;
    const double fx = x - i, fy = y - j, lie = flat ? m + fx : (2 * n - 1 - m) + fy, off = flat ? fy : fx;
    const double edge = std::min(std::min(off, 1 - off), std::min(lie, n - lie)) * kParquetRepeat / all;
    const double tone = Hash2(bi, bj, 461), a = lie / n * .25 + Hash2(bi, bj, 462);
    double pore = 0;
    double k = (.675 + .247 * tone) * Figure(a - std::floor(a), (off - .5) * 62.5 + 70 * (Hash2(bi, bj, 463) - .5), 1000, 4000u + static_cast<uint32_t>(bi * 31 + bj * 517), &pore);
    k *= 1 - .60 * (1 - Smooth(.0003, .0011, edge));
    k *= 1 + .12 * (Fbm(u, v, 4, 4, 465) - .5);
    const double worn = Smooth(.46, .72, Fbm(u, v, 3, 5, 469)), scrape = Scratched(u, v, 8, .9, .95, .0003, 470);
    k *= 1 + .08 * scrape * worn;
    r = 228 * k; g = (182 + 8 * Hash2(bi, bj, 466)) * k; b = 136 * k;
    const double lean = (Hash2(bi, bj, 467) - .5) * (lie / n - .5) * .45 + (Hash2(bi, bj, 468) - .5) * (off - .5) * .30; // no two lie quite alike
    Lay(lean - .7 * (1 - Smooth(.0002, .0013, edge)) - .05 * pore - .03 * scrape * worn, .27 + .20 * worn + .06 * tone + .10 * pore + .12 * scrape * worn);
  });
}

Image Plaster() {
  const int S = Px(512);
  return Make(S, S, false, [&](int px, int py, double& r, double& g, double& b) {
    const double u = static_cast<double>(px) / S, v = static_cast<double>(py) / S;
    double k = .90 * (1 + .07 * (Fbm(u, v, 4, 6, 471) - .5) + .05 * Grain(u, v, S, 472) + .04 * (Fbm(u, v, 40, 2, 473) - .5));
    k *= 1 - .05 * Smooth(.60, .80, Fbm(u, v, 3, 5, 474));
    const Bit prick = Pores(u, v, 120, .10, .16, 477);
    const Plate skin = Packed(u + .05 * (Fbm(u, v, 11, 5, 478) - .5), v + .05 * (Fbm(u, v, 11, 5, 479) - .5), 6, 480);
    const double craze = Hair(skin.edge, .00016) * Smooth(.60, .70, Fbm(u, v, 5, 4, 496)), stipple = Fbm(u, v, 330, 2, 497) - .5;
    k *= 1 - .13 * craze - .12 * prick.in + .04 * stipple;
    r = 240 * k; g = 238 * k; b = 232 * k;
    Lay(1.1 * (Fbm(u, v, 4, 4, 471) - .5) + .28 * (Fbm(u, v, 70, 3, 475) - .5) + .16 * stipple + .05 * Grain(u, v, S, 472) - .3 * craze - .5 * prick.dome, .82 + .10 * (Fbm(u, v, 5, 4, 476) - .5));
  });
}

Image Tile() {
  const int S = Px(1024), n = 8;
  return Make(S, S, false, [&](int px, int py, double& r, double& g, double& b) {
    const double u = static_cast<double>(px) / S, v = static_cast<double>(py) / S;
    const int i = static_cast<int>(u * n), j = static_cast<int>(v * n);
    const double fx = u * n - i, fy = v * n - j, m = kTileRepeat / n, edge = std::min(std::min(fx, 1 - fx), std::min(fy, 1 - fy)) * m;
    const double grout = 1 - Smooth(.0014, .0022, edge);
    double k = .93 + .05 * Hash2(i, j, 481);
    k *= 1 + .05 * (Fbm(u, v, 12, 3, 482) - .5);
    k *= 1 + .06 * (1 - Smooth(.002, .0045, fy * m)) - .09 * (1 - Smooth(.002, .0045, (1 - fy) * m)); // rounded edges
    if (Hash2(i, j, 483) < .16) { // a crack in the glaze, where dirt has settled
      const double turn = kPi * Hash2(i, j, 484), crack = std::abs((fx - .5) * std::cos(turn) + (fy - .5) * std::sin(turn) + .22 * (Fbm(u, v, 14, 5, 485) - .5)) / n;
      k *= 1 - .42 * Hair(crack, .00030) - .05 * (1 - Smooth(0, .0016, crack));
    }
    const Bit chip = Stones(u, v, 17, .16, .16, 498);
    if (chip.in > 0 && edge < .010) k *= 1 - .22 * chip.in * (1 - Smooth(.005, .010, edge));
    const double q = .62 + .24 * (Fbm(u, v, 16, 4, 486) - .5) + .2 * Grain(u, v, S, 487);
    const double t = k * (1 - grout) + q * grout;
    r = 242 * t; g = 241 * t; b = (236 - 14 * grout) * t;
    const double lean = (Hash2(i, j, 488) - .5) * (fx - .5) * .50 + (Hash2(i, j, 489) - .5) * (fy - .5) * .50, body = Smooth(.0010, .0046, edge);
    Lay(body * (1.3 + lean + .10 * (Fbm(u, v, 20, 2, 490) - .5)) + .20 * grout * Grain(u, v, S, 487), .10 + .06 * Hash2(i, j, 495) + .80 * grout);
  });
}

Image Cloth() {
  const int S = Px(512);
  return Make(S, S, false, [&](int px, int py, double& r, double& g, double& b) {
    const double u = static_cast<double>(px) / S, v = static_cast<double>(py) / S;
    const double weave = std::sin(2 * kPi * (u * 96 + v * 96)) * .5 + std::sin(2 * kPi * v * 192) * .5;
    double k = .84 * (1 + .10 * weave + .16 * (Streak(u, v, 190, 7, 491) - .5) + .16 * (Streak(v, u, 190, 7, 492) - .5) + .12 * (Fbm(u, v, 5, 4, 493) - .5) + .10 * Grain(u, v, S, 494));
    r = 236 * k; g = 232 * k; b = 226 * k;
    Lay(.22 * weave + .20 * (Streak(u, v, 190, 7, 491) - .5) + .20 * (Streak(v, u, 190, 7, 492) - .5), .93);
  });
}

namespace {

/** One of the inn's twelve pictures; x to the right and y down, 0 to 1. */
Rgb Painting(int which, double x, double y) {
  const uint32_t s = 520 + static_cast<uint32_t>(which) * 7;
  const double wx = x + .012 * (Fbm(x, y, 9, 3, s) - .5), wy = y + .012 * (Fbm(x, y, 9, 3, s + 1) - .5);
  Rgb c{90, 84, 70};
  switch (which) {
    case 0: { // the sprig, on dark ground
      c = Mix({40, 44, 38}, {74, 72, 54}, y);
      double on = 0, line = 0, flower = 0;
      Sprig(wx * .15, wy * .20, on, line, &flower);
      c = Mix(c, Mix({92, 116, 70}, {230, 224, 200}, flower), on * (1 - .5 * line));
      break;
    }
    case 1: { // hills and a moon
      c = Mix({44, 58, 78}, {150, 132, 110}, Smooth(0, .7, wy));
      c = Mix(c, {232, 222, 184}, In(std::hypot(wx - .70, wy - .24) - .07));
      for (int k = 0; k < 4; ++k) { const double top = .48 + .12 * k + .07 * std::sin(wx * (5 + k * 1.7) + k * 2.1) + .03 * std::sin(wx * 17 + k); c = Mix(c, Mix({96, 98, 92}, {26, 34, 28}, k / 3.0), In(top - wy, .004)); }
      break;
    }
    case 2: { // the sea, and nobody in the boat
      c = Mix({160, 158, 140}, {206, 184, 138}, Smooth(0, .52, wy));
      if (wy > .52) c = Mix({96, 112, 112}, {38, 56, 60}, Smooth(.52, 1, wy) + .35 * (Streak(wx, wy, 7, 60, s) - .5));
      c = Mix(c, {52, 38, 28}, In(std::max(std::hypot((wx - .42) / 1.7, wy - .60) - .075, .635 - wy)));
      break;
    }
    case 3: { // a corridor
      const double dx = wx - .5, dy = wy - .46, far = std::max(std::abs(dx) * 1.05, std::abs(dy)), z = .07 / std::max(.07, far);
      const bool side = std::abs(dx) * 1.05 > std::abs(dy);
      c = side ? Rgb{120, 62, 66} : dy > 0 ? Rgb{72, 86, 54} : Rgb{168, 150, 116};
      c = Mix(c, {30, 20, 16}, .82 * z * z + (side && std::fmod(1 / (far + .02), 1.3) < .42 && dy > -.7 * far ? .45 : 0));
      c = Mix(c, {236, 196, 120}, In(std::hypot(dx, dy) - .035, .02));
      break;
    }
    case 4: { // a hand bell on a cloth
      c = Mix({58, 40, 34}, {34, 24, 22}, y);
      c = Mix(c, {150, 132, 112}, In(.72 + .02 * std::sin(wx * 9) - wy));
      c = Mix(c, Mix({206, 160, 74}, {96, 62, 24}, Smooth(.35, .68, wx)), In(Bell(wx - .5, wy - .36, .40)));
      c = Mix(c, {48, 28, 20}, In(Segment(wx, wy, .5, .16, .5, .37) - .028));
      break;
    }
    case 5: { // a shut door with light under it
      c = Mix({62, 52, 56}, {38, 32, 34}, y);
      c = Mix(c, {58, 32, 20}, In(Rect(wx, wy, .33, .14, .67, .86)));
      for (int k = 0; k < 4; ++k) c = Mix(c, {38, 20, 13}, .8 * In(std::abs(Rect(wx, wy, k & 1 ? .53 : .38, k & 2 ? .54 : .20, k & 1 ? .62 : .47, k & 2 ? .80 : .46)) - .006, .003));
      c = Mix(c, {250, 216, 140}, In(Rect(wx, wy, .34, .855, .66, .872), .003));
      c = Mix(c, {200, 150, 84}, .7 * In(std::abs(wx - .5) - .2 - (wy - .87) * .8, .06) * (1 - Smooth(.87, 1, wy)) * (wy > .872));
      c = Mix(c, {212, 168, 84}, In(std::hypot(wx - .635, wy - .52) - .011, .003));
      break;
    }
    case 6: { // one chair
      c = Mix({148, 138, 112}, {126, 114, 90}, x);
      c = Mix(c, {96, 74, 52}, In(.70 - wy));
      const Rgb w{44, 26, 18};
      for (double q : {.40, .59}) c = Mix(c, w, In(Segment(wx, wy, q, .22, q, .84) - .012, .004));
      for (double q : {.45, .66}) c = Mix(c, w, In(Segment(wx, wy, q, .56, q, .90) - .012, .004));
      for (double q : {.27, .36, .45}) c = Mix(c, w, In(Segment(wx, wy, .40, q, .59, q) - .013, .004));
      c = Mix(c, {112, 40, 44}, In(Rect(wx, wy, .385, .55, .675, .60)));
      break;
    }
    case 7: { // three trees
      c = Mix({178, 176, 150}, {206, 192, 152}, y);
      c = Mix(c, {112, 116, 74}, In(.72 + .03 * std::sin(wx * 6) - wy));
      for (int k = 0; k < 3; ++k) {
        const double tx = .24 + .27 * k, up = .40 + .03 * k;
        c = Mix(c, {58, 44, 32}, In(Segment(wx, wy, tx, up, tx + .01, .80) - .011, .004));
        c = Mix(c, Mix({54, 74, 44}, {104, 122, 66}, Fbm(x, y, 22, 3, s + 2)), In(std::hypot((wx - tx) * 1.25, wy - up) - .135 - .05 * (Fbm(x, y, 14, 3, s + 3) - .5), .010));
      }
      break;
    }
    case 8: { // somebody, painted out
      c = Mix({70, 58, 46}, {30, 26, 24}, Smooth(.1, .7, std::hypot(wx - .5, wy - .45)));
      c = Mix(c, {26, 24, 28}, In(std::max(std::hypot((wx - .5) / 1.15, wy - 1.02) - .36, wy - 1.1)));
      c = Mix(c, {172, 140, 108}, In(std::hypot((wx - .5) * 1.28, wy - .42) - .165));
      c = Mix(c, {154, 126, 98}, .9 * In(std::hypot((wx - .5) * 1.28, wy - .42) - .14, .03) * (.6 + .4 * Streak(wy, wx, 40, 3, s + 2)));
      c = Mix(c, {34, 26, 22}, In(std::max(std::hypot((wx - .5) * 1.2, wy - .37) - .185, wy - .35 - .05 * std::sin(wx * 9))));
      break;
    }
    case 9: { // a house with one lit window
      c = Mix({40, 46, 60}, {96, 88, 84}, wy);
      c = Mix(c, {30, 34, 28}, In(.80 - wy));
      c = Mix(c, {66, 60, 58}, In(Rect(wx, wy, .26, .42, .74, .82)));
      c = Mix(c, {38, 30, 30}, In(std::max(std::abs(wx - .5) * .72 - (wy - .20), wy - .43)));
      for (int k = 0; k < 6; ++k) { const double a = .33 + .145 * (k % 3), b = .49 + .16 * (k / 3); c = Mix(c, k == 4 ? Rgb{250, 206, 112} : Rgb{28, 28, 34}, In(Rect(wx, wy, a, b, a + .06, b + .09), .003)); }
      break;
    }
    case 10: { // stairs that go down
      c = Mix({140, 116, 84}, {92, 74, 58}, y);
      for (int k = 0; k < 7; ++k) { const double a = .10 + .085 * k, b = .30 + .085 * k; c = Mix(c, Mix({150, 128, 96}, {22, 18, 18}, k / 6.0), In(Rect(wx, wy, a, b, .92 - .02 * k, 1.1), .003)); c = Mix(c, {38, 28, 22}, .7 * In(Rect(wx, wy, a, b, .92 - .02 * k, b + .012), .003)); }
      break;
    }
    default: { // the inn from above, as somebody remembers it
      c = {196, 184, 150};
      const double q = std::max(std::abs(wx - .5), std::abs(wy - .5));
      const double t = std::fmod(q, .085);
      c = Mix(c, {88, 40, 44}, q < .46 ? In(std::abs(t - .042) - .007, .003) * (std::abs(wx - .5 - .1 * std::sin(q * 40)) > .03 ? 1 : 0) : 0);
      c = Mix(c, {40, 60, 44}, In(std::hypot(wx - .5, wy - .5) - .02, .004));
    }
  }
  return c;
}

} // namespace

Image Pictures() {
  const int W = 1024, H = 768;
  return Make(W, H, false, [&](int px, int py, double& r, double& g, double& b) {
    const double u = static_cast<double>(px) / W * 4, v = static_cast<double>(py) / H * 3;
    const int i = static_cast<int>(u), j = static_cast<int>(v);
    const double x = u - i, y = v - j;
    const Rgb c = Painting(j * 4 + i, x, y);
    // canvas, the ridges of the brush, and brown varnish, thicker towards the frame
    const double edge = std::min(std::min(x, 1 - x), std::min(y, 1 - y));
    double k = 1 + .16 * (Streak(x, y, 14, 70, 501) - .5) + .12 * (Fbm(x, y, 34, 3, 502) - .5) + .05 * std::sin(2 * kPi * px / 4) * std::sin(2 * kPi * py / 4);
    k *= .80 + .20 * Smooth(0, .16, edge);
    r = c.r * k; g = c.g * k * .97; b = c.b * k * .88;
  });
}

// ------------------------------------------------------------------ sounds
Sound InnWaltz() {
  // sixteen bars in D minor, written for this game, off a worn disc
  struct Note { int bar; double beat; int note; double beats; };
  static const Note tune[] = {{0, 0, 69, 1}, {0, 1, 74, 2}, {1, 0, 77, 1}, {1, 1, 76, 1}, {1, 2, 74, 1}, {2, 0, 70, 2}, {2, 2, 74, 1}, {3, 0, 67, 3},
                              {4, 0, 73, 1}, {4, 1, 76, 2}, {5, 0, 79, 1}, {5, 1, 77, 1}, {5, 2, 76, 1}, {6, 0, 77, 2}, {6, 2, 74, 1}, {7, 0, 69, 3},
                              {8, 0, 74, 1}, {8, 1, 77, 2}, {9, 0, 81, 1}, {9, 1, 79, 1}, {9, 2, 77, 1}, {10, 0, 79, 2}, {10, 2, 82, 1}, {11, 0, 76, 3},
                              {12, 0, 74, 1}, {12, 1, 79, 1}, {12, 2, 77, 1}, {13, 0, 76, 1}, {13, 1, 73, 1}, {13, 2, 69, 1}, {14, 0, 74, 3}, {15, 1, 69, 1}, {15, 2, 73, 1}};
  static const int bass[16] = {38, 45, 43, 38, 45, 40, 38, 45, 46, 41, 43, 48, 43, 45, 38, 45};
  static const int chord[16][3] = {{62, 65, 69}, {62, 65, 69}, {62, 67, 70}, {62, 67, 70}, {61, 64, 67}, {61, 64, 67}, {62, 65, 69}, {62, 65, 69},
                                   {62, 65, 70}, {60, 65, 69}, {62, 67, 70}, {60, 64, 67}, {62, 67, 70}, {61, 64, 67}, {62, 65, 69}, {61, 64, 67}};
  Sound s;
  s.rate = 24000;
  const double beat = .62;
  const size_t n = static_cast<size_t>(std::lround(48 * beat * s.rate));
  std::vector<double> v(n, 0.0);
  for (const Note& q : tune) { Pluck(v, s.rate, (q.bar * 3 + q.beat) * beat + .012, Hz(q.note), .34, .5 + .28 * q.beats); Pluck(v, s.rate, (q.bar * 3 + q.beat) * beat + .021, Hz(q.note + 12) * 1.003, .07, .3); }
  for (int k = 0; k < 16; ++k) {
    Pluck(v, s.rate, k * 3 * beat, Hz(bass[k]), .30, .8);
    for (int q = 1; q < 3; ++q) for (int c = 0; c < 3; ++c) Pluck(v, s.rate, (k * 3 + q) * beat + .006 * c, Hz(chord[k][c]), .085, .28);
  }
  // the horn lets through what lies between 350 and 2600 Hz; the disc wavers once a turn (78 a minute, made to fit the loop) and crackles
  std::vector<double> o(n);
  const int turns = static_cast<int>(std::lround(static_cast<double>(n) / s.rate * 1.3));
  double low = 0, lo2 = 0, hi = 0, hi2 = 0;
  uint32_t st = 1906;
  for (int pass = 0; pass < 2; ++pass) // the first time round only fills the filters
    for (size_t i = 0; i < n; ++i) {
      const double a = 2 * kPi * turns * static_cast<double>(i) / n, at = static_cast<double>(i) + 14 * std::sin(a) + n, f = at - std::floor(at);
      const size_t k = static_cast<size_t>(at) % n;
      double x = v[k] * (1 - f) + v[(k + 1) % n] * f;
      low += .088 * (x - low); lo2 += .088 * (low - lo2);
      x -= .75 * lo2;
      hi += .42 * (x - hi); hi2 += .42 * (hi - hi2);
      st = st * 1664525u + 1013904223u;
      const double w = (st >> 8) / 16777216.0 - .5;
      o[i] = hi2 + .010 * w * (1 + .5 * std::sin(a)) + (std::abs(w) > .4997 ? w * .30 : 0);
      if (i + 1 == n) st = 1906;
    }
  s = Shut(o, s.rate, .62);
  s.loop = true;
  return s;
}

Sound InnLoop() {
  // a house at night: air in the corridors, and now and then the building settling
  Sound s;
  s.loop = true;
  const int n = s.rate * 8, fade = s.rate;
  uint32_t st = 303;
  double a = 0, b = 0, c = 0;
  std::vector<double> raw(static_cast<size_t>(n + fade));
  for (double& x : raw) {
    st = st * 1664525u + 1013904223u;
    const double w = (st >> 8) / 16777216.0 - .5;
    a += .008 * (w - a); b += .008 * (a - b); c += .03 * (w - c);
    x = 15 * b + .22 * c;
  }
  std::vector<double> v(static_cast<size_t>(n));
  double sum = 0;
  for (int i = 0; i < n; ++i) {
    double q = raw[static_cast<size_t>(i)];
    if (i < fade) { const double t = static_cast<double>(i) / fade; q = q * std::sqrt(t) + raw[static_cast<size_t>(n + i)] * std::sqrt(1 - t); }
    const double t = static_cast<double>(i) / s.rate;
    v[static_cast<size_t>(i)] = q * (1 + .30 * std::sin(2 * kPi * .125 * t) + .15 * std::sin(2 * kPi * .375 * t + 1)) + .035 * std::sin(2 * kPi * 120 * t) + .018 * std::sin(2 * kPi * 240 * t + .4);
    sum += v[static_cast<size_t>(i)];
  }
  for (double& x : v) x -= sum / n;
  s = Shut(v, s.rate, .55);
  s.loop = true;
  return s;
}

Sound InnTidy() {
  // something small put back where it belongs
  const int rate = Sound().rate;
  std::vector<double> v(static_cast<size_t>(rate * 9 / 10), 0.0);
  Knock(v, rate, 0, .32, 1240, .020, .5, 91);
  Knock(v, rate, .085, .55, 1730, .034, .3, 92);
  return InHall(v, rate, .7, .46);
}

Sound InnSwitch() {
  // a little chain drawn down, and let go
  const int rate = Sound().rate;
  std::vector<double> v(static_cast<size_t>(rate * 7 / 10), 0.0);
  for (int k = 0; k < 4; ++k) Knock(v, rate, .012 * k, .10, 3100 + 170 * k, .006, 0, 93 + static_cast<uint32_t>(k));
  Knock(v, rate, .062, .55, 2150, .010, .5, 97);
  Knock(v, rate, .205, .34, 2480, .012, .3, 98);
  return InHall(v, rate, .4, .48);
}

Sound InnLever() {
  // brass and wood: the lever goes over, a wire runs off through the walls, and far away a bolt moves
  const int rate = Sound().rate;
  std::vector<double> v(static_cast<size_t>(rate * 26 / 10), 0.0);
  Knock(v, rate, 0, .5, 640, .030, .8, 101);
  Knock(v, rate, .16, 1.0, 410, .055, 1.7, 102);
  uint32_t st = 5150;
  double lp = 0;
  for (size_t i = static_cast<size_t>(.22 * rate); i < static_cast<size_t>(1.25 * rate); ++i) {
    const double t = static_cast<double>(i) / rate - .22;
    st = st * 1664525u + 1013904223u;
    lp += .20 * ((st >> 8) / 16777216.0 - .5 - lp);
    v[i] += .55 * lp * std::exp(-t * 2.4) * (.5 + .5 * std::sin(2 * kPi * (26 - 7 * t) * t));
  }
  Knock(v, rate, 1.42, .30, 172, .10, 1.6, 103);
  return InHall(v, rate, .8, .44);
}

Sound InnBolt() {
  // the bolt of the dark door, one way or the other
  const int rate = Sound().rate;
  std::vector<double> v(static_cast<size_t>(rate * 18 / 10), 0.0);
  uint32_t st = 777001;
  double a = 0, b = 0;
  for (size_t i = 0; i < static_cast<size_t>(.36 * rate); ++i) {
    const double t = static_cast<double>(i) / rate, f = 2 * kPi * 900 / rate;
    st = st * 1664525u + 1013904223u;
    const double w = (st >> 8) / 16777216.0 - .5;
    a += f * (w - a * .5 - b); b += f * a;
    v[i] += .42 * a * std::min(1.0, t / .012) * std::cos(kPi / 2 * t / .36) * (.6 + .4 * std::sin(2 * kPi * 34 * t));
  }
  Knock(v, rate, .36, .62, 236, .070, 1.3, 111);
  Knock(v, rate, .43, .3, 198, .080, 1.0, 112);
  return InHall(v, rate, .9, .46);
}

} // namespace yrart
