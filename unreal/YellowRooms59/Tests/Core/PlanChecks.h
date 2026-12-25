// Checks every level laid out on a Plan has to pass (YRPlan.h), and the small test runner they use. One test
// program per level includes this once.
#pragma once

#include "Core/YRPlanLight.h"
#include "Core/YRRng.h"

#include <algorithm>
#include <chrono>
#include <ctime>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <queue>
#include <set>
#include <string>
#include <vector>

static int gFails = 0, gChecks = 0;
#define CHECK(cond, ...) do { ++gChecks; if (!(cond)) { ++gFails; std::printf("    FAIL %s:%d: %s  ", __FILE__, __LINE__, #cond); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

struct TestCase { const char* name; std::function<void()> fn; };
static std::vector<TestCase>& Tests() { static std::vector<TestCase> t; return t; }
struct Reg { Reg(const char* n, std::function<void()> f) { Tests().push_back({n, f}); } };
#define TEST(name) static void name(); static Reg reg_##name(#name, name); static void name()

static int RunTests(int argc, char** argv, const char* suite) {
  int run = 0;
  for (const TestCase& t : Tests()) {
    if (argc > 1 && !std::strstr(t.name, argv[1])) continue;
    const int before = gFails;
    ++run;
    t.fn();
    std::printf("[%s] %s\n", gFails == before ? "  OK" : "FAIL", t.name);
    std::fflush(stdout);
  }
  std::printf("%s: %d tests, %d checks, %d failed\n", suite, run, gChecks, gFails);
  return gFails ? 1 : 0;
}

namespace planchecks {
using yr::Rng;
using yr::plan::P2;
using yr::plan::Plan;
using yr::plan::Poly;

constexpr double kPi = 3.14159265358979323846;
constexpr double kBody = 0.32; // the player's radius

inline P2 OpenPoint(const Plan& m, Rng& r, double clear) {
  for (;;) { const P2 q{r.Range(1, m.w - 1), r.Range(1, m.d - 1)}; if (m.FloorAt(q) >= 0 && m.Clear(q, clear + 0.01) >= clear) return q; }
}

/** The highest thing standing right before the wall at `at`, so far each way along it: its height, 0 for nothing. `n`: into the room. */
inline double Before(const Plan& m, P2 at, P2 n, double half, const std::function<double(const yr::plan::Prop&)>& top) {
  const P2 e{-n.z, n.x};
  double most = 0;
  for (const yr::plan::Prop& p : m.props) {
    if (std::abs(p.x - at.x) > 3 || std::abs(p.z - at.z) > 3) continue;
    double t0 = 1e9, t1 = -1e9, out = 1e9;
    for (P2 q : p.Foot()) {
      const double t = (q.x - at.x) * e.x + (q.z - at.z) * e.z, d = (q.x - at.x) * n.x + (q.z - at.z) * n.z;
      t0 = std::min(t0, t);
      t1 = std::max(t1, t);
      out = std::min(out, d);
    }
    if (out > -.1 && out < .3 && t1 > -half && t0 < half) most = std::max(most, top(p));
  }
  return most;
}

/** Every bit of open floor belongs to one visible part of one shape. */
inline void FloorsOnce(const Plan& m, uint32_t seed) {
  Rng r(3);
  int none = 0, twice = 0;
  for (int k = 0; k < 12000; ++k) {
    const P2 q = OpenPoint(m, r, .01);
    int in = 0;
    for (const Poly& p : m.Showing(m.FloorAt(q))) in += yr::plan::Inside(p, q);
    none += in == 0;
    twice += in > 1;
  }
  CHECK(none == 0 && twice == 0, "seed %u: %d points without floor, %d with two", seed, none, twice);
}

/** Walls stand exactly where open floor ends, and rays stop there. */
inline void WallsWhereFloorEnds(const Plan& m, uint32_t seed) {
  int front = 0, behind = 0, tilt = 0;
  for (const yr::plan::Side& s : m.sides) {
    const P2 mid = (s.a + s.b) * .5;
    if (yr::plan::Length(s.b - s.a) < .02) continue;
    if (m.Ray(mid + s.n * .001, s.n, 1) < .02) continue; // a crack one cannot see into
    const double f = m.HeightAt(mid + s.n * .005), b = m.HeightAt(mid - s.n * .005);
    front += std::abs(f - s.y1) > 1e-6 && std::abs(m.HeightAt(mid + s.n * .0005) - s.y1) > 1e-6; // a doorway may end a hair before a wall
    behind += std::abs(b - s.y0) > 1e-6 && std::abs(m.HeightAt(mid - s.n * .0005) - s.y0) > 1e-6;
    tilt += std::abs(yr::plan::Dot(s.n, s.b - s.a)) > 1e-6 || yr::plan::Dot(yr::plan::Left(yr::plan::Unit(s.b - s.a)), s.n) < .999;
  }
  CHECK(front == 0 && behind == 0 && tilt == 0, "seed %u: %d walls without their room, %d without a back, %d turned wrongly", seed, front, behind, tilt);
  Rng r(9);
  int off = 0;
  for (int k = 0; k < 6000; ++k) {
    const P2 q = OpenPoint(m, r, .05);
    const double a = r.Range(0, 2 * kPi);
    const P2 d{std::cos(a), std::sin(a)};
    const double hit = m.Ray(q, d, 30);
    double t = 0;
    while (t < 30 && m.FloorAt(q + d * t) >= 0) t += .004;
    const double gap = t - hit;
    if (gap < -.01) ++off;
    else if (gap > .02 && m.FloorAt(q + d * (hit + 1e-4)) >= 0 && m.Clear(q + d * hit, .1) > .01) ++off;
  }
  CHECK(off == 0, "seed %u: %d rays go through walls or stop short", seed, off);
}

/** Where a person fits, on a grid of 0.1 m, with the furniture in place. */
struct Walk {
  static constexpr double h = .1;
  int nx, nz;
  std::vector<uint8_t> can, got;
  std::vector<int16_t> high; // cm; empty where the whole floor is level
  const Plan& m;
  explicit Walk(const Plan& plan, const std::function<bool(const yr::plan::Prop&)>& flat, const std::vector<double>* floors = nullptr) : nx(static_cast<int>(plan.w / h)), nz(static_cast<int>(plan.d / h)), can(static_cast<size_t>(nx) * nz), got(can.size()), high(floors ? can.size() : 0), m(plan) {
    for (size_t k = 0; k < m.shapes.size(); ++k) if (!m.shapes[k].solid) for (const Poly& p : m.Showing(static_cast<int>(k))) Cells(p, [&](size_t c) { can[c] = 1; if (floors) high[c] = static_cast<int16_t>(std::lround((*floors)[k] * 100)); });
    for (const yr::plan::Side& s : m.sides) if (s.y0 <= 0) Cells(yr::plan::Strip(s.a, s.b, 2 * kBody, kBody), [&](size_t c) { if (can[c] && yr::plan::SegmentDistance({(static_cast<double>(c % static_cast<size_t>(nx)) + .5) * h, (static_cast<double>(c / static_cast<size_t>(nx)) + .5) * h}, s.a, s.b) < kBody) can[c] = 0; });
    for (const yr::plan::Prop& p : m.props) if (!flat(p)) Block(p.Foot(kBody));
    for (const yr::plan::Fold& f : m.folds) Block(yr::plan::Oblong({f.x, f.z}, .8, 2, f.turn));
  }
  void Block(const Poly& p) { Cells(p, [&](size_t c) { can[c] = 0; }); }
  template <class Fn> void Cells(const Poly& p, Fn fn) {
    double x0 = 1e9, z0 = 1e9, x1 = -1e9, z1 = -1e9;
    for (P2 q : p) { x0 = std::min(x0, q.x); x1 = std::max(x1, q.x); z0 = std::min(z0, q.z); z1 = std::max(z1, q.z); }
    for (int j = std::max(0, static_cast<int>(z0 / h)); j <= std::min(nz - 1, static_cast<int>(z1 / h)); ++j)
      for (int i = std::max(0, static_cast<int>(x0 / h)); i <= std::min(nx - 1, static_cast<int>(x1 / h)); ++i)
        if (yr::plan::Inside(p, {(i + .5) * h, (j + .5) * h})) fn(static_cast<size_t>(j) * nx + i);
  }
  int At(P2 q) const { return static_cast<int>(q.z / h) * nx + static_cast<int>(q.x / h); }
  void From(P2 start) {
    std::vector<int> todo{At(start)};
    got[static_cast<size_t>(todo[0])] = 1;
    while (!todo.empty()) {
      const int k = todo.back();
      todo.pop_back();
      for (int d : {-1, 1, -nx, nx}) { const size_t o = static_cast<size_t>(k + d); if (o < can.size() && can[o] && !got[o] && (high.empty() || std::abs(high[o] - high[static_cast<size_t>(k)]) <= 31)) { got[o] = 1; todo.push_back(k + d); } }
    }
  }
  bool Reached(P2 q, double within) const {
    const int e = static_cast<int>(within / h);
    for (int v = -e; v <= e; ++v) for (int u = -e; u <= e; ++u) { const int k = At(q) + v * nx + u; if (k >= 0 && k < nx * nz && got[static_cast<size_t>(k)]) return true; }
    return false;
  }
  double Share() const { long all = 0, in = 0; for (size_t k = 0; k < can.size(); ++k) { all += can[k]; in += got[k]; } return static_cast<double>(in) / static_cast<double>(std::max(1L, all)); }
  /** Out of the partner of each folded passage whose near half has been reached. */
  void ThroughFolds() {
    for (int t = 0; t < 4; ++t)
      for (const yr::plan::Fold& f : m.folds) for (double e : {-1.0, 1.0}) {
        const P2 a = yr::plan::FromFold(f, {e * -.7, 0}), b = yr::plan::FromFold(m.folds[static_cast<size_t>(f.to)], {e * .7, 0});
        if (Reached(a, .3) && !got[static_cast<size_t>(At(b))]) From(b);
      }
  }
};

/** Folded passages come in pairs, show nothing of the outside from their middles, and carry a step over exactly. */
inline void FoldedPassages(const Plan& m, uint32_t seed, size_t count, double apart) {
  CHECK(m.folds.size() >= count && m.folds.size() % 2 == 0, "seed %u: %zu folded passages", seed, m.folds.size());
  int near = 0;
  for (size_t k = 0; k < m.folds.size(); ++k) {
    const yr::plan::Fold& f = m.folds[k];
    CHECK(f.to >= 0 && f.to != static_cast<int>(k) && m.folds[static_cast<size_t>(f.to)].to == static_cast<int>(k), "pairs");
    const yr::plan::Fold& g = m.folds[static_cast<size_t>(f.to)];
    near += std::hypot(f.x - g.x, f.z - g.z) < apart;
    for (double u : {-.5, 0.0, .5}) for (double v : {-.4, 0.0, .4}) for (int a = 0; a < 180; ++a) {
      const P2 q = yr::plan::FromFold(f, {u, v}), d{std::cos(a * kPi / 90), std::sin(a * kPi / 90)};
      const P2 end = yr::plan::ToFold(f, q + d * m.Ray(q, d, 40));
      if (std::abs(end.x) > yr::plan::kFoldTurn + yr::plan::kFoldWidth / 2 + .01 || std::abs(end.z) > yr::plan::kFoldHalfV + .01) { CHECK(false, "seed %u fold %zu is open to the outside at %.2f %.2f", seed, k, end.x, end.z); a = 180; }
    }
    for (double way : {-1.0, 1.0}) {
      const P2 a = yr::plan::FromFold(f, {-.05 * way, .2}), b = yr::plan::FromFold(f, {.05 * way, .2}), see = yr::plan::FromFold(f, {.05 * way + .8, .8});
      yr::plan::Pose p{b.x, b.z, yr::plan::YawOf(see - b)};
      CHECK(m.CrossFold(a, p) == static_cast<int>(k), "crossing");
      const P2 on = yr::plan::ToFold(g, {p.x, p.z}), look = yr::plan::ToFold(g, P2{p.x, p.z} + yr::plan::Facing(p.yaw)) - on;
      CHECK(std::abs(on.x - .05 * way) < 1e-9 && std::abs(on.z - .2) < 1e-9 && std::abs(look.x - .8) < 1e-6 && std::abs(look.z - .6) < 1e-6, "carried to %.3f %.3f looking %.3f %.3f", on.x, on.z, look.x, look.z);
    }
  }
  CHECK(near == 0, "seed %u: %d lead next door", seed, near);
}

/** Each thing is in one chunk, and what can be seen belongs to a chunk that Around names. */
inline void ChunksHoldAll(const Plan& m, uint32_t seed, double far, size_t atMost, int mayMiss = 5) {
  size_t shapes = 0, sides = 0, lamps = 0, props = 0, open = 0;
  for (const yr::plan::Shape& s : m.shapes) open += !s.solid;
  for (const yr::plan::Chunk& c : m.chunks) { shapes += c.shapes.size(); sides += c.sides.size(); lamps += c.lamps.size(); props += c.props.size(); }
  CHECK(shapes == open && sides == m.sides.size() && lamps == m.lamps.size() && props == m.props.size(), "each thing once");
  Rng r(12);
  int missing = 0;
  size_t most = 0;
  double slow = 0;
  for (int t = 0; t < 250; ++t) {
    const P2 q = OpenPoint(m, r, .4);
    const auto t0 = std::chrono::steady_clock::now();
    const std::vector<int> in = m.Around(q, 12, far);
    slow = std::max(slow, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
    most = std::max(most, in.size());
    for (int k = 0; k < 40; ++k) {
      const double a = r.Range(0, 2 * kPi);
      const P2 d{std::cos(a), std::sin(a)};
      const double to = m.Ray(q, d, far);
      const int s = m.FloorAt(q + d * (to * r.Range(.1, .98)));
      missing += s >= 0 && !std::binary_search(in.begin(), in.end(), m.ChunkOf(s));
    }
  }
  std::printf("    seed %u: at most %zu chunks at once, worked out in %.1f ms\n", seed, most, slow);
  CHECK(missing <= mayMiss, "seed %u: %d of 10000 places in view belong to a chunk left out", seed, missing);
  CHECK(most < atMost && slow < 40, "%zu chunks, %.1f ms", most, slow);
}

/** What lamps light: nothing through walls, nothing in view forgotten, and not too many lights at once. */
inline void WhatLampsLight(const Plan& m, double reach, double far, int atMost) {
  yr::plan::LampField field(reach);
  Rng r(21);
  int leaks = 0, unlit = 0, most = 0;
  long sum = 0;
  // a window sends nothing out at its back
  const auto Behind = [&](const yr::plan::Lamp& l, P2 q) { return l.side && yr::plan::Dot(q - P2{l.x, l.z}, {std::cos(l.turn), std::sin(l.turn)}) < .04 * yr::plan::Length(q - P2{l.x, l.z}); };
  double slowGet = 0, slowLook = 0;
  const auto Leaks = [&](int k) {
    const auto t0 = std::chrono::steady_clock::now();
    const yr::plan::LampReach& e = field.Get(m, k);
    slowGet = std::max(slowGet, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
    const P2 at{m.lamps[static_cast<size_t>(k)].x, m.lamps[static_cast<size_t>(k)].z};
    for (int t = 0; t < 12; ++t) {
      const double a = r.Range(0, 2 * kPi), d = r.Range(0, std::max(0.0, e.leakR - .35));
      const P2 q = at + P2{std::cos(a), std::sin(a)} * d;
      leaks += !Behind(m.lamps[static_cast<size_t>(k)], q) && m.FloorAt(q) >= 0 && !m.Sees(at, q) && m.Clear(q, .3) > .12;
    }
  };
  int points = 0;
  for (int places = 0; places < 220; ++places) {
    const P2 eye = OpenPoint(m, r, .4);
    const double yaw = r.Range(-3.1, 3.1);
    std::vector<int> about;
    for (size_t k = 0; k < m.lamps.size(); ++k) if (std::hypot(m.lamps[k].x - eye.x, m.lamps[k].z - eye.z) < far + 5) { about.push_back(static_cast<int>(k)); if (!field.Find(static_cast<int>(k))) Leaks(static_cast<int>(k)); }
    const auto t0 = std::chrono::steady_clock::now();
    field.Look(m, eye, yaw, 1.5708, far);
    slowLook = std::max(slowLook, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
    std::vector<int> left;
    int count = 0;
    for (int k : about) if (field.Lights(*field.Find(k))) ++count; else left.push_back(k);
    most = std::max(most, count);
    sum += count;
    for (int t = 0; t < 60; ++t) {
      const double a = yaw + r.Range(-.78, .78);
      const P2 d = yr::plan::Facing(a), q = eye + d * (m.Ray(eye, d, far - 2) * std::sqrt(r.Range(0, 1)) * .98);
      ++points;
      for (int k : left) { const yr::plan::Lamp& p = m.lamps[static_cast<size_t>(k)]; if (!Behind(p, q) && std::hypot(p.x - q.x, p.z - q.z) < reach - 1 && m.Sees({p.x, p.z}, q)) { ++unlit; break; } }
    }
  }
  std::printf("    at most %d lamps light what is in view, %.1f as a rule; one lamp %.2f ms, a look %.2f ms at most; %d of %d places in view miss a lamp\n", most, sum / 220.0, slowGet, slowLook, unlit, points);
  CHECK(leaks < 20, "%d places are lit through a wall", leaks);
  CHECK(unlit < points / 200, "%d of %d places in view miss a lamp", unlit, points);
  CHECK(most <= atMost, "%d lamps at once", most);
  CHECK(slowGet < 20 && slowLook < 60, "%.1f ms, %.1f ms", slowGet, slowLook);
}

/** From the start one gets to the door, to every place in `places`, through the doorways and to every folded passage; not round the door (`wide` 0: nothing shuts it). `floors`: how high each shape lies, where that differs. */
template <class FlatFn, class Opening>
void CanBeWalked(const Plan& m, uint32_t seed, FlatFn flat, P2 start, P2 door, double turn, double wide, const std::vector<P2>& places, const std::vector<Opening>& openings, const std::vector<double>* floors = nullptr) {
  Walk w(m, flat, floors);
  const P2 in{std::cos(turn), std::sin(turn)};
  if (wide > 0) w.Block(yr::plan::Strip(door - in * .1, door + in * .3, wide)); // shut
  CHECK(w.can[static_cast<size_t>(w.At(start))], "seed %u: the start is blocked", seed);
  w.From(start);
  const double alone = w.Share();
  CHECK(w.Reached(door - in * .8, .3), "seed %u: the door", seed);
  for (P2 q : places) CHECK(w.Reached(q, .3), "seed %u: %.1f %.1f cannot be reached", seed, q.x, q.z);
  CHECK(w.Reached(door + in * 2, .3) == !(wide > 0), "seed %u: there is %s", seed, wide > 0 ? "a way round the door" : "no way on");
  int shut = 0;
  for (const Opening& o : openings) {
    if (w.Reached((o.a + o.b) * .5, .45)) continue;
    if (++shut <= 6) std::printf("      not through: %.2f %.2f, %.2f wide, %.2f long, room %d to %d, clear %.2f %.2f %.2f\n", o.a.x, o.a.z, o.w, yr::plan::Length(o.b - o.a), o.from, o.to, m.Clear(o.a - o.n * .4, 2), m.Clear((o.a + o.b) * .5, 2), m.Clear(o.b + o.n * .4, 2));
  }
  w.ThroughFolds();
  std::printf("    seed %u: %.2f %% of the floor a person fits on can be walked to, %.2f %% without the folded passages; %d of %zu doorways not\n", seed, 100 * w.Share(), 100 * alone, shut, openings.size());
  CHECK(alone > .97 && w.Share() > .98, "seed %u: %.3f, %.3f", seed, alone, w.Share());
  CHECK(shut <= static_cast<int>(openings.size() / 200), "seed %u: %d doorways cannot be gone through", seed, shut);
  int no = 0;
  for (const yr::plan::Fold& f : m.folds) for (double e : {-1.0, 1.0}) no += !w.Reached(yr::plan::FromFold(f, {e * -yr::plan::kFoldMouth + e * .4, -yr::plan::kFoldPitch * e}), .6);
  CHECK(no == 0, "seed %u: %d mouths of folded passages cannot be reached", seed, no);
}

/** Every doorway is open from face to face, wide enough, and none runs into another. */
template <class Opening>
void DoorwaysJoin(const Plan& m, uint32_t seed, const std::vector<Opening>& openings, double least) {
  using namespace yr::plan;
  int off = 0, narrow = 0, cross = 0;
  for (const Opening& o : openings) {
    const P2 e = Left(o.n);
    bool ok = m.FloorAt(o.a - o.n * .1) >= 0 && m.FloorAt(o.b + o.n * .1) >= 0 && Length(o.b - o.a) < 5.2 && Dot(Unit(o.b - o.a), o.n) > .999;
    for (double t = .02; t < 1 && ok; t += .16) for (double s : {-.49, 0.0, .49}) ok = m.FloorAt(o.a + (o.b - o.a) * t + e * (s * o.w)) >= 0;
    off += !ok;
    if (!ok) std::printf("      %.3f %.3f to %.3f %.3f, n %.3f %.3f, %.2f wide; floor %d %d\n", o.a.x, o.a.z, o.b.x, o.b.z, o.n.x, o.n.z, o.w, m.FloorAt(o.a - o.n * .1), m.FloorAt(o.b + o.n * .1));
    narrow += o.w < least;
  }
  CHECK(off == 0 && narrow == 0, "seed %u: %d doorways lead nowhere or are blocked, %d too narrow", seed, off, narrow);
  for (size_t a = 0; a < openings.size(); ++a) for (size_t b = a + 1; b < openings.size(); ++b) {
    const Opening &p = openings[a], &q = openings[b];
    if (std::abs(p.a.x - q.a.x) > 6 || std::abs(p.a.z - q.a.z) > 6) continue;
    cross += Meet(Strip(p.a, p.b, p.w + .2), Strip(q.a, q.b, q.w + .2));
  }
  CHECK(cross == 0, "seed %u: %d doorways run into each other", seed, cross);
}

/** No thing stands in a wall or in another thing. Returns how many there are of each kind. */
template <class FlatFn>
std::vector<int> StandsClear(const Plan& m, uint32_t seed, FlatFn flat, int kindsOfThings) {
  const int nx = static_cast<int>(m.w / 4) + 1, nz = static_cast<int>(m.d / 4) + 1;
  int through = 0, on = 0;
  std::vector<int> kinds(static_cast<size_t>(kindsOfThings), 0);
  std::vector<std::vector<int>> bins(static_cast<size_t>(nx) * static_cast<size_t>(nz));
  for (size_t k = 0; k < m.props.size(); ++k) {
    const yr::plan::Prop& p = m.props[k];
    ++kinds[static_cast<size_t>(p.kind)];
    if (flat(p)) continue;
    for (P2 q : p.Foot(-.02)) through += m.FloorAt(q) < 0;
    through += m.FloorAt({p.x, p.z}) < 0 || p.h > m.HeightAt({p.x, p.z}) - .3;
    const int i = static_cast<int>(p.x / 4), j = static_cast<int>(p.z / 4);
    for (int dj = -1; dj <= 1; ++dj) for (int di = -1; di <= 1; ++di) {
      if (i + di < 0 || i + di >= nx || j + dj < 0 || j + dj >= nz) continue;
      for (int o : bins[static_cast<size_t>((j + dj) * nx + i + di)]) on += yr::plan::Meet(p.Foot(-.01), m.props[static_cast<size_t>(o)].Foot(-.01));
    }
    bins[static_cast<size_t>(j * nx + i)].push_back(static_cast<int>(k));
  }
  CHECK(through == 0 && on == 0, "seed %u: %d corners in walls, %d things inside others", seed, through, on);
  return kinds;
}

/** Flat on a wall: open floor before all of it, wall behind, and the room is high enough. */
inline bool FlatOnWall(const Plan& m, P2 at, P2 n, double half, double y1) {
  const P2 e = yr::plan::Left(n);
  for (double t : {-half, 0.0, half}) if (m.FloorAt(at + e * t + n * .05) < 0 || m.FloorAt(at + e * t - n * .02) >= 0 || m.HeightAt(at + e * t + n * .05) < y1 + .05) return false;
  return true;
}
struct OnAWall { P2 at, n; double half, y0 = 0, y1 = 9; };
/** How many of these hang over one another. */
inline int Overlapping(std::vector<OnAWall> on) {
  int over = 0;
  double most = 0;
  for (const OnAWall& o : on) most = std::max(most, o.half);
  std::sort(on.begin(), on.end(), [](const OnAWall& a, const OnAWall& b) { return a.at.x < b.at.x; });
  for (size_t a = 0; a < on.size(); ++a) for (size_t b = a + 1; b < on.size() && on[b].at.x - on[a].at.x < on[a].half + most; ++b)
    over += yr::plan::Length(on[a].at - on[b].at) < on[a].half + on[b].half && on[a].y0 < on[b].y1 && on[b].y0 < on[a].y1 && yr::plan::Dot(on[a].n, on[b].n) > .99 && std::abs(yr::plan::Dot(on[a].at - on[b].at, on[a].n)) < .05;
  return over;
}

} // namespace planchecks
