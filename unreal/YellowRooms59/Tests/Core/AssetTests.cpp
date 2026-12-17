// Tests for the source-art generator (Tools/AssetGen): valid files, seamless tiling and looping,
// restrained colour (no saturated yellow), determinism.
#include "YRAssetGen.h"
#include "Mesh/YRRegionMesh.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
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
                                 {"lens", Lens(), false}, {"macro", Macro(), true}};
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
  const std::vector<uint8_t> wav = EncodeWav(hum);
  CHECK(wav.size() == 44 + hum.samples.size() * 2 && std::memcmp(wav.data(), "RIFF", 4) == 0 && std::memcmp(&wav[8], "WAVE", 4) == 0, "wav header");
}

TEST(deterministic) {
  CHECK(Wallpaper().px == Wallpaper().px && Carpet().px == Carpet().px && HumLoop().samples == HumLoop().samples, "same bytes every run");
}

TEST(repeats_match_mesher) {
  using yr::mesh::RepeatMetres;
  using yr::mesh::Surface;
  CHECK(RepeatMetres(Surface::Wallpaper) == kWallpaperRepeat, "wallpaper repeat");
  CHECK(RepeatMetres(Surface::Carpet) == kCarpetRepeat, "carpet repeat");
  CHECK(RepeatMetres(Surface::CeilingTile) == kCeilingRepeat, "ceiling repeat");
  CHECK(yr::mesh::kMacroRepeat == kMacroRepeat, "macro repeat");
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
