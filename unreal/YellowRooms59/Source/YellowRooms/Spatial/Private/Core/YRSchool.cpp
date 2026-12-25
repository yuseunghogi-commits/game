#include "Core/YRSchool.h"

#include "Core/YRRng.h"
#include "YRPlanFit.h"

#include <algorithm>
#include <cmath>

namespace yr {
namespace school {

using kit::Kit;
using kit::kPi;
using kit::Lot;
using plan::P2;
using plan::Poly;

double HighOf(int kind) {
  switch (kind) {
    case Class: case Odd: return kClassHeight;
    case Store: return 2.8;
    case Staff: return 3.2;
    case Clock: return 4.4;
    case Library: return 4.4;
    case Gym: return 6.6;
    case Assembly: return 5.4;
    case Yard: return 7.8;
    default: return kHallHeight;
  }
}
double HeadOf(int kind) {
  switch (kind) {
    case Hall: case Store: return 2.55;
    case Clock: case Library: return 3.55;
    case Assembly: return 4.25;
    case Gym: return 5.25;
    default: return 2.75;
  }
}

namespace {

constexpr double kDoorHigh = 2.3;
bool Grand(int kind) { return kind == Yard || kind == Library || kind == Gym || kind == Assembly; }

struct Builder {
  Level& L;
  Rng r;
  Kit K;
  kit::Fitter F;
  Builder(Level& level, uint32_t seed) : L(level), r(seed), K(level.map, r), F(K, level.seed) {}

  int AddZone(double turn) {
    L.zones.push_back({turn, r.Int(5)});
    return static_cast<int>(L.zones.size()) - 1;
  }

  // ---------------------------------------------------------------- blocks of rooms
  int Room(const Lot& l, int kind, int zone, int within = -1) { return K.AddRoom(l, kind, zone, HighOf(kind), within); }
  /** A classroom, sometimes with a store beside it or a smaller classroom inside. */
  void ClassRoom(const Lot& l, int zone) {
    if (l.W() < 2.4 || l.D() < 2.4) { if (l.W() > 1.7 && l.D() > 1.7) Room(l, Store, zone); return; }
    if (l.W() < 4 || l.D() < 4) { Room(l, r.Chance(.7) ? Store : Odd, zone); return; }
    if (r.Chance(.12)) return; // locked for good: never seen inside
    if (r.Chance(.03) && l.W() > 5) { Room(l, Staff, zone); return; }
    if (r.Chance(.08)) { Room(l, Odd, zone); return; }
    if (l.W() > 7.5 && r.Chance(.28)) {
      const double at = r.Chance(.5) ? l.u0 + 2.4 : l.u1 - 2.4;
      const bool first = at < (l.u0 + l.u1) / 2;
      Room(first ? l.Part(at, l.v0, l.u1, l.v1) : l.Part(l.u0, l.v0, at, l.v1), Class, zone);
      Room(first ? l.Part(l.u0, l.v0, at, l.v1) : l.Part(at, l.v0, l.u1, l.v1), Store, zone);
      return;
    }
    const int room = Room(l, Class, zone);
    if (l.W() > 8 && l.D() > 8 && r.Chance(.4)) {
      const Lot in = l.Part(l.u0 + l.W() * .28, l.v0 + l.D() * .28, l.u1 - l.W() * .28, l.v1 - l.D() * .28);
      K.Fill(in.Shape(), zone);
      Room(in, r.Chance(.8) ? Class : Odd, zone, room);
    }
  }
  void Classes(const Lot& l, int zone) { K.Split(l, r.Range(7.2, 10), 4.2, .4, [&](const Lot& q) { ClassRoom(q, zone); }); }
  void Block(const Lot& l) {
    const int zone = AddZone(l.turn);
    kit::Bands how;
    how.kind = Hall;
    how.height = kHallHeight;
    how.cor0 = 2.2;
    how.cor1 = 3.4;
    how.band0 = 6.2;
    how.band1 = 11;
    how.block0 = 11;
    how.block1 = 26;
    how.cross = .8;
    how.drop = .28;
    K.Divide(l, how, zone, [&](const Lot& q) { Classes(q, zone); });
  }
  void Districts() { K.Split(Lot::Round({kWide / 2, kDeep / 2}, kWide - 4, kDeep - 4, 0), 84, 38, .3, [&](const Lot& l) { Block(l.Inset(.1)); }); }

  /** Pieces turned out of line: rings of corridors, blocks, and stores or classrooms far too small. */
  void Tangle(int count, double least, double most, bool small) {
    for (int k = 0; k < count; ++k) {
      const double w = r.Range(least, most), d = r.Range(least, most) * .85, by = r.Range(9, 40), turn = (r.Chance(.5) ? by : -by) * kPi / 180;
      const double edge = std::hypot(w, d) / 2 + 3;
      const P2 at{r.Range(edge, kWide - edge), r.Range(edge, kDeep - edge)};
      const Lot l = Lot::Round(at, w, d, turn);
      K.Fill(l.Shape(), 0);
      const Lot in = l.Inset(kit::kHalfWall);
      const int zone = AddZone(turn), what = small ? 0 : r.Int(8);
      if (what < 2) { // from one into the next, with no corridor at all
        const bool stores = r.Chance(.45);
        K.Split(in, stores ? 4.4 : 5, 2.3, .3, [&](const Lot& q) { Room(q, r.Chance(.16) ? Odd : stores ? Store : Class, zone); });
      } else if (what < 4) {
        const double room = std::min(in.W(), in.D());
        const Lot mid = K.Rings(in, room > 26 ? 2 : 1, 2.2, r.Range(.35, 2.6), Hall, zone, kHallHeight);
        if (std::min(mid.W(), mid.D()) > 3) Classes(mid.Inset(-.02), zone);
      } else {
        Block(in);
      }
    }
  }

  // ---------------------------------------------------------------- halls and yards
  struct Hall_ { Lot lot; int kind, zone, shape; };
  std::vector<Hall_> halls;
  std::vector<Poly> halo;
  void Halls() {
    std::vector<std::pair<int, P2>> want{{Yard, {30, 20}}, {Yard, {26, 18}}, {Gym, {24, 16}}, {Gym, {24, 16}}};
    for (int k = 0; k < 4; ++k) want.push_back({Library, {r.Range(18, 24), r.Range(13, 17)}});
    for (int k = 0; k < 11; ++k) want.push_back({Yard, {r.Range(10, 18), r.Range(9, 14)}});
    for (int k = 0; k < 3; ++k) want.push_back({Assembly, {r.Range(16, 20), r.Range(12, 15)}});
    for (const auto& h : want) {
      const int rings = h.first == Yard ? (r.Chance(.35) ? 1 : 2) : 1;
      const double wide = 2.6, wall = .45, more = 2 * rings * (wide + wall) + .6;
      const double w = h.second.x + more, d = h.second.z + more;
      for (int t = 0; t < 700; ++t) {
        const bool square = r.Chance(h.first == Yard ? .3 : .5);
        const double by = square ? 0 : r.Range(8, 40);
        const bool other = r.Chance(.5);
        const double turn = square ? (other ? 0 : kPi / 2) : (other ? by : -by) * kPi / 180;
        const double ex = (std::abs(std::cos(turn)) * w + std::abs(std::sin(turn)) * d) / 2 + 9, ez = (std::abs(std::sin(turn)) * w + std::abs(std::cos(turn)) * d) / 2 + 9;
        const P2 at{r.Range(ex, kWide - ex), r.Range(ez, kDeep - ez)};
        const Poly foot = Lot::Round(at, w + 9, d + 9, turn).Shape();
        bool ok = true;
        for (const Poly& o : halo) ok = ok && !plan::Meet(foot, o);
        if (!ok) continue;
        halo.push_back(foot);
        const Lot l = Lot::Round(at, w, d, turn);
        const int zone = AddZone(turn);
        K.Fill(l.Shape(), zone);
        const Lot mid = K.Rings(l.Inset(.3), rings, wide, wall, Hall, zone, kHallHeight);
        kit::Room o;
        o.lot = mid;
        o.kind = h.first;
        o.zone = zone;
        o.shape = K.Lay(mid.Shape(), h.first, zone, HighOf(h.first));
        K.rooms.push_back(o);
        halls.push_back({mid, h.first, zone, o.shape});
        break;
      }
    }
  }

  // ---------------------------------------------------------------- the way out
  struct Site { P2 mid, n; double half; int zone; };
  std::vector<Site> sites;
  /** Ends of corridors where the door out could stand, with ground behind them. */
  void Sites() {
    std::vector<size_t> order(K.ways.size());
    for (size_t k = 0; k < order.size(); ++k) order[k] = k;
    for (size_t k = order.size(); k > 1; --k) std::swap(order[k - 1], order[static_cast<size_t>(r.Int(static_cast<int>(k)))]);
    for (size_t t : order) {
      if (sites.size() >= 14) break;
      const kit::Way& w = K.ways[t];
      if (w.kind != Hall || plan::Length(w.b - w.a) < 9 || w.w < 2.15) continue;
      const bool far = r.Chance(.5);
      const P2 end = far ? w.b : w.a, n = plan::Unit(far ? w.b - w.a : w.a - w.b), s = plan::Left(n);
      if (end.x < 40 || end.z < 40 || end.x > kWide - 40 || end.z > kDeep - 40) continue;
      bool ok = true;
      for (const Site& o : sites) ok = ok && plan::Length(o.mid - end) > 30;
      for (double b : {-w.w / 2 + .2, 0.0, w.w / 2 - .2}) {
        for (double a : {.2, .9, 2.0, 4.0, 6.0}) { const int o = K.Open(end - n * a + s * b); ok = ok && o >= 0 && L.map.shapes[static_cast<size_t>(o)].kind == Hall; }
        ok = ok && K.Open(end + n * .13 + s * b) < 0;
      }
      const Poly behind = plan::Strip(end + n * .02, end + n * 6.4, w.w + .5);
      for (const Poly& p : K.kept) ok = ok && !plan::Meet(p, behind, -1);
      for (const Poly& p : halo) ok = ok && !plan::Meet(p, behind);
      if (!ok) continue;
      K.Fill(plan::Strip(end, end + n * 6.4, w.w + .5), w.zone);
      K.kept.push_back(plan::Strip(end - n * 1.6, end + n * 6.5, w.w + .7));
      sites.push_back({end, n, w.w / 2, w.zone});
    }
  }

  kit::Rule RuleOf(const kit::Space& a, const kit::Space& b) const {
    const kit::Space& p = a.kind <= b.kind ? a : b;
    const kit::Space& q = a.kind <= b.kind ? b : a;
    const auto is = [&](int x, int y) { return p.kind == x && q.kind == y; };
    kit::Rule o{3.4, .05, 1.0, 1.0};
    const bool inside = a.room >= 0 && b.room >= 0 && (K.rooms[static_cast<size_t>(a.room)].within == b.room || K.rooms[static_cast<size_t>(b.room)].within == a.room);
    if (q.kind == Folded || p.kind == Folded) o = {.2, 1, 1.0, 1.2};
    else if (inside) o = {.1, .5, 1.0, 1.0};
    else if (is(Hall, Hall)) o = {.7, .6, 1.6, 2.6};
    else if (is(Hall, Class)) o = {1, .2, 1.0, 1.0};
    else if (is(Hall, Odd) || is(Hall, Staff)) o = {1.1, .3, 1.0, 1.0};
    else if (is(Hall, Store)) o = {2.4, .06, .95, .95};
    else if (is(Hall, Yard)) o = {.3, .95, 1.7, 2.3};
    else if (p.kind == Hall && Grand(q.kind)) o = {.3, .8, 1.6, 1.9};
    else if (is(Class, Store)) o = {.8, .3, .95, .95};
    else if (is(Class, Class)) o = {2.0, .12, 1.0, 1.0};
    else if (is(Store, Store)) o = {1.4, .3, .95, .95};
    if (a.zone != b.zone && !Grand(q.kind)) { o.cost *= 2.6; o.more *= .4; }
    return o;
  }

  // ---------------------------------------------------------------- choosing where it begins and ends
  int startShape = -1, clockRoom = -1;
  std::vector<uint8_t> plain; // by shape: all of its oblong is still there
  void Plain() {
    plain.assign(L.map.shapes.size(), 0);
    for (const kit::Room& o : K.rooms) {
      const std::vector<Poly> now = L.map.Showing(o.shape);
      plain[static_cast<size_t>(o.shape)] = !L.map.shapes[static_cast<size_t>(o.shape)].solid && now.size() == 1 && std::abs(plan::Area(now[0]) - plan::Area(L.map.shapes[static_cast<size_t>(o.shape)].p)) < .02;
    }
  }
  bool Choose() {
    const std::vector<uint8_t> passable = K.Passable();
    std::vector<size_t> rooms;
    for (size_t k = 0; k < K.rooms.size(); ++k) if (K.rooms[k].kind == Class && plain[static_cast<size_t>(K.rooms[k].shape)]) rooms.push_back(k);
    for (size_t k = rooms.size(); k > 1; --k) std::swap(rooms[k - 1], rooms[static_cast<size_t>(r.Int(static_cast<int>(k)))]);
    const auto Far = [&](const std::vector<float>& d, P2 q) { const int c = K.NearCell(q, passable); return c < 0 ? 1e9 : static_cast<double>(d[static_cast<size_t>(c)]); };
    for (const Site& s : sites) {
      const P2 before = s.mid - s.n * 1.2;
      if (K.Open(before) < 0) continue;
      const std::vector<float> d = K.Walk(before, passable, 260);
      const kit::Room *first = nullptr, *works = nullptr;
      P2 at, n;
      for (size_t t : rooms) {
        const kit::Room& o = K.rooms[t];
        const double far = Far(d, o.lot.Mid());
        if (!first && far > 24 && far < 70 && std::min(o.lot.W(), o.lot.D()) > 5.5) {
          // the nearest dials of a staff room
          const std::vector<float> e = K.Walk(o.lot.Mid(), passable, 260);
          double near = 1e9;
          for (const kit::Room& q : K.rooms) if (q.kind == Staff && plain[static_cast<size_t>(q.shape)] && F.LongestWall(q.shape, 2.4, &at, &n) >= 0) near = std::min(near, Far(e, q.lot.Mid()));
          if (near < 230) { first = &o; L.staffWalk = near; }
        }
        if (works || far < 120 || far > 215 || std::min(o.lot.W(), o.lot.D()) < 5.5 || plan::Length(o.lot.Mid() - s.mid) < 60) continue;
        if (F.LongestWall(o.shape, 4.4, &at, &n) < 0 || K.NearCell(at + n * .8, passable) < 0) continue;
        works = &o;
        L.clock = {at.x, at.z, n};
        L.clockWalk = far;
        if (first) break;
      }
      if (!first || !works) continue;
      startShape = first->shape;
      clockRoom = works->shape;
      for (kit::Room& o : K.rooms) if (o.shape == clockRoom) o.kind = Clock;
      L.map.shapes[static_cast<size_t>(clockRoom)].kind = Clock;
      L.map.shapes[static_cast<size_t>(clockRoom)].height = HighOf(Clock);
      const auto Lay = [&](double f, double to, double w, double h) { K.Lay(plan::Strip(s.mid + s.n * f, s.mid + s.n * to, w), WayOut, s.zone, h); };
      Lay(0, .36, 1.9, 2.75);
      Lay(.36, 6.0, 1.7, 2.6);
      L.door = {(s.mid + s.n * .36).x, (s.mid + s.n * .36).z, std::atan2(s.n.z, s.n.x), 1.7, 2.5};
      L.map.Finish();
      plain.resize(L.map.shapes.size(), 0);
      return true;
    }
    return false;
  }

  // ---------------------------------------------------------------- what is on the walls
  std::vector<std::vector<std::pair<double, double>>> taken; // by side: lengths that are used
  double Len(int side) const { const plan::Side& s = L.map.sides[static_cast<size_t>(side)]; return plan::Length(s.b - s.a); }
  P2 On(int side, double t) const { const plan::Side& s = L.map.sides[static_cast<size_t>(side)]; return s.a + plan::Unit(s.b - s.a) * t; }
  bool Free(int side, double t, double half) const {
    if (t - half < .12 || t + half > Len(side) - .12) return false;
    for (const auto& u : taken[static_cast<size_t>(side)]) if (t + half > u.first && t - half < u.second) return false;
    const P2 q = On(side, t);
    return plan::Length(q - P2{L.door.x, L.door.z}) > half + 1.7 && plan::Length(q - P2{L.clock.x, L.clock.z}) > half + 2.3;
  }
  void Take(int side, double t, double half) { taken[static_cast<size_t>(side)].push_back({t - half - .1, t + half + .1}); }
  bool Hang(Hung kind, int side, double t, double y, double w, double h) {
    const plan::Side& s = L.map.sides[static_cast<size_t>(side)];
    if (!Free(side, t, w / 2) || !F.Flush(On(side, t), s.n, w / 2)) return false;
    Take(side, t, w / 2);
    OnWall o;
    o.kind = kind;
    o.at = On(side, t);
    o.n = s.n;
    o.y = y;
    o.w = w;
    o.h = h;
    o.look = static_cast<int>(Hash(L.seed, static_cast<uint32_t>(L.hung.size()), 95) & 1023);
    o.shape = s.shape;
    L.hung.push_back(o);
    return true;
  }
  /** A row of windows in the middle of what is free of a wall. */
  int Row(int side, int most, bool sun) {
    const plan::Side& s = L.map.sides[static_cast<size_t>(side)];
    const double l = Len(side);
    for (int n = std::min(most, static_cast<int>((l - .3) / kPitch)); n > 0; --n) {
      const double half = n * kPitch / 2 - .25;
      if (!Free(side, l / 2, half)) continue;
      Take(side, l / 2, half);
      Window w;
      w.at = On(side, l / 2);
      w.n = s.n;
      w.count = n;
      w.shape = s.shape;
      w.sun = sun;
      L.windows.push_back(w);
      return static_cast<int>(L.windows.size()) - 1;
    }
    return -1;
  }
  static P2 West() { return {-1, 0}; }
  /** The wall most of whose windows would look towards where the sun stopped, with some chance in it. -1 for none. */
  int WindowWall(int shape) {
    int best = -1;
    double most = 0;
    for (int k : F.Walls(shape)) {
      const double l = Len(k);
      if (l < kPitch + .3) continue;
      const double v = std::min(l, 9.0) * (1 + .7 * plan::Dot(L.map.sides[static_cast<size_t>(k)].n * -1, West())) * r.Range(.6, 1.4);
      if (v > most) { most = v; best = k; }
    }
    return best;
  }
  /** Does all of a shape lie before that wall, with nothing standing in it? */
  bool Before(int shape, int wall) const {
    const plan::Side& s = L.map.sides[static_cast<size_t>(wall)];
    const plan::Poly& p = L.map.shapes[static_cast<size_t>(shape)].p;
    for (P2 q : p) if (plan::Dot(q - s.a, s.n) < -.01) return false;
    if (p.size() != 4) return false;
    const P2 u = p[1] - p[0], v = p[3] - p[0];
    const int nu = 1 + static_cast<int>(plan::Length(u) / .4), nv = 1 + static_cast<int>(plan::Length(v) / .4);
    for (int j = 0; j < nv; ++j) for (int i = 0; i < nu; ++i) if (L.map.FloorAt(p[0] + u * ((i + .5) / nu) + v * ((j + .5) / nv)) < 0) return false;
    return true;
  }
  void Windows() {
    L.windowOf.assign(L.map.shapes.size(), -1);
    taken.assign(L.map.sides.size(), {});
    const auto Light = [&](int shape, double chance, int most, bool sun) {
      if (F.Walls(shape).empty() || !r.Chance(chance)) return;
      const int wall = WindowWall(shape);
      if (wall >= 0) L.windowOf[static_cast<size_t>(shape)] = Row(wall, most, sun && Before(shape, wall));
    };
    for (const kit::Room& o : K.rooms) {
      const bool sun = plain[static_cast<size_t>(o.shape)] != 0;
      switch (o.kind) {
        case Class: case Odd: Light(o.shape, o.shape == startShape ? 1 : .74, 4, sun); break;
        case Staff: Light(o.shape, .6, 3, sun); break;
        case Clock: Light(o.shape, 1, 3, sun); break;
        case Store: Light(o.shape, .16, 1, sun); break;
        case Library: case Gym: case Assembly: Light(o.shape, 1, 8, sun); break;
        case Yard: for (int k : F.Walls(o.shape)) Row(k, 12, false); break;
        default: break;
      }
    }
    std::vector<uint8_t> done(L.map.shapes.size(), 0);
    for (const kit::Way& w : K.ways) {
      const int s = K.Open((w.a + w.b) * .5);
      if (s < 0 || done[static_cast<size_t>(s)] || L.map.shapes[static_cast<size_t>(s)].kind != Hall) continue;
      done[static_cast<size_t>(s)] = 1;
      Light(s, .8, 6, true);
    }
  }
  /** The side of a room a class looks at, and its board. */
  std::vector<int> boardOf; // by room: index in L.hung, -1 for none
  void Boards() {
    boardOf.assign(K.rooms.size(), -1);
    for (size_t k = 0; k < K.rooms.size(); ++k) {
      const kit::Room& o = K.rooms[k];
      if (F.Walls(o.shape).empty()) continue;
      const std::vector<int>& walls = F.Walls(o.shape);
      const auto Try = [&](Hung kind, double chance, double y, double w, double h) {
        if (!r.Chance(chance)) return -1;
        for (int t = 0; t < 8; ++t) { const int s = walls[static_cast<size_t>(r.Int(static_cast<int>(walls.size())))]; const double l = Len(s); if (l > w + .5 && Hang(kind, s, l / 2 + r.Range(-.5, .5) * (l - w - .5), y, w, h)) return static_cast<int>(L.hung.size()) - 1; }
        return -1;
      };
      if (o.kind == Staff || o.kind == Clock) {
        if (o.kind == Staff) for (int s : walls) if (Len(s) > 2.3 && Hang(Hung::Lessons, s, Len(s) / 2, 1.62, 2.0, .42)) break;
        Try(Hung::Map, .5, 1.6, 1.3, .95);
        continue;
      }
      if (o.kind != Class && o.kind != Odd && o.kind != Assembly) continue;
      const int row = L.windowOf[static_cast<size_t>(o.shape)];
      int best = -1;
      double most = 0;
      for (int s : walls) {
        const double l = Len(s);
        if (l < 2.1) continue;
        const double v = std::min(l, 5.0) * (row >= 0 && std::abs(plan::Dot(L.windows[static_cast<size_t>(row)].n, L.map.sides[static_cast<size_t>(s)].n)) > .5 ? .7 : 1) * r.Range(.85, 1.15);
        if (v > most && Free(s, l / 2, .9)) { most = v; best = s; }
      }
      if (best >= 0) {
        const double w = std::min(3.4, Len(best) - .5);
        if (Hang(Hung::Board, best, Len(best) / 2, 1.52, w, 1.16)) {
          boardOf[k] = static_cast<int>(L.hung.size()) - 1;
          if (r.Chance(.5)) { OnWall d = L.hung.back(); d.kind = Hung::Dial; d.y = 2.52; d.w = d.h = .36; L.hung.push_back(d); }
        }
      }
      if (o.kind == Class) Try(Hung::Timetable, o.shape == startShape ? 1 : .42, 1.55, .92, .70);
      Try(Hung::Map, .22, 1.6, 1.3, .95);
      for (int c = r.Int(4); c > 0; --c) Try(Hung::Drawing, .8, r.Range(1.35, 1.7), .34, .26);
    }
  }
  /** Corridors: doors that stay shut, dials, drawings in a row. Everything here comes after the furniture's own places are known. */
  void AlongCorridors() {
    const plan::Plan& m = L.map;
    const kit::Standing before(m, [](const plan::Prop& p) { return p.h; });
    int number = 11;
    for (size_t k = 0; k < m.sides.size(); ++k) {
      const plan::Side& s = m.sides[k];
      const int kind = m.shapes[static_cast<size_t>(s.shape)].kind, side = static_cast<int>(k);
      const double l = Len(side);
      if (s.y0 > 0 || l < 1.4 || kind != Hall) continue;
      for (double t = r.Range(.8, 2.4); t < l; ) {
        const double x = r();
        if (x < .42 && Free(side, t, .62) && F.Flush(On(side, t), s.n, .62)) {
          Take(side, t, .62);
          if (!before.Hides(On(side, t), s.n, .58, .1)) L.shuts.push_back({On(side, t), s.n, number, s.shape});
          number = number % 10 < 8 ? number + 1 : number + 3;
          if (number > 98) number = 11;
          t += r.Range(1.7, 3.6);
        } else if (x < .52) {
          if (l > 3) Hang(Hung::Dial, side, t, 2.5, .36, .36);
          t += 1.2;
        } else if (x < .80) { // a few drawings side by side
          for (int c = 1 + r.Int(5); c > 0; --c) { const double y = r.Range(1.42, 1.56); Hang(Hung::Drawing, side, t, y, .34, .26); t += .5; }
          t += r.Range(.5, 1.6);
        } else t += r.Range(.8, 2.2);
      }
    }
    L.hung.erase(std::remove_if(L.hung.begin(), L.hung.end(), [&](const OnWall& o) { return (o.kind == Hung::Drawing || o.kind == Hung::Map) && before.Hides(o.at, o.n, o.w / 2 + .02, o.y - o.h / 2 - .02); }), L.hung.end()); // behind a cupboard
  }

  // ---------------------------------------------------------------- lamps: windows are lamps too
  std::vector<std::pair<int, int>> day;
  void Lamps() {
    for (size_t k = 0; k < L.windows.size(); ++k) {
      Window& w = L.windows[k];
      if (L.windowOf[static_cast<size_t>(w.shape)] != static_cast<int>(k)) continue;
      const int kind = L.map.shapes[static_cast<size_t>(w.shape)].kind;
      if (L.map.FloorAt(w.at + w.n * .22) != w.shape) { L.windowOf[static_cast<size_t>(w.shape)] = -1; continue; } // another floor begins there
      plan::Lamp* l = F.AddLamp(w.at + w.n * .22, (kSill + HeadOf(kind)) / 2 + .1, std::atan2(w.n.z, w.n.x), .35 + .28 * w.count * (HeadOf(kind) - kSill) / 1.8, 0);
      if (!l) continue;
      l->side = true;
      w.lamp = static_cast<int>(L.map.lamps.size()) - 1;
      day.push_back({w.lamp, static_cast<int>(k)});
    }
    const auto Globe = [&](P2 q, double y, double turn, double power) { if (plan::Lamp* l = F.AddLamp(q, y, turn, power)) l->warm = true; };
    for (const Hall_& h : halls) {
      const Lot& l = h.lot;
      if (h.kind == Yard) { // the evening sky, as one large lamp
        if (plan::Lamp* p = F.AddLamp(l.Mid(), HighOf(Yard) - .3, l.turn, 2.6, 0)) { p->style = -1; day.push_back({static_cast<int>(L.map.lamps.size()) - 1, kSkyLamp}); }
        continue;
      }
      const int nu = 2;
      for (int i = 0; i < nu; ++i) Globe(l.At(l.u0 + l.W() * (i + .5) / nu, (l.v0 + l.v1) / 2), HighOf(h.kind) - 1.4, l.turn, .8);
    }
    for (const kit::Way& w : K.ways) {
      const double l = plan::Length(w.b - w.a);
      const P2 e = plan::Unit(w.b - w.a);
      const int n = std::max(1, static_cast<int>(std::lround(l / 7.5)));
      for (int k = 0; k < n; ++k) {
        const P2 q = w.a + e * (l * (k + .5) / n);
        const int s = K.Open(q);
        if (s < 0 || L.map.shapes[static_cast<size_t>(s)].kind != Hall || F.LampNear(q, 5.2) || L.map.Clear(q, 1) < .45) continue;
        Globe(q, kLampHeight, std::atan2(e.z, e.x), r.Range(.45, .62));
      }
    }
    for (const kit::Room& o : K.rooms) {
      if (Grand(o.kind) || L.windowOf[static_cast<size_t>(o.shape)] >= 0) continue;
      P2 at;
      if (!F.MiddleOf(o, &at)) continue;
      const double power = o.kind == Store ? .4 : r.Range(.5, .7);
      Globe(at, std::min(kLampHeight, HighOf(o.kind) - .5), o.lot.turn, o.kind == Clock ? 1.2 : power);
    }
    for (double side : {-1.95, 1.95}) Globe(P2{L.clock.x, L.clock.z} + L.clock.n * 1.5 + plan::Left(L.clock.n) * side, kLampHeight, std::atan2(L.clock.n.z, L.clock.n.x), .55); // on the clock
    // behind the shutters it is bright
    const P2 in{std::cos(L.door.turn), std::sin(L.door.turn)};
    for (double f : {2.2, 5.4}) if (K.Open(P2{L.door.x, L.door.z} + in * f) >= 0) if (plan::Lamp* l = F.AddLamp(P2{L.door.x, L.door.z} + in * f, 2.5, L.door.turn, 1.5)) l->style = -1;
  }

  // ---------------------------------------------------------------- furniture
  bool Put(Thing kind, P2 at, double turn, double w, double d, double h, int shape) { return F.Put(static_cast<int>(kind), at, turn, w, d, h, shape); }
  bool Against(Thing kind, double w, double d, double h, int shape, bool corner = false) { return F.Against(static_cast<int>(kind), w, d, h, shape, nullptr, nullptr, corner); }
  /** Which way something at a board's foot looks: its own +v is the board. */
  static double TurnTo(P2 n) { const P2 v = n * -1; return std::atan2(-v.x, v.z); }
  /** Rows of desks before a board; `about`: they look away from it. */
  void Rows(const kit::Room& o, P2 at, P2 n, double chance, bool small, bool about) {
    const double w = small ? .72 : 1.16, d = small ? .56 : .92, along = small ? .95 : 1.42, across = small ? 1.44 : 1.88; // one can walk between two columns
    const P2 s = plan::Left(n);
    const double turn = TurnTo(n) + (about ? kPi : 0), slant = r.Chance(.2) ? r.Range(-.06, .06) : 0;
    const double from = small ? 1.7 : 2.5;
    for (int i = 0; i < 9; ++i)
      for (int j = -5; j <= 5; ++j) {
        const double jitter = r.Range(-.03, .03), bend = r.Range(-.03, .03);
        if (!r.Chance(chance)) continue;
        const P2 q = at + n * (from + i * along + jitter) + s * (j * across);
        Put(small ? Thing::SmallDesk : Thing::Desk, q, turn + slant + bend, w, d, small ? .5 : .76, o.shape);
      }
  }
  void Furnish() {
    const P2 ck{L.clock.x, L.clock.z}, dr{L.door.x, L.door.z}, in{std::cos(L.door.turn), std::sin(L.door.turn)};
    F.Hold(plan::Strip(ck, ck + L.clock.n * 1.8, 3.6));
    F.Hold(plan::Strip(dr - in * 3.4, dr, 1.9));
    for (const Window& w : L.windows) { // radiators under windows, and nothing tall before them
      const double tn = TurnTo(w.n);
      const int kind = L.map.shapes[static_cast<size_t>(w.shape)].kind;
      if (kind != Yard && L.windowOf[static_cast<size_t>(w.shape)] >= 0 && r.Chance(.6)) Put(Thing::Radiator, w.at + w.n * .11 + plan::Left(w.n) * ((r.Int(w.count) - (w.count - 1) / 2.0) * kPitch), tn, 1.1, .16, .68, w.shape);
      F.Hold(plan::Strip(w.at, w.at + w.n * .3, w.count * kPitch - .7));
    }
    for (const OnWall& h : L.hung) if (h.kind == Hung::Board || h.kind == Hung::Lessons || h.kind == Hung::Timetable) F.Hold(plan::Strip(h.at, h.at + h.n * (h.kind == Hung::Board ? .75 : .6), h.w));
    for (size_t k = 0; k < K.rooms.size(); ++k) {
      const kit::Room& o = K.rooms[k];
      if (F.Walls(o.shape).empty()) continue;
      const double room = o.lot.W() * o.lot.D();
      const bool tiny = std::min(o.lot.W(), o.lot.D()) < 4.2;
      const OnWall* board = boardOf[k] >= 0 ? &L.hung[static_cast<size_t>(boardOf[k])] : nullptr;
      switch (o.kind) {
        case Class: {
          if (o.shape == startShape) { // one stands up from one's own place, at the back
            const P2 q = o.lot.Mid();
            const double yaw = plan::YawOf(board ? board->n * -1 : o.lot.U());
            L.start = {q.x, q.z, yaw};
            F.Hold(plan::Oblong(q, 1.5, 1.2, o.lot.turn));
          }
          const double full = r.Chance(.72) ? .96 : r.Range(.25, .7);
          if (board) {
            if (!tiny && r.Chance(.85)) Put(Thing::TeacherDesk, board->at + board->n * 1.35 + plan::Left(board->n) * (r.Range(-.4, .4) * board->w), TurnTo(board->n) + kPi, 1.35, .7, .78, o.shape);
            Rows(o, board->at, board->n, full, tiny, false);
          }
          for (int c = r.Int(3); c > 0; --c) Against(Thing::Cupboard, r.Range(.9, 1.3), .45, 1.95, o.shape, true);
          if (r.Chance(.55)) Against(Thing::WasteBin, .30, .30, .34, o.shape, true);
          if (!tiny && r.Chance(.5)) { const Thing t = r.Chance(.5) ? Thing::Pigeonholes : Thing::Showcase; Against(t, r.Range(1.1, 1.7), .36, 1.05, o.shape); }
          if (!tiny && r.Chance(.25)) Against(Thing::Table, r.Range(1.2, 1.8), .62, .76, o.shape);
          if (!tiny && r.Chance(.22)) Against(Thing::Easel, .74, .62, 1.62, o.shape, true);
          if (r.Chance(.25)) Against(Thing::Stacked, .46, .56, 1.42, o.shape, true);
          if (r.Chance(.16)) Against(Thing::Globe, .42, .42, 1.05, o.shape, true);
          if (r.Chance(.12)) { const double w = r.Range(.42, .6), h = r.Range(.3, 1.1); Against(Thing::Cartons, w, .42, h, o.shape, true); }
          if (!tiny && r.Chance(.12)) Against(Thing::Stove, .5, .5, 1.5, o.shape, true);
          if (room > 40 && r.Chance(.06)) Against(Thing::Organ, 1.2, .6, 1.15, o.shape);
          break;
        }
        case Odd: Odds(o, board); break;
        case Store:
          for (int c = 1 + static_cast<int>(room / 6); c > 0; --c) { const double w = r.Range(.9, 1.6); const Thing t = r.Chance(.7) ? Thing::Shelf : Thing::Cupboard; Against(t, w, .42, 1.98, o.shape); }
          if (r.Chance(.35)) Against(Thing::Piled, 1.3, 1.0, 1.7, o.shape, true);
          for (int c = r.Int(3); c > 0; --c) { const double w = r.Range(.42, .6), h = r.Range(.3, 1.2); Against(Thing::Cartons, w, .42, h, o.shape, true); }
          for (int c = r.Int(3); c > 0; --c) Against(Thing::Stacked, .46, .56, r.Range(1.3, 1.6), o.shape);
          if (r.Chance(.3)) Against(Thing::Easel, .74, .62, 1.62, o.shape, true);
          break;
        case Staff: case Clock: {
          if (o.kind == Staff && Put(Thing::Table, o.lot.Mid(), o.lot.turn, 2.2, 1.0, .76, o.shape)) for (int c = 0; c < 6; ++c) { const double e = c % 2 ? 1 : -1; Put(Thing::Chair, o.lot.Mid() + o.lot.U() * ((c / 2 - 1) * .72) + plan::Left(o.lot.U()) * (e * .8), o.lot.turn + (e > 0 ? kPi : 0), .42, .44, .88, o.shape); }
          for (int c = 0; c < 3; ++c) Against(c ? Thing::Cupboard : Thing::Shelf, r.Range(.9, 1.4), .45, 1.95, o.shape);
          if (r.Chance(.5)) Against(Thing::Globe, .42, .42, 1.05, o.shape, true);
          if (o.kind == Staff) { Against(Thing::Showcase, 1.4, .36, 1.05, o.shape); Against(Thing::Pigeonholes, 1.4, .36, 1.3, o.shape); }
          for (int c = r.Int(3); c > 0; --c) { const double w = r.Range(.42, .6), h = r.Range(.3, 1.1); Against(Thing::Cartons, w, .42, h, o.shape, true); }
          if (r.Chance(.6)) Against(Thing::WasteBin, .30, .30, .34, o.shape, true);
          break;
        }
        case Library: {
          const Lot& l = o.lot;
          for (double v = l.v0 + 2.0; v < l.v1 - 1.6; v += 2.1)
            for (double u = l.u0 + 1.6; u < l.u1 - 1.8; ) { const double w = 1.8; if (!r.Chance(.12)) Put(Thing::Shelf, l.At(u + w / 2, v), l.turn, w, .46, 2.15, o.shape); u += w + (r.Chance(.2) ? 1.3 : .02); }
          for (int c = 0; c < 6; ++c) Against(Thing::Shelf, 1.6, .42, 2.15, o.shape);
          break;
        }
        case Gym:
          for (int c = 0; c < 9; ++c) Against(Thing::Bars, 1.0, .16, 2.6, o.shape);
          for (int c = 0; c < 4; ++c) { const double u = r.Range(.2, .8), v = r.Range(.25, .75); Put(Thing::Horse, o.lot.At(o.lot.u0 + o.lot.W() * u, o.lot.v0 + o.lot.D() * v), o.lot.turn, 1.6, .5, 1.1, o.shape); }
          for (int c = 0; c < 8; ++c) Against(Thing::Bench, 2.2, .3, .42, o.shape);
          for (int c = 0; c < 4; ++c) Against(Thing::Stacked, .46, .56, 1.5, o.shape);
          break;
        case Assembly: {
          if (board) for (int i = 0; i < 9; ++i) for (int j = -8; j <= 8; ++j) { const double bend = r.Range(-.05, .05); if (j && r.Chance(.92)) Put(Thing::Chair, board->at + board->n * (3.4 + i * .95) + plan::Left(board->n) * (j * .62), TurnTo(board->n) + bend, .42, .44, .88, o.shape); }
          if (Against(Thing::Organ, 1.2, .6, 1.15, o.shape)) L.organs.push_back({L.map.props.back().x, L.map.props.back().z});
          break;
        }
        case Yard: {
          const Lot& l = o.lot;
          if (l.W() > 20) for (double e : {-.27, .27}) Put(Thing::Tree, l.At((l.u0 + l.u1) / 2 + e * l.W(), (l.v0 + l.v1) / 2), r.Range(0, 6), .9, .9, 6.4, o.shape);
          else Put(Thing::Tree, l.Mid(), r.Range(0, 6), .9, .9, 5.6, o.shape);
          for (double w : {1.9, 1.5, 1.2, 1.0}) if (Against(Thing::Trough, w, .5, .85, o.shape)) break; // most of a yard's walls are windows
          for (int c = 0; c < 7; ++c) Against(Thing::Bench, 1.8, .4, .45, o.shape);
          for (int c = 0; c < 2; ++c) Against(Thing::Stacked, .46, .56, 1.3, o.shape, true);
          break;
        }
        default: break;
      }
    }
    for (const kit::Way& y : K.ways) {
      if (y.w < 2.1 || !r.Chance(.88)) continue;
      const int s = K.Open((y.a + y.b) * .5);
      if (s < 0 || F.Walls(s).empty() || L.map.shapes[static_cast<size_t>(s)].kind != Hall) continue;
      const double far = std::hypot(y.b.x - y.a.x, y.b.z - y.a.z);
      for (int c = 1 + r.Int(2 + static_cast<int>(far / 9)); c > 0; --c) {
        const int what = r.Int(11);
        if (what > 8) { const double w = r.Range(1.2, 1.9), h = r.Range(.8, 1.3); Against(Thing::Pigeonholes, w, .34, h, s); }
        else if (what > 6) Against(Thing::Showcase, r.Range(1.2, 1.8), .36, 1.9, s);
        else if (what == 6) Against(Thing::WasteBin, .30, .30, .34, s);
        else if (what < 3) Against(Thing::Rail, 1.6, .34, 1.72, s); // coat hooks over a low bench
        else if (what < 5) Against(Thing::Bench, 1.8, .32, .45, s);
        else Against(Thing::Cupboard, 1.1, .42, 1.95, s);
      }
    }
  }
  /** A classroom that is not quite right. */
  void Odds(const kit::Room& o, const OnWall* board) {
    const int what = r.Int(6);
    const Lot& l = o.lot;
    if (what == 0 && board) Rows(o, board->at, board->n, .97, false, true);                         // all with their backs to the board
    else if (what == 1) Put(Thing::Desk, l.Mid(), l.turn + r.Range(0, 6), 1.16, .92, .76, o.shape); // one
    else if (what == 2) for (int k = 0; k < 6; ++k) Against(Thing::Piled, 1.3, 1.0, 1.7, o.shape, k < 2);
    else if (what == 3) for (int k = 0; k < 14; ++k) Against(Thing::Chair, .42, .44, .88, o.shape); // chairs, faces to the wall
    else if (what == 4 && board) Rows(o, board->at, board->n, 1, true, false);                      // far too small
    else { const int n = 7; for (int k = 0; k < n; ++k) { const double a = 2 * kPi * k / n, q = std::min(1.7, std::min(l.W(), l.D()) / 2 - .5); Put(Thing::Chair, l.Mid() + P2{std::cos(a), std::sin(a)} * q, a + kPi / 2, .42, .44, .88, o.shape); } }
  }

  void Lessons() {
    int many[5] = {4, 5, 6, 7, 8};
    for (int k = 5; k > 1; --k) std::swap(many[k - 1], many[r.Int(k)]);
    for (int k = 0; k < 5; ++k) L.week.lessons[k] = many[k];
    L.week.today = r.Int(5);
    int t = 120 + 5 * r.Int(5); // from eight in the morning on
    for (int k = 0; k < 8; ++k) {
      t += r.Chance(.5) ? 45 : 50;
      L.week.ends[k] = t;
      t += k == 3 ? 45 + 5 * r.Int(4) : r.Chance(.6) ? 10 : 15;
    }
  }

  void Sort() {
    for (const kit::Gap& g : F.Doorways()) {
      Opening o;
      o.a = g.a;
      o.b = g.b;
      o.n = g.n;
      o.w = g.w;
      o.h = kDoorHigh;
      const int a = L.map.FloorAt(g.a - g.n * .2), b = L.map.FloorAt(g.b + g.n * .2);
      o.from = a >= 0 ? L.map.shapes[static_cast<size_t>(a)].kind : Hall;
      o.to = b >= 0 ? L.map.shapes[static_cast<size_t>(b)].kind : Hall;
      L.openings.push_back(o);
    }
    L.dayOf.assign(L.map.lamps.size(), -1);
    for (const auto& d : day) L.dayOf[static_cast<size_t>(d.first)] = d.second;
    L.dressing.assign(L.map.chunks.size(), {});
    const auto Of = [&](int shape) -> Dressing& { return L.dressing[static_cast<size_t>(L.map.ChunkOf(shape))]; };
    for (size_t k = 0; k < L.openings.size(); ++k) { const int s = L.map.FloorAt((L.openings[k].a + L.openings[k].b) * .5); if (s >= 0) Of(s).openings.push_back(static_cast<int>(k)); }
    for (size_t k = 0; k < L.shuts.size(); ++k) Of(L.shuts[k].shape).shuts.push_back(static_cast<int>(k));
    for (size_t k = 0; k < L.windows.size(); ++k) Of(L.windows[k].shape).windows.push_back(static_cast<int>(k));
    for (size_t k = 0; k < L.hung.size(); ++k) Of(L.hung[k].shape).hung.push_back(static_cast<int>(k));
    for (const kit::Room& o : K.rooms) L.rooms += L.map.FloorAt(o.lot.Mid()) >= 0 && !F.Walls(o.shape).empty();
  }
};

} // namespace

bool Build(Level& level, uint32_t seed) {
  level = Level{};
  level.seed = seed;
  level.map.w = kWide;
  level.map.d = kDeep;
  Builder b(level, Hash(seed, 4, 410));
  b.AddZone(0);
  b.Lessons();
  b.Districts();
  b.Tangle(40, 20, 46, false);
  for (int k = 0; k < 6; ++k) {
    const int zone = b.AddZone(0);
    const double l = b.r.Range(100, 220), a = b.r.Range(0, 2 * kPi);
    const P2 at{b.r.Range(50, kWide - 50), b.r.Range(45, kDeep - 45)};
    b.K.Avenue(at, a, l, 3.2, Hall, zone, kHallHeight);
  }
  b.Tangle(14, 11, 22, true);
  b.Halls();
  b.K.Folds(24, Hall, Folded, kHallHeight, [&](const Poly& p) { for (const Poly& o : b.halo) if (plan::Meet(p, o)) return false; return true; });
  b.Sites();
  b.K.Join(Doorway, kDoorHigh, [&](const kit::Space& x, const kit::Space& y, const Kit&) { return b.RuleOf(x, y); });
  b.Plain();
  if (!b.Choose()) return false;
  b.F.Begin();
  b.Windows();
  b.Lamps();
  b.Boards();
  b.Furnish();
  const P2 clock = P2{level.clock.x, level.clock.z} + level.clock.n * .9, in{std::cos(level.door.turn), std::sin(level.door.turn)};
  if (!b.F.ClearWays({{level.start.x, level.start.z}, clock, P2{level.door.x, level.door.z} - in * 1.6}, 3, -1)) return false;
  b.AlongCorridors();
  level.map.Group();
  b.Sort();
  return true;
}

uint32_t Print(const Level& level) {
  uint32_t h = Hash(level.seed, static_cast<uint32_t>(level.map.lamps.size()), static_cast<uint32_t>(level.windows.size()));
  for (const plan::Lamp& l : level.map.lamps) h = Hash(h, static_cast<uint32_t>(std::lround(l.x * 20)), static_cast<uint32_t>(std::lround(l.z * 20)));
  h = Hash(h, static_cast<uint32_t>(level.week.Right()), static_cast<uint32_t>(std::lround(level.clock.x * 20)));
  return h;
}

// ------------------------------------------------------------------ the sun
Sun SunAt(double minutes) {
  const double f = std::clamp(minutes / kDay, 0.0, 1.0), up = std::sin(kPi * f);
  const double high = (4 + 50 * up) * kPi / 180, a = kPi * f; // from east through south to west
  Sun s;
  s.to = {std::cos(a) * std::cos(high), std::sin(high), std::sin(a) * std::cos(high)};
  const double day = std::min(1.0, up / .8);
  s.lux = 640 + 1260 * day;
  s.r = 1;
  s.g = .33 + .59 * day;
  s.b = .08 + .70 * day;
  s.sky = {190 + 330 * day, 1 - .10 * day, .74 + .22 * day, .52 + .48 * day};
  return s;
}
double Facing(const Window& w, const Sun& sun) { return std::max(0.0, -(sun.to.x * w.n.x + sun.to.z * w.n.z)); }

Light Daylight(const Level& level, int lamp, const Sun& sun) {
  const int k = level.dayOf[static_cast<size_t>(lamp)];
  const double sky = .45 * (sun.sky.much / 190);
  Light l{sky, sun.sky.r, sun.sky.g, sun.sky.b};
  if (k < 0) return l;
  const double in = 1.5 * (sun.lux / 640) * Facing(level.windows[static_cast<size_t>(k)], sun); // what falls on the floor and comes back from it
  l.much = sky + in;
  l.r = (sky * sun.sky.r + in * sun.r) / l.much; l.g = (sky * sun.sky.g + in * sun.g) / l.much; l.b = (sky * sun.sky.b + in * sun.b) / l.much;
  return l;
}

double SunThrough(double u, double d, double y, P2 n, int count, double head, const Sun& sun) {
  const double out = -(sun.to.x * n.x + sun.to.z * n.z);
  if (count < 1 || out < .03 || d < -.2) return 0;
  const P2 s = plan::Left(n);
  const double t = std::max(0.0, d) / out, a = u + (sun.to.x * s.x + sun.to.z * s.z) * t, b = y + sun.to.y * t;
  const double soft = .015 + .012 * t;
  const auto Edge = [&](double inside) { return std::clamp(inside / soft + .5, 0.0, 1.0); };
  const auto Bar = [&](double away, double half) { return 1 - std::clamp((half - std::abs(away)) / soft + .5, 0.0, 1.0) * std::min(1.0, 2 * half / soft); };
  const double from = a / kPitch + count / 2.0;
  if (from < 0 || from > count) return 0;
  const double x = (from - std::floor(from) - .5) * kPitch, up = (b - kSill) / (head - kSill);
  return Edge(kPane / 2 - std::abs(x)) * Edge(b - kSill) * Edge(head - b) * Bar(x, .03) * Bar((up - .36) * (head - kSill), .02) * Bar((up - .70) * (head - kSill), .035);
}

// ------------------------------------------------------------------ the clock
V3 PlaceOf(const Level& level, Part wheel) {
  const P2 s = plan::Left(level.clock.n) * (wheel == Part::Hours ? -.62 : wheel == Part::Minutes ? .62 : 0);
  const P2 at = P2{level.clock.x, level.clock.z} + level.clock.n * .22 + s;
  return {at.x, wheel == Part::None ? 2.75 : 1.08, at.z};
}
Part AimedAt(const Level& level, V3 eye, V3 look) {
  Part best = Part::None;
  double least = 1;
  for (Part p : {Part::Hours, Part::Minutes}) {
    const V3 at = PlaceOf(level, p), d{at.x - eye.x, at.y - eye.y, at.z - eye.z};
    const double far2 = d.x * d.x + d.y * d.y + d.z * d.z, ahead = d.x * look.x + d.y * look.y + d.z * look.z;
    if (far2 > 2.0 * 2.0 || ahead <= 0) continue;
    const double miss = std::sqrt(std::max(0.0, far2 - ahead * ahead)) / .36;
    if (miss < least) { least = miss; best = p; }
  }
  return best;
}

int Over(const Week& week, int minutes) {
  int n = 0;
  for (int e : week.ends) n += e <= minutes;
  return n;
}
void Clockwork::Turn(Part wheel) {
  if (open || wheel == Part::None) return;
  minutes = (minutes + (wheel == Part::Hours ? 60 : kStep)) % kDay;
  rest = 0;
}
bool Clockwork::Tick(double seconds, const Week& week) {
  // the hands go on to where they were set, always forwards
  double left = std::fmod(minutes - shown + 2.0 * kDay, static_cast<double>(kDay));
  if (left > 1e-6) {
    const double step = std::max(40.0, left * 2.2) * seconds;
    shown = step >= left ? minutes : std::fmod(shown + step, static_cast<double>(kDay));
    return false;
  }
  if (rest < 0) return false;
  rest += seconds;
  if (rest < kRestSeconds) return false;
  rest = -1;
  open = minutes == week.Right();
  return true;
}

bool PastDoor(const Level& level, double x, double z) {
  const P2 in{std::cos(level.door.turn), std::sin(level.door.turn)}, d = P2{x, z} - P2{level.door.x, level.door.z};
  return plan::Dot(d, in) > 2.2 && plan::Dot(d, in) < 5.8 && std::abs(plan::Cross(in, d)) < level.door.w;
}

} // namespace school
} // namespace yr
