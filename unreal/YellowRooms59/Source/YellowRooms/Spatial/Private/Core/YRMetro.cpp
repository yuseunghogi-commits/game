#include "Core/YRMetro.h"

#include "Core/YRRng.h"
#include "YRNet.h"
#include "YRPlanFit.h"

#include <algorithm>
#include <cmath>
#include <memory>

namespace yr {
namespace metro {

using kit::kPi;
using kit::Lot;
using plan::Poly;

int Drive::Step(double dt) {
  int seen = Nothing;
  since += dt;
  switch (run) {
    case Run::Boarding:
      if (since > 1.6) { run = Run::Shutting; since = 0; }
      break;
    case Run::Shutting:
      if (since > .7) { // a moment's warning first
        if (since - dt <= .7) seen |= Shut;
        doors = std::max(0.0, doors - dt / kShutting);
      }
      if (doors <= 0 && since > kShutting + 1.6) { run = Run::Riding; since = 0; seen |= Left; }
      break;
    case Run::Riding:
      speed = std::min(kFast, speed + kGain * dt);
      break;
    case Run::Sliding: {
      const double before = speed;
      speed = std::max(0.0, speed - kBrake * dt);
      // by what is lost of the square: always the same way, however long the steps are
      at = Along(at + (before * before - speed * speed) / (2 * kBrake));
      if (speed <= 0) { run = Run::Standing; since = 0; ++stops; return seen | Stood; }
      return seen;
    }
    case Run::Standing:
      if (since > 1.3) {
        if (since - dt <= 1.3) seen |= Opened;
        doors = std::min(1.0, doors + dt / kOpening);
      }
      if (since > kStand + 1.3) { run = Run::Shutting; since = 0; }
      break;
  }
  at = Along(at + speed * dt);
  return seen;
}

double StairsAt(double u) {
  if (u < kStub) return 0;
  const double a = u - kStub, flight = 14 * kTread;
  if (a < flight) return (std::floor(a / kTread + 1e-9) + 1) * kRiser;
  if (a < flight + kRest) return 15 * kRiser;
  const double b = a - flight - kRest;
  if (b < flight) return (std::floor(b / kTread + 1e-9) + 16) * kRiser;
  return kUp;
}

namespace {

double HighOf(int kind) {
  switch (kind) {
    case Hall: case Track: return kHallHigh;
    case Tunnel: return 3.6;
    case Concourse: return 3.5;
    case Waiting: return 3.0;
    case Last: return 3.0;
    case Airport: return 5.4;
    case Tube: return 2.5;
    default: return 2.7;
  }
}

/** Laid by hand: no doorway is cut into it, and it stays where nothing else leads to it. */
bool ByHand(int k) { return k == Hall || k == Track || k == Tunnel || k == Tube || k == Last || k == Airport; }

/** Where a way comes out of something that was laid by hand. */
struct Mouth { P2 at, out; double wide = 2.4; bool tube = false; double off = 2.2; }; // off: how far one goes straight on before the way turns

struct Builder {
  Level& L;
  int storey;
  Storey& S;
  Rng r;
  kit::Kit K;
  kit::Fitter F;
  std::vector<Poly> held;      // no way through here
  std::vector<Mouth> mouths;
  std::vector<uint8_t> can;    // where a body fits

  Builder(Level& level, int number, uint32_t seed) : L(level), storey(number), S(level.storeys[number]), r(seed), K(S.map, r), F(K, seed) {}

  int Oblong(P2 at, double turn, double u0, double v0, double u1, double v1, int kind) {
    const P2 u{std::cos(turn), std::sin(turn)}, v{-std::sin(turn), std::cos(turn)};
    return K.Lay({at + u * u0 + v * v0, at + u * u1 + v * v0, at + u * u1 + v * v1, at + u * u0 + v * v1}, kind, 0, HighOf(kind));
  }
  static Poly Round(P2 at, double turn, double u0, double v0, double u1, double v1) {
    const P2 u{std::cos(turn), std::sin(turn)}, v{-std::sin(turn), std::cos(turn)};
    return {at + u * u0 + v * v0, at + u * u1 + v * v0, at + u * u1 + v * v1, at + u * u0 + v * v1};
  }

  /** The platforms: all of them below. The upper storey's ways go over them. */
  void Halls() {
    if (storey) return;
    for (size_t k = 0; k < L.halls.size(); ++k) {
      const Platform& p = L.halls[k];
      const double d = p.deep / 2;
      K.Lay(Round(p.mid, p.turn, -p.half, -d, p.half, d), Hall, 0, k ? HighOf(Hall) : kVault);
      if (k) for (int side = 0; side < (p.both ? 2 : 1); ++side) {
        const double z = side ? 1 : -1, a = z * d, b = z * (d + kEdge + kNear);
        Oblong(p.mid, p.turn, -p.half, std::min(a, b), p.half, std::max(a, b), Track);
        for (double e : {-1.0, 1.0}) Oblong(p.mid, p.turn, std::min(e * p.half, e * (p.half + 10)), std::min(z * (d + kEdge - kNear), b), std::max(e * p.half, e * (p.half + 10)), std::max(z * (d + kEdge - kNear), b), Tunnel);
      }
      held.push_back(Round(p.mid, p.turn, -p.half - (k ? 10.4 : .4), -d - (k ? kEdge + kNear + .4 : .3), p.half + (k ? 10.4 : .4), d + (p.both ? kEdge + kNear + .4 : .3)));
      // openings straight into the passages
      const auto open = [&](double u, double v, P2 out, double w) { mouths.push_back({p.At(u, v) + out * .3, out, w}); };
      if (p.both) { for (double e : {-1.0, 1.0}) if (e < 0 || r.Chance(.7)) open(e * p.half, d * .5, p.U() * e, 2.4); }
      else for (double e : {-.55, .2, .7}) if (k ? r.Chance(.75) || e == .2 : e == -.55) open(e * p.half, d, p.V(), 2.6);
    }
  }
  void Tubes() {
    for (const Stairs& s : L.stairs) {
      const double w = s.wide / 2;
      held.push_back(Round(s.foot, s.turn, .02, -w - .35, kStairsLong - .02, w + .35));
      if (storey == 0) {
        Oblong(s.foot, s.turn, -.02, -w, kStub, w, Tube);
        if (s.hall < 0) mouths.push_back({s.foot, s.U() * -1, s.wide, true});
      } else {
        Oblong(s.foot, s.turn, kStairsLong - kStub, -w, kStairsLong + .02, w, Tube);
        mouths.push_back({s.At(kStairsLong, 0), s.U(), s.wide, true});
      }
    }
  }
  void Upstairs() {
    // the last passage and what lies behind it
    const P2 u{std::cos(L.lastTurn), std::sin(L.lastTurn)};
    const double l = plan::Dot(L.airport - L.last, u);
    Oblong(L.last, L.lastTurn, 0, -2, l - 16, 2, Last);
    Oblong(L.last, L.lastTurn, l - 16, -9, l + 16, 9, Airport);
    held.push_back(Round(L.last, L.lastTurn, .3, -2.5, l - 15, 2.5));
    held.push_back(Round(L.last, L.lastTurn, l - 16.4, -9.4, l + 16.4, 9.4));
    mouths.push_back({L.last, u * -1, 3.2, true});
  }
  bool Concourses() {
    for (int k = 0, put = 0; k < 900 && put < 4; ++k) {
      const double w = r.Range(24, 34), d = r.Range(14, 20), x = r.Range(24, kWide - 24), z = r.Range(18, kLong - 18), t = r.Range(-.4, .4) + (r.Chance(.5) ? kPi / 2 : 0);
      const Lot l = Lot::Round({x, z}, w, d, t);
      const Poly foot = l.Shape(-1.2);
      bool ok = true;
      for (P2 q : foot) ok = ok && q.x > 4 && q.z > 4 && q.x < kWide - 4 && q.z < kLong - 4;
      for (const Poly& p : held) ok = ok && !plan::Meet(foot, p);
      for (const Mouth& m : mouths) ok = ok && !plan::Meet(foot, plan::Strip(m.at, m.at + m.out * 5, 3));
      if (!ok) continue;
      K.AddRoom(l, Concourse, 0, HighOf(Concourse));
      held.push_back(l.Shape(-.3));
      const P2 u = l.U(), v = plan::Left(u);
      const auto open = [&](double a, double b, P2 out) { mouths.push_back({l.Mid() + u * a + v * b + out * .1, out, r.Range(2.6, 3.6)}); }; // (the room's own wall stands .15 inside)
      for (double e : {-1.0, 1.0}) { const double a = r.Range(-.28, .28), b = r.Range(-.2, .2); open(a * w, e * d / 2, v * e); if (r.Chance(.8)) open(e * w / 2, b * d, u * e); }
      ++put;
      if (put == 4) return true;
    }
    return false;
  }

  bool Lay() {
    Halls();
    Tubes();
    if (storey) { Upstairs(); if (!Concourses()) return false; }
    const double wide = storey ? r.Range(2.9, 3.4) : r.Range(2.5, 3.0), step = r.Range(8.2, 9.8);
    S.turn = r.Range(-.42, .42);
    kit::Net net(r, kWide, kLong, S.turn, step, wide, 6, held);
    std::vector<int> nodes;
    for (Mouth& m : mouths) {
      int n = -1;
      for (double off : {2.2, 3.6, 5.0, 6.4}) {
        if (n >= 0 || (off > 2.3 && !net.Through(m.at + m.out * 2.0, m.at + m.out * off, .1))) continue;
        n = net.Mouth(m.at + m.out * off, m.out, 20);
        m.off = off;
      }
      if (n < 0) { if (m.tube) return false; nodes.push_back(-1); continue; } // an opening more or less does not matter; stairs do
      nodes.push_back(n);
    }
    std::vector<int> some;
    for (int n : nodes) if (n >= 0) some.push_back(n);
    if (!net.JoinAll(some)) return false;
    net.Rings(some, 170);
    net.Loops(storey ? 24 : 18, 13);
    for (const kit::Net::Run& w : net.Runs()) { K.AddWay(w.a, w.b, wide, Passage, 0, HighOf(Passage)); S.ways.push_back({w.a, w.b, wide}); }
    for (size_t k = 0; k < mouths.size(); ++k) {
      if (nodes[k] < 0) continue;
      const Mouth& m = mouths[k];
      const P2 from = m.at + m.out * m.off, to = net.NodeOf(nodes[k]);
      K.Lay(plan::Strip(m.at - m.out * (m.tube ? .02 : .34), from + m.out * (wide / 2), m.wide), Passage, 0, HighOf(Passage));
      if (plan::Length(to - from) > .4) { K.AddWay(from, to, wide, Passage, 0, HighOf(Passage)); S.ways.push_back({from, to, wide}); }
      K.kept.push_back(plan::Strip(m.at, from, m.wide + .8));
    }
    net.Rooms(.24, {{3, 2}, {2, 3}, {2, 2}, {2, 1}, {1, 2}, {1, 1}}, [&](const Lot& l) {
      const double size = l.W() * l.D();
      const int kind = size > 130 ? (r.Chance(.4) ? Waiting : r.Chance(.5) ? Store : Shop) : size > 60 ? (r.Chance(.35) ? Waiting : r.Chance(.5) ? Store : Shop) : r.Chance(.3) ? Shop : r.Chance(.35) ? Staff : r.Chance(.35) ? Wash : Store;
      K.AddRoom(l, kind, 0, HighOf(kind));
    });
    // what was laid by hand lies over the ways that touch it
    for (const Poly& p : held) K.kept.push_back(p);
    K.stays = ByHand;
    K.Join(Doorway, 2.1, [](const kit::Space& a, const kit::Space& b, const kit::Kit&) {
      if (ByHand(a.kind) || ByHand(b.kind)) return kit::Rule{-1, 0, 1, 1};
      const auto big = [](int k) { return k == Waiting || k == Concourse; };
      const bool ways = a.kind == Passage || b.kind == Passage;
      if (big(a.kind) || big(b.kind)) return ways ? kit::Rule{.6, .7, 1.3, 1.9} : kit::Rule{1.5, .3, 1.1, 1.4};
      return ways ? kit::Rule{1, .18, 1.0, 1.1} : kit::Rule{2, .12, 1.0, 1.1};
    });
    can = K.Passable();
    const std::vector<float> walk = K.Walk(Front(0), can, 3000);
    for (size_t k = 0; k < mouths.size(); ++k) {
      if (nodes[k] < 0) continue;
      const int c = K.NearCell(Front(k), can);
      if (c < 0 || walk[static_cast<size_t>(c)] > 2900) return false;
    }
    Furnish();
    std::vector<P2> need;
    for (size_t k = 0; k < mouths.size(); ++k) if (nodes[k] >= 0) need.push_back(Front(k));
    if (!F.ClearWays(need, need.size(), Rope)) return false;
    can = K.Passable();
    Lamps();
    return true;
  }
  P2 Front(size_t k) const { return mouths[k].at + mouths[k].out * 1.2; }

  // ---- what stands about
  void Furnish() {
    F.Begin();
    if (storey == 0) for (size_t k = 0; k < L.halls.size(); ++k) Platforms(L.halls[k]);
    else Beyond();
    for (const kit::Room& o : K.rooms) {
      const Lot& l = o.lot;
      const double w = l.W(), d = l.D(), size = w * d;
      if (o.kind == Concourse) { Wide(o); continue; }
      if (r.Chance(.08)) continue;
      if (o.kind == Waiting) {
        const int rows = std::max(1, static_cast<int>((d - 2.4) / 2.6)), cols = std::max(1, static_cast<int>((w - 2) / 3.4));
        for (int j = 0; j < rows; ++j) for (int i = 0; i < cols; ++i) if (!r.Chance(.22)) F.Put(Seats, l.At(l.u0 + 1 + (w - 2) * (i + .5) / cols, l.v0 + 1.2 + (d - 2.4) * (j + .5) / rows), l.turn + (r.Chance(.5) ? kPi : 0), 2.3, .62, .82, o.shape);
        F.Against(Board, 1.6, .16, 2.0, o.shape);
        F.Against(Bin, .42, .42, .8, o.shape, nullptr, nullptr, true);
        if (r.Chance(.6)) F.Against(Vending, .95, .75, 1.85, o.shape);
        if (r.Chance(.5)) F.Against(Coins, 1.8, .5, 1.85, o.shape);
      } else if (o.kind == Shop) {
        F.Against(Booth, std::min(3.2, std::max(1.8, std::min(w, d) - 1.6)), .7, 1.05, o.shape);
        Rows(o);
        for (int k = 0; k < 2 + static_cast<int>(size / 12); ++k) { if (r.Chance(.7)) F.Against(Shelf, std::min(2.0, std::min(w, d) - 1.2), .5, 2.0, o.shape); else F.Against(Crate, .9, .7, .7, o.shape, nullptr, nullptr, true); }
      } else if (o.kind == Staff) {
        F.Against(Desk, 1.3, .7, .76, o.shape);
        F.Against(Stool, .4, .4, .5, o.shape);
        for (int k = 0; k < 1 + static_cast<int>(size / 16); ++k) { const int t = r.Int(3); F.Against(t == 0 ? Locker : t == 1 ? Cabinet : Shelf, t == 0 ? 1.5 : t == 1 ? .9 : 1.6, .5, 1.85, o.shape); }
        if (r.Chance(.5)) F.Put(Table, l.Mid(), l.turn, 1.6, .8, .75, o.shape);
      } else if (o.kind == Wash) {
        for (int k = 0; k < 2 + static_cast<int>(size / 14); ++k) F.Against(Basin, .56, .46, .84, o.shape);
        const int stalls = std::max(2, static_cast<int>(std::max(w, d) / 1.3) - 2);
        for (int k = 0; k < stalls; ++k) F.Against(Stall, 1.0, 1.35, 2.05, o.shape);
        F.Against(Bin, .42, .42, .8, o.shape, nullptr, nullptr, true);
      } else {
        Rows(o);
        for (int k = 0; k < 2 + static_cast<int>(size / 10); ++k) {
          const int t = r.Int(8);
          if (t < 3) F.Against(Shelf, std::min(2.0, std::min(w, d) - 1.2), .5, 2.0, o.shape);
          else if (t == 3) F.Against(Trolley, .6, 1.0, .95, o.shape);
          else if (t == 4) F.Against(Steps, .5, .8, 1.5, o.shape);
          else if (t == 5) F.Against(Workbench, 1.8, .7, .9, o.shape);
          else if (t == 6) F.Put(Seats, l.Mid(), l.turn + r.Range(-.4, .4), 2.3, .62, .82, o.shape);
          else F.Against(Crate, .9, .7, .8, o.shape, nullptr, nullptr, true);
        }
      }
    }
    // here and there on the way: what one finds in passages
    for (const Walk& w : S.ways) {
      const double l = plan::Length(w.b - w.a);
      const P2 e = plan::Unit(w.b - w.a);
      for (double t = r.Range(3, 14); t < l - 2; t += r.Range(9, 26)) {
        const double side = r.Chance(.5) ? 1 : -1;
        const int what = r.Int(6);
        const double wd = what < 2 ? .42 : what == 2 ? .95 : what == 3 ? 1.8 : 1.7, dp = what < 2 ? .42 : what == 2 ? .75 : what == 3 ? .5 : .5, h = what < 2 ? .8 : what == 2 ? 1.85 : what == 3 ? 1.85 : .46;
        const P2 q = w.a + e * t + plan::Left(e) * (side * (w.w / 2 - dp / 2 - .02));
        const int s = K.Open(q);
        if (s < 0 || K.M.shapes[static_cast<size_t>(s)].kind != Passage || !F.Flush(q, plan::Left(e) * -side, wd / 2 + .15)) continue;
        F.Put(what < 2 ? Bin : what == 2 ? Vending : what == 3 ? Coins : Bench, q, std::atan2(e.z, e.x) + (side > 0 ? 0 : kPi), wd, dp, h, s);
      }
    }
  }
  int ShapeAt(P2 q) const { return K.Open(q); }
  void Platforms(const Platform& p) {
    const bool small = p.half < 20;
    const double d = p.deep / 2;
    // what holds the ceiling up stands along the edges
    for (int side = 0; side < (p.both ? 2 : 1); ++side)
      for (double u = small ? -p.half + 3 : -p.half + 5; u < p.half - 2.5; u += 6) {
        const P2 q = p.At(u, (side ? 1 : -1) * (d - (small ? 1.35 : 1.75)));
        F.Put(Column, q, p.turn, small ? .36 : .56, small ? .36 : .56, small ? kVault : kHallHigh, ShapeAt(q));
      }
    const double line = p.both ? 0 : d - .36;
    for (double u = -p.half + 7; u < p.half - 6; u += r.Range(4.5, 9)) {
      const int what = r.Int(p.both ? 7 : 9);
      const double turn = p.turn + (p.both && r.Chance(.5) ? kPi : 0);
      const P2 q = p.At(u, line);
      const int s = ShapeAt(q);
      if (s < 0) continue;
      if (!p.both && !F.Flush(p.At(u, d - .1), p.V() * -1, 1.25)) continue;
      if (what < 4) F.Put(Bench, q, turn, 1.9, .5, .46, s);
      else if (what == 4) F.Put(Bin, q, turn, .42, .42, .8, s);
      else if (what == 5) F.Put(Vending, p.both ? q : p.At(u, d - .40), turn, .95, .75, 1.85, s);
      else if (what == 6) F.Put(Board, q, turn, 1.8, .16, 2.0, s);
      else if (what == 7) F.Put(Seats, p.At(u, d - .34), turn, 2.3, .62, .82, s);
      else F.Put(Coins, p.At(u, d - .28), turn, 1.8, .5, 1.85, s);
    }
    if (p.both && p.half > 26) { const P2 q = p.At(r.Range(-8, 8), 0); F.Put(Booth, q, p.turn, 3.0, 1.9, 2.35, ShapeAt(q)); }
    for (double u = -p.half + 9; u < p.half - 4; u += 17) L.signs.push_back({p.At(u, p.both ? 0 : -.2), p.turn + kPi / 2, 0, p.tone});
  }
  /** The hall of the airport's railway: seats in rows, and nobody. */
  void Beyond() {
    const P2 u{std::cos(L.lastTurn), std::sin(L.lastTurn)}, v = plan::Left(u);
    const auto at = [&](double a, double b) { return L.airport + u * a + v * b; };
    const int s = ShapeAt(L.airport);
    for (double a : {1.5, 4.5, 7.5}) for (double b : {-6.6, -4.1, 4.1, 6.6}) F.Put(Seats, at(a, b), L.lastTurn + kPi / 2, 2.3, .62, .82, s);
    for (double b : {-8.5, 8.5}) { F.Put(Bin, at(-1.5, b), L.lastTurn, .42, .42, .8, s); F.Put(Board, at(-11, b * .72), L.lastTurn + kPi / 2, 1.8, .16, 2.0, s); }
    for (int k = 0; k < 4; ++k) F.Put(Trolley, at(11.5, -8.2 + k * .72), L.lastTurn, 1.0, .6, .95, s);
  }
  /** Shelves in rows across the middle of a room that is large enough, with gaps to walk through. */
  void Rows(const kit::Room& o) {
    const Lot& l = o.lot;
    const double w = l.W(), d = l.D();
    if (std::min(w, d) < 5.4 || r.Chance(.15)) return;
    const bool across = w < d; // along the shorter side
    const double run = across ? w : d, wide = across ? d : w;
    const int rows = std::max(1, static_cast<int>((wide - 2.6) / 2.4)), each = std::max(1, static_cast<int>((run - 2.8) / 1.9));
    for (int j = 0; j < rows; ++j) for (int i = 0; i < each; ++i) {
      if (r.Chance(.2)) continue;
      const double a = 1.4 + (run - 2.8) * (i + .5) / each, b = 1.3 + (wide - 2.6) * (j + .5) / rows;
      const P2 q = across ? l.At(l.u0 + a, l.v0 + b) : l.At(l.u0 + b, l.v0 + a);
      const bool shelf = r.Chance(.86), turned = r.Chance(.5);
      F.Put(shelf ? Shelf : Crate, q, l.turn + (across ? 0 : kPi / 2) + (turned ? kPi : 0), shelf ? 1.8 : .9, shelf ? .5 : .7, shelf ? 2.0 : .7, o.shape);
    }
  }
  void Wide(const kit::Room& o) {
    const Lot& l = o.lot;
    const double w = l.W(), d = l.D();
    const int nu = std::max(2, static_cast<int>(w / 6.4)), nv = std::max(1, static_cast<int>(d / 7));
    for (int i = 0; i < nu; ++i) for (int j = 0; j < nv; ++j) F.Put(Column, l.At(l.u0 + w * (i + .5) / nu, l.v0 + d * (j + .5) / nv), l.turn, .6, .6, HighOf(Concourse), o.shape);
    // barriers across, with gaps where they have been taken out
    const double u = l.u0 + w * r.Range(.36, .64);
    int gap = r.Int(4);
    for (double v = l.v0 + 1.6; v < l.v1 - 1.2; v += 1.02) { if (--gap < 0 && gap > -3) continue; if (gap <= -3) gap = 4 + r.Int(4); F.Put(Gate, l.At(u, v), l.turn, 1.5, .26, 1.02, o.shape); }
    for (int k = 0; k < 3; ++k) F.Against(Tickets, 1.0, .6, 1.8, o.shape);
    F.Against(Board, 2.2, .16, 2.0, o.shape);
    F.Against(Coins, 2.6, .5, 1.85, o.shape);
    F.Against(Vending, .95, .75, 1.85, o.shape);
    F.Against(Booth, 3.2, 1.6, 2.35, o.shape);
    for (int k = 0; k < 4; ++k) { const double a = r.Range(.1, .9), b = r.Range(.15, .85), t = r.Chance(.5) ? 0 : kPi / 2; F.Put(k < 3 ? Bench : Bin, l.At(l.u0 + w * a, l.v0 + d * b), l.turn + t, k < 3 ? 1.9 : .42, k < 3 ? .5 : .42, k < 3 ? .46 : .8, o.shape); }
    L.signs.push_back({l.At(u, l.v0 + d * .5), l.turn, storey, r.Int(5)});
  }

  void Lamps() {
    const auto row = [&](P2 a, P2 b, double apart, double y, double power, int kind, double dead) {
      const double l = plan::Length(b - a);
      const P2 e = plan::Unit(b - a);
      const int count = std::max(1, static_cast<int>(std::lround(l / apart)));
      for (int k = 0; k < count; ++k) {
        const P2 q = a + e * (l * (k + .5) / count);
        const int s = K.Open(q);
        const bool out = r.Chance(dead);
        const double own = r.Range(.86, 1.08);
        if (s < 0 || (kind >= 0 && K.M.shapes[static_cast<size_t>(s)].kind != kind) || F.LampNear(q, 2.4) || S.map.Clear(q, 1) < .4) continue;
        F.AddLamp(q, y, std::atan2(e.z, e.x), out ? 0 : power * own, .3);
      }
    };
    for (const Walk& w : S.ways) row(w.a, w.b, 4.6, HighOf(Passage) - .06, 1, Passage, .07);
    if (storey == 0) for (const Platform& p : L.halls) {
      const bool small = p.half < 20;
      for (double v : {small ? .3 : -p.deep * .24, small ? .3 : p.deep * .24}) row(p.At(-p.half + .5, v), p.At(p.half - .5, v), small ? 4 : 5, small ? kVault - .06 : 3.7, small ? 1 : 1.7, Hall, .05);
    } else {
      const P2 u{std::cos(L.lastTurn), std::sin(L.lastTurn)}, v = plan::Left(u);
      const double l = plan::Dot(L.airport - L.last, u);
      row(L.last, L.last + u * (l - 16), 3.4, HighOf(Last) - .06, 1.5, Last, 0);
      for (double z : {-5.4, -1.8, 1.8, 5.4}) row(L.last + u * (l - 15) + v * z, L.last + u * (l + 15) + v * z, 3.2, HighOf(Airport) - .06, 3.4, Airport, 0);
    }
    for (const kit::Room& o : K.rooms) {
      const Lot& l = o.lot;
      const bool wide = o.kind == Concourse, large = o.kind == Waiting;
      const int nv = std::max(1, static_cast<int>(std::lround(l.D() / (wide ? 5 : 4.6))));
      const bool dark = !wide && r.Chance(large ? .3 : .38);
      for (int j = 0; j < nv; ++j) { const double t = l.v0 + l.D() * (j + .5) / nv; row(l.At(l.u0 + .3, t), l.At(l.u1 - .3, t), wide ? 5 : 4.6, HighOf(o.kind) - .06, dark ? 0 : wide ? 1.4 : large ? .9 : .7, o.kind, wide ? .06 : .3); }
    }
  }
};

/** Bags on the way: the nearer the airport, the more of them, and each let go of by somebody who went there. */
bool Cases(Level& L, Builder& down, Builder& up, Rng& r) {
  constexpr double most = 3000;
  const std::vector<float> above = up.K.Walk(L.last - P2{std::cos(L.lastTurn), std::sin(L.lastTurn)} * 1.2, up.can, most);
  std::vector<float> below(down.can.size(), 1e9f);
  for (const Stairs& s : L.stairs) {
    const int top = up.K.NearCell(s.At(kStairsLong + 1.2, 0), up.can);
    if (top < 0 || above[static_cast<size_t>(top)] > most) continue;
    const float so = above[static_cast<size_t>(top)] + 14;
    const std::vector<float> from = down.K.Walk(s.At(-1.2, 0), down.can, most);
    for (size_t k = 0; k < below.size(); ++k) below[k] = std::min(below[k], from[k] + so);
  }
  // a platform without a passage of its own is reached by its stairs: nothing may be cut off from the last passage
  for (const Platform& p : L.halls) { const int c = down.K.NearCell(p.mid, down.can); if (c < 0 || below[static_cast<size_t>(c)] > most + 100) return false; }
  for (const Stairs& s : L.stairs) { const int c = up.K.NearCell(s.At(kStairsLong + 1.2, 0), up.can); if (c < 0 || above[static_cast<size_t>(c)] > most) return false; }
  const int start = down.K.NearCell(L.halls[0].mid, down.can);
  L.walk = start < 0 ? 1e9 : static_cast<double>(below[static_cast<size_t>(start)]);
  for (Builder* b : {&down, &up}) {
    const std::vector<float>& far = b == &up ? above : below;
    std::vector<P2> put;
    for (int k = 0; k < 26000 && put.size() < 90; ++k) {
      const double x = r.Range(2, kWide - 2), z = r.Range(2, kLong - 2), chance = r();
      const P2 q{x, z};
      const int s = b->K.Open(q), c = b->K.CellOf(q);
      if (s < 0 || c < 0) continue;
      const int kind = b->S.map.shapes[static_cast<size_t>(s)].kind;
      if (kind != Passage && kind != Concourse && kind != Hall) continue;
      const double left = static_cast<double>(far[static_cast<size_t>(c)]);
      if (left > most || chance > std::exp(-left / 130) * 1.1 + .012) continue;
      const double room = b->S.map.Clear(q, 1);
      if (room < .34 || (kind == Passage && room > .55)) continue;
      bool ok = true;
      for (P2 o : put) ok = ok && plan::Length(o - q) > 1.4;
      for (const plan::Prop& o : b->S.map.props) ok = ok && !(std::fabs(o.x - q.x) + std::fabs(o.z - q.z) < 5 && plan::Inside(o.Foot(.5), q));
      if (!ok) continue;
      // which way it goes on from here
      P2 to{0, 0};
      double least = left;
      for (int a = 0; a < 16; ++a) { const P2 e{std::cos(a * kPi / 8), std::sin(a * kPi / 8)}, w = q + e * 1.6; const int o = b->K.CellOf(w); if (o >= 0 && static_cast<double>(far[static_cast<size_t>(o)]) < least) { least = static_cast<double>(far[static_cast<size_t>(o)]); to = e; } }
      if (plan::Length(to) < .5) continue;
      plan::Prop o;
      o.kind = Case;
      o.x = q.x; o.z = q.z;
      o.turn = std::atan2(to.z, to.x) + r.Range(-.35, .35);
      o.w = .60; o.d = .26; o.h = .44; // on its side, its handle behind it
      o.look = static_cast<uint32_t>(r.Int(1 << 24));
      o.shape = s;
      b->S.map.props.push_back(o);
      put.push_back(q);
    }
    L.cases += static_cast<int>(put.size());
  }
  return true;
}

bool Place(Level& L, Rng& r) {
  // the short platform, at one end of the map; the airport at the other
  const bool flip = r.Chance(.5);
  Platform first;
  first.half = kPlatform / 2;
  first.deep = kPlatformDeep;
  const double at = r.Range(44, 90);
  first.mid = {flip ? kWide - at : at, kLine + kEdge + kPlatformDeep / 2};
  first.tone = r.Int(5);
  L.halls = {first};
  const double z = kLong - r.Range(16, 40);
  const P2 u{flip ? -1.0 : 1.0, 0};
  L.lastTurn = flip ? kPi : 0;
  L.airport = {flip ? 22 : kWide - 22, z};
  L.last = L.airport - u * 62;
  std::vector<Poly> held;
  const auto Free = [&](const Poly& p, double edge) {
    for (P2 q : p) if (q.x < edge || q.z < edge || q.x > kWide - edge || q.z > kLong - edge) return false;
    for (const Poly& o : held) if (plan::Meet(p, o)) return false;
    return true;
  };
  const auto Tube = [&](const Stairs& s) { return Builder::Round(s.foot, s.turn, 0, -s.wide / 2 - .4, kStairsLong, s.wide / 2 + .4); };
  // before either end of stairs there has to be room to walk away
  const auto Before = [&](const Stairs& s, bool top) { return top ? Builder::Round(s.foot, s.turn, kStairsLong, -2, kStairsLong + 6, 2) : Builder::Round(s.foot, s.turn, -6, -2, 0, 2); };
  held.push_back(Builder::Round(L.last, L.lastTurn, -8, -3, 47, 3));
  held.push_back(Builder::Round(L.last, L.lastTurn, 45, -10, 79, 10));
  const auto Take = [&](const Platform& p) { held.push_back(Builder::Round(p.mid, p.turn, -p.half - (p.half < 20 ? .5 : 11), -p.deep / 2 - (p.half < 20 ? 1 : 4), p.half + (p.half < 20 ? .5 : 11), p.deep / 2 + (p.both ? 4 : .5))); };
  Take(first);
  { // its stairs lead on along the platform, away from where the airport is
    Stairs s;
    s.wide = 2.2;
    s.hall = 0;
    s.turn = flip ? 0 : kPi;
    s.foot = first.At(flip ? first.half : -first.half, .75);
    held.push_back(Tube(s));
    held.push_back(Before(s, true));
    L.stairs.push_back(s);
  }
  for (int t = 0; t < 4000 && L.halls.size() < 7; ++t) {
    Platform p;
    p.both = r.Chance(.45);
    p.half = r.Range(29, 50);
    p.deep = p.both ? r.Range(8.4, 10) : r.Range(6.4, 7.6);
    const bool cross = r.Chance(.35);
    p.turn = r.Range(-.5, .5) + (cross ? kPi / 2 : 0) + (r.Chance(.5) ? kPi : 0);
    const double x = r.Range(30, kWide - 30), y = r.Range(26, kLong - 26);
    p.mid = {x, y};
    p.tone = r.Int(5);
    const Poly foot = Builder::Round(p.mid, p.turn, -p.half - 15, -p.deep / 2 - 5, p.half + 15, p.deep / 2 + (p.both ? 5 : 1));
    if (!Free(foot, 5)) continue;
    // stairs at both ends, going on where the platform leaves off, beside the tunnels
    std::vector<Stairs> two;
    bool ok = true;
    for (double e : {-1.0, 1.0}) {
      Stairs s;
      s.wide = p.both ? 2.6 : 2.4;
      s.hall = static_cast<int>(L.halls.size());
      s.turn = p.turn + (e < 0 ? kPi : 0);
      s.foot = p.At(e * p.half, p.both ? -p.deep * .22 : p.deep / 2 - s.wide / 2 - .3);
      s.still = r.Chance(.45);
      ok = ok && Free(Tube(s), 4) && Free(Before(s, true), 4);
      two.push_back(s);
    }
    if (!ok) continue;
    Take(p);
    for (const Stairs& s : two) { held.push_back(Tube(s)); held.push_back(Before(s, true)); L.stairs.push_back(s); }
    L.halls.push_back(p);
  }
  if (L.halls.size() < 6) return false;
  const size_t want = L.stairs.size() + 5;
  for (int t = 0; t < 4000 && L.stairs.size() < want; ++t) {
    Stairs s;
    const double x = r.Range(12, kWide - 12), y = r.Range(16, kLong - 12);
    s.foot = {x, y};
    s.turn = r.Range(-kPi, kPi);
    s.still = r.Chance(.3);
    bool ok = Free(Tube(s), 4) && Free(Before(s, true), 6) && Free(Before(s, false), 6);
    for (const Stairs& o : L.stairs) ok = ok && plan::Length(o.foot - s.foot) > 26;
    if (!ok) continue;
    held.push_back(Tube(s));
    held.push_back(Before(s, true));
    held.push_back(Before(s, false));
    L.stairs.push_back(s);
  }
  return true;
}

void Sights(Level& L, Rng& r) {
  L.platform = 0; // it all begins again behind it anyway
  Spot chair;
  chair.what = Sight::Chair;
  chair.at = Along(L.platform - kSlide);
  chair.half = 2.2;
  L.marks = {chair};
  std::vector<int> kinds;
  for (int k = 1; k < static_cast<int>(Sight::Count); ++k) kinds.push_back(k);
  for (size_t k = kinds.size(); k > 1; --k) std::swap(kinds[k - 1], kinds[static_cast<size_t>(r.Int(static_cast<int>(k)))]);
  // one of each, about as far from each other, never beside the platform or the chair
  const double apart = (kRing - 60) / static_cast<double>(kinds.size());
  double at = 34;
  for (int k : kinds) {
    Spot m;
    m.what = static_cast<Sight>(k);
    static const double halves[] = {2.2, 2.6, 9, 7, 1.2, 8, 3, 10, 6, 2.4, 8, 4, 1.4, 5};
    m.half = halves[k];
    m.left = m.what == Sight::Mouth || m.what == Sight::Columns || (m.what != Sight::Door && r.Chance(.3));
    m.at = Along(at + r.Range(.25, .75) * apart);
    const double gap = AlongTo(m.at, chair.at);
    if (std::fabs(gap) < m.half + 10) m.at = Along(m.at + (gap > 0 ? -1 : 1) * (m.half + 10 - std::fabs(gap)));
    at += apart;
    L.marks.push_back(m);
  }
  std::sort(L.marks.begin(), L.marks.end(), [](const Spot& a, const Spot& b) { return a.at < b.at; });
  constexpr double first = -kPlatform / 2 - 1.5, piece = 26;
  L.cuts = {first, -first};
  while (kRing + first - L.cuts.back() > piece * 1.4) {
    double to = L.cuts.back() + piece;
    for (const Spot& m : L.marks) if (std::fabs(to - m.at) < m.half + .6) to = m.at + (to < m.at && m.at - m.half - .6 > L.cuts.back() + 8 ? -1 : 1) * (m.half + .6);
    L.cuts.push_back(to);
  }
  L.cuts.push_back(kRing + first);
}

} // namespace

bool Build(Level& out, uint32_t seed, const Each& each) {
  for (uint32_t t = 0; t < 14; ++t) {
    out = Level();
    out.seed = seed;
    Rng r(Hash(seed, 10, 1000 + t));
    Sights(out, r);
    if (!Place(out, r)) continue;
    std::unique_ptr<Builder> b[2];
    for (int s = 0; s < 2; ++s) { out.storeys[s].map.w = kWide; out.storeys[s].map.d = kLong; b[s].reset(new Builder(out, s, Hash(seed, static_cast<uint32_t>(s), 1100 + t))); }
    // both write into the list of signs: each into one of its own
    std::vector<Hanging> signs[2];
    uint8_t good[2] = {0, 0};
    Level lone[2]; // so the two may be laid out at the same time
    each(2, [&](int s) {
      lone[s].halls = out.halls; lone[s].stairs = out.stairs; lone[s].last = out.last; lone[s].airport = out.airport; lone[s].lastTurn = out.lastTurn; lone[s].seed = seed;
      lone[s].storeys[s].map.w = kWide; lone[s].storeys[s].map.d = kLong;
      b[s].reset(new Builder(lone[s], s, Hash(seed, static_cast<uint32_t>(s), 1100 + t)));
      good[s] = b[s]->Lay();
    });
    if (!good[0] || !good[1]) continue;
    lone[0].halls = out.halls;
    if (!Cases(lone[0], *b[0], *b[1], r)) continue;
    out.walk = lone[0].walk;
    out.cases = lone[0].cases;
    if (out.walk < 260 || out.walk > 1500) continue;
    each(2, [&](int s) { lone[s].storeys[s].map.Group(); });
    for (int s = 0; s < 2; ++s) { out.storeys[s] = std::move(lone[s].storeys[s]); out.signs.insert(out.signs.end(), lone[s].signs.begin(), lone[s].signs.end()); }
    return true;
  }
  return false;
}

uint64_t PrintOf(const Level& l) {
  uint64_t h = 1469598103934665603ull;
  const auto mix = [&](double v) { h = (h ^ static_cast<uint64_t>(static_cast<int64_t>(std::llround(v * 1000)))) * 1099511628211ull; };
  for (const Spot& m : l.marks) { mix(static_cast<double>(m.what)); mix(m.at); }
  for (const Platform& p : l.halls) { mix(p.mid.x); mix(p.mid.z); mix(p.turn); mix(p.half); }
  for (const Stairs& s : l.stairs) { mix(s.foot.x); mix(s.foot.z); mix(s.turn); }
  for (const Storey& s : l.storeys) { mix(static_cast<double>(s.map.shapes.size())); mix(static_cast<double>(s.map.sides.size())); mix(static_cast<double>(s.map.props.size())); mix(static_cast<double>(s.map.lamps.size())); mix(s.turn); }
  mix(l.last.x); mix(l.last.z); mix(l.cases);
  return h;
}

bool Open(const Level& l, int storey, const plan::Side& s) {
  const P2 m = (s.a + s.b) * .5;
  if (storey == 0) {
    const P2 q = l.halls[0].Of(m);
    if (std::fabs(q.z + l.halls[0].deep / 2) < .02 && std::fabs(q.x) < l.halls[0].half && Dot(s.n, l.halls[0].V()) > .9) return true;
  }
  if (l.storeys[storey].map.shapes[static_cast<size_t>(s.shape)].kind != Tube) return false;
  for (const Stairs& o : l.stairs) {
    const P2 q = o.Of(m);
    if (std::fabs(q.z) < o.wide / 2 && std::fabs(q.x - (storey ? kStairsLong - kStub : kStub)) < .02 && std::fabs(Dot(s.n, o.U())) > .9) return true;
  }
  return false;
}

void StairsSolids(const Stairs& s, std::vector<Upright>& out) {
  const double w = s.wide / 2;
  const auto box = [&](double u0, double v0, double u1, double v1, double y0, double y1) { const P2 m = s.At((u0 + u1) / 2, (v0 + v1) / 2); out.push_back({m.x, m.z, s.turn, (u1 - u0) / 2, (v1 - v0) / 2, y0, y1}); };
  box(0, -w - .3, kStairsLong, -w, -.3, kUp + 2.6);
  box(0, w, kStairsLong, w + .3, -.3, kUp + 2.6);
  box(0, -w, kStub, w, -.3, 0);
  double u = kStub;
  for (int k = 1; k <= kRisers; ++k) { // the 15th is the landing, the last the storey above
    const double next = k == 15 ? u + kRest : k == kRisers ? kStairsLong : u + kTread;
    box(u, -w, next, w, k * kRiser - .5, k * kRiser);
    u = next;
  }
}

void CarSolids(int car, double x, std::vector<Upright>& out) {
  const auto box = [&](double x0, double z0, double x1, double z1, double y0, double y1) { out.push_back({x + (x0 + x1) / 2, (z0 + z1) / 2, 0, (x1 - x0) / 2, (z1 - z0) / 2, y0, y1}); };
  const double a = kCarHalf, b = kCarHalf + kSkin, m = kCarLong / 2;
  box(0, -b, kCarLong, b, -.2, 0);
  box(0, -b, kCarLong, b, kCarHigh, kRoof);
  // the side whose doors stay shut, whole; the other in pieces between the doors, whose leaves are the level's to move
  box(0, -b, kCarLong, -a, 0, kCarHigh);
  box(0, a, m - kDoorAt - kDoorHalf, b, 0, kCarHigh);
  box(m - kDoorAt + kDoorHalf, a, m + kDoorAt - kDoorHalf, b, 0, kCarHigh);
  box(m + kDoorAt + kDoorHalf, a, kCarLong, b, 0, kCarHigh);
  for (double d : {m - kDoorAt, m + kDoorAt}) box(d - kDoorHalf, a, d + kDoorHalf, b, kDoorTop, kCarHigh);
  // the ends, with a way through
  for (double e : {0.0, kCarLong - kEndDeep}) {
    box(e, -a, e + kEndDeep, -kEndHalf, 0, kCarHigh);
    box(e, kEndHalf, e + kEndDeep, a, 0, kCarHigh);
  }
  // seats along the sides, and beside every door a post
  for (double z : {-1.0, 1.0}) {
    const auto seat = [&](double x0, double x1) { box(x0, std::min(z * a, z * (a - kSeatDeep)), x1, std::max(z * a, z * (a - kSeatDeep)), 0, kSeatHigh); };
    seat(kEndDeep + .1, m - kDoorAt - kDoorHalf - .12);
    seat(m - kDoorAt + kDoorHalf + .12, m + kDoorAt - kDoorHalf - .12);
    seat(m + kDoorAt + kDoorHalf + .12, kCarLong - kEndDeep - .1);
  }
  (void)car;
}

} // namespace metro
} // namespace yr
