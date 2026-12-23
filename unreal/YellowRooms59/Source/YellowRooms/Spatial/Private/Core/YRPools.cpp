#include "Core/YRPools.h"

#include "Core/YRRng.h"
#include "Core/YRSchool.h"
#include "YRPlanFit.h"

#include <algorithm>
#include <cmath>
#include <queue>

namespace yr {
namespace pools {

using kit::Kit;
using kit::kPi;
using kit::Lot;
using plan::P2;
using plan::Poly;

school::Sun Day() {
  constexpr double kHigh = 25 * kPi / 180, kFrom = -38 * kPi / 180;
  school::Sun s;
  s.to = {std::cos(kFrom) * std::cos(kHigh), std::sin(kHigh), std::sin(kFrom) * std::cos(kHigh)};
  s.lux = 1500;
  s.r = 1;
  s.g = .88;
  s.b = .68;
  s.sky = {300, 1, .95, .84};
  return s;
}

namespace {

constexpr double kHigh[5] = {2.75, 3.1, 3.9, 4.55, 5.55}, kHead[5] = {2.55, 2.75, 3.55, 4.25, 5.25}; // of a room, and of the windows that go with it
constexpr double kRingHigh = 2.9, kWalkHigh = 2.6, kSourceHigh = 5.55;
constexpr double kRingWide = 2.4, kRingWall = .45, kHall = 8.6;

bool Dry_(int kind) { return kind == Dry || kind == Deck || kind == Walk || kind == Folded || kind == Island || kind == Doorway; }

struct Builder {
  Level& L;
  Rng r;
  Kit K;
  kit::Fitter F;
  std::vector<int> arcOf;                              // by shape, -1 for none
  std::vector<std::pair<int, std::vector<P2>>> knees;  // of the square passages: the shape and its corners
  Builder(Level& level, int attempt) : L(level), r(Hash(level.seed, static_cast<uint32_t>(7 + attempt), 710)), K(level.map, r), F(K, level.seed) { F.apart = .1; }

  int AddZone(double turn) {
    L.zones.push_back({turn, r.Int(5)});
    return static_cast<int>(L.zones.size()) - 1;
  }
  double RoomHigh(double least) {
    const bool more = r.Chance(.5);
    return kHigh[least < 3.6 ? 0 : least < 5.5 ? 1 : least < 8 ? (more ? 2 : 1) : least < 12 ? (more ? 3 : 2) : (more ? 4 : 3)];
  }

  // ---------------------------------------------------------------- halls
  void Hall(const Lot& l, int zone) {
    const double w = l.W(), d = l.D(), least = std::min(w, d), most = std::max(w, d), high = RoomHigh(least);
    if (least > 7.5 && least < 22.6 && most < least * 1.5 && r.Chance(.34)) { // no further from its square than a doorway goes through
      const double inner = std::min(least / 2 - .16, 11.0), turn = l.turn + r.Range(0, .3);
      const int sides = inner < 5.5 ? 14 : inner < 8 ? 20 : 28;
      K.Fill(l.Shape(), zone);
      kit::Room o;
      o.lot = Lot::Round(l.Mid(), inner * 1.4, inner * 1.4, l.turn);
      o.kind = r.Chance(.24) ? Deck : Round;
      o.zone = zone;
      o.shape = K.Lay(plan::Regular(l.Mid(), inner, sides, turn), o.kind, zone, std::max(high, kHigh[2]));
      K.rooms.push_back(o);
      return;
    }
    const double t = r();
    const int kind = t < .18 ? (least > 6.6 ? Deck : Flood) : t < .37 ? Dry : t < .44 ? Dark : t < .50 ? Odd : Flood;
    K.AddRoom(l, kind, zone, high);
  }
  void Cellar(const Lot& l, int zone) {
    K.Split(l, 5.6, 2.5, .3, [&](const Lot& q) {
      const double t = r();
      K.AddRoom(q, t < .60 ? Flood : t < .84 ? Dry : t < .94 ? Dark : Odd, zone, RoomHigh(std::min(q.W(), q.D())));
    });
  }
  void Districts() {
    const int zone0 = AddZone(0);
    K.Split(Lot::Round({kSideX / 2, kSideZ / 2}, kSideX - 4, kSideZ - 4, 0), 70, 32, .2, [&](const Lot& l) {
      const int zone = r.Chance(.12) ? zone0 : AddZone(0);
      constexpr double kMost[5] = {7.5, 9.5, 12, 16, 26};
      const double most = kMost[r.Int(5)];
      K.Split(l, most, std::max(2.9, most * .30), .35, [&](const Lot& q) { Hall(q, zone); });
    });
  }
  /** Halls turned out of line: small ones, square passages one inside the other, dry corridors for whoever kept this. */
  void Tangle(int count, double least, double most, bool small) {
    for (int k = 0; k < count; ++k) {
      const double w = r.Range(least, most), d0 = r.Range(least, most), by = r.Range(9, 40), turn = (r.Chance(.5) ? by : -by) * kPi / 180;
      const double d = d0 * .9, edge = std::hypot(w, d) / 2 + 3;
      const double x = r.Range(edge, kSideX - edge), z = r.Range(edge, kSideZ - edge);
      const Lot l = Lot::Round({x, z}, w, d, turn);
      K.Fill(l.Shape(), 0);
      const Lot in = l.Inset(kit::kHalfWall);
      const int zone = AddZone(turn), what = small ? 0 : r.Int(10);
      if (what < 3) Cellar(in, zone);
      else if (what < 6) {
        Lot q = in;
        for (int n = 0; n < 4 && std::min(q.W(), q.D()) > 9; ++n) {
          const int shape = static_cast<int>(L.map.shapes.size());
          const double c = kRingWide / 2;
          knees.push_back({shape, {q.At(q.u0 + c, q.v0 + c), q.At(q.u1 - c, q.v0 + c), q.At(q.u1 - c, q.v1 - c), q.At(q.u0 + c, q.v1 - c)}});
          q = K.Rings(q, 1, kRingWide, .3, Ring, zone, kRingHigh);
        }
        Hall(q.Inset(-kit::kHalfWall), zone);
      } else {
        kit::Bands how;
        how.kind = Walk;
        how.height = kWalkHigh;
        how.cor0 = 1.9;
        how.cor1 = 2.3;
        how.band0 = 6;
        how.band1 = 11;
        how.block0 = 7;
        how.block1 = 14;
        K.Divide(in, how, zone, [&](const Lot& q) { K.Split(q, 8, 3.0, .3, [&](const Lot& o) { Hall(o, zone); }); });
      }
    }
  }
  /** A round passage, cut through whatever was there. */
  bool RoundWay(const Arc& a, int parts = 0) {
    const double sweep = a.a1 - a.a0;
    const int n = parts ? parts : std::max(3, static_cast<int>(std::ceil(a.r * std::abs(sweep) / 2.3)));
    for (int k = 0; k <= n; ++k) { const P2 q = a.at + P2{std::cos(a.a0 + sweep * k / n), std::sin(a.a0 + sweep * k / n)} * a.r; if (q.x < 6 || q.z < 6 || q.x > kSideX - 6 || q.z > kSideZ - 6) return false; }
    const int id = static_cast<int>(L.arcs.size()), zone = AddZone(0);
    const auto Part = [&](double from, double to, double b0, double b1) {
      const P2 e0{std::cos(b0), std::sin(b0)}, e1{std::cos(b1), std::sin(b1)};
      return Poly{a.at + e0 * from, a.at + e0 * to, a.at + e1 * to, a.at + e1 * from};
    };
    const double more = .3 / a.r, lap = .004 / a.r, half = kRingWide / 2;
    const bool whole = sweep > 2 * kPi - .01;
    if (!whole) {
      K.Fill(Part(a.r - half - kRingWall, a.r + half + kRingWall, a.a0 - more, a.a0), zone);
      K.Fill(Part(a.r - half - kRingWall, a.r + half + kRingWall, a.a1, a.a1 + more), zone);
    }
    for (int k = 0; k < n; ++k) K.Fill(Part(a.r - half - kRingWall, a.r + half + kRingWall, a.a0 + sweep * k / n, a.a0 + sweep * (k + 1) / n + lap), zone);
    for (int k = 0; k < n; ++k) {
      const int s = K.Lay(Part(a.r - half, a.r + half, a.a0 + sweep * k / n, a.a0 + sweep * (k + 1) / n + (k + 1 < n || whole ? lap : 0)), Ring, zone, kRingHigh);
      arcOf.resize(static_cast<size_t>(s) + 1, -1);
      arcOf[static_cast<size_t>(s)] = id;
    }
    L.arcs.push_back(a);
    return true;
  }
  void RoundWays(int count) {
    for (int k = 0, t = 0; k < count && t < 400; ++t) {
      Arc a;
      const double x = r.Range(20, kSideX - 20), z = r.Range(20, kSideZ - 20);
      a.at = {x, z};
      a.r = r.Range(8, 34);
      a.a0 = r.Range(0, 2 * kPi);
      const double sweep = r.Range(110, 250);
      a.a1 = a.a0 + sweep * kPi / 180;
      k += RoundWay(a);
    }
  }
  int source = -1;
  /** Where the water starts to move: a dark round hall inside a round passage, and steps down in the middle of it. */
  void TheSource() {
    Arc a;
    const double x = kSideX * r.Range(.36, .64), z = kSideZ * r.Range(.36, .64);
    a.at = {x, z};
    constexpr int kParts = 24; // both sides of the wall between them alike, so that a doorway through it is square
    const double out = 1 / std::cos(kPi / kParts);
    a.r = (kHall + .5) * out + kRingWide / 2;
    a.a0 = r.Range(0, 2 * kPi);
    a.a1 = a.a0 + 2 * kPi;
    const int zone = AddZone(0);
    K.Fill(plan::Regular(a.at, a.r + 2, 32, 0), zone);
    RoundWay(a, kParts);
    K.Fill(plan::Regular(a.at, kHall + .49, kParts, a.a0 + kPi / kParts), zone);
    kit::Room o;
    o.lot = Lot::Round(a.at, kHall * 1.4, kHall * 1.4, 0);
    o.kind = Source;
    o.zone = zone;
    o.shape = source = K.Lay(plan::Regular(a.at, kHall, kParts, a.a0 + kPi / kParts), Source, zone, kSourceHigh);
    K.rooms.push_back(o);
    const double turn = r.Int(4) * kPi / 2;
    const P2 e{std::round(std::cos(turn)), std::round(std::sin(turn))}, at = a.at - e * (kDown * kDownRun / 2);
    L.door = {at.x, at.z, turn, kDownWide};
  }

  kit::Rule RuleOf(const kit::Space& a, const kit::Space& b) const {
    const auto Is = [&](int kind) { return a.kind == kind || b.kind == kind; };
    const bool da = Dry_(a.kind), db = Dry_(b.kind);
    // Once its doorways are cut the source and the ring round it are one space, called after the larger: what is
    // cut then leads out of the ring, for the ring lies all round.
    if (Is(Source)) return Is(Ring) ? kit::Rule{.1, 1, 1.5, 1.8} : kit::Rule{1, .3, 1.16, 1.6};
    if (Is(Folded)) return {.2, 1, 1.0, 1.2};
    kit::Rule o = da && db ? kit::Rule{1.3, .30, 1.1, 2.2} : da != db ? kit::Rule{1.7, .20, 1.1, 1.9} : kit::Rule{.45, .40, 1.2, 3.6};
    if (Is(Ring)) { o.wide = 1.16; o.wider = 1.6; o.more *= .45; }
    if (Is(Walk)) { o.wide = o.wider = 1.1; }
    if (Is(Odd)) { o.wide = o.wider = 1.1; o.cost *= 1.4; }
    if (a.zone != b.zone) { o.cost *= 1.3; o.more *= .6; }
    return o;
  }

  // ---------------------------------------------------------------- high and low
  double FloorOf(int shape) const { return L.floor[static_cast<size_t>(shape)]; }
  plan::Shape& Shape(int k) { return L.map.shapes[static_cast<size_t>(k)]; }
  int Lay(Poly p, int kind, int like, double floor) {
    const int s = K.Lay(std::move(p), kind, Shape(like).zone, Shape(like).height);
    L.floor.resize(static_cast<size_t>(s) + 1, 0);
    L.floor[static_cast<size_t>(s)] = floor;
    return s;
  }
  void Solid(Poly p, int like) {
    K.Fill(std::move(p), Shape(like).zone);
    L.floor.resize(L.map.shapes.size(), 0);
  }
  /** Is all of this one and the same floor? */
  bool Even(const Poly& p, int shape) {
    const plan::Shape& s = Shape(shape);
    const auto Same = [&](int c) {
      const int t = c < 0 ? -1 : K.OpenCell(c);
      return t >= 0 && (t == shape || (Shape(t).kind == s.kind && Shape(t).zone == s.zone && std::abs(Shape(t).height - s.height) < 1e-6 && FloorOf(t) == FloorOf(shape)));
    };
    bool all = true;
    K.Over(p, [&](int c) { all = all && Same(c); });
    for (P2 q : p) all = all && Same(K.CellOf(q));
    return all;
  }
  // before the doorways nothing solid stands; by 10 m bins, for there are thousands of them
  static constexpr int kBins = 52;
  std::vector<std::vector<Poly>> front = std::vector<std::vector<Poly>>(static_cast<size_t>(kBins) * kBins);
  std::vector<std::vector<Poly>> ends = std::vector<std::vector<Poly>>(static_cast<size_t>(kBins) * kBins); // where steps come down
  template <class Fn> static void Bins(const Poly& p, Fn fn) {
    double x0 = 1e9, z0 = 1e9, x1 = -1e9, z1 = -1e9;
    for (P2 q : p) { x0 = std::min(x0, q.x); z0 = std::min(z0, q.z); x1 = std::max(x1, q.x); z1 = std::max(z1, q.z); }
    const auto Bin = [](double v) { return std::clamp(static_cast<int>(v / 10), 0, kBins - 1); };
    for (int j = Bin(z0); j <= Bin(z1); ++j) for (int i = Bin(x0); i <= Bin(x1); ++i) fn(static_cast<size_t>(j) * kBins + static_cast<size_t>(i));
  }
  bool Free(const Poly& p) const {
    bool free = true;
    Bins(p, [&](size_t b) { for (const Poly& o : front[b]) free = free && !plan::Meet(p, o); });
    return free;
  }

  bool Steps(P2 at, P2 n, double wide, int shape, bool rails) {
    for (int steep = 0; steep < 2; ++steep) {
      const int count = steep ? 2 : 3;
      const double run = steep ? .24 : kRun;
      if (!Even(plan::Strip(at + n * .13, at + n * (count * run + (steep ? 0 : .7)), wide - .1), shape)) continue;
      const Poly on = plan::Strip(at, at + n * (count * run), wide - .02);
      bool landing = false; // of other steps: they end on the bottom, not on these
      Bins(on, [&](size_t b) { for (const Poly& o : ends[b]) landing = landing || plan::Meet(on, o); });
      if (landing) continue;
      const Poly end = plan::Strip(at + n * (count * run), at + n * (count * run + .5), wide - .02);
      Bins(end, [&](size_t b) { ends[b].push_back(end); });
      Flight f;
      f.at = at;
      f.n = n;
      f.w = wide;
      f.count = count;
      f.run = run;
      f.rails = rails && !steep;
      for (int k = 0; k < count; ++k) f.shape = Lay(plan::Strip(at + n * (k * run), at + n * ((k + 1) * run), wide), Step, shape, kBed * (k + 1) / (count + 1));
      L.flights.push_back(f);
      return true;
    }
    return false;
  }
  int lost = 0;
  /** Every doorway between a dry floor and the water gets its steps, and all of them their height. */
  void Levels() {
    L.floor.assign(L.map.shapes.size(), 0);
    for (size_t k = 0; k < L.floor.size(); ++k) if (!L.map.shapes[k].solid && !Dry_(L.map.shapes[k].kind)) L.floor[k] = kBed;
    for (const kit::Gap& g : K.gaps) {
      for (const Poly& p : {plan::Strip(g.a - g.n * 1.7, g.a, g.w + .3), plan::Strip(g.b, g.b + g.n * 1.7, g.w + .3)}) Bins(p, [&](size_t b) { front[b].push_back(p); });
    }
    for (kit::Gap& g : K.gaps) {
      const int a = K.Open(g.a - g.n * .3), b = K.Open(g.b + g.n * .3);
      if (a < 0 || b < 0) continue;
      const bool wa = FloorOf(a) < 0, wb = FloorOf(b) < 0;
      plan::Shape& s = Shape(g.shape);
      const double room = std::min(Shape(a).height, Shape(b).height), most = std::min(room - .25, g.w > 2 ? 3.4 : 2.7), tall = r.Range(.2, 1);
      s.height = std::max(2.15, 2.15 + (most - 2.15) * tall);
      if (wa && wb) { L.floor[static_cast<size_t>(g.shape)] = kBed; continue; }
      if (wa == wb) continue;
      const P2 at = wa ? g.a : g.b, n = wa ? g.n * -1 : g.n;
      const int wet = wa ? a : b;
      const bool rails = r.Chance(.7);
      if (Steps(at, n, g.w, wet, rails)) { L.edges.push_back(EdgeAt(at, n, g.w, wet)); continue; }
      ++lost; // no room for steps: walled up again
      Solid(plan::Strip(g.a, g.b, g.w + .02), wet);
      g.w = 0;
    }
    CutOff();
  }
  /** Where the only doorway to a few halls had no room for its steps, nobody gets in: solid from now on. */
  void CutOff() {
    const size_t n = static_cast<size_t>(K.nx) * static_cast<size_t>(K.nz);
    std::vector<uint8_t> in(n, 0);
    std::vector<int> next{K.CellOf(P2{L.door.x, L.door.z} - P2{std::cos(L.door.turn), std::sin(L.door.turn)})};
    in[static_cast<size_t>(next[0])] = 1;
    std::map<int, std::vector<size_t>> by; // the cells before and behind steps, which may be narrower than a cell
    const auto Ends = [](const Flight& f) { return std::array<P2, 2>{f.at - f.n * .13, f.at + f.n * (f.count * f.run + .13)}; };
    for (size_t k = 0; k < L.flights.size(); ++k) for (P2 q : Ends(L.flights[k])) by[K.CellOf(q)].push_back(k);
    std::vector<uint8_t> used(L.flights.size(), 0);
    while (!next.empty()) {
      const int c = next.back(), s = K.OpenCell(c);
      next.pop_back();
      const auto at = by.find(c);
      if (at != by.end()) for (size_t k : at->second) {
        if (used[k]) continue;
        used[k] = 1;
        for (P2 q : Ends(L.flights[k])) { const int e = K.CellOf(q); if (K.OpenCell(e) >= 0 && !in[static_cast<size_t>(e)]) { in[static_cast<size_t>(e)] = 1; next.push_back(e); } }
      }
      for (int d : {-1, 1, -K.nx, K.nx}) {
        const int q = c + d;
        if (q < 0 || static_cast<size_t>(q) >= n || in[static_cast<size_t>(q)]) continue;
        const int t = K.OpenCell(q);
        if (t < 0 || std::abs(FloorOf(t) - FloorOf(s)) > .31) continue;
        in[static_cast<size_t>(q)] = 1;
        next.push_back(q);
      }
    }
    for (size_t k = 0; k < used.size(); ++k) if (used[k]) for (int s = 0; s < L.flights[k].count; ++s) K.Over(Shape(L.flights[k].shape - s).p, [&](int c) { in[static_cast<size_t>(c)] = 1; });
    std::vector<uint8_t> some(L.map.shapes.size(), 0), none(L.map.shapes.size(), 0);
    for (size_t c = 0; c < n; ++c) { const int s = K.OpenCell(static_cast<int>(c)); if (s >= 0) (in[c] ? some : none)[static_cast<size_t>(s)] = 1; }
    std::vector<std::pair<Poly, int>> fill;
    for (size_t k = 0; k < none.size(); ++k) {
      if (!none[k] || L.map.shapes[k].solid) continue;
      if (!some[k]) { L.map.shapes[k].solid = true; L.map.shapes[k].height = 0; continue; }
      for (const Poly& p : L.map.Showing(static_cast<int>(k))) {
        bool any = false, all = true;
        K.Over(p, [&](int c) { any = true; all = all && !in[static_cast<size_t>(c)]; });
        if (any && all) fill.push_back({p, static_cast<int>(k)});
      }
    }
    for (const auto& f : fill) Solid(f.first, f.second);
    for (kit::Gap& g : K.gaps) if (Shape(g.shape).solid) g.w = 0;
    const auto Gone = [&](int s) { return Shape(s).solid; };
    L.flights.erase(std::remove_if(L.flights.begin(), L.flights.end(), [&](const Flight& f) { return Gone(f.shape); }), L.flights.end());
    L.edges.erase(std::remove_if(L.edges.begin(), L.edges.end(), [&](const Edge& e) { return Gone(e.shape); }), L.edges.end());
  }
  static Edge EdgeAt(P2 at, P2 n, double w, int shape) { const P2 e = plan::Left(n); return {at + e * (w / 2), at - e * (w / 2), n, shape, 0}; }

  std::vector<uint8_t> plain; // by shape: all of it is still there
  void Plain() {
    plain.assign(L.map.shapes.size(), 0);
    for (const kit::Room& o : K.rooms) {
      double all = 0;
      for (const Poly& p : L.map.Showing(o.shape)) all += plan::Area(p);
      plain[static_cast<size_t>(o.shape)] = std::abs(all - plan::Area(Shape(o.shape).p)) < .05;
    }
  }
  bool IsPlain(int shape) const { return static_cast<size_t>(shape) < plain.size() && plain[static_cast<size_t>(shape)]; }

  // ---------------------------------------------------------------- what stands in the halls
  std::vector<Lot> basins;
  void Basins() {
    for (const kit::Room& o : K.rooms) {
      if (o.kind != Deck || !IsPlain(o.shape) || Shape(o.shape).solid) continue;
      const double w = o.lot.W(), d = o.lot.D(), round = plan::Length(Shape(o.shape).p[0] - o.lot.Mid());
      const bool disc = Shape(o.shape).p.size() > 4;
      const double rim = r.Range(1.5, 2.3);
      if (disc) {
        const double inner = round * .985 - rim;
        if (inner < 1.8) continue;
        const Poly p = plan::Regular(o.lot.Mid(), inner, static_cast<int>(Shape(o.shape).p.size()), std::atan2(Shape(o.shape).p[0].z - o.lot.Mid().z, Shape(o.shape).p[0].x - o.lot.Mid().x) + kPi / static_cast<double>(Shape(o.shape).p.size()));
        const int s = Lay(p, Basin, o.shape, kBed);
        for (size_t k = 0; k < p.size(); ++k) { const P2 a = p[k], b = p[(k + 1) % p.size()]; L.edges.push_back({a, b, plan::Left(plan::Unit(b - a)), s, std::tan(kPi / static_cast<double>(p.size()))}); }
        const size_t way = static_cast<size_t>(r.Int(static_cast<int>(p.size())));
        bool out = false;
        for (size_t t = 0; t < p.size() && !out; ++t) {
          const P2 a = p[(way + t) % p.size()], b = p[(way + t + 1) % p.size()];
          out = Steps((a + b) * .5, plan::Left(plan::Unit(b - a)), plan::Length(b - a) - .02, s, true);
        }
        if (!out) Dried(s, p.size());
        continue;
      }
      if (w - 2 * rim < 2.4 || d - 2 * rim < 2.4) continue;
      const Lot in = o.lot.Inset(rim);
      const Poly p = in.Shape();
      const int s = Lay(p, Basin, o.shape, kBed);
      for (size_t k = 0; k < p.size(); ++k) { const P2 a = p[k], b = p[(k + 1) % p.size()]; L.edges.push_back({a, b, plan::Left(plan::Unit(b - a)), s, 1}); }
      const int way = r.Int(4), both = r.Chance(.35) ? 2 : 1;
      bool out = false;
      for (int t = 0; t < 4 && (t < both || !out); ++t) { // the side across first, then the others
        const size_t k = static_cast<size_t>((way + 2 * t + t / 2) % 4);
        const P2 a = p[k], b = p[(k + 1) % 4], e = plan::Unit(b - a);
        const double l = plan::Length(b - a), wide = r.Chance(.4) ? l - .04 : std::min(l - .3, r.Range(1.3, 2.4)), off = (l - wide) * r.Range(-.4, .4);
        out = Steps((a + b) * .5 + e * off, plan::Left(e), wide, s, true) || out;
      }
      if (out) basins.push_back(in); else Dried(s, p.size());
    }
  }
  /** No room for steps on any side of a basin: nobody would get out again, so it is floor like the rest. */
  void Dried(int shape, size_t sides) {
    Shape(shape).kind = Deck;
    L.floor[static_cast<size_t>(shape)] = 0;
    L.edges.resize(L.edges.size() - sides);
  }
  void Islands() {
    for (const kit::Room& o : K.rooms) {
      const double w = o.lot.W(), d = o.lot.D();
      if ((o.kind != Flood && o.kind != Round && o.kind != Dark) || !IsPlain(o.shape) || Shape(o.shape).solid || std::min(w, d) < 8.5 || !r.Chance(.34)) continue;
      const double iw = r.Range(2.2, std::min(4.6, w - 6)), id = r.Range(2.0, std::min(3.6, d - 6));
      const double fu = r.Range(.25, .75), fv = r.Range(.25, .75);
      const Lot in = Lot::Round(o.lot.At(o.lot.u0 + w * fu, o.lot.v0 + d * fv), iw, id, o.lot.turn);
      if (!Even(in.Shape(-1.3), o.shape) || !Free(in.Shape(-.2))) continue;
      const Poly p = in.Shape();
      const size_t k = static_cast<size_t>(r.Int(4));
      const P2 a = p[k], b = p[(k + 1) % 4], out = plan::Left(plan::Unit(b - a)) * -1;
      const double wide = std::min(plan::Length(b - a) - .3, r.Range(1.2, 1.8));
      if (!Even(plan::Strip((a + b) * .5, (a + b) * .5 + out * 2.2, wide + .8), o.shape)) continue;
      Lay(p, Island, o.shape, 0);
      for (size_t j = 0; j < 4; ++j) { const P2 q = p[(j + 1) % 4], t = p[j]; L.edges.push_back({q, t, plan::Left(plan::Unit(t - q)), o.shape, -1}); }
      Steps((a + b) * .5, out, wide, o.shape, r.Chance(.8));
    }
  }
  void Columns() {
    for (const kit::Room& o : K.rooms) {
      const double w = o.lot.W(), d = o.lot.D(), least = std::min(w, d);
      if (o.kind == Source || least < 6.4 || !r.Chance(o.kind == Odd ? 1 : .74)) continue;
      const bool odd = o.kind == Odd, square = r.Chance(.32);
      const double su = odd ? 1.95 : r.Range(2.6, 4.8), sv = odd ? 1.95 : r.Range(2.6, 4.8), rad = odd ? .24 : r.Range(.26, .52);
      const double u0 = r.Range(1.3, 1.3 + su * .7), v0 = r.Range(1.3, 1.3 + sv * .7);
      const int sides = square ? 4 : 12;
      for (double u = o.lot.u0 - (Shape(o.shape).p.size() > 4 ? 2.4 : 0) + u0; u < o.lot.u1 + 2; u += su) for (double v = o.lot.v0 - (Shape(o.shape).p.size() > 4 ? 2.4 : 0) + v0; v < o.lot.v1 + 2; v += sv) {
        if (r.Chance(odd ? .02 : .08)) continue;
        const P2 at = o.lot.At(u, v);
        const int s = K.Open(at);
        if (s < 0 || (s != o.shape && Shape(s).kind != Basin)) continue;
        if (!Even(plan::Regular(at, rad + (odd ? .55 : 1.22), 8, 0), s) || !Free(plan::Regular(at, rad, 8, 0))) continue;
        Column c;
        c.at = at;
        c.r = rad;
        c.sides = sides;
        c.turn = o.lot.turn;
        c.shape = s;
        L.columns.push_back(c);
      }
    }
    for (size_t k = 0; k < L.columns.size(); ++k) { // all at once: one does not keep the next away
      const Column& c = L.columns[k];
      Solid(plan::Regular(c.at, c.r, c.sides, c.turn), c.shape);
      L.columnOf.resize(L.map.shapes.size(), -1);
      L.columnOf.back() = static_cast<int>(k);
    }
  }
  /** Pieces of wall that part nothing from nothing. */
  void Stubs() {
    for (const kit::Room& o : K.rooms) {
      const double w = o.lot.W(), d = o.lot.D(), least = std::min(w, d);
      if (o.kind == Source || o.kind == Deck || least < 7 || !r.Chance(.42)) continue;
      for (int k = 1 + r.Int(3); k > 0; --k) {
        const double fu = r.Range(.15, .85), fv = r.Range(.15, .85), l = r.Range(1.8, std::max(2.0, least * .5));
        const double deep = r.Chance(.2) ? l * .7 : .42, way = r.Chance(.5) ? 0 : kPi / 2;
        const Lot q = Lot::Round(o.lot.At(o.lot.u0 + w * fu, o.lot.v0 + d * fv), l, deep, o.lot.turn + way);
        if (Even(q.Shape(-1.25), o.shape) && Free(q.Shape())) Solid(q.Shape(), o.shape);
      }
    }
  }

  // ---------------------------------------------------------------- what carries the dry floors
  /** An outline in upright boxes: whole where its ends are square, else in slices that reach no more than a hand past it. */
  static void Boxes(const Poly& p, double turn, std::vector<Slab>& out) {
    const P2 e{std::cos(turn), std::sin(turn)}, f = plan::Left(e);
    std::vector<P2> q;
    for (P2 c : p) q.push_back({plan::Dot(c, e), plan::Dot(c, f)});
    std::vector<double> us;
    for (P2 c : q) us.push_back(c.x);
    std::sort(us.begin(), us.end());
    const auto Across = [&](double u, double& lo, double& hi) {
      lo = 1e9; hi = -1e9;
      for (size_t k = 0; k < q.size(); ++k) {
        const P2 a = q[k], b = q[(k + 1) % q.size()];
        if (std::min(a.x, b.x) > u + 1e-9 || std::max(a.x, b.x) < u - 1e-9) continue;
        const double v = std::abs(b.x - a.x) < 1e-9 ? a.z : a.z + (b.z - a.z) * std::clamp((u - a.x) / (b.x - a.x), 0.0, 1.0);
        lo = std::min(lo, v);
        hi = std::max(hi, v);
      }
    };
    for (size_t k = 0; k + 1 < us.size(); ++k) {
      const double u0 = us[k], u1 = us[k + 1];
      if (u1 - u0 < 1e-3) continue;
      double a0, a1, b0, b1;
      Across(u0 + 1e-6, a0, a1);
      Across(u1 - 1e-6, b0, b1);
      const double most = std::max(std::abs(a0 - b0), std::abs(a1 - b1));
      const int n = most < 1e-3 ? 1 : static_cast<int>(std::ceil(most / .14));
      for (int j = 0; j < n; ++j) {
        const double t0 = static_cast<double>(j) / n, t1 = static_cast<double>(j + 1) / n;
        const double lo = std::min(a0 + (b0 - a0) * t0, a0 + (b0 - a0) * t1), hi = std::max(a1 + (b1 - a1) * t0, a1 + (b1 - a1) * t1), u = u0 + (u1 - u0) * (t0 + t1) / 2;
        if (hi - lo < 1e-3) continue;
        out.push_back({e * u + f * ((lo + hi) / 2), turn, (u1 - u0) / n / 2, (hi - lo) / 2, 0, 0});
      }
    }
  }
  void Slabs() {
    std::vector<int> near;
    for (size_t s = 0; s < L.map.shapes.size(); ++s) {
      const plan::Shape& o = L.map.shapes[s];
      if (o.solid || (L.floor[s] <= kBed && o.kind != WayOut)) continue;
      // what is lower and laid over it later is cut out; what is solid stands on it
      std::vector<Poly> left{o.p};
      double x0 = 1e9, z0 = 1e9, x1 = -1e9, z1 = -1e9;
      for (P2 q : o.p) { x0 = std::min(x0, q.x); z0 = std::min(z0, q.z); x1 = std::max(x1, q.x); z1 = std::max(z1, q.z); }
      L.map.Near(x0, z0, x1, z1, near);
      for (int t : near) {
        if (t <= static_cast<int>(s) || L.map.shapes[static_cast<size_t>(t)].solid || L.floor[static_cast<size_t>(t)] >= L.floor[s] - 1e-9) continue;
        std::vector<Poly> next;
        for (const Poly& p : left) {
          if (!plan::Meet(p, L.map.shapes[static_cast<size_t>(t)].p)) { next.push_back(p); continue; }
          for (Poly& c : plan::Without(p, L.map.shapes[static_cast<size_t>(t)].p)) next.push_back(std::move(c));
        }
        left = std::move(next);
      }
      for (const Poly& p : left) {
        std::vector<Slab> best, a;
        for (size_t k = 0; k < p.size() && best.size() != 1; ++k) { // along each of its sides: whatever takes the fewest
          const P2 e = p[(k + 1) % p.size()] - p[k];
          if (plan::Length(e) < .02) continue;
          a.clear();
          Boxes(p, std::atan2(e.z, e.x), a);
          if (!a.empty() && (best.empty() || a.size() < best.size())) best.swap(a);
        }
        for (Slab c : best) { c.top = L.floor[s]; c.shape = static_cast<int>(s); L.slabs.push_back(c); }
      }
    }
  }

  // ---------------------------------------------------------------- how the water moves
  static double Along(const Arc& a, P2 from, P2 to, double* way = nullptr) {
    const auto Angle = [&](P2 q) { const P2 d = q - a.at; return std::atan2(d.z, d.x); };
    double by;
    if (a.a1 - a.a0 > 2 * kPi - .01) by = std::remainder(Angle(to) - Angle(from), 2 * kPi);
    else {
      const auto Into = [&](double x) { const double m = (a.a0 + a.a1) / 2; return std::remainder(x - m, 2 * kPi); };
      by = Into(Angle(to)) - Into(Angle(from));
    }
    if (way) *way = by < 0 ? -1 : 1;
    return std::abs(by) * a.r;
  }
  bool Move() {
    const size_t n = L.map.shapes.size();
    L.waterOf.assign(n, -1);
    std::vector<int> bodyOf(n, -1);
    arcOf.resize(n, -1);
    { // by shape first: Body() looks through a list
      std::vector<int> arc(L.arcs.size(), -1);
      for (size_t s = 0; s < n; ++s) {
        const plan::Shape& o = L.map.shapes[s];
        if (o.solid || L.floor[s] >= kWater || o.kind == Doorway || o.kind == Step || o.kind == WayOut) continue;
        const int a = arcOf[s];
        if (a >= 0 && arc[static_cast<size_t>(a)] >= 0) { bodyOf[s] = arc[static_cast<size_t>(a)]; continue; }
        bodyOf[s] = static_cast<int>(L.waters.size());
        L.waters.push_back({});
        L.waters.back().arc = a;
        if (a >= 0) arc[static_cast<size_t>(a)] = bodyOf[s];
      }
    }
    struct Port { P2 at; int other; double w; P2 across; double through; }; // seen from a body: the mouth of a doorway, and what is behind it
    std::vector<std::vector<Port>> ports(L.waters.size());
    const auto BodyAt = [&](P2 q) { const int s = K.Open(q); return s < 0 ? -1 : bodyOf[static_cast<size_t>(s)]; };
    for (const kit::Gap& g : K.gaps) {
      if (g.w <= 0 || L.floor[static_cast<size_t>(g.shape)] >= kWater) continue;
      const int a = BodyAt(g.a - g.n * .3), b = BodyAt(g.b + g.n * .3);
      if (a < 0 || b < 0 || a == b) continue;
      const P2 e = plan::Left(g.n);
      const double l = plan::Length(g.b - g.a);
      ports[static_cast<size_t>(a)].push_back({g.a - g.n * .06, b, g.w, e, l});
      ports[static_cast<size_t>(b)].push_back({g.b + g.n * .06, a, g.w, e, l});
    }
    std::vector<std::vector<P2>> corners(L.waters.size());
    for (const auto& k : knees) if (const int b = bodyOf[static_cast<size_t>(k.first)]; b >= 0) corners[static_cast<size_t>(b)] = k.second;
    struct Event { double gone; int body; Spring s; };
    const auto Later = [](const Event& a, const Event& b) { return a.gone > b.gone || (a.gone == b.gone && a.body > b.body); };
    std::priority_queue<Event, std::vector<Event>, decltype(Later)> todo(Later);
    const int first = bodyOf[static_cast<size_t>(source)];
    if (first < 0) return false;
    Spring s0;
    s0.at = K.rooms.back().lot.Mid();
    for (const kit::Room& o : K.rooms) if (o.shape == source) s0.at = o.lot.Mid();
    s0.wide = 0;
    todo.push({0, first, s0});
    while (!todo.empty()) {
      const Event e = todo.top();
      todo.pop();
      Water& w = L.waters[static_cast<size_t>(e.body)];
      if (w.arc >= 0 ? !w.springs.empty() : w.springs.size() > 7) continue;
      bool there = false;
      for (const Spring& o : w.springs) there = there || L.map.Sees(o.at, e.s.at);
      if (there) continue;
      if (w.springs.empty()) w.strength = .52 + .48 * std::exp(-e.gone / 110);
      w.springs.push_back(e.s);
      for (const Port& p : ports[static_cast<size_t>(e.body)]) {
        if (plan::Length(p.at - e.s.at) < .05) continue;
        double far;
        if (w.arc >= 0) far = Along(L.arcs[static_cast<size_t>(w.arc)], e.s.at, p.at);
        else {
          if (!L.map.Sees(e.s.at, p.at) && !L.map.Sees(e.s.at, p.at + p.across * (p.w * .3)) && !L.map.Sees(e.s.at, p.at - p.across * (p.w * .3))) continue;
          far = plan::Length(p.at - e.s.at);
        }
        Event o;
        o.gone = e.gone + far + p.through + .12;
        o.body = p.other;
        // the mouth on the other side
        for (const Port& q : ports[static_cast<size_t>(p.other)]) if (q.other == e.body && std::abs(plan::Length(q.at - p.at) - p.through - .12) < .01) { o.s = {q.at, o.gone, q.w, q.across}; todo.push(o); break; }
      }
      for (P2 c : corners[static_cast<size_t>(e.body)]) {
        const double far = plan::Length(c - e.s.at);
        if (far < .05 || !L.map.Sees(e.s.at, c)) continue;
        Event o;
        o.gone = e.gone + far;
        o.body = e.body;
        o.s = {c, o.gone, 1.2, plan::Unit(c - e.s.at)};
        // it is seen from here, so it only counts for what lies round the corner
        bool had = false;
        for (const Spring& q : w.springs) had = had || plan::Length(q.at - c) < .05;
        if (!had && w.springs.size() < 7) turnsAt.push_back(o.s);
      }
      while (!turnsAt.empty()) { // round the corners at once, nearest first
        size_t best = 0;
        for (size_t k = 1; k < turnsAt.size(); ++k) if (turnsAt[k].start < turnsAt[best].start) best = k;
        const Spring s = turnsAt[best];
        turnsAt.erase(turnsAt.begin() + static_cast<std::ptrdiff_t>(best));
        bool had = false;
        for (const Spring& q : w.springs) had = had || plan::Length(q.at - s.at) < .05;
        if (had) continue;
        w.springs.push_back(s);
        for (const Port& p : ports[static_cast<size_t>(e.body)]) {
          bool seen = !L.map.Sees(s.at, p.at);
          for (const Spring& q : w.springs) seen = seen || (plan::Length(q.at - s.at) > .05 && L.map.Sees(q.at, p.at));
          if (seen) continue;
          Event o;
          o.gone = s.start + plan::Length(p.at - s.at) + p.through + .12;
          o.body = p.other;
          for (const Port& q : ports[static_cast<size_t>(p.other)]) if (q.other == e.body && std::abs(plan::Length(q.at - p.at) - p.through - .12) < .01) { o.s = {q.at, o.gone, q.w, q.across}; todo.push(o); break; }
        }
        for (P2 c : corners[static_cast<size_t>(e.body)]) {
          bool known = !L.map.Sees(s.at, c);
          for (const Spring& q : w.springs) known = known || plan::Length(q.at - c) < .05;
          for (const Spring& q : turnsAt) known = known || plan::Length(q.at - c) < .05;
          if (!known) turnsAt.push_back({c, s.start + plan::Length(c - s.at), 1.2, plan::Unit(c - s.at)});
        }
      }
    }
    for (size_t s = 0; s < n; ++s) L.waterOf[s] = bodyOf[s];
    // doorways and steps under water: as in what they belong to
    for (const kit::Gap& g : K.gaps) if (g.w > 0 && L.floor[static_cast<size_t>(g.shape)] < kWater) {
      const int a = BodyAt(g.a - g.n * .3), b = BodyAt(g.b + g.n * .3);
      const auto Start = [&](int k) { return k < 0 || L.waters[static_cast<size_t>(k)].springs.empty() ? 1e9 : L.waters[static_cast<size_t>(k)].springs[0].start; };
      L.waterOf[static_cast<size_t>(g.shape)] = Start(a) < Start(b) ? a : b >= 0 ? b : a;
    }
    for (size_t s = 0; s < n; ++s) if (L.map.shapes[s].kind == WayOut) L.waterOf[s] = first;
    return true;
  }
  std::vector<Spring> turnsAt;
  /** The water under the steps of a flight is that before them. */
  void UnderSteps() {
    for (const Flight& f : L.flights) {
      const int s = L.map.FloorAt(f.at + f.n * (f.count * f.run + .06));
      if (s < 0) continue;
      for (int k = 0; k < f.count; ++k) L.waterOf[static_cast<size_t>(f.shape - k)] = L.waterOf[static_cast<size_t>(s)];
    }
  }
  /** In some halls they come back off the wall across from where they enter. */
  void Echoes() {
    for (const kit::Room& o : K.rooms) {
      const int b = L.waterOf[static_cast<size_t>(o.shape)];
      if (b < 0 || o.kind == Source || Shape(o.shape).p.size() > 4 || std::min(o.lot.W(), o.lot.D()) < 5 || !r.Chance(.42)) continue;
      Water& w = L.waters[static_cast<size_t>(b)];
      if (w.springs.size() != 1) continue;
      double most = 0;
      for (int k : F.Walls(o.shape)) {
        const plan::Side& s = L.map.sides[static_cast<size_t>(k)];
        const double l = plan::Length(s.b - s.a);
        const P2 m = (s.a + s.b) * .5, d = w.springs[0].at - m;
        const double away = plan::Dot(d, s.n);
        if (l < 2.4 || away < 4 || away < .75 * plan::Length(d) || l < most) continue;
        most = l;
        w.back = true;
        w.wall = m;
        w.n = s.n;
      }
    }
  }

  // ---------------------------------------------------------------- light
  void Windows() {
    const school::V3 sun = Day().to;
    const P2 falls = plan::Unit(P2{-sun.x, -sun.z});
    L.windowOf.assign(L.map.shapes.size(), -1);
    for (const kit::Room& o : K.rooms) {
      if (o.kind == Dark || o.kind == Source || o.kind == Odd || Shape(o.shape).p.size() > 4 || F.Walls(o.shape).empty() || !r.Chance(.78)) continue;
      Window w;
      double most = 0;
      for (int k : F.Walls(o.shape)) {
        const plan::Side& s = L.map.sides[static_cast<size_t>(k)];
        const double l = plan::Length(s.b - s.a) - .5;
        if (l < school::kPitch || plan::Dot(s.n, falls) < .5 || l * plan::Dot(s.n, falls) < most) continue;
        most = l * plan::Dot(s.n, falls);
        w.at = (s.a + s.b) * .5;
        w.n = s.n;
        w.count = std::min(7, static_cast<int>(l / school::kPitch));
      }
      if (most <= 0 || !F.Flush(w.at, w.n, w.count * school::kPitch / 2)) continue;
      const double high = Shape(o.shape).height;
      for (int k = 0; k < 5; ++k) if (std::abs(high - kHigh[k]) < .01) w.head = kHead[k];
      w.shape = o.shape;
      w.sun = IsPlain(o.shape);
      if (plan::Lamp* l = F.AddLamp(w.at + w.n * .22, (school::kSill + w.head) / 2 + .1, std::atan2(w.n.z, w.n.x), .30 + .30 * w.count * (w.head - school::kSill) / 1.8, 0)) {
        l->side = true;
        l->warm = true;
        l->zone = 2;
        w.lamp = static_cast<int>(L.map.lamps.size()) - 1;
        L.windowOf[static_cast<size_t>(o.shape)] = static_cast<int>(L.windows.size());
        L.windows.push_back(w);
      }
    }
  }
  void Lamps() {
    Windows();
    const auto Bulb = [&](P2 q, double power) { if (!F.LampNear(q, 5) && L.map.Clear(q, 1) > .35) if (plan::Lamp* l = F.AddLamp(q, L.map.HeightAt(q) - .07, 0, power)) l->zone = 1; };
    for (const kit::Room& o : K.rooms) {
      if (o.shape == source) { Bulb(o.lot.Mid() + P2{.01, .01}, .55); continue; }
      if (F.Walls(o.shape).empty() || L.windowOf[static_cast<size_t>(o.shape)] >= 0 || o.kind == Dark || !r.Chance(.52)) continue;
      const double power = r.Range(.30, .55);
      P2 at;
      if (F.MiddleOf(o, &at)) Bulb(at, power);
    }
    for (const Arc& a : L.arcs) {
      const double l = a.r * (a.a1 - a.a0);
      const int n = std::max(1, static_cast<int>(l / 11));
      for (int k = 0; k < n; ++k) {
        const double at = a.a0 + (a.a1 - a.a0) * (k + .5) / n;
        const P2 q = a.at + P2{std::cos(at), std::sin(at)} * a.r;
        const int s = L.map.FloorAt(q);
        const double power = r.Range(.26, .42);
        if (r.Chance(.66) && s >= 0 && Shape(s).kind == Ring) Bulb(q, power);
      }
    }
    for (const kit::Way& w : K.ways) {
      const double l = plan::Length(w.b - w.a);
      const int n = std::max(1, static_cast<int>(l / 9));
      for (int k = 0; k < n; ++k) {
        const P2 q = w.a + (w.b - w.a) * ((k + .5) / n);
        const int s = L.map.FloorAt(q);
        const double power = r.Range(.24, .40);
        if (r.Chance(.7) && s >= 0 && (Shape(s).kind == Walk || Shape(s).kind == Ring)) Bulb(q, power);
      }
    }
  }

  // ---------------------------------------------------------------- things
  bool Put(Thing kind, P2 at, double turn, double w, double d, double h, int shape) { return F.Put(static_cast<int>(kind), at, turn, w, d, h, shape); }
  bool Against(Thing kind, double w, double d, double h, int shape, bool corner = false) { return F.Against(static_cast<int>(kind), w, d, h, shape, nullptr, nullptr, corner); }
  void Furnish() {
    for (const Flight& f : L.flights) F.Hold(plan::Strip(f.at - f.n * .9, f.at + f.n * (f.count * f.run + .7), f.w + .2));
    F.Hold(plan::Oblong({L.start.x, L.start.z}, 1.6, 1.6, 0));
    for (const Window& w : L.windows) { const P2 e = plan::Left(w.n) * (w.count * school::kPitch / 2); F.Hold(plan::Strip(w.at - e + w.n * .3, w.at + e + w.n * .3, .58)); } // nothing in front of a window
    for (const kit::Room& o : K.rooms) {
      if (F.Walls(o.shape).empty() || o.shape == source) continue;
      const Lot& l = o.lot;
      const double w = l.W(), d = l.D(), least = std::min(w, d);
      if (o.kind == Dry || o.kind == Deck) {
        bool rim = false; // about a basin there is no room for a row of loungers
        for (const Lot& b : basins) rim = rim || plan::Length(b.Mid() - l.Mid()) < .1;
        if (o.kind == Deck && least > 9 && r.Chance(.6)) for (const Lot& b : basins) if (plan::Length(b.Mid() - l.Mid()) < .1) { // to dive from; whoever walks past them needs the way behind
          for (double u = b.u0 + 1; u < b.u1 - .8; u += 1.9) { const int s = L.map.FloorAt(b.At(u, b.v0 - .45)); if (s == o.shape) Put(Thing::Block, b.At(u, b.v0 - .45), l.turn, .52, .55, .62, o.shape); }
          F.Hold(plan::Strip(b.At(b.u0 - 1, b.v0 - 1.2), b.At(b.u1 + 1, b.v0 - 1.2), .85));
        }
        const int what = r.Int(least < 4.5 || rim ? 4 : 7);
        const bool bare = r.Chance(.16); // nothing was ever put here
        if (what == 0) for (int k = 0; k < 4 + static_cast<int>(w * d / 24); ++k) Against(Thing::Locker, .9, .5, 1.9, o.shape, k > 0);
        else if (what == 1) for (int k = 0; k < 4 + static_cast<int>(w * d / 30); ++k) Against(Thing::Shower, .9, .8, 2.3, o.shape);
        else if (what == 2) { for (int k = 0; k < 3; ++k) Against(Thing::Bench, r.Chance(.5) ? 1.8 : 2.6, .5, .45, o.shape); Against(Thing::Bin, .42, .42, .8, o.shape, true); }
        else if (what == 3) for (int k = 0; k < 4; ++k) { const double sw = r.Range(.5, .8), sh = r.Range(.3, 1.1); Against(Thing::Stack, sw, .42, sh, o.shape); }
        else if (what == 4) { // loungers in a row, all turned to the wall
          const double v = l.v0 + r.Range(.2, .8) * d;
          for (double u = l.u0 + 1.2; u < l.u1 - 1; u += 1.15) if (r.Chance(.85)) Put(Thing::Lounger, l.At(u, v), l.turn, .66, 1.9, .5, o.shape);
        } else for (int k = 0; k < 6; ++k) { const double x = r.Range(.1, .9), z = r.Range(.1, .9), a = r.Range(0, 6.2); Put(Thing::Chair, l.At(l.u0 + w * x, l.v0 + d * z), a, .55, .55, .8, o.shape); }
        if (!bare) { // and what goes with any of it, along the walls
          if (what != 0 && what != 1 && least > 5 && r.Chance(.5)) Against(Thing::Perch, .82, 1.0, 1.95, o.shape);
          for (int k = 1 + static_cast<int>(w * d / 26); k > 0; --k) {
            const int also = r.Int(9);
            if (also < 2) Against(Thing::Palm, .5, .5, 1.7, o.shape, true);
            else if (also < 4) Against(Thing::Bench, r.Chance(.6) ? 1.8 : 1.2, .5, .45, o.shape);
            else if (also == 4) Against(Thing::Shelf, 1.0, .36, 1.8, o.shape);
            else if (also == 5) Against(Thing::Basket, .62, .62, .72, o.shape, true);
            else if (also == 6) Against(Thing::Chair, .55, .55, .8, o.shape);
            else if (also == 7) { const double sh = r.Range(.2, .8); Against(Thing::Stack, .6, .42, sh, o.shape); }
            else Against(Thing::Bin, .42, .42, .8, o.shape, true);
          }
        }
        if (r.Chance(.22)) Against(Thing::Clock, .9, .16, 2.4, o.shape);
      } else {
        if (least > 4 && r.Chance(.40)) Against(Thing::Ladder, .52, .22, 2.2, o.shape);
        if (o.kind == Odd && r.Chance(.5)) for (int k = 0; k < 9; ++k) { const double x = r.Range(.08, .92), z = r.Range(.08, .92); Put(Thing::Chair, l.At(l.u0 + w * x, l.v0 + d * z), l.turn, .55, .55, .8, o.shape); } // in the water, all the same way
      }
    }
    for (size_t s = 0; s < L.map.shapes.size(); ++s) if (L.map.shapes[s].kind == Island && !L.map.shapes[s].solid) {
      const Poly& p = L.map.shapes[s].p;
      const P2 e = plan::Unit(p[1] - p[0]);
      const double turn = std::atan2(e.z, e.x) + (r.Chance(.5) ? 0 : kPi / 2);
      if (!Put(Thing::Lounger, (p[0] + p[2]) * .5, turn, .66, 1.9, .5, static_cast<int>(s))) Put(Thing::Chair, (p[0] + p[2]) * .5, turn, .55, .55, .8, static_cast<int>(s));
    }
  }
  /** What drifts about, and what is stretched across: in nobody's way. */
  void Afloat() {
    for (const kit::Room& o : K.rooms) {
      if (o.kind != Flood && o.kind != Round && o.kind != Deck) continue;
      const Lot& l = o.lot;
      const int n = r.Chance(.42) ? 1 + r.Int(3) : 0;
      for (int k = 0; k < n; ++k) {
        const double x = r.Range(.1, .9), z = r.Range(.1, .9), a = r.Range(0, 6);
        const bool ring = r.Chance(.35);
        const P2 at = l.At(l.u0 + l.W() * x, l.v0 + l.D() * z);
        const int s = L.map.FloorAt(at);
        if (s < 0 || FloorOf(s) != kBed || L.map.Clear(at, 1) < .6) continue;
        if (ring) F.Put(static_cast<int>(Thing::Tube), at, a, .9, .9, .22, s, true);
        else F.Put(static_cast<int>(Thing::Board), at, a, .46, .30, .05, s, true);
      }
    }
    for (const Lot& b : basins) if (std::min(b.W(), b.D()) > 4 && r.Chance(.55)) {
      const bool along = b.W() > b.D();
      const double across = along ? b.D() : b.W(), len = (along ? b.W() : b.D()) - .1;
      const int n = std::max(1, static_cast<int>(across / 2.4));
      for (int k = 1; k < n; ++k) {
        const double t = across * k / n;
        const P2 at = along ? b.At((b.u0 + b.u1) / 2, b.v0 + t) : b.At(b.u0 + t, (b.v0 + b.v1) / 2);
        const int s = L.map.FloorAt(at);
        if (s < 0 || Shape(s).kind != Basin) continue;
        plan::Prop p;
        p.kind = static_cast<int>(Thing::Rope);
        p.x = at.x;
        p.z = at.z;
        p.turn = b.turn + (along ? 0 : kPi / 2);
        p.w = len;
        p.d = .1;
        p.h = .1;
        p.look = Hash(L.seed, static_cast<uint32_t>(L.map.props.size()), 90);
        p.shape = s;
        bool clear = true; // of steps and columns
        const P2 e{std::cos(p.turn), std::sin(p.turn)};
        for (double u = -len / 2; u <= len / 2; u += .2) clear = clear && L.map.FloorAt(at + e * u) == s;
        if (clear) L.map.props.push_back(p);
      }
    }
  }

  bool Start() {
    const std::vector<uint8_t> can = K.Passable();
    const P2 in{std::cos(L.door.turn), std::sin(L.door.turn)}, before = P2{L.door.x, L.door.z} - in * .8;
    const std::vector<float> gone = K.Walk(before, can, 520);
    double best = 0;
    for (const kit::Room& o : K.rooms) {
      const int b = L.waterOf[static_cast<size_t>(o.shape)];
      if (o.kind != Flood || b < 0 || L.windowOf[static_cast<size_t>(o.shape)] < 0 || std::min(o.lot.W(), o.lot.D()) < 7) continue;
      const Water& w = L.waters[static_cast<size_t>(b)];
      if (w.springs.empty() || w.back || w.springs[0].start < 230 || w.springs[0].start > 400) continue;
      int columns = 0;
      for (const Column& c : L.columns) columns += c.shape == o.shape;
      // from the side the light comes from, so that both it and the way the ripples run are in view
      for (int t = 0; t < 30; ++t) {
        const double u = r.Range(.1, .9), v = r.Range(.1, .9);
        const P2 q = o.lot.At(o.lot.u0 + o.lot.W() * u, o.lot.v0 + o.lot.D() * v);
        const int c = K.NearCell(q, can);
        if (L.map.FloorAt(q) != o.shape || L.map.Clear(q, 2) < .8 || c < 0 || gone[static_cast<size_t>(c)] < 200 || gone[static_cast<size_t>(c)] > 400) continue;
        const P2 to = w.springs[0].at - q;
        const double far = plan::Length(to), score = std::min(far, 11.0) + 1.2 * std::min(columns, 6) + (L.map.Sees(q, w.springs[0].at) && At(L, b, q, -1).first.high > .22 ? 40 : 0);
        if (score < best) continue;
        best = score;
        L.start = {q.x, q.z, plan::YawOf(plan::Unit(to))};
        L.walk = gone[static_cast<size_t>(c)];
      }
    }
    return best > 0;
  }

  void Sort() {
    for (const kit::Gap& g : F.Doorways()) {
      if (g.w <= 0) continue;
      Opening o;
      o.a = g.a;
      o.b = g.b;
      o.n = g.n;
      o.w = g.w;
      o.h = Shape(g.shape).height;
      o.floor = FloorOf(g.shape);
      const int a = K.Open(g.a - g.n * .3), b = K.Open(g.b + g.n * .3);
      o.from = a >= 0 ? Shape(a).kind : Flood;
      o.to = b >= 0 ? Shape(b).kind : Flood;
      const uint32_t h = Hash(L.seed, static_cast<uint32_t>(g.shape), 73);
      const bool plainWay = o.from == Walk || o.to == Walk || o.from == Folded || o.to == Folded;
      o.rise = !plainWay && h % 100 < 58 ? std::min(o.w / 2, o.h - 1.75) : 0;
      L.openings.push_back(o);
    }
    L.dressing.assign(L.map.chunks.size(), {});
    const auto Of = [&](int shape) -> Dressing& { return L.dressing[static_cast<size_t>(L.map.ChunkOf(shape))]; };
    for (size_t k = 0; k < L.openings.size(); ++k) { const int s = L.map.FloorAt((L.openings[k].a + L.openings[k].b) * .5); if (s >= 0) Of(s).openings.push_back(static_cast<int>(k)); }
    for (size_t k = 0; k < L.windows.size(); ++k) Of(L.windows[k].shape).windows.push_back(static_cast<int>(k));
    for (size_t k = 0; k < L.columns.size(); ++k) Of(L.columns[k].shape).columns.push_back(static_cast<int>(k));
    for (size_t k = 0; k < L.flights.size(); ++k) Of(L.flights[k].shape).flights.push_back(static_cast<int>(k));
    for (size_t k = 0; k < L.edges.size(); ++k) Of(L.edges[k].shape).edges.push_back(static_cast<int>(k));
    for (size_t k = 0; k < L.slabs.size(); ++k) Of(L.slabs[k].shape).slabs.push_back(static_cast<int>(k));
    for (const kit::Room& o : K.rooms) L.rooms += L.map.FloorAt(o.lot.Mid()) >= 0 && !F.Walls(o.shape).empty();
    int wet = 0, all = 0;
    for (int c = 0; c < static_cast<int>(K.top.size()); c += 7) if (const int s = K.OpenCell(c); s >= 0) { ++all; wet += FloorOf(s) < kWater; }
    L.wet = all ? static_cast<double>(wet) / all : 0;
  }
};

} // namespace

static bool Try(Level& level, uint32_t seed, int attempt) {
  level = Level{};
  level.seed = seed;
  level.map.w = kSideX;
  level.map.d = kSideZ;
  Builder b(level, attempt);
  b.Districts();
  b.Tangle(46, 18, 46, false);
  b.RoundWays(26);
  b.Tangle(16, 9, 19, true);
  b.TheSource();
  const P2 middle = level.arcs.back().at;
  b.K.kept.push_back(plan::Regular(middle, 4, 8, 0));
  b.K.Folds(14, Walk, Folded, kWalkHigh, [&](const Poly& p) { return !plan::Meet(p, plan::Regular(middle, kHall + 6, 12, 0)); });
  b.K.Join(Doorway, 2.3, [&](const kit::Space& x, const kit::Space& y, const Kit&) { return b.RuleOf(x, y); });
  b.Plain();
  b.Levels();
  { // the steps down
    const P2 in{std::cos(level.door.turn), std::sin(level.door.turn)}, at{level.door.x, level.door.z};
    for (int k = 0; k < kDown; ++k) b.Lay(plan::Strip(at + in * (k * kDownRun), at + in * ((k + 1) * kDownRun), kDownWide), WayOut, b.source, kBed - kRise * (k + 1));
  }
  b.Basins();
  b.Islands();
  level.map.Finish();
  if (!b.Move()) return false;
  b.Columns();
  b.Stubs();
  level.map.Finish();
  level.waterOf.resize(level.map.shapes.size(), -1);
  level.columnOf.resize(level.map.shapes.size(), -1);
  b.UnderSteps();
  b.Slabs();
  b.F.Begin();
  b.Echoes();
  b.Lamps();
  if (!b.Start()) return false;
  b.Furnish();
  const P2 in{std::cos(level.door.turn), std::sin(level.door.turn)};
  if (!b.F.ClearWays({{level.start.x, level.start.z}, P2{level.door.x, level.door.z} - in * .8}, 2, -1)) return false;
  b.Afloat();
  level.map.Group();
  b.Sort();
  return true;
}
/** Now and then the ripples are shut in by dry halls round their source, or no hall is as far from it as the walk should be: then anew. */
bool Build(Level& level, uint32_t seed) {
  for (int k = 0; k < 5; ++k) if (Try(level, seed, k)) return true;
  return false;
}

uint32_t Print(const Level& level) {
  uint32_t h = Hash(level.seed, static_cast<uint32_t>(level.map.lamps.size()), static_cast<uint32_t>(level.openings.size()));
  for (const plan::Lamp& l : level.map.lamps) h = Hash(h, static_cast<uint32_t>(std::lround(l.x * 20)), static_cast<uint32_t>(std::lround(l.z * 20)));
  for (const Water& w : level.waters) h = Hash(h, static_cast<uint32_t>(w.springs.size()), w.springs.empty() ? 0u : static_cast<uint32_t>(std::lround(w.springs[0].start * 10)));
  return h;
}

Ripples At(const Level& level, int water, P2 q, int from) {
  Ripples out;
  if (water < 0) return out;
  const Water& w = level.waters[static_cast<size_t>(water)];
  if (w.springs.empty()) return out;
  const auto Falls = [](double d) { return .42 + .58 * std::exp(-d / 8); };
  if (w.arc >= 0) {
    const Arc& a = level.arcs[static_cast<size_t>(w.arc)];
    double way = 1;
    const double far = Builder::Along(a, w.springs[0].at, q, &way);
    const P2 e = plan::Unit(q - a.at);
    out.first = {plan::Left(e) * way, w.springs[0].start + far, w.strength * .8 * std::min(1.0, far / .8)};
    return out;
  }
  const plan::Plan& m = level.map;
  for (int k = from >= 0 ? from : 0, n = static_cast<int>(w.springs.size()); k < n; ++k) {
    const Spring& s = w.springs[static_cast<size_t>(k)];
    const P2 d = q - s.at;
    const double far = plan::Length(d);
    double seen = 0;
    for (double t : {-.36, -.18, 0.0, .18, .36}) {
      const P2 to = s.at + s.across * (t * s.wide) - q;
      const double l = plan::Length(to);
      seen += l < .05 || m.Ray(q, to * (1 / l), l) > l - .04 ? .2 : 0;
    }
    if (seen > 0 || k == from || k == 0) { out.first = {far > 1e-6 ? d * (1 / far) : P2{1, 0}, s.start + far, w.strength * seen * Falls(far)}; out.from = k; }
    if (seen > 0 || k == from) break;
  }
  if (w.back) {
    const P2 mirrored = w.springs[0].at - w.n * (2 * plan::Dot(w.springs[0].at - w.wall, w.n)), d = q - mirrored;
    const double far = plan::Length(d), in = plan::Dot(q - w.wall, w.n);
    const P2 e = d * (1 / std::max(far, 1e-6));
    const double back = in / std::max(.05, plan::Dot(e, w.n));
    out.second = {e, w.springs[0].start + far, in > 0 && m.Ray(q, e * -1, back + .3) > back - .12 ? w.strength * .72 * Falls(far * .7) : 0};
  }
  return out;
}

bool PastDoor(const Level& level, double x, double z) {
  const P2 in{std::cos(level.door.turn), std::sin(level.door.turn)}, d = P2{x, z} - P2{level.door.x, level.door.z};
  return plan::Dot(d, in) > 1.65 && // the eyes are just over the water
          plan::Dot(d, in) < kDown * kDownRun + .3 && std::abs(plan::Cross(in, d)) < kDownWide / 2;
}

} // namespace pools
} // namespace yr
