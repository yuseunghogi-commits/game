// Tests for Level 0.5 (YRDrift): its blocks, how one moves among them with any of six directions as down, the pictures
// in pieces, the light, and that everything can be reached.
#include "PlanChecks.h"

#include "Core/YRDrift.h"
#include "Core/YRDriftLight.h"
#include "Core/YRDriftWalk.h"

#include <array>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <functional>
#include <set>
#include <thread>
#include <atomic>
#include <vector>

using namespace yr::drift;
using yr::Rng;

static void OnThreads(int n, const std::function<void(int)>& job) {
  std::atomic<int> next{0};
  std::vector<std::thread> t;
  for (int k = 0; k < 4; ++k) t.emplace_back([&] { for (int i; (i = next++) < n;) job(i); });
  for (std::thread& x : t) x.join();
}
/** The game's own map and another. */
static const std::vector<Map>& Samples() {
  static std::vector<Map> all;
  if (!all.empty()) return all;
  all.resize(2);
  const uint32_t seeds[] = {20190512u, 7u};
  for (size_t k = 0; k < 2; ++k) CHECK(Build(all[k], seeds[k]), "level, seed %u", seeds[k]);
  return all;
}
static V3 FloorOf(const Room& r) { V3 p = r.b.Mid(); const int a = AxisOf(r.down); p[a] = (r.down & 1) ? r.b.lo[a] : r.b.hi[a]; return p; }

TEST(large_and_varied) {
  for (const Map& m : Samples()) {
    int kinds[4] = {}, districts[kDistricts] = {}, yellow = 0, hollow = 0, floors[kDirs] = {}, lit = 0;
    double volume = 0, largest = 0;
    V3 lo{1e9, 1e9, 1e9}, hi{-1e9, -1e9, -1e9};
    for (const Block& b : m.blocks) {
      ++kinds[static_cast<int>(b.kind)]; ++districts[b.district];
      const V3 s = b.b.Size();
      volume += s.x * s.y * s.z; largest = std::max(largest, std::max(s.x, std::max(s.y, s.z)));
      for (int a = 0; a < 3; ++a) { lo[a] = std::min(lo[a], b.b.lo[a]); hi[a] = std::max(hi[a], b.b.hi[a]); }
    }
    for (const Room& r : m.rooms) { yellow += r.yellow; hollow += r.hollow; if (r.yellow) ++floors[r.down]; }
    for (const Lamp& l : m.lamps) lit += l.lumens > 0;
    std::printf("    seed %u: %zu blocks (%d hollow, the largest %.0f m) in %.0f x %.0f x %.0f m, %d cells in them, %d yellow rooms with floors %d %d %d %d %d %d, %zu lamps, %zu facets, %zu places of light, %zu solids, %zu sheets\n", m.seed,
                m.blocks.size(), kinds[2], largest, hi.x - lo.x, hi.z - lo.z, hi.y - lo.y, hollow, yellow, floors[0], floors[1], floors[2], floors[3], floors[4], floors[5], m.lamps.size(), m.facets.size(), m.light.size(), m.solids.size(), m.sheets.size());
    CHECK(m.blocks.size() > 450 && kinds[2] >= 18 && hollow > 1500 && yellow > 700, "how much there is");
    CHECK(largest > 28 && hi.x - lo.x > 370 && hi.z - lo.z > 370 && hi.y - lo.y > 95, "how large it is");
    for (int d = 0; d < kDistricts; ++d) CHECK(districts[d] > 25, "%s: %d blocks", DistrictName(d), districts[d]);
    for (int d = 0; d < kDirs; ++d) CHECK(floors[d] > 25, "yellow rooms on every side: %d", floors[d]);
    CHECK(lit > 500 && m.light.size() < 1400000 && m.solids.size() < 20000, "what it costs");
  }
}

TEST(blocks_keep_apart) {
  for (const Map& m : Samples()) {
    int close = 0;
    for (size_t i = 0; i < m.blocks.size(); ++i)
      for (size_t k = i + 1; k < m.blocks.size(); ++k) close += Meet(m.blocks[i].b, m.blocks[k].b, 0.75);
    CHECK(close == 0, "%d pairs of blocks touch", close);
    // the pieces of the pictures hang in free air, in pieces and whole
    for (const Picture& p : m.pictures)
      for (const Shard& s : p.shards)
        for (double q : {s.far, 1.0}) {
          const Box3 b = Grown(PlacedAt(p, s.whole, q), -0.02);
          bool clear = true;
          if (b.lo.x < b.hi.x && b.lo.y < b.hi.y && b.lo.z < b.hi.z) m.solidTree.Near(b, [&](int i) { clear = clear && !Meet(m.solids[static_cast<size_t>(i)].b, b); return clear; });
          CHECK(clear, "seed %u: a piece of picture %d (%.2f times off) is in something", m.seed, static_cast<int>(p.kind), q);
        }
  }
}

TEST(surfaces_close_the_solids) {
  // from outside every solid, a ray meets a facet exactly where it meets a solid
  const Map& m = Samples()[0];
  std::vector<Box3> flat;
  for (const Facet& f : m.facets) flat.push_back(Grown(Round(f.o, f.At(f.w, f.h)), 1e-4));
  Tree t;
  t.Build(flat);
  Rng r(5);
  int rays = 0, wrong = 0, decor = 0;
  while (rays < 60000) {
    V3 o{r.Range(-190, 190), r.Range(-58, 58), r.Range(-190, 190)};
    if (rays % 2) { const Room& q = r.Pick(m.rooms); o = q.b.lo + V3{q.b.Size().x * r.Range(.1, .9), q.b.Size().y * r.Range(.1, .9), q.b.Size().z * r.Range(.1, .9)}; }
    if (!m.Free(Box3{o, o + V3{1e-6, 1e-6, 1e-6}})) continue;
    const V3 d = Unit({r.Range(-1, 1), r.Range(-1, 1), r.Range(-1, 1)});
    ++rays;
    double solid = 0, seen = 80;
    m.Ray(o, d, 80, &solid);
    t.Along(o, d, &seen, [&](int i) {
      const Facet& f = m.facets[static_cast<size_t>(i)];
      const double n = Dot(d, DirOf(f.dir));
      if (std::fabs(n) < 1e-9) return true;
      const double q = Dot(f.o - o, DirOf(f.dir)) / n;
      if (q <= 1e-9 || q >= seen) return true;
      const V3 p = o + d * q - f.o;
      const double a = Dot(p, DirOf(f.u)), b = Dot(p, DirOf(f.v));
      if (a < -1e-4 || b < -1e-4 || a > f.w + 1e-4 || b > f.h + 1e-4) return true;
      // the back of a facet is never seen
      if (n > 0) { return true; }
      seen = q;
      return true;
    });
    if (seen < solid - 0.03) ++decor; // lamps, skirtings and the like stop no one
    else if (std::fabs(seen - solid) > 0.03) ++wrong;
  }
  std::printf("    %d rays: %d on things that stop nobody, %d through a gap\n", rays, decor, wrong);
  CHECK(wrong < 12 && decor < rays / 12, "%d gaps", wrong);
}

TEST(no_slits_between_surfaces) {
  // right beside every edge of a facet the surface goes on, unless there the solid ends or another one stands on it:
  // the mist is bright, and a slit of a few millimetres would draw a dotted line in a dark room
  for (const Map& m : Samples()) {
    std::vector<Box3> flat;
    for (const Facet& f : m.facets) flat.push_back(Grown(Round(f.o, f.At(f.w, f.h)), 1e-5));
    Tree t;
    t.Build(flat);
    int asked = 0, slits = 0;
    Rng r(9);
    for (const Facet& f : m.facets) {
      const V3 n = DirOf(f.dir), u = DirOf(f.u), v = DirOf(f.v);
      const double a = r.Range(0.05, 0.95) * f.w, b = r.Range(0.05, 0.95) * f.h, off = 0.0015;
      for (const V3& p : {f.o + u * a - v * off, f.o + u * a + v * (f.h + off), f.o + v * b - u * off, f.o + v * b + u * (f.w + off)}) {
        const V3 over = p + n * 0.15, under = p - n * 0.0012, bit{2e-4, 2e-4, 2e-4};
        if (!m.Free(Grown(Round(p + n * 0.0012, over), 2e-4)) || m.Free(Box3{under - bit, under + bit})) continue;
        ++asked;
        bool there = false;
        t.Near(Grown(Round(under, over), 2e-4), [&](int i) {
          const Facet& g = m.facets[static_cast<size_t>(i)];
          const V3 q = p - g.o; // a skirting or a lamp before it will do as well
          there = there || (g.dir == f.dir && Dot(q, DirOf(g.u)) > -1e-4 && Dot(q, DirOf(g.v)) > -1e-4 && Dot(q, DirOf(g.u)) < g.w + 1e-4 && Dot(q, DirOf(g.v)) < g.h + 1e-4);
          return !there;
        });
        if (there) continue;
        // or a chair's leg stands there: looked at from a little way off, on eight sides
        bool through = false;
        for (int k = 0; k < 8 && !through; ++k) {
          const double turn = (k + 0.37) * 0.7853981634, rise = 0.35 + 0.07 * k;
          const V3 way = Unit((u * std::cos(turn) + v * std::sin(turn)) * std::sqrt(1 - rise * rise) + n * rise), from = p + way * 0.13;
          if (!m.Free(Box3{from - bit, from + bit})) continue;
          bool met = false;
          double far = 0.134;
          t.Along(from, way * -1.0, &far, [&](int q) {
            const Facet& g = m.facets[static_cast<size_t>(q)];
            const double c = -Dot(way, DirOf(g.dir));
            if (c >= -1e-9) return true;
            const double l = Dot(g.o - from, DirOf(g.dir)) / c;
            const V3 at = from - way * l - g.o;
            met = met || (l > 0 && l < far && Dot(at, DirOf(g.u)) > -1e-4 && Dot(at, DirOf(g.v)) > -1e-4 && Dot(at, DirOf(g.u)) < g.w + 1e-4 && Dot(at, DirOf(g.v)) < g.h + 1e-4);
            return true;
          });
          through = !met;
        }
        if (through && slits++ < 3) std::printf("    slit at (%.4f, %.4f, %.4f), dir %d, look %d\n", p.x, p.y, p.z, f.dir, static_cast<int>(f.look));
      }
    }
    std::printf("    %d edges asked, %d slits\n", asked, slits);
    // the few left lie in the very corner of two skirtings, a hair from where three surfaces meet
    CHECK(asked > 20000 && slits * 5000 < asked, "%d slits of %d", slits, asked);
  }
}

TEST(chairs_stand_and_look_like_chairs) {
  // four legs on something, whichever way that is, and orange all round: not papered with the wall behind them
  for (const Map& m : Samples()) {
    std::vector<Box3> flat;
    for (const Facet& f : m.facets) flat.push_back(Grown(Round(f.o, f.At(f.w, f.h)), 1e-5));
    Tree t;
    t.Build(flat);
    int afloat = 0, papered = 0, sides = 0;
    for (const Frame& f : m.chairs) {
      double at = 0;
      if (m.Ray(f.At(0, 0.3, 0), DirOf(Opposite(f.y)), 0.6, &at) < 0 || std::fabs(at - 0.3) > 0.03) { if (afloat++ < 3) std::printf("    afloat at (%.2f, %.2f, %.2f), up %d\n", f.o.x, f.o.y, f.o.z, f.y); }
      const Box3 seat = Grown(Round(f.At(-0.22, 0.44, -0.22), f.At(0.22, 0.49, 0.22)), 1e-3);
      t.Near(seat, [&](int i) {
        const Facet& g = m.facets[static_cast<size_t>(i)];
        const Box3 b = Round(g.o, g.At(g.w, g.h));
        const V3 c = b.Mid();
        if (g.look == Look::Steel || !Meet(Box3{c, c}, seat) || !Meet(Grown(b, 1e-3), seat) || b.lo.x < seat.lo.x || b.lo.y < seat.lo.y || b.lo.z < seat.lo.z || b.hi.x > seat.hi.x || b.hi.y > seat.hi.y || b.hi.z > seat.hi.z) return true;
        ++sides;
        papered += g.look != Look::Seat;
        return true;
      });
    }
    const int seats = static_cast<int>(m.chairs.size());
    std::printf("    %d chairs, %d of them on nothing; %d faces of their seats, %d with the wrong covering\n", seats, afloat, sides, papered);
    CHECK(seats > 200 && sides > 5 * seats && afloat == 0 && papered == 0, "%d afloat, %d papered", afloat, papered);
  }
}

TEST(textures_lie_right) {
  for (const Map& m : Samples())
    for (const std::vector<Facet>* list : {&m.facets, &m.shardFacets})
      for (const Facet& f : *list) {
        CHECK(AxisOf(f.tu) != AxisOf(f.dir) && AxisOf(f.tv) != AxisOf(f.dir) && AxisOf(f.tu) != AxisOf(f.tv), "a texture runs along its surface");
        CHECK(CrossDir(f.tu, f.tv) == f.dir, "and is never mirrored");
        CHECK(f.w > 4e-4 && f.h > 4e-4 && f.w < 12.1 && f.h < 12.1, "%.3f x %.3f", f.w, f.h);
      }
}

// ------------------------------------------------------------------ moving
/** A cube of blocks to walk about on. */
static Map Bench(std::vector<Box3> boxes) {
  Map m;
  for (const Box3& b : boxes) { Solid s; s.b = b; m.solids.push_back(s); }
  m.solidTree.Build(boxes);
  return m;
}
static double Run(Walker& w, const Map& m, const Wish& i, double s, const std::function<bool()>& stop = {}) {
  for (int k = 0; k < static_cast<int>(s * 60); ++k) { Wish j = i; w.Step(m, j, 1 / 60.0); if (stop && stop()) return (k + 1) / 60.0; }
  return s;
}
static void Settle(Walker& w, const Map& m) { Run(w, m, Wish(), 3); }
/** Look at a point and leap. */
static bool LeapAt(Walker& w, const Map& m, V3 to, double most = 25) {
  const V3 up = DirOf(Opposite(w.down));
  const V3 d = Unit(to - w.at);
  const double s = Dot(d, up);
  const V3 flat = d - up * s;
  if (Length(flat) > 0.02) w.heading = Unit(flat);
  w.lift = std::asin(std::max(-1.0, std::min(1.0, s)));
  Wish i; i.jump = true;
  Run(w, m, i, 0.4);
  Run(w, m, Wish(), most, [&] { return w.landed; });
  return w.mode == Mode::Standing;
}

TEST(hops_and_leaps) {
  const Map m = Bench({{{-10, -2, -10}, {10, 0, 10}}, {{-10, 14, -10}, {10, 16, 10}}, {{18, -2, -10}, {20, 12, 10}}});
  Walker w;
  w.Put({{0, 0, 0}, kDown, 0});
  CHECK(std::fabs(w.Eye().y - kEye) < 1e-6 && w.Forward().x > .999, "standing: eye at %.2f", w.Eye().y);
  Wish i; i.jump = true;
  Run(w, m, i, 0.1);
  double top = 0;
  const double t = Run(w, m, Wish(), 5, [&] { top = std::max(top, w.at.y - 0.9); return w.landed; });
  std::printf("    a hop: %.2f m high, %.2f s\n", top, t);
  CHECK(top > 1.4 && top < 1.65 && t > 1.8 && t < 2.3 && w.down == kDown, "a hop");
  Settle(w, m);
  CHECK(LeapAt(w, m, {1, 14, 0}) && w.down == kUp && std::fabs(w.at.y - 13.1) < .02, "up to the ceiling: down %d, y %.2f", w.down, w.at.y);
  Settle(w, m);
  CHECK(w.Settled() && std::fabs(w.Eye().y - (14 - kEye)) < .02 && w.Up().y < -.8, "and one stands there upside down");
  CHECK(LeapAt(w, m, {18, 6, 0}) && w.down == 0 && std::fabs(w.at.x - 17.1) < .02, "across to the wall: down %d, x %.2f", w.down, w.at.x);
  Settle(w, m);
  CHECK(LeapAt(w, m, {5, 0, 2}) && w.down == kDown, "and back to the floor");
  // the view never jumps, whatever happens to the floor
  Settle(w, m);
  V3 e = w.Eye(), f = w.Forward();
  double move = 0, turn = 0;
  w.lift = 1.4; Run(w, m, Wish(), .1); e = w.Eye(); f = w.Forward();
  Wish j; j.jump = true;
  for (int k = 0; k < 600; ++k) {
    w.Step(m, k < 20 ? j : Wish(), 1 / 60.0);
    move = std::max(move, Length(w.Eye() - e)); turn = std::max(turn, std::acos(std::min(1.0, Dot(f, w.Forward()))));
    e = w.Eye(); f = w.Forward();
  }
  std::printf("    the view while the floor changes: at most %.3f m and %.1f degrees a frame\n", move, turn * 57.3);
  CHECK(w.down == kUp && move < 0.16 && turn < 0.16, "%.3f m, %.3f", move, turn);
}

TEST(round_every_edge) {
  const Map m = Bench({{{-3, -3, -3}, {3, 3, 3}}});
  for (int up = 0; up < kDirs; ++up)
    for (int turn = 0; turn < 4; ++turn) {
      Walker w;
      Pose3 p; p.down = Opposite(up); p.feet = DirOf(up) * 3; p.yaw = turn * 1.5707963267948966 + .3;
      w.Put(p);
      Wish i; i.ahead = 1; i.run = turn % 2;
      std::set<int> floors;
      double off = 0;
      for (int k = 0; k < 60 * 30; ++k) {
        w.Step(m, i, 1 / 60.0);
        if (w.mode == Mode::Standing) floors.insert(w.down);
        CHECK(w.mode == Mode::Standing, "up %d turn %d: fell off after %.1f s", up, turn, k / 60.0);
        const V3 a = w.at;
        off = std::max(off, std::max(std::fabs(a.x), std::max(std::fabs(a.y), std::fabs(a.z))));
      }
      CHECK(floors.size() >= 4 && off < 3.95, "up %d turn %d: %zu faces, %.2f", up, turn, floors.size(), off);
      // carefully, one stays on this side
      w.Put(p);
      i.careful = true;
      Run(w, m, i, 20);
      CHECK(w.down == p.down, "careful: stops at the edge");
    }
  // a thin plate: over to its other side
  const Map plate = Bench({{{-3, 0, -3}, {3, .2, 3}}});
  Walker w;
  w.Put({{0, .2, 0}, kDown, 0});
  Wish i; i.ahead = 1;
  Run(w, plate, i, 5);
  CHECK(w.down == kUp && w.mode == Mode::Standing && std::fabs(w.at.y + .9) < .02, "a plate has two sides: down %d", w.down);
}

TEST(stairs_walls_and_holes) {
  std::vector<Box3> b{{{-10, -2, -10}, {4, 0, 10}}};
  for (int k = 0; k < 8; ++k) b.push_back({{4 + .3 * k, -2, -2}, {4 + .3 * (k + 1), .17 * (k + 1), 2}});
  b.push_back({{6.4, -2, -2}, {12, 1.36, 2}});
  b.push_back({{12, -2, -2}, {12.2, 5, 2}});
  const Map m = Bench(b);
  Walker w;
  w.Put({{0, 0, 0}, kDown, 0});
  Wish i; i.ahead = 1;
  Run(w, m, i, 12);
  CHECK(std::fabs(w.at.y - 2.26) < .02 && std::fabs(w.at.x + .28 - 12) < .02, "up the stairs, to the wall: %.2f, %.2f", w.at.x, w.at.y);
  w.heading = {-1, 0, 0};
  Run(w, m, i, 9);
  CHECK(std::fabs(w.at.y - .9) < .02 && w.down == kDown, "and down again: %.2f", w.at.y);
  // through a hole to the floor below, not round its edge
  const Map holed = Bench({{{-5, -.4, -5}, {0, 0, 5}}, {{1.4, -.4, -5}, {5, 0, 5}}, {{-5, -3.4, -5}, {5, -3, 5}}});
  w.Put({{-2, 0, 0}, kDown, 0});
  Run(w, holed, i, 4);
  CHECK(w.down == kDown && w.at.y < -2, "down the hole: %.2f", w.at.y);
}

TEST(nobody_is_lost) {
  // people who do as they please, for five minutes each
  const Map& m = Samples()[0];
  const int n = 32;
  struct Out { double aloft = 0, far = 0; int inWall = 0, bodyIn = 0, landed = 0, leapt = 0; std::set<int> floors; };
  std::vector<Out> out(static_cast<size_t>(n));
  OnThreads(n, [&](int k) {
    Out& o = out[static_cast<size_t>(k)];
    Rng r(static_cast<uint32_t>(k) * 91 + 3);
    Walker w;
    w.Put(m.start);
    Wish i;
    double left = 0;
    const auto In = [&](V3 p) { bool in = false; m.solidTree.Near(Box3{p, p}, [&](int s) { in = in || m.solids[static_cast<size_t>(s)].b.Has(p, -.02); return !in; }); return in; };
    for (int f = 0; f < 60 * 300; ++f) {
      if (left <= 0) {
        left = r.Range(.3, 2.5);
        i = Wish(); i.ahead = r.Chance(.75) ? 1 : 0; i.side = r.Chance(.2) ? r.Range(-1, 1) : 0; i.run = r.Chance(.6); i.jump = r.Chance(.45); i.careful = r.Chance(.1);
        i.turn = r.Range(-1.2, 1.2) / 60 / left; i.lift = (r.Range(-.7, 1) - w.lift) / 60 / left;
      }
      left -= 1 / 60.0;
      w.Step(m, i, 1 / 60.0);
      CHECK(std::isfinite(w.at.x + w.at.y + w.at.z + w.vel.x + w.Eye().x + w.Forward().y), "a number got lost");
      o.aloft = std::max(o.aloft, w.aloft); o.landed += w.landed; o.leapt += w.leapt; o.floors.insert(w.down);
      o.inWall += In(w.Eye()); o.bodyIn += In(w.at);
      o.far = std::max(o.far, std::max(std::fabs(w.at.x), std::fabs(w.at.z)));
      CHECK(std::fabs(Length(w.Forward()) - 1) < 1e-3 && std::fabs(Dot(w.Forward(), w.Up())) < 1e-3, "the view stays square");
    }
  });
  Out all;
  size_t floors = 9;
  for (const Out& o : out) { all.aloft = std::max(all.aloft, o.aloft); all.far = std::max(all.far, o.far); all.inWall += o.inWall; all.bodyIn += o.bodyIn; all.landed += o.landed; all.leapt += o.leapt; floors = std::min(floors, o.floors.size()); }
  std::printf("    %d people, %d minutes: %d leaps, %d landings; the longest in the air %.0f s, the farthest out %.0f m, eye in a wall %d frames\n", n, n * 5, all.leapt, all.landed, all.aloft, all.far, all.inWall);
  CHECK(all.inWall == 0 && all.bodyIn == 0, "in a wall: eye %d, body %d", all.inWall, all.bodyIn);
  CHECK(all.aloft < 60 && all.far < 240 && floors >= 3, "aloft %.0f s, out %.0f m", all.aloft, all.far);
}

TEST(every_cell_can_be_reached) {
  // the air a drawn-up body fits through joins every cell of the hollow blocks with the outside
  for (const Map& m : Samples()) {
    std::vector<int> hollow;
    for (size_t k = 0; k < m.blocks.size(); ++k) if (m.blocks[k].kind == BlockKind::Hollow) hollow.push_back(static_cast<int>(k));
    std::atomic<int> missed{0}, cells{0};
    OnThreads(static_cast<int>(hollow.size()), [&](int h) {
      const int b = hollow[static_cast<size_t>(h)];
      const Box3 a = Grown(m.blocks[static_cast<size_t>(b)].b, 1.2);
      const double e = 0.3;
      const V3 s = a.Size();
      const int nx = static_cast<int>(s.x / e), ny = static_cast<int>(s.y / e), nz = static_cast<int>(s.z / e);
      const auto Id = [&](int x, int y, int z) { return (static_cast<size_t>(z) * static_cast<size_t>(ny) + static_cast<size_t>(y)) * static_cast<size_t>(nx) + static_cast<size_t>(x); };
      const auto At = [&](int x, int y, int z) { return a.lo + V3{(x + .5) * e, (y + .5) * e, (z + .5) * e}; };
      std::vector<char> been(Id(nx - 1, ny - 1, nz - 1) + 1, 0);
      std::vector<std::array<int, 3>> todo{{0, 0, 0}};
      been[0] = 1;
      while (!todo.empty()) {
        const auto c = todo.back(); todo.pop_back();
        for (int d = 0; d < kDirs; ++d) {
          std::array<int, 3> o = c;
          o[static_cast<size_t>(AxisOf(d))] += (d & 1) ? -1 : 1;
          if (o[0] < 0 || o[1] < 0 || o[2] < 0 || o[0] >= nx || o[1] >= ny || o[2] >= nz || been[Id(o[0], o[1], o[2])]) continue;
          const V3 p = At(o[0], o[1], o[2]);
          if (!m.Free(Box3{p - V3{.28, .28, .28}, p + V3{.28, .28, .28}})) continue;
          been[Id(o[0], o[1], o[2])] = 1;
          todo.push_back(o);
        }
      }
      for (const Room& r : m.rooms) {
        if (r.block != b || !r.hollow) continue;
        ++cells;
        bool some = false;
        for (int x = 0; x < nx && !some; ++x) {
          const double px = a.lo.x + (x + .5) * e;
          if (px < r.b.lo.x || px > r.b.hi.x) continue;
          for (int y = 0; y < ny && !some; ++y) for (int z = 0; z < nz && !some; ++z) if (been[Id(x, y, z)] && r.b.Has(At(x, y, z))) some = true;
        }
        missed += !some;
      }
    });
    std::printf("    seed %u: %d cells, %d closed off\n", m.seed, cells.load(), missed.load());
    CHECK(missed == 0, "seed %u: %d cells closed off", m.seed, missed.load());
  }
}

TEST(yellow_rooms_can_be_stood_in) {
  for (const Map& m : Samples()) {
    int n = 0, no = 0, tall = 0, roomsOnFaces = 0, shut = 0;
    for (const Room& r : m.rooms) {
      if (!r.yellow) continue;
      ++n;
      const V3 p = FloorOf(r);
      bool ok = false, floor = false;
      const Frame f = StandingOn(p, Opposite(r.down));
      for (double x : {0., .6, -.6, .98, -.98}) for (double z : {0., .6, -.6, .98, -.98}) {
        const V3 q = f.At(x, 0.9, z);
        const double t = FloorBelow(m, q, r.down, 1.3);
        Box3 b = Round(f.At(x - .28, .32, z - .28), f.At(x + .28, 1.8, z + .28));
        floor = floor || t > .5;
        ok = ok || (t > .5 && m.Free(b));
      }
      if (r.hollow && !floor) { ++tall; continue; } // the upper half of a room two cells high
      no += !ok;
      if (!r.hollow) {
        ++roomsOnFaces;
        // out of it: some way at breast height goes three metres past its walls
        bool out = false;
        for (int k = 0; k < 96 && !out; ++k) for (double h : {0.5, 1.2, 1.9}) {
          const double a = k * 6.2831853 / 96;
          const V3 d = DirOf(f.x) * std::cos(a) + DirOf(f.z) * std::sin(a);
          out = out || m.Ray(f.At(0, h, 0), d, 9) < 0 || !r.b.Has(f.At(0, h, 0) + d * 5, .3);
        }
        shut += !out;
      }
    }
    std::printf("    seed %u: %d yellow rooms, %d on the faces of blocks; %d are the upper half of a high one; %d with nowhere to stand, %d without a way out\n", m.seed, n, roomsOnFaces, tall, no, shut);
    CHECK(no == 0 && tall < n / 15 && shut == 0 && roomsOnFaces > 250, "seed %u", m.seed);
  }
}

// ------------------------------------------------------------------ the pictures
/** Which piece one sees along a ray of a picture's view, with its pieces so far off (whole: 1). */
static int SeenPiece(const Picture& p, V3 eye, V3 d, bool whole) {
  double far = 1e9;
  int hit = -1;
  const V3 inv{1 / Tree::Nudge(d.x), 1 / Tree::Nudge(d.y), 1 / Tree::Nudge(d.z)};
  for (size_t i = 0; i < p.shards.size(); ++i) {
    const double t = Tree::Enter(PlacedAt(p, p.shards[i].whole, whole ? 1 : p.shards[i].far), eye, inv, far);
    if (t >= 0 && t < far) { far = t; hit = static_cast<int>(i); }
  }
  return hit;
}
/** What a piece looks like: two pieces of the same wall are the same thing. */
static int LooksLike(const Picture& p, int i) { return i < 0 ? -1 : static_cast<int>(p.shards[static_cast<size_t>(i)].look[4]); }

TEST(whole_from_one_spot_only) {
  for (const Map& m : Samples()) {
    CHECK(m.pictures.size() == 3 && m.arrival >= 0 && m.practice >= 0 && m.wayOut >= 0, "three pictures");
    CHECK(m.WayOut().eye.y == kDown, "at the way out one stands upside down");
    for (const Picture& p : m.pictures) {
      const auto Same = [&](V3 off) {
        int same = 0, n = 0;
        for (int x = -60; x <= 60; ++x) for (int y = -40; y <= 40; ++y) {
          const V3 d = Unit(p.Forward() + DirOf(p.eye.x) * (x * .0135) + DirOf(p.eye.y) * (y * .0135));
          const int b = SeenPiece(p, p.eye.o, d, true);
          if (b < 0) continue;
          // the same way of looking from beside the spot
          const V3 e = p.eye.At(off.x, off.y, off.z);
          ++n;
          same += LooksLike(p, SeenPiece(p, e, d, false)) == LooksLike(p, b);
        }
        return 100.0 * same / n;
      };
      const double here = Same({0, 0, 0}), near = Same({.15, 0, .1}), beside = Same({1.2, 0, .4}), far = Same({-2.5, 0, 1});
      std::printf("    seed %u picture %d: %zu pieces, %.1f to %.1f m off; as it should be %.1f%% from the spot, %.1f%% a step beside it, %.1f%% and %.1f%% farther\n", m.seed, static_cast<int>(p.kind), p.shards.size(),
                  Length(PlacedAt(p, p.shards[0].whole, p.shards[0].far).Mid() - p.eye.o), Length(p.room.Size()), here, near, beside, far);
      CHECK(here > 98.5 && near > 75, "picture %d: %.1f%% whole", static_cast<int>(p.kind), here);
      if (p.kind != PictureKind::Arrival) CHECK(beside < 90 && far < 80, "picture %d in pieces: %.1f%% %.1f%%", static_cast<int>(p.kind), beside, far);
    }
  }
}

TEST(it_sets_for_who_stands_there) {
  Map m = Samples()[0];
  for (int which : {m.practice, m.wayOut}) {
    const Picture p = m.pictures[static_cast<size_t>(which)];
    Walker w;
    Pose3 q; q.down = Opposite(p.eye.y); q.feet = p.eye.At(0, -kEye, 0);
    const Frame f = StandingOn(q.feet, p.eye.y);
    q.yaw = std::atan2(Dot(p.Forward(), DirOf(f.z)), Dot(p.Forward(), DirOf(f.x)));
    // two metres off: nothing, however long
    const auto Watch = [&](V3 off, double turned, double s) {
      Pose3 a = q; a.feet = p.eye.At(off.x, -kEye, off.z); a.yaw += turned;
      w.Put(a);
      Gaze g; int set = -1;
      for (int k = 0; k < static_cast<int>(s * 60) && set < 0; ++k) { w.Step(m, Wish(), 1 / 60.0); g.Step(m, w, 1 / 60.0); set = g.set; }
      return set;
    };
    CHECK(Watch({1.0, 0, 0}, 0, 6) < 0 && Watch({0, 0, .6}, 0, 6) < 0 && Watch({0, 0, 0}, .6, 6) < 0, "not from beside it, nor looking elsewhere");
    CHECK(Watch({.1, 0, .1}, .05, 1.0) < 0, "nor at a glance");
    CHECK(Watch({.1, 0, .1}, .05, 4) == which, "but for who stands there and looks");
    Gaze g;
    for (int k = 0; k < 60 * 3; ++k) { w.Step(m, Wish(), 1 / 60.0); g.Step(m, w, 1 / 60.0); }
    CHECK(m.pictures[static_cast<size_t>(which)].set >= 1, "it is whole");
  }
  // and then there is a way through it
  Walker w;
  const Picture& p = m.WayOut();
  Pose3 q; q.down = Opposite(p.eye.y); q.feet = p.eye.At(.1, -kEye, .1);
  const Frame f = StandingOn(q.feet, p.eye.y);
  q.yaw = std::atan2(Dot(p.Forward(), DirOf(f.z)), Dot(p.Forward(), DirOf(f.x)));
  w.Put(q);
  Wish i; i.ahead = 1;
  const double t = Run(w, m, i, 9, [&] { return IsPast(p, w.Eye()); });
  std::printf("    through the doorway in %.1f s\n", t);
  CHECK(t < 8.5 && w.down == q.down, "stuck %.2f m on", -Dot(w.at - p.eye.o, DirOf(p.eye.z)));
}

/** From one floor to another until the way out: what a person who knows the way would do. */
static bool Travel(const Map& m, std::vector<Pose3>& way, double& seconds) {
  const Picture& p = m.WayOut();
  const V3 goal = p.eye.At(.2, -kEye, .6);
  Rng r(17);
  Walker w;
  w.Put(m.start);
  Wish i; i.ahead = 1; i.run = true;
  seconds = Run(w, m, i, 8, [&] { return w.landed && w.at.y < -1.5; });
  std::set<int> been;
  way.push_back(w.Where());
  for (int step = 0; step < 90; ++step) {
    Run(w, m, Wish(), 1.5); seconds += 1.5;
    if (w.down == Opposite(p.eye.y) && Length(w.at + DirOf(w.down) * .9 - goal) < 12) {
      // the last metres on foot
      for (int k = 0; k < 60 * 25; ++k) {
        const V3 to = goal - (w.at + DirOf(w.down) * .9);
        if (Length(to) < .15) return true;
        w.heading = Unit(to - DirOf(w.down) * Dot(to, DirOf(w.down)));
        Wish j; j.ahead = 1;
        w.Step(m, j, 1 / 60.0); seconds += 1 / 60.0;
      }
      return false;
    }
    if (AxisOf(w.down) != AxisOf(p.eye.y) && Length(w.at - goal) < 14) {
      // on one of its sides: round the edge
      Walker round = w;
      round.heading = DirOf(p.eye.y);
      const double t = Run(round, m, i, 8, [&] { return round.turned; });
      if (round.mode == Mode::Standing && round.down == Opposite(p.eye.y)) { w = round; seconds += t; continue; }
    }
    const V3 up = DirOf(Opposite(w.down));
    double best = 1e9; V3 to; int on = -1;
    for (size_t k = 0; k < m.blocks.size(); ++k) {
      const Box3& b = m.blocks[k].b;
      if (Length(b.Mid() - w.at) > 70) continue;
      for (int d = 0; d < kDirs; ++d) {
        if (been.count(static_cast<int>(k) * 6 + d)) continue;
        for (int t = 0; t < 4; ++t) {
          V3 q{r.Range(b.lo.x + .4, b.hi.x - .4), r.Range(b.lo.y + .4, b.hi.y - .4), r.Range(b.lo.z + .4, b.hi.z - .4)};
          q[AxisOf(d)] = (d & 1) ? b.lo[AxisOf(d)] : b.hi[AxisOf(d)];
          const V3 v = q - w.at;
          const double l = Length(v);
          if (l < 3 || Dot(v, DirOf(d)) > -.15 * l || Dot(v, up) < .16 * l) continue;
          double score = Length(q - goal) + .15 * l;
          if (Length(q - goal) < 12 && d != p.eye.y) score += 14;
          if (score >= best) continue;
          double hit = 0;
          m.Ray(w.at, v * (1 / l), l + 1, &hit);
          if (std::fabs(hit - l) > .3) continue;
          // with a body, not a line
          bool clear = true;
          for (double s = 1; s < l - 1.2 && clear; s += .5) { const V3 c = w.at + v * (s / l); clear = m.Free(Box3{c - V3{.33, .33, .33}, c + V3{.33, .33, .33}}); }
          if (!clear) continue;
          best = score; to = q; on = static_cast<int>(k) * 6 + d;
        }
      }
    }
    if (on < 0) return false;
    been.insert(on);
    if (!LeapAt(w, m, to)) return false;
    seconds += Length(to - way.back().feet) / 4 + 1;
    way.push_back(w.Where());
  }
  return false;
}
TEST(the_way_can_be_travelled) {
  for (const Map& m : Samples()) {
    std::vector<Pose3> way;
    double s = 0;
    const bool there = Travel(m, way, s);
    double length = 0;
    for (size_t k = 1; k < way.size(); ++k) length += Length(way[k].feet - way[k - 1].feet);
    std::printf("    seed %u: %zu leaps, %.0f m, %.1f minutes for who knows the way; the way out is %.0f m off in a straight line\n", m.seed, way.size() - 1, length, s / 60, Length(m.WayOut().eye.o - m.start.feet));
    CHECK(there, "seed %u: stranded after %zu leaps, %.0f m from it", m.seed, way.size() - 1, Length(way.back().feet - m.WayOut().eye.o));
    CHECK(Length(m.WayOut().eye.o - m.start.feet) > 230, "far enough");
  }
}

TEST(sheets_drift_to_the_way_out) {
  for (const Map& m : Samples()) {
    CHECK(m.sheets.size() > 300, "%zu sheets", m.sheets.size());
    const V3 door = m.WayOut().eye.At(0, 0, -5);
    int near = 0;
    for (const Sheet& s : m.sheets) {
      CHECK(Dot(Unit(s.to - s.from), Unit(door - s.from)) > .995, "towards it");
      CHECK(Length(s.to - s.from) / s.period < .3, "slowly");
      near += Length(s.from - m.start.feet) < 60;
      Leaf last = LeafAt(s, 0);
      for (double t = 0; t < 200; t += .1) {
        const Leaf l = LeafAt(s, t);
        CHECK(Length(l.at - last.at) < .1 || l.size < .15, "no jumps while it can be seen");
        CHECK(std::fabs(Dot(l.u, l.v)) < 1e-6, "flat");
        last = l;
      }
    }
    CHECK(near > 12, "%d of them near where one arrives", near);
  }
}

TEST(light_everywhere) {
  Map m = Samples()[0];
  const auto t = std::chrono::steady_clock::now();
  BakeLight(m, OnThreads);
  const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count();
  double lamps = 0, yellow = 0, blue = 0, out = 0; int ny = 0, nb = 0, no = 0, dark = 0;
  for (const V3& l : m.light) CHECK(std::isfinite(l.x + l.y + l.z) && l.x >= 0 && l.x < 2000, "%.1f", l.x);
  for (const Facet& f : m.facets) {
    const V3 l = LightOn(m, f, f.w / 2, f.h / 2);
    if (f.look == Look::Paper) { yellow += l.y; ++ny; } else if (f.indoors && (f.look == Look::Blue || f.look == Look::Navy)) { blue += l.y; ++nb; } else if (!f.indoors) { out += l.y; ++no; }
    dark += l.y < 1.5;
  }
  for (const Lamp& l : m.lamps) lamps += l.lumens;
  std::printf("    %.1f s on four threads for %zu places; %.0f lumens; on average %.0f cd/m2 on wallpaper, %.0f in blue passages, %.0f outside; %d of %zu surfaces almost dark\n", s, m.light.size(), lamps, yellow / ny, blue / nb, out / no, dark, m.facets.size());
  CHECK(dark == 0 && yellow / ny > 10 && blue / nb > 4 && out / no > 10, "bright enough");
  // nothing changes it but the map
  Map again = Samples()[0];
  BakeLight(again, OnThreads);
  double diff = 0;
  for (size_t k = 0; k < m.light.size(); ++k) diff = std::max(diff, Length(m.light[k] - again.light[k]));
  CHECK(diff == 0, "the same again: %.6f", diff);
}

TEST(the_same_every_time) {
  const Map& m = Samples()[0];
  Map again;
  const auto t = std::chrono::steady_clock::now();
  CHECK(Build(again, m.seed), "again");
  const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count();
  bool same = again.solids.size() == m.solids.size() && again.facets.size() == m.facets.size() && again.lamps.size() == m.lamps.size() && again.sheets.size() == m.sheets.size();
  for (size_t k = 0; same && k < m.facets.size(); ++k) same = again.facets[k].o.x == m.facets[k].o.x && again.facets[k].w == m.facets[k].w && again.facets[k].look == m.facets[k].look;
  CHECK(same && PrintOf(again) == PrintOf(m) && PrintOf(m) != PrintOf(Samples()[1]), "two builds of one seed differ");
  std::printf("    %.2f s\n", s);
  CHECK(s < 4, "%.1f s", s);
}
TEST(other_seeds) {
  for (uint32_t seed : {1u, 2u, 99u, 1234567u, 31u, 4242u}) {
    Map m;
    CHECK(Build(m, seed), "seed %u", seed);
    std::vector<Pose3> way; double s = 0;
    CHECK(Travel(m, way, s), "seed %u: stranded after %zu leaps", seed, way.size() - 1);
  }
}

int main(int argc, char** argv) { return RunTests(argc, argv, "yr_level05_tests"); }
