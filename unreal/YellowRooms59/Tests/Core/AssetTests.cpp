// Tests for the source-art generator (Tools/AssetGen): valid files, seamless tiling and looping,
// restrained colour (no saturated yellow), determinism.
#include "YRAssetGen.h"
#include "Mesh/YRRegionMesh.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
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
                                 {"timber", Timber(), true}, {"wet", Wet(), true}};
  return v;
}

/** Mean absolute difference across the wrap seam vs. between neighbouring interior columns. */
static double SeamRatio(const Image& im, bool horizontal) {
  double seam = 0, inner = 0;
  const int n = horizontal ? im.h : im.w;
  for (int k = 0; k < n; ++k)
    for (int c = 0; c < im.channels; ++c) {
      if (horizontal) {
        seam += std::abs(im.At(im.w - 1, k, c) - im.At(0, k, c));
        inner += std::abs(im.At(im.w / 2, k, c) - im.At(im.w / 2 - 1, k, c));
      } else {
        seam += std::abs(im.At(k, im.h - 1, c) - im.At(k, 0, c));
        inner += std::abs(im.At(k, im.h / 2, c) - im.At(k, im.h / 2 - 1, c));
      }
    }
  return (seam + 1) / (inner + 1);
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
  for (const Named& n : All()) {
    if (!n.tiles) continue;
    const double h = SeamRatio(n.img, true), v = SeamRatio(n.img, false);
    std::printf("    %-9s seam/inner  horizontal %.2f  vertical %.2f\n", n.name, h, v);
    // the ceiling tile is deliberately darker at its bevelled edge; it still has to match across
    CHECK(h < 1.6 && v < 1.6, "%s wraps without a visible seam (%.2f, %.2f)", n.name, h, v);
  }
}

TEST(colours_are_restrained) {
  auto Stats = [](const Image& im, double& mean, double& sat) {
    double s = 0, sa = 0;
    const size_t px = static_cast<size_t>(im.w) * im.h;
    for (size_t i = 0; i < px; ++i) {
      const double r = im.px[i * 3], g = im.px[i * 3 + 1], b = im.px[i * 3 + 2];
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
    if (name != "floor" && name != "concrete" && name != "slab" && name != "metal" && name != "timber") continue;
    Stats(n.img, m, sat);
    std::printf("    %-9s mean %.0f saturation %.2f\n", n.name, m, sat);
    CHECK(m > 110 && m < 190, "%s mean %.0f", n.name, m);
    CHECK(name == "timber" ? sat > 0.2 && sat < 0.45 : sat < 0.10, "%s saturation %.2f", n.name, sat);
  }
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

/** 22 characters, all different, each inside its cell; blank paint in the cells after them. */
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
    CHECK(rim == 0, "cell %d touches its edge: it would show in the next one", c);
    CHECK((ink > 0) == (c < yr::mesh::kMarkBlank), "cell %d has %d inked pixels", c, ink);
    if (c < yr::mesh::kMarkBlank) for (size_t o = 0; o < cells.size(); ++o) {
      int differ = 0;
      for (size_t k = 0; k < px.size(); ++k) differ += (px[k] > 127) != (cells[o][k] > 127);
      CHECK(differ > ink / 12, "characters %zu and %d look alike", o, c);
    }
    cells.push_back(px);
  }
}

TEST(sounds_valid_and_seamless) {
  const Sound hum = HumLoop(), buzz = FlickerBuzz();
  CHECK(hum.loop && hum.samples.size() == static_cast<size_t>(hum.rate * 4), "4 s loop");
  // the jump across the loop point is no bigger than ordinary sample-to-sample steps
  double maxStep = 0;
  for (size_t i = 1; i < hum.samples.size(); ++i) maxStep = std::max(maxStep, std::abs(static_cast<double>(hum.samples[i]) - hum.samples[i - 1]));
  const double wrap = std::abs(static_cast<double>(hum.samples.front()) - hum.samples.back());
  std::printf("    hum loop: wrap step %.0f, largest step %.0f\n", wrap, maxStep);
  CHECK(wrap <= maxStep, "seamless loop point");
  int peak = 0;
  for (int16_t s : hum.samples) peak = std::max(peak, std::abs(static_cast<int>(s)));
  CHECK(peak < 32767 && peak > 3000, "hum level sane and unclipped (%d)", peak);
  CHECK(buzz.samples.back() == 0, "buzz ends on silence");
  const Sound hall = GarageLoop(), drip = Drip();
  maxStep = 0; peak = 0;
  double low = 0, sum = 0;
  for (size_t i = 1; i < hall.samples.size(); ++i) {
    maxStep = std::max(maxStep, std::abs(static_cast<double>(hall.samples[i]) - hall.samples[i - 1]));
    peak = std::max(peak, std::abs(static_cast<int>(hall.samples[i])));
    low += std::abs(static_cast<double>(hall.samples[i]));
    sum += hall.samples[i];
  }
  std::printf("    hall loop: wrap step %.0f, largest step %.0f, peak %d, mean level %.0f\n", std::abs(static_cast<double>(hall.samples.front()) - hall.samples.back()), maxStep, peak, low / hall.samples.size());
  CHECK(hall.loop && hall.samples.size() == static_cast<size_t>(hall.rate * 8), "8 s loop");
  CHECK(std::abs(static_cast<double>(hall.samples.front()) - hall.samples.back()) <= maxStep, "seamless loop point");
  CHECK(peak < 32767 && peak > 3000 && maxStep < 2500 && std::abs(sum / hall.samples.size()) < 200, "a low, unclipped rumble (peak %d, step %.0f)", peak, maxStep);
  peak = 0;
  for (int16_t s : drip.samples) peak = std::max(peak, std::abs(static_cast<int>(s)));
  CHECK(!drip.loop && drip.samples.back() == 0 && peak > 3000 && peak < 32767, "drop ends on silence, unclipped (%d)", peak);
  const struct { const char* name; Sound s; double least, most; } lock[] = {{"dial", ExitDial(), 0.1, 0.5}, {"locked", ExitLocked(), 0.8, 2}, {"open", ExitOpen(), 2, 4}};
  for (const auto& q : lock) {
    int top = 0;
    double mean = 0, first = 0;
    for (size_t i = 0; i < q.s.samples.size(); ++i) { const int v = std::abs(static_cast<int>(q.s.samples[i])); top = std::max(top, v); mean += q.s.samples[i]; if (i < static_cast<size_t>(q.s.rate / 20)) first = std::max(first, static_cast<double>(v)); }
    const double len = static_cast<double>(q.s.samples.size()) / q.s.rate;
    std::printf("    %s: %.1f s, peak %d\n", q.name, len, top);
    CHECK(!q.s.loop && q.s.samples.back() == 0 && top > 6000 && top < 32767 && len > q.least && len < q.most, "%s: ends on silence, unclipped (%d), %.2f s", q.name, top, len);
    CHECK(first > 0.3 * top && std::abs(mean / static_cast<double>(q.s.samples.size())) < 100, "%s: answers at once, no offset", q.name);
  }
  const std::vector<uint8_t> wav = EncodeWav(hum);
  CHECK(wav.size() == 44 + hum.samples.size() * 2 && std::memcmp(wav.data(), "RIFF", 4) == 0 && std::memcmp(&wav[8], "WAVE", 4) == 0, "wav header");
}

TEST(deterministic) {
  CHECK(Wallpaper().px == Wallpaper().px && Carpet().px == Carpet().px && HumLoop().samples == HumLoop().samples, "same bytes every run");
  CHECK(ConcreteWall().px == ConcreteWall().px && Timber().px == Timber().px && ColumnMarks().px == ColumnMarks().px && GarageLoop().samples == GarageLoop().samples && Drip().samples == Drip().samples, "Level 1's too");
  CHECK(ExitDial().samples == ExitDial().samples && ExitLocked().samples == ExitLocked().samples && ExitOpen().samples == ExitOpen().samples, "and its lock's");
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
  CHECK(kWetRepeat / 4.0 == 6.25, "the puddle map's tiling in yr_setup.py is 4 / 25");
  CHECK(yr::mesh::kMacroRepeat == kMacroRepeat, "macro repeat");
  { // yr_setup.py's flaking (MacroTex.G at UV1 x 3.1, from 0.36 to 0.47) leaves the lock's dials alone
    const Image m = Macro();
    int least = 255;
    for (int dy = -4; dy <= 4; ++dy) for (int dx = -4; dx <= 4; ++dx) {
      const int x = static_cast<int>(yr::mesh::kWholePaintU * 3.1 * m.w) + dx, y = static_cast<int>(yr::mesh::kWholePaintV * 3.1 * m.h) + dy;
      least = std::min(least, static_cast<int>(m.px[(static_cast<size_t>((y + m.h) % m.h) * static_cast<size_t>(m.w) + static_cast<size_t>((x + m.w) % m.w)) * static_cast<size_t>(m.px.size() / static_cast<size_t>(m.w * m.h)) + 1]));
    }
    CHECK(least > 130, "whole paint: %d", least);
  }
  // texel density: 0.5 to 1.5 mm per texel on the big surfaces
  CHECK(kWallpaperRepeat / 1024 < 0.0015 && kCarpetRepeat / 1024 < 0.0015, "texel density");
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
