// What is printed on things: the wrappers of what machines sell, the fronts of the machines themselves, and what hangs in a
// ticket booth. Flat colour only; their shapes, their gloss and the light on them are the mesher's and the material's.
// Where each of them lies in the sheet is said once more in Meshing/Public/Mesh/YRRegionMesh.h (PrintedAt); a test holds the two together.
#include "YRAssetGenSheet.h"

namespace yrart {
using namespace parts;

namespace {
Rgb Times(Rgb c, double k) { return {c.r * k, c.g * k, c.b * k}; }

/** Letters about (x, y): `high` tall, no wider than `most`; `wide`: how much wider a unit across is than one down (a cell that
    is drawn out later); `lean`; `turned`: reading upwards. */
void Name(Cell& c, const char* text, double x, double y, double high, double most, Rgb ink, double bold = .75, double wide = 1, double lean = 0, bool turned = false) {
  const Lettering t(text);
  double unit = high / 8, across = unit * wide;
  if (t.wide * across > most) { across = most / t.wide; unit = std::max(across / wide, unit * .55); }
  const double hx = (turned ? 4.6 * unit : t.wide * across / 2 + 5 * across), hy = (turned ? t.wide * across / 2 + 5 * across : 4.6 * unit);
  c.Fill(x - hx, y - hy, x + hx, y + hy, [&](double px, double py) {
    const double a = turned ? y - py : px - x, b = turned ? px - x : py - y;
    return (t.To({(a + lean * b) / across + t.wide / 2, b / unit + 4}) - bold) * std::min(unit, across);
  }, Cell::Flat(ink));
}

/** So small that one only sees that it is writing. */
void Fine(Cell& c, double x0, double y0, double x1, int rows, double step, Rgb ink, uint32_t seed) {
  for (int j = 0; j < rows; ++j) {
    double x = x0;
    const double end = x1 - (x1 - x0) * .4 * (j + 1 == rows);
    for (int k = 0; x < end; ++k) {
      const double w = step * (.5 + 1.9 * Hash2(k, j, seed));
      c.Box(x, y0 + j * step, std::min(end, x + w), y0 + (j + .46) * step, Cell::Flat(ink));
      x += w + step * .38;
    }
  }
}

/** The bars a till reads. */
void Bars(Cell& c, double x0, double y0, double x1, double y1, uint32_t seed) {
  c.Box(x0, y0, x1, y1, Cell::Flat({236, 234, 228}));
  const double in = (x1 - x0) * .08, one = (x1 - x0 - 2 * in) / 42;
  for (int k = 0; k < 42; ++k) if (k < 2 || k > 39 || Hash2(k, 0, seed) < .52) c.Box(x0 + in + k * one, y0 + in, x0 + in + (k + 1) * one, y1 - in, Cell::Flat({26, 24, 24}));
}

/** A slice of something round: rind, and its flesh in segments. */
void Slice(Cell& c, double x, double y, double r, Rgb rind, Rgb flesh, double wide = 1) {
  c.Oval(x, y, r * wide, r, Cell::Flat(rind));
  c.Oval(x, y, r * wide * .88, r * .88, Cell::Flat(Mix(flesh, {250, 246, 226}, .72)));
  c.Fill(x - r * wide, y - r, x + r * wide, y + r, [=](double px, double py) {
    const double u = (px - x) / wide, v = py - y, l = std::hypot(u, v), a = std::atan2(v, u) * 8 / (2 * kPi), f = std::abs(a - std::floor(a) - .5);
    return std::max(std::max(l - r * .82, r * .10 - l), (f - .5) * l * .78 + r * .045);
  }, [=](double px, double py, double) { const double k = .92 + .16 * Hash2(static_cast<int>(px * 400), static_cast<int>(py * 130), 71); return Times(flesh, k); });
}

/** A heap of crisps, or of whatever else is that flat and golden. */
void Heap(Cell& c, double x, double y, double wide, double high, Rgb t, int n, uint32_t seed) {
  for (int k = 0; k < n; ++k) {
    const double a = 2 * kPi * Hash2(k, 1, seed), l = std::sqrt(Hash2(k, 2, seed)) * (1 - .5 * k / n), px = x + wide * l * std::cos(a), py = y + high * l * std::sin(a) - high * .35 * k / n;
    const double r = wide * (.24 + .12 * Hash2(k, 3, seed)), flat = .55 + .35 * Hash2(k, 4, seed), turn = 3 * Hash2(k, 5, seed), light = .74 + .34 * Hash2(k, 6, seed);
    const auto Off = [=](double qx, double qy) { const double u = (qx - px) * std::cos(turn) + (qy - py) * std::sin(turn), v = ((qy - py) * std::cos(turn) - (qx - px) * std::sin(turn)) / flat; return std::hypot(u, v) + .07 * r * std::sin(5 * std::atan2(v, u) + k) - r; };
    c.Fill(px - r * 1.1, py - r * 1.1, px + r * 1.1, py + r * 1.1, [=](double qx, double qy) { return Off(qx - .010, qy - .014); }, Cell::Flat(Times(t, .34)), .012, .6);
    c.Fill(px - r * 1.1, py - r * 1.1, px + r * 1.1, py + r * 1.1, Off, [=](double qx, double qy, double in) {
      const double u = (qx - px) * std::cos(turn) + (qy - py) * std::sin(turn), bow = .86 + .30 * std::cos(u / r * 1.9 + .7);
      const double brown = Smooth(.030, 0, in) * .30 + .22 * Smooth(.64, .74, Fbm(std::fabs(qx), std::fabs(qy), 34, 3, seed + 3)), speck = Hash2(static_cast<int>(qx * 330), static_cast<int>(qy * 330), seed) > .985 ? .6 : 1;
      return Times(Mix(t, {150, 86, 34}, brown), light * bow * speck);
    });
  }
}

/** A curtain's folds. */
Cell::Skin Bright(Rgb a, Rgb b) { return [a, b](double, double y, double) { return Mix(a, b, std::min(1.0, std::max(0.0, y))); }; }

struct Brand { const char* name; Rgb ground, second, ink; int motif; };

/** Printed all round a can or a bottle: its face in the middle, what one must be told at the back. 207 mm round, 103 high. */
void Wrap(Cell& c, const Brand& b, bool can, uint32_t seed) {
  c.Box(-.1, -.1, 1.1, .6, [=](double, double y, double) { return Mix(b.ground, Times(b.ground, .74), Smooth(.05, .5, y)); });
  const double mid = can ? .23 : .25;
  switch (b.motif) {
    case 0: // a wave round it
      for (int k = 0; k < 3; ++k) c.Fill(-.1, 0, 1.1, .5, [=](double x, double y) { return std::abs(y - .33 - .050 * k - .045 * std::sin(x * 2 * kPi + .5 + .55 * k)) - .016 + .004 * k; }, Cell::Flat(k == 1 ? Rgb{240, 234, 218} : b.second));
      break;
    case 1: // a sun behind the name
      c.Oval(.5, mid, .19, .19, Cell::Flat(b.second)); c.Oval(.5, mid, .165, .165, Cell::Flat(Mix(b.second, b.ground, .35)));
      break;
    case 2: // cut fruit
      Slice(c, .60, .37, .085, b.second, Mix(b.second, {250, 226, 130}, .35)); Slice(c, .40, .40, .065, b.second, Mix(b.second, {250, 226, 130}, .35));
      for (int k = 0; k < 2; ++k) c.Fill(.60, .22, .78, .36, [=](double x, double y) { const double u = (x - .625 - .02 * k) / .10, v = (y - .30 + .045 * k + .05 * u) / .030; return u < 0 || u > 1 ? .01 : (std::abs(v) - std::sin(kPi * u)) * .030; }, Cell::Flat(k ? Rgb{96, 140, 66} : Rgb{66, 110, 54}));
      break;
    case 3: // hills, and air over them
      c.Fill(-.1, .1, 1.1, .6, [](double x, double y) { return .30 - .10 * std::pow(std::abs(std::sin(x * kPi * 3)), .8) - .05 * std::sin(x * 2 * kPi) - y; }, [=](double, double y, double) { return Mix(b.second, Times(b.second, .6), Smooth(.2, .5, y)); });
      c.Fill(-.1, .1, 1.1, .6, [](double x, double y) { return .39 - .06 * std::sin(x * 2 * kPi * 2 + 1) - y; }, Cell::Flat(Times(b.second, .66)));
      break;
    case 4: // slanting bands
      c.Fill(-.1, 0, 1.1, .6, [](double x, double y) { const double q = x * 12 + y * 7, f = q - std::floor(q); return (std::abs(f - .5) - .22) * .07; }, Cell::Flat(Mix(b.ground, b.second, .55)));
      c.Box(.26, mid - .095, .74, mid + .095, Cell::Flat(b.second), .02);
      break;
    default: // bubbles
      for (int k = 0; k < 60; ++k) { const double r = .006 + .020 * std::pow(Hash2(k, 3, seed), 2), x = Hash2(k, 1, seed), y = .5 * std::pow(Hash2(k, 2, seed), .6); c.Fill(x - r, y - r, x + r, y + r, [=](double px, double py) { return std::abs(std::hypot(px - x, py - y) - r * .84) - r * .16; }, Cell::Flat(Mix(b.ground, b.second, .8))); }
      break;
  }
  const bool upright = std::char_traits<char>::length(b.name) > 6 && can;
  if (upright) Name(c, b.name, .5, .25, .105, .34, b.ink, .92, 1, 0, true);
  else { Name(c, b.name, .504, mid + .004, .135, .36, Times(b.ground, .35), 1.05, 1, .16); Name(c, b.name, .5, mid, .135, .36, b.ink, 1.0, 1, .16); }
  Fine(c, .43, .445, .57, 1, .014, Mix(b.ink, b.ground, .25), seed + 5);
  // the back
  const Rgb quiet = Mix(b.ink, b.ground, .2);
  c.Box(.03, .08, .14, .36, Cell::Flat(Mix(b.ground, b.ink, .10)), .004);
  Fine(c, .040, .095, .13, 14, .0185, quiet, seed + 7);
  Bars(c, .855, .22, .965, .38, seed + 9);
  Fine(c, .855, .09, .965, 6, .018, quiet, seed + 8);
  c.Box(-.1, -.1, 1.1, .012, Cell::Flat({196, 194, 188})); c.Box(-.1, .488, 1.1, .6, Cell::Flat({196, 194, 188}));
}

/** The welded ends of a wrapper: fine ribs. */
void Welds(Cell& c, bool across, double deep, double tall, Rgb t) {
  for (int e = 0; e < 2; ++e) {
    const double a = e ? (across ? 1 : tall) - deep : 0;
    const Cell::Skin ribs = [=](double x, double y, double) { return Times(t, .72 + .36 * (.5 + .5 * std::sin((across ? y / tall : x) * 2 * kPi * 34))); };
    if (across) c.Box(a - (e ? 0 : .1), -.1, a + deep + (e ? .1 : 0), tall + .1, ribs); else c.Box(-.1, a - (e ? 0 : .1), 1.1, a + deep + (e ? .1 : 0), ribs);
  }
}

/** The front of a bag, 130 mm wide and 180 high in a square cell. */
void Bag(Cell& c, const Brand& b, uint32_t seed) {
  constexpr double kUp = 130.0 / 180; // how much shorter a unit must be drawn down the cell
  c.Box(-.1, -.1, 1.1, 1.1, [=](double x, double y, double) { return Mix(Mix(b.ground, {255, 255, 250}, .10), Times(b.ground, .70), Smooth(.15, 1, y + .15 * std::sin(x * 3))); });
  if (b.motif % 3 == 0) c.Fill(0, 0, 1, 1, [](double x, double y) { const double a = std::atan2((y - .62) / kUp, x - .5) * 9 / kPi, f = a - std::floor(a); return (std::abs(f - .5) - .25) * .1; }, Cell::Flat(Mix(b.ground, b.second, .32)));
  else if (b.motif % 3 == 1) c.Fill(-.1, .30, 1.1, 1.1, [](double x, double y) { return .56 - .10 * std::sin(x * 3.6 + .6) - y; }, Cell::Flat(b.second));
  else { c.Oval(.5, .66, .46, .46 * kUp, Cell::Flat(b.second)); c.Oval(.5, .66, .42, .42 * kUp, Cell::Flat(Mix(b.second, {255, 250, 230}, .35))); }
  if (b.motif < 3) Heap(c, .5, .73, .30, .17, {226, 172, 74}, 15, seed);
  else if (b.motif < 5) { // rings, or nuts
    for (int k = 0; k < 12; ++k) { const double x = .22 + .56 * Hash2(k, 1, seed), y = .62 + .24 * Hash2(k, 2, seed), r = b.motif == 3 ? .085 : .050; const Rgb t = b.motif == 3 ? Rgb{216, 150, 62} : Rgb{178, 116, 60};
      c.Fill(x - r * 1.3, y - r * 1.3, x + r * 1.3, y + r * 1.3, [=](double px, double py) { const double l = std::hypot(px - x, (py - y) / kUp); return b.motif == 3 ? std::abs(l - r * .72) - r * .28 : l + .35 * r * std::cos(2 * std::atan2(py - y, px - x) + k) - r; },
             [=](double px, double py, double in) { return Times(t, .62 + .5 * Smooth(0, .022, in) - .8 * (py - y) - .5 * (px - x)); }); }
  } else for (int k = 0; k < 22; ++k) { const double x = .20 + .60 * Hash2(k, 1, seed), y = .60 + .27 * Hash2(k, 2, seed); for (int o = 0; o < 4; ++o) { const double q = o * 1.7 + k, px = x + .030 * std::cos(q), py = y + .022 * std::sin(q); c.Oval(px, py, .034, .025, [=](double ax, double ay, double) { const double l = .78 + .26 * Smooth(.03, -.02, ay - py) - 1.6 * (ax - px); return Rgb{250 * l, 232 * l, 184 * l}; }); } } // popcorn
  Name(c, b.name, .508, .30, .175 * kUp, .80, Times(b.ground, .30), 1.35, 1 / kUp, .14); Name(c, b.name, .5, .29, .175 * kUp, .80, b.ink, 1.1, 1 / kUp, .14);
  Fine(c, .30, .415, .70, 1, .022, b.ink, seed + 3);
  c.Box(.38, .115, .62, .180, Cell::Flat(b.second), .012); Fine(c, .41, .134, .59, 1, .030, b.ink, seed + 4);
  c.Oval(.83, .885, .085, .085 * kUp, Cell::Flat({238, 232, 214})); Name(c, "40 G", .83, .885, .050 * kUp, .12, {40, 36, 34}, .8, 1 / kUp);
  Welds(c, false, .055, 1, Mix(b.ground, {214, 214, 210}, .45));
}

/** The front of a bar, 150 mm long and 42 high. */
void BarFront(Cell& c, const Brand& b, uint32_t seed) {
  c.Box(-.1, -.1, 1.1, .4, Bright(Mix(b.ground, {255, 255, 250}, .06), Times(b.ground, .5)));
  if (b.motif == 0) c.Fill(-.1, 0, 1.1, .3, [](double x, double y) { return std::abs(y - .20 - .03 * std::sin(x * 6)) - .020; }, Cell::Flat(b.second));
  else if (b.motif == 1) { c.Box(-.1, 0, 1.1, .036, Cell::Flat(b.second)); c.Box(-.1, .214, 1.1, .3, Cell::Flat(b.second)); }
  else if (b.motif == 2) c.Fill(.6, -.1, 1.1, .4, [](double x, double y) { return .70 + .22 * (y - .125) - x; }, Cell::Flat(b.second));
  else c.Fill(0, -.1, .4, .4, [](double x, double y) { return std::hypot(x - .16, (y - .125)) - .15; }, Cell::Flat(b.second));
  for (int k = 0; k < 3; ++k) { const double x = .74 + .062 * k, y = .125 + .012 * (k % 2); c.Box(x, y - .055, x + .054, y + .055, [=](double px, double py, double in) { const double l = (in < .008 ? 1.35 : 1) * (.86 + 2.2 * std::max(0.0, x + .027 - px) + .8 * (y - py)); return Rgb{84 * l, 50 * l, 32 * l}; }, .008); }
  Name(c, b.name, .418, .130, .130, .52, Times(b.ground, .28), 1.35, 1, .10); Name(c, b.name, .412, .124, .130, .52, b.ink, 1.1, 1, .10);
  Fine(c, .20, .222, .60, 1, .012, b.ink, seed);
  Welds(c, true, .045, .25, Mix(b.ground, {214, 214, 210}, .5));
}

/** The front of a box, 65 mm wide and 130 high. */
void Carton(Cell& c, const Brand& b, uint32_t seed) {
  c.Box(-.1, -.1, 1.1, 2.1, Cell::Flat(b.ground));
  c.Box(-.1, 1.02, 1.1, 2.1, Cell::Flat(b.second));
  c.Box(-.1, 1.00, 1.1, 1.035, Cell::Flat(Mix(b.second, {255, 250, 236}, .6)));
  if (b.motif == 0) for (int k = 0; k < 5; ++k) { const double x = .30 + .10 * k, y = 1.42 + .05 * std::sin(k * 2.2); c.Oval(x, y, .23, .23, [=](double px, double py, double in) { const double d = std::hypot(std::fmod(px * 14 + 20, 1.0) - .5, std::fmod(py * 14 + 20, 1.0) - .5) < .16 && in > .03 ? .6 : 1, l = (.84 + .3 * Smooth(0, .03, in) - .35 * (px - x)) * d; return Rgb{206 * l, 154 * l, 88 * l}; }); }
  else if (b.motif == 1) for (int j = 0; j < 3; ++j) c.Box(.20 + .05 * j, 1.22 + .16 * j, .80 - .03 * j, 1.36 + .16 * j, [=](double px, double py, double in) { const double g = (std::fmod(px * 16 + 20, 1.0) < .16 || std::fmod(py * 16 + 20, 1.0) < .16) ? .74 : 1, l = g * (.8 + .3 * Smooth(0, .02, in)); return Rgb{224 * l, 174 * l, 104 * l}; }, .02);
  else { c.Box(.36, 1.16, .64, 1.74, [](double px, double, double) { const double l = 1.04 - .5 * (px - .36); return Rgb{240 * l, 240 * l, 236 * l}; }, .03); c.Box(.36, 1.34, .64, 1.60, Cell::Flat(b.ground)); c.Box(.42, 1.10, .58, 1.18, Cell::Flat(b.ground), .02); }
  Name(c, b.name, .5, .50, .20, .84, b.ink, 1.05);
  Fine(c, .24, .70, .76, 2, .045, Mix(b.ink, b.ground, .2), seed);
  c.Oval(.5, .20, .10, .10, Cell::Flat(b.second)); c.Oval(.5, .20, .07, .07, Cell::Flat(b.ground));
  Fine(c, .12, 1.86, .60, 2, .036, Times(b.second, .45), seed + 1);
}
} // namespace

Image Displays() {
  Sheet s(2048, 1024, {128, 126, 120});
  const Rgb cream{244, 236, 214};
  { // sixteen wrappers round cans and bottles
    static const Brand all[16] = {
        {"COLA", {162, 26, 26}, {240, 232, 214}, {250, 244, 230}, 0}, {"LEMON", {238, 206, 62}, {250, 238, 130}, {52, 92, 46}, 2}, {"GRAPE", {88, 44, 110}, {186, 128, 200}, {250, 240, 250}, 1}, {"ORANGE", {232, 116, 30}, {250, 164, 48}, {255, 250, 236}, 2},
        {"SODA WATER", {206, 222, 230}, {70, 128, 176}, {28, 74, 130}, 5}, {"GINGER", {186, 142, 62}, {232, 202, 126}, {58, 34, 20}, 4}, {"COLD COFFEE", {62, 40, 30}, {198, 156, 106}, {244, 228, 200}, 0}, {"ICED TEA", {54, 98, 62}, {226, 176, 74}, {250, 244, 222}, 1},
        {"WATER", {214, 232, 242}, {92, 146, 186}, {26, 66, 122}, 3}, {"APPLE", {150, 186, 64}, {214, 226, 120}, {250, 250, 232}, 1}, {"PEACH", {246, 176, 136}, {250, 214, 176}, {150, 52, 44}, 1}, {"COLA", {34, 28, 28}, {186, 40, 34}, {250, 244, 230}, 0},
        {"CHERRY", {146, 22, 46}, {238, 150, 160}, {255, 244, 240}, 5}, {"MILK TEA", {214, 186, 146}, {250, 240, 220}, {90, 52, 34}, 4}, {"TONIC", {226, 230, 226}, {226, 196, 62}, {34, 60, 70}, 4}, {"BARLEY", {206, 160, 84}, {122, 78, 36}, {60, 34, 18}, 3}};
    for (int k = 0; k < 16; ++k) { Cell c(s, k % 4, k / 4, 8, 8); Wrap(c, all[k], k < 8, 8200 + 31u * static_cast<uint32_t>(k)); }
  }
  { // eight bags
    static const Brand all[8] = {{"SALTED", {198, 40, 36}, {244, 204, 74}, {255, 250, 236}, 0}, {"ONION", {74, 122, 62}, {214, 226, 150}, {255, 250, 232}, 1}, {"PAPRIKA", {222, 104, 30}, {250, 196, 84}, {255, 250, 236}, 2}, {"RINGS", {240, 190, 50}, {216, 84, 40}, {126, 30, 26}, 3},
                                 {"PEANUTS", {44, 82, 130}, {226, 190, 96}, {250, 246, 226}, 4}, {"POPCORN", {190, 38, 62}, {250, 238, 214}, {255, 250, 240}, 5}, {"PLAIN", {226, 220, 204}, {150, 176, 186}, {60, 74, 92}, 1}, {"VINEGAR", {58, 134, 142}, {206, 230, 220}, {255, 252, 240}, 2}};
    for (int k = 0; k < 8; ++k) { Cell c(s, 4 + k % 4, k / 4, 8, 4); Bag(c, all[k], 8800 + 37u * static_cast<uint32_t>(k)); }
  }
  { // sixteen bars
    static const Brand all[16] = {{"HAZEL", {112, 62, 30}, {236, 186, 74}, {252, 240, 210}, 0}, {"MINT", {42, 122, 96}, {214, 238, 220}, {246, 252, 240}, 1}, {"DOUBLE", {170, 28, 34}, {232, 180, 60}, {255, 246, 226}, 2}, {"CARAMEL", {222, 148, 42}, {110, 58, 26}, {255, 248, 226}, 3},
                                  {"CRISP", {46, 74, 148}, {206, 40, 46}, {255, 252, 240}, 0}, {"COCOA", {64, 36, 28}, {196, 144, 78}, {240, 214, 162}, 1}, {"OAT", {218, 190, 132}, {150, 98, 48}, {84, 48, 26}, 2}, {"MALT", {226, 62, 40}, {250, 236, 206}, {255, 250, 236}, 3},
                                  {"COCONUT", {226, 236, 240}, {54, 120, 176}, {34, 82, 142}, 2}, {"RAISIN", {104, 48, 104}, {226, 176, 206}, {250, 238, 246}, 0}, {"NOUGAT", {242, 230, 206}, {194, 66, 72}, {150, 34, 44}, 1}, {"ALMOND", {146, 96, 52}, {240, 214, 160}, {255, 246, 224}, 3},
                                  {"WAFER", {244, 200, 62}, {204, 48, 36}, {166, 30, 28}, 1}, {"TOFFEE", {130, 74, 26}, {248, 206, 96}, {255, 238, 190}, 2}, {"CHERRY", {138, 20, 50}, {246, 178, 184}, {255, 240, 240}, 0}, {"SEEDS", {90, 124, 62}, {232, 224, 168}, {250, 248, 226}, 3}};
    for (int k = 0; k < 16; ++k) { Cell c(s, k % 2, 8 + k / 2, 8, 16); BarFront(c, all[k], 9300 + 41u * static_cast<uint32_t>(k)); }
  }
  { // eight boxes
    static const Brand all[8] = {{"BISCUITS", {38, 78, 122}, {232, 206, 150}, {250, 244, 224}, 0}, {"CRACKERS", {190, 44, 38}, {240, 214, 150}, {255, 248, 230}, 1}, {"WAFERS", {236, 214, 170}, {176, 96, 62}, {120, 50, 30}, 1}, {"MILK", {238, 240, 238}, {66, 122, 178}, {40, 84, 146}, 2},
                                 {"JUICE", {240, 164, 40}, {96, 146, 64}, {255, 252, 236}, 2}, {"GINGER SNAPS", {116, 62, 34}, {222, 164, 88}, {250, 226, 176}, 0}, {"OAT CAKES", {82, 108, 72}, {226, 214, 166}, {248, 244, 218}, 0}, {"CHOCOLATE MILK", {92, 56, 38}, {214, 170, 126}, {250, 236, 210}, 2}};
    for (int k = 0; k < 8; ++k) { Cell c(s, 4 + k % 4, 2 + k / 4, 16, 4); Carton(c, all[k], 9900 + 43u * static_cast<uint32_t>(k)); }
  }
  // what a machine wears: two signs over its glass
  for (int k = 0; k < 2; ++k) {
    Cell c(s, 2, 4 + k, 4, 8);
    const Rgb a = k ? Rgb{236, 226, 204} : Rgb{30, 78, 142}, b = k ? Rgb{198, 58, 40} : Rgb{112, 186, 222};
    c.Box(-.1, -.1, 1.1, .4, [=](double x, double, double) { return Mix(a, Mix(a, b, .35), x); });
    for (int j = 0; j < 3; ++j) c.Fill(-.1, 0, 1.1, .3, [=](double x, double y) { return std::abs(y - .185 - .022 * j - .030 * std::sin(x * 5 + 1.2 + .3 * j)) - .0075; }, Cell::Flat(Mix(a, b, .5 + .2 * j)));
    Name(c, k ? "SNACKS" : "COLD DRINKS", .5, .118, .120, .84, k ? b : cream, 1.05, 1, .14);
  }
  { // sixteen keys
    static const char* const on[16] = {"A", "B", "C", "D", "E", "F", "1", "2", "3", "4", "5", "6", "7", "8", "9", "0"};
    for (int k = 0; k < 16; ++k) { Cell c(s, 32 + k % 4, 24 + k / 4, 64, 32); c.Box(-.1, -.1, 1.1, 1.1, [=](double, double y, double) { const double l = 1.04 - .12 * y; return k < 6 ? Rgb{206 * l, 200 * l, 186 * l} : Rgb{188 * l, 190 * l, 190 * l}; }); Name(c, on[k], .5, .5, .50, .6, {34, 34, 36}, .72); }
  }
  // what its little window says
  for (int k = 0; k < 2; ++k) { Cell c(s, 8, 14 + k, 16, 16); c.Box(-.1, -.1, 1.1, .6, Cell::Flat({10, 26, 22})); Name(c, k ? "ONE MOMENT" : "PLEASE CHOOSE", .5, .25, .15, .88, {122, 246, 206}, .62); }
  // thirty-two little cards: which key, and how much
  for (int k = 0; k < 32; ++k) {
    Cell c(s, 18 + k % 4, 24 + k / 4, 32, 32);
    c.Box(-.1, -.1, 1.1, .6, Cell::Flat({238, 234, 220}));
    const char key[3] = {static_cast<char>('A' + k / 8), static_cast<char>('1' + k % 8), 0}, price[4] = {static_cast<char>('1' + (k * 7 / 5) % 2), '.', static_cast<char>("0258"[k % 4]), 0};
    c.Box(-.1, -.1, .40, .6, Cell::Flat({178, 38, 34}));
    Name(c, key, .20, .25, .25, .30, {250, 246, 234}, .95); Name(c, price, .69, .25, .25, .42, {40, 36, 36}, .95);
  }
  { // a word to whoever it swallowed the money of
    Cell c(s, 11, 6, 16, 8);
    c.Box(-.1, -.1, 1.1, 1.1, Cell::Flat({240, 232, 206})); c.Box(-.1, -.1, 1.1, .22, Cell::Flat({196, 60, 44}));
    Name(c, "NOT WORKING", .5, .115, .10, .86, {250, 244, 230}, .8);
    Fine(c, .10, .32, .90, 4, .062, {64, 58, 54}, 9991); Name(c, "TELL SOMEBODY", .5, .68, .09, .82, {52, 46, 44}, .7); Fine(c, .10, .82, .62, 2, .055, {98, 90, 84}, 9992);
  }
  { Cell c(s, 11, 7, 16, 8); c.Box(-.1, -.1, 1.1, 1.1, Cell::Flat({250, 250, 250})); } // nothing: for what is all of one colour
  { // its lower front: a wave, and air going up in it. It hangs there three times as high as it is drawn
    Cell c(s, 3, 5, 4, 8);
    c.Box(-.1, -.1, 1.1, .35, [](double, double y, double) { const double t = std::min(1.0, std::max(0.0, y * 4)); return Mix({40, 96, 160}, {8, 26, 64}, t); });
    for (int k = 0; k < 4; ++k) c.Fill(-.1, 0, 1.1, .3, [=](double x, double y) { return .080 + .042 * k - .0275 * std::sin(x * (4.6 - .5 * k) + 1.1 * k + .4) - .015 * std::sin(x * 11 + k) - y; }, Cell::Flat(Mix({66, 140, 206}, {10, 34, 84}, (k + 1) / 4.0)));
    for (int k = 0; k < 150; ++k) {
      const double r = .003 + .016 * std::pow(Hash2(k, 3, 8111), 3), x = Hash2(k, 1, 8111), y = .03 + .215 * Hash2(k, 2, 8111), high = r / 3;
      c.Oval(x, y, r, high, [=](double px, double py, double) { const double d = std::hypot((px - x) / r + .3, (py - y) / high + .35); return Mix({226, 242, 252}, {96, 164, 214}, std::min(1.0, d * .8)); });
    }
  }
  { // over the window where one pays: letters and bulbs drawn half as wide as they will be
    Cell c(s, 3, 4, 4, 8);
    const Rgb ink{150, 26, 22};
    c.Box(-.1, -.1, 1.1, .35, Cell::Flat({250, 226, 158}));
    for (double y : {.028, .222}) c.Box(.012, y - .005, .988, y + .005, Cell::Flat(ink));
    for (double x : {.014, .986}) c.Box(x - .0024, .023, x + .0024, .227, Cell::Flat(ink));
    Name(c, "TICKETS", .5, .125, .118, .5, ink, 1.25, .50);
    for (double e : {-1.0, 1.0}) for (int k = 0; k < 3; ++k) { const double x = .5 + e * (.27 + .055 * k), r = .030 - .006 * k; c.Fill(x - .03, .05, x + .03, .20, [=](double px, double py) { const double a = std::atan2(py - .125, (px - x) * 2.05), d = std::hypot(py - .125, (px - x) * 2.05); return d - r * (.72 + .28 * std::cos(5 * a + kPi / 2)); }, Cell::Flat(ink)); }
  }
  { // through these holes one is heard
    Cell c(s, 6, 3, 8, 4);
    c.Box(-.1, -.1, 1.1, 1.1, [](double x, double y, double) { const double k = .96 + .07 * std::sin(std::hypot(x - .5, y - .5) * 260); return Rgb{172 * k, 168 * k, 156 * k}; });
    for (int ring = 0; ring < 6; ++ring) { const int n = ring ? 6 * ring : 1; for (int k = 0; k < n; ++k) { const double a = 2 * kPi * k / n + .26 * ring, x = .5 + .072 * ring * std::cos(a), y = .5 + .072 * ring * std::sin(a); c.Oval(x, y, .023, .023, Cell::Flat({14, 12, 12})); } }
  }
  { // what it costs
    Cell c(s, 7, 3, 8, 4);
    c.Box(-.1, -.1, 1.1, 1.1, [](double, double y, double) { const double k = .86 + .20 * (.5 + .5 * std::sin(y * 2 * kPi * 42)); return Rgb{30 * k, 28 * k, 30 * k}; }); // felt with grooves
    static const char* const who[5] = {"ONE", "TWO", "CHILD", "CHAIR", "NO ONE"};
    static const char* const much[5] = {"4.50", "8.00", "2.00", "0.50", "0.00"};
    Name(c, "TICKETS", .5, .14, .105, .8, {244, 238, 220}, .80);
    for (int k = 0; k < 5; ++k) { const Lettering t(who[k]); Name(c, who[k], .09 + t.wide * .066 / 16, .325 + .138 * k, .066, .5, {238, 232, 214}, .72); Name(c, much[k], .80, .325 + .138 * k, .066, .3, {238, 232, 214}, .72); }
  }
  Image i = s.Done(3);
  for (int y = 0; y < i.h; ++y) for (int x = 0; x < i.w; ++x) { const double k = 1 + .035 * Grain(x / 2048.0, y / 1024.0, 2048, 8123); for (int c = 0; c < 3; ++c) { uint8_t& p = i.px[(static_cast<size_t>(y) * i.w + x) * 3 + c]; p = To8(p * k); } }
  return i;
}

} // namespace yrart
