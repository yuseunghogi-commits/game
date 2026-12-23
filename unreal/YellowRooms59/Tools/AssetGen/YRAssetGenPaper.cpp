// What people leave behind, for the later levels: things printed, written and drawn, and the places where a wall has let go of
// its paper, its plaster or its tiles. 8 x 4 cells (yr::mesh::kSheetNotice and the others), cut out by the fourth channel.
#include "YRAssetGen.h"
#include "YRAssetGenSheet.h"

namespace yrart {
using namespace parts;

namespace {
const Rgb kPage{226, 216, 190}, kInk{52, 46, 44}, kFaint{128, 116, 102}, kRed{164, 58, 46}, kBlue{62, 82, 116}, kGreen{74, 100, 78}, kGold{186, 146, 70};
constexpr int kCols = 8, kRows = 4;

struct Page {
  Cell c;
  uint32_t seed;
  Page(Sheet& s, int cell) : c(s, cell % kCols, cell / kCols, kCols, kRows), seed(900 + static_cast<uint32_t>(cell)) {}
  double Any(int k, double a, double b) const { return a + (b - a) * Hash2(k, 3, seed); }
  /** The paper itself: browner towards its edges, folded once each way, a ragged edge if it was torn. */
  void Lay(double x0, double y0, double x1, double y1, Rgb t = kPage, double ragged = 0) {
    const uint32_t q = seed;
    c.Fill(x0, y0, x1, y1, [=](double x, double y) { return Rect(x, y, x0, y0, x1, y1) + ragged * (.4 + Fbm(x, y, 11, 4, q)); }, [=](double x, double y, double in) {
      const double edge = .90 + .10 * Smooth(0, .07, in), fold = std::abs(y - (y0 + y1) / 2) < .004 ? .94 : std::abs(x - (x0 + x1) / 2) < .003 ? .96 : 1, k = edge * fold * (.94 + .12 * Fbm(x, y, 6, 4, q + 1));
      return Rgb{t.r * k, t.g * k * (.985 + .015 * edge), t.b * k * (.95 + .05 * edge)};
    });
  }
  void Line(double x0, double x1, double y, double r = .006, Rgb t = kFaint) { c.Stroke(x0, y, x1, y, r, Cell::Flat(t)); }
  /** Lines of print nobody can read. */
  void Print(double x0, double x1, double y0, double y1, double step, double r = .0055, Rgb t = kFaint) {
    int k = 0;
    for (double y = y0; y < y1; y += step, ++k) { const double end = k % 5 == 4 ? Any(k, .35, .7) : Any(k, .90, 1); Line(x0, x0 + (x1 - x0) * end, y, r, t); }
  }
  void Word(const char* t, double x, double y, double high, double most, Rgb q, double thick = .75) {
    const Lettering l(t);
    const double unit = std::min(high / 8, most / l.wide), from = x - l.wide * unit / 2;
    c.Fill(x - most / 2 - .02, y - .02, x + most / 2 + .02, y + 8 * unit + .02, [&, unit](double px, double py) { return (l.To({(px - from) / unit, (py - y) / unit}) - thick) * unit; }, Cell::Flat(q));
  }
  /** A head and shoulders without a face. */
  void Head(double x, double y, double k, Rgb coat, Rgb skin, Rgb hair) {
    c.Fill(x - k, y + k * .4, x + k, y + k * 1.6, [=](double px, double py) { return std::max(std::hypot((px - x) / .95, (py - y - k * 1.5) / 1.0) - k * .95, py - y - k * 1.5); }, Cell::Flat(coat));
    c.Oval(x, y, k * .42, k * .54, Cell::Flat(skin));
    c.Fill(x - k * .5, y - k * .7, x + k * .5, y, [=](double px, double py) { return std::max(std::hypot((px - x) / .48, (py - y + k * .06) / .60) - k, py - y + k * .14); }, Cell::Flat(hair));
  }
};
} // namespace

Image Papers() {
  Sheet s(2048, 1024, {200, 188, 160}, 0);
  { Page p(s, 0); // a notice, typed and stamped
    p.Lay(.18, .05, .82, .95); p.Word("NOTICE", .5, .13, .085, .5, kInk); p.Line(.26, .74, .25, .004, kInk); p.Print(.26, .74, .31, .70, .042, .0065);
    p.c.Fill(.5, .68, .8, .95, [](double x, double y) { return std::abs(std::hypot(x - .65, y - .81) - .075) - .008; }, Cell::Flat(kRed)); p.c.Stroke(.59, .83, .71, .79, .010, Cell::Flat(kRed)); p.c.BowStroke({.27, .84}, {.36, .74}, {.46, .85}, .006, Cell::Flat(kBlue)); }
  { Page p(s, 1); // a page from a pad, written on in haste
    p.Lay(.20, .08, .80, .92, {230, 222, 196}); for (int k = 0; k < 11; ++k) p.Line(.21, .79, .20 + .062 * k, .0022, {150, 168, 176}); p.Line(.30, .301, .10, .003, kRed); p.c.Stroke(.29, .09, .29, .91, .0025, Cell::Flat({190, 120, 110}));
    for (int k = 0; k < 7; ++k) { double x = .31; const double y = .19 + .062 * k, end = k == 6 ? .52 : p.Any(k + 40, .66, .76); for (int j = 0; x < end; ++j) { const double w = p.Any(k * 17 + j, .03, .075); p.c.BowStroke({x, y}, {x + w * .4, y - p.Any(k * 13 + j, .01, .045)}, {x + w, y - .004}, .0048, Cell::Flat(kBlue)); x += w + .016; } } }
  { Page p(s, 2); // a month, the days crossed off up to one
    p.Lay(.16, .06, .84, .94); p.c.Box(.17, .07, .83, .30, Cell::Flat(kGreen)); p.c.Oval(.5, .20, .085, .085, Cell::Flat({218, 176, 104})); p.c.Fill(.17, .18, .83, .30, [](double x, double y) { return std::max(.245 + .02 * std::sin(x * 21) - y, y - .30); }, Cell::Flat({46, 66, 56}));
    for (int j = 0; j < 5; ++j) for (int i = 0; i < 7; ++i) { const double x = .215 + .095 * i, y = .375 + .115 * j; if (j == 4 && i > 2) continue; p.c.Box(x - .012, y - .02, x + .012, y + .008, Cell::Flat(i == 6 ? kRed : kInk), .004); if (j * 7 + i < 17) { p.c.Stroke(x - .03, y - .036, x + .032, y + .030, .0045, Cell::Flat(kRed)); } } }
  { Page p(s, 3); // the plan of a house that has too many rooms
    p.Lay(.07, .14, .93, .86, {206, 212, 204}); const Cell::Skin line = Cell::Flat({64, 80, 104});
    const auto Box = [&](double a, double b, double c, double d) { p.c.Stroke(a, b, c, b, .006, line); p.c.Stroke(c, b, c, d, .006, line); p.c.Stroke(c, d, a, d, .006, line); p.c.Stroke(a, d, a, b, .006, line); };
    Box(.13, .20, .87, .72); Box(.13, .20, .36, .44); Box(.36, .20, .52, .33); Box(.52, .20, .87, .39); Box(.13, .44, .28, .72); Box(.28, .52, .46, .72); Box(.62, .39, .87, .56); Box(.46, .60, .70, .72); Box(.70, .56, .87, .72); Box(.40, .39, .55, .47);
    for (double x : {.22, .43, .60, .76}) p.c.Box(x, .425 + .03 * (x > .5), x + .05, .455, Cell::Flat({206, 212, 204}));
    p.Line(.13, .45, .78, .005, {64, 80, 104}); p.Line(.13, .37, .81, .004, {64, 80, 104}); }
  { Page p(s, 4); // everybody, some year or other
    p.Lay(.05, .16, .95, .84, {214, 200, 168}); p.c.Box(.09, .20, .91, .74, Cell::Flat({126, 112, 90})); p.c.Box(.09, .20, .91, .42, Cell::Flat({158, 146, 120}));
    for (int j = 0; j < 3; ++j) for (int i = 0; i < 9 - (j & 1); ++i) { const double x = .145 + .088 * i + .044 * (j & 1), y = .36 + .105 * j, k = p.Any(i + 20 * j, .85, 1.1); p.Head(x, y, .052, {60 * k, 52 * k, 46 * k}, {204 * k, 188 * k, 158 * k}, {58 * k, 48 * k, 40 * k}); }
    p.c.Oval(.55, .465, .024, .030, Cell::Flat({226, 214, 186}), .012, .96); // one of them has been rubbed out
    p.Line(.30, .70, .79, .005, kInk); }
  { Page p(s, 5); // a certificate
    p.Lay(.07, .13, .93, .87, {232, 222, 192}); for (double k : {.0, .018}) { p.Line(.12 + k, .88 - k, .18 + k, .0035, kGold); p.Line(.12 + k, .88 - k, .82 - k, .0035, kGold); p.c.Stroke(.12 + k, .18 + k, .12 + k, .82 - k, .0035, Cell::Flat(kGold)); p.c.Stroke(.88 - k, .18 + k, .88 - k, .82 - k, .0035, Cell::Flat(kGold)); }
    p.Word("WELL DONE", .5, .26, .085, .56, kInk); p.Print(.24, .76, .42, .56, .045, .005); p.c.BowStroke({.52, .70}, {.62, .60}, {.76, .71}, .005, Cell::Flat(kBlue)); p.c.Oval(.28, .68, .062, .062, Cell::Flat(kRed)); p.c.Oval(.28, .68, .044, .044, Cell::Flat({190, 84, 66})); for (double e : {-.03, .03}) p.c.Stroke(.28 + e * .4, .73, .28 + e, .80, .012, Cell::Flat(kRed)); }
  { Page p(s, 6); // a table of hours, one of them ringed again and again
    p.Lay(.10, .12, .90, .88); p.c.Box(.13, .15, .87, .23, Cell::Flat({120, 134, 128})); for (int k = 0; k < 7; ++k) p.Line(.13, .87, .23 + .10 * k * .98, .003, kInk); for (int k = 0; k < 7; ++k) p.c.Stroke(.13 + .74 * k / 6, .15, .13 + .74 * k / 6, .82, .003, Cell::Flat(kInk));
    for (int j = 0; j < 6; ++j) for (int i = 0; i < 6; ++i) if (p.Any(j * 6 + i, 0, 1) < .74) p.Line(.155 + .1233 * i, .155 + .1233 * i + p.Any(j + i * 9, .03, .075), .283 + .098 * j, .006, i ? kFaint : kInk);
    for (int k = 0; k < 3; ++k) p.c.Fill(.45, .5, .75, .75, [=](double x, double y) { return (std::abs(std::hypot((x - .56 - .004 * k) / .085, (y - .58 + .004 * k) / .058) - 1) - .045) * .06; }, Cell::Flat(kRed)); }
  { Page p(s, 7); // a photograph with a white rim
    p.Lay(.17, .10, .83, .90, {234, 228, 210}); p.c.Box(.22, .15, .78, .73, Cell::Flat({140, 142, 130})); p.c.Box(.22, .56, .78, .73, Cell::Flat({92, 96, 80})); p.c.Box(.27, .24, .47, .60, Cell::Flat({104, 86, 70})); p.c.Box(.305, .29, .36, .37, Cell::Flat({224, 196, 130})); p.c.Box(.39, .42, .44, .60, Cell::Flat({52, 42, 38}));
    p.Head(.62, .46, .085, {70, 62, 66}, {196, 178, 150}, {58, 46, 40}); p.c.Oval(.62, .455, .036, .047, Cell::Flat({176, 164, 142}), .012, .9); }
  { Page p(s, 8); // a front page
    p.Lay(.12, .04, .88, .96, {214, 204, 178}); p.Word("THE EVENING", .5, .085, .085, .66, kInk); p.Line(.17, .83, .195, .004, kInk); p.Line(.17, .83, .212, .002, kInk); p.Word("STILL LIGHT", .5, .245, .07, .62, kInk, .9);
    p.c.Box(.17, .37, .53, .62, Cell::Flat({120, 114, 102})); p.c.Box(.17, .53, .53, .62, Cell::Flat({72, 68, 62})); p.c.Box(.30, .44, .42, .56, Cell::Flat({52, 48, 46})); p.c.Box(.345, .47, .375, .50, Cell::Flat({224, 214, 180}));
    p.Print(.57, .83, .38, .91, .026, .0045); p.Print(.17, .335, .66, .91, .026, .0045); p.Print(.365, .53, .66, .91, .026, .0045); }
  { Page p(s, 9); // two pages of a paper, trodden flat
    p.Lay(.03, .16, .97, .84, {206, 196, 168}, .012); p.c.Stroke(.5, .16, .5, .84, .004, Cell::Flat({160, 148, 124})); for (int i = 0; i < 6; ++i) { const double x = .065 + .147 * i + (i > 2 ? .012 : 0); p.Print(x, x + .125, i == 1 || i == 4 ? .44 : .22, .80, .027, .0045); } p.c.Box(.21, .20, .46, .41, Cell::Flat({132, 124, 108})); p.c.Box(.66, .22, .93, .40, Cell::Flat({112, 104, 92})); p.c.Oval(.80, .32, .05, .06, Cell::Flat({170, 160, 140}));
    p.c.Fill(.35, .4, .75, .8, [](double x, double y) { return std::max(std::hypot((x - .60) / .11, (y - .63) / .055) * .06 - .06, .5 * (.5 - Fbm(x, y, 30, 3, 940)) * .02); }, Cell::Flat({120, 108, 90}), .02, .5); }
  for (int tall = 0; tall < 2; ++tall) { Page p(s, 10 + tall); // where the wallpaper has come away: old plaster, and the paper's edge curled back
    const double rx = tall ? .20 : .38, ry = tall ? .42 : .26; const uint32_t q = p.seed;
    const auto Gone = [=](double x, double y) { const double a = std::atan2((y - .5) / ry, (x - .5) / rx); return (std::hypot((x - .5) / rx, (y - .5) / ry) - .80 + .34 * (Fbm(.5 + .4 * std::cos(a), .5 + .4 * std::sin(a), 5, 4, q) - .5) * 2) * std::min(rx, ry); };
    p.c.Fill(.03, .03, .97, .97, [=](double x, double y) { return Gone(x, y) - .022; }, [](double x, double y, double in) { const double k = .80 + .32 * Smooth(0, .018, in) + .05 * Fbm(x, y, 20, 3, 943); return Rgb{222 * k, 212 * k, 190 * k}; });
    p.c.Fill(.03, .03, .97, .97, Gone, [q](double x, double y, double in) { const double k = (.62 + .30 * Smooth(0, .035, in)) * (.86 + .28 * Fbm(x, y, 9, 5, q + 7)); return Mix({176 * k, 164 * k, 140 * k}, {140 * k, 126 * k, 104 * k}, Smooth(.5, .7, Fbm(x, y, 5, 4, q + 9))); }); }
  { Page p(s, 12); // where the plaster has fallen off the bricks
    const uint32_t q = p.seed;
    const auto Gone = [=](double x, double y) { const double a = std::atan2(y - .5, x - .5); return std::hypot((x - .5) / .40, (y - .5) / .36) * .36 - .30 + .11 * (Fbm(.5 + .4 * std::cos(a), .5 + .4 * std::sin(a), 7, 4, q) - .5) * 2; };
    p.c.Fill(.03, .03, .97, .97, [=](double x, double y) { return Gone(x, y) - .030; }, [](double x, double y, double) { const double k = .82 + .3 * Fbm(x, y, 16, 4, 946); return Rgb{206 * k, 198 * k, 180 * k}; });
    p.c.Fill(.03, .03, .97, .97, Gone, [](double x, double y, double in) {
      const double v = y / .085, row = std::floor(v), u = x / .26 + (static_cast<int>(row) & 1) * .5, col = std::floor(u), joint = std::min(std::min(v - row, 1 - v + row) * .085, std::min(u - col, 1 - u + col) * .26), shade = .55 + .45 * Smooth(0, .05, in), k = shade * (.70 + .34 * Hash2(static_cast<int>(col), static_cast<int>(row), 947)) * (.86 + .28 * Fbm(x, y, 28, 3, 948));
      return joint < .008 ? Rgb{150 * shade, 142 * shade, 126 * shade} : Rgb{158 * k, 92 * k, 70 * k}; }); }
  { Page p(s, 13); // four tiles across: some have fallen
    static const char* const gone[4] = {"0110", "1111", "0111", "0010"};
    for (int j = 0; j < 4; ++j) for (int i = 0; i < 4; ++i) if (gone[j][i] == '1') p.c.Box(.04 + .23 * i, .04 + .23 * j, .04 + .23 * (i + 1), .04 + .23 * (j + 1), [](double x, double y, double in) { const double comb = std::sin(y * 210 + 3 * std::sin(x * 9)) > .1 ? 1.0 : .86, k = comb * (.72 + .3 * Fbm(x, y, 12, 4, 950)) * (.66 + .34 * Smooth(0, .03, in)); return Rgb{150 * k, 146 * k, 134 * k}; });
    p.c.Fill(.5, .04, .75, .28, [](double x, double y) { return std::max(Rect(x, y, .504, .044, .726, .266), (x - .5) * .9 + .03 * std::sin(y * 40) - (y - .04) * .8 + .05); }, Cell::Flat({226, 228, 220})); }
  { Page p(s, 14); // a postcard: the sea, and a pier that goes out of the picture
    p.Lay(.05, .20, .95, .80, {236, 230, 212}); p.c.Box(.08, .23, .92, .52, [](double, double y, double) { return Mix({112, 150, 172}, {226, 206, 168}, (y - .23) / .29); }); p.c.Box(.08, .52, .92, .77, [](double, double y, double) { return Mix({88, 128, 134}, {52, 92, 102}, (y - .52) / .25); });
    for (int k = 0; k < 9; ++k) { const double t = k / 8.0, x = .40 + .52 * t, h = .012 + .10 * t; p.c.Stroke(x, .535 + .01 * t, x, .55 + h, .003 + .006 * t, Cell::Flat({66, 54, 50})); } p.c.Fill(.38, .50, .92, .60, [](double x, double y) { const double t = (x - .40) / .52; return std::max(std::max(-t * .52, .528 - .01 * t - y), y - .538 - .035 * t); }, Cell::Flat({92, 74, 62})); p.c.Oval(.26, .42, .045, .045, Cell::Flat({246, 232, 196})); }
  { Page p(s, 15); // a letter, opened
    p.Lay(.07, .22, .93, .80, {216, 200, 164}); p.c.Stroke(.07, .22, .5, .56, .004, Cell::Flat({168, 150, 116})); p.c.Stroke(.93, .22, .5, .56, .004, Cell::Flat({168, 150, 116})); p.c.Oval(.5, .555, .055, .055, Cell::Flat({150, 48, 40})); p.c.Oval(.49, .545, .030, .030, Cell::Flat({178, 72, 58})); }
  { Page p(s, 16); // what there is today
    p.Lay(.18, .04, .82, .96, {58, 62, 58}); p.Word("TODAY", .5, .10, .09, .44, {226, 214, 180}); for (int k = 0; k < 8; ++k) { const double y = .28 + .08 * k; p.Line(.24, p.Any(k, .46, .60), y, .008, {206, 198, 172}); p.Line(.70, .76, y, .008, k == 5 ? Rgb{58, 62, 58} : Rgb{212, 170, 96}); } }
  { Page p(s, 17); // mind
    p.c.Fill(.06, .08, .94, .90, [](double x, double y) { return std::max((.92 - y) * 0 + y - .84, std::abs(x - .5) * .86 - (y - .10) * .5) - .02; }, Cell::Flat({44, 40, 38})); p.c.Fill(.06, .08, .94, .90, [](double x, double y) { return std::max(y - .80, std::abs(x - .5) * .86 - (y - .18) * .5); }, Cell::Flat({218, 172, 56})); p.c.Box(.47, .38, .53, .62, Cell::Flat({44, 40, 38}), .02); p.c.Oval(.5, .70, .034, .034, Cell::Flat({44, 40, 38})); }
  { Page p(s, 18); // no running
    p.Lay(.10, .10, .90, .90, {228, 228, 216}); const Cell::Skin t = Cell::Flat({44, 60, 72}); p.c.Oval(.56, .28, .052, .052, t); p.c.Stroke(.54, .37, .47, .54, .040, t); p.c.Stroke(.53, .39, .66, .46, .020, t); p.c.Stroke(.66, .46, .73, .40, .018, t); p.c.Stroke(.52, .39, .40, .40, .020, t); p.c.Stroke(.40, .40, .35, .50, .018, t); p.c.Stroke(.47, .54, .59, .62, .025, t); p.c.Stroke(.59, .62, .57, .76, .022, t); p.c.Stroke(.46, .54, .38, .66, .025, t); p.c.Stroke(.38, .66, .26, .66, .022, t);
    p.c.Fill(.1, .1, .9, .9, [](double x, double y) { return std::abs(std::hypot(x - .5, y - .5) - .345) - .024; }, Cell::Flat(kRed)); p.c.Stroke(.26, .26, .74, .74, .022, Cell::Flat(kRed)); }
  { Page p(s, 19); // a band about a pipe, and which way it runs
    p.Lay(.04, .34, .96, .66, {206, 170, 74}); p.c.Fill(.1, .36, .9, .64, [](double x, double y) { return x < .62 ? std::max(std::abs(y - .5) - .035, .14 - x) : std::max(std::abs(y - .5) - (.84 - x) * .5, .62 - x); }, Cell::Flat(kInk)); }
  { Page p(s, 20); // slippery
    p.Lay(.20, .04, .80, .96, {214, 176, 62}); const Cell::Skin t = Cell::Flat(kInk); p.c.Oval(.44, .24, .042, .042, t); p.c.Stroke(.46, .32, .52, .48, .034, t); p.c.Stroke(.47, .34, .62, .30, .016, t); p.c.Stroke(.47, .35, .36, .44, .016, t); p.c.Stroke(.52, .48, .66, .54, .022, t); p.c.Stroke(.66, .54, .74, .48, .018, t); p.c.Stroke(.51, .48, .42, .60, .022, t); p.c.Stroke(.42, .60, .30, .60, .018, t);
    for (double y : {.68, .73}) p.c.BowStroke({.28, y}, {.42, y - .04}, {.5, y}, .007, t);
    for (double y : {.68, .73}) p.c.BowStroke({.5, y}, {.60, y + .04}, {.72, y}, .007, t);
    p.Word("WET", .5, .80, .09, .4, kInk); }
  { Page p(s, 21); // a sheet of music that stops in the middle
    p.Lay(.16, .05, .84, .95, {232, 224, 198}); for (int j = 0; j < 5; ++j) for (int k = 0; k < 5; ++k) p.Line(.21, .79, .16 + .16 * j + .013 * k, .0016, kInk);
    for (int j = 0; j < 4; ++j) for (int i = 0; i < 9; ++i) { if (j == 3 && i > 3) continue; const double x = .25 + .06 * i, y = .16 + .16 * j + .013 * static_cast<int>(p.Any(j * 9 + i, 0, 5)); p.c.Oval(x, y, .011, .0085, Cell::Flat(kInk)); p.c.Stroke(x + .010, y, x + .010, y - .048, .0022, Cell::Flat(kInk)); if (i % 3 == 1) p.c.Stroke(x + .010, y - .048, x + .07, y - .044, .0045, Cell::Flat(kInk)); } }
  { Page p(s, 22); // a map of coasts that are nowhere
    p.Lay(.04, .16, .96, .84, {196, 202, 184}); const auto Land = [](double x, double y) { return (.53 - Fbm(x * .9, y * 1.1, 4, 5, 961)) * .3; }; static const Rgb state[] = {{206, 176, 124}, {190, 150, 122}, {168, 178, 126}, {204, 192, 142}};
    p.c.Fill(.08, .20, .92, .80, [=](double x, double y) { return std::max(Land(x, y), Rect(x, y, .08, .20, .92, .80)); }, [](double x, double y, double in) { const int k = static_cast<int>(Fbm(x, y, 3, 2, 962) * 13) & 3; return in < .008 ? Rgb{112, 96, 76} : state[k]; });
    for (int k = 1; k < 6; ++k) p.c.Stroke(.08 + .14 * k, .20, .08 + .14 * k, .80, .0016, Cell::Flat({140, 138, 118}));
    for (int k = 1; k < 4; ++k) p.Line(.08, .92, .20 + .15 * k, .0016, {140, 138, 118});
    for (int e = 0; e < 2; ++e) p.c.Box(.04, e ? .835 : .145, .96, e ? .865 : .175, Cell::Flat({86, 62, 44})); }
  { Page p(s, 23); // a plant and its parts
    p.Lay(.15, .04, .85, .96, {224, 214, 184}); Plant q{p.c}; const Rgb leaf{92, 116, 78}; q.Stem({.5, .86}, {.47, .55}, {.52, .20}, .008, leaf); for (int k = 0; k < 6; ++k) { const double y = .74 - .085 * k, e = k & 1 ? 1 : -1; q.Leaf(.495, y, e * 1.05, .22 - .012 * k, .10, leaf, e * .1); } p.c.Oval(.525, .17, .040, .050, Cell::Flat({176, 96, 84}));
    for (int k = 0; k < 5; ++k) p.c.BowStroke({.5, .86}, {.5 + .04 * (k - 2), .88}, {.5 + .07 * (k - 2), .92}, .004, Cell::Flat({120, 96, 70}));
    p.Line(.22, .32, .30, .005); p.Line(.68, .78, .44, .005); p.Line(.22, .31, .62, .005); }
  { Page p(s, 24); // a magazine
    p.Lay(.17, .06, .83, .94, {176, 92, 74}); p.Word("INDOORS", .5, .11, .12, .54, {238, 226, 196}); p.c.Box(.24, .30, .76, .80, Cell::Flat({214, 186, 128})); p.c.Box(.24, .66, .76, .80, Cell::Flat({120, 82, 58})); p.c.Box(.33, .52, .62, .70, Cell::Flat({74, 106, 104}), .03); p.c.Box(.30, .60, .65, .72, Cell::Flat({64, 92, 90}), .03); p.c.Stroke(.70, .72, .70, .42, .006, Cell::Flat(kInk)); p.c.Fill(.62, .34, .76, .44, [](double x, double y) { return std::max(std::abs(x - .69) - .03 - (y - .35) * .35, std::max(.35 - y, y - .43)); }, Cell::Flat({240, 220, 160})); p.Print(.24, .60, .85, .92, .035, .006, {238, 214, 180}); }
  { Page p(s, 25); // what is left of a bill that was torn down
    for (int k = 0; k < 7; ++k) { const double x = p.Any(k, .20, .80), y = p.Any(k + 10, .20, .80), rx = p.Any(k + 20, .06, .17), ry = p.Any(k + 30, .05, .15); const uint32_t q = p.seed + static_cast<uint32_t>(k); const Rgb t = k % 3 == 0 ? Rgb{170, 74, 56} : k % 3 == 1 ? Rgb{222, 210, 180} : Rgb{204, 192, 160};
      p.c.Fill(x - rx * 1.2, y - ry * 1.2, x + rx * 1.2, y + ry * 1.2, [=](double px, double py) { return std::max(std::max(std::abs(px - x) - rx, std::abs(py - y) - ry) + .05 * (Fbm(px, py, 14, 3, q) - .3), Rect(px, py, .04, .04, .96, .96)); }, [=](double px, double py, double in) { const double e = in < .012 ? 1.0 : 0, w = .9 + .2 * Fbm(px, py, 8, 3, q + 9); return Mix({t.r * w, t.g * w, t.b * w}, {226, 218, 198}, e); }); } }
  { Page p(s, 26); // a receipt
    p.Lay(.33, .04, .67, .96, {232, 230, 220}, .006); p.Line(.41, .59, .12, .010, kInk); for (int k = 0; k < 12; ++k) { const double y = .20 + .048 * k; p.Line(.38, p.Any(k, .46, .54), y, .005); p.Line(.58, .62, y, .005); } p.Line(.38, .62, .79, .003, kInk); p.Line(.54, .62, .83, .008, kInk); for (int k = 0; k < 12; ++k) p.c.Stroke(.39 + .02 * k, .87, .39 + .02 * k, .92, .002 + .004 * p.Any(k + 50, 0, 1), Cell::Flat(kInk)); }
  { Page p(s, 27); // the back of a playing card
    p.c.Box(.22, .10, .78, .90, Cell::Flat({232, 226, 208}), .05); p.c.Box(.27, .15, .73, .85, Cell::Flat({140, 48, 48}), .02); for (int j = 0; j < 9; ++j) for (int i = 0; i < 6; ++i) p.c.Fill(.27, .15, .73, .85, [=](double x, double y) { return std::abs(x - .308 - .077 * i) + std::abs(y - .19 - .0775 * j) - .024; }, Cell::Flat({214, 178, 150})); }
  { Page p(s, 28); // a tag on a string
    p.c.BowStroke({.5, .05}, {.42, .14}, {.5, .22}, .007, Cell::Flat({150, 130, 96})); p.c.Fill(.24, .14, .76, .94, [](double x, double y) { return std::max(Rect(x, y, .26, .16, .74, .92), std::abs(x - .5) - .10 - (y - .16) * .9); }, Cell::Flat({206, 176, 122})); p.c.Oval(.5, .235, .030, .030, Cell::Flat({110, 88, 62})); p.Print(.33, .67, .46, .82, .085, .006, {104, 82, 60}); }
  { Page p(s, 29); // a sheet somebody crumpled and smoothed again
    const uint32_t q = p.seed; p.c.Fill(.06, .06, .94, .94, [=](double x, double y) { return Rect(x, y, .15, .09, .85, .91) + .05 * (Fbm(x, y, 7, 3, q) - .3); }, [=](double x, double y, double) { const double a = Fbm(x, y, 7, 2, q + 1), b = Fbm(x + .008, y + .008, 7, 2, q + 1), k = .90 + 3.2 * (b - a) + .1 * std::abs(a - .5); return Rgb{228 * k, 222 * k, 204 * k}; }); p.Print(.26, .72, .24, .60, .06, .005, {150, 140, 124}); }
  { Page p(s, 30); // the rules of the house: a heading, seven lines, and the last crossed out
    p.Lay(.17, .04, .83, .96, {230, 220, 190}); p.Word("HOUSE RULES", .5, .11, .08, .54, {112, 44, 38}); p.Line(.26, .74, .22, .004, kGold); for (int k = 0; k < 7; ++k) { const double y = .30 + .085 * k; p.c.Oval(.255, y, .012, .012, Cell::Flat({112, 44, 38})); p.Line(.295, p.Any(k, .60, .75), y - .012, .0055, kInk); p.Line(.295, p.Any(k + 9, .45, .66), y + .016, .0055, kInk); } for (int k = 0; k < 3; ++k) p.c.Stroke(.29, .795 + .018 * k, .76, .82 - .012 * k, .006, Cell::Flat(kInk)); }
  { Page p(s, 31); // enamel: how deep it is, in a word
    p.c.Box(.05, .30, .95, .70, Cell::Flat({38, 74, 96}), .03); p.c.Box(.075, .325, .925, .675, Cell::Flat({232, 234, 226}), .02); p.Word("DEEP END", .5, .42, .16, .74, {38, 74, 96}, .95); for (double x : {.11, .89}) p.c.Oval(x, .5, .014, .014, Cell::Flat({120, 116, 108})); }
  return s.Done(4);
}

} // namespace yrart
