#include "Core/YRHotel.h"

#include "Core/YRRng.h"
#include "YRPlanKit.h"

#include <algorithm>
#include <cmath>

namespace yr {
namespace hotel {

using kit::Kit;
using kit::kPi;
using kit::Lot;
using plan::P2;
using plan::Poly;

namespace {

constexpr double kBackHeight = 2.6, kBathHeight = 2.5, kDoorHigh = 2.1;
double HighOf(int kind) {
  switch (kind) {
    case Back: case Staff: return kBackHeight;
    case Bath: return kBathHeight;
    case Lounge: return 3.7;
    case Dining: return 4.3;
    case Ball: return 5.8;
    default: return kHallHeight;
  }
}
bool Grand(int kind) { return kind == Lounge || kind == Dining || kind == Ball; }

struct Builder {
  Level& L;
  Rng r;
  Kit K;
  Builder(Level& level, uint32_t seed) : L(level), r(seed), K(level.map, r) {}

  // ---------------------------------------------------------------- blocks of rooms
  int AddZone(double turn, bool staff) {
    L.zones.push_back({turn, staff, r.Int(4)});
    return static_cast<int>(L.zones.size()) - 1;
  }
  /** A guest room, sometimes with a bathroom of its own in a corner; many are locked and are never seen inside. */
  void GuestRoom(const Lot& l, int zone) {
    if (l.W() < 2.6 || l.D() < 2.6) { if (l.W() > 1.8 && l.D() > 1.8 && r.Chance(.4)) K.AddRoom(l, Odd, zone, kHallHeight); return; }
    if (r.Chance(.25)) return;
    if (l.W() < 4.6 && l.D() < 4.6 && r.Chance(.12)) { K.AddRoom(l, Staff, zone, kBackHeight); return; } // linen
    if (r.Chance(.05)) { K.AddRoom(l, Odd, zone, kHallHeight); return; }
    const int room = K.AddRoom(l, Guest, zone, kHallHeight);
    if (l.W() < 4.3 || l.D() < 4.3 || !r.Chance(.62)) return;
    const double bw = r.Range(2.1, 2.5), bd = r.Range(1.9, 2.4);
    const bool right = r.Chance(.5), up = r.Chance(.5);
    const Lot b = l.Part(right ? l.u1 - bw - .3 : l.u0, up ? l.v1 - bd - .3 : l.v0, right ? l.u1 : l.u0 + bw + .3, up ? l.v1 : l.v0 + bd + .3);
    K.Fill(b.Shape(), zone);
    K.AddRoom(b, Bath, zone, kBathHeight, room);
  }
  void StaffRoom(const Lot& l, int zone) {
    if (l.W() < 1.8 || l.D() < 1.8 || r.Chance(.16)) return;
    K.AddRoom(l, Staff, zone, kBackHeight);
  }
  void Guests(const Lot& l, int zone) { K.Split(l, r.Range(5.4, 7.4), 2.9, .4, [&](const Lot& q) { GuestRoom(q, zone); }); }
  void Workers(const Lot& l, int zone) { K.Split(l, r.Range(4, 7.5), 2.3, .4, [&](const Lot& q) { StaffRoom(q, zone); }); }
  void Block(const Lot& l, bool staff) {
    const int zone = AddZone(l.turn, staff);
    kit::Bands how;
    how.kind = staff ? Back : Hall;
    how.height = staff ? kBackHeight : kHallHeight;
    if (staff) { how.cor0 = 1.65; how.cor1 = 1.95; how.band0 = 4; how.band1 = 8; how.block0 = 7; how.block1 = 17; how.cross = .85; }
    else { how.cor0 = 2.1; how.cor1 = 2.7; how.band0 = 5; how.band1 = 11.5; how.block0 = 8; how.block1 = 20; how.cross = .8; }
    K.Divide(l, how, zone, [&](const Lot& q) { if (staff) Workers(q, zone); else Guests(q, zone); });
  }
  void Districts() {
    int n = 0;
    K.Split(Lot::Round({kWide / 2, kDeep / 2}, kWide - 4, kDeep - 4, 0), 74, 34, .3, [&](const Lot& l) { Block(l.Inset(.1), n++ % 5 == 3); });
  }

  // ---------------------------------------------------------------- pieces turned out of line
  void Tangle(int count, double least, double most) {
    for (int k = 0; k < count; ++k) {
      const double w = r.Range(least, most), d = r.Range(least, most) * .85, turn = r.Range(8, 38) * (r.Chance(.5) ? 1 : -1) * kPi / 180;
      const double edge = std::hypot(w, d) / 2 + 3;
      const Lot l = Lot::Round({r.Range(edge, kWide - edge), r.Range(edge, kDeep - edge)}, w, d, turn);
      K.Fill(l.Shape(), 0);
      const Lot in = l.Inset(kit::kHalfWall);
      const int what = r.Int(10);
      if (what < 3) { // small rooms with no corridor at all, from one into the next
        const bool staff = r.Chance(.5);
        const int zone = AddZone(turn, staff);
        K.Split(in, 3.8, 2.1, .3, [&](const Lot& q) { K.AddRoom(q, staff ? Staff : r.Chance(.2) ? Odd : Guest, zone, staff ? kBackHeight : kHallHeight); });
      } else if (what < 6) { // corridors in rings round a room or two
        const int zone = AddZone(turn, false);
        const double room = std::min(in.W(), in.D());
        const Lot mid = K.Rings(in, room > 24 ? 3 : room > 15 ? 2 : 1, 1.75, r.Range(.35, 2.6), Hall, zone, kHallHeight);
        if (std::min(mid.W(), mid.D()) > 2.4) Guests(mid.Inset(-.02), zone);
      } else {
        Block(in, what == 9);
      }
    }
  }

  // ---------------------------------------------------------------- halls
  struct Hall_ { Lot lot; int kind, zone, shape; };
  std::vector<Hall_> halls;
  void Halls() {
    std::vector<std::pair<int, P2>> want;
    for (int k = 0; k < 5; ++k) want.push_back({Ball, {30, 22}});
    for (int k = 0; k < 5; ++k) want.push_back({Dining, {r.Range(19, 26), r.Range(12, 17)}});
    for (int k = 0; k < 14; ++k) want.push_back({Lounge, {r.Range(12, 18), r.Range(9.5, 13)}});
    std::vector<Poly> held;
    for (const auto& h : want) {
      const int rings = h.first == Ball ? 3 : 1 + r.Int(2);
      const double wide = 2.25, wall = h.first == Ball ? .45 : .4, more = 2 * rings * (wide + wall) + .6;
      const double w = h.second.x + more, d = h.second.z + more;
      for (int t = 0; t < 700; ++t) {
        const double turn = r.Chance(.45) ? (r.Chance(.5) ? 0 : kPi / 2) : r.Range(8, 38) * (r.Chance(.5) ? 1 : -1) * kPi / 180;
        const double ex = (std::abs(std::cos(turn)) * w + std::abs(std::sin(turn)) * d) / 2 + 9, ez = (std::abs(std::sin(turn)) * w + std::abs(std::cos(turn)) * d) / 2 + 9;
        const P2 at{r.Range(ex, kWide - ex), r.Range(ez, kDeep - ez)};
        const Lot l = Lot::Round(at, w, d, turn);
        const Poly foot = Lot::Round(at, w + 9, d + 9, turn).Shape();
        bool ok = true;
        for (const Poly& o : held) ok = ok && !plan::Meet(foot, o);
        if (!ok) continue;
        held.push_back(foot);
        const int zone = AddZone(turn, false);
        K.Fill(l.Shape(), zone);
        const Lot mid = K.Rings(l.Inset(.3), rings, wide, wall, Hall, zone, kHallHeight);
        const int shape = K.Lay(mid.Shape(), h.first, zone, HighOf(h.first));
        kit::Room o;
        o.lot = mid;
        o.kind = h.first;
        o.zone = zone;
        o.shape = shape;
        K.rooms.push_back(o);
        halls.push_back({mid, h.first, zone, shape});
        // pillars along the walls of the large ones
        if (h.first != Lounge) {
          const double in = h.first == Ball ? 2.6 : 2.0, step = 4.4;
          const int nu = std::max(2, static_cast<int>(std::lround((mid.W() - 2 * in) / step))), nv = std::max(2, static_cast<int>(std::lround((mid.D() - 2 * in) / step)));
          for (int i = 0; i <= nu; ++i)
            for (int j = 0; j <= nv; ++j) {
              if (i > 0 && i < nu && j > 0 && j < nv) continue;
              const P2 q = mid.At(mid.u0 + in + (mid.W() - 2 * in) * i / nu, mid.v0 + in + (mid.D() - 2 * in) * j / nv);
              columns.push_back({q, turn, h.first == Ball ? .36 : .28, shape});
            }
        }
        break;
      }
    }
    for (const Column_& c : columns) K.Fill(plan::Regular(c.at, c.half, 8, c.turn), 0);
    halo = held;
  }
  struct Column_ { P2 at; double turn, half; int shape; };
  std::vector<Column_> columns;
  std::vector<Poly> halo;

  // ---------------------------------------------------------------- the way out
  struct Site { P2 mid, n; double half; int zone; };
  std::vector<Site> sites;
  /** Places beside corridors where the door out could stand, with ground behind it. */
  void Sites() {
    for (int t = 0; t < 40000 && sites.size() < 16; ++t) {
      const kit::Way& w = K.ways[static_cast<size_t>(r.Int(static_cast<int>(K.ways.size())))];
      if (w.kind != Hall || plan::Length(w.b - w.a) < 7) continue;
      const P2 e = plan::Unit(w.b - w.a), n = plan::Left(e) * (r.Chance(.5) ? 1 : -1), m = w.a + (w.b - w.a) * r.Range(.3, .7);
      if (m.x < 40 || m.z < 40 || m.x > kWide - 40 || m.z > kDeep - 40) continue;
      double near = 1e9; // it begins in a lounge, and the door is not far from there
      for (const Hall_& h : halls) if (h.kind == Lounge) near = std::min(near, plan::Length(h.lot.Mid() - m));
      if (near < 20 || near > 46) continue;
      bool apart = true;
      for (const Site& o : sites) apart = apart && plan::Length(o.mid - m) > 25;
      if (!apart) continue;
      const double half = w.w / 2;
      bool ok = true;
      for (double a : {-1.6, -.8, 0.0, .8, 1.6}) {
        for (double b : {-half + .2, 0.0, half - .2}) { const int o = K.Open(m + e * a + n * b); ok = ok && o >= 0 && L.map.shapes[static_cast<size_t>(o)].kind == Hall; }
        ok = ok && K.Open(m + e * a + n * (half + .13)) < 0;
      }
      const Poly behind = plan::Strip(m + n * (half + .02), m + n * (half + 5.6), 2.5);
      for (const Poly& p : K.kept) ok = ok && !plan::Meet(p, behind, -1);
      for (const Poly& p : halo) ok = ok && !plan::Meet(p, behind);
      if (!ok) continue;
      K.Fill(plan::Strip(m + n * half, m + n * (half + 5.6), 2.5), w.zone);
      K.kept.push_back(plan::Strip(m - n * half, m + n * (half + 5.7), 3.4));
      sites.push_back({m, n, half, w.zone});
    }
  }

  /** What a doorway between two spaces is worth. */
  kit::Rule RuleOf(const kit::Space& a, const kit::Space& b) const {
    const kit::Space& p = a.kind <= b.kind ? a : b;
    const kit::Space& q = a.kind <= b.kind ? b : a;
    const auto is = [&](int x, int y) { return p.kind == x && q.kind == y; };
    kit::Rule o{4, .04, 1.0, 1.0};
    if (p.kind == Bath || q.kind == Bath) {
      const kit::Space& bath = p.kind == Bath ? p : q;
      const kit::Space& other = p.kind == Bath ? q : p;
      const bool own = bath.room >= 0 && other.room >= 0 && K.rooms[static_cast<size_t>(bath.room)].within == other.room;
      return own ? kit::Rule{.02, 0, 1.0, 1.0} : kit::Rule{60, 0, 1.0, 1.0};
    }
    if (q.kind == Folded || p.kind == Folded) o = {.2, 1, 1.0, 1.2};
    else if (is(Hall, Hall)) o = {.7, .55, 1.4, 2.1};
    else if (is(Hall, Guest)) o = {1, .06, 1.0, 1.0};
    else if (is(Hall, Odd)) o = {1.2, .3, 1.0, 1.0};
    else if (p.kind == Hall && Grand(q.kind)) o = {.3, .9, 1.7, 2.3};
    else if (is(Hall, Back)) o = {2.2, .16, 1.0, 1.1};
    else if (is(Hall, Staff)) o = {3, .1, 1.0, 1.0};
    else if (is(Back, Back)) o = {.8, .5, 1.1, 1.3};
    else if (is(Back, Staff)) o = {1, .16, 1.0, 1.1};
    else if (is(Staff, Staff)) o = {2.2, .16, 1.0, 1.0};
    else if (is(Guest, Guest)) o = {3, .05, 1.0, 1.0};
    if (a.zone != b.zone && !Grand(q.kind)) { o.cost *= 2.6; o.more *= .4; }
    return o;
  }

  // ---------------------------------------------------------------- choosing where it begins and ends
  std::vector<uint8_t> passable;
  int BestSide(int shape, double least, P2* at, P2* n) {
    int best = -1;
    double most = least;
    for (size_t k = 0; k < L.map.sides.size(); ++k) {
      const plan::Side& s = L.map.sides[k];
      if (s.shape != shape || s.y0 > 0) continue;
      const double l = plan::Length(s.b - s.a);
      if (l > most) { most = l; best = static_cast<int>(k); *at = (s.a + s.b) * .5; *n = s.n; }
    }
    return best;
  }
  bool Choose() {
    passable = K.Passable();
    std::vector<size_t> staff;
    for (size_t k = 0; k < K.rooms.size(); ++k) if (K.rooms[k].kind == Staff && std::min(K.rooms[k].lot.W(), K.rooms[k].lot.D()) > 2.4) staff.push_back(k);
    for (size_t k = staff.size(); k > 1; --k) std::swap(staff[k - 1], staff[static_cast<size_t>(r.Int(static_cast<int>(k)))]);
    for (const Site& s : sites) {
      const P2 before = s.mid;
      if (K.Open(before) < 0) continue;
      const std::vector<float> d = K.Walk(before, passable, 200);
      // it begins in a lounge near by
      const Hall_* lobby = nullptr;
      P2 stand;
      for (const Hall_& h : halls) {
        if (h.kind != Lounge) continue;
        const P2 q = h.lot.At(h.lot.u0 + h.lot.W() * .22, (h.lot.v0 + h.lot.v1) / 2);
        const int c = K.NearCell(q, passable);
        if (c < 0 || d[static_cast<size_t>(c)] > 85 || d[static_cast<size_t>(c)] < 14) continue;
        if (!lobby || d[static_cast<size_t>(c)] < d[static_cast<size_t>(K.NearCell(stand, passable))]) { lobby = &h; stand = q; }
      }
      if (!lobby) continue;
      for (size_t t : staff) {
        const kit::Room& o = K.rooms[t];
        const int c = K.NearCell(o.lot.Mid(), passable);
        if (c < 0 || K.Open(o.lot.Mid()) != o.shape || d[static_cast<size_t>(c)] < 120 || d[static_cast<size_t>(c)] > 175) continue;
        if (plan::Length(o.lot.Mid() - s.mid) < 45) continue;
        P2 at, n;
        if (BestSide(o.shape, 1.7, &at, &n) < 0) continue;
        if (K.Open(at + n * .5) != o.shape || K.NearCell(at + n * .7, passable) < 0) continue;
        L.lever = {at.x, at.z, n};
        L.leverWalk = d[static_cast<size_t>(c)];
        leverShape = o.shape;
        // open the way behind the door
        const P2 a = s.mid + s.n * s.half;
        const auto Lay = [&](double f, double to, double w, double h) { L.map.shapes.reserve(L.map.shapes.size() + 1); K.Lay(plan::Strip(a + s.n * f, a + s.n * to, w), WayOut, s.zone, h); };
        Lay(0, .34, 1.4, 2.4);
        Lay(.34, 5.0, 1.1, 2.1);
        L.door = {(a + s.n * .34).x, (a + s.n * .34).z, std::atan2(s.n.z, s.n.x), 1.0, 2.1};
        L.start = {stand.x, stand.z, plan::YawOf(lobby->lot.U())};
        lobbyShape = lobby->shape;
        L.map.Finish();
        return true;
      }
    }
    return false;
  }
  int leverShape = -1, lobbyShape = -1;

  // ---------------------------------------------------------------- lamps
  std::vector<std::vector<int>> lampBins;
  int Bin(P2 q) const { return std::min(59, std::max(0, static_cast<int>(q.x / 8))) + 60 * std::min(47, std::max(0, static_cast<int>(q.z / 8))); }
  bool LampNear(P2 q, double within) const {
    for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i) for (int k : lampBins[static_cast<size_t>(Bin(q + P2{i * 8.0, j * 8.0}))]) if (std::hypot(L.map.lamps[static_cast<size_t>(k)].x - q.x, L.map.lamps[static_cast<size_t>(k)].z - q.z) < within) return true;
    return false;
  }
  bool AddLamp(P2 q, double y, double turn, double power) {
    const int s = L.map.FloorAt(q);
    if (s < 0) return false;
    const double high = L.map.shapes[static_cast<size_t>(s)].height;
    for (int k = 0; k < 4; ++k) if (std::abs(L.map.HeightAt(q + P2{std::cos(k * kPi / 2), std::sin(k * kPi / 2)} * .3) - high) > .01) return false;
    plan::Lamp l;
    l.x = q.x;
    l.z = q.z;
    l.y = y;
    l.turn = turn;
    l.power = power;
    l.shape = s;
    l.zone = 0;
    l.warm = true;
    l.within = y < 2.4;
    l.key = Hash(L.seed, static_cast<uint32_t>(L.map.lamps.size()), 71);
    lampBins[static_cast<size_t>(Bin(q))].push_back(static_cast<int>(L.map.lamps.size()));
    L.map.lamps.push_back(l);
    return true;
  }
  void Lamps() {
    lampBins.assign(60 * 48, {});
    for (const Hall_& h : halls) {
      const Lot& l = h.lot;
      const int nu = h.kind == Ball ? 3 : h.kind == Dining ? 3 : 2, nv = h.kind == Ball ? 2 : 1;
      for (int i = 0; i < nu; ++i)
        for (int j = 0; j < nv; ++j) AddLamp(l.At(l.u0 + l.W() * (i + .5) / nu, l.v0 + l.D() * (j + .5) / nv), HighOf(h.kind) - (h.kind == Ball ? 1.9 : h.kind == Dining ? 1.25 : .95), l.turn, h.kind == Ball ? 1.6 : 1.25);
    }
    for (const kit::Way& w : K.ways) {
      const double l = plan::Length(w.b - w.a);
      const P2 e = plan::Unit(w.b - w.a);
      const int n = std::max(1, static_cast<int>(std::lround(l / 6.6)));
      for (int k = 0; k < n; ++k) {
        const P2 q = w.a + e * (l * (k + .5) / n);
        const int s = K.Open(q);
        if (s < 0 || L.map.shapes[static_cast<size_t>(s)].kind != w.kind || LampNear(q, 3.6) || L.map.Clear(q, 1) < .45) continue;
        AddLamp(q, kLampHeight, std::atan2(e.z, e.x), r.Range(.62, .8));
      }
    }
    for (const kit::Room& o : K.rooms) {
      if (Grand(o.kind)) continue;
      // in the middle; where that has been cut away, wherever there is most room
      P2 at = o.lot.Mid();
      if (L.map.FloorAt(at) != o.shape || L.map.Clear(at, .8) < .55) {
        double most = .4;
        bool any = false;
        for (int k = 0; k < 24; ++k) {
          const P2 q = o.lot.At(o.lot.u0 + o.lot.W() * r(), o.lot.v0 + o.lot.D() * r());
          if (L.map.FloorAt(q) != o.shape) continue;
          const double c = L.map.Clear(q, 2);
          if (c > most) { most = c; at = q; any = true; }
        }
        if (!any) continue;
      }
      AddLamp(at, o.kind == Bath ? 2.12 : kLampHeight, o.lot.turn, o.kind == Guest ? r.Range(.6, .85) : o.kind == Bath ? .5 : .65);
    }
  }

  // ---------------------------------------------------------------- doors, pictures
  /** Taken lengths of the walls, by side. */
  void OnWalls() {
    const plan::Plan& m = L.map;
    int number = 101;
    for (size_t k = 0; k < m.sides.size(); ++k) {
      const plan::Side& s = m.sides[k];
      const plan::Shape& o = m.shapes[static_cast<size_t>(s.shape)];
      const double l = plan::Length(s.b - s.a);
      if (s.y0 > 0 || l < 1.1 || o.kind == Doorway || o.kind == WayOut || o.kind == Folded || o.kind == Bath) continue;
      const P2 e = plan::Unit(s.b - s.a);
      const auto Flat = [&](double t, double half) { return t - half > .12 && t + half < l - .12; };
      const auto Free = [&](double t, double half) { // nothing of the lever's or of the door out
        const P2 q = s.a + e * t;
        return plan::Length(q - P2{L.lever.x, L.lever.z}) > half + 1.1 && plan::Length(q - P2{L.door.x, L.door.z}) > half + 1.4;
      };
      if (o.kind == Hall || o.kind == Back) {
        double t = r.Range(.8, 2.6);
        while (t < l) {
          const double x = r();
          if (x < (o.kind == Hall ? .55 : .3) && Flat(t, .62) && Free(t, .7) && Flush(s.a + e * t, s.n, .6)) {
            L.shuts.push_back({s.a + e * t, s.n, number, s.shape});
            number += 1 + r.Int(3);
            if (number > 999) number = 101;
            t += r.Range(1.5, 3.4);
          } else if (o.kind == Hall && x < .85) {
            Hang(s.a + e * t, s.n, s.shape, Flat(t, .5) && Free(t, .6));
            t += r.Range(1.1, 2.6);
          } else t += r.Range(.8, 2);
        }
      } else if (o.kind != Staff && o.kind != Odd && r.Chance(Grand(o.kind) ? .9 : .5)) {
        for (double t = r.Range(.7, 2); t < l - .5; t += r.Range(2, 4.5)) Hang(s.a + e * t, s.n, s.shape, Flat(t, .5) && Free(t, .6));
      }
    }
  }
  bool Flush(P2 at, P2 n, double half) const {
    for (double t : {-half, 0.0, half}) { const P2 q = at + plan::Left(n) * t; if (L.map.FloorAt(q + n * .05) < 0 || L.map.FloorAt(q - n * .02) >= 0) return false; }
    return true;
  }
  void Hang(P2 at, P2 n, int shape, bool ok) {
    if (!ok || !Flush(at, n, .4)) return;
    Picture p;
    p.at = at;
    p.n = n;
    p.shape = shape;
    const bool tall = r.Chance(.4);
    p.w = tall ? r.Range(.34, .46) : r.Range(.48, .72);
    p.h = tall ? r.Range(.46, .62) : r.Range(.34, .5);
    p.look = r.Int(12);
    L.pictures.push_back(p);
  }

  // ---------------------------------------------------------------- furniture
  std::vector<std::vector<Poly>> feet; // by bin: what stands and what must stay free
  std::vector<int> roomOfShape;
  int FootBin(P2 q) const { return std::min(119, std::max(0, static_cast<int>(q.x / 4))) + 120 * std::min(95, std::max(0, static_cast<int>(q.z / 4))); }
  template <class Fn> void FootBins(const Poly& p, Fn fn) {
    double x0 = 1e9, x1 = -1e9, z0 = 1e9, z1 = -1e9;
    for (P2 q : p) { x0 = std::min(x0, q.x); x1 = std::max(x1, q.x); z0 = std::min(z0, q.z); z1 = std::max(z1, q.z); }
    for (int j = std::max(0, static_cast<int>(z0 / 4)); j <= std::min(95, static_cast<int>(z1 / 4)); ++j)
      for (int i = std::max(0, static_cast<int>(x0 / 4)); i <= std::min(119, static_cast<int>(x1 / 4)); ++i) fn(feet[static_cast<size_t>(j) * 120 + i]);
  }
  void Hold(const Poly& p) { FootBins(p, [&](std::vector<Poly>& b) { b.push_back(p); }); }
  bool Stands(const Poly& p, int shape) {
    const P2 c = (p[0] + p[2]) * .5;
    for (size_t k = 0; k < p.size(); ++k) {
      const P2 a = p[k] + (c - p[k]) * .006, b = p[(k + 1) % p.size()] + (c - p[(k + 1) % p.size()]) * .006;
      const int n = std::max(1, static_cast<int>(plan::Length(b - a) / .35));
      for (int i = 0; i < n; ++i) if (L.map.FloorAt(a + (b - a) * (static_cast<double>(i) / n)) != shape) return false;
    }
    if (L.map.FloorAt(c) != shape) return false;
    bool hit = false;
    FootBins(p, [&](std::vector<Poly>& b) { for (const Poly& o : b) hit = hit || plan::Meet(p, o); });
    return !hit;
  }
  bool Put(Thing kind, P2 at, double turn, double w, double d, double h, int shape, bool flat = false) {
    const Poly foot = plan::Oblong(at, w, d, turn);
    if (!Stands(foot, shape)) return false;
    if (!flat) Hold(foot);
    plan::Prop p;
    p.kind = static_cast<int>(kind);
    p.x = at.x;
    p.z = at.z;
    p.turn = turn;
    p.w = w;
    p.d = d;
    p.h = h;
    p.look = Hash(L.seed, static_cast<uint32_t>(L.map.props.size()), 90);
    p.shape = shape;
    L.map.props.push_back(p);
    return true;
  }
  /** Its back to a wall of the room, +v towards that wall. */
  bool Against(Thing kind, double w, double d, double h, const std::vector<int>& walls, int shape, P2* at = nullptr, double* turn = nullptr, bool corner = false) {
    for (int t = 0; t < 14 && !walls.empty(); ++t) {
      const plan::Side& s = L.map.sides[static_cast<size_t>(walls[static_cast<size_t>(r.Int(static_cast<int>(walls.size())))])];
      const double l = plan::Length(s.b - s.a);
      if (l < w + .06) continue;
      const P2 e = plan::Unit(s.b - s.a);
      const double slack = l - w - .06, a = corner || r.Chance(.35) ? (r.Chance(.5) ? 0 : slack) : r() * slack;
      const P2 q = s.a + e * (.03 + w / 2 + a) + s.n * (d / 2 + .03);
      const P2 v = s.n * -1, u{v.z, -v.x};
      const double tn = std::atan2(u.z, u.x);
      if (!Put(kind, q, tn, w, d, h, shape)) continue;
      if (at) *at = q;
      if (turn) *turn = tn;
      return true;
    }
    return false;
  }
  void Furnish() {
    feet.assign(120 * 96, {});
    std::vector<std::vector<int>> walls(L.map.shapes.size());
    for (size_t k = 0; k < L.map.sides.size(); ++k) if (L.map.sides[k].y0 <= 0) walls[static_cast<size_t>(L.map.sides[k].shape)].push_back(static_cast<int>(k));
    for (const kit::Gap& g : K.gaps) {
      Hold(plan::Strip(g.a - g.n * 1.15, g.a, g.w + .35));
      Hold(plan::Strip(g.b, g.b + g.n * 1.15, g.w + .35));
    }
    for (const plan::Fold& f : L.map.folds) for (double e : {-1.0, 1.0}) Hold(plan::Strip(plan::FromFold(f, {e * plan::kFoldMouth, e * plan::kFoldPitch}), plan::FromFold(f, {e * (plan::kFoldMouth + 3), e * plan::kFoldPitch}), plan::kFoldWidth));
    const P2 lv{L.lever.x, L.lever.z};
    Hold(plan::Strip(lv, lv + L.lever.n * 1.3, 1.9));
    Hold(plan::Oblong({L.start.x, L.start.z}, 2.4, 1.6, std::atan2(plan::Facing(L.start.yaw).z, plan::Facing(L.start.yaw).x)));
    for (size_t k = 0; k < K.rooms.size(); ++k) {
      const kit::Room& o = K.rooms[k];
      const std::vector<int>& w = walls[static_cast<size_t>(o.shape)];
      if (w.empty()) continue; // it was cut away altogether
      const double room = o.lot.W() * o.lot.D();
      P2 at;
      double turn = 0;
      switch (o.kind) {
        case Guest: {
          const bool wide = r.Chance(.45) && room > 17;
          if (Against(Thing::Bed, wide ? 1.65 : 1.05, 2.08, .62, w, o.shape, &at, &turn)) {
            const P2 u{std::cos(turn), std::sin(turn)}, v = plan::Left(u);
            for (double s : {-1.0, 1.0}) if (wide || r.Chance(.7)) Put(Thing::Nightstand, at + u * (s * ((wide ? .825 : .525) + .27)) + v * .80, turn, .44, .40, .58, o.shape);
            Put(Thing::Rug, at - v * .35 + u * r.Range(-.2, .2), turn, (wide ? 1.65 : 1.05) + 1.1, 2.0, .012, o.shape, true);
          }
          if (room > 9) Against(Thing::Wardrobe, r.Range(.95, 1.35), .58, 2.02, w, o.shape, nullptr, nullptr, true);
          if (room > 14 && Against(Thing::Desk, 1.15, .55, .76, w, o.shape, &at, &turn)) { const P2 u{std::cos(turn), std::sin(turn)}, v = plan::Left(u); Put(Thing::Chair, at - v * .56 + u * r.Range(-.05, .05), turn + kPi, .44, .46, .92, o.shape); }
          if (room > 19 && r.Chance(.7)) Against(Thing::Armchair, .82, .80, .95, w, o.shape, nullptr, nullptr, true);
          if (r.Chance(.5)) Against(Thing::Radiator, .8, .14, .66, w, o.shape);
          break;
        }
        case Bath:
          Against(Thing::Tub, 1.55, .72, .56, w, o.shape, nullptr, nullptr, true);
          Against(Thing::Basin, .56, .44, .86, w, o.shape);
          Against(Thing::Toilet, .42, .66, .80, w, o.shape);
          break;
        case Staff:
          if (o.shape == leverShape) { Against(Thing::Linen, 1.1, .45, 1.9, w, o.shape); break; }
          for (int c = 1 + static_cast<int>(room / 7); c > 0; --c) Against(Thing::Linen, r.Range(.9, 1.7), .46, 1.92, w, o.shape);
          if (r.Chance(.45)) Against(Thing::Trolley, 1.1, .55, 1.05, w, o.shape);
          if (room > 14 && r.Chance(.6)) { const P2 q = o.lot.Mid(); if (Put(Thing::Table, q, o.lot.turn, 1.7, .8, .76, o.shape)) for (double s : {-1.0, 1.0}) Put(Thing::Chair, q + plan::Left(o.lot.U()) * (s * .68) + o.lot.U() * r.Range(-.4, .4), o.lot.turn + (s > 0 ? 0 : kPi), .44, .46, .92, o.shape); }
          break;
        case Odd: Odds(o, w); break;
        case Lounge: LoungeSet(o, w, o.shape == lobbyShape); break;
        case Dining: {
          const int nu = static_cast<int>((o.lot.W() - 7) / 3.1), nv = static_cast<int>((o.lot.D() - 6.4) / 3.1);
          for (int i = 0; i <= nu; ++i)
            for (int j = 0; j <= nv; ++j) {
              const P2 q = o.lot.At(o.lot.u0 + 3.5 + (nu ? (o.lot.W() - 7) * i / nu : 0), o.lot.v0 + 3.2 + (nv ? (o.lot.D() - 6.4) * j / nv : 0));
              if (!Put(Thing::RoundTable, q, o.lot.turn, 1.2, 1.2, .76, o.shape)) continue;
              for (int c = 0; c < 4; ++c) { const double a = o.lot.turn + kPi / 4 + c * kPi / 2; Put(Thing::Chair, q + P2{std::cos(a), std::sin(a)} * .82, a - kPi / 2, .44, .46, .92, o.shape); }
            }
          for (int c = 0; c < 3; ++c) Against(Thing::Plant, .5, .5, 1.35, w, o.shape, nullptr, nullptr, true);
          break;
        }
        case Ball: {
          for (int c = 0; c < 12; ++c) Against(Thing::Chair, .44, .46, .92, w, o.shape);
          for (int c = 0; c < 4; ++c) Against(Thing::Plant, .5, .5, 1.35, w, o.shape, nullptr, nullptr, true);
          if (Against(Thing::Phonograph, .56, .5, 1.45, w, o.shape, &at, &turn)) L.music.push_back(at);
          break;
        }
        default: break;
      }
    }
    // corridors keep a few things too, where they are wide enough
    for (const kit::Way& y : K.ways) {
      if (y.w < 1.95 || y.kind != Hall || !r.Chance(.3)) continue;
      const int s = K.Open((y.a + y.b) * .5);
      if (s < 0 || walls[static_cast<size_t>(s)].empty()) continue;
      const int what = r.Int(4);
      if (what == 0) Against(Thing::Trolley, 1.1, .55, 1.05, walls[static_cast<size_t>(s)], s);
      else if (what == 1) Against(Thing::Plant, .46, .46, 1.3, walls[static_cast<size_t>(s)], s);
      else if (what == 2) Against(Thing::Chair, .44, .46, .92, walls[static_cast<size_t>(s)], s);
      else Against(Thing::Radiator, .9, .14, .66, walls[static_cast<size_t>(s)], s);
    }
  }
  /** A room that is not quite right: one kind of thing only, and too much of it. */
  void Odds(const kit::Room& o, const std::vector<int>& w) {
    const int what = r.Int(4);
    if (what == 0) for (int k = 0; k < 9; ++k) Against(Thing::Chair, .44, .46, .92, w, o.shape);
    else if (what == 1) for (int k = 0; k < 6; ++k) Against(Thing::Wardrobe, 1.0, .58, 2.02, w, o.shape);
    else if (what == 2) Put(Thing::Table, o.lot.Mid(), o.lot.turn, .5, .5, .72, o.shape);
    else for (int k = 0; k < 7; ++k) Against(Thing::Basin, .56, .44, .86, w, o.shape);
  }
  void LoungeSet(const kit::Room& o, const std::vector<int>& w, bool lobby) {
    const Lot& l = o.lot;
    if (lobby) Put(Thing::Counter, l.At(l.u1 - 2.6, (l.v0 + l.v1) / 2), l.turn + kPi / 2, std::min(4.2, l.D() - 4.5), .75, 1.12, o.shape);
    P2 at;
    if (Against(Thing::Phonograph, .56, .5, 1.45, w, o.shape, &at)) L.music.push_back(at);
    const int n = lobby ? 1 : std::max(1, static_cast<int>(l.W() / 6.5));
    for (int k = 0; k < n; ++k) {
      const P2 q = l.At(l.u0 + l.W() * (lobby ? .52 : (k + .5) / n), (l.v0 + l.v1) / 2 + r.Range(-.3, .3));
      const P2 u = l.U(), v = plan::Left(u);
      Put(Thing::Rug, q, l.turn, 3.6, 3.4, .012, o.shape, true);
      Put(Thing::Table, q, l.turn, 1.1, .6, .44, o.shape);
      Put(Thing::Sofa, q + v * 1.25, l.turn, 1.95, .86, .88, o.shape);
      Put(Thing::Sofa, q - v * 1.25, l.turn + kPi, 1.95, .86, .88, o.shape);
      if (r.Chance(.7)) Put(Thing::Armchair, q + u * 1.4, l.turn - kPi / 2, .82, .80, .95, o.shape);
    }
    for (int c = 0; c < 4; ++c) Against(c % 2 ? Thing::Plant : Thing::Armchair, c % 2 ? .5 : .82, c % 2 ? .5 : .8, c % 2 ? 1.35 : .95, w, o.shape, nullptr, nullptr, true);
  }
  /** No furniture may part a doorway from the rest of the inn: whatever stands between the two is taken away. */
  bool ClearWays() {
    std::vector<P2> need{{L.start.x, L.start.z}, P2{L.lever.x, L.lever.z} + L.lever.n * .7};
    for (const kit::Gap& g : K.gaps) { need.push_back(g.a - g.n * .6); need.push_back(g.b + g.n * .6); }
    for (const plan::Fold& f : L.map.folds) for (double e : {-1.0, 1.0}) need.push_back(plan::FromFold(f, {e * (.4 - plan::kFoldMouth), -plan::kFoldPitch * e}));
    const std::vector<uint8_t> bare = K.Passable();
    { // a doorway too tight for a body is no loss
      const std::vector<float> d = K.Walk(need[0], bare, 6000);
      size_t kept = 0;
      for (size_t k = 0; k < need.size(); ++k) { const int c = K.NearCell(need[k], bare); if (k < 2 || (c >= 0 && d[static_cast<size_t>(c)] < 1e8f)) need[kept++] = need[k]; }
      need.resize(kept);
    }
    for (int round = 0; round < 12; ++round) {
      std::vector<uint8_t> can = bare;
      for (const plan::Prop& p : L.map.props) if (p.kind != static_cast<int>(Thing::Rug)) K.Over(p.Foot(kit::kFit), [&](int c) { can[static_cast<size_t>(c)] = 0; });
      // which parts there are now
      std::vector<int> part(can.size(), -1), todo;
      std::vector<uint8_t> wanted;
      const auto Flood = [&](int from) {
        const int id = static_cast<int>(wanted.size());
        wanted.push_back(1);
        part[static_cast<size_t>(from)] = id;
        todo.assign(1, from);
        while (!todo.empty()) {
          const int c = todo.back();
          todo.pop_back();
          for (int o : {c - 1, c + 1, c - K.nx, c + K.nx}) if (can[static_cast<size_t>(o)] && part[static_cast<size_t>(o)] < 0) { part[static_cast<size_t>(o)] = id; todo.push_back(o); }
        }
      };
      bool all = true;
      for (size_t k = 0; k < need.size(); ++k) {
        const int c = K.NearCell(need[k], can);
        if (c < 0) { if (round > 8 || k < 2) return false; continue; }
        if (part[static_cast<size_t>(c)] < 0) Flood(c);
        all = all && part[static_cast<size_t>(c)] == 0;
      }
      if (all) return true;
      // from the fourth time on, rooms with a doorway that is still cut off lose everything
      std::vector<uint8_t> empty(L.map.shapes.size(), 0);
      if (round > 2) for (P2 q : need) { const int c = K.NearCell(q, can), o = K.Open(q); if (o >= 0 && (c < 0 || part[static_cast<size_t>(c)] != 0)) empty[static_cast<size_t>(o)] = 1; }
      std::vector<plan::Prop> keep;
      for (const plan::Prop& p : L.map.props) {
        if (p.kind != static_cast<int>(Thing::Rug) && empty[static_cast<size_t>(p.shape)]) continue;
        bool one = false, other = false;
        if (p.kind != static_cast<int>(Thing::Rug)) K.Over(p.Foot(.9 + .15 * round), [&](int c) { const int q = part[static_cast<size_t>(c)]; if (q == 0) one = true; else if (q > 0) other = true; });
        if (!(one && other)) keep.push_back(p);
      }
      if (keep.size() == L.map.props.size()) return false;
      L.map.props = keep;
    }
    return false;
  }
  void Sort() {
    for (const kit::Gap& g : K.gaps) {
      bool whole = L.map.FloorAt(g.a - g.n * .1) >= 0 && L.map.FloorAt(g.b + g.n * .1) >= 0; // something may have been set across it since
      for (double t = .02; t < 1 && whole; t += .16) for (double e : {-.49, 0.0, .49}) whole = whole && L.map.FloorAt(g.a + (g.b - g.a) * t + plan::Left(g.n) * (e * g.w)) >= 0;
      if (!whole) continue;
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
    L.dressing.assign(L.map.chunks.size(), {});
    for (size_t k = 0; k < L.openings.size(); ++k) { const int s = L.map.FloorAt((L.openings[k].a + L.openings[k].b) * .5); if (s >= 0) L.dressing[static_cast<size_t>(L.map.ChunkOf(s))].openings.push_back(static_cast<int>(k)); }
    for (size_t k = 0; k < L.shuts.size(); ++k) L.dressing[static_cast<size_t>(L.map.ChunkOf(L.shuts[k].shape))].shuts.push_back(static_cast<int>(k));
    for (size_t k = 0; k < L.pictures.size(); ++k) L.dressing[static_cast<size_t>(L.map.ChunkOf(L.pictures[k].shape))].pictures.push_back(static_cast<int>(k));
    for (const kit::Room& o : K.rooms) L.rooms += L.map.FloorAt(o.lot.Mid()) == o.shape;
  }
};

} // namespace

bool Build(Level& level, uint32_t seed) {
  level = Level{};
  level.seed = seed;
  level.map.w = kWide;
  level.map.d = kDeep;
  Builder b(level, Hash(seed, 3, 310));
  b.AddZone(0, false);
  b.Districts();
  b.Tangle(46, 17, 42);
  for (int k = 0; k < 7; ++k) b.K.Avenue({b.r.Range(50, kWide - 50), b.r.Range(50, kDeep - 50)}, b.r.Range(0, 2 * kPi), b.r.Range(80, 190), 2.4, Hall, b.AddZone(0, false), kHallHeight);
  b.Tangle(16, 9, 20);
  b.Halls();
  b.K.Folds(30, Hall, Folded, kHallHeight, [&](const Poly& p) { for (const Poly& o : b.halo) if (plan::Meet(p, o)) return false; return true; });
  b.Sites();
  b.K.Join(Doorway, kDoorHigh, [&](const kit::Space& x, const kit::Space& y, const Kit&) { return b.RuleOf(x, y); });
  if (!b.Choose()) return false;
  b.Lamps();
  b.Furnish();
  if (!b.ClearWays()) return false;
  b.OnWalls();
  level.map.Group();
  b.Sort();
  return true;
}

uint32_t Print(const Level& level) {
  uint32_t h = Hash(level.seed, static_cast<uint32_t>(level.map.lamps.size()), static_cast<uint32_t>(level.pictures.size()));
  for (const plan::Lamp& l : level.map.lamps) h = Hash(h, static_cast<uint32_t>(std::lround(l.x * 20)), static_cast<uint32_t>(std::lround(l.z * 20)));
  for (const Picture& p : level.pictures) h = Hash(h, static_cast<uint32_t>(std::lround(p.at.x * 20)), static_cast<uint32_t>(std::lround(p.at.z * 20)));
  return h;
}

V3 PlaceOf(const Level& level, int thing) {
  if (const int k = LampOf(thing); k >= 0) { const plan::Lamp& l = level.map.lamps[static_cast<size_t>(k)]; return {l.x, l.y, l.z}; }
  if (const int k = PictureOf(thing); k >= 0) { const Picture& p = level.pictures[static_cast<size_t>(k)]; return {p.at.x + p.n.x * .03, p.y, p.at.z + p.n.z * .03}; }
  return {level.lever.x + level.lever.n.x * .08, 1.12, level.lever.z + level.lever.n.z * .08};
}

int AimedAt(const Level& level, V3 eye, V3 look) {
  int best = -1;
  double least = 1e9;
  const auto Try = [&](int thing, V3 at, double wide, double reach) {
    const V3 d{at.x - eye.x, at.y - eye.y, at.z - eye.z};
    const double far = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z), ahead = d.x * look.x + d.y * look.y + d.z * look.z;
    if (far > reach || ahead <= 0) return;
    const double miss = std::sqrt(std::max(0.0, far * far - ahead * ahead)) / wide;
    if (miss < 1 && miss < least && level.map.Sees({eye.x, eye.z}, {at.x, at.z})) { least = miss; best = thing; }
  };
  for (size_t k = 0; k < level.map.lamps.size(); ++k) {
    const plan::Lamp& l = level.map.lamps[k];
    if (l.within && std::abs(l.x - eye.x) < 2 && std::abs(l.z - eye.z) < 2) Try(LampThing(static_cast<int>(k)), {l.x, l.y, l.z}, .2, 1.8);
  }
  const int c = level.map.FloorAt({eye.x, eye.z});
  if (c >= 0) {
    // pictures of the chunks about: a wall may belong to the next one
    const int at = level.map.ChunkOf(c), i = at % level.map.cols, j = at / level.map.cols;
    for (int dj = -2; dj <= 2; ++dj)
      for (int di = -2; di <= 2; ++di) {
        if (i + di < 0 || j + dj < 0 || i + di >= level.map.cols || j + dj >= level.map.rows) continue;
        for (int k : level.dressing[static_cast<size_t>((j + dj) * level.map.cols + i + di)].pictures) {
          const Picture& p = level.pictures[static_cast<size_t>(k)];
          if (std::abs(p.at.x - eye.x) < 2 && std::abs(p.at.z - eye.z) < 2) Try(PictureThing(k), PlaceOf(level, PictureThing(k)), std::max(p.w, p.h) * .55, 1.8);
        }
      }
  }
  Try(kLever, PlaceOf(level, kLever), .3, 1.9);
  return best;
}

bool InView(const Level& level, int thing, const Camera2D& cam) {
  const V3 at = PlaceOf(level, thing);
  const P2 d{at.x - cam.x, at.z - cam.z};
  const double far = plan::Length(d);
  if (far > 34) return false;
  // yaw 0 looks along -z; close by, something is seen past the edge of the picture too
  const double ahead = -d.x * std::sin(cam.yaw) - d.z * std::cos(cam.yaw);
  if (ahead < far * std::cos(std::min(1.5, cam.hfov / 2 + .09)) - .25) return false;
  return level.map.Sees({cam.x, cam.z}, {at.x, at.z});
}

bool Keeper::Untidy(int thing) const { return std::find(queue.begin(), queue.end(), thing) != queue.end(); }

void Keeper::Touch(int thing) {
  const auto it = std::find(queue.begin(), queue.end(), thing);
  if (it == queue.end()) { queue.push_back(thing); return; }
  if (it == queue.begin()) done = 0;
  queue.erase(it);
}

int Keeper::Tick(double seconds, bool seen) {
  if (queue.empty()) { done = 0; return -1; }
  if (seen) return -1; // it waits, and goes on where it was
  done += seconds;
  if (done < kTidySeconds) return -1;
  const int right = queue.front();
  queue.erase(queue.begin());
  done = 0;
  return right;
}

bool PastDoor(const Level& level, double x, double z) {
  const P2 in{std::cos(level.door.turn), std::sin(level.door.turn)}, d = P2{x, z} - P2{level.door.x, level.door.z};
  return plan::Dot(d, in) > 1.7 && plan::Dot(d, in) < 5.2 && std::abs(plan::Cross(in, d)) < level.door.w;
}

} // namespace hotel
} // namespace yr
