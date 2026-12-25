// Tests for the surfaces in full (Source/YellowRooms/Art/YRRelief.h) and for what the meshes bring for them: which way a
// picture runs on a face, and where the light comes from where it comes with the mesh.
#include "YRRelief.h"
#include "Core/YRGlow.h"
#include "Mesh/YRRegionMesh.h"
#include "Mesh/YRStage.h"

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <functional>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

using namespace yrart;

static int gFails = 0, gChecks = 0;
#define CHECK(cond, ...) do { ++gChecks; if (!(cond)) { ++gFails; std::printf("    FAIL %s:%d: %s  ", __FILE__, __LINE__, #cond); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

struct TestCase { const char* name; std::function<void()> fn; };
static std::vector<TestCase>& Tests() { static std::vector<TestCase> t; return t; }
struct Reg { Reg(const char* n, std::function<void()> f) { Tests().push_back({n, f}); } };
#define TEST(name) static void name(); static Reg reg_##name(#name, name); static void name()

static void OnThreads(size_t n, const std::function<void(size_t)>& job) {
  std::atomic<size_t> next{0};
  std::vector<std::thread> t;
  for (int k = 0; k < 4; ++k) t.emplace_back([&] { for (size_t i; (i = next++) < n;) job(i); });
  for (std::thread& x : t) x.join();
}

/** The step from the last column (row) to the first, against the largest there is between two inside: a joint may lie on the edge. */
static double Seam(const Image& im, bool across) {
  const int n = across ? im.h : im.w, m = across ? im.w : im.h;
  double most = 0, seam = 0;
  for (int q = 0; q < m; ++q) {
    double step = 0;
    for (int k = 0; k < n; ++k)
      for (int c = 0; c < im.channels; ++c) {
        const auto at = [&](int o) { return static_cast<double>(across ? im.At(o, k, c) : im.At(k, o, c)); };
        step += std::abs(at(q) - at((q + 1) % m));
      }
    if (q == m - 1) seam = step; else most = std::max(most, step);
  }
  return (seam + n * .5) / (most + n * .5);
}

/** Every surface at the size it is known at: the colour stays what it was, and the relief fits together all round. */
TEST(relief_of_every_surface) {
  const std::vector<SurfaceArt>& all = Surfaces();
  struct Seen { double seamN[2], seamL[2], lean[2], steep, unit, open, rough[2]; bool same, sized; };
  std::vector<Seen> seen(all.size());
  OnThreads(all.size(), [&](size_t k) {
    const Image usual = all[k].draw();
    const SurfaceMaps m = DrawSurface(all[k], usual.w);
    Seen& s = seen[k];
    s = {};
    s.same = m.colour.w == usual.w && m.colour.px == usual.px;
    s.sized = m.normal.w == usual.w && m.normal.h == usual.h && m.lie.w == usual.w && m.lie.h == usual.h && m.normal.linear && m.lie.linear;
    s.rough[0] = 1;
    const double n = static_cast<double>(usual.w) * usual.h;
    if (s.sized) for (int y = 0; y < usual.h; ++y) for (int x = 0; x < usual.w; ++x) {
      double v[3];
      for (int c = 0; c < 3; ++c) v[c] = (static_cast<double>(m.normal.At(x, y, c)) - 127.5) / 127.5;
      s.lean[0] += v[0] / n; s.lean[1] += v[1] / n;
      s.steep += std::hypot(v[0], v[1]) / n;
      s.unit = std::max(s.unit, v[2] <= 0 ? 9. : std::abs(std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]) - 1));
      const double r = m.lie.At(x, y, 1) / 255.0;
      s.open += m.lie.At(x, y, 0) / 255.0 / n;
      s.rough[0] = std::min(s.rough[0], r); s.rough[1] = std::max(s.rough[1], r);
    }
    for (int a = 0; a < 2; ++a) { s.seamN[a] = Seam(m.normal, !a); s.seamL[a] = Seam(m.lie, !a); }
  });
  std::set<std::string> names;
  for (size_t k = 0; k < all.size(); ++k) {
    const Seen& s = seen[k];
    const char* n = all[k].name;
    std::printf("    %-14s slopes %.3f, leans %+.3f %+.3f, open %.2f, rough %.2f to %.2f, seams %.2f %.2f, %.2f %.2f\n", n, s.steep, s.lean[0], s.lean[1], s.open, s.rough[0], s.rough[1], s.seamN[0], s.seamN[1], s.seamL[0], s.seamL[1]);
    CHECK(names.insert(n).second && all[k].metres > .05 && all[k].metres < 12, "%s is there once and has a size", n);
    CHECK(s.same, "%s: the colour is the one that comes with the project", n);
    CHECK(s.sized, "%s: relief of the same size, kept linear", n);
    CHECK(s.unit < .02, "%s: directions of length one, out of the surface (%.3f)", n, s.unit);
    // boards that lie over one another stand out at the foot: they face up a little (up the picture)
    const bool boards = std::strstr(n, "Louvre") || std::strstr(n, "Siding") || std::strstr(n, "Shingle");
    CHECK(std::abs(s.lean[0]) < .01 && (boards ? s.lean[1] < -.005 && s.lean[1] > -.1 : std::abs(s.lean[1]) < .01), "%s: level on the whole (%.3f %.3f)", n, s.lean[0], s.lean[1]);
    CHECK(s.steep > .002 && s.steep < .45, "%s: neither flat nor jagged (%.3f)", n, s.steep);
    CHECK(s.open > .5 && s.rough[0] > .02 && s.rough[1] <= 1, "%s: mostly open, never a mirror (%.2f, %.2f to %.2f)", n, s.open, s.rough[0], s.rough[1]);
    CHECK(s.seamN[0] < 1.5 && s.seamL[0] < 1.5 && s.seamN[1] < 1.5 && s.seamL[1] < 1.5, "%s: no seam in it (%.2f %.2f, %.2f %.2f)", n, s.seamN[0], s.seamN[1], s.seamL[0], s.seamL[1]);
  }
}

/** The same relief when it is drawn finer: as strong, seen from as far. */
TEST(relief_does_not_depend_on_the_size) {
  std::vector<double> steep[2];
  const std::vector<SurfaceArt>& all = Surfaces();
  for (auto& s : steep) s.assign(all.size(), 0);
  OnThreads(all.size() * 2, [&](size_t j) {
    const size_t k = j / 2;
    const int size = j % 2 ? 1024 : 512;
    const Image im = DrawSurface(all[k], size).normal;
    // slopes over about a centimetre and more: the finest detail is only there in the finer one
    const int cell = std::max(1, static_cast<int>(std::lround(size * .02 / all[k].metres)));
    const int across = size / cell;
    double sum = 0;
    for (int y = 0; y < across; ++y) for (int x = 0; x < across; ++x) {
      double v[2] = {};
      for (int b = 0; b < cell; ++b) for (int a = 0; a < cell; ++a) for (int c = 0; c < 2; ++c) v[c] += (static_cast<double>(im.At(x * cell + a, y * cell + b, c)) - 127.5) / 127.5 / (cell * cell);
      sum += std::hypot(v[0], v[1]);
    }
    steep[j % 2][k] = sum / (static_cast<double>(across) * across);
  });
  int far = 0;
  for (size_t k = 0; k < all.size(); ++k) {
    const double q = (steep[1][k] + .01) / (steep[0][k] + .01);
    if (q < .6 || q > 1.7) { ++far; std::printf("    %s: %.3f at 512, %.3f at 1024\n", all[k].name, steep[0][k], steep[1][k]); }
    CHECK(q > .35 && q < 2.8, "%s: %.3f at 512, %.3f at 1024", all[k].name, steep[0][k], steep[1][k]);
  }
  CHECK(far < 8, "%d of %zu change with the size", far, all.size());
}

TEST(surface_files) {
  const std::vector<SurfaceArt>& all = Surfaces();
  for (const SurfaceArt& s : all) {
    const int most = SurfaceSize(s, 4096);
    CHECK((most == 4096) == (s.metres >= 2) && (most == 2048 || most == 4096), "%s: %d texels on %.2f m", s.name, most, s.metres);
    CHECK(SurfaceSize(s, 1024) == 1024, "%s: no larger than asked", s.name);
    CHECK(s.metres / most < .0015, "%s: finer than 1.5 mm", s.name);
  }
  for (const SurfaceArt& s : Sheets()) CHECK(SurfaceSize(s, 4096) == 4096 && SurfaceSize(s, 1024) == 1024, "%s: each leaf in full", s.name);
  CHECK(Fine().size() == all.size() + Sheets().size(), "all that is drawn in full");
  const std::vector<SurfaceFile> f = SurfaceFiles(0, 256);
  CHECK(f.size() == 3, "%zu files", f.size());
  if (f.size() != 3) return;
  const std::string base = std::string("T_YR") + all[0].name, want[3] = {base + ".png", base + "_N.png", base + "_S.png"};
  for (int k = 0; k < 3; ++k) {
    Image back;
    const SurfaceFile& one = f[static_cast<size_t>(k)];
    CHECK(one.name == want[k] && DecodeOwnPng(one.bytes, back) && back.w == 256 && back.h == 256 && back.linear == (k > 0), "%s", one.name.c_str());
  }
  const Image n = FlatNormal(), l = FlatLie();
  CHECK(n.linear && std::abs(n.At(0, 0, 0) - 127.5) < 1 && std::abs(n.At(0, 0, 1) - 127.5) < 1 && n.At(0, 0, 2) == 255, "flat is flat");
  CHECK(l.linear && l.At(0, 0, 0) == 255 && l.At(0, 0, 1) > 128, "and open, and dull");
}

/** The sheets of leaves: the one that comes with the project, and how its leaves lie, all three of a size; and drawn finer they are the same leaves. */
TEST(sheets_of_leaves) {
  const std::vector<SurfaceArt>& all = Sheets();
  for (size_t k = 0; k < all.size(); ++k) {
    const char* n = all[k].name;
    const Image usual = all[k].draw();
    const SurfaceMaps m = DrawSurface(all[k], usual.w), fine = DrawSurface(all[k], usual.w * 2);
    CHECK(m.colour.w == usual.w && m.colour.px == usual.px && m.colour.channels == 4, "%s: the one that comes with the project", n);
    for (const SurfaceMaps* q : {&m, &fine}) {
      const size_t want = static_cast<size_t>(q->colour.w) * q->colour.h * 3;
      CHECK(q->normal.px.size() == want && q->lie.px.size() == want && q->normal.w == q->colour.w && q->lie.h == q->colour.h && q->normal.linear && q->lie.linear, "%s: three pictures of a size", n);
    }
    CHECK(fine.colour.w == 2 * usual.w && fine.colour.h == 2 * usual.h, "%s: twice as fine", n);
    if (fine.colour.w != 2 * usual.w || fine.colour.h != 2 * usual.h) continue;
    double off = 0, cover[2] = {};
    for (int y = 0; y < usual.h; ++y) for (int x = 0; x < usual.w; ++x) {
      double a = 0;
      for (int j = 0; j < 4; ++j) a += fine.colour.At(2 * x + j % 2, 2 * y + j / 2, 3) / 4.0;
      off += std::abs(a - usual.At(x, y, 3)) / 255 / usual.w / usual.h; cover[0] += usual.At(x, y, 3) / 255.0 / usual.w / usual.h; cover[1] += a / 255 / usual.w / usual.h;
    }
    std::printf("    %s: %d by %d covers %.3f, %.3f when drawn finer, %.3f of it elsewhere\n", n, usual.w, usual.h, cover[0], cover[1], off);
    CHECK(off < .2 * cover[0] && std::abs(cover[1] / cover[0] - 1) < .06, "%s: the same leaves", n);
    const std::vector<SurfaceFile> f = SurfaceFiles(static_cast<int>(Surfaces().size() + k), 256);
    CHECK(f.size() == 3, "%s: %zu files", n, f.size());
    Image back;
    for (const SurfaceFile& q : f) CHECK(DecodeOwnPng(q.bytes, back) && back.w == 256 && back.channels == (&q == &f[0] ? 4 : 3) && back.linear == (&q != &f[0]), "%s", q.name.c_str());
  }
}

/** The script that sets the project up in the editor goes by its own list of names. */
TEST(script_knows_every_surface) {
  std::ifstream in(std::string(YR_PROJECT) + "/Content/Python/yr_setup.py");
  std::stringstream text;
  text << in.rdbuf();
  const std::string s = text.str();
  const size_t from = s.find("\nSURFACES = ("), to = s.find(")", from);
  CHECK(from != std::string::npos && to != std::string::npos, "the list is in the script");
  if (from == std::string::npos || to == std::string::npos) return;
  std::vector<std::string> have;
  for (size_t a = s.find('"', from); a < to; a = s.find('"', a + 1)) { const size_t b = s.find('"', a + 1); have.push_back(s.substr(a + 1, b - a - 1)); a = b; }
  const std::vector<SurfaceArt>& all = Fine();
  CHECK(have.size() == all.size(), "%zu names, %zu surfaces", have.size(), all.size());
  for (size_t k = 0; k < have.size() && k < all.size(); ++k) CHECK(have[k] == all[k].name, "%s, %s", have[k].c_str(), all[k].name);
}

/** How much of a coat is gone (LOOSE_CODE in the script, with the script's own numbers): a little of it, most of that where it is damp,
    and next to nothing where a surface asks for its coat to stay. */
TEST(coats_hold_where_it_is_dry) {
  std::ifstream in(std::string(YR_PROJECT) + "/Content/Python/yr_setup.py");
  std::stringstream text;
  text << in.rdbuf();
  const std::string s = text.str();
  const Image wet = Wet();
  const auto Damp = [&](double x, double y, double metres) { // the puddle map laid over so many metres
    const double u = x / metres - std::floor(x / metres), v = y / metres - std::floor(y / metres);
    return wet.At(std::min(wet.w - 1, static_cast<int>(u * wet.w)), std::min(wet.h - 1, static_cast<int>(v * wet.h)), 0) / 255.0;
  };
  struct Q { const char* name; Image img; double repeat, least, most; } all[] = {{"PAINT_COAT", PeelPaint(), kPeelRepeat, .03, .20}, {"RUST_COAT", Metal(), kMetalRepeat, .01, .12}};
  for (const Q& q : all) {
    double least = 0, from = 0, to = 0, ring = 0, luck = 0;
    const size_t at = s.find("\n" + std::string(q.name) + " = ((");
    CHECK(at != std::string::npos, "%s is in the script", q.name);
    if (at == std::string::npos) continue;
    CHECK(std::sscanf(s.c_str() + at + std::string(q.name).size() + 6, "%lf, %lf, %lf, %lf), (%lf", &least, &from, &to, &ring, &luck) == 5, "%s: its numbers", q.name);
    int n = 0, gone = 0, dry = 0, goneDry = 0, kept = 0, worst = 0;
    for (int j = 0; j < 100; ++j) for (int i = 0; i < 100; ++i) { // all of the 25 m after which the damp repeats, a quarter of a metre at a time
      int here = 0;
      for (int b = 0; b < 5; ++b) for (int a = 0; a < 5; ++a) {
        const double x = i * .25 + a * .05 + .013, y = j * .25 + b * .05 + .021, d = Damp(x, y, 25), t = std::min(1.0, std::max(0.0, (d - from) / (to - from)));
        const double loose = least + .92 * t * t * (3 - 2 * t) + (Damp(x, y, 2) - .5) * luck, u = x / q.repeat - std::floor(x / q.repeat), v = y / q.repeat - std::floor(y / q.repeat);
        const double order = q.img.At(std::min(q.img.w - 1, static_cast<int>(u * q.img.w)), std::min(q.img.h - 1, static_cast<int>(v * q.img.h)), 3) / 255.0;
        ++n;
        here += order < loose;
        dry += d < from;
        goneDry += d < from && order < loose;
        kept += order < loose - .6;
      }
      gone += here;
      worst = std::max(worst, here);
    }
    const double of = static_cast<double>(gone) / n, ofDry = static_cast<double>(goneDry) / dry, ofKept = static_cast<double>(kept) / n;
    std::printf("    %s: %.1f %% gone, %.1f %% where it is dry (%.0f %% of it), %.2f %% where it is to stay\n", q.name, of * 100, ofDry * 100, 100.0 * dry / n, ofKept * 100);
    CHECK(of > q.least && of < q.most, "%s: %.3f gone", q.name, of);
    CHECK(ofDry < of * .5 && dry > n / 2, "%s: %.3f gone where it is dry", q.name, ofDry);
    CHECK(ofKept < .02, "%s: %.3f gone where it is to stay", q.name, ofKept);
    CHECK(worst == 25, "%s: nowhere is all of it gone", q.name);
  }
}

/** Two triangles; `u` and `v` are where the picture goes to the right and down. */
static yr::mesh::Buffer Quad(const double n[3], const double right[3], const double down[3], double u, double v) {
  yr::mesh::Buffer b;
  for (int k = 0; k < 4; ++k) {
    const double x = k == 1 || k == 2 ? 1 : 0, y = k > 1 ? 1 : 0;
    for (int c = 0; c < 3; ++c) { b.pos.push_back(static_cast<float>(right[c] * x + down[c] * y)); b.nrm.push_back(static_cast<float>(n[c])); }
    b.uv0.push_back(static_cast<float>(x * u)); b.uv0.push_back(static_cast<float>(y * v));
    b.uv1.push_back(0); b.uv1.push_back(0);
    for (int c = 0; c < 4; ++c) b.col.push_back(1);
  }
  b.idx = {0, 1, 2, 0, 2, 3};
  return b;
}
TEST(which_way_a_picture_runs) {
  const double walls[3][3][3] = {{{0, 0, 1}, {1, 0, 0}, {0, -1, 0}}, {{0, 1, 0}, {0, 0, 1}, {1, 0, 0}}, {{.6, 0, .8}, {.8, 0, -.6}, {0, -1, 0}}};
  for (const auto& w : walls)
    for (const double u : {2., -2.}) for (const double v : {3., -3.}) {
      const std::vector<float> t = yr::mesh::Tangents(Quad(w[0], w[1], w[2], u, v));
      const double su = u > 0 ? 1 : -1, sv = v > 0 ? 1 : -1;
      double off = 0, b[3];
      for (int c = 0; c < 3; ++c) off = std::max(off, std::abs(static_cast<double>(t[static_cast<size_t>(c)]) - w[1][c] * su));
      const double* n = w[0];
      for (int c = 0; c < 3; ++c) { const int d = (c + 1) % 3, e = (c + 2) % 3; b[c] = (n[d] * t[static_cast<size_t>(e)] - n[e] * t[static_cast<size_t>(d)]) * t[3]; }
      double down = 0;
      for (int c = 0; c < 3; ++c) down += b[c] * w[2][c] * sv;
      CHECK(off < 1e-5, "u grows along the tangent (%.6f)", off);
      CHECK(down > .9999, "and v along the third direction (%.4f)", down);
    }
  // where the picture is one point of itself there is no way it runs, but still a direction in the surface
  const std::vector<float> t = yr::mesh::Tangents(Quad(walls[0][0], walls[0][1], walls[0][2], 0, 0));
  CHECK(std::abs(std::hypot(static_cast<double>(t[0]), static_cast<double>(t[1])) - 1) < 1e-5 && std::abs(t[2]) < 1e-5, "%f %f %f", static_cast<double>(t[0]), static_cast<double>(t[1]), static_cast<double>(t[2]));
}

/** What a mesh keeps of where its light comes from foretells how much a slope of the relief gets. */
TEST(light_on_a_slope) {
  using yr::drift::V3;
  using yr::glow::Tone;
  yr::glow::Field f;
  yr::glow::Source lamp;
  lamp.at = {1.2, 2.6, .4}; lamp.along = {.5, 0, 0}; lamp.power = {300, 300, 300};
  f.lamps.push_back(lamp);
  lamp.at = {-3, 2.2, 2}; lamp.power = {120, 90, 40};
  f.lamps.push_back(lamp);
  f.Finish();
  double worst = 0, flat = 0;
  int n = 0;
  for (const V3 up : {V3{0, 1, 0}, V3{1, 0, 0}, V3{0, 0, -1}}) for (int k = 0; k < 12; ++k) {
    const V3 at{-1.5 + .37 * k, .4 + .1 * (k % 5), -1.2 + .31 * ((k * 5) % 12)};
    V3 led{};
    const V3 light = f.Direct(at, up, &led);
    if (Tone(light) < 2) continue;
    const V3 way = yr::mesh::WayOf(led, up, light);
    CHECK(Length(way) <= 1.000001 && std::abs(Dot(way, up)) < 1e-6, "in the surface, and no longer than it can be kept (%.3f)", Length(way));
    if (Length(way) > .99) continue; // cut short: grazing light
    const V3 a = std::abs(up.y) > .5 ? V3{1, 0, 0} : V3{0, 1, 0}, b = Cross(up, a);
    for (int j = 0; j < 8; ++j) {
      const double turn = j * 3.14159265358979 / 4, lean = .12;
      const V3 side = a * std::cos(turn) + b * std::sin(turn), m = up * std::cos(lean) + side * std::sin(lean);
      const double is = Tone(f.Direct(at, m)) / Tone(light), said = std::cos(lean) + yr::mesh::kWayMost * Dot(way, m);
      worst = std::max(worst, std::abs(is - said));
      flat = std::max(flat, std::abs(is - 1));
      ++n;
    }
  }
  std::printf("    %d slopes: the light changes by up to %.2f, foretold to within %.3f\n", n, flat, worst);
  CHECK(n > 100 && flat > .1 && worst < .25 * flat, "%d slopes, %.3f of %.3f", n, worst, flat);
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
