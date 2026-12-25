#include "Core/YRMall.h"

#include "Core/YRRng.h"
#include "Core/YRTube.h"
#include "YRPlanFit.h"

#include <algorithm>
#include <cmath>

namespace yr {
namespace mall {

using kit::Kit;
using kit::kPi;
using kit::Lot;
using plan::P2;
using plan::Poly;

double HighOf(int kind) {
  switch (kind) {
    case Walk: return kWalkHeight;
    case Shop: case Odd: return 3.2;
    case Back: return 2.6;
    case Stock: return 2.8;
    case Market: return 4.6;
    case Food: return 4.8;
    case Cinema: return 4.4;
    case Patio: return 6.0;
    case Ring: return 5.2;
    case Well: return 7.6;
    case Gate: return 3.4;
    default: return 2.8;
  }
}

namespace {

constexpr double kBackDoor = 2.15, kFrontHigh = 2.7;
bool Grand(int kind) { return kind == Market || kind == Food || kind == Cinema || kind == Patio; }
bool Open(int kind) { return kind == Walk || kind == Ring || kind == Food || kind == Patio; } // where shops look out on

struct Builder {
  Level& L;
  Rng r;
  Kit K;
  kit::Fitter F;
  Builder(Level& level, uint32_t seed) : L(level), r(seed), K(level.map, r), F(K, level.seed) {}

  int KindAt(P2 q) const { const int s = L.map.FloorAt(q); return s < 0 ? -1 : L.map.shapes[static_cast<size_t>(s)].kind; }
  int AddZone(double turn) {
    L.zones.push_back({turn, r.Int(5)});
    return static_cast<int>(L.zones.size()) - 1;
  }
  int Room(const Lot& l, int kind, int zone, int within = -1) { return K.AddRoom(l, kind, zone, HighOf(kind), within); }

  // ---------------------------------------------------------------- blocks of shops
  /** One shop's share of a row; `deep`: which end of v is its back (+1: v1). */
  void ShopLot(const Lot& l, int zone, int deep) {
    const double w = l.W(), d = l.D();
    if (std::min(w, d) < 2.3) { if (std::min(w, d) > 1.6) Room(l, Stock, zone); return; }
    if (std::min(w, d) < 3.6) { Room(l, r.Chance(.7) ? Stock : Odd, zone); return; }
    if (r.Chance(.10)) return; // never let: only its front is there
    const int kind = r.Chance(.07) ? Odd : Shop;
    if (deep != 0 && d > 6.4 && r.Chance(.42)) { // a store room behind it
      const double s = r.Range(2.3, 2.9);
      Room(deep > 0 ? l.Part(l.u0, l.v1 - s, l.u1, l.v1) : l.Part(l.u0, l.v0, l.u1, l.v0 + s), Stock, zone);
      Room(deep > 0 ? l.Part(l.u0, l.v0, l.u1, l.v1 - s) : l.Part(l.u0, l.v0 + s, l.u1, l.v1), kind, zone);
      return;
    }
    const int room = Room(l, kind, zone);
    if (w > 8.5 && d > 8.5 && r.Chance(.5)) { // a shop within the shop
      const Lot in = l.Part(l.u0 + w * .3, l.v0 + d * .3, l.u1 - w * .3, l.v1 - d * .3);
      K.Fill(in.Shape(), zone);
      Room(in, r.Chance(.35) ? Odd : Shop, zone, room);
    }
  }
  void Row(const Lot& l, int zone, int deep) {
    double u = l.u0;
    while (l.u1 - u > .01) {
      double w = r.Range(4.4, 9.5);
      if (l.u1 - u - w < 3.6) w = l.u1 - u;
      ShopLot(l.Part(u, l.v0, u + w, l.v1), zone, deep);
      u += w;
    }
  }
  /** Turned so that u runs along its longer side. */
  static Lot Along(const Lot& l) {
    if (l.W() >= l.D()) return l;
    Lot o = l;
    o.turn = l.turn + kPi / 2;
    o.u0 = l.v0; o.u1 = l.v1; o.v0 = -l.u1; o.v1 = -l.u0;
    return o;
  }
  void Shops(const Lot& q, int zone) {
    const Lot l = Along(q);
    if (l.D() > 9.6 && l.W() > 9) {
      const double wide = 1.5 + 2 * kit::kHalfWall, at = l.v0 + (l.D() - wide) * r.Range(.4, .6);
      const double a = r.Chance(.3) ? r.Range(3, 5) : 0, b = r.Chance(.3) ? r.Range(3, 5) : 0; // not always through to both ends
      const double v = at + wide / 2;
      Row(l.Part(l.u0, l.v0, l.u1, at), zone, 1);
      Row(l.Part(l.u0, at + wide, l.u1, l.v1), zone, -1);
      if (a > 0) Room(l.Part(l.u0, at, l.u0 + a, at + wide), Stock, zone);
      if (b > 0) Room(l.Part(l.u1 - b, at, l.u1, at + wide), Stock, zone);
      K.AddWay(l.At(l.u0 + a + kit::kHalfWall, v), l.At(l.u1 - b - kit::kHalfWall, v), 1.5, Back, zone, HighOf(Back));
    } else {
      Row(l, zone, 0);
    }
  }
  void Block(const Lot& l, double cor0, double cor1) {
    const int zone = AddZone(l.turn);
    kit::Bands how;
    how.kind = Walk;
    how.height = kWalkHeight;
    how.cor0 = cor0;
    how.cor1 = cor1;
    how.band0 = 9.5;
    how.band1 = 17;
    how.block0 = 15;
    how.block1 = 32;
    how.cross = .85;
    how.drop = .30;
    K.Divide(l, how, zone, [&](const Lot& q) { Shops(q, zone); });
  }
  void Districts() { K.Split(Lot::Round({kWide / 2, kDeep / 2}, kWide - 4, kDeep - 4, 0), 96, 46, .3, [&](const Lot& l) { Block(l.Inset(.1), 3.8, 6.2); }); }

  /** Pieces turned out of line: shops inside shops, narrow ways, and warrens of small rooms behind it all. */
  void Tangle(int count, double least, double most, bool small) {
    for (int k = 0; k < count; ++k) {
      const double w = r.Range(least, most), d = r.Range(least, most) * .85, by = r.Range(9, 40), turn = (r.Chance(.5) ? by : -by) * kPi / 180;
      const double edge = std::hypot(w, d) / 2 + 3;
      const P2 at{r.Range(edge, kWide - edge), r.Range(edge, kDeep - edge)};
      const Lot l = Lot::Round(at, w, d, turn);
      K.Fill(l.Shape(), 0);
      const Lot in = l.Inset(kit::kHalfWall);
      const int zone = AddZone(turn), what = small ? 0 : r.Int(8);
      if (what < 3) { // rooms for the staff, from one into the next
        const double part = r.Range(3.6, 5);
        K.Split(in, part, 2.2, .3, [&](const Lot& q) { Room(q, r.Chance(.12) ? Odd : Stock, zone); });
      } else if (what < 5) { // round and round
        const double room = std::min(in.W(), in.D());
        const Lot mid = K.Rings(in, room > 26 ? 2 : 1, 2.8, r.Range(.4, 3.2), Walk, zone, kWalkHeight);
        if (std::min(mid.W(), mid.D()) > 3) Shops(mid.Inset(-.02), zone);
      } else {
        Block(in, 2.8, 4.4);
      }
    }
  }

  // ---------------------------------------------------------------- halls
  struct Hall_ { Lot lot; int kind, zone, shape; };
  std::vector<Hall_> halls;
  std::vector<Poly> halo;
  Lot well; // the inside of the Well, the escalator's housing included
  static constexpr double kRound = 5.0, kThick = .6, kHousing = 7.0;

  void TheWell() {
    const double by = r.Range(6, 24), turn = (r.Chance(.5) ? by : -by) * kPi / 180;
    const double x = kWide * r.Range(.42, .58), z = kDeep * r.Range(.42, .58);
    const double w = 27, d = 14.5, more = 2 * (kRound + kThick) + .6;
    const Lot l = Lot::Round({x, z}, w + more, d + more, turn);
    halo.push_back(Lot::Round({x, z}, w + more + 9, d + more + 9, turn).Shape());
    const int zone = AddZone(turn);
    L.zones.back().look = 1;
    K.Fill(l.Shape(), zone);
    well = K.Rings(l.Inset(.3), 1, kRound, kThick, Ring, zone, HighOf(Ring));
    const Lot& q = well;
    const double m = (q.v0 + q.v1) / 2;
    kit::Room o;
    o.lot = q;
    o.kind = Well;
    o.zone = zone;
    o.shape = K.Lay(q.Shape(), Well, zone, HighOf(Well));
    K.rooms.push_back(o);
    K.Fill(q.Part(q.u1 - kHousing, q.v0 - .1, q.u1 + .1, q.v1 + .1).Shape(), zone);
    const double sill = q.u1 - kHousing;
    K.Lay(q.Part(sill - .02, m - 1.35, sill + .36, m + 1.35).Shape(), WayOut, zone, 3.1);
    K.Lay(q.Part(sill + .34, m - 1.1, q.u1 - .3, m + 1.1).Shape(), WayOut, zone, 5.6);
    const P2 at = q.At(sill + .36, m);
    L.door = {at.x, at.z, turn, 2.2, 2.9};
    K.Lay(q.Part(q.u0 - kThick - .02, m - 2.6, q.u0 + .02, m + 2.6).Shape(), Gate, zone, HighOf(Gate));
    L.grille.a = q.At(q.u0 - kThick, m);
    L.grille.b = q.At(q.u0, m);
    L.grille.n = q.U();
    L.grille.w = 5.2;
    L.grille.h = HighOf(Gate);
    L.grille.from = Ring;
    L.grille.to = Well;
    K.kept.push_back(q.Inset(-.9).Shape());
    L.middle = q.Mid();
    L.turn = turn;
    L.halfW = q.W() / 2 + kThick;
    L.halfD = q.D() / 2 + kThick;
  }
  void Halls() {
    std::vector<std::pair<int, P2>> want;
    for (int k = 0; k < 5; ++k) want.push_back({Market, {r.Range(24, 36), r.Range(16, 23)}});
    for (int k = 0; k < 5; ++k) want.push_back({Food, {r.Range(18, 28), r.Range(13, 19)}});
    for (int k = 0; k < 2; ++k) want.push_back({Cinema, {r.Range(20, 24), r.Range(15, 18)}});
    for (int k = 0; k < 7; ++k) want.push_back({Patio, {r.Range(12, 17), r.Range(11, 15)}});
    for (const auto& h : want) {
      const double wide = 3.4, wall = .45, more = 2 * (wide + wall) + .6;
      const double w = h.second.x + more, d = h.second.z + more;
      for (int t = 0; t < 700; ++t) {
        const bool square = r.Chance(.4);
        const double by = square ? 0 : r.Range(8, 40);
        const bool other = r.Chance(.5);
        const double turn = square ? (other ? 0 : kPi / 2) : (other ? by : -by) * kPi / 180;
        const double ex = (std::abs(std::cos(turn)) * w + std::abs(std::sin(turn)) * d) / 2 + 9, ez = (std::abs(std::sin(turn)) * w + std::abs(std::cos(turn)) * d) / 2 + 9;
        const P2 at{r.Range(ex, kWide - ex), r.Range(ez, kDeep - ez)};
        const Poly foot = Lot::Round(at, w + 8, d + 8, turn).Shape();
        bool ok = true;
        for (const Poly& o : halo) ok = ok && !plan::Meet(foot, o);
        if (!ok) continue;
        halo.push_back(foot);
        const int zone = AddZone(turn);
        const Lot l = Lot::Round(at, w, d, turn);
        K.Fill(l.Shape(), zone);
        const Lot mid = K.Rings(l.Inset(.3), 1, wide, wall, Walk, zone, kWalkHeight);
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

  kit::Rule RuleOf(const kit::Space& a, const kit::Space& b) const {
    const kit::Space& p = a.kind <= b.kind ? a : b;
    const kit::Space& q = a.kind <= b.kind ? b : a;
    const auto is = [&](int x, int y) { return p.kind == x && q.kind == y; };
    kit::Rule o{3.4, .05, 1.0, 1.0};
    const bool inside = a.room >= 0 && b.room >= 0 && (K.rooms[static_cast<size_t>(a.room)].within == b.room || K.rooms[static_cast<size_t>(b.room)].within == a.room);
    if (q.kind == Folded || p.kind == Folded) o = {.2, 1, 1.0, 1.2};
    else if (inside) o = {.1, .6, 1.2, 2.2};
    else if (is(Walk, Walk) || is(Walk, Ring)) o = {.5, .85, 2.6, 4.4};
    else if (is(Walk, Shop)) o = {.6, .55, 2.2, 4.4};
    else if (is(Shop, Ring)) o = {.6, .8, 2.4, 4.4};
    else if (is(Walk, Odd)) o = {.9, .4, 1.2, 2.4};
    else if (is(Walk, Back)) o = {.8, .8, 1.0, 1.0};
    else if (is(Shop, Back)) o = {1.0, .5, .98, .98};
    else if (is(Back, Stock)) o = {.8, .5, .98, .98};
    else if (is(Shop, Stock)) o = {.9, .4, .98, .98};
    else if (is(Shop, Shop)) o = {2.2, .10, 1.2, 2.4};
    else if (is(Stock, Stock)) o = {1.2, .35, .98, .98};
    else if (is(Back, Back)) o = {.8, .6, 1.2, 1.2};
    else if (p.kind == Walk && Grand(q.kind)) o = {.3, .92, 3.0, 5.0};
    else if (Grand(q.kind)) o = {2.6, .25, 1.0, 1.0};
    if (a.zone != b.zone && !Grand(q.kind) && q.kind != Ring) { o.cost *= 2; o.more *= .5; }
    return o;
  }

  /** How high an opening is depends on what it opens. */
  void Heights() {
    for (const kit::Gap& g : K.gaps) {
      const int a = K.Open(g.a - g.n * .3), b = K.Open(g.b + g.n * .3);
      const int ka = a < 0 ? Back : L.map.shapes[static_cast<size_t>(a)].kind, kb = b < 0 ? Back : L.map.shapes[static_cast<size_t>(b)].kind;
      plan::Shape& s = L.map.shapes[static_cast<size_t>(g.shape)];
      const bool narrow = ka == Back || kb == Back || ka == Stock || kb == Stock || g.w < 1.15;
      const bool walks = (Open(ka) || Grand(ka)) && (Open(kb) || Grand(kb));
      s.height = narrow ? kBackDoor : walks ? 3.4 : kFrontHigh;
      if (!narrow && !walks) s.kind = Front;
    }
    L.map.Finish();
  }

  // ---------------------------------------------------------------- the handles
  std::vector<uint8_t> plain; // by shape: all of its oblong is still there
  void Plain() {
    plain.assign(L.map.shapes.size(), 0);
    for (const kit::Room& o : K.rooms) {
      const std::vector<Poly> now = L.map.Showing(o.shape);
      plain[static_cast<size_t>(o.shape)] = !L.map.shapes[static_cast<size_t>(o.shape)].solid && now.size() == 1 && std::abs(plan::Area(now[0]) - plan::Area(L.map.shapes[static_cast<size_t>(o.shape)].p)) < .02;
    }
  }
  /** The way back to where `d` was measured from, its corners only. */
  std::vector<P2> Trace(P2 from, const std::vector<float>& d, const std::vector<uint8_t>& passable) const {
    std::vector<P2> all;
    int c = K.NearCell(from, passable);
    if (c < 0) return all;
    const auto At = [&](int k) { return P2{(k % K.nx + .5) * kit::kCell, (static_cast<double>(k / K.nx) + .5) * kit::kCell}; };
    all.push_back(At(c));
    for (int step = 0; step < 6000 && d[static_cast<size_t>(c)] > .01f; ++step) {
      int best = c;
      for (int dz = -1; dz <= 1; ++dz) for (int dx = -1; dx <= 1; ++dx) { const int o = c + dz * K.nx + dx; if (passable[static_cast<size_t>(o)] && d[static_cast<size_t>(o)] < d[static_cast<size_t>(best)]) best = o; }
      if (best == c) break;
      c = best;
      all.push_back(At(c));
    }
    const auto Straight = [&](P2 a, P2 b) {
      const int n = std::max(1, static_cast<int>(plan::Length(b - a) / .12));
      for (int k = 0; k <= n; ++k) { const int o = K.CellOf(a + (b - a) * (static_cast<double>(k) / n)); if (o < 0 || !passable[static_cast<size_t>(o)]) return false; }
      return true;
    };
    std::vector<P2> out{all[0]};
    for (size_t k = 0; k + 1 < all.size();) {
      size_t far = k + 1;
      for (size_t t = k + 1; t < all.size() && t < k + 260; ++t) if (Straight(all[k], all[t])) far = t;
      out.push_back(all[far]);
      k = far;
    }
    return out;
  }
  std::vector<P2> paths[2];
  bool Handles() {
    const std::vector<uint8_t> passable = K.Passable();
    const P2 before = L.grille.a - L.grille.n * 1.3;
    const std::vector<float> d = K.Walk(before, passable, 340);
    std::vector<std::vector<size_t>> doors(L.map.shapes.size());
    for (size_t k = 0; k < K.gaps.size(); ++k) for (P2 q : {K.gaps[k].a - K.gaps[k].n * .3, K.gaps[k].b + K.gaps[k].n * .3}) { const int s = K.Open(q); if (s >= 0) doors[static_cast<size_t>(s)].push_back(k); }
    struct Found { const kit::Room* room; size_t gap; double far; P2 at, n; };
    std::vector<Found> found;
    for (const kit::Room& o : K.rooms) {
      if (o.kind != Stock || !plain[static_cast<size_t>(o.shape)] || doors[static_cast<size_t>(o.shape)].size() != 1 || std::min(o.lot.W(), o.lot.D()) < 2.2) continue;
      const kit::Gap& g = K.gaps[doors[static_cast<size_t>(o.shape)][0]];
      const bool inA = K.Open(g.a - g.n * .3) == o.shape;
      const P2 out = inA ? g.b + g.n * .7 : g.a - g.n * .7;
      if (KindAt(out) != Back) continue;
      const int c = K.NearCell(o.lot.Mid(), passable);
      if (c < 0 || d[static_cast<size_t>(c)] < 70 || d[static_cast<size_t>(c)] > 240) continue;
      Found f{&o, doors[static_cast<size_t>(o.shape)][0], static_cast<double>(d[static_cast<size_t>(c)]), {}, {}};
      // on the wall across from the doorway, or else on the longest
      const P2 look = inA ? g.n * -1 : g.n;
      double most = 0;
      for (size_t k = 0; k < L.map.sides.size(); ++k) {
        const plan::Side& s = L.map.sides[k];
        if (s.shape != o.shape || s.y0 > 0) continue;
        const double l = plan::Length(s.b - s.a) * (plan::Dot(s.n, look) < -.9 ? 3 : 1);
        if (plan::Length(s.b - s.a) > 1.5 && l > most) { most = l; f.at = (s.a + s.b) * .5; f.n = s.n; }
      }
      if (most > 0) found.push_back(f);
    }
    for (size_t k = found.size(); k > 1; --k) std::swap(found[k - 1], found[static_cast<size_t>(r.Int(static_cast<int>(k)))]);
    // far from each other, on different sides of the Well
    const Found* pick[2] = {nullptr, nullptr};
    constexpr double kApart[3] = {80, 60, 40}, kAlike[3] = {.3, .7, 1.1};
    for (int ease = 0; ease < 3 && !pick[0]; ++ease)
      for (size_t a = 0; a < found.size() && !pick[0]; ++a)
        for (size_t b = 0; b < found.size() && !pick[0]; ++b) {
          const P2 p = found[a].at - L.middle, q = found[b].at - L.middle;
          if (plan::Length(p - q) > kApart[ease] && plan::Dot(plan::Unit(p), plan::Unit(q)) < kAlike[ease]) { pick[0] = &found[a]; pick[1] = &found[b]; }
        }
    if (!pick[0]) return false;
    for (int w = 0; w < 2; ++w) {
      const Found& f = *pick[w];
      const kit::Gap& g = K.gaps[f.gap];
      L.handle[w] = {f.at.x, f.at.z, f.n, f.room->shape};
      L.handleWalk[w] = f.far;
      Opening& o = L.shutOff[w];
      o.a = g.a; o.b = g.b; o.n = g.n; o.w = g.w;
      o.h = L.map.shapes[static_cast<size_t>(g.shape)].height;
      const bool inA = K.Open(g.a - g.n * .3) == f.room->shape;
      o.from = inA ? Stock : Back;
      o.to = inA ? Back : Stock;
      paths[w] = Trace(f.at + f.n * .8, d, passable);
      if (paths[w].size() < 2) return false;
    }
    return true;
  }
  void Lines() {
    for (int w = 0; w < 2; ++w) {
      const double aside = w ? .11 : -.11; // where both run together, side by side
      for (size_t k = 0; k + 1 < paths[w].size(); ++k) {
        const P2 a = paths[w][k], b = paths[w][k + 1], e = plan::Unit(b - a), s = plan::Left(e) * aside * (plan::Dot(e, {.8, .6}) > 0 ? 1.0 : -1.0);
        const int n = std::max(1, static_cast<int>(std::ceil(plan::Length(b - a) / 5)));
        for (int i = 0; i < n; ++i) {
          const P2 p = a + (b - a) * (static_cast<double>(i) / n) + s, q = a + (b - a) * (static_cast<double>(i + 1) / n) + s;
          const int shape = L.map.FloorAt((p + q) * .5);
          if (shape >= 0) L.lines.push_back({p, q, w, shape});
        }
      }
    }
  }

  // ---------------------------------------------------------------- what faces the ways
  double Len(int side) const { const plan::Side& s = L.map.sides[static_cast<size_t>(side)]; return plan::Length(s.b - s.a); }
  P2 On(int side, double t) const { const plan::Side& s = L.map.sides[static_cast<size_t>(side)]; return s.a + plan::Unit(s.b - s.a) * t; }
  void Fronts() {
    L.tradeOf.assign(L.map.shapes.size(), -1);
    for (const kit::Room& o : K.rooms) if (o.kind == Shop) L.tradeOf[static_cast<size_t>(o.shape)] = r.Int(static_cast<int>(Trade::Count));
    int name = r.Int(kNames);
    const auto Name = [&] { name = (name + 1 + r.Int(4)) % kNames; return name; };
    for (const kit::Gap& g : F.Doorways()) {
      if (L.map.shapes[static_cast<size_t>(g.shape)].kind != Front) continue;
      const bool inA = Open(KindAt(g.a - g.n * .3));
      if (!inA && !Open(KindAt(g.b + g.n * .3))) continue;
      Sign s;
      s.at = inA ? g.a : g.b;
      s.n = inA ? g.n * -1 : g.n;
      s.shape = L.map.FloorAt(s.at + s.n * .1);
      s.w = std::min(g.w + .3, 3.4);
      s.name = Name();
      s.y = 3.22;
      if (s.shape >= 0 && L.map.HeightAt(s.at + s.n * .1) >= s.y + .35) L.signs.push_back(s);
    }
    int look = 0;
    for (size_t k = 0; k < L.map.sides.size(); ++k) {
      const plan::Side& s = L.map.sides[k];
      const int kind = L.map.shapes[static_cast<size_t>(s.shape)].kind;
      if (s.y0 > 0 || (kind != Walk && kind != Ring && kind != Food) || Len(static_cast<int>(k)) < 3) continue;
      const double l = Len(static_cast<int>(k));
      for (double t = r.Range(.35, 1.2); t < l - 2.4;) {
        const double w = std::min(r.Range(2.2, 4.8), l - t - .3);
        const P2 at = On(static_cast<int>(k), t + w / 2);
        if (w > 2 && r.Chance(.80) && F.Flush(at, s.n, w / 2) && L.map.FloorAt(at + s.n * .1) == s.shape && std::abs(plan::Dot(at - L.grille.a, L.grille.n)) + std::abs(plan::Cross(at - L.grille.a, L.grille.n)) > w / 2 + 3.2) {
          Shut o;
          o.at = at;
          o.n = s.n;
          o.w = w;
          const double x = r();
          o.kind = x < .40 ? Closed::Roller : x < .74 ? Closed::Window : x < .84 ? Closed::Boards : Closed::Posters;
          o.look = static_cast<int>(Hash(L.seed, static_cast<uint32_t>(++look), 97) & 1023);
          o.shape = s.shape;
          L.shuts.push_back(o);
          if (o.kind != Closed::Posters) { Sign g; g.at = at; g.n = s.n; g.shape = s.shape; g.w = std::min(w - .2, 3.4); g.name = Name(); g.y = 3.22; L.signs.push_back(g); }
        }
        t += w + r.Range(.25, 1.4);
      }
    }
  }
  /** How deep the wall is behind each window; where two stand back to back they share it. */
  void Depths() {
    for (Shut& o : L.shuts) {
      if (o.kind != Closed::Window) continue;
      const P2 e = plan::Left(o.n);
      const int across = std::max(4, static_cast<int>(std::ceil(o.w / .25)));
      double solid = kPaneDeep + .03;
      for (int i = 0; i <= across; ++i) {
        const P2 q = o.at + e * (o.w * (static_cast<double>(i) / across - .5));
        for (double d = .02; d < solid; d += .02) if (L.map.FloorAt(q - o.n * d) >= 0) { solid = d - .02; break; }
      }
      o.deep = std::max(0.0, solid - .03);
    }
    for (size_t i = 0; i < L.shuts.size(); ++i) for (size_t j = i + 1; j < L.shuts.size(); ++j) {
      Shut &a = L.shuts[i], &b = L.shuts[j];
      if (a.kind != Closed::Window || b.kind != Closed::Window || std::abs(a.at.x - b.at.x) + std::abs(a.at.z - b.at.z) > 8 || a.shape == b.shape) continue;
      const P2 d = b.at - a.at, e = plan::Left(a.n);
      const double between = -plan::Dot(d, a.n);
      if (between < .05 || between > 2 * kPaneDeep + .1 || std::abs(plan::Dot(d, e)) > (a.w + b.w) / 2 + .1) continue;
      const double each = (between - .04) / 2;
      a.deep = std::min(a.deep, each);
      b.deep = std::min(b.deep, each);
    }
    // between rooms that stand askew to each other the wall is a wedge: what two windows take of it may still meet
    const auto Apart = [](const Shut& a, const Shut& b) {
      const Shut* of[2] = {&a, &b};
      P2 mid[2], along[2];
      double wide[2], far = -1e9;
      for (int k = 0; k < 2; ++k) {
        const Pane g = PaneOf(*of[k]);
        along[k] = P2{of[k]->n.z, -of[k]->n.x};
        wide[k] = (g.x1 - g.x0) / 2;
        mid[k] = of[k]->at + along[k] * ((g.x0 + g.x1) / 2) - of[k]->n * (of[k]->deep / 2);
      }
      for (const P2 u : {along[0], a.n, along[1], b.n}) {
        double gap = std::abs(plan::Dot(mid[1] - mid[0], u));
        for (int k = 0; k < 2; ++k) gap -= wide[k] * std::abs(plan::Dot(along[k], u)) + of[k]->deep / 2 * std::abs(plan::Dot(of[k]->n, u));
        far = std::max(far, gap);
      }
      return far;
    };
    for (size_t i = 0; i < L.shuts.size(); ++i) for (size_t j = i + 1; j < L.shuts.size(); ++j) {
      Shut &a = L.shuts[i], &b = L.shuts[j];
      if (a.kind != Closed::Window || b.kind != Closed::Window || std::abs(a.at.x - b.at.x) + std::abs(a.at.z - b.at.z) > 9) continue;
      for (int go = 0; go < 30 && Apart(a, b) < .03; ++go) { a.deep *= .9; b.deep *= .9; }
    }
  }
  /** A tube behind the head of every window. It comes last: where the others hang does not depend on it. */
  void Tubes() {
    for (size_t k = 0; k < L.shuts.size(); ++k) {
      Shut& o = L.shuts[k];
      if (o.kind != Closed::Window) continue;
      const Pane pane = PaneOf(o);
      const P2 right{o.n.z, -o.n.x};
      plan::Lamp* l = F.AddLamp(o.at + right * ((pane.x0 + pane.x1) / 2) + o.n * (kPaneOut - .075), kPaneHead - .02, std::atan2(right.z, right.x), .30, 0);
      if (!l) continue;
      l->style = -1;
      l->zone = 3;
      l->warm = (o.look >> 3) % 3 != 0;
      o.lamp = static_cast<int>(L.map.lamps.size()) - 1;
    }
  }
  /** What shines of itself: the machines that sell things, forwards, and the booths of the cinemas, down. */
  void Shiners() {
    for (const plan::Prop& o : L.map.props) {
      const bool booth = o.kind == static_cast<int>(Thing::Stall) && L.map.shapes[static_cast<size_t>(o.shape)].kind == Cinema;
      if (!booth && o.kind != static_cast<int>(Thing::Vending)) continue;
      const P2 ahead{std::sin(o.turn), -std::cos(o.turn)}, at = booth ? P2{o.x, o.z} + ahead * .10 : P2{o.x, o.z} + ahead * (o.d / 2 + .02);
      plan::Lamp* l = F.AddLamp(at, booth ? 1.93 : 1.12, booth ? o.turn : std::atan2(ahead.z, ahead.x), booth ? .16 : .10, 0);
      if (!l) continue;
      l->style = -1;
      l->zone = 4;
      l->key = o.look;
      l->warm = booth;
      l->side = !booth;
      shining.push_back({static_cast<int>(L.map.lamps.size()) - 1, static_cast<int>(&o - L.map.props.data())});
    }
  }
  /** The pictures and leaves in the floor of the way round, in the direction things grow older. */
  void Medals() {
    const Lot& q = well;
    const double c = kRound / 2, x0 = q.u0 - kThick - c, x1 = q.u1 + kThick + c, z0 = q.v0 - kThick - c, z1 = q.v1 + kThick + c;
    // from +u towards +v, as angles grow
    const P2 corner[4] = {q.At(x0, z1), q.At(x0, z0), q.At(x1, z0), q.At(x1, z1)};
    for (int s = 0; s < 4; ++s) {
      const P2 a = corner[s], b = corner[(s + 1) % 4], e = plan::Unit(b - a);
      const double l = plan::Length(b - a), turn = std::atan2(e.z, e.x);
      L.medals.push_back({(a + b) * .5, turn, s, L.map.FloorAt((a + b) * .5)});
      for (double t = 1.2; t < l - .6; t += 1.2) if (std::abs(t - l / 2) > 1.5) L.medals.push_back({a + e * t, turn, 4, L.map.FloorAt(a + e * t)});
    }
    const P2 st = (corner[2] + corner[3]) * .5, e = plan::Unit(corner[3] - corner[2]);
    L.start = {st.x - e.x * 3, st.z - e.z * 3, plan::YawOf(e)};
  }

  // ---------------------------------------------------------------- lamps and what lets the day in
  bool Skylight(P2 at, double turn, double l, double w, double power, bool hole) {
    const int s = L.map.FloorAt(at);
    if (s < 0) return false;
    const double high = L.map.HeightAt(at);
    const int kind = L.map.shapes[static_cast<size_t>(s)].kind;
    const P2 along{std::cos(turn), std::sin(turn)}, over = plan::Left(along);
    const int nl = 2 + static_cast<int>((l + .5) / .3), nw = 2 + static_cast<int>((w + .5) / .3);
    for (int i = 0; i <= nl; ++i) for (int j = 0; j <= nw; ++j) { // one ceiling over all of it, and a hand's breadth round it
      const P2 q = at + along * ((l + .5) * (static_cast<double>(i) / nl - .5)) + over * ((w + .5) * (static_cast<double>(j) / nw - .5));
      if (KindAt(q) != kind || std::abs(L.map.HeightAt(q) - high) > .01) return false;
    }
    for (const Sky& o : L.skies) if (plan::Length(o.at - at) < 5) return false;
    plan::Lamp* p = F.AddLamp(at, high - .15, turn, power, 0);
    if (!p) return false;
    p->style = -1;
    skyLamps.push_back({static_cast<int>(L.map.lamps.size()) - 1, static_cast<int>(L.skies.size())});
    Sky o;
    o.at = at;
    o.turn = turn;
    o.l = l;
    o.w = w;
    o.shape = s;
    o.lamp = static_cast<int>(L.map.lamps.size()) - 1;
    o.hole = hole;
    L.skies.push_back(o);
    return true;
  }
  std::vector<std::pair<int, int>> skyLamps, shining; // a lamp, and the skylight or the thing it belongs to
  std::vector<P2> bulbs;
  bool Bulb(P2 q, double y, double turn, double power, double apart, bool warm, bool safe = false) {
    for (P2 o : bulbs) if (std::abs(o.x - q.x) < apart && plan::Length(o - q) < apart) return false;
    plan::Lamp* p = F.AddLamp(q, y, turn, power);
    if (!p) return false;
    p->warm = warm;
    p->style = -1; // when it fails goes by the age: Burns()
    p->zone = safe ? 1 : 0;
    bulbs.push_back(q);
    return true;
  }
  void Lamps() {
    const Lot& q = well;
    const double c = kRound / 2, m = (q.v0 + q.v1) / 2;
    // the Well, and the way round it
    const double wide = q.W() - kHousing;
    Skylight(q.At(q.u0 + wide / 2, m), q.turn, wide * .7, 6, 4.2, false);
    for (double u : {.24, .76}) for (double v : {.2, .8}) Bulb(q.At(q.u0 + wide * u, q.v0 + q.D() * v), HighOf(Well) - 2.2, q.turn, 1.2, 2, true, true);
    const P2 corner[4] = {q.At(q.u0 - kThick - c, q.v1 + kThick + c), q.At(q.u0 - kThick - c, q.v0 - kThick - c), q.At(q.u1 + kThick + c, q.v0 - kThick - c), q.At(q.u1 + kThick + c, q.v1 + kThick + c)};
    for (int s = 0; s < 4; ++s) {
      const P2 a = corner[s], b = corner[(s + 1) % 4], e = b - a;
      const int n = std::max(2, static_cast<int>(plan::Length(e) / 8));
      for (int k = 0; k < n; ++k) {
        Bulb(a + e * (static_cast<double>(k) / n), HighOf(Ring) - .10, std::atan2(e.z, e.x), 1.25, 3, true, true);
        Skylight(a + e * ((k + .5) / n), std::atan2(e.z, e.x), 3.4, 2, 1.9, false);
      }
    }
    const P2 in{std::cos(L.door.turn), std::sin(L.door.turn)};
    if (plan::Lamp* p = F.AddLamp(P2{L.door.x, L.door.z} + in * 5.2, 5.3, L.door.turn, 1.6, 0)) { p->style = -1; p->zone = 2; } // above the escalator, in every age
    for (const Hall_& h : halls) {
      const Lot& l = h.lot;
      const int nu = std::max(2, static_cast<int>(l.W() / 8.5)), nv = std::max(1, static_cast<int>(l.D() / 8.5));
      const double y = HighOf(h.kind) - (h.kind == Patio || h.kind == Food ? 1.3 : .10);
      if (h.kind == Patio) Skylight(l.Mid(), l.turn, l.W() * .55, l.D() * .5, 3.4, false);
      else if (h.kind == Food) for (double u : {.3, .7}) Skylight(l.At(l.u0 + l.W() * u, l.v0 + l.D() * .5), l.turn, 5, 3, 2.4, false);
      else for (int k = 0; k < 3; ++k) { const double u = r.Range(.15, .85), v = r.Range(.2, .8), s = r.Range(1.6, 3.2), tilt = r.Range(-.5, .5), part = r.Range(.5, .9); if (k < 2 || h.kind == Market) Skylight(l.At(l.u0 + l.W() * u, l.v0 + l.D() * v), l.turn + tilt, s, s * part, 1.7, true); }
      for (int i = 0; i < nu; ++i) for (int j = 0; j < nv; ++j) Bulb(l.At(l.u0 + l.W() * (i + .5) / nu, l.v0 + l.D() * (j + .5) / nv), y, l.turn, 1.15, 4, h.kind != Market);
    }
    for (const kit::Way& w : K.ways) {
      const double l = plan::Length(w.b - w.a), turn = std::atan2(w.b.z - w.a.z, w.b.x - w.a.x);
      if (w.kind == Walk) {
        const int n = std::max(1, static_cast<int>(std::lround(l / 8.5)));
        for (int k = 0; k < n; ++k) {
          const P2 e = w.b - w.a, a = w.a + e * ((k + .25) / n), b = w.a + e * ((k + .75) / n);
          if (KindAt(a) == Walk && L.map.Clear(a, 1) > .8) Bulb(a, kWalkHeight - .10, turn, r.Range(.95, 1.15), 6.2, true);
          if (KindAt(b) == Walk && w.w > 3 && r.Chance(.72)) Skylight(b, turn, r.Range(2.6, 3.6), std::min(2.0, w.w - 1.6), 1.7, false);
        }
      } else if (w.kind == Back) {
        const int n = std::max(1, static_cast<int>(std::lround(l / 8)));
        for (int k = 0; k < n; ++k) {
          const P2 a = w.a + (w.b - w.a) * ((k + .5) / n);
          if (KindAt(a) == Back) Bulb(a, HighOf(Back) - .09, turn, r.Range(.38, .5), 5.5, false);
          if (r.Chance(.06)) Skylight(w.a + (w.b - w.a) * ((k + .85) / n), turn, 1.0, .7, .6, true);
        }
      }
    }
    for (const kit::Room& o : K.rooms) {
      if (Grand(o.kind) || o.kind == Well) continue;
      P2 at;
      if (!F.MiddleOf(o, &at)) continue;
      const double room = o.lot.W() * o.lot.D(), power = r.Range(.62, .85), y = HighOf(o.kind) - .10;
      const bool torn = r.Chance(o.kind == Stock ? .10 : .22);
      if (room > 62 && o.kind != Stock) { const Lot l = Along(o.lot); for (double u : {.25, .75}) Bulb(l.At(l.u0 + l.W() * u, (l.v0 + l.v1) / 2), y, l.turn, power, 3, r.Chance(.5)); }
      else Bulb(at, y, o.lot.turn, o.kind == Stock ? .45 : power, 2.5, r.Chance(.5));
      const double s = r.Range(1.0, 1.8), dx = r.Range(-.2, .2), dz = r.Range(-.2, .2), tilt = r.Range(-.6, .6);
      if (torn && std::min(o.lot.W(), o.lot.D()) > 2.8) Skylight(o.lot.Mid() + o.lot.U() * (dx * o.lot.W()) + plan::Left(o.lot.U()) * (dz * o.lot.D()), o.lot.turn + tilt, s, s * .7, 1.0, true);
    }
    for (int w = 0; w < 2; ++w) Bulb(P2{L.handle[w].x, L.handle[w].z} + L.handle[w].n * .9, 2.5, std::atan2(L.handle[w].n.z, L.handle[w].n.x), .5, .1, false, true);
  }

  // ---------------------------------------------------------------- furniture
  bool Put(Thing kind, P2 at, double turn, double w, double d, double h, int shape) { return F.Put(static_cast<int>(kind), at, turn, w, d, h, shape); }
  bool Against(Thing kind, double w, double d, double h, int shape, bool corner = false) { return F.Against(static_cast<int>(kind), w, d, h, shape, nullptr, nullptr, corner); }
  void Seats(P2 at, double turn, int shape) { // a small table and its chairs
    if (!Put(Thing::Table, at, turn, .8, .8, .74, shape)) return;
    const int n = 2 + r.Int(3);
    for (int k = 0; k < n; ++k) { const double a = turn + k * kPi / 2; Put(Thing::Chair, at + P2{std::cos(a), std::sin(a)} * .72, a + kPi / 2, .42, .44, .86, shape); }
  }
  void FitShop(const kit::Room& o, Trade trade) {
    const Lot& l = o.lot;
    const double w = l.W(), d = l.D();
    const auto Rows = [&](Thing kind, double lu, double dv, double h, double du, double sv, double chance) {
      for (double v = l.v0 + 1.7; v < l.v1 - 1.4; v += sv) for (double u = l.u0 + 1.4; u + lu < l.u1 - 1.2; u += du) if (r.Chance(chance)) Put(kind, l.At(u + lu / 2, v), l.turn, lu, dv, h, o.shape);
    };
    const double round = 2 * (w + d);
    const auto Along = [&](Thing kind, double lu, double dv, double h, double each) { for (int k = 1 + static_cast<int>(round / each); k > 0; --k) Against(kind, lu, dv, h, o.shape); };
    if (trade != Trade::Empty) Against(Thing::Counter, std::min(2.0, std::min(w, d) * .4), .62, 1.0, o.shape);
    if (trade != Trade::Empty && r.Chance(.10)) { for (int k = 0; k < 3; ++k) Against(Thing::Crate, .7, .5, .6, o.shape, true); return; } // it has yet to open, or has moved out
    switch (trade) {
      case Trade::Clothes:
        Rows(Thing::Rack, 1.4, .6, 1.45, 2.3, 1.75, .80);
        Along(Thing::Bust, .5, .5, 1.7, 7);
        Along(Thing::Rack, 1.5, .55, 1.5, 7);
        for (int k = 0; k < 2; ++k) Against(Thing::Table, .8, .8, .74, o.shape, true);
        Against(Thing::Bench, 1.3, .45, .44, o.shape);
        break;
      case Trade::Books: case Trade::Sound:
        Rows(Thing::Shelf, 1.6, .5, 1.5, 2.6, 1.8, .82);
        Along(Thing::Shelf, 1.6, .4, 2.1, 3.0);
        Against(Thing::Chair, .46, .48, .84, o.shape, true);
        break;
      case Trade::Food:
        Rows(Thing::Shelf, 1.8, .7, 1.6, 2.0, 2.0, .92);
        Along(Thing::Shelf, 1.8, .45, 2.0, 3.4);
        for (int k = 0; k < 3; ++k) Against(Thing::Crate, .6, .45, .5, o.shape);
        break;
      case Trade::Shoes:
        Along(Thing::Shelf, 1.6, .36, 2.0, 2.6);
        for (double v = l.v0 + 1.9; v < l.v1 - 1.6; v += 2.4) for (double u = l.u0 + 2.2; u < l.u1 - 1.9; u += 2.6) if (r.Chance(.6)) { const double t = r.Range(-.06, .06); Put(Thing::Bench, l.At(u, v), l.turn + t, 1.5, .45, .44, o.shape); }
        break;
      case Trade::Home:
        for (int k = 5 + static_cast<int>(w * d / 9); k > 0; --k) { const double x = r.Range(.15, .85), z = r.Range(.15, .85), t = r.Range(-.2, .2); Seats(l.At(l.u0 + w * x, l.v0 + d * z), l.turn + t, o.shape); }
        Along(Thing::Shelf, 1.4, .45, 1.9, 4.6);
        for (int k = 0; k < 3; ++k) Against(Thing::Planter, .7, .7, .6, o.shape, true);
        break;
      case Trade::Toys:
        Rows(Thing::Shelf, 1.4, .5, 1.3, 2.4, 1.9, .74);
        Along(Thing::Shelf, 1.5, .42, 1.9, 3.8);
        for (int k = 0; k < 2; ++k) if (r.Chance(.6)) Against(Thing::Ride, 1.2, .7, 1.1, o.shape);
        break;
      case Trade::Cafe:
        for (double v = l.v0 + 1.6; v < l.v1 - 1.4; v += 2.1) for (double u = l.u0 + 1.6; u < l.u1 - 1.4; u += 2.1) if (r.Chance(.78)) Seats(l.At(u, v), l.turn, o.shape);
        Against(Thing::Vending, .95, .75, 1.85, o.shape);
        Against(Thing::Counter, 2.2, .7, 1.05, o.shape);
        for (int k = 0; k < 3; ++k) Against(Thing::Planter, .7, .7, .6, o.shape, true);
        Against(Thing::Bin, .5, .5, 1.05, o.shape);
        break;
      default:
        for (int k = 5 + static_cast<int>(w * d / 16); k > 0; --k) { const double cw = r.Range(.5, .9), ch = r.Range(.4, 1.2); Against(Thing::Crate, cw, .5, ch, o.shape, k % 2 == 0); }
        if (r.Chance(.7)) Against(Thing::Ladder, .55, .35, 1.9, o.shape);
        for (int k = r.Int(3); k > 0; --k) Against(Thing::Shelf, 1.4, .45, 1.9, o.shape);
        if (r.Chance(.4)) Against(Thing::Trolley, .58, .95, 1.0, o.shape);
        if (r.Chance(.5)) Against(Thing::Counter, 1.6, .62, 1.0, o.shape);
        break;
    }
  }
  void Furnish() {
    const P2 dr{L.door.x, L.door.z}, in{std::cos(L.door.turn), std::sin(L.door.turn)};
    F.Hold(plan::Strip(dr - in * 5, dr, 3.4));
    F.Hold(plan::Strip(L.grille.a - L.grille.n * 2.4, L.grille.b + L.grille.n * 4, 5.4));
    F.Hold(plan::Oblong({L.start.x, L.start.z}, 2, 2, 0));
    for (int w = 0; w < 2; ++w) {
      F.Hold(plan::Strip({L.handle[w].x, L.handle[w].z}, P2{L.handle[w].x, L.handle[w].z} + L.handle[w].n * 1.3, 1.2));
      for (size_t k = 0; k + 1 < paths[w].size(); ++k) F.Hold(plan::Strip(paths[w][k], paths[w][k + 1], .9, .3));
    }
    for (const Medal& m : L.medals) if (m.stage < 4) F.Hold(plan::Oblong(m.at, 2.6, 2.6, m.turn));
    // round the Well
    const Lot& q = well;
    const double c = kRound / 2;
    for (double u : {.22, .5, .78}) for (double v : {q.v0 - kThick - c, q.v1 + kThick + c}) { const bool bench = u == .5; Put(bench ? Thing::Board : Thing::Planter, q.At(q.u0 + q.W() * (bench ? .36 : u), v + (bench ? 1.6 * (v > 0 ? 1 : -1) : 0)), q.turn, bench ? 1.2 : 2.2, bench ? .3 : 1.2, bench ? 1.9 : .6, L.map.FloorAt(q.At(q.u0 + q.W() * u, v))); }
    for (double u : {.25, .75}) for (double v : {.18, .82}) Put(Thing::Planter, q.At(q.u0 + (q.W() - kHousing) * u, q.v0 + q.D() * v), q.turn, 2.4, 1.5, .6, L.map.FloorAt(q.At(q.u0 + 1, (q.v0 + q.v1) / 2)));
    for (const kit::Room& o : K.rooms) {
      if (F.Walls(o.shape).empty()) continue;
      const Lot& l = o.lot;
      const double w = l.W(), d = l.D();
      switch (o.kind) {
        case Shop: FitShop(o, static_cast<Trade>(L.tradeOf[static_cast<size_t>(o.shape)])); break;
        case Stock: {
          if (o.shape == L.handle[0].shape || o.shape == L.handle[1].shape) { Against(Thing::Crate, .7, .5, .6, o.shape, true); break; }
          for (int k = 1 + static_cast<int>(w * d / 7); k > 0; --k) { const int what = r.Int(6); if (what < 3) Against(Thing::Shelf, r.Range(1.0, 1.7), .45, 2.0, o.shape); else if (what < 5) { const double cw = r.Range(.5, 1.0), ch = r.Range(.4, 1.3); Against(Thing::Crate, cw, .6, ch, o.shape, true); } else Against(Thing::Ladder, .55, .35, 1.9, o.shape); }
          break;
        }
        case Odd: Odds(o); break;
        case Market:
          for (double v = l.v0 + 2.6; v < l.v1 - 4; v += 2.5) for (double u = l.u0 + 2.2; u < l.u1 - 3.4; u += 1.84) if (std::abs(u + .9 - (l.u0 + l.u1) / 2) > 1.3 && !r.Chance(.07)) Put(Thing::Shelf, l.At(u + .9, v), l.turn, 1.8, .9, 1.7, o.shape);
          for (double u = l.u0 + 2.5; u < l.u1 - 2; u += 2.6) Put(Thing::Till, l.At(u, l.v1 - 1.9), l.turn, .8, 1.7, .95, o.shape);
          for (int k = 0; k < 9; ++k) Against(Thing::Trolley, .58, .95, 1.0, o.shape);
          for (int k = 5 + static_cast<int>((w + d) / 5); k > 0; --k) Against(Thing::Shelf, 1.8, .6, 2.1, o.shape);
          break;
        case Food:
          for (double v = l.v0 + 2.6; v < l.v1 - 2.2; v += 2.3) for (double u = l.u0 + 2.2; u < l.u1 - 2; u += 2.3) if (r.Chance(.66)) Seats(l.At(u, v), l.turn, o.shape);
          for (int k = 0; k < 7; ++k) Against(Thing::Counter, 2.6, .8, 1.1, o.shape);
          for (int k = 0; k < 5; ++k) Against(Thing::Bin, .5, .5, 1.05, o.shape);
          for (int k = 0; k < 4; ++k) Against(Thing::Vending, .95, .75, 1.85, o.shape);
          for (int k = 0; k < 5; ++k) Against(Thing::Planter, 1.6, .7, .6, o.shape);
          break;
        case Cinema:
          Put(Thing::Counter, l.At((l.u0 + l.u1) / 2, l.v0 + d * .36), l.turn, 5.0, .9, 1.15, o.shape);
          for (int k = 0; k < 3; ++k) { const double x = (k - 1) * 4.2; Put(Thing::Stall, l.At((l.u0 + l.u1) / 2 + x, l.v0 + d * .68), l.turn, 1.7, 1.1, 2.4, o.shape); }
          for (int k = 0; k < 6; ++k) Against(Thing::Bench, 1.8, .55, .46, o.shape);
          for (int k = 0; k < 3; ++k) Against(Thing::Vending, .95, .75, 1.85, o.shape);
          break;
        case Patio:
          Put(Thing::Fountain, l.Mid(), l.turn, 3.6, 3.6, .7, o.shape);
          for (double u : {.2, .8}) for (double v : {.2, .8}) Put(Thing::Planter, l.At(l.u0 + w * u, l.v0 + d * v), l.turn, 2.0, 1.1, .6, o.shape);
          for (int k = 0; k < 4; ++k) Against(Thing::Bench, 1.8, .55, .46, o.shape);
          break;
        default: break;
      }
    }
    for (const kit::Way& y : K.ways) {
      if (y.kind != Walk) continue;
      const double l = plan::Length(y.b - y.a), turn = std::atan2(y.b.z - y.a.z, y.b.x - y.a.x);
      const P2 e = plan::Unit(y.b - y.a);
      for (double t = r.Range(3, 7); t < l - 2; t += r.Range(3.4, 7)) {
        const P2 at = y.a + e * t;
        const int s = L.map.FloorAt(at), what = r.Int(10);
        if (s < 0 || L.map.shapes[static_cast<size_t>(s)].kind != Walk || F.Walls(s).empty()) continue;
        if (y.w > 3.7 && what < 4) Put(Thing::Planter, at, turn, 1.9, 1.0, .6, s);
        else if (y.w > 3.7 && what < 6) { Put(Thing::Bench, at, turn, 1.8, .55, .46, s); Put(Thing::Bin, at + e * 1.4, turn, .5, .5, 1.05, s); }
        else if (y.w > 4.6 && what < 8) Put(Thing::Stall, at, turn, 1.9, 1.2, 2.4, s);
        else { const int k = r.Int(5); Against(k == 0 ? Thing::Phone : k == 1 ? Thing::Vending : k == 2 ? Thing::Ride : k == 3 ? Thing::Bench : Thing::Bin, k == 0 ? .9 : k == 1 ? .95 : k == 2 ? 1.2 : k == 3 ? 1.8 : .5, k == 0 ? .5 : k == 1 ? .75 : k == 2 ? .7 : k == 3 ? .5 : .5, k == 0 ? 2.0 : k == 1 ? 1.85 : k == 2 ? 1.1 : k == 3 ? .46 : 1.05, s); }
      }
    }
  }
  /** A shop that is not quite right. */
  void Odds(const kit::Room& o) {
    const Lot& l = o.lot;
    const int what = r.Int(5);
    if (what == 0) for (int k = 0; k < 26; ++k) { const double x = r.Range(.12, .88), z = r.Range(.12, .88), a = r.Range(-.05, .05); Put(Thing::Bust, l.At(l.u0 + l.W() * x, l.v0 + l.D() * z), l.turn + a, .5, .5, 1.7, o.shape); } // all face one way
    else if (what == 1) for (int k = 0; k < 9; ++k) Against(Thing::Phone, .9, .5, 2.0, o.shape);
    else if (what == 2) Put(Thing::Ride, l.Mid(), l.turn, 1.2, .7, 1.1, o.shape);
    else if (what == 3) for (int k = 0; k < 22; ++k) { const double x = r.Range(.1, .9), z = r.Range(.1, .9), a = r.Range(0, 6); Put(Thing::Trolley, l.At(l.u0 + l.W() * x, l.v0 + l.D() * z), a, .58, .95, 1.0, o.shape); }
    else for (double v = l.v0 + 1.2; v < l.v1 - .8; v += 1.5) for (double u = l.u0 + 1.2; u < l.u1 - .8; u += 1.5) Put(Thing::Planter, l.At(u, v), l.turn, .7, .7, .6, o.shape);
  }

  void Sort() {
    for (const kit::Gap& g : F.Doorways()) {
      Opening o;
      o.a = g.a;
      o.b = g.b;
      o.n = g.n;
      o.w = g.w;
      o.h = L.map.shapes[static_cast<size_t>(g.shape)].height;
      const int a = KindAt(g.a - g.n * .2), b = KindAt(g.b + g.n * .2);
      o.from = a >= 0 ? a : Walk;
      o.to = b >= 0 ? b : Walk;
      L.openings.push_back(o);
    }
    L.skyOf.assign(L.map.lamps.size(), -1);
    for (const auto& s : skyLamps) L.skyOf[static_cast<size_t>(s.first)] = s.second;
    L.shutOf.assign(L.map.lamps.size(), -1);
    L.thingOf.assign(L.map.lamps.size(), -1);
    for (const auto& s : shining) L.thingOf[static_cast<size_t>(s.first)] = s.second;
    for (size_t k = 0; k < L.shuts.size(); ++k) if (L.shuts[k].lamp >= 0) L.shutOf[static_cast<size_t>(L.shuts[k].lamp)] = static_cast<int>(k);
    L.dressing.assign(L.map.chunks.size(), {});
    const auto Of = [&](int shape) -> Dressing& { return L.dressing[static_cast<size_t>(L.map.ChunkOf(shape))]; };
    for (size_t k = 0; k < L.openings.size(); ++k) { const int s = L.map.FloorAt((L.openings[k].a + L.openings[k].b) * .5); if (s >= 0) Of(s).openings.push_back(static_cast<int>(k)); }
    for (size_t k = 0; k < L.signs.size(); ++k) Of(L.signs[k].shape).signs.push_back(static_cast<int>(k));
    for (size_t k = 0; k < L.shuts.size(); ++k) Of(L.shuts[k].shape).shuts.push_back(static_cast<int>(k));
    for (size_t k = 0; k < L.skies.size(); ++k) Of(L.skies[k].shape).skies.push_back(static_cast<int>(k));
    for (size_t k = 0; k < L.lines.size(); ++k) Of(L.lines[k].shape).lines.push_back(static_cast<int>(k));
    for (size_t k = 0; k < L.medals.size(); ++k) if (L.medals[k].shape >= 0) Of(L.medals[k].shape).medals.push_back(static_cast<int>(k));
    for (const kit::Room& o : K.rooms) L.rooms += L.map.FloorAt(o.lot.Mid()) >= 0 && !F.Walls(o.shape).empty();
  }
};

} // namespace

namespace {
bool Lay(Level& level, uint32_t seed, uint32_t again) {
  level = Level{};
  level.seed = seed;
  level.map.w = kWide;
  level.map.d = kDeep;
  Builder b(level, Hash(seed, 5, 510 + 1000 * again));
  b.AddZone(0);
  b.Districts();
  b.Tangle(40, 20, 48, false);
  for (int k = 0; k < 9; ++k) {
    const int zone = b.AddZone(0);
    const double l = b.r.Range(110, 230), a = b.r.Range(0, 2 * kPi), w = b.r.Range(3.8, 5.6);
    const P2 at{b.r.Range(60, kWide - 60), b.r.Range(50, kDeep - 50)};
    b.K.Avenue(at, a, l, w, Walk, zone, kWalkHeight);
  }
  b.Tangle(16, 12, 24, true);
  b.TheWell();
  b.Halls();
  b.K.Folds(26, Back, Folded, HighOf(Back), [&](const Poly& p) { for (const Poly& o : b.halo) if (plan::Meet(p, o)) return false; return true; });
  b.K.Join(Doorway, kFrontHigh, [&](const kit::Space& x, const kit::Space& y, const Kit&) { return b.RuleOf(x, y); });
  b.Heights();
  b.Plain();
  if (!b.Handles()) return false;
  b.F.Begin();
  b.Medals();
  b.Lines();
  b.Lamps();
  b.Fronts();
  b.Furnish();
  const P2 in{std::cos(level.door.turn), std::sin(level.door.turn)};
  std::vector<P2> need{{level.start.x, level.start.z}, level.grille.a - level.grille.n * 1.2, P2{level.door.x, level.door.z} - in * 1.6};
  for (const Fixture& h : level.handle) need.push_back(P2{h.x, h.z} + h.n * .9);
  if (!b.F.ClearWays(need, 5, -1)) return false;
  b.Depths();
  b.Tubes();
  b.Shiners();
  level.map.Group();
  b.Sort();
  return true;
}
} // namespace

/** Now and then a plan has no two rooms far enough apart for its handles: then it is laid once more. */
bool Build(Level& level, uint32_t seed) {
  for (uint32_t again = 0; again < 4; ++again) if (Lay(level, seed, again)) return true;
  return false;
}

uint32_t Print(const Level& level) {
  uint32_t h = Hash(level.seed, static_cast<uint32_t>(level.map.lamps.size()), static_cast<uint32_t>(level.signs.size()));
  for (const plan::Lamp& l : level.map.lamps) h = Hash(h, static_cast<uint32_t>(std::lround(l.x * 20)), static_cast<uint32_t>(std::lround(l.z * 20)));
  for (const Fixture& f : level.handle) h = Hash(h, static_cast<uint32_t>(std::lround(f.x * 20)), static_cast<uint32_t>(std::lround(f.z * 20)));
  return h;
}

bool Barred(const State& s, Bar what) {
  switch (what) {
    case Bar::Grille: return s.age < kAges - 1;
    case Bar::Roller: return s.age > 0;
    case Bar::Boards: return s.age == 0;
    default: return !s.Open();
  }
}

Pane PaneOf(const Shut& s) {
  const double in = s.w / 2 - kPanePost;
  Pane p;
  p.x0 = -in;
  p.x1 = in;
  if (2 * in < 2.9) return p;
  p.door = s.look & 1 ? 1 : -1;
  constexpr double door = .98; // and the post beside it
  if (p.door > 0) p.x1 -= door;
  else p.x0 += door;
  return p;
}

bool Shines(uint32_t look, int age) {
  constexpr double kShines[kAges] = {1, .72, .05, 0};
  return Hash(look, 5, 63) / 4294967296.0 < kShines[std::clamp(age, 0, kAges - 1)];
}
int StyleAt(const Level& level, int lamp, int age) {
  const plan::Lamp& l = level.map.lamps[static_cast<size_t>(lamp)];
  if (l.zone == 4) return Shines(l.key, age) ? -1 : kOut;
  if (level.skyOf[static_cast<size_t>(lamp)] >= 0) return age == kAges - 1 ? -1 : kOut;
  if (l.zone == 2) return -1;
  if (age == kAges - 1) return kOut;
  if (l.zone == 3) { // in a window
    constexpr double kShown[3] = {1, .62, .05};
    return Hash(l.key, 5, 62) / 4294967296.0 < kShown[age] ? -1 : kOut;
  }
  const double h = Hash(l.key, 5, 61) / 4294967296.0;
  constexpr double kLit[3] = {1, .86, .36}, kFailing[3] = {0, .10, .20};
  if (l.zone == 1) return age == 2 && h < .3 ? 0 : -1;
  if (h >= kLit[age]) return kOut;
  return h < kFailing[age] ? static_cast<int>(l.key % static_cast<uint32_t>(kTubeStyles)) : -1;
}
double Burns(const Level& level, int lamp, int age, double time) {
  const int style = StyleAt(level, lamp, age);
  return style == kOut ? 0 : style < 0 ? 1 : TubeLight(level.map.lamps[static_cast<size_t>(lamp)].key, style, time);
}

// ------------------------------------------------------------------ once round
int Round::Step(const Level& level, double x, double z) {
  const P2 d = P2{x, z} - level.middle, e{std::cos(level.turn), std::sin(level.turn)};
  const double u = std::abs(plan::Dot(d, e)), v = std::abs(plan::Cross(e, d));
  // on the way round, or a few steps into what opens off it
  if ((u < level.halfW - .3 && v < level.halfD - .3) || u > level.halfW + 9 || v > level.halfD + 9) { on_ = false; gone = 0; return 0; }
  const double a = std::atan2(d.z, d.x);
  if (!on_) { on_ = true; last_ = a; gone = 0; return 0; }
  gone += std::remainder(a - last_, 2 * kPi);
  last_ = a;
  if (std::abs(gone) < 2 * kPi) return 0;
  const int way = gone > 0 ? 1 : -1;
  gone = 0;
  return way;
}
int After(int age, int way) { return std::clamp(age + way, 0, kAges - 1); }

// ------------------------------------------------------------------ the handles
V3 PlaceOf(const Level& level, int which) {
  const Fixture& h = level.handle[which];
  return {h.x + h.n.x * .20, 1.15, h.z + h.n.z * .20};
}
int AimedAt(const Level& level, V3 eye, V3 look) {
  for (int w = 0; w < 2; ++w) {
    const V3 at = PlaceOf(level, w), d{at.x - eye.x, at.y - eye.y, at.z - eye.z};
    const double far2 = d.x * d.x + d.y * d.y + d.z * d.z, ahead = d.x * look.x + d.y * look.y + d.z * look.z;
    if (far2 < 2.0 * 2.0 && ahead > 0 && std::sqrt(std::max(0.0, far2 - ahead * ahead)) < .38) return w;
  }
  return -1;
}

bool PastDoor(const Level& level, double x, double z) {
  const P2 in{std::cos(level.door.turn), std::sin(level.door.turn)}, d = P2{x, z} - P2{level.door.x, level.door.z};
  return plan::Dot(d, in) > 1.2 && plan::Dot(d, in) < 6 && std::abs(plan::Cross(in, d)) < level.door.w;
}

} // namespace mall
} // namespace yr
