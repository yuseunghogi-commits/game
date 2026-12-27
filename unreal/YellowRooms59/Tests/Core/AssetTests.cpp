// Tests for the source-art generator (Source/YellowRooms/Art): valid files, seamless tiling and looping,
// restrained colour (no saturated yellow), determinism.
#include "YRAssetGen.h"
#include "YRRelief.h"
#include "Mesh/YRBeastMesh.h"
#include "Mesh/YRRegionMesh.h"
#include "../../Source/YellowRooms/Meshing/Private/Mesh/YRShelved.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <algorithm>
#include <functional>
#include <set>
#include <string>
#include <vector>

using namespace yrart;

static int gFails = 0, gChecks = 0;
#define CHECK(cond, ...) do { ++gChecks; if (!(cond)) { ++gFails; std::printf("    FAIL %s:%d: %s  ", __FILE__, __LINE__, #cond); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

struct TestCase { const char* name; std::function<void()> fn; };
static std::vector<TestCase>& Tests() { static std::vector<TestCase> t; return t; }
struct Reg { Reg(const char* n, std::function<void()> f) { Tests().push_back({n, f}); } };
#define TEST(name) static void name(); static Reg reg_##name(#name, name); static void name()

struct Named { const char* name; Image img; bool tiles; };
static const std::vector<Named>& All() {
  static std::vector<Named> v = {{"wallpaper", Wallpaper(), true}, {"carpet", Carpet(), true}, {"ceiling", CeilingTile(), true},
                                 {"lens", Lens(), false}, {"macro", Macro(), true},
                                 {"floor", ConcreteFloor(), true}, {"paint", RoadPaint(), true}, {"concrete", ConcreteWall(), true},
                                 {"slab", ConcreteCeiling(), true}, {"marks", ColumnMarks(), false}, {"metal", Metal(), true},
                                 {"timber", Timber(), true}, {"wet", Wet(), true},
                                 {"blocks", BlockWall(), true}, {"stains", Stains(), false}, {"dust", CarDust(), true},
                                 {"peel", PeelPaint(), true}, {"bare", BarePlaster(), true}, {"brick", BrickWall(), true}, {"wrap", PipeWrap(), true}, {"rust", RustMetal(), true},
                                 {"bells", BellPaper(), true}, {"woven", WovenCarpet(), true}, {"panels", Panelling(), true}, {"wood", Wood(), true},
                                 {"parquet", Parquet(), true}, {"plaster", Plaster(), true}, {"tile", Tile(), true}, {"cloth", Cloth(), true}, {"pictures", Pictures(), false},
                                 {"cement", FloorTile(), true}, {"louvre", Louvre(), true}, {"books", Books(), true}, {"ground", Ground(), true}, {"chalk", ChalkSheet(), false}, {"haze", WindowHaze(), false},
                                 {"terrazzo", Terrazzo(), true}, {"grid", Panels(), true}, {"moss", Moss(), true}, {"foliage", Foliage(), false}, {"goods", Goods(), false}, {"displays", Displays(), false},
                                 {"signs", SignBoxes(), false}, {"inlays", Inlays(), false}, {"posters", Posters(), false}, {"water", Water(), true},
                                 {"siding", Siding(), true}, {"shingle", Shingle(), true}, {"asphalt", Asphalt(), true}, {"paving", Paving(), true}, {"lawn", Lawn(), true}, {"hedge", Hedge(), true}, {"bark", Bark(), true},
                                 {"crown", Crown(), false}, {"panes", Panes(), false}, {"waysigns", Waysigns(), false},
                                 {"pooltile", PoolTile(), true}, {"mosaic", Mosaic(), true}, {"waterlight", WaterLight(), true},
                                 {"mossbed", MossBed(), true}, {"limewall", LimeWall(), true}, {"drape", Drape(), true},
                                 {"papers", Papers(), false}, {"pile", PileCarpet(), true},
                                 {"mud", Mud(), true}, {"mud's slopes", MudBump(), true}, {"waves", SeaBump(), true}, {"slabs", Slab(), true},
                                 {"damask", Damask(), true}, {"oil", Oil(), true}, {"skin", Skin(), true}, {"hair", Mane(), true}};
  return v;
}

/** The step from the last column (row) of a picture to its first; the mean step from one to the next inside, and the largest
 *  ones there are (the mean of the three largest). */
struct Steps { double seam, mean, most; };
static Steps StepsOf(const Image& im, bool across) {
  const int n = across ? im.h : im.w, m = across ? im.w : im.h;
  std::vector<double> step(static_cast<size_t>(m), 0.0);
  for (int q = 0; q < m; ++q) {
    double d = 0;
    for (int k = 0; k < n; ++k)
      for (int c = 0; c < im.channels; ++c) d += std::abs(static_cast<double>(across ? im.At(q, k, c) : im.At(k, q, c)) - static_cast<double>(across ? im.At((q + 1) % m, k, c) : im.At(k, (q + 1) % m, c)));
    step[static_cast<size_t>(q)] = d / (static_cast<double>(n) * im.channels);
  }
  Steps s{step.back(), 0, 0};
  step.pop_back();
  for (double d : step) s.mean += d / static_cast<double>(step.size());
  std::sort(step.begin(), step.end());
  for (size_t k = 0; k < 3; ++k) s.most += step[step.size() - 1 - k] / 3;
  return s;
}

TEST(png_round_trip) {
  for (const Named& n : All()) {
    const std::vector<uint8_t> bytes = EncodePng(n.img);
    Image back;
    CHECK(DecodeOwnPng(bytes, back), "%s decodes", n.name);
    CHECK(back.w == n.img.w && back.h == n.img.h && back.px == n.img.px, "%s pixels survive", n.name);
    CHECK(back.linear == n.img.linear, "%s colour space flag", n.name);
    std::vector<uint8_t> bad = bytes;
    bad[bad.size() / 2] ^= 0x55;
    CHECK(!DecodeOwnPng(bad, back), "%s corruption detected", n.name);
  }
  const uint8_t abc[] = {'a', 'b', 'c'};
  CHECK(Crc32(abc, 3) == 0x352441C2u, "crc32(abc)");
  CHECK(Adler32(abc, 3) == 0x024D0127u, "adler32(abc)");
}

TEST(textures_tile_seamlessly) {
  // these have a joint, an edge or a thread of their own on the edge of the picture: there it is as large as elsewhere in it
  const std::set<std::string> jointed = {"wallpaper", "concrete", "woven", "panels", "parquet", "tile", "louvre", "books", "siding", "pooltile", "slabs", "drape"};
  for (const Named& n : All()) {
    if (!n.tiles) continue;
    const std::string name = n.name;
    for (const bool across : {true, false}) {
      if (name == "panels" && !across) continue; // panelling stands on the floor: once from its foot to its top
      const Steps s = StepsOf(n.img, across);
      std::printf("    %-12s %s %.2f, inside %.2f, at the most %.2f\n", n.name, across ? "across" : "down  ", s.seam, s.mean, s.most);
      CHECK(s.seam < 1.15 * s.most + .1, "%s: no larger a step at its edge than in it (%.2f, %.2f)", n.name, s.seam, s.most);
      CHECK(jointed.count(name) || s.seam < 1.6 * s.mean + .1, "%s: no seam in it (%.2f, %.2f)", n.name, s.seam, s.mean);
    }
  }
}

TEST(colours_are_restrained) {
  auto Stats = [](const Image& im, double& mean, double& sat) {
    double s = 0, sa = 0;
    const size_t px = static_cast<size_t>(im.w) * im.h;
    for (size_t i = 0; i < px; ++i) {
      const size_t at = i * static_cast<size_t>(im.channels);
      const double r = im.px[at], g = im.px[at + 1], b = im.px[at + 2];
      const double mx = std::max(r, std::max(g, b)), mn = std::min(r, std::min(g, b));
      s += (r + g + b) / 3;
      sa += mx > 0 ? (mx - mn) / mx : 0;
    }
    mean = s / px; sat = sa / px;
  };
  double m, sat;
  Stats(Wallpaper(), m, sat);
  std::printf("    wallpaper mean %.0f saturation %.2f\n", m, sat);
  CHECK(m > 150 && m < 200 && sat > 0.15 && sat < 0.40, "pale, aged yellow-beige, not saturated");
  Stats(Carpet(), m, sat);
  std::printf("    carpet    mean %.0f saturation %.2f\n", m, sat);
  CHECK(m > 80 && m < 130 && sat > 0.2 && sat < 0.45, "brownish beige carpet");
  Stats(CeilingTile(), m, sat);
  std::printf("    ceiling   mean %.0f saturation %.2f\n", m, sat);
  CHECK(m > 170 && sat < 0.25, "off-white tile");
  // Level 1: grey, neither black nor white, hardly coloured; only the crates are brown
  for (const Named& n : All()) {
    const std::string name = n.name;
    if (name != "floor" && name != "concrete" && name != "slab" && name != "metal" && name != "timber" && name != "blocks") continue;
    Stats(n.img, m, sat);
    std::printf("    %-9s mean %.0f saturation %.2f\n", n.name, m, sat);
    CHECK(m > 110 && m < 190, "%s mean %.0f", n.name, m);
    CHECK(name == "timber" ? sat > 0.2 && sat < 0.45 : sat < 0.10, "%s saturation %.2f", n.name, sat);
  }
  // Level 2: pale paint and canvas that take the colour they are given; brick and rust are brown, not orange
  const struct { const char* name; double low, high, dull, most; } own[] = {{"peel", 160, 210, 0, .10}, {"wrap", 150, 210, 0, .14}, {"brick", 70, 130, .15, .42}, {"rust", 60, 120, .2, .55},
      // Level 3: pale stock that takes the colour it is given
      {"bells", 160, 225, 0, .14}, {"woven", 85, 150, 0, .25}, {"panels", 130, 200, .08, .30}, {"wood", 130, 200, .08, .30}, {"parquet", 110, 180, .2, .50},
      {"plaster", 190, 235, 0, .05}, {"tile", 190, 240, 0, .06}, {"cloth", 160, 225, 0, .06},
      // Level 4
      {"cement", 110, 190, .05, .30}, {"louvre", 130, 205, 0, .08}, {"books", 45, 100, .15, .45}, {"ground", 80, 140, .1, .4}, {"haze", 170, 235, 0, .06},
      // Level 5
      {"terrazzo", 165, 225, 0, .14}, {"grid", 180, 235, 0, .08}, {"moss", 90, 160, .25, .6}, {"water", 90, 150, 0, .10},
      // Level 6
      {"siding", 165, 225, 0, .10}, {"shingle", 120, 190, 0, .14}, {"asphalt", 70, 130, 0, .06}, {"paving", 140, 205, .02, .20}, {"lawn", 55, 125, .20, .50}, {"hedge", 50, 125, .20, .50}};
  for (const auto& o : own)
    for (const Named& n : All()) {
      if (std::string(n.name) != o.name) continue;
      Stats(n.img, m, sat);
      std::printf("    %-9s mean %.0f saturation %.2f\n", n.name, m, sat);
      CHECK(m > o.low && m < o.high && sat >= o.dull && sat < o.most, "%s mean %.0f saturation %.2f", n.name, m, sat);
    }
}

/** Paint and metal keep in a fourth channel what lets go of its coat first. How much is gone at some dampness is only right if every
    number is there as often as any other; and what goes next must lie beside what is gone, not anywhere. */
TEST(coats_come_off_in_their_order) {
  struct Q { const char* name; Image img; } all[] = {{"PeelPaint", PeelPaint()}, {"Metal", Metal()}};
  for (const Q& q : all) {
    CHECK(q.img.channels == 4, "%s: %d channels", q.name, q.img.channels);
    if (q.img.channels != 4) continue;
    const int n = q.img.w * q.img.h;
    std::vector<int> count(256, 0);
    for (int k = 0; k < n; ++k) ++count[q.img.px[static_cast<size_t>(k) * 4 + 3]];
    int below = 0;
    double off = 0;
    for (int v = 0; v < 256; ++v) { below += count[static_cast<size_t>(v)]; if (v >= 3) off = std::max(off, std::abs(static_cast<double>(below) / n - (v - 2) / 253.0)); }
    // what is gone at a third: how much of it has all its neighbours gone too
    int gone = 0, inner = 0;
    const auto Gone = [&](int x, int y) { return q.img.At((x + q.img.w) % q.img.w, (y + q.img.h) % q.img.h, 3) < 85; };
    for (int y = 0; y < q.img.h; ++y) for (int x = 0; x < q.img.w; ++x) if (Gone(x, y)) { ++gone; inner += Gone(x - 1, y) && Gone(x + 1, y) && Gone(x, y - 1) && Gone(x, y + 1); }
    std::printf("    %s: at most %.1f %% off even, %.0f %% of what goes first goes together\n", q.name, off * 100, 100.0 * inner / std::max(1, gone));
    CHECK(off < .05, "%s: the order is uneven by %.3f", q.name, off);
    CHECK(inner > gone * .5, "%s: only %d of %d go with their neighbours", q.name, inner, gone);
  }
  CHECK(BarePlaster().channels == 3 && RustMetal().channels == 3, "what lies below is whole");
  CHECK(kPeelRepeat / kBareRepeat == 2, "the script lays the plaster twice into the paint"); // PAINT_COAT's last number
}

/** Paint covers most of a line but not all of it, and where it is gone the floor shows, unbroken. */
TEST(paint_is_worn_floor) {
  const Image f = ConcreteFloor(), p = RoadPaint();
  size_t bare = 0, painted = 0, darker = 0;
  for (size_t i = 0; i < f.px.size(); i += 3) {
    const int d = p.px[i] - f.px[i];
    if (d == 0) ++bare;
    if (d > 20) ++painted;
    if (d < -40) ++darker;
  }
  const double px = static_cast<double>(f.px.size()) / 3;
  std::printf("    %.0f%% painted, %.0f%% bare\n", 100 * painted / px, 100 * bare / px);
  CHECK(painted > 0.45 * px && bare > 0.08 * px && darker == 0, "worn, still a line");
}

/** 22 characters and the keypad's cross and hook, all different, each inside its cell; one solid cell, blank paint in the others. */
TEST(column_marks_sheet) {
  const Image m = ColumnMarks();
  using yr::mesh::kMarkCols;
  using yr::mesh::kMarkRows;
  const int cw = m.w / kMarkCols, ch = m.h / kMarkRows;
  std::vector<std::vector<uint8_t>> cells;
  for (int c = 0; c < kMarkCols * kMarkRows; ++c) {
    std::vector<uint8_t> px;
    int ink = 0, rim = 0;
    for (int y = 0; y < ch; ++y)
      for (int x = 0; x < cw; ++x) {
        const uint8_t v = static_cast<uint8_t>(m.At(c % kMarkCols * cw + x, c / kMarkCols * ch + y, 0));
        px.push_back(v);
        ink += v > 127;
        if (x < 4 || y < 4 || x >= cw - 4 || y >= ch - 4) rim += v > 0;
      }
    const bool solid = c == yr::mesh::kMarkSolid, sign = c < yr::mesh::kMarkBlank || c == yr::mesh::kMarkCross || c == yr::mesh::kMarkEnter;
    if (solid) { CHECK(ink > cw * ch / 2, "the solid cell has %d inked pixels", ink); cells.emplace_back(px.size(), static_cast<uint8_t>(0)); continue; }
    CHECK(rim == 0, "cell %d touches its edge: it would show in the next one", c);
    CHECK((ink > 0) == sign, "cell %d has %d inked pixels", c, ink);
    if (sign) for (size_t o = 0; o < cells.size(); ++o) {
      int differ = 0;
      for (size_t k = 0; k < px.size(); ++k) differ += (px[k] > 127) != (cells[o][k] > 127);
      CHECK(differ > ink / 12, "characters %zu and %d look alike", o, c);
    }
    cells.push_back(px);
  }
}

/** Every stain fades out before its cell ends (what runs down a wall begins at the top of it), darkens and never brightens, and no two are alike. */
TEST(stain_sheet) {
  const Image m = Stains();
  using yr::mesh::kStainCols;
  using yr::mesh::kStainRows;
  const int cw = m.w / kStainCols, ch = m.h / kStainRows;
  int used = 0;
  std::vector<std::vector<int>> cells;
  for (int c = 0; c < kStainCols * kStainRows; ++c) {
    int darkest = 255, rim = 255;
    std::vector<int> small(256, 0); // 16 x 16 averages
    for (int y = 0; y < ch; ++y)
      for (int x = 0; x < cw; ++x) {
        const int px = c % kStainCols * cw + x, py = c / kStainCols * ch + y, v = (m.At(px, py, 0) + m.At(px, py, 1) + m.At(px, py, 2)) / 3;
        darkest = std::min(darkest, v);
        if (x < 3 || (y < 3 && c != yr::mesh::kStainRun && c != yr::mesh::kStainRustRun) || x >= cw - 3 || y >= ch - 3) rim = std::min(rim, v);
        small[static_cast<size_t>(y * 16 / ch * 16 + x * 16 / cw)] += v;
      }
    CHECK(rim >= 250, "stain %d reaches the edge of its cell (%d)", c, rim);
    if (c <= yr::mesh::kStainScuff) CHECK(darkest < 215, "stain %d can hardly be seen (%d)", c, darkest);
    used += darkest < 215;
    for (size_t o = 0; o < cells.size(); ++o) {
      double differ = 0;
      for (size_t k = 0; k < small.size(); ++k) differ += std::abs(small[k] - cells[o][k]) / (cw * ch / 256.0);
      if (c <= yr::mesh::kStainScuff) CHECK(differ > 150, "stains %zu and %d look alike (%.0f)", o, c, differ);
    }
    cells.push_back(small);
  }
  std::printf("    %d stains\n", used);
}

/** Dust lies on the paint: it only pales it a little, more towards some places than others. */
TEST(car_dust) {
  const Image d = CarDust();
  double sum = 0, least = 255, most = 0;
  for (uint8_t v : d.px) { sum += v; least = std::min<double>(least, v); most = std::max<double>(most, v); }
  sum /= static_cast<double>(d.px.size());
  std::printf("    mean %.0f, from %.0f to %.0f\n", sum, least, most);
  CHECK(sum > 150 && sum < 245 && most - least > 40, "mean %.0f, %.0f to %.0f", sum, least, most);
}

TEST(sounds_valid_and_seamless) {
  const struct { const char* name; Sound s; double least, most; } lock[] = {{"key", ExitKey(), 0.05, 0.5}, {"denied", ExitDenied(), 0.3, 2}, {"open", ExitOpen(), 2, 4},
      {"tube", TubeTurn(), 0.5, 1.5}, 
      {"tidy", InnTidy(), .1, 1.5}, {"lever", InnLever(), .5, 4}, {"bolt", InnBolt(), .3, 3},
      {"bell", SchoolBell(), 3, 6}, {"strike", SchoolStrike(), 1, 3}, {"wheel", SchoolWheel(), .5, 2}, 
      {"turn", MallTurn(), 1.5, 4}, {"handle", MallHandle(), .8, 3}, {"stuck", MallStuck(), .3, 2}, {"drawn", MallBolt(), .5, 3}, {"gate", MallGate(), 2, 5},
      {"flag", BoxFlag(), .3, 1.5}, 
      {"under", PoolUnder(), 1, 6},
      {"climbing in", CourtClimb(), .5, 3}, {"curtain rings", CourtRail(), .5, 3},
      {"a leap", DriftLeap(), .5, 3}, {"landing", DriftLand(), .5, 3}, {"pieces", DriftWhole(), 2, 5},
      {"can taken", CanTake(), .3, 2}, {"can let go", CanLetGo(), .3, 2}, {"can set down", CanDown(), .3, 2}, {"can in passing", CanTing(), 1, 3}, {"can lands", CanLand(), 2, 5}, {"can caught", CanClang(), 3, 8}, {"the end", RingBreak(), 5, 12},
      {"horn", HornFar(), 5, 12}, 
      {"joint", RailBeat(), .3, 1.5}, {"train doors", TrainDoors(), 1, 3}, {"train chime", TrainChime(), 1, 3}, {"brake handle", BrakeHandle(), 1, 4}, 
      {"belts start", BeltStart(), 1, 8}, {"shutter", ShutterUp(), 1, 8}, {"read", ReaderGood(), .1, 1.5}, {"nothing read", ReaderBad(), .1, 1.5}, {"case up", CaseUp(), .2, 1.5}, {"case down", CaseDown(), .2, 1.5}, {"flaps", FlapBrush(), .3, 2}, {"tag", TagTear(), .2, 1.5}, 
      {"picture off", PictureTake(), .3, 2}, {"picture up", PictureHang(), .3, 2}, {"through", PaintThrough(), .5, 3}, {"canvas", CanvasPaint(), 2, 8}, {"far off", FarShift(), 2, 8}, 
      
      
      };
  for (const auto& q : lock) {
    int top = 0;
    double mean = 0, first = 0;
    for (size_t i = 0; i < q.s.samples.size(); ++i) { const int v = std::abs(static_cast<int>(q.s.samples[i])); top = std::max(top, v); mean += q.s.samples[i]; if (i < static_cast<size_t>(q.s.rate / 20)) first = std::max(first, static_cast<double>(v)); }
    const double len = static_cast<double>(q.s.samples.size()) / q.s.rate;
    std::printf("    %s: %.1f s, peak %d\n", q.name, len, top);
    CHECK(!q.s.loop && q.s.samples.back() == 0 && top > 3000 && top < 32767 && len > q.least && len < q.most, "%s: ends on silence, unclipped (%d), %.2f s", q.name, top, len);
    const bool swells = !std::strcmp(q.name, "horn") || !std::strcmp(q.name, "hull") || !std::strcmp(q.name, "canvas") || !std::strcmp(q.name, "far off") || !std::strcmp(q.name, "growl") || !std::strcmp(q.name, "mumble") || !std::strcmp(q.name, "shed") || !std::strcmp(q.name, "grin") || !std::strcmp(q.name, "moan") || !std::strcmp(q.name, "rising") || !std::strcmp(q.name, "flutter"); // come by themselves, from afar: nobody waits for them
    CHECK((swells || first > 0.1 * top) && std::abs(mean / static_cast<double>(q.s.samples.size())) < 100, "%s: answers at once, no offset", q.name);
  }
  const struct { const char* name; Sound s; int seconds; double step; } bed[] = {{"magnet", MagnetLoop(), 4, 6000}, {"waltz", InnWaltz(), 0, 9000},
      {"organ", SchoolOrgan(), 0, 9000},
      {"ruin", MallRuin(), 16, 7000}, {"music", MallMusic(), 0, 9000},
      {"box", MusicBox(), 0, 9000},
      {"yards", CourtLoop(), 16, 3000}, {"mist", DriftLoop(), 16, 3000},
      {"stairwell", StairLoop(), 16, 3000}, {"falling", CanFallLoop(), 4, 9000}, 
      {"wide mud", SeaLoop(), 16, 4000}, {"tide", TideLoop(), 8, 7000}, {"below", UnderLoop(), 16, 3000},
      {"train", TrainLoop(), 12, 5000}, {"train brake", TrainBrake(), 6, 7000}, {"station", StationLoop(), 12, 4000},
      {"airport", AirportLoop(), 14, 4000}, {"belts", BeltLoop(), 6, 6000}, {"moving walk", WalkLoop(), 6, 6000}, {"museum", MuseumLoop(), 16, 4000}};
  for (const auto& q : bed) {
    double step = 0, mean = 0, level = 0;
    int top = 0;
    for (size_t i = 1; i < q.s.samples.size(); ++i) { step = std::max(step, std::abs(static_cast<double>(q.s.samples[i]) - q.s.samples[i - 1])); top = std::max(top, std::abs(static_cast<int>(q.s.samples[i]))); mean += q.s.samples[i]; level += std::abs(static_cast<double>(q.s.samples[i])); }
    const double over = std::abs(static_cast<double>(q.s.samples.front()) - q.s.samples.back()), n = static_cast<double>(q.s.samples.size());
    std::printf("    %s: wrap step %.0f, largest step %.0f, peak %d, mean level %.0f\n", q.name, over, step, top, level / n);
    CHECK(q.s.loop && (q.seconds ? q.s.samples.size() == static_cast<size_t>(q.s.rate * q.seconds) : n > 25.0 * q.s.rate && n < 45.0 * q.s.rate) && over <= step, "%s: a seamless loop of %d s", q.name, q.seconds);
    CHECK(top > 3000 && top < 32767 && step < q.step && std::abs(mean / n) < 200, "%s: unclipped (%d), step %.0f, offset %.0f", q.name, top, step, mean / n);
  }
  const Sound box = MusicBox();
  const std::vector<uint8_t> wav = EncodeWav(box);
  CHECK(wav.size() == 44 + box.samples.size() * 2 && std::memcmp(wav.data(), "RIFF", 4) == 0 && std::memcmp(&wav[8], "WAVE", 4) == 0, "wav header");
}

/** The sounds made of recordings (Tools/Sounds) lie ready in the project: every one the game asks for, whole, clean at its ends, as loud as its kind should be. */
TEST(recorded_sounds) {
  const struct { const char* name; int count; bool loop; double least, most, low, high; } all[] = {
      // name, how many of it, a loop, seconds, how loud (mean square root of the whole)
      {"LampLoop", 1, true, 6, 6, .10, .22}, {"HumLoop", 1, true, 12, 12, .08, .18}, {"RoomLoop", 1, true, 16, 16, .03, .10}, {"GarageLoop", 1, true, 16, 16, .05, .14}, {"PipeLoop", 1, true, 16, 16, .05, .14},
      {"InnLoop", 1, true, 16, 16, .02, .08}, {"SchoolLoop", 1, true, 16, 16, .02, .08}, {"SchoolChildren", 1, true, 16, 16, .03, .10}, {"MallLoop", 1, true, 16, 16, .02, .09}, {"NightLoop", 1, true, 16, 16, .02, .09},
      {"PoolLoop", 1, true, 16, 16, .03, .10}, {"LapLoop", 1, true, 8, 8, .05, .14}, {"WindLoop", 1, true, 16, 16, .04, .14},
      {"Flicker", 1, false, .2, 1, .02, .3}, {"Far", 5, false, 4, 11, .01, .2}, {"StepCarpet", 4, false, .2, .6, .01, .2}, {"StepConcrete", 4, false, .2, .6, .01, .2}, {"StepTile", 4, false, .2, .6, .01, .2},
      {"TileStep", 4, false, .3, 1.5, .01, .2}, {"CarpetStep", 3, false, .2, 1.5, .01, .2}, {"PlankStep", 3, false, .2, 1.5, .01, .2}, {"HullStep", 3, false, .5, 3, .01, .2}, {"StairStep", 3, false, .5, 2, .01, .2},
      {"MudStepA", 2, false, .3, 1.5, .01, .2}, {"MudStepB", 2, false, .3, 1.5, .01, .2}, {"WadeA", 1, false, .3, 2, .01, .2}, {"WadeB", 1, false, .3, 2, .01, .2}, {"WadeC", 1, false, .3, 2, .01, .2},
      {"Drip", 3, false, 1, 3, .005, .2}, {"PoolDrop", 2, false, 1, 5, .005, .2}, {"Splash", 1, false, .3, 2, .02, .3}, {"PipeKnock", 2, false, 1, 3, .01, .3}, {"IronDoor", 1, false, 2, 4, .02, .3}, {"BoardCreak", 2, false, .2, 1.5, .01, .2},
      {"HullCreak", 1, false, 1, 5, .02, .3}, {"DoorRattle", 1, false, .5, 2, .02, .3}, {"DoorKnock", 1, false, .8, 3, .02, .3}, {"HouseLatch", 1, false, .5, 3, .01, .3}, {"HouseDoor", 1, false, 1.2, 4, .01, .3},
      {"LightsOut", 1, false, 1, 4, .02, .3}, {"InnSwitch", 1, false, .1, 1, .01, .3}, {"SchoolDoors", 1, false, 2, 4, .02, .3},
      {"BeastGrowl", 3, false, 1, 4, .05, .4}, {"BeastBark", 3, false, .5, 2, .05, .4}, {"BeastPant", 2, false, .5, 3, .03, .3}, {"BeastClaws", 4, false, .1, .6, .02, .3}, {"BeastSteps", 4, false, .1, .6, .02, .3}, {"BeastMumble", 3, false, 1, 5, .02, .3},
      {"BeastRip", 1, false, 2, 5, .05, .4}, {"BeastShriek", 2, false, 1, 4, .08, .5}, {"BeastGrin", 2, false, 1, 4, .03, .3}, {"BeastThump", 2, false, .2, 1, .04, .4}, {"BeastMoan", 3, false, 1, 4, .04, .3}, {"BeastScratch", 2, false, 1, 4, .03, .3},
      {"BeastHorn", 2, false, .5, 4, .02, .3}, {"BeastSplash", 2, false, 1, 4, .03, .3}, {"BeastSkitter", 3, false, .4, 2, .03, .3}, {"BeastFlutter", 2, false, .3, 2, .03, .3}, {"Blackout", 1, false, 4, 8, .03, .3}};
  int files = 0;
  for (const auto& q : all)
    for (int k = 1; k <= q.count; ++k) {
      const std::string name = std::string("S_YR") + q.name + (k > 1 ? std::to_string(k) : "");
      std::vector<uint8_t> b;
      if (FILE* f = std::fopen((std::string(YR_PROJECT) + "/Content/SourceArt/" + name + ".wav").c_str(), "rb")) {
        uint8_t part[65536];
        for (size_t got; (got = std::fread(part, 1, sizeof part, f)) > 0;) b.insert(b.end(), part, part + got);
        std::fclose(f);
      }
      const bool whole = b.size() > 44 && !std::memcmp(&b[0], "RIFF", 4) && !std::memcmp(&b[8], "WAVE", 4) && b[22] == 1 && (b[24] + 256 * b[25] == 24000 || b[24] + 256 * b[25] == 12000) && b[34] == 16;
      CHECK(whole, "%s: a mono file of 24 or 12 kHz, 16 bit (%zu bytes)", name.c_str(), b.size());
      if (!whole) continue;
      ++files;
      std::vector<double> v((b.size() - 44) / 2);
      for (size_t i = 0; i < v.size(); ++i) v[i] = static_cast<int16_t>(b[44 + 2 * i] | b[45 + 2 * i] << 8) / 32768.0;
      double sum = 0, square = 0, top = 0, step = 0;
      size_t flat = 0;
      for (size_t i = 0; i < v.size(); ++i) { sum += v[i]; square += v[i] * v[i]; top = std::max(top, std::abs(v[i])); if (i) step = std::max(step, std::abs(v[i] - v[i - 1])); }
      for (double x : v) flat += std::abs(x) > .995 * top;
      const double len = static_cast<double>(v.size()) / (b[24] + 256 * b[25]), loud = std::sqrt(square / static_cast<double>(v.size()));
      CHECK(len > q.least - .01 && len < q.most + .01, "%s: %.2f s", name.c_str(), len);
      CHECK(loud > q.low && loud < q.high && top < .95, "%s: loudness %.3f, peak %.2f", name.c_str(), loud, top);
      CHECK(std::abs(sum / static_cast<double>(v.size())) < .004 && flat < v.size() / 200 + 4, "%s: no offset, not cut off at the top (%zu)", name.c_str(), flat);
      if (q.loop) CHECK(std::abs(v.front() - v.back()) <= step, "%s: no jump where it begins again (%.4f, %.4f)", name.c_str(), std::abs(v.front() - v.back()), step);
      else CHECK(v.back() == 0 && std::abs(v.front()) < .02, "%s: begins and ends on silence", name.c_str());
    }
  std::printf("    %d files\n", files);
}

/** The colours of a creature are given so that skin, hair and cloth come out as meant once their pictures are laid on. */
TEST(creatures_keep_their_colours) {
  using yr::mesh::kSkinGain; using yr::mesh::kHairGain; using yr::mesh::kClothGain;
  const struct { const char* name; Image img; yr::drift::V3 gain; } all[] = {{"skin", Skin(), kSkinGain}, {"hair", Mane(), kHairGain}, {"cloth", Cloth(), kClothGain}};
  for (const auto& q : all) {
    double sum[3] = {0, 0, 0};
    for (size_t i = 0; i < q.img.px.size(); ++i) { const double c = q.img.px[i] / 255.0; sum[i % 3] += c <= .04045 ? c / 12.92 : std::pow((c + .055) / 1.055, 2.4); }
    const double n = static_cast<double>(q.img.w) * q.img.h, r = sum[0] / n * q.gain.x, g = sum[1] / n * q.gain.y, b = sum[2] / n * q.gain.z;
    std::printf("    %s: mean %.3f %.3f %.3f\n", q.name, sum[0] / n, sum[1] / n, sum[2] / n);
    CHECK(std::abs(r - 1) < .06 && std::abs(g - 1) < .06 && std::abs(b - 1) < .06, "%s comes out at %.2f %.2f %.2f", q.name, r, g, b);
  }
}

TEST(deterministic) {
  CHECK(Wallpaper().px == Wallpaper().px && Carpet().px == Carpet().px && WalkLoop().samples == WalkLoop().samples, "same bytes every run");
  CHECK(ConcreteWall().px == ConcreteWall().px && Timber().px == Timber().px && ColumnMarks().px == ColumnMarks().px, "Level 1's too");
  CHECK(BlockWall().px == BlockWall().px && Stains().px == Stains().px && CarDust().px == CarDust().px && ExitKey().samples == ExitKey().samples && ExitDenied().samples == ExitDenied().samples && ExitOpen().samples == ExitOpen().samples, "and the cars' and the lock's");
  CHECK(PeelPaint().px == PeelPaint().px && BrickWall().px == BrickWall().px && PipeWrap().px == PipeWrap().px && RustMetal().px == RustMetal().px && TubeTurn().samples == TubeTurn().samples, "and Level 2's");
  CHECK(BellPaper().px == BellPaper().px && WovenCarpet().px == WovenCarpet().px && Panelling().px == Panelling().px && Wood().px == Wood().px && Pictures().px == Pictures().px && InnWaltz().samples == InnWaltz().samples && InnLever().samples == InnLever().samples, "and Level 3's");
  CHECK(FloorTile().px == FloorTile().px && Books().px == Books().px && Ground().px == Ground().px && ChalkSheet().px == ChalkSheet().px && SchoolOrgan().samples == SchoolOrgan().samples, "and Level 4's");
  CHECK(Terrazzo().px == Terrazzo().px && Foliage().px == Foliage().px && Displays().px == Displays().px && SignBoxes().px == SignBoxes().px && MallMusic().samples == MallMusic().samples && MallRuin().samples == MallRuin().samples && MallGate().samples == MallGate().samples, "and Level 5's");
  CHECK(Siding().px == Siding().px && Lawn().px == Lawn().px && Crown().px == Crown().px && Panes().px == Panes().px && Waysigns().px == Waysigns().px && MusicBox().samples == MusicBox().samples, "and Level 6's");
  CHECK(PoolTile().px == PoolTile().px && Mosaic().px == Mosaic().px && WaterLight().px == WaterLight().px && PoolUnder().samples == PoolUnder().samples, "and Level 7's");
  CHECK(Papers().px == Papers().px, "papers");
  CHECK(StairLoop().samples == StairLoop().samples && RingBreak().samples == RingBreak().samples && CanLand().samples == CanLand().samples, "Level 8's");
  CHECK(Mud().px == Mud().px && MudBump().px == MudBump().px && SeaBump().px == SeaBump().px && SeaLoop().samples == SeaLoop().samples, "Level 9's");
  CHECK(TrainLoop().samples == TrainLoop().samples, "Level 10's");
  CHECK(Slab().px == Slab().px && AirportLoop().samples == AirportLoop().samples && FlapBrush().samples == FlapBrush().samples, "Level 11's");
  CHECK(Damask().px == Damask().px && Oil().px == Oil().px && MuseumLoop().samples == MuseumLoop().samples && CanvasPaint().samples == CanvasPaint().samples, "Level 12's");
  CHECK(PileCarpet().px == PileCarpet().px && DriftLoop().samples == DriftLoop().samples && DriftWhole().samples == DriftWhole().samples, "and Level 0.5's");
  CHECK(MossBed().px == MossBed().px && LimeWall().px == LimeWall().px && Drape().px == Drape().px && CourtLoop().samples == CourtLoop().samples && CourtClimb().samples == CourtClimb().samples && CourtRail().samples == CourtRail().samples, "and Level 8's");
}

/** Sixteen drawings in chalk, none like another and none reaching into the next: the five signs of the days above all. */
TEST(chalk_sheet) {
  const Image m = ChalkSheet();
  using yr::mesh::kChalkCols;
  using yr::mesh::kChalkRows;
  CHECK(m.linear, "a mask");
  const int cw = m.w / kChalkCols, ch = m.h / kChalkRows;
  std::vector<std::vector<uint8_t>> cells;
  for (int c = 0; c < kChalkCols * kChalkRows; ++c) {
    std::vector<uint8_t> px;
    int ink = 0, rim = 0;
    for (int y = 0; y < ch; ++y) for (int x = 0; x < cw; ++x) { const uint8_t v = m.At(c % kChalkCols * cw + x, c / kChalkCols * ch + y, 0); px.push_back(v); ink += v > 90; if (x < 2 || y < 2 || x >= cw - 2 || y >= ch - 2) rim += v > 8; }
    CHECK(rim == 0 && ink > cw * ch / 50 && ink < cw * ch / 2, "drawing %d: %d inked, %d on its edge", c, ink, rim);
    for (size_t o = 0; o < cells.size(); ++o) { int differ = 0; for (size_t k = 0; k < px.size(); ++k) differ += (px[k] > 90) != (cells[o][k] > 90); CHECK(differ > ink / 2, "drawings %zu and %d look alike", o, c); }
    cells.push_back(px);
  }
}

/** Twelve pictures, each filling its cell, no two alike. */
TEST(picture_sheet) {
  const Image m = Pictures();
  using yr::mesh::kPictureCols;
  using yr::mesh::kPictureRows;
  const int cw = m.w / kPictureCols, ch = m.h / kPictureRows;
  CHECK(cw * kPictureCols == m.w && ch * kPictureRows == m.h, "cells of whole pixels");
  std::vector<std::vector<double>> small;
  for (int c = 0; c < kPictureCols * kPictureRows; ++c) {
    std::vector<double> s(64 * 3, 0.0);
    for (int y = 0; y < ch; ++y) for (int x = 0; x < cw; ++x) for (int k = 0; k < 3; ++k) s[static_cast<size_t>((y * 8 / ch * 8 + x * 8 / cw) * 3 + k)] += m.At(c % kPictureCols * cw + x, c / kPictureCols * ch + y, k) * 64.0 / (cw * ch);
    for (size_t o = 0; o < small.size(); ++o) { double d = 0; for (size_t k = 0; k < s.size(); ++k) d += std::abs(s[k] - small[o][k]) / static_cast<double>(s.size()); CHECK(d > 6, "pictures %zu and %d look alike (%.1f)", o, c, d); }
    small.push_back(s);
  }
}

/** Leaves: each cell shows some that keep to it, so that nothing of the next one shows at its edge, and none is like another; and they lie every way, as leaves do. */
TEST(leaves) {
  using namespace yr::mesh;
  struct Half { const char* name; const SurfaceMaps& map; int cols, rows, first, count; };
  const SurfaceMaps plants = DrawSurface(Sheets()[0], 1024), crown = DrawSurface(Sheets()[1], 1024);
  for (const Half& q : {Half{"plants", plants, kLeafCols, kLeafRows, 0, 8}, Half{"fronds", plants, kFrondCols, kFrondRows, 16, 16}, Half{"crowns", crown, kCrownCols, kCrownRows, 0, 8}}) {
    const Image& m = q.map.colour, &n = q.map.normal;
    const int cw = m.w / q.cols, ch = m.h / q.rows;
    CHECK(m.channels == 4 && cw * q.cols == m.w && ch * q.rows == m.h, "%s: cells of whole texels, with a cover", q.name);
    CHECK(n.w == m.w && n.h == m.h && n.px.size() == m.px.size() / 4 * 3, "%s: how its leaves lie", q.name);
    if (n.w != m.w || n.h != m.h || n.px.size() != m.px.size() / 4 * 3) continue;
    std::vector<std::vector<double>> small;
    for (int c = q.first; c < q.first + q.count; ++c) {
      std::vector<double> s(12 * 12 * 4, 0.0);
      double cover = 0, sides = 0, top = 0, off = 0, lean[2] = {}, steep = 0;
      for (int y = 0; y < ch; ++y) for (int x = 0; x < cw; ++x) {
        const int px = c % q.cols * cw + x, py = c / q.cols * ch + y;
        const double a = m.At(px, py, 3) / 255.0;
        cover += a / (cw * ch);
        if (x < 2 || x >= cw - 2) sides = std::max(sides, a);
        if (y < 2) top = std::max(top, a);
        for (int k = 0; k < 4; ++k) s[static_cast<size_t>((y * 12 / ch * 12 + x * 12 / cw) * 4 + k)] += (k < 3 ? a * m.At(px, py, k) : a * 255) * 144.0 / (cw * ch);
        double v[3], l = 0;
        for (int k = 0; k < 3; ++k) { v[k] = (n.At(px, py, k) - 127.5) / 127.5; l += v[k] * v[k]; }
        off = std::max(off, v[2] <= 0 ? 9.0 : std::abs(std::sqrt(l) - 1));
        if (a > .5) { lean[0] += v[0] / (cw * ch); lean[1] += v[1] / (cw * ch); steep += std::hypot(v[0], v[1]) / (cw * ch); }
      }
      const bool wire = &q.map == &crown && c == kCrownWire, hangs = &q.map == &plants && c == kLeafIvy, twigs = &q.map == &crown && c == kCrownTwigs;
      std::printf("    %s %d: covers %.2f, leans %+.2f %+.2f of %.2f, at its sides %.2f, at its top %.2f\n", q.name, c, cover, lean[0] / cover, lean[1] / cover, steep / cover, sides, top);
      CHECK(cover > (twigs ? .02 : .06) && cover < .80, "%s: cell %d covers %.2f", q.name, c, cover);
      CHECK(wire || (sides < .4 && (hangs || top < .4)), "%s: cell %d reaches its edge (%.2f, %.2f)", q.name, c, sides, top);
      CHECK(off < .02, "%s: cell %d has directions of length one, towards the eye (%.3f)", q.name, c, off);
      CHECK(steep > .04 * cover && std::hypot(lean[0], lean[1]) < .35 * cover, "%s: cell %d lies every way, and none of them on the whole", q.name, c);
      for (size_t o = 0; o < small.size(); ++o) { double d = 0; for (size_t k = 0; k < s.size(); ++k) d += std::abs(s[k] - small[o][k]) / static_cast<double>(s.size()); CHECK(d > 3, "%s: cells %zu and %d look alike (%.1f)", q.name, static_cast<size_t>(q.first) + o, c, d); }
      small.push_back(s);
    }
  }
}

/** Cells of the mall's sheets: none empty, none like another. */
TEST(mall_sheets) {
  using namespace yr::mesh;
  const struct { const char* name; Image img; int cols, rows; double differ; } all[] = {
      {"figures", Inlays(), kInlayCols, kInlayRows, 8}, {"posters", Posters(), kPosterCols, kPosterRows, 6}, {"signs", SignBoxes(), kSignCols, kSignRows, 3}};
  for (const auto& q : all) {
    const int cw = q.img.w / q.cols, ch = q.img.h / q.rows;
    CHECK(cw * q.cols == q.img.w, "%s: cells of whole texels", q.name);
    std::vector<std::vector<double>> small;
    for (int c = 0; c < q.cols * q.rows; ++c) {
      std::vector<double> s(12 * 12, 0.0);
      double least = 255, most = 0;
      for (int y = 0; y < ch; ++y) for (int x = 0; x < cw; ++x) {
        const int px = c % q.cols * cw + x, py = c / q.cols * q.img.h / q.rows + y;
        const double v = q.img.channels == 4 ? q.img.At(px, py, 3) : (q.img.At(px, py, 0) + q.img.At(px, py, 1) + q.img.At(px, py, 2)) / 3.0;
        s[static_cast<size_t>(y * 12 / ch * 12 + x * 12 / cw)] += v * 144.0 / (cw * ch);
        least = std::min(least, v); most = std::max(most, v);
      }
      CHECK(most - least > 90, "%s: cell %d shows something", q.name, c);
      for (size_t o = 0; o < small.size(); ++o) { double d = 0; for (size_t k = 0; k < s.size(); ++k) d += std::abs(s[k] - small[o][k]) / static_cast<double>(s.size()); CHECK(d > q.differ, "%s: cells %zu and %d look alike (%.1f)", q.name, o, c, d); }
      small.push_back(s);
    }
  }
  // each shop is called something else, and its box has a plain margin on the left, for boxes longer than the name
  const Image signs = SignBoxes();
  for (int k = 0; k < kSignCols * kSignRows; ++k) {
    for (int o = 0; o < k; ++o) CHECK(std::strcmp(ShopName(k), ShopName(o)) != 0, "%s twice", ShopName(k));
    const int cw = signs.w / kSignCols, x0 = k % kSignCols * cw, y = (2 * (k / kSignCols) + 1) * signs.h / (2 * kSignRows);
    int least = 255, most = 0;
    for (int x = 1; x < 8; ++x) { least = std::min<int>(least, signs.At(x0 + x, y, 0)); most = std::max<int>(most, signs.At(x0 + x, y, 0)); }
    CHECK(most - least < 16, "%s: its margin is plain", ShopName(k));
  }
}

/** The sheet of what is printed on things: where the mesher looks for each (PrintedAt) is where it was drawn, none lies over another, and none is like another. */
TEST(wrappers_sheet) {
  using namespace yr::mesh;
  const Image m = Displays();
  CHECK(m.w == 2048 && m.h == 1024 && m.channels == 3, "%d by %d, %d channels", m.w, m.h, m.channels);
  const auto tone = [&](int x, int y, int c) { return static_cast<double>(m.At(x, y, c)); };
  std::vector<int> owner(static_cast<size_t>(m.w * m.h), 0);
  std::vector<std::vector<double>> small;
  std::vector<double> aspect;
  int places = 0, over = 0, plain = 0, alike = 0, astray = 0;
  for (int w = 0; w <= static_cast<int>(Printed::Prices); ++w)
    for (int k = 0; k < PrintsOf(static_cast<Printed>(w)); ++k) {
      const SheetPlace q = PrintedAt(static_cast<Printed>(w), k);
      const int x0 = static_cast<int>(std::lround(q.x0 * m.w - .75)), y0 = static_cast<int>(std::lround(q.y0 * m.h - .75)), x1 = static_cast<int>(std::lround(q.x1 * m.w + .75)), y1 = static_cast<int>(std::lround(q.y1 * m.h + .75));
      CHECK(x0 >= 0 && y0 >= 0 && x1 <= m.w && y1 <= m.h && x1 - x0 >= 32 && y1 - y0 >= 32, "print %d of kind %d lies at %d %d to %d %d", k, w, x0, y0, x1, y1);
      ++places;
      for (int y = y0; y < y1; ++y) for (int x = x0; x < x1; ++x) over += owner[static_cast<size_t>(y * m.w + x)]++ != 0;
      double least = 255, most = 0;
      std::vector<double> s(8 * 8 * 3, 0.0);
      const double texels = (x1 - x0) * (y1 - y0) / 64.0;
      for (int y = y0; y < y1; ++y) for (int x = x0; x < x1; ++x) {
        const double v = (tone(x, y, 0) + tone(x, y, 1) + tone(x, y, 2)) / 3;
        least = std::min(least, v); most = std::max(most, v);
        for (int c = 0; c < 3; ++c) s[static_cast<size_t>(((y - y0) * 8 / (y1 - y0) * 8 + (x - x0) * 8 / (x1 - x0)) * 3 + c)] += tone(x, y, c) / texels;
      }
      if (static_cast<Printed>(w) == Printed::Blank) CHECK(least > 225, "the plain one is white all over (%.0f)", least);
      else plain += most - least < 45;
      const double shape = static_cast<double>(x1 - x0) / (y1 - y0);
      for (size_t o = 0; o < small.size(); ++o) {
        if (std::abs(aspect[o] - shape) > .01) continue;
        double d = 0;
        for (size_t c = 0; c < s.size(); ++c) d += std::abs(s[c] - small[o][c]) / static_cast<double>(s.size());
        alike += d < 1.2; // the little cards differ by one letter
      }
      small.push_back(s);
      aspect.push_back(shape);
      // no edge of a neighbour runs through it: right inside its sides it is as it is a little further in
      double jump = 0;
      for (int y = y0 + 2; y < y1 - 2; ++y) for (int c = 0; c < 3; ++c) jump += (std::abs(tone(x0, y, c) - tone(x0 + 1, y, c)) + std::abs(tone(x1 - 1, y, c) - tone(x1 - 2, y, c))) / (6.0 * (y1 - y0 - 4));
      astray += jump > 32;
    }
  std::printf("    %d places\n", places);
  CHECK(places == 106 && over == 0, "%d places, %d texels belong to two", places, over);
  CHECK(plain == 0 && alike == 0 && astray == 0, "%d show nothing, %d pairs look alike, %d have something else at their edge", plain, alike, astray);
}

/** What lies about and hangs on walls, and what is seen where a wall has lost its skin: each cell shows one thing that keeps to it, none like another, on paper that has aged. */
TEST(paper_sheet) {
  const Image m = Papers();
  using yr::mesh::kSheetCols;
  using yr::mesh::kSheetRows;
  const int cw = m.w / kSheetCols, ch = m.h / kSheetRows;
  CHECK(cw * kSheetCols == m.w && ch * kSheetRows == m.h && m.channels == 4, "cells of whole pixels, with a cover");
  std::vector<std::vector<double>> small;
  for (int c = 0; c < kSheetCols * kSheetRows; ++c) {
    std::vector<double> s(12 * 12 * 4, 0.0);
    double cover = 0, rim = 0, white = 0;
    for (int y = 0; y < ch; ++y) for (int x = 0; x < cw; ++x) {
      const int px = c % kSheetCols * cw + x, py = c / kSheetCols * ch + y;
      const double a = m.At(px, py, 3) / 255.0;
      cover += a / (cw * ch);
      if (x == 0 || y == 0 || x == cw - 1 || y == ch - 1) rim = std::max(rim, a);
      white += a > .5 && std::min({m.At(px, py, 0), m.At(px, py, 1), m.At(px, py, 2)}) > 247;
      for (int k = 0; k < 4; ++k) s[static_cast<size_t>((y * 12 / ch * 12 + x * 12 / cw) * 4 + k)] += (k < 3 ? a * m.At(px, py, k) : a * 255) * 144.0 / (cw * ch);
    }
    CHECK(cover > .06 && cover < .97, "sheet %d covers %.2f of its cell", c, cover);
    CHECK(rim < .5, "sheet %d reaches the edge of its cell (%.2f)", c, rim);
    CHECK(white < .05 * cw * ch, "sheet %d is as white as new", c);
    for (size_t o = 0; o < small.size(); ++o) { double d = 0; for (size_t k = 0; k < s.size(); ++k) d += std::abs(s[k] - small[o][k]) / static_cast<double>(s.size()); CHECK(d > 4, "sheets %zu and %d look alike (%.1f)", o, c, d); }
    small.push_back(s);
  }
}

/** The estate's: windows and boards of which none is like another. */
TEST(suburb_sheets) {
  using namespace yr::mesh;
  const Image panes = Panes(), ways = Waysigns();
  const struct { const char* name; const Image& img; int cols, rows; double differ; } all[] = {{"windows", panes, kPaneCols, kPaneRows, 6}, {"boards", ways, kWayCols, kWayRows, 3}};
  for (const auto& q : all) {
    const int cw = q.img.w / q.cols, ch = q.img.h / q.rows;
    CHECK(cw * q.cols == q.img.w && ch * q.rows == q.img.h, "%s: cells of whole texels", q.name);
    std::vector<std::vector<double>> small;
    for (int c = 0; c < q.cols * q.rows; ++c) {
      std::vector<double> s(16 * 8, 0.0);
      for (int y = 0; y < ch; ++y) for (int x = 0; x < cw; ++x) for (int k = 0; k < 3; ++k) s[static_cast<size_t>(y * 8 / ch * 16 + x * 16 / cw)] += q.img.At(c % q.cols * cw + x, c / q.cols * ch + y, k) * 128.0 / 3 / (cw * ch);
      for (size_t o = 0; o < small.size(); ++o) { double d = 0; for (size_t k = 0; k < s.size(); ++k) d += std::abs(s[k] - small[o][k]) / static_cast<double>(s.size()); CHECK(d > q.differ, "%s: cells %zu and %d look alike (%.1f)", q.name, o, c, d); }
      small.push_back(s);
    }
  }
  CHECK(std::abs(static_cast<double>(ways.w) / kWayCols / (static_cast<double>(ways.h) / kWayRows) - kWayAspect) < 1e-6, "boards as long as the mesher makes them");
  for (int k = 0; k < 16; ++k) for (int o = 0; o < k; ++o) CHECK(std::strcmp(StreetName(k), StreetName(o)) != 0, "%s twice", StreetName(k));
}

/** The baths': whole tiles to a sheet, with a joint about each; and the light ripples throw is as much as there was, only gathered in lines. */
TEST(pools_sheets) {
  const struct { const char* name; Image img; int tiles; } all[] = {{"tiles", PoolTile(), 12}, {"small tiles", Mosaic(), 24}};
  for (const auto& q : all) {
    std::vector<double> col(static_cast<size_t>(q.img.w), 0.0);
    double mean = 0;
    for (int y = 0; y < q.img.h; ++y) for (int x = 0; x < q.img.w; ++x) { col[static_cast<size_t>(x)] += static_cast<double>(q.img.At(x, y, 0)) / q.img.h; mean += static_cast<double>(q.img.At(x, y, 0)) / q.img.h / q.img.w; }
    int found = 0; // a joint is darker or lighter than the tile beside it, once to each tile
    const double wide = static_cast<double>(q.img.w) / q.tiles;
    for (int k = 0; k < q.tiles; ++k) {
      double joint = 0, tile = 0;
      for (int d = -static_cast<int>(wide / 5); d <= static_cast<int>(wide / 5); ++d) { const double at = std::abs(col[static_cast<size_t>((static_cast<int>(std::lround(k * wide)) + d + q.img.w) % q.img.w)] - mean); joint = std::max(joint, at); }
      for (int d = -3; d <= 3; ++d) tile = std::max(tile, std::abs(col[static_cast<size_t>((k + .5) * wide) + static_cast<size_t>(d + 3)] - mean));
      found += joint > tile + 4;
    }
    std::printf("    %s: mean %.0f, %d joints\n", q.name, mean, found);
    CHECK(found == q.tiles && mean > 130 && mean < 245, "%s: %d joints for %d tiles, mean %.0f", q.name, found, q.tiles, mean);
  }
  const Image light = WaterLight();
  double mean = 0;
  int most = 0;
  for (int y = 0; y < light.h; ++y) for (int x = 0; x < light.w; ++x) { mean += static_cast<double>(light.At(x, y, 0)) / 255 / light.w / light.h; most = std::max(most, static_cast<int>(light.At(x, y, 0))); }
  std::printf("    light off the water: mean %.3f, most %d\n", mean, most);
  CHECK(std::abs(mean - .25) < .03 && most > 150, "light is neither made nor lost: %.3f", mean);
}

/** The yards': moss is green and full of small shadows, limewash pale and nearly without colour, linen pale enough to take any. */
TEST(court_sheets) {
  const struct { const char* name; Image img; double low, high, green, rough; } all[] = {
      {"moss", MossBed(), 40, 130, 1.04, 14}, {"limewash", LimeWall(), 185, 235, .97, 2}, {"linen", Drape(), 180, 240, .97, 4}, {"pile", PileCarpet(), 90, 190, .97, 12}, {"mud", Mud(), 110, 175, .93, 4}, {"slabs", Slab(), 200, 240, .97, 1},
      {"damask", Damask(), 180, 210, .97, 2}, {"oil", Oil(), 210, 235, .97, 1}};
  for (const auto& q : all) {
    double sum[3] = {}, dev = 0;
    const double n = static_cast<double>(q.img.w) * q.img.h;
    for (int y = 0; y < q.img.h; ++y) for (int x = 0; x < q.img.w; ++x) {
      for (int c = 0; c < 3; ++c) sum[c] += static_cast<double>(q.img.At(x, y, c)) / n;
      dev += std::abs(static_cast<double>(q.img.At(x, y, 1)) - static_cast<double>(q.img.At((x + 4) % q.img.w, y, 1))) / n;
    }
    std::printf("    %s: mean %.0f %.0f %.0f, from one place to the next %.1f\n", q.name, sum[0], sum[1], sum[2], dev);
    CHECK(sum[1] > q.low && sum[1] < q.high && sum[1] > q.green * sum[0] && sum[1] >= sum[2] - 1 && dev > q.rough, "%s: %.0f %.0f %.0f, %.1f", q.name, sum[0], sum[1], sum[2], dev);
  }
}

/** What slopes is level on the whole, and nowhere cut off. */
TEST(slopes_are_level_on_the_whole) {
  const struct { const char* name; Image img; } all[] = {{"mud", MudBump()}, {"waves", SeaBump()}};
  for (const auto& q : all) {
    double mean[3] = {}, steep = 0;
    int cut = 0;
    const double n = static_cast<double>(q.img.w) * q.img.h;
    for (int y = 0; y < q.img.h; ++y) for (int x = 0; x < q.img.w; ++x) {
      for (int c = 0; c < 3; ++c) mean[c] += static_cast<double>(q.img.At(x, y, c)) / n;
      for (int c = 0; c < 2; ++c) { cut += q.img.At(x, y, c) == 0 || q.img.At(x, y, c) == 255; steep += std::abs(static_cast<double>(q.img.At(x, y, c)) - 127.5) / 127.5 / n / 2; }
    }
    std::printf("    %s: mean %.1f %.1f %.1f, slopes %.3f, %d cut off\n", q.name, mean[0], mean[1], mean[2], steep, cut);
    CHECK(std::abs(mean[0] - 127.5) < 1.5 && std::abs(mean[1] - 127.5) < 1.5 && steep > .02 && steep < .25 && cut < n * .001, "%s: level on the whole", q.name);
  }
}

TEST(repeats_match_mesher) {
  using yr::mesh::RepeatMetres;
  using yr::mesh::Surface;
  CHECK(RepeatMetres(Surface::Wallpaper) == kWallpaperRepeat, "wallpaper repeat");
  CHECK(RepeatMetres(Surface::Carpet) == kCarpetRepeat, "carpet repeat");
  CHECK(RepeatMetres(Surface::CeilingTile) == kCeilingRepeat, "ceiling repeat");
  CHECK(RepeatMetres(Surface::ConcreteFloor) == kFloorRepeat && RepeatMetres(Surface::RoadPaint) == kFloorRepeat, "floor repeat");
  CHECK(RepeatMetres(Surface::ConcreteWall) == kConcreteRepeat && RepeatMetres(Surface::ConcreteCeiling) == kConcreteRepeat, "concrete repeat");
  CHECK(RepeatMetres(Surface::Metal) == kMetalRepeat && RepeatMetres(Surface::Timber) == kTimberRepeat, "metal and timber repeat");
  CHECK(RepeatMetres(Surface::BlockWall) == kBlockRepeat && RepeatMetres(Surface::CarPaint) == kDustRepeat, "blockwork and dust repeat");
  CHECK(RepeatMetres(Surface::PeelPaint) == kPeelRepeat && RepeatMetres(Surface::BrickWall) == kBrickRepeat && RepeatMetres(Surface::PipeWrap) == kWrapRepeat && RepeatMetres(Surface::RustMetal) == kRustRepeat, "Level 2's repeats");
  CHECK(RepeatMetres(Surface::BellPaper) == kBellRepeat && RepeatMetres(Surface::WovenCarpet) == kWovenRepeat && RepeatMetres(Surface::Panelling) == kPanelRepeat && RepeatMetres(Surface::Wood) == kWoodRepeat && RepeatMetres(Surface::Parquet) == kParquetRepeat &&
        RepeatMetres(Surface::Plaster) == kPlasterRepeat && RepeatMetres(Surface::Tile) == kTileRepeat && RepeatMetres(Surface::Cloth) == kClothRepeat, "Level 3's repeats");
  CHECK(RepeatMetres(Surface::FloorTile) == kFloorTileRepeat && RepeatMetres(Surface::Louvre) == kLouvreRepeat && RepeatMetres(Surface::Books) == kBooksRepeat && RepeatMetres(Surface::Ground) == kGroundRepeat, "Level 4's repeats");
  CHECK(RepeatMetres(Surface::Terrazzo) == kTerrazzoRepeat && RepeatMetres(Surface::Panels) == kPanelsRepeat && RepeatMetres(Surface::Moss) == kMossRepeat && RepeatMetres(Surface::Goods) == kGoodsRepeat && RepeatMetres(Surface::Water) == kWaterRepeat, "Level 5's repeats");
  CHECK(RepeatMetres(Surface::Siding) == kSidingRepeat && RepeatMetres(Surface::Shingle) == kShingleRepeat && RepeatMetres(Surface::Asphalt) == kAsphaltRepeat && RepeatMetres(Surface::Paving) == kPavingRepeat && RepeatMetres(Surface::Lawn) == kLawnRepeat && RepeatMetres(Surface::Bark) == kBarkRepeat && RepeatMetres(Surface::Hedge) == kHedgeRepeat, "Level 6's repeats");
  CHECK(RepeatMetres(Surface::PoolTile) == kPoolTileRepeat && RepeatMetres(Surface::Mosaic) == kMosaicRepeat, "Level 7's repeats");
  CHECK(RepeatMetres(Surface::MossBed) == kMossBedRepeat && RepeatMetres(Surface::LimeWall) == kLimeRepeat && RepeatMetres(Surface::Drape) == kDrapeRepeat, "Level 13's repeats");
  CHECK(RepeatMetres(Surface::PileCarpet) == kPileRepeat, "Level 0.5's repeat");
  CHECK(RepeatMetres(Surface::Mud) == kMudRepeat && RepeatMetres(Surface::Sea) == kSeaRepeat, "Level 9's repeats");
  CHECK(RepeatMetres(Surface::Slab) == kSlabRepeat, "Level 11's repeat");
  CHECK(RepeatMetres(Surface::Damask) == kDamaskRepeat && RepeatMetres(Surface::Oil) == kOilRepeat, "Level 12's repeats");
  CHECK(RepeatMetres(Surface::Skin) == kSkinRepeat && RepeatMetres(Surface::Hair) == kHairRepeat, "the creatures' repeats");
  CHECK(kWetRepeat / 4.0 == 6.25, "the puddle map's tiling in yr_setup.py is 4 / 25");
  CHECK(yr::mesh::kMacroRepeat == kMacroRepeat, "macro repeat");
  // texel density: 0.5 to 1.5 mm per texel on the big surfaces
  CHECK(kWallpaperRepeat / 1024 < 0.0015 && kCarpetRepeat / 1024 < 0.0015, "texel density");
}

/** What stands on shelves has a body of its own and takes its front from the pictures of books and of goods. The mesher works out
    where everything is in them with the painter's dice: here every outline is held against the picture. */
TEST(shelved_things_are_where_they_are_painted) {
  using namespace yr::mesh::parts;
  const Image books = Books(), goods = Goods();
  // books: nothing but one dark colour over them and between them
  const auto Bare = [&](int row, double x, double y) {
    const int px = static_cast<int>(x / 1.2 * books.w), py = static_cast<int>((row + 1 - y / .3) / kBookRows * books.h);
    return px < 0 || px >= books.w || (books.At(px, py, 0) == 26 && books.At(px, py, 1) == 22 && books.At(px, py, 2) == 18);
  };
  int spines = 0, off = 0;
  double end = 0;
  for (int j = 0; j < kBookRows; ++j) {
    end = 0;
    for (const BookSpine& b : SpinesOf(j)) {
      const double m = (b.x0 + b.x1) / 2, px = 1.2 / books.w;
      ++spines;
      off += std::abs(b.x0 - end) > 1e-9; // they stand side by side
      end = b.x1;
      off += Bare(j, m, b.high - .0024) || Bare(j, m, .0024) || !Bare(j, m, b.high + .0024);
      for (double x = b.x0 + .0024; x < b.x1 - .0024; x += px) off += Bare(j, x, .06);
      bool gap = false;
      for (double x : {b.x0 - px, b.x0, b.x0 + px}) gap = gap || Bare(j, x, .06);
      off += !gap;
    }
    CHECK(std::abs(end - 1.2) < 1e-6, "row %d of the books ends at %.4f m", j, end);
  }
  CHECK(spines == kBookRows * kBooksInARow && off == 0, "%d spines, %d of them not where they are painted", spines, off);
  // goods: the dark of the shelf round them, a little lighter or darker from place to place
  int things = 0, looks = 0, missed = 0;
  for (int j = 0; j < 4; ++j) {
    const std::vector<Good>& row = GoodsOf(j);
    const auto Wide = [](const Good& g, double y) { // half its width at a height over the board
      if (y < g.y0 || y > g.y1) return -1.0;
      if (g.kind == Good::Globe) { const double r = g.half, h = y - (g.y0 + g.y1) / 2; return std::sqrt(std::max(0.0, r * r - h * h)); }
      if (g.kind != Good::Turned) return g.half;
      for (size_t k = 0; k + 1 < g.line.size(); ++k) if (y >= g.line[k].z && y <= g.line[k + 1].z) { const double d = g.line[k + 1].z - g.line[k].z; return d > 1e-9 ? g.line[k].x + (g.line[k + 1].x - g.line[k].x) * (y - g.line[k].z) / d : std::max(g.line[k].x, g.line[k + 1].x); }
      return -1.0;
    };
    const auto Any = [&](double x, double y, double near) { // something is there, or nearly
      for (const Good& g : row) for (double dy : {-near, 0.0, near}) if (std::abs(x - g.x) < Wide(g, y + dy) + near) return true;
      return x < near || x > 1.2 - near;
    };
    const auto Bare2 = [&](double x, double y) {
      const int px = static_cast<int>(x / 1.2 * goods.w), py = static_cast<int>((j + (.2495 - y / 1.2) / .25) / 4 * goods.h);
      const double r = goods.At(px, py, 0), g = goods.At(px, py, 1), b = goods.At(px, py, 2);
      return r < 25 && std::abs(g - r * 19 / 22) < 2.5 && std::abs(b - r * 17 / 22) < 2.5;
    };
    for (const Good& g : row) {
      ++things;
      const double high = g.y1 - g.y0;
      if (g.kind == Good::House) { // walls and a roof over them
        for (double y : {.1, .3, .45}) for (double e : {-1.0, 1.0}) { looks += 2; missed += Bare2(g.x + e * (g.half * .8 - .003), y * high) + !Bare2(g.x + e * (g.half * .8 + .003), y * high); }
        ++looks;
        missed += Bare2(g.x, g.y1 - .008);
        continue;
      }
      for (double y = g.y0 + .004; y < g.y1 - .003; y += .004) for (double e : {-1.0, 1.0}) {
        const double w = Wide(g, y), least = std::min({w, Wide(g, y - .0025), Wide(g, y + .0025)}), most = std::max({w, Wide(g, y - .0025), Wide(g, y + .0025)});
        if (least > .006) { ++looks; missed += Bare2(g.x + e * (least - .003), y); }
        if (!Any(g.x + e * (most + .003), y, .0025)) { ++looks; missed += !Bare2(g.x + e * (most + .003), y); }
      }
      if (!Any(g.x, g.y1 + .003, .001)) { ++looks; missed += !Bare2(g.x, g.y1 + .003); }
    }
  }
  std::printf("    %d spines; %d things on shelves, %d looks at their outlines, %d of them wrong\n", spines, things, looks, missed);
  CHECK(things > 60 && looks > 3000 && missed == 0, "%d of %d looks do not find what is painted there", missed, looks);
}

int main(int argc, char** argv) {
  const char* only = argc > 1 ? argv[1] : nullptr;
  int failedTests = 0, ran = 0;
  for (const TestCase& t : Tests()) {
    if (only && !std::strstr(t.name, only)) continue;
    const int before = gFails;
    std::printf("[ RUN  ] %s\n", t.name);
    t.fn();
    ++ran;
    if (gFails != before) { ++failedTests; std::printf("[ FAIL ] %s\n", t.name); }
    else std::printf("[  OK  ] %s\n", t.name);
  }
  std::printf("\n%d tests, %d checks, %d failed checks, %d failed tests\n", ran, gChecks, gFails, failedTests);
  return failedTests ? 1 : 0;
}
