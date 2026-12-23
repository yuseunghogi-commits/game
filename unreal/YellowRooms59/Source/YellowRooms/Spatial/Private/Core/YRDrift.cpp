#include "Core/YRDrift.h"
#include "Core/YRDriftLight.h"

#include "YRDriftKit.h"

#include <algorithm>
#include <array>

namespace yr {
namespace drift {

namespace {

constexpr double kWall = 0.16, kHigh = 2.75, kLid = 0.12;
constexpr double kPitch = 3.0, kInner = 2.6, kThick = kPitch - kInner; // cells of the hollow blocks

/** Along one of the axes of a frame. */
constexpr int kX = 0, kNX = 1, kY = 2, kNY = 3, kZ = 4, kNZ = 5;

class Maker {
public:
  Maker(Map& m, uint32_t seed) : map(m), kit(m), r(Hash(seed, 505)) {}

  Map& map;
  Kit kit;
  Rng r;
  std::vector<Box3> taken; // blocks with what stands on them, and places kept clear
  std::vector<Box3> outsides;

  bool Clear(const Box3& b, double gap) const {
    for (const Box3& t : taken) if (Meet(t, b, gap)) return false;
    return true;
  }
  bool Within(const Box3& b) const {
    const V3 m = b.Mid();
    const double R = map.size.half - 3, far = std::hypot(std::max(std::fabs(b.lo.x), std::fabs(b.hi.x)), std::max(std::fabs(b.lo.z), std::fabs(b.hi.z)));
    const double q = std::hypot(m.x, m.z) / R, high = map.size.halfHigh * (1 - 0.38 * q * q);
    return far < R + 8 && b.lo.y > -high && b.hi.y < high;
  }
  Box3 Sized(V3 mid, V3 s) const { return {mid - s * 0.5, mid + s * 0.5}; }

  int AddBlock(const Box3& b, BlockKind kind, Look look, bool solid = true) {
    Block k;
    k.b = b; k.kind = kind; k.look = look; k.district = map.DistrictAt(b.Mid());
    map.blocks.push_back(k);
    taken.push_back(b);
    if (solid) kit.Add(b, look);
    return static_cast<int>(map.blocks.size()) - 1;
  }
  Look Carpet() { return r.Chance(0.72) ? Look::Blue : Look::Navy; }

  // ---------------------------------------------------------------- things
  static void Leg(Brick& k, const Frame& f) { k.body = false; k.indoors = true; k.look[f.y] = Look::None; k.look[Opposite(f.y)] = Look::None; }
  void Chair(const Frame& f, bool body = true) {
    // f stands on the floor in the middle of the chair and looks the way it faces (-z)
    map.chairs.push_back(f);
    for (double x : {-0.20, 0.17}) for (double z : {-0.20, 0.17}) { Brick& k = kit.Add(f, {x, 0, z}, {x + 0.03, 0.44, z + 0.03}, Look::Steel); Leg(k, f); }
    Brick& s = kit.Add(f, {-0.22, 0.44, -0.22}, {0.22, 0.49, 0.22}, Look::Seat); s.ground = false; s.body = body; s.indoors = true;
    Brick& b = kit.Add(f, {-0.22, 0.58, 0.17}, {0.22, 0.90, 0.21}, Look::Seat); b.ground = false; b.body = body; b.indoors = true;
    for (double x : {-0.20, 0.17}) { Brick& k = kit.Add(f, {x, 0.49, 0.175}, {x + 0.03, 0.60, 0.20}, Look::Steel); Leg(k, f); }
  }
  void Table(const Frame& f, double w, double d) {
    Brick& t = kit.Add(f, {-w / 2, 0.70, -d / 2}, {w / 2, 0.74, d / 2}, Look::Wood); t.ground = false; t.indoors = true;
    for (double x : {-w / 2 + 0.05, w / 2 - 0.09}) for (double z : {-d / 2 + 0.05, d / 2 - 0.09}) { Brick& k = kit.Add(f, {x, 0, z}, {x + 0.04, 0.70, z + 0.04}, Look::Steel); Leg(k, f); }
  }
  void Cabinet(const Frame& f, double w, double h, Look look) {
    // its back on +z
    Brick& c = kit.Add(f, {-w / 2, 0, -0.45}, {w / 2, h, 0}, look); c.ground = false; c.indoors = true;
    const int doors = w > 0.7 ? 2 : 1;
    for (int k = 0; k < doors; ++k) {
      const double a = -w / 2 + 0.02 + k * (w / doors), b = a + w / doors - 0.04;
      Brick& d = kit.Add(f, {a, 0.06, -0.462}, {b, h - 0.03, -0.45}, look); d.body = false; d.shade = 1.12f; d.indoors = true; d.look[Along(f, kZ)] = Look::None;
      Brick& p = kit.Add(f, {k ? a + 0.03 : b - 0.05, h * 0.5, -0.478}, {k ? a + 0.05 : b - 0.03, h * 0.5 + 0.12, -0.462}, Look::Steel); p.body = false; p.indoors = true;
    }
  }

  // ---------------------------------------------------------------- pieces of yellow rooms on a face
  struct Run { bool alongX = true; double at = 0, a = 0, b = 0; };
  struct Gap { double a = 0, b = 0, high = kHigh; };
  /** A wall of a yellow room. `low`: from here on only so high (it is torn). */
  void Wall(const Frame& f, const Run& w, std::vector<Gap> gaps, double tornFrom = 1e9, double tornHigh = 1.2) {
    auto Part = [&](double a, double b, double y0, double y1) {
      if (b - a < 0.02 || y1 - y0 < 0.02) return;
      const V3 p = w.alongX ? V3{a, y0, w.at - kWall / 2} : V3{w.at - kWall / 2, y0, a}, q = w.alongX ? V3{b, y1, w.at + kWall / 2} : V3{w.at + kWall / 2, y1, b};
      Brick& k = kit.Add(f, p, q, Look::Paper);
      k.indoors = true;
      if (y0 < 0.01 && b - a > 0.1)
        for (int side = 0; side < 2; ++side) {
          const double e = w.at + (side ? kWall / 2 : -kWall / 2), o = e + (side ? 0.014 : -0.014);
          Brick& s = kit.Add(f, w.alongX ? V3{a, 0, e} : V3{e, 0, a}, w.alongX ? V3{b, 0.10, o} : V3{o, 0.10, b}, Look::White);
          s.body = false; s.indoors = true;
          s.look[Along(f, kNY)] = Look::None;
          s.look[Along(f, w.alongX ? (side ? kNZ : kZ) : (side ? kNX : kX))] = Look::None;
          s.look[Along(f, w.alongX ? kX : kZ)] = Look::None; s.look[Along(f, w.alongX ? kNX : kNZ)] = Look::None;
        }
    };
    auto Up = [&](double a, double b) { // a stretch, torn or not
      if (tornFrom >= b) Part(a, b, 0, kHigh);
      else if (tornFrom <= a) Part(a, b, 0, tornHigh);
      else { Part(a, tornFrom, 0, kHigh); Part(tornFrom, b, 0, tornHigh); }
    };
    std::sort(gaps.begin(), gaps.end(), [](const Gap& p, const Gap& q) { return p.a < q.a; });
    double x = w.a;
    for (const Gap& g : gaps) {
      if (g.a > x) Up(x, g.a);
      if (g.high < kHigh - 0.05 && g.b < tornFrom) Part(g.a, g.b, g.high, kHigh);
      x = std::max(x, g.b);
    }
    if (x < w.b) Up(x, w.b);
  }
  Gap Door(double a, double b) {
    const double wide = std::min(b - a - 0.5, r.Chance(0.7) ? r.Range(0.95, 1.3) : r.Range(1.5, 2.4));
    const double at = r.Range(a + 0.25, b - 0.25 - wide);
    return {at, at + wide, r.Chance(0.6) ? 2.1 : kHigh};
  }
  /** Rooms on the rectangle [0, w] x [0, d] of a frame that stands on a face. */
  void Cluster(const Frame& f, double w, double d, int block) {
    std::vector<Rect2> todo{{0, 0, w, d}}, rooms;
    std::vector<Run> inner;
    while (!todo.empty()) {
      const Rect2 q = todo.back(); todo.pop_back();
      const double x = q.u1 - q.u0, z = q.v1 - q.v0;
      const bool alongX = x < z; // the wall across the longer side
      const double most = std::max(x, z);
      if (most < 5.4 || (most < 8.5 && r.Chance(0.3))) { rooms.push_back(q); continue; }
      const double at = r.Range(0.34, 0.66) * most;
      if (alongX) { inner.push_back({true, q.v0 + at, q.u0, q.u1}); todo.push_back({q.u0, q.v0, q.u1, q.v0 + at}); todo.push_back({q.u0, q.v0 + at, q.u1, q.v1}); }
      else { inner.push_back({false, q.u0 + at, q.v0, q.v1}); todo.push_back({q.u0, q.v0, q.u0 + at, q.v1}); todo.push_back({q.u0 + at, q.v0, q.u1, q.v1}); }
    }
    kit.Cover(f, {0, 0, 0}, {w, 0, d}, kY, Look::Carpet);
    for (const Run& k : inner) {
      std::vector<Gap> g{Door(k.a, k.b)};
      if (k.b - k.a > 7 && r.Chance(0.5)) g.push_back(Door(k.a, k.b));
      const double low = r.Range(0.5, 1.7), from = r.Chance(0.12) ? r.Range(k.a + 1, k.b) : 1e9;
      Wall(f, k, g, from, low);
    }
    const Run outer[4] = {{true, 0, -kWall / 2, w + kWall / 2}, {true, d, -kWall / 2, w + kWall / 2}, {false, 0, 0, d}, {false, w, 0, d}};
    const int without = r.Int(6); // often one side is gone
    for (int k = 0; k < 4; ++k) {
      if (k == without) continue;
      std::vector<Gap> g{Door(outer[k].a, outer[k].b)};
      const bool torn = r.Chance(0.4);
      const double low = r.Chance(0.3) ? 0.0 : r.Range(0.4, 1.9), from = torn ? r.Range(outer[k].a + 1.2, outer[k].b) : 1e9;
      Wall(f, outer[k], g, from, low);
    }
    for (const Rect2& q : rooms) {
      const double x = q.u1 - q.u0, z = q.v1 - q.v0, cx = (q.u0 + q.u1) / 2, cz = (q.v0 + q.v1) / 2;
      Room room;
      room.b = Round(f.At(q.u0 + kWall / 2, 0, q.v0 + kWall / 2), f.At(q.u1 - kWall / 2, kHigh, q.v1 - kWall / 2));
      room.block = block; room.down = Opposite(f.y); room.yellow = true;
      map.rooms.push_back(room);
      if (r.Chance(0.66)) {
        Brick& lid = kit.Add(f, {q.u0 - kWall / 2, kHigh, q.v0 - kWall / 2}, {q.u1 + kWall / 2, kHigh + kLid, q.v1 + kWall / 2}, Look::White);
        lid.look[Along(f, kNY)] = Look::Tiles;
        lid.look[f.y] = Look::Screed;
        lid.indoors = true;
        const bool dead = r.Chance(0.14), wide = x > z;
        const int n = std::max(1, static_cast<int>(std::lround(std::max(x, z) / 3.4)));
        for (int k = 0; k < n; ++k) {
          const double t = (k + 0.5) / n;
          const double px = wide ? q.u0 + t * x : cx, pz = wide ? cz : q.v0 + t * z;
          kit.Panel(f.At(std::round(px / 0.6) * 0.6, kHigh, std::round(pz / 0.6) * 0.6), Along(f, kNY), Along(f, wide ? kX : kZ), 1.2, 0.6, dead ? 0 : r.Range(2300, 3300));
        }
      }
      // a few things left in it
      if (x > 2.6 && z > 2.6) {
        if (r.Chance(0.45)) { const double atV = cz + r.Range(-0.5, 0.5), atU = cx + r.Range(-0.5, 0.5); Frame g = f.Moved(atU, 0, atV); for (int t = r.Int(4); t > 0; --t) g = g.Turned(); Chair(g); }
        if (r.Chance(0.22) && x > 3.4 && z > 3.4) {
          Frame g = f.Moved(cx + 0.9, 0, cz - 0.7);
          Table(g, 1.4, 0.7);
          Chair(g.Moved(0.1, 0, 0.62));
        }
        if (r.Chance(0.25)) {
          const Look of = r.Chance(0.5) ? Look::Steel : Look::Wood;
          const double high = r.Range(1.1, 1.9), wide = r.Chance(0.5) ? 0.9 : 0.5;
          Cabinet(f.Moved(q.u0 + 0.75, 0, q.v1 - kWall / 2 - 0.02), wide, high, of);
        }
      }
    }
  }
  /** Rooms on one face of a block, if there is space over it. Keeps `edge` clear along its rim. */
  bool Furnish(int block, int face, double edge) {
    const Box3 b = map.blocks[static_cast<size_t>(block)].b;
    const int a = AxisOf(face);
    V3 corner = b.lo;
    corner[a] = (face & 1) ? b.lo[a] : b.hi[a];
    Frame f = StandingOn(corner, face);
    // turn it until its x and z both run into the face
    for (int k = 0; k < 4; ++k) { if (!(f.x & 1) && !(f.z & 1)) break; f = f.Turned(); }
    if ((f.x & 1) || (f.z & 1)) {
      // left-handed on this side: start from the opposite corner of one axis
      const int back = (f.x & 1) ? AxisOf(f.x) : AxisOf(f.z);
      f.o[back] = b.hi[back];
    }
    const V3 s = b.Size();
    const double w = s[AxisOf(f.x)] - 2 * edge, d = s[AxisOf(f.z)] - 2 * edge;
    if (w < 3.2 || d < 3.2) return false;
    const double cw = w < 6 ? w : r.Range(std::max(4.5, w * 0.55), w), cd = d < 6 ? d : r.Range(std::max(4.5, d * 0.55), d);
    const double v0 = edge + r.Range(0, d - cd), u0 = edge + r.Range(0, w - cw);
    f = f.Moved(u0, 0, v0);
    const Box3 air = Round(f.At(-0.2, 0.05, -0.2), f.At(cw + 0.2, kHigh + kLid + 2.0, cd + 0.2));
    if (!Clear(air, 0)) return false;
    taken.push_back(Round(f.At(-0.2, 0, -0.2), f.At(cw + 0.2, kHigh + kLid, cd + 0.2)));
    Cluster(f, cw, cd, block);
    return true;
  }

  // ---------------------------------------------------------------- hollow blocks: a maze in all three dimensions
  void Hollow(const Box3& b, int n0, int n1, int n2, int block, Look look) {
    const int n[3] = {n0, n1, n2};
    const int count = n0 * n1 * n2;
    auto Id = [&](int x, int y, int z) { return (z * n1 + y) * n0 + x; };
    std::vector<char> open(static_cast<size_t>(count), 0);
    std::vector<int> hall(static_cast<size_t>(count), -1), yellow(static_cast<size_t>(count), -1);
    auto Step = [&](const int c[3], int dir, int o[3]) { for (int a = 0; a < 3; ++a) o[a] = c[a]; o[AxisOf(dir)] += (dir & 1) ? -1 : 1; const int a = AxisOf(dir); return o[a] >= 0 && o[a] < n[a]; };
    // how each cell is joined to the next one along +x, +y, +z: 0 not, 1 all of the wall is gone, 2 + d a doorway whose foot is towards d
    std::vector<std::array<int, 3>> way(static_cast<size_t>(count), std::array<int, 3>{0, 0, 0});
    auto Join = [&](const int c[3], int dir, int how) {
      int o[3]; Step(c, dir, o);
      const int* from = (dir & 1) ? o : c;
      way[static_cast<size_t>(Id(from[0], from[1], from[2]))][static_cast<size_t>(AxisOf(dir))] = how;
    };
    auto Doorway = [&](int dir) { // a doorway for whoever has one of the four sides for a floor; most often for the usual one
      if (AxisOf(dir) != 1 && r.Chance(0.5)) return 2 + kDown;
      int d = r.Int(4), k = 0;
      for (k = 0; k < kDirs; ++k) if (AxisOf(k) != AxisOf(dir) && d-- == 0) break;
      return 2 + k;
    };
    // open cells: a walk that likes to go on straight, from the middle
    struct At { int c[3]; int dir; };
    std::vector<At> stack{{{n0 / 2, n1 / 2, n2 / 2}, 0}};
    open[static_cast<size_t>(Id(n0 / 2, n1 / 2, n2 / 2))] = 1;
    int made = 1;
    const int wanted = static_cast<int>(count * r.Range(0.52, 0.66));
    while (!stack.empty() && made < wanted) {
      const At t = stack.back();
      std::vector<int> dirs;
      for (int d = 0; d < kDirs; ++d) { int o[3]; if (Step(t.c, d, o) && !open[static_cast<size_t>(Id(o[0], o[1], o[2]))]) dirs.push_back(d); }
      if (dirs.empty()) { stack.pop_back(); continue; }
      int d = r.Pick(dirs);
      if (r.Chance(0.4) && std::find(dirs.begin(), dirs.end(), t.dir) != dirs.end()) d = t.dir;
      At next; Step(t.c, d, next.c); next.dir = d;
      open[static_cast<size_t>(Id(next.c[0], next.c[1], next.c[2]))] = 1;
      Join(t.c, d, r.Chance(0.46) ? 1 : Doorway(d));
      ++made;
      if (r.Chance(0.12)) stack.insert(stack.begin(), next); else stack.push_back(next);
      if (r.Chance(0.1)) std::swap(stack[static_cast<size_t>(r.Int(static_cast<int>(stack.size())))], stack.back());
    }
    // halls: a few places where several cells are one
    const int halls = 1 + count / 90;
    for (int h = 0; h < halls; ++h) {
      const int s[3] = {std::min(n0, 2), std::min(n1, r.Chance(0.5) ? 2 : 1), std::min(n2, 2 + r.Int(2))};
      const int o[3] = {r.Int(n0 - s[0] + 1), r.Int(n1 - s[1] + 1), r.Int(n2 - s[2] + 1)};
      bool some = false, clash = false;
      for (int x = 0; x < s[0]; ++x) for (int y = 0; y < s[1]; ++y) for (int z = 0; z < s[2]; ++z) { const size_t i = static_cast<size_t>(Id(o[0] + x, o[1] + y, o[2] + z)); some = some || open[i]; clash = clash || hall[i] >= 0; }
      if (!some || clash) continue;
      for (int x = 0; x < s[0]; ++x) for (int y = 0; y < s[1]; ++y) for (int z = 0; z < s[2]; ++z) {
        const int c[3] = {o[0] + x, o[1] + y, o[2] + z};
        const size_t i = static_cast<size_t>(Id(c[0], c[1], c[2]));
        open[i] = 1; hall[i] = h;
        if (x + 1 < s[0]) Join(c, kX, 1);
        if (y + 1 < s[1]) Join(c, kY, 1);
        if (z + 1 < s[2]) Join(c, kZ, 1);
      }
    }
    // more ways than one
    for (int x = 0; x < n0; ++x) for (int y = 0; y < n1; ++y) for (int z = 0; z < n2; ++z) {
      const int c[3] = {x, y, z};
      if (!open[static_cast<size_t>(Id(x, y, z))]) continue;
      for (int d : {kX, kY, kZ}) {
        int o[3];
        if (!Step(c, d, o) || !open[static_cast<size_t>(Id(o[0], o[1], o[2]))]) continue;
        int& w = way[static_cast<size_t>(Id(x, y, z))][static_cast<size_t>(AxisOf(d))];
        if (!w && r.Chance(0.16)) w = Doorway(d);
      }
    }
    // yellow rooms among the cells: groups that share a floor
    const int groups = 1 + count / 60;
    std::vector<int> floorOf;
    for (int g = 0; g < groups; ++g) {
      int c[3] = {r.Int(n0), r.Int(n1), r.Int(n2)};
      const int down = r.Chance(0.45) ? kDown : r.Int(kDirs);
      floorOf.push_back(down);
      for (int k = 0, t = 0; k < 7 && t < 60; ++t) {
        const size_t i = static_cast<size_t>(Id(c[0], c[1], c[2]));
        if (open[i] && yellow[i] < 0) { yellow[i] = g; ++k; }
        std::vector<int> dirs;
        for (int d = 0; d < kDirs; ++d) {
          int o[3];
          if (AxisOf(d) == AxisOf(down) || !Step(c, d, o)) continue;
          const int* from = (d & 1) ? o : c;
          if (way[static_cast<size_t>(Id(from[0], from[1], from[2]))][static_cast<size_t>(AxisOf(d))]) dirs.push_back(d);
        }
        if (dirs.empty()) { if (k) break; for (int a = 0; a < 3; ++a) c[a] = r.Int(n[a]); continue; }
        int o[3]; Step(c, r.Pick(dirs), o);
        for (int a = 0; a < 3; ++a) c[a] = o[a];
      }
    }
    // the ways in from outside, some on every side
    std::vector<std::array<int, kDirs>> out(static_cast<size_t>(count), std::array<int, kDirs>{0, 0, 0, 0, 0, 0});
    for (int d = 0; d < kDirs; ++d) {
      std::vector<std::array<int, 3>> rim;
      for (int x = 0; x < n0; ++x) for (int y = 0; y < n1; ++y) for (int z = 0; z < n2; ++z) {
        const int c[3] = {x, y, z}; int o[3];
        if (!Step(c, d, o) && open[static_cast<size_t>(Id(x, y, z))]) rim.push_back({x, y, z});
      }
      if (rim.empty()) continue;
      const int k = 1 + static_cast<int>(rim.size()) / 9;
      for (int i = 0; i < k; ++i) { const auto& c = r.Pick(rim); out[static_cast<size_t>(Id(c[0], c[1], c[2]))][static_cast<size_t>(d)] = r.Chance(0.55) ? 1 : Doorway(d); }
    }
    // the mass: walls, posts and closed cells
    std::vector<Box3> mass;
    auto Line = [&](int a, int i) { return b.lo[a] + (i >> 1) * kPitch + ((i & 1) ? kThick : 0); };
    auto OpenAt = [&](int x, int y, int z) { return x >= 0 && y >= 0 && z >= 0 && x < n0 && y < n1 && z < n2 && open[static_cast<size_t>(Id(x, y, z))]; };
    auto HallAt = [&](int x, int y, int z) { return OpenAt(x, y, z) ? hall[static_cast<size_t>(Id(x, y, z))] : -1; };
    for (int x = 0; x <= 2 * n0; ++x) for (int y = 0; y <= 2 * n1; ++y) for (int z = 0; z <= 2 * n2; ++z) {
      const int i[3] = {x, y, z};
      Box3 q;
      for (int a = 0; a < 3; ++a) { q.lo[a] = Line(a, i[a]); q.hi[a] = Line(a, i[a] + 1); }
      const int even = !(x & 1) + !(y & 1) + !(z & 1);
      if (even == 0) { if (!OpenAt(x / 2, y / 2, z / 2)) mass.push_back(q); continue; }
      if (even == 1) {
        const int a = !(x & 1) ? 0 : !(y & 1) ? 1 : 2;
        int c[3] = {x / 2, y / 2, z / 2}, o[3] = {x / 2, y / 2, z / 2};
        c[a] -= 1; // the cell before the wall
        int how = 0;
        if (c[a] < 0) how = OpenAt(o[0], o[1], o[2]) ? out[static_cast<size_t>(Id(o[0], o[1], o[2]))][static_cast<size_t>(a * 2 + 1)] : 0;
        else if (o[a] >= n[a]) how = OpenAt(c[0], c[1], c[2]) ? out[static_cast<size_t>(Id(c[0], c[1], c[2]))][static_cast<size_t>(a * 2)] : 0;
        else how = way[static_cast<size_t>(Id(c[0], c[1], c[2]))][static_cast<size_t>(a)];
        if (how == 1) continue;
        if (how == 0) { mass.push_back(q); continue; }
        const int foot = how - 2, h = AxisOf(foot), s = 3 - a - h;
        const double wide = 1.2, tall = 2.1, side = r.Chance(0.6) ? (kInner - wide) / 2 : (r.Chance(0.5) ? 0.35 : kInner - wide - 0.35);
        Box3 p = q, t = q, l = q;
        p.hi[s] = q.lo[s] + side;
        t.lo[s] = q.lo[s] + side + wide;
        l.lo[s] = p.hi[s]; l.hi[s] = t.lo[s];
        if (foot & 1) l.lo[h] = q.lo[h] + tall; else l.hi[h] = q.hi[h] - tall;
        mass.push_back(p); mass.push_back(t); mass.push_back(l);
        continue;
      }
      // posts go only inside a hall
      int same = -2; bool one = true;
      for (int dx = (x & 1) ? 0 : -1; dx <= 0; ++dx) for (int dy = (y & 1) ? 0 : -1; dy <= 0; ++dy) for (int dz = (z & 1) ? 0 : -1; dz <= 0; ++dz) {
        const int h = HallAt(x / 2 + dx, y / 2 + dy, z / 2 + dz);
        if (h < 0 || (same != -2 && h != same)) one = false;
        same = h;
      }
      if (!one) mass.push_back(q);
    }
    Merge(mass);
    for (const Box3& q : mass) kit.Add(q, look).indoors = true;
    // what the air inside is lined with, the lamps, and what is known of each cell
    for (int x = 0; x < n0; ++x) for (int y = 0; y < n1; ++y) for (int z = 0; z < n2; ++z) {
      const size_t i = static_cast<size_t>(Id(x, y, z));
      if (!open[i]) continue;
      Room room;
      room.b.lo = {Line(0, 2 * x + 1), Line(1, 2 * y + 1), Line(2, 2 * z + 1)};
      room.b.hi = room.b.lo + V3{kInner, kInner, kInner};
      room.block = block; room.hollow = true;
      room.yellow = yellow[i] >= 0;
      room.down = room.yellow ? floorOf[static_cast<size_t>(yellow[i])] : kDown;
      map.rooms.push_back(room);
      const Frame f = StandingOn(room.b.Mid() + DirOf(room.down) * (kInner / 2), Opposite(room.down));
      // does one of its walls, or its floor or ceiling, have a way through?
      auto Hole = [&](int d) {
        const int c[3] = {x, y, z}; int o[3];
        if (!Step(c, d, o)) return out[i][static_cast<size_t>(d)] != 0;
        const int* from = (d & 1) ? o : c;
        return open[static_cast<size_t>(Id(o[0], o[1], o[2]))] && way[static_cast<size_t>(Id(from[0], from[1], from[2]))][static_cast<size_t>(AxisOf(d))] != 0;
      };
      const double e = kInner / 2, m = room.yellow ? e + 0.2 : e; // yellow rooms reach half through the doorways
      for (int d = 0; d < kDirs; ++d) {
        const bool floor = d == kY, top = d == kNY;
        kit.Cover(f, {-m, floor || top ? (top ? kInner : 0) : 0, -m}, {m, floor ? 0 : kInner, m}, d,
                  !room.yellow ? look : floor ? Look::Carpet : top ? Look::Tiles : Look::Paper);
      }
      if (room.yellow) {
        for (int k = 0; k < 4; ++k) {
          Frame g = f; for (int t = 0; t < k; ++t) g = g.Turned();
          // a skirting where the wall behind it is whole
          if (Hole(Along(g, kNZ))) continue;
          Brick& s = kit.Add(g, {-e, 0, -e}, {e, 0.10, -e + 0.014}, Look::White);
          s.body = false; s.indoors = true; s.look[Along(g, kNY)] = Look::None; s.look[Along(g, kNZ)] = Look::None;
          s.look[Along(g, kX)] = Look::None; s.look[Along(g, kNX)] = Look::None;
        }
        if (r.Chance(0.2)) {
          const double v = r.Range(-0.6, 0.6), u = r.Range(-0.6, 0.6);
          Frame g = f.Moved(u, 0, v);
          for (int t = r.Int(4); t > 0; --t) g = g.Turned();
          if (!Hole(room.down)) Chair(g);
        }
      } else if (r.Chance(0.07)) {
        // now and then something stands on what is a wall or a ceiling for most
        const int turns = r.Int(4), up = r.Int(kDirs);
        if (!Hole(Opposite(up))) Chair(StandingOn(room.b.Mid() - DirOf(up) * (kInner / 2), up, turns));
      }
      if (r.Chance(room.yellow ? 0.85 : 0.46)) {
        // a lamp, over the floor in the yellow rooms and anywhere else elsewhere: not over a hole
        const int d = room.yellow ? room.down : r.Int(kDirs), back = Opposite(d);
        if (!Hole(back)) kit.Panel(room.b.Mid() + DirOf(back) * (kInner / 2), d, (AxisOf(d) + 1) % 3 * 2, 1.2, 0.6, r.Chance(0.09) ? 0 : r.Range(1700, 2800));
      }
    }
  }

  bool TryHollow(V3 mid, int n0, int n1, int n2, double gap) {
    const V3 s{n0 * kPitch + kThick, n1 * kPitch + kThick, n2 * kPitch + kThick};
    const Box3 b = Sized(mid, s);
    if (!Within(b) || !Clear(b, gap)) return false;
    const Look look = Carpet();
    const int k = AddBlock(b, BlockKind::Hollow, look, false);
    Hollow(b, n0, n1, n2, k, look);
    return true;
  }

  // ---------------------------------------------------------------- the three pictures
  static V3 FromEye(double x, double y, double z) { return {x, y - kEye, z}; } // heights from the floor one stands on
  void Piece(Picture& p, V3 a, V3 b, double far, Look front, Look rest, bool ground = false) {
    Shard s;
    s.whole = Round(FromEye(a.x, a.y, a.z), FromEye(b.x, b.y, b.z));
    s.far = far; s.ground = ground;
    for (Look& l : s.look) l = rest;
    s.look[kZ] = front;
    p.shards.push_back(s);
  }
  void Finish(Picture& p) {
    Box3 all = Round(p.eye.o, p.eye.o);
    for (const Shard& s : p.shards)
      for (double q : {1.0, s.far}) {
        const Box3 b = PlacedAt(p, s.whole, q);
        for (int a = 0; a < 3; ++a) { all.lo[a] = std::min(all.lo[a], b.lo[a]); all.hi[a] = std::max(all.hi[a], b.hi[a]); }
      }
    p.room = Grown(all, 0.05);
  }
  /** The corridor one arrives in, going on: it does not. */
  void MakeArrival(const Frame& eye) {
    Picture p;
    p.kind = PictureKind::Arrival; p.eye = eye;
    const double h = kHallHalf, H = kHallHigh, t = 0.05;
    double z = -kStandBack;
    const double far[4][4] = {{1.16, 1.34, 1.24, 1.42}, {1.62, 1.44, 1.72, 1.52}, {1.78, 1.96, 1.84, 2.04}, {2.16, 2.30, 2.10, 2.24}}; // left, right, floor, ceiling
    for (int k = 0; k < 4; ++k, z -= 3) {
      const double e = z - 3;
      Piece(p, {-h - t, 0, e}, {-h, H, z}, far[k][0], Look::Paper, Look::Paper);
      Piece(p, {h, 0, e}, {h + t, H, z}, far[k][1], Look::Paper, Look::Paper);
      Piece(p, {-h, -t, e}, {h, 0, z}, far[k][2], Look::Blue, Look::Blue);
      Piece(p, {-h, H, e}, {h, H + t, z}, far[k][3], Look::Tiles, Look::Tiles);
      for (int side = 0; side < 2; ++side) Piece(p, {side ? h - 0.014 : -h, 0, e}, {side ? h : -h + 0.014, 0.10, z}, far[k][side], Look::White, Look::White);
      if (k == 1 || k == 3) Piece(p, {-0.3, H - 0.02, z - 2.1}, {0.3, H, z - 0.9}, far[k][3], Look::Lamp, Look::Lamp);
    }
    Piece(p, {-h, 0, z - t}, {h, H, z}, 2.34, Look::Paper, Look::Paper);
    for (Shard& s : p.shards) s.hard = s.whole.Size().x > 0.03 && s.whole.Size().y > 0.03;
    Finish(p);
    map.arrival = static_cast<int>(map.pictures.size());
    map.pictures.push_back(p);
  }
  /** A chair before a wall with a lamp over it. Whoever puts it together knows how the way out works. */
  void MakePractice(const Frame& eye) {
    Picture p;
    p.kind = PictureKind::Practice; p.eye = eye;
    const double Z = -5.2, t = 0.04;
    const double cut[5] = {-1.7, -0.75, 0.1, 0.9, 1.7}, far[2][4] = {{0.98, 0.72, 0.90, 0.60}, {0.66, 0.94, 0.56, 0.84}};
    for (int k = 0; k < 4; ++k) {
      Piece(p, {cut[k], 0, Z - t}, {cut[k + 1], 1.25, Z}, far[0][k], Look::Paper, Look::Paper);
      Piece(p, {cut[k], 1.25, Z - t}, {cut[k + 1], 2.4, Z}, far[1][k], Look::Paper, Look::Paper);
      Piece(p, {cut[k], 0, Z}, {cut[k + 1], 0.10, Z + 0.014}, far[0][k], Look::White, Look::White);
    }
    // the chair before it, nearer than all of the wall
    for (double x : {-0.24, 0.20}) for (double z : {-4.62, -4.22}) Piece(p, {x, 0, z}, {x + 0.035, 0.44, z + 0.035}, z < -4.5 ? 0.50 : 0.46, Look::Steel, Look::Steel);
    Piece(p, {-0.26, 0.44, -4.64}, {0.26, 0.50, -4.16}, 0.42, Look::Seat, Look::Seat);
    Piece(p, {-0.26, 0.60, -4.66}, {0.26, 0.98, -4.62}, 0.49, Look::Seat, Look::Seat);
    for (double x : {-0.24, 0.20}) Piece(p, {x, 0.50, -4.66}, {x + 0.035, 0.62, -4.63}, 0.485, Look::Steel, Look::Steel);
    // the lamp: on from then on
    Piece(p, {-0.62, 2.02, Z}, {-0.04, 2.10, Z + 0.05}, 0.53, Look::LampOff, Look::White);
    Piece(p, {-0.04, 2.02, Z}, {0.62, 2.10, Z + 0.05}, 0.50, Look::LampOff, Look::White);
    for (Shard& s : p.shards) { const V3 q = s.whole.Size(); s.hard = std::min(q.x, std::min(q.y, q.z)) > 0.03; }
    Finish(p);
    map.practice = static_cast<int>(map.pictures.size());
    map.pictures.push_back(p);
  }
  /** A doorway in a piece of yellow wall, a landing before it, concrete stairs behind it. */
  void MakeWayOut(const Frame& eye) {
    Picture p;
    p.kind = PictureKind::WayOut; p.eye = eye;
    const double Z = -5.0, B = Z - 0.045, L = -2.3, R = 2.3, H = 2.45, a = -0.55, b = 0.55, h = 2.06, j = 0.08;
    const double q1 = 1.06, q2 = 1.62, q3 = 1.98, q4 = 1.30, q5 = 1.80, q6 = 2.06;
    auto Paper = [&](double x0, double y0, double x1, double y1, double q) { Piece(p, {x0, y0, B}, {x1, y1, Z}, q, Look::Paper, Look::Paper); };
    Paper(L, 0, -1.35, 1.30, q2); Paper(L, 1.30, -1.35, H, q5); Paper(-1.35, 0, a - j, 0.95, q4); Paper(-1.35, 0.95, a - j, H, q3);
    Paper(a - j, h + j, 0.12, H, q2); Paper(0.12, h + j, b + j, H, q6); Paper(b + j, 0, 1.5, 1.5, q5); Paper(b + j, 1.5, 1.5, H, q1);
    Paper(1.5, 0, R, 0.8, q3); Paper(1.5, 0.8, R, H, q4);
    auto Frame3 = [&](double x0, double y0, double x1, double y1, double q) { Piece(p, {x0, y0, B}, {x1, y1, Z + 0.02}, q, Look::Wood, Look::Wood); };
    Frame3(a - j, 0, a, 1.1, q1); Frame3(a - j, 1.1, a, h + j, q5); Frame3(b, 0, b + j, 1.4, q4); Frame3(b, 1.4, b + j, h + j, q2); Frame3(a, h, b, h + j, q3);
    auto Skirt = [&](double x0, double x1, double q) { Piece(p, {x0, 0, Z}, {x1, 0.10, Z + 0.014}, q, Look::White, Look::White); };
    Skirt(L, -1.35, q2); Skirt(-1.35, a - j, q4); Skirt(b + j, 1.5, q5); Skirt(1.5, R, q3);
    // the landing, from the edge one stands at
    const double e = -1.02, m = -3.1, t = 0.16;
    const double xs[4] = {L, -0.7, 0.8, R}, fars[2][3] = {{1.24, 1.05, 1.42}, {1.58, 1.36, 1.12}};
    for (int k = 0; k < 3; ++k) {
      Piece(p, {xs[k], -t, m}, {xs[k + 1], 0, e}, fars[0][k], Look::Carpet, Look::Carpet, true);
      Piece(p, {xs[k], -t, k == 1 ? B - 0.01 : Z}, {xs[k + 1], 0, m}, fars[1][k], Look::Carpet, Look::Carpet, true);
    }
    // behind the doorway, all of it farther off than the wall
    const double s = 1.0, top = 2.42, y0 = -1.55, F = -6.4, E = -9.2, g = 0.05;
    Piece(p, {-s, -t, F}, {s, 0, B - 0.01}, 2.16, Look::Screed, Look::Screed, true);
    for (int side = 0; side < 2; ++side) {
      const double x = side ? s : -s - g;
      Piece(p, {x, -t, F}, {x + g, top, B - 0.01}, side ? 2.20 : 2.13, Look::Concrete, Look::Concrete);
      Piece(p, {x, y0, E}, {x + g, top, F}, side ? 2.30 : 2.42, Look::Concrete, Look::Concrete);
    }
    Piece(p, {-s, top, E}, {s, top + g, B - 0.01}, 2.26, Look::Concrete, Look::Concrete);
    Piece(p, {-s, y0, E - g}, {0.1, 1.1, E}, 2.50, Look::Concrete, Look::Concrete);
    Piece(p, {0.1, y0, E - g}, {s, 1.1, E}, 2.44, Look::Concrete, Look::Concrete);
    Piece(p, {-s, 1.1, E - g}, {s, top, E}, 2.56, Look::Concrete, Look::Concrete);
    for (int k = 0; k < 8; ++k) Piece(p, {-s, -0.17 * (k + 1) - t, F - 0.3 * (k + 1)}, {s, -0.17 * (k + 1), F - 0.3 * k}, 2.34, Look::Screed, Look::Screed, true);
    Piece(p, {-s, y0 - 0.02, E}, {s, -0.17 * 9 + 0.02, F - 2.4}, 2.34, Look::Screed, Look::Screed, true);
    Piece(p, {-0.55, 1.72, E}, {0.55, 1.80, E + 0.05}, 2.54, Look::Lamp, Look::Lamp);
    for (Shard& k : p.shards) { const V3 q = k.whole.Size(); k.hard = std::min(q.x, std::min(q.y, q.z)) > 0.03; }
    Finish(p);
    map.wayOut = static_cast<int>(map.pictures.size());
    map.pictures.push_back(p);
  }

  // ---------------------------------------------------------------- all of it
  bool Arrive() {
    const double x0 = -(map.size.half - 16), h = kHallHalf, w = 0.35;
    const double mouth = x0 + kHallLong;
    // the corridor: along x, standing the usual way up
    auto Part = [&](V3 a, V3 b) { kit.Add(Round(a, b), Look::Blue); };
    Part({x0 - w, -w, -h - w}, {mouth, 0, h + w});
    Part({x0 - w, kHallHigh, -h - w}, {mouth, kHallHigh + w, h + w});
    Part({x0 - w, 0, -h - w}, {mouth, kHallHigh, -h});
    Part({x0 - w, 0, h}, {mouth, kHallHigh, h + w});
    Part({x0 - w, 0, -h}, {x0, kHallHigh, h});
    Frame f; f.o = {x0, 0, 0}; f.x = kX; f.y = kUp; f.z = 4;
    kit.Cover(f, {0, 0, -h}, {kHallLong, 0, h}, kY, Look::Blue);
    kit.Cover(f, {0, kHallHigh, -h}, {kHallLong, kHallHigh, h}, kNY, Look::Tiles);
    kit.Cover(f, {0, 0, -h}, {kHallLong, kHallHigh, -h}, kZ, Look::Paper);
    kit.Cover(f, {0, 0, h}, {kHallLong, kHallHigh, h}, kNZ, Look::Paper);
    kit.Cover(f, {0, 0, -h}, {0, kHallHigh, h}, kX, Look::Paper);
    for (int side = 0; side < 2; ++side) {
      Brick& s = kit.Add(f, {0, 0, side ? h - 0.014 : -h}, {kHallLong, 0.10, side ? h : -h + 0.014}, Look::White);
      s.body = false; s.indoors = true; s.look[kNY] = Look::None; s.look[side ? kZ : kNZ] = Look::None;
    }
    for (double x : {3.0, 6.6, 10.2}) kit.Panel({x0 + x, kHallHigh, 0}, kDown, kX, 1.2, 0.6, 2300);
    Block k;
    k.b = {{x0 - w, -w, -h - w}, {mouth, kHallHigh + w, h + w}}; k.kind = BlockKind::Tube; k.look = Look::Blue; k.district = kShore;
    map.blocks.push_back(k);
    taken.push_back(k.b);
    map.start.feet = {mouth - kStandBack, 0, 0};
    map.start.down = kDown; map.start.yaw = 0;
    Frame eye; eye.o = map.start.feet + V3{0, kEye, 0}; eye.y = kUp; eye.z = kNX; eye.x = CrossDir(eye.y, eye.z);
    MakeArrival(eye);
    taken.push_back(Grown(map.pictures.back().room, 0.6));
    // the first block, right under its end: whoever walks on comes down on it
    const Box3 porch{{mouth - 3.0, -9.2, -6.0}, {mouth + 9.5, -3.05, 7.5}};
    AddBlock(porch, BlockKind::Plain, Look::Blue);
    Chair(StandingOn({mouth + 7.4, -3.05, 4.6}, kUp, 1));
    return true;
  }
  bool PlacePractice() {
    // on top of a block a leap or two from the first one, looking across it
    for (int t = 0; t < 200; ++t) {
      const double on = r.Range(34, 52), high = r.Range(-9, 3), side = r.Chance(0.5) ? 1 : -1, off = r.Range(14, 24);
      const V3 mid{-(map.size.half - 16) + on, high, side * off};
      const Box3 b = Sized(mid, {11, r.Range(4, 6), 8});
      Box3 air = b;
      air.hi.y += 5.5;
      if (!Within(b) || !Clear(air, 2.5)) continue;
      AddBlock(b, BlockKind::Plain, Look::Navy);
      Frame eye;
      eye.o = {b.lo.x + 1.6, b.hi.y + kEye, b.Mid().z};
      eye.y = kUp; eye.z = kNX; eye.x = CrossDir(eye.y, eye.z);
      MakePractice(eye);
      Chair(StandingOn(eye.o - V3{0.1, kEye, 0.85}, kUp, 3));
      taken.push_back(air);
      return true;
    }
    return false;
  }
  bool PlaceWayOut() {
    for (int t = 0; t < 400; ++t) {
      const V3 s{r.Range(13, 18), r.Range(5, 8), r.Range(13, 18)};
      const Box3 b = Sized({r.Range(112, 150), r.Range(16, 32), r.Range(-85, 85)}, s);
      if (!Within(b) || !Clear(b, 6)) continue;
      const int ahead = std::vector<int>{kX, kNX, kZ, kNZ}[static_cast<size_t>(r.Int(4))];
      const int across = AxisOf(ahead) == 0 ? 2 : 0;
      Frame eye;
      eye.y = kDown; eye.z = Opposite(ahead); eye.x = CrossDir(eye.y, eye.z);
      V3 spot = b.Mid();
      spot.y = b.lo.y - kEye;
      spot[across] += r.Range(-2.5, 2.5);
      spot[AxisOf(ahead)] = ((ahead & 1) ? b.lo[AxisOf(ahead)] : b.hi[AxisOf(ahead)]) - SignOf(ahead) * 1.0;
      eye.o = spot;
      const size_t before = map.pictures.size();
      MakeWayOut(eye);
      const Box3 room = map.pictures.back().room;
      if (!Within(room) || !Clear(room, 2)) { map.pictures.resize(before); map.wayOut = -1; continue; }
      AddBlock(b, BlockKind::Plain, Look::Blue);
      Box3 clear = Grown(room, 1.0);
      taken.push_back(clear);
      // the air one stands in there
      Box3 under = b; under.hi.y = b.lo.y; under.lo.y = b.lo.y - 4.5;
      taken.push_back(under);
      Chair(StandingOn(eye.At(0.85, -kEye, 0.1), kDown, 0));
      // which way that chair looks: at the pieces
      return true;
    }
    return false;
  }
  V3 Anywhere() {
    const double a = r.Range(0, 6.283185307179586), q = std::sqrt(r()) * (map.size.half - 6);
    return {std::cos(a) * q, r.Range(-1, 1) * map.size.halfHigh, std::sin(a) * q};
  }
  void FillHollows() {
    int big = 0, all = 0;
    for (int t = 0; t < 3000 && all < 24; ++t) {
      V3 p = Anywhere();
      const int d = map.DistrictAt(p);
      if (d == kOpen && r.Chance(0.7)) continue;
      if (d == kShore && p.x < -150) continue;
      const bool large = d == kHollows && big < 4;
      const int n0 = large ? 8 + r.Int(4) : 3 + r.Int(5), n1 = large ? 4 + r.Int(3) : 2 + r.Int(4), n2 = large ? 7 + r.Int(4) : 3 + r.Int(5);
      if (d == kHollows && !large && r.Chance(0.3)) continue;
      if (TryHollow(p, n0, n1, n2, 6.5)) { ++all; if (large) ++big; }
    }
  }
  void FillStacks() {
    // floors one over the other with air between them
    int made = 0;
    for (int t = 0; t < 900 && made < 9; ++t) {
      V3 p = Anywhere();
      if (map.DistrictAt(p) != kStacks) continue;
      const double w = r.Range(9, 15), d = r.Range(9, 15), gap = r.Range(4.6, 6.0), thick = r.Range(1.2, 2.4);
      const int n = 4 + r.Int(4);
      const double high = n * thick + (n - 1) * gap;
      const Box3 all = Sized(p, {w + 3, high, d + 3});
      if (!Within(all) || !Clear(all, 5)) continue;
      for (int k = 0; k < n; ++k) {
        const V3 m{p.x + r.Range(-1.5, 1.5), all.lo.y + thick / 2 + k * (thick + gap), p.z + r.Range(-1.5, 1.5)};
        const int b = AddBlock(Sized(m, {w, thick, d}), BlockKind::Plain, k % 2 ? Look::Navy : Look::Blue);
        if (r.Chance(0.55)) Furnish(b, r.Chance(0.6) ? kUp : kDown, 0.7);
      }
      ++made;
    }
  }
  void FillRings() {
    // slabs round a ring: every one of them is a floor for whoever comes round to it
    int made = 0;
    for (int t = 0; t < 900 && made < 6; ++t) {
      V3 p = Anywhere();
      if (map.DistrictAt(p) != kRings) continue;
      const double R = r.Range(12, 18);
      const int axis = r.Int(3), n = 10 + r.Int(3);
      const int u = (axis + 1) % 3, v = (axis + 2) % 3;
      V3 s{2 * R + 7, 2 * R + 7, 2 * R + 7};
      s[axis] = 7;
      const Box3 all = Sized(p, s);
      if (!Within(all) || !Clear(all, 4)) continue;
      const double phase = r.Range(0, 1);
      for (int k = 0; k < n; ++k) {
        const double a = 6.283185307179586 * (k + phase) / n, c = std::cos(a), q = std::sin(a);
        V3 m = p, z{5, 5, 5};
        m[u] += c * R; m[v] += q * R;
        z[axis] = r.Range(4.5, 6.5);
        // flat towards the middle
        if (std::fabs(c) > std::fabs(q)) { z[u] = 1.6; z[v] = 5.2; } else { z[v] = 1.6; z[u] = 5.2; }
        const Box3 b = Sized(m, z);
        bool free = true;
        for (size_t i = taken.size() - static_cast<size_t>(k); i < taken.size() && free; ++i) free = !Meet(taken[i], b, 0.8);
        if (!free) { taken.push_back(b); continue; }
        AddBlock(b, BlockKind::Plain, k % 3 ? Look::Blue : Look::Navy);
      }
      // something in the middle of it
      V3 z{6, 6, 6}; z[axis] = 4;
      const int b = AddBlock(Sized(p, z), BlockKind::Plain, Look::Navy);
      Furnish(b, axis * 2, 0.4);
      ++made;
    }
  }
  void FillBlocks() {
    // those with rooms on them
    int rooms = 0;
    for (int t = 0; t < 9000 && rooms < 120; ++t) {
      const V3 p = Anywhere();
      const int d = map.DistrictAt(p);
      if (d == kRings && r.Chance(0.5)) continue;
      if (d == kStacks && r.Chance(0.5)) continue;
      const double g = 7 + 13 * std::pow(r(), 1.7);
      V3 s{g * r.Range(0.7, 1.5), g * r.Range(0.25, 0.75), g * r.Range(0.7, 1.5)};
      if (r.Chance(0.25)) std::swap(s.y, r.Chance(0.5) ? s.x : s.z);
      const Box3 b = Sized(p, s);
      if (!Within(b) || !Clear(b, d == kOpen ? 7.5 : 5.2)) continue;
      const int k = AddBlock(b, BlockKind::Plain, Carpet());
      // a corner taken out of it, now and then
      int faces = 0;
      std::vector<int> order{0, 1, 2, 3, 4, 5};
      for (size_t i = order.size(); i > 1; --i) std::swap(order[i - 1], order[static_cast<size_t>(r.Int(static_cast<int>(i)))]);
      const int most = 1 + r.Int(3);
      for (int f : order) if (faces < most && Furnish(k, f, r.Range(0.4, 1.2))) ++faces;
      if (faces) ++rooms;
    }
    // bare ones, down to stones
    int bare = 0;
    for (int t = 0; t < 16000 && bare < 330; ++t) {
      const V3 p = Anywhere();
      const int d = map.DistrictAt(p);
      if (d == kOpen && r.Chance(0.35)) continue;
      const double g = 2.2 + 9 * std::pow(r(), 2.6);
      const V3 s{g * r.Range(0.6, 1.6), g * r.Range(0.35, 1.2), g * r.Range(0.6, 1.6)};
      const Box3 b = Sized(p, s);
      if (!Within(b) || !Clear(b, r.Range(2.2, 5))) continue;
      const Look look = Carpet();
      const int k = AddBlock(b, BlockKind::Plain, look);
      ++bare;
      if (g > 4 && r.Chance(0.4)) {
        // a second one grown into it
        V3 q = p; const int a = r.Int(3);
        const double side = r.Chance(0.5) ? 1 : -1;
        q[a] += side * s[a] * r.Range(0.3, 0.5);
        const V3 z = s * r.Range(0.45, 0.7);
        Box3 c = Sized(q, z);
        const Box3 own = taken.back();
        taken.pop_back();
        const bool ok = Within(c) && Clear(c, 2.0);
        taken.push_back(own);
        if (ok) { kit.Add(c, look); taken.push_back(c); map.blocks[static_cast<size_t>(k)].kind = BlockKind::Cut; }
      }
      if (r.Chance(0.05)) {
        const int turns = r.Int(4);
        if (map.blocks[static_cast<size_t>(k)].kind == BlockKind::Plain) Chair(StandingOn(p + V3{0, s.y / 2, 0}, kUp, turns), false); // not where a second block sticks out of it
      }
    }
  }
  void Papers() {
    const V3 door = map.WayOut().eye.At(0, -0.2, -5), start = map.start.feet;
    for (int t = 0; t < 4000 && map.sheets.size() < 420; ++t) {
      V3 p;
      if (r.Chance(0.45)) { const double q = r(); p = start + (door - start) * q + V3{r.Range(-26, 26), r.Range(-16, 16), r.Range(-26, 26)}; }
      else p = Anywhere();
      const V3 to = door - p;
      const double far = Length(to);
      if (far < 8) continue;
      Sheet s;
      const double run = std::min(far - 4, r.Range(6, 11));
      s.from = p; s.to = p + to * (run / far);
      s.period = run / r.Range(0.14, 0.22); s.phase = r();
      s.cell = r.Int(4);
      if (map.Ray(p, to * (1 / far), run + 0.4) >= 0 || !map.Free(Grown(Round(p, p), 0.3)) || !map.Free(Grown(Round(s.to, s.to), 0.3))) continue;
      map.sheets.push_back(s);
    }
  }

  bool All() {
    if (!Arrive() || !PlaceWayOut() || !PlacePractice()) return false;
    FillHollows();
    FillStacks();
    FillRings();
    FillBlocks();
    kit.Finish();
    // the outsides of the hollow blocks are not indoors
    for (const Block& k : map.blocks)
      if (k.kind == BlockKind::Hollow) outsides.push_back(k.b);
    for (Facet& f : map.facets)
      if (f.indoors)
        for (const Box3& b : outsides) {
          const int a = AxisOf(f.dir);
          if (std::fabs(f.o[a] - ((f.dir & 1) ? b.lo[a] : b.hi[a])) < 0.001 && b.Has(f.Mid(), 0.01)) { f.indoors = false; break; }
        }
    // the faces of the pictures' pieces, where they are at first
    for (size_t i = 0; i < map.pictures.size(); ++i) {
      const Picture& p = map.pictures[i];
      for (size_t k = 0; k < p.shards.size(); ++k) {
        const Shard& s = p.shards[k];
        const Box3 b = PlacedAt(p, s.whole, s.far);
        for (int d = 0; d < kDirs; ++d) {
          if (s.look[d] == Look::None) continue;
          Facet f = FaceOf(b, Along(p.eye, d), p.eye.y, s.look[d]);
          map.shardFacets.push_back(f);
          map.shardOf.emplace_back(static_cast<int>(i), static_cast<int>(k));
        }
      }
    }
    Papers();
    Reserve(map);
    return map.rooms.size() > 900;
  }
};

} // namespace

const char* DistrictName(int d) {
  static const char* const names[kDistricts] = {"Shore", "Stacks", "Hollows", "Deep", "Rings", "Open"};
  return d >= 0 && d < kDistricts ? names[d] : "?";
}
int Map::DistrictAt(V3 p) const {
  if (p.x < -size.half * 0.52) return kShore;
  if (p.y < -size.halfHigh * 0.45) return kDeep;
  if (p.x > size.half * 0.46) return kOpen;
  if (p.z < -size.half * 0.24) return kRings;
  if (p.z > size.half * 0.24) return kStacks;
  return kHollows;
}

Box3 PlacedAt(const Picture& p, const Box3& w, double far) {
  const V3 a = w.lo * far, b = w.hi * far;
  return Round(p.eye.At(a.x, a.y, a.z), p.eye.At(b.x, b.y, b.z));
}
double FarNow(const Picture& p, const Shard& s) {
  const double t = std::min(1.0, std::max(0.0, p.set)), e = t * t * (3 - 2 * t);
  return s.far + (1 - s.far) * e;
}

bool Map::Free(const Box3& b) const {
  bool free = true;
  Near(b, [&](const Box3&, bool) { free = false; return false; });
  return free;
}
int Map::Ray(V3 o, V3 d, double most, double* at) const {
  double far = most;
  int hit = -1;
  const V3 inv{1 / Tree::Nudge(d.x), 1 / Tree::Nudge(d.y), 1 / Tree::Nudge(d.z)};
  solidTree.Along(o, d, &far, [&](int i) {
    const double t = Tree::Enter(solids[static_cast<size_t>(i)].b, o, inv, far);
    if (t >= 0 && t < far) { far = t; hit = i; }
    return true;
  });
  if (at) *at = far;
  return hit;
}
double Map::Shut(V3 p) const {
  int shut = 0, all = 0;
  for (int x = -1; x <= 1; ++x) for (int y = -1; y <= 1; ++y) for (int z = -1; z <= 1; ++z) {
    if (!x && !y && !z) continue;
    ++all;
    shut += Ray(p, Unit({x + 0.13, y - 0.09, z + 0.11}), 14) >= 0;
  }
  return static_cast<double>(shut) / all;
}

bool Build(Map& out, uint32_t seed) {
  const Settings size = out.size;
  out = Map();
  out.size = size;
  out.seed = seed;
  Maker m(out, seed);
  return m.All();
}
uint32_t PrintOf(const Map& m) {
  uint32_t h = Hash(m.seed, static_cast<uint32_t>(m.blocks.size()), static_cast<uint32_t>(m.solids.size()));
  for (size_t i = 0; i < m.solids.size(); i += 7) {
    const Box3& b = m.solids[i].b;
    h = Hash(h, static_cast<uint32_t>(std::llround(b.lo.x * 100 + b.hi.y * 1000)), static_cast<uint32_t>(std::llround(b.lo.z * 100 + b.hi.z * 1000)));
  }
  return h;
}

} // namespace drift
} // namespace yr
