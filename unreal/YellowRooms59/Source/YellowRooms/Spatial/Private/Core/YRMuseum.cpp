#include "Core/YRMuseum.h"

#include "Core/YRMetro.h"
#include "Core/YRRng.h"
#include "YRNet.h"
#include "YRPlanFit.h"

#include <algorithm>
#include <cmath>

namespace yr {
namespace museum {

using kit::kPi;
using kit::Lot;
using kit::Mouth;
using plan::Poly;

double HighOf(int kind) {
  static const double high[Kinds] = {3.0, 4.2, 3.5, 6.2, 4.8, 5.6, 4.6, 4.0, 3.3, 3.0, 4.6, 4.0, 3.9, 2.8, 13.0, 3.0};
  return high[kind];
}

namespace {

/** Laid by hand: no doorway is cut into it unless said so, and it stays where nothing else leads to it. */
bool ByHand(int k) { return k == Shut || k == Yard || k == Out || k == Glass || k == Start; }
Poly Round4(const Axis& f, double u0, double v0, double u1, double v1) { return {f.At(u0, v0), f.At(u1, v0), f.At(u1, v1), f.At(u0, v1)}; }
P2 Right(P2 dir) { return plan::Left(dir); }

constexpr double kWallHalf = .3, kYardWall = .34;

/** One piece of a wing, in the wing's frame, with half of its walls. */
struct Leaf { double u0, v0, u1, v1; int kind = Gallery, room = -1; bool shut = false; std::vector<int> next; double Area() const { return (u1 - u0) * (v1 - v0); } };
struct Wing : Axis { double w = 70, d = 50; std::vector<Leaf> leaves; };

struct Builder {
  Level& L;
  plan::Plan& M;
  Rng r;
  kit::Kit K;
  kit::Fitter F;
  std::vector<Wing> wings;
  std::vector<Mouth> mouths;
  std::vector<Poly> held;
  std::vector<uint8_t> can;

  Builder(Level& level, uint32_t seed) : L(level), M(level.map), r(seed), K(level.map, r), F(K, seed) {}

  // ---------------------------------------------------------------- where the large parts lie
  bool Place() {
    static const double quarter = kPi / 2;
    L.yard.at = {kWide / 2 + r.Range(-26, 26), kLong / 2 + r.Range(-26, 26)};
    L.yard.turn = quarter * r.Int(4);
    L.yard.turn += r.Range(-.36, .36);
    L.yardU = r.Range(15.5, 18.5);
    L.yardV = r.Range(10.2, 12);
    const Poly middle = Round4(L.yard, -L.yardU - 1, -L.yardV - 10.5, L.yardU + 12, L.yardV + 9.5);
    const auto Grown = [](const Axis& a, double w, double d, double by) { return plan::Oblong(a.at, w + 2 * by, d + 2 * by, a.turn); };
    double area = 0;
    for (int t = 0; t < 6000 && wings.size() < 6; ++t) {
      Wing g;
      const double small = 1 - .22 * t / 6000.0;
      g.w = r.Range(62, 96) * small;
      g.d = r.Range(44, 66) * small;
      g.turn = r.Chance(.5) ? quarter : 0;
      g.turn += r.Range(-.32, .32);
      g.at = {r.Range(30, kWide - 30), r.Range(30, kLong - 30)};
      const Poly p = Grown(g, g.w, g.d, 0), wide = Grown(g, g.w, g.d, 13);
      bool ok = !plan::Meet(wide, middle);
      for (P2 q : p) ok = ok && q.x > 8 && q.z > 8 && q.x < kWide - 8 && q.z < kLong - 8;
      for (const Wing& o : wings) ok = ok && !plan::Meet(wide, Grown(o, o.w, o.d, 0));
      if (!ok) continue;
      area += g.w * g.d;
      wings.push_back(g);
    }
    if (wings.size() < 5 || area < 17500) return false;
    for (int t = 0; t < 4000; ++t) {
      Axis s;
      const bool side = r.Chance(.5), far = r.Chance(.5);
      const double along = r.Range(24, 326);
      s.at = side ? P2{far ? kWide - 16 : 16, along} : P2{along, far ? kLong - 16 : 16};
      s.turn = side ? (far ? kPi : 0) : (far ? -quarter : quarter); // away from the edge
      const Poly p = plan::Oblong(s.at, 17 + 12, 13 + 8, s.turn);
      bool ok = !plan::Meet(p, middle);
      for (const Wing& o : wings) ok = ok && !plan::Meet(p, Grown(o, o.w, o.d, 5));
      const double off = plan::Length(s.at - L.yard.at);
      if (!ok || off < 95 || off > 200) continue;
      L.start = s;
      for (const Wing& o : wings) held.push_back(Grown(o, o.w, o.d, .4));
      held.push_back(Round4(L.yard, -L.yardU - .45, -L.yardV - .45, L.yardU + .45, L.yardV + kYardWall + 7.85));
      held.push_back(Round4(L.yard, L.yardU, -5.65, L.yardU + kYardWall + 10.05, 5.65));
      held.push_back(Round4(L.yard, -L.yardU * .5 - 1.6, -L.yardV - 9.8, L.yardU * .1 + 13.7, -L.yardV));
      held.push_back(plan::Oblong(s.at, 17.6, 13.6, s.turn));
      return true;
    }
    return false;
  }

  // ---------------------------------------------------------------- the wings
  void Cut(Wing& g, double u0, double v0, double u1, double v1, int depth) {
    const double w = u1 - u0, d = v1 - v0, area = w * d, large = std::max(w, d), small = std::min(w, d);
    const bool hall = area < 420 && area > 170 && small > 11.5 && r.Chance(.24), lengthy = large / small > 2.3 && large < 34 && small > 5 && r.Chance(.6);
    if (depth > 0 && (hall || lengthy || large < 9.6 || (large < 13.8 && r.Chance(.5)))) {
      Leaf l;
      l.u0 = u0; l.v0 = v0; l.u1 = u1; l.v1 = v1;
      l.kind = hall ? Hall : lengthy ? Long : area < 52 ? Cabinet : large < 14 && small > 10.8 && r.Chance(.5) ? Round : r.Chance(.16) ? Casts : r.Chance(.12) ? Cases : Gallery;
      g.leaves.push_back(l);
      return;
    }
    const double least = 5.9;
    if (large < 2 * least) { Leaf l; l.u0 = u0; l.v0 = v0; l.u1 = u1; l.v1 = v1; l.kind = area < 52 ? Cabinet : Gallery; g.leaves.push_back(l); return; }
    const bool across = w > d ? !(w / d < 1.25 && r.Chance(.4) && d > 2 * least) : (d / w < 1.25 && r.Chance(.4) && w > 2 * least);
    if (across) { const double c = u0 + std::max(least, std::min(w - least, w * r.Range(.3, .7))); Cut(g, u0, v0, c, v1, depth + 1); Cut(g, c, v0, u1, v1, depth + 1); }
    else { const double c = v0 + std::max(least, std::min(d - least, d * r.Range(.3, .7))); Cut(g, u0, v0, u1, c, depth + 1); Cut(g, u0, c, u1, v1, depth + 1); }
  }
  struct Meeting { int a, b; bool u; /* the wall runs across U */ double at, from, to; };
  static std::vector<Meeting> Meetings(const Wing& g) {
    std::vector<Meeting> out;
    const int n = static_cast<int>(g.leaves.size());
    for (int a = 0; a < n; ++a) for (int b = 0; b < n; ++b) {
      const Leaf& p = g.leaves[static_cast<size_t>(a)], &q = g.leaves[static_cast<size_t>(b)];
      if (std::fabs(p.u1 - q.u0) < 1e-6) { const double f = std::max(p.v0, q.v0), t = std::min(p.v1, q.v1); if (t - f > 3.2) out.push_back({a, b, true, p.u1, f, t}); }
      if (std::fabs(p.v1 - q.v0) < 1e-6) { const double f = std::max(p.u0, q.u0), t = std::min(p.u1, q.u1); if (t - f > 3.2) out.push_back({a, b, false, p.v1, f, t}); }
    }
    return out;
  }
  /** From the wall of a leaf to the floor of its room, at a place along that wall: a round room stands back. -1: no door there. */
  static double Back(const Leaf& l, bool u, double along) {
    if (l.kind != Round) return kWallHalf;
    const double mid = u ? (l.v0 + l.v1) / 2 : (l.u0 + l.u1) / 2, deep = (u ? l.u1 - l.u0 : l.v1 - l.v0) / 2, rad = std::min(l.u1 - l.u0, l.v1 - l.v0) / 2 - kWallHalf, t = std::fabs(along - mid);
    if (t > .16 * rad) return -1;
    return deep - rad + .02;
  }
  struct Door { const Wing* g; int a, b; bool u; double at, along, w, back, on; };
  std::vector<Door> doors;

  bool LayWing(Wing& g, int number, int shutWanted) {
    // which rooms are shut: never two side by side, and all the others stay one
    const std::vector<Meeting> all = Meetings(g);
    const int n = static_cast<int>(g.leaves.size());
    std::vector<int> up(static_cast<size_t>(n));
    const auto Top = [&](int a) { while (up[static_cast<size_t>(a)] != a) a = up[static_cast<size_t>(a)]; return a; };
    const auto Clear = [&] { for (int k = 0; k < n; ++k) up[static_cast<size_t>(k)] = k; };
    const auto leaf = [&](int k) -> Leaf& { return g.leaves[static_cast<size_t>(k)]; };
    const auto One = [&] {
      Clear();
      for (const Meeting& m : all) if (!leaf(m.a).shut && !leaf(m.b).shut) up[static_cast<size_t>(Top(m.a))] = Top(m.b);
      int top = -1;
      for (int k = 0; k < n; ++k) if (!leaf(k).shut) { if (top < 0) top = Top(k); else if (Top(k) != top) return false; }
      return true;
    };
    int shut = 0;
    for (int t = 0; t < 200 && shut < shutWanted; ++t) {
      const int k = r.Int(n);
      Leaf& l = leaf(k);
      if (l.shut || l.kind == Hall || l.kind == Long || l.kind == Round || std::min(l.u1 - l.u0, l.v1 - l.v0) < 7 || l.Area() > 135) continue;
      bool ok = true;
      for (const Meeting& m : all) if ((m.a == k && leaf(m.b).shut) || (m.b == k && leaf(m.a).shut)) ok = false;
      if (!ok) continue;
      l.shut = true;
      if (!One()) { l.shut = false; continue; }
      ++shut;
    }
    if (!One() || shut < shutWanted) return false;
    // doorways in line, right through the wing
    std::vector<double> lines[2];
    for (int s = 0; s < 2; ++s) { const double half = (s ? g.w : g.d) / 2; for (double v = -half + r.Range(3, 7); v < half - 2; v += r.Range(8.5, 13)) lines[s].push_back(v); }
    Clear();
    std::vector<uint8_t> used(all.size(), 0);
    const auto Put = [&](size_t k, double along, double wide) {
      const Meeting& m = all[k];
      const double back = Back(leaf(m.a), m.u, along), on = Back(leaf(m.b), m.u, along);
      if (back < 0 || on < 0 || along - wide / 2 < m.from + .75 || along + wide / 2 > m.to - .75) return false;
      doors.push_back({&g, m.a, m.b, m.u, m.at, along, wide, back, on});
      used[k] = 1;
      up[static_cast<size_t>(Top(m.a))] = Top(m.b);
      leaf(m.a).next.push_back(m.b);
      leaf(m.b).next.push_back(m.a);
      return true;
    };
    const auto Wide = [&](const Meeting& m) { const bool big = leaf(m.a).kind == Hall || leaf(m.b).kind == Hall || leaf(m.a).kind == Long || leaf(m.b).kind == Long; return big ? r.Range(1.9, 2.6) : leaf(m.a).kind == Cabinet || leaf(m.b).kind == Cabinet ? r.Range(1.25, 1.7) : r.Range(1.6, 2.1); };
    const auto Middle = [&](const Meeting& m) { // where a round room lets one in, or somewhere along it
      for (int e : {m.a, m.b}) if (leaf(e).kind == Round) return m.u ? (leaf(e).v0 + leaf(e).v1) / 2 : (leaf(e).u0 + leaf(e).u1) / 2;
      return (m.from + m.to) / 2 + (m.to - m.from - 3.6) * r.Range(-.5, .5) * .8;
    };
    for (size_t k = 0; k < all.size(); ++k) {
      const Meeting& m = all[k];
      if (leaf(m.a).shut || leaf(m.b).shut) continue;
      if (leaf(m.a).kind == Round || leaf(m.b).kind == Round) { if (r.Chance(.8)) Put(k, Middle(m), Wide(m)); continue; }
      for (double v : lines[m.u ? 0 : 1]) if (!used[k] && r.Chance(.86)) Put(k, v, Wide(m));
    }
    const auto Order = [&] { std::vector<size_t> o(all.size()); for (size_t k = 0; k < o.size(); ++k) o[k] = k; for (size_t k = o.size(); k > 1; --k) std::swap(o[k - 1], o[static_cast<size_t>(r.Int(static_cast<int>(k)))]); return o; };
    const auto More = [&](size_t k) { const Meeting& m = all[k]; for (int t = 0; t < 12; ++t) { const double wide = t > 6 ? 1.3 : Wide(m); if (Put(k, Middle(m), wide)) return true; } return false; };
    for (size_t k : Order()) { const Meeting& m = all[k]; if (!used[k] && !leaf(m.a).shut && !leaf(m.b).shut && Top(m.a) != Top(m.b)) More(k); }
    for (size_t k : Order()) { const Meeting& m = all[k]; if (!used[k] && !leaf(m.a).shut && !leaf(m.b).shut && (leaf(m.a).next.size() < 2 || leaf(m.b).next.size() < 2)) More(k); }
    int top = -1;
    for (int k = 0; k < n; ++k) if (!leaf(k).shut) { if (top < 0) top = Top(k); else if (Top(k) != top) return false; }

    static const int palette[6][3] = {{0, 4, 3}, {1, 3, 4}, {2, 4, 0}, {3, 1, 5}, {5, 2, 4}, {4, 0, 1}};
    const int* own = palette[(number + static_cast<int>(L.seed % 6)) % 6];
    for (Leaf& l : g.leaves) {
      Room o;
      o.at = g.At((l.u0 + l.u1) / 2, (l.v0 + l.v1) / 2);
      o.turn = g.turn;
      o.w = l.u1 - l.u0 - 2 * kWallHalf;
      o.d = l.v1 - l.v0 - 2 * kWallHalf;
      o.kind = l.shut ? Shut : l.kind;
      o.wing = number;
      o.tone = own[r.Chance(.5) ? 0 : 1 + r.Int(2)];
      o.dim = !l.shut && l.kind != Hall && r.Chance(.14);
      o.doors = static_cast<int>(l.next.size());
      if (l.kind == Round && !l.shut) {
        const double rad = std::min(o.w, o.d) / 2;
        o.w = o.d = 2 * rad;
        o.shape = K.Lay(plan::Regular(o.at, rad, 12, g.turn), Round, 0, HighOf(Round));
      } else { const Lot lot = Lot::Round(o.at, o.w + 2 * kit::kHalfWall, o.d + 2 * kit::kHalfWall, g.turn); o.shape = K.rooms[static_cast<size_t>(K.AddRoom(lot, o.kind, 0, HighOf(o.kind)))].shape; }
      l.room = static_cast<int>(L.rooms.size());
      L.rooms.push_back(o);
    }
    return true;
  }
  void LayDoors() {
    for (const Door& d : doors) {
      const P2 n = d.u ? d.g->U() : d.g->V();
      const P2 c = d.u ? d.g->At(d.at, d.along) : d.g->At(d.along, d.at), a = c - n * d.back, b = c + n * d.on;
      kit::Gap o;
      o.a = a; o.b = b; o.n = n; o.w = d.w;
      const int ka = d.g->leaves[static_cast<size_t>(d.a)].kind, kb = d.g->leaves[static_cast<size_t>(d.b)].kind;
      o.shape = K.Lay(plan::Strip(a, b, d.w), Doorway, 0, (ka == Hall || ka == Long) && (kb == Hall || kb == Long) ? 3.3 : HighOf(Doorway));
      K.gaps.push_back(o);
    }
  }
  /** Walls that stand in the large rooms, so that not all of one is seen from its doorway, and there is more to hang on. */
  void Islands() {
    for (const Room& o : L.rooms) {
      if (o.wing < 0) continue;
      const bool along = o.w > o.d;
      const double large = std::max(o.w, o.d), small = std::min(o.w, o.d);
      const auto fill = [&](double a, double b, double len, bool across) {
        const P2 q = along ? o.At(a, b) : o.At(b, a);
        const Poly p = plan::Oblong(q, len, .4, o.turn + ((along != across) ? 0 : kPi / 2));
        for (const kit::Gap& g : K.gaps) if (plan::Meet(p, plan::Strip(g.a - g.n * 2.4, g.b + g.n * 2.4, g.w + .5))) return;
        for (const Poly& k : K.kept) if (plan::Meet(p, k)) return;
        K.Fill(p, 0);
      };
      if (o.kind == Hall && r.Chance(.72)) {
        const int n = large > 17 ? 2 : 1;
        for (int k = 0; k < n; ++k) { const double a = n == 1 ? r.Range(-1, 1) : (k ? 1 : -1) * large * r.Range(.17, .23), b = r.Range(-.8, .8), len = std::min(small - 5.6, r.Range(4.6, 6.6)); fill(a, b, len, true); }
      } else if (o.kind == Long && large > 15 && r.Chance(.7)) {
        double side = r.Chance(.5) ? 1 : -1;
        for (double a = -large / 2 + r.Range(4.6, 6.4); a < large / 2 - 4; a += r.Range(5.4, 7.6), side = -side) fill(a, side * (small / 2 - (small - 2.5) / 2 + .02), small - 2.5 + .04, true);
      }
    }
  }
  bool WingMouths(const Wing& g) {
    int count = 0;
    for (int s = 0; s < 4; ++s) {
      const bool u = s < 2;
      const double edge = (s % 2 ? 1 : -1) * (u ? g.w : g.d) / 2;
      std::vector<const Leaf*> at;
      for (const Leaf& l : g.leaves) if (!l.shut && l.kind != Round && std::fabs((u ? (s % 2 ? l.u1 : l.u0) : (s % 2 ? l.v1 : l.v0)) - edge) < 1e-6) at.push_back(&l);
      for (size_t k = at.size(); k > 1; --k) std::swap(at[k - 1], at[static_cast<size_t>(r.Int(static_cast<int>(k)))]);
      const size_t most = std::min<size_t>(at.size(), (u ? g.d : g.w) > 58 ? 3 : 2);
      for (size_t k = 0; k < most; ++k) {
        const Leaf& l = *at[k];
        const double a = u ? l.v0 : l.u0, b = u ? l.v1 : l.u1, wide = r.Range(1.9, 2.5), t = r.Range(a + 1.1 + wide / 2, b - 1.1 - wide / 2);
        const P2 out = (u ? g.U() : g.V()) * (s % 2 ? 1.0 : -1.0);
        mouths.push_back({u ? g.At(edge, t) : g.At(t, edge), out, wide, false});
        ++count;
      }
    }
    return count > 4;
  }

  // ---------------------------------------------------------------- the middle
  void Middle() {
    const double u = L.yardU, v = L.yardV;
    K.Lay(Round4(L.yard, -u, -v, u, v), Yard, 0, HighOf(Yard));
    // the way on
    const double g = r.Range(-.48, .08) * u;
    L.gate = L.yard.At(g, -v);
    L.bend = L.yard.At(g, -v - 8);
    L.end = L.yard.At(g + 12, -v - 8);
    K.Lay(plan::Strip(L.gate + L.yard.V() * .02, L.bend, 2.2, 0), Out, 0, HighOf(Out));
    K.Lay(plan::Strip(L.bend, L.end, 2.2, 1.1), Out, 0, HighOf(Out));
    const auto Beside = [&](double u0, double v0, double u1, double v1) {
      Room o;
      o.at = L.yard.At((u0 + u1) / 2, (v0 + v1) / 2);
      o.turn = L.yard.turn;
      o.w = u1 - u0; o.d = v1 - v0;
      o.kind = Glass;
      o.wing = -2;
      o.tone = 4;
      o.shape = K.Lay(Round4(L.yard, u0, v0, u1, v1), Glass, 0, HighOf(Glass));
      L.rooms.push_back(o);
      return static_cast<int>(L.rooms.size()) - 1;
    };
    L.glass = Beside(-u, v + kYardWall, u, v + kYardWall + 7.4);
    L.panes.push_back({L.yard.At(-u + 1.2, v + kYardWall / 2), L.yard.At(u - 1.2, v + kYardWall / 2), L.yard.V() * -1});
    Beside(u + kYardWall, -5.2, u + kYardWall + 9.6, 5.2);
    L.panes.push_back({L.yard.At(u + kYardWall / 2, -3.6), L.yard.At(u + kYardWall / 2, 3.6), L.yard.U() * -1});
    // whole panes are open floor nowhere: a wall that one sees through
    mouths.push_back({L.yard.At(-u - kit::kHalfWall, v + kYardWall + r.Range(2.2, 5.2)), L.yard.U() * -1, 2.4, true});
    mouths.push_back({L.yard.At(u + kit::kHalfWall, v + kYardWall + r.Range(2.6, 4.8)), L.yard.U(), 2.4, false});
    mouths.push_back({L.yard.At(r.Range(-.55, .55) * u, v + kYardWall + 7.4 + kit::kHalfWall), L.yard.V(), 2.2, false});
    mouths.push_back({L.yard.At(u + kYardWall + 9.6 + kit::kHalfWall, r.Range(-3, 3)), L.yard.U(), 2.0, true});
    mouths.push_back({L.yard.At(u + kYardWall + r.Range(3.4, 7), -5.2 - kit::kHalfWall), L.yard.V() * -1, 2.0, false});
  }
  void Begin() {
    const Axis& s = L.start;
    Room o;
    static_cast<Axis&>(o) = s;
    o.w = 17; o.d = 13;
    o.kind = Start;
    o.wing = -3;
    o.shape = K.Lay(Round4(s, -8.5, -6.5, 8.5, 6.5), Start, 0, HighOf(Start));
    L.rooms.push_back(o);
    mouths.insert(mouths.begin(), {s.At(8.5 + kit::kHalfWall, r.Range(-4, 4)), s.U(), 2.6, true});
    const double e = r.Chance(.5) ? 1 : -1;
    mouths.push_back({s.At(r.Range(0, 6), e * (6.5 + kit::kHalfWall)), s.V() * e, 2.2, false});
  }

  bool Lay() {
    if (!Place()) return false;
    for (Wing& g : wings) Cut(g, -g.w / 2, -g.d / 2, g.w / 2, g.d / 2, 0);
    const int shut = 14, each = shut / static_cast<int>(wings.size());
    int left = shut - each * static_cast<int>(wings.size());
    for (size_t k = 0; k < wings.size(); ++k) if (!LayWing(wings[k], static_cast<int>(k), each + (left-- > 0 ? 1 : 0))) return false;
    LayDoors();
    Begin();
    Middle();
    for (const Wing& g : wings) if (!WingMouths(g)) return false;
    const double wide = r.Range(2.9, 3.3), step = r.Range(9.0, 10.0);
    const double way = r.Chance(.5) ? 1 : -1, turn = way * r.Range(.08, .4);
    kit::Net net(r, kWide, kLong, turn, step, wide, 6, held);
    if (!kit::Connect(K, net, mouths, 20, wide, Passage, HighOf(Passage), [&](P2 a, P2 b, double w) { L.ways.push_back({a, b, w}); })) return false;
    for (size_t k = 0; k < L.ways.size(); ++k) for (bool again = true; again;) { // their runners, one over the other where they cross
      again = false;
      for (size_t i = 0; i < k && !again; ++i) again = L.ways[i].lies == L.ways[k].lies && plan::SegmentsDistance(L.ways[i].a, L.ways[i].b, L.ways[k].a, L.ways[k].b) < 1.6;
      if (again) ++L.ways[k].lies;
    }
    net.Rooms(.66, {{2, 2}, {2, 1}, {1, 2}, {1, 1}}, [&](const Lot& l) {
      Room o;
      o.at = l.Mid(); o.turn = l.turn;
      o.w = l.W() - 2 * kit::kHalfWall; o.d = l.D() - 2 * kit::kHalfWall;
      o.kind = l.W() * l.D() > 110 ? (r.Chance(.5) ? Gallery : Casts) : r.Chance(.5) ? Cabinet : r.Chance(.5) ? Store : Staff;
      o.tone = r.Int(kTones);
      o.dim = r.Chance(.2);
      const int made = K.AddRoom(l, o.kind, 0, HighOf(o.kind));
      o.shape = K.rooms[static_cast<size_t>(made)].shape;
      L.rooms.push_back(o);
    });
    Islands();
    K.stays = ByHand;
    K.Abut();
    K.Join(Doorway, 2.5, [](const kit::Space& a, const kit::Space& b, const kit::Kit&) {
      if (ByHand(a.kind) || ByHand(b.kind)) return kit::Rule{-1, 0, 1, 1};
      const bool ways = a.kind == Passage || b.kind == Passage;
      return ways ? kit::Rule{1, .5, 1.1, 1.6} : kit::Rule{1.3, .6, 1.1, 1.4};
    });
    can = K.Passable();
    const std::vector<float> walk = K.Walk(mouths[0].Front(), can, 5000);
    const auto steps = [&](P2 q) { const int c = K.NearCell(q, can); return c < 0 ? 1e9 : static_cast<double>(walk[static_cast<size_t>(c)]); };
    for (const Mouth& m : mouths) if (m.node >= 0 && steps(m.Front()) > 4900) return false;
    if (!Rooms(steps)) return false;
    L.walk = steps(L.rooms[static_cast<size_t>(L.glass)].at);
    if (L.walk > 420) return false;
    F.Begin();
    if (!Hooks() || !Pictures(steps)) return false;
    Furnish();
    std::vector<P2> need{mouths[0].Front()};
    for (const Mouth& m : mouths) if (m.node >= 0) need.push_back(m.Front());
    for (const Hook& h : L.hooks) if (L.rooms[static_cast<size_t>(h.room)].kind != Shut) need.push_back(h.at + h.n * 1.1);
    for (const Picture& p : L.pictures) if (p.view.room >= 0 && L.rooms[static_cast<size_t>(p.view.room)].kind != Shut) need.push_back(p.view.at);
    if (!F.ClearWays(need, need.size(), -1)) return false;
    Lamps();
    M.Group();
    return true;
  }
  /** Rooms that were filled in again are none. */
  template <class Fn> bool Rooms(Fn steps) {
    std::vector<Room> all;
    const int glass = L.rooms[static_cast<size_t>(L.glass)].shape;
    int open = 0;
    for (const Room& o : L.rooms) {
      if (M.shapes[static_cast<size_t>(o.shape)].solid) continue;
      if (o.shape == glass) L.glass = static_cast<int>(all.size());
      if (o.kind == Shut) L.shut.push_back(static_cast<int>(all.size()));
      else if (o.kind != Start && steps(o.at) > 4900 && steps(o.At(o.w / 2 - 1, 0)) > 4900 && steps(o.At(0, o.d / 2 - 1)) > 4900) return false;
      else ++open;
      all.push_back(o);
    }
    L.rooms.swap(all);
    L.roomOf.assign(M.shapes.size(), -1);
    for (size_t k = 0; k < L.rooms.size(); ++k) L.roomOf[static_cast<size_t>(L.rooms[k].shape)] = static_cast<int>(k);
    return open > 150 && L.shut.size() == 14;
  }

  // ---------------------------------------------------------------- hooks and pictures
  const Room& RoomOf(int k) const { return L.rooms[static_cast<size_t>(k)]; }
  bool Hooks() {
    std::vector<Hook> all;
    for (const plan::Side& s : M.sides) {
      const int room = L.roomOf[static_cast<size_t>(s.shape)];
      if (room < 0 || s.y0 > 0 || Glazed(L, s)) continue;
      const Room& o = RoomOf(room);
      if (o.kind == Store || o.kind == Staff || o.kind == Start || o.kind == Cases) continue;
      const double l = plan::Length(s.b - s.a);
      if (l < 2.9) continue;
      const P2 e = plan::Unit(s.b - s.a);
      const int n = std::max(1, static_cast<int>(l / (o.kind == Glass ? 6.2 : 4.3)));
      for (int k = 0; k < n; ++k) {
        const P2 q = s.a + e * (l * (k + .5) / n);
        bool ok = F.Flush(q, s.n, 1.15);
        for (const Hook& h : all) ok = ok && (h.room != room || plan::Length(h.at - q) > 2.5);
        for (double t : {.5, 1.0, 1.5, 2.0}) ok = ok && M.FloorAt(q + s.n * t) == s.shape;
        if (ok) all.push_back({q, s.n, room, false});
      }
    }
    // so many of them in each room
    for (size_t k = all.size(); k > 1; --k) std::swap(all[k - 1], all[static_cast<size_t>(r.Int(static_cast<int>(k)))]);
    std::vector<int> left(L.rooms.size(), 0);
    for (size_t k = 0; k < left.size(); ++k) {
      static const int some[6] = {0, 1, 1, 1, 2, 2}, few[6] = {0, 0, 0, 0, 1, 1};
      const int kind = L.rooms[k].kind;
      left[k] = kind == Shut ? 6 : kind == Glass ? 9 : kind == Hall ? 3 + r.Int(3) : kind == Long ? 2 + r.Int(3) : kind == Round ? 1 + r.Int(2) : kind == Gallery ? some[r.Int(6)] : few[r.Int(6)];
    }
    for (const Hook& h : all) if (left[static_cast<size_t>(h.room)]-- > 0) L.hooks.push_back(h);
    return L.hooks.size() > 200;
  }
  /** Where one sees most of a room from: across it, and gladly through its doorways and at what hangs there. */
  bool Best(int room, View* out, const std::vector<View>& taken) {
    const Room& o = RoomOf(room);
    double most = -1e9;
    for (int k = 0; k < 130; ++k) {
      const P2 in{r.Range(-.5, .5) * (o.w - 1.9), r.Range(-.5, .5) * (o.d - 1.9)}, q = o.At(in.x, in.z);
      if (M.FloorAt(q) != o.shape || M.Clear(q, 1.2) < .95) continue;
      bool ok = F.Stands(plan::Regular(q, .62, 6, 0), o.shape);
      for (const Hook& h : L.hooks) if (h.room == room) { const P2 e = q - h.at; const double s = Dot(e, h.n); ok = ok && !(s < 1.9 && s > 0 && std::fabs(Dot(e, Right(h.n))) < 1.3); }
      for (const View& v : taken) ok = ok && plan::Length(v.at - q) > 1.6;
      if (!ok) continue;
      const double yaw = r.Range(-kPi, kPi);
      const P2 f = plan::Facing(yaw);
      double score = std::min(18.0, M.Ray(q, f, 24)) * .35;
      for (double a : {-.6, -.3, .3, .6}) { const double d = M.Ray(q, plan::Facing(yaw + a), 24); score += std::min(d, 14.0) * .12 - (d < 1.8 ? 2.5 : 0); }
      for (const Hook& h : L.hooks) { const P2 e = h.at - q; const double l = plan::Length(e); if (l < 14 && l > 2 && Dot(e, f) > .8 * l && Dot(e, h.n) < -.35 * l && M.Sees(q, h.at + h.n * .1)) score += l < 9 ? 1.1 : .5; }
      if (score > most) { most = score; out->at = q; out->yaw = yaw; out->room = room; }
    }
    return most > -1e8;
  }
  template <class Fn> bool Pictures(Fn steps) {
    // the first of the shut rooms has the picture of the second, and nothing else has; both far from where one begins
    std::vector<int>& shut = L.shut;
    for (size_t k = shut.size(); k > 1; --k) std::swap(shut[k - 1], shut[static_cast<size_t>(r.Int(static_cast<int>(k)))]);
    const auto count = [&](int room) { int n = 0; for (const Hook& h : L.hooks) n += h.room == room; return n; };
    for (int k : shut) if (count(k) < 3) return false;
    { // the studio is the one with the most room on its walls
      size_t best = 1;
      for (size_t k = 1; k < shut.size(); ++k) if (count(shut[k]) > count(shut[best])) best = k;
      std::swap(shut[1], shut[best]);
      if (count(shut[1]) < 5) return false;
    }
    std::vector<View> views;
    std::vector<std::vector<View>> taken(L.rooms.size());
    const auto add = [&](int room, int hook, bool mural) {
      Picture p;
      if (!Best(room, &p.view, taken[static_cast<size_t>(room)])) return false;
      taken[static_cast<size_t>(room)].push_back(p.view);
      F.Hold(plan::Regular(p.view.at, .95, 8, 0));
      F.Hold(plan::Strip(p.view.at, p.view.at + plan::Facing(p.view.yaw) * 2.2, 1.0));
      p.home = hook;
      p.mural = mural;
      p.frame = r.Int(5);
      if (mural) L.hooks[static_cast<size_t>(hook)].mural = true;
      L.pictures.push_back(p);
      return true;
    };
    for (const Hook& h : L.hooks) F.Hold(plan::Strip(h.at + h.n * .02, h.at + h.n * 2.1, 2.0));
    std::vector<uint8_t> full(L.hooks.size(), 0), shown(L.rooms.size(), 0);
    const auto mix = [&](std::vector<int>& v) { for (size_t k = v.size(); k > 1; --k) std::swap(v[k - 1], v[static_cast<size_t>(r.Int(static_cast<int>(k)))]); };
    const auto free = [&](int room) { std::vector<int> v; for (size_t k = 0; k < L.hooks.size(); ++k) if (L.hooks[k].room == room && !full[k]) v.push_back(static_cast<int>(k)); mix(v); return v; };
    std::vector<int> open, far;
    for (size_t k = 0; k < L.rooms.size(); ++k) { const Room& o = L.rooms[k]; if (o.kind != Shut && o.kind != Start && o.kind != Staff) open.push_back(static_cast<int>(k)); }
    mix(open);
    // out of every shut room, painted on its wall, into a large one
    size_t next = 0;
    const auto large = [&](int k) { const Room& o = RoomOf(k); return o.w * o.d > 60 && o.kind != Glass; };
    const auto nextOpen = [&](P2 from, double apart) { // one that is not shown yet, some way off
      for (size_t t = 0; t < open.size(); ++t) { const int k = open[(next + t) % open.size()]; if (!shown[static_cast<size_t>(k)] && large(k) && plan::Length(RoomOf(k).at - from) > apart) { next += t + 1; return k; } }
      return -1;
    };
    for (int k : shut) {
      const std::vector<int> v = free(k);
      const int to = nextOpen(RoomOf(k).at, 45);
      if (v.empty() || to < 0 || !add(to, v[0], true)) return false;
      full[static_cast<size_t>(v[0])] = 1;
      shown[static_cast<size_t>(to)] = 1;
    }
    // some more of those where one walks
    std::vector<int> walls;
    for (size_t k = 0; k < L.hooks.size(); ++k) if (!full[k] && RoomOf(L.hooks[k].room).kind != Shut && RoomOf(L.hooks[k].room).kind != Glass) walls.push_back(static_cast<int>(k));
    mix(walls);
    size_t wall = 0;
    for (int n = 0; n < 9 && wall < walls.size(); ++wall) {
      const int h = walls[wall], to = nextOpen(L.hooks[static_cast<size_t>(h)].at, 60);
      if (to < 0 || !add(to, h, true)) continue;
      full[static_cast<size_t>(h)] = 1; shown[static_cast<size_t>(to)] = 1; ++n;
    }
    // the pictures of the shut rooms: the studio's in the first of them, two others in two others, the rest where one walks
    const auto hang = [&](int room, int hook) { if (!add(room, hook, false)) return false; full[static_cast<size_t>(hook)] = 1; shown[static_cast<size_t>(room)] = 1; return true; };
    for (size_t k = 0; k < shut.size(); ++k) {
      const int in = k == 1 ? 0 : k == 4 ? 3 : k == 6 ? 5 : -1;
      if (in >= 0) { const std::vector<int> v = free(shut[static_cast<size_t>(in)]); if (v.empty() || !hang(shut[k], v[0])) return false; continue; }
      bool done = false;
      for (; wall < walls.size() && !done; ++wall) {
        const Hook& h = L.hooks[static_cast<size_t>(walls[wall])];
        const double s = steps(h.at + h.n * 1.1);
        if (full[static_cast<size_t>(walls[wall])] || (k == 0 && (s < 150 || s > 900)) || plan::Length(RoomOf(shut[k]).at - h.at) < 40) continue;
        done = hang(shut[k], walls[wall]);
      }
      if (!done) return false;
    }
    // and all the others
    const auto room = [&](int k) { for (int t = 0; t < 40; ++t) { const int to = open[static_cast<size_t>(r.Int(static_cast<int>(open.size())))]; if (!shown[static_cast<size_t>(to)] && plan::Length(RoomOf(to).at - L.hooks[static_cast<size_t>(k)].at) > 35) return to; } return -1; };
    for (int k : shut) { // something hangs in each of the shut ones, but never more than leaves two hooks free
      std::vector<int> v = free(k);
      for (size_t n = 0; n + 2 < v.size() && n < 2; ++n) { const int to = room(v[n]); if (to >= 0) hang(to, v[n]); }
    }
    { // in the long gallery all but two of the hooks have something
      std::vector<int> v = free(L.glass);
      for (size_t n = 0; n + 2 < v.size(); ++n) { const int to = room(v[n]); if (to >= 0) hang(to, v[n]); }
    }
    for (; wall < walls.size() && L.pictures.size() < 140; ++wall) { if (full[static_cast<size_t>(walls[wall])]) continue; const int to = room(walls[wall]); if (to >= 0) hang(to, walls[wall]); }
    int down = 0;
    for (const Picture& p : L.pictures) down += !p.mural;
    if (down < 70) return false;
    // the canvas, its face to the wall, in the studio
    const std::vector<int> v = free(shut[1]);
    if (v.empty()) return false;
    Picture c;
    c.home = v[0];
    c.frame = 5;
    L.pictures.push_back(c);
    return true;
  }

  // ---------------------------------------------------------------- what stands about
  int ShapeAt(P2 q) const { return K.Open(q); }
  bool Put(int kind, P2 q, double turn, double w, double d, double h) { const int s = ShapeAt(q); return s >= 0 && F.Put(kind, q, turn, w, d, h, s); }
  void Furnish() {
    { // the yard: benches, bare trees, a basin; all of it clear of the panes and the gate
      const Axis& y = L.yard;
      F.Hold(Round4(y, -L.yardU, L.yardV - 2.6, L.yardU, L.yardV));
      F.Hold(Round4(y, L.yardU - 2.6, -5, L.yardU, 5));
      F.Hold(plan::Strip(L.gate, L.gate + y.V() * 9, 2.2));
      const auto spot = [&](double u0, double u1, double v0, double v1) { const P2 e{r.Range(u0, u1), r.Range(v0, v1)}; return y.At(e.x, e.z); };
      Put(Urn, spot(1, 4, -2, 1), y.turn, 2.6, 2.6, .9);
      for (int k = 0; k < 9; ++k) { const P2 q = spot(-.85 * L.yardU, .85 * L.yardU, -.8 * L.yardV, .7 * L.yardV); Put(Tree, q, r.Range(0, 6), .5, .5, 5.5); }
      for (int k = 0; k < 6; ++k) { const P2 q = spot(-.8 * L.yardU, .8 * L.yardU, -.85 * L.yardV, .7 * L.yardV); Put(metro::Bench, q, y.turn + kPi / 2 * r.Int(4), 1.9, .5, .46); }
    }
    for (size_t k = 0; k < L.rooms.size(); ++k) Inside(static_cast<int>(k));
    for (const Walk& w : L.ways) {
      const double l = plan::Length(w.b - w.a);
      const P2 e = plan::Unit(w.b - w.a);
      for (double t = r.Range(3, 12); t < l - 2; t += r.Range(8, 20)) {
        const double side = r.Chance(.5) ? 1 : -1;
        struct Of { int kind; double w, d, h; };
        static const Of what[] = {{Pedestal, .55, .55, 1.75}, {metro::Bench, 1.9, .5, .46}, {Radiator, 1.4, .24, .85}, {TallCase, 1.3, .45, 2.0}, {Pedestal, .55, .55, 1.75}, {Radiator, 1.4, .24, .85}, {Chair, .5, .5, .92}, {Urn, .6, .6, 1.2}, {TallCrate, 1.5, .45, 1.9}};
        const Of& o = what[r.Int(9)];
        const P2 q = w.a + e * t + plan::Left(e) * (side * (w.w / 2 - o.d / 2 - .02));
        const int s = ShapeAt(q);
        if (s < 0 || M.shapes[static_cast<size_t>(s)].kind != Passage || !F.Flush(q + plan::Left(e) * (side * (o.d / 2 + .02)), plan::Left(e) * -side, o.w / 2 + .15)) continue;
        F.Put(o.kind, q, std::atan2(e.z, e.x) + (side > 0 ? 0 : kPi), o.w, o.d, o.h, s);
      }
    }
  }
  void Inside(int number) {
    const Room& o = RoomOf(number);
    // (what is drawn at random stands in braces: there one is drawn after the other, whatever the compiler)
    struct It { int kind; double u, v, turn, w, d, h; };
    struct By { int kind; double w, d, h; };
    const auto at = [&](const It& i) { return F.Put(i.kind, o.At(i.u, i.v), o.turn + i.turn, i.w, i.d, i.h, o.shape); };
    const auto against = [&](const By& i) { return F.Against(i.kind, i.w, i.d, i.h, o.shape); };
    const bool along = o.w > o.d;
    const double turn = along ? 0 : kPi / 2, large = std::max(o.w, o.d), small = std::min(o.w, o.d);
    const auto down = [&](const It& i) { return along ? at(i) : at({i.kind, i.v, i.u, kPi / 2 + i.turn, i.w, i.d, i.h}); };
    const bool studio = L.shut.size() > 1 && number == L.shut[1];
    switch (o.kind) {
    case Hall: {
      if (r.Chance(.55)) for (double a : {-large * .3, large * .3}) down({Settee, a, 0, 0, 2.4, 1.2, .46});
      else for (int k = 0; k < 4; ++k) down({Statue, r.Range(-.4, .4) * large, r.Range(-.3, .3) * small, r.Range(0, 6), 1.0, 1.0, 2.5});
      for (int k = 0; k < 2; ++k) against({Chair, .5, .5, .92});
      against({PlanBoard, 1.5, .4, 1.9});
      against({Radiator, 1.6, .24, .85});
      break;
    }
    case Long:
      for (double a = -large / 2 + 3; a < large / 2 - 2; a += r.Range(4.5, 7)) { if (r.Chance(.4)) down({Settee, a, 0, 0, 1.9, .62, .46}); else if (r.Chance(.6)) down({Pedestal, a, (r.Chance(.5) ? 1 : -1) * (small / 2 - .5), 0, .55, .55, 1.75}); }
      against({Chair, .5, .5, .92});
      break;
    case Round:
      if (r.Chance(.7)) at({Statue, 0, 0, r.Range(0, 6), 1.3, 1.3, 3.1}); else at({Settee, 0, 0, 0, 2.2, 2.2, .46});
      for (int k = 0; k < 4; ++k) against({Pedestal, .5, .5, 1.7});
      break;
    case Casts: {
      const int nu = std::max(2, static_cast<int>(o.w / 2.6)), nv = std::max(2, static_cast<int>(o.d / 2.6));
      for (int j = 0; j < nv; ++j) for (int i = 0; i < nu; ++i) {
        const double u = -o.w / 2 + o.w * (i + .5) / nu, v = -o.d / 2 + o.d * (j + .5) / nv;
        const int t = r.Int(9);
        if (t < 4) at({Pedestal, u, v, r.Range(0, 6), .55, .55, r.Range(1.6, 1.85)}); else if (t < 6) at({Statue, u, v, r.Range(0, 6), .9, .9, 2.4}); else if (t == 6) at({Urn, u, v, 0, .6, .6, 1.2});
      }
      against({Chair, .5, .5, .92});
      break;
    }
    case Cases:
      for (double a = -large / 2 + 2; a < large / 2 - 1.4; a += 2.5) for (double b : {-small / 4, small / 4}) if (r.Chance(.86) && (small > 6 || b < 0)) down({TableCase, a, small > 6 ? b : 0, 0, 1.7, .8, 1.05});
      for (int k = 0; k < 7; ++k) against({TallCase, r.Range(1.2, 1.7), .48, 2.1});
      break;
    case Gallery:
      if (r.Chance(.62)) down({Settee, r.Range(-.12, .12) * large, 0, r.Chance(.3) ? kPi / 2 : 0, 1.9, .7, .46});
      else if (r.Chance(.5)) at({Pedestal, r.Range(-1, 1), r.Range(-1, 1), r.Range(0, 6), .55, .55, 1.75});
      if (r.Chance(.5)) against({Chair, .5, .5, .92});
      if (r.Chance(.5)) against({Radiator, 1.4, .24, .85});
      if (r.Chance(.3)) against({Pedestal, .5, .5, 1.7});
      if (r.Chance(.14)) { against({TallCrate, 1.9, .5, 2.2}); against({Steps, .6, .9, 1.8}); }
      if (r.Chance(.12)) against({PlanBoard, 1.3, .4, 1.9});
      break;
    case Cabinet:
      if (r.Chance(.4)) at({TableCase, 0, 0, along ? 0 : kPi / 2, 1.3, .7, 1.05}); else if (r.Chance(.5)) at({Pedestal, 0, 0, r.Range(0, 6), .5, .5, 1.7});
      if (r.Chance(.5)) against({Chair, .5, .5, .92});
      if (r.Chance(.35)) against({TallCase, 1.2, .45, 2.0});
      break;
    case Glass:
      for (double a = -large / 2 + 4; a < large / 2 - 3; a += r.Range(5, 7)) down({Settee, a, r.Range(-.3, .3), 0, 1.9, .7, .46});
      for (int k = 0; k < 2; ++k) against({Chair, .5, .5, .92});
      break;
    case Store: case Start: {
      const int n = o.kind == Start ? 13 : 6;
      for (int k = 0; k < n; ++k) { const int t = r.Int(5); if (t < 2) against({TallCrate, r.Range(1.4, 2.2), .5, r.Range(1.6, 2.4)}); else if (t == 2) against({Rack, 2.4, .95, 2.4}); else if (t == 3) against({metro::Shelf, 1.8, .5, 2.0}); else against({Frames, 1.6, .5, 1.5}); }
      for (int k = 0; k < n; ++k) { const double u = r.Range(-.4, .4) * o.w, v = r.Range(-.4, .4) * o.d; const int t = r.Int(5); if (t < 2) at({metro::Crate, u, v, r.Range(-.2, .2), r.Range(.8, 1.4), r.Range(.7, 1.0), r.Range(.6, 1.1)}); else if (t == 2) at({TallCrate, u, v, kPi / 2 * r.Int(2), 2.0, .55, 2.0}); else if (t == 3) at({Dolly, u, v, r.Range(0, 3), 1.2, .7, .95}); else at({Rack, u, v, kPi / 2 * r.Int(2), 2.4, .95, 2.4}); }
      break;
    }
    case Staff:
      against({metro::Desk, 1.5, .75, .75}); against({metro::Locker, 1.5, .5, 1.85}); against({metro::Cabinet, .9, .45, 1.85}); against({metro::Table, 1.2, .7, .75}); against({Chair, .5, .5, .92}); against({Chair, .5, .5, .92}); against({Radiator, 1.4, .24, .85}); against({metro::Shelf, 1.5, .4, 1.9});
      at({metro::Table, r.Range(-.8, .8), r.Range(-.8, .8), 0, 1.4, .8, .75});
      break;
    case Shut:
      if (studio) {
        for (int k = 0; k < 3; ++k) at({Easel, r.Range(-.34, .34) * o.w, r.Range(-.34, .34) * o.d, r.Range(0, 6), .8, .8, 2.0});
        against({PaintTable, 1.6, .7, .9}); against({PaintTable, 1.4, .6, .9}); against({Frames, 1.6, .5, 1.5}); against({Rack, 2.4, .95, 2.4}); against({Steps, .6, .9, 1.8}); against({metro::Shelf, 1.6, .4, 1.9});
      } else {
        const int t = r.Int(4);
        if (t == 0) at({Statue, 0, 0, r.Range(0, 6), 1.0, 1.0, 2.5}); else if (t == 1) for (int k = 0; k < 6; ++k) at({Chair, r.Range(-.4, .4) * o.w, r.Range(-.4, .4) * o.d, r.Range(0, 6), .5, .5, .92});
        else if (t == 2) at({Settee, 0, 0, turn, 1.9, .7, .46}); else for (int k = 0; k < 4; ++k) at({TallCrate, r.Range(-.4, .4) * o.w, r.Range(-.4, .4) * o.d, kPi / 2 * r.Int(2), 1.8, .5, 2.0});
        if (r.Chance(.5)) against({Pedestal, .5, .5, 1.7});
      }
      break;
    default: break;
    }
  }

  // ---------------------------------------------------------------- lamps
  void Lamps() {
    const auto add = [&](P2 q, double y, double turn, double power, int style, double room) {
      if (ShapeAt(q) < 0 || F.LampNear(q, 1.8)) return;
      plan::Lamp* a = F.AddLamp(q, y, turn, power, room);
      if (a) a->style = style;
    };
    // style: 0 a glass bowl on a rod, 1 a pane of the ceiling with light above it, 2 a bare bulb under a tin shade, 3 a lantern on the yard's wall
    for (const Walk& w : L.ways) {
      const double l = plan::Length(w.b - w.a);
      const P2 e = plan::Unit(w.b - w.a);
      const int n = std::max(1, static_cast<int>(std::lround(l / 5.4)));
      for (int k = 0; k < n; ++k) { const P2 q = w.a + e * (l * (k + .5) / n); const int s = ShapeAt(q); if (s >= 0 && M.shapes[static_cast<size_t>(s)].kind == Passage) add(q, HighOf(Passage) - .45, 0, r.Chance(.1) ? 0 : r.Range(.75, 1.0), 0, .3); }
    }
    for (const Room& o : L.rooms) {
      const double high = HighOf(o.kind), dim = o.dim ? .7 : 1;
      const bool pane = o.kind == Hall || o.kind == Long || o.kind == Round || o.kind == Glass;
      const bool bare = o.kind == Store || o.kind == Staff || o.kind == Start || (L.shut.size() > 1 && o.shape == RoomOf(L.shut[1]).shape);
      const double apart = pane ? 4.6 : bare ? 4.8 : 5.4;
      const int nu = std::max(1, static_cast<int>(std::lround(o.w / apart))), nv = std::max(1, static_cast<int>(std::lround(o.d / apart)));
      const double power = pane ? (high > 6 ? 2.5 : high > 5 ? 2.2 : 1.7) : bare ? 1.15 : o.kind == Cabinet ? 1.0 : 1.25;
      for (int j = 0; j < nv; ++j) for (int i = 0; i < nu; ++i) {
        const P2 q = o.At(-o.w / 2 + o.w * (i + .5) / nu, -o.d / 2 + o.d * (j + .5) / nv);
        if (M.FloorAt(q) != o.shape) continue;
        add(q, pane ? high - .05 : high - (bare ? .5 : 1.1), o.turn, r.Chance(pane ? .05 : .1) ? 0 : power * dim * r.Range(.88, 1.06), pane ? 1 : bare ? 2 : 0, pane ? .7 : .3);
      }
    }
    F.LastLamps(.45, [](int k) { return k == Passage || k == Doorway || k == Yard || k == Out ? 0 : k == Hall || k == Long || k == Round || k == Glass ? HighOf(k) - .05 : HighOf(k) - (k == Store || k == Staff || k == Start ? .5 : 1.1); });
    for (plan::Lamp& l : M.lamps) if (l.style < 0) { const int k = M.shapes[static_cast<size_t>(l.shape)].kind; l.style = k == Hall || k == Long || k == Round || k == Glass ? 1 : k == Store || k == Staff || k == Start ? 2 : 0; }
    for (double u = -L.yardU + 4; u < L.yardU - 2; u += 8) add(L.yard.At(u, -L.yardV + .45), 3.4, L.yard.turn, 1.6, 3, .2);
    add(L.gate - L.yard.V() * 4, HighOf(Out) - .45, 0, 1.0, 0, .3);
    add(L.end, HighOf(Out) - .45, 0, 1.0, 0, .3);
  }
};

} // namespace

bool Build(Level& out, uint32_t seed) {
  for (uint32_t t = 0; t < 40; ++t) {
    out = Level();
    out.seed = seed;
    out.map.w = kWide;
    out.map.d = kLong;
    Builder b(out, Hash(seed, 12, 1200 + t));
    if (b.Lay()) return true;
  }
  return false;
}

uint64_t PrintOf(const Level& l) {
  uint64_t h = 1469598103934665603ull;
  const auto mix = [&](double v) { h = (h ^ static_cast<uint64_t>(static_cast<int64_t>(std::llround(v * 1000)))) * 1099511628211ull; };
  for (const Room& o : l.rooms) { mix(o.at.x); mix(o.at.z); mix(o.w); mix(o.d); mix(o.turn); mix(o.kind); mix(o.tone); }
  for (const Hook& o : l.hooks) { mix(o.at.x); mix(o.at.z); mix(o.n.x); mix(o.mural); }
  for (const Picture& p : l.pictures) { mix(p.view.at.x); mix(p.view.at.z); mix(p.view.yaw); mix(p.view.room); mix(p.home); }
  mix(static_cast<double>(l.map.shapes.size())); mix(static_cast<double>(l.map.sides.size())); mix(static_cast<double>(l.map.props.size())); mix(static_cast<double>(l.map.lamps.size()));
  for (const plan::Prop& p : l.map.props) { mix(p.x); mix(p.z); mix(p.kind); }
  mix(l.gate.x); mix(l.end.z); mix(l.walk);
  return h;
}

int RoomAt(const Level& l, P2 q) {
  const int s = l.map.FloorAt(q);
  if (s < 0) return kNoRoom;
  const int kind = l.map.shapes[static_cast<size_t>(s)].kind;
  return kind == Yard || kind == Out ? kYardRoom : l.roomOf[static_cast<size_t>(s)];
}

bool Glazed(const Level& l, const plan::Side& s) {
  const int kind = l.map.shapes[static_cast<size_t>(s.shape)].kind;
  if (kind != Glass && kind != Yard) return false;
  const P2 m = (s.a + s.b) * .5;
  for (const Pane& p : l.panes) {
    const double off = std::fabs(Dot(m - p.a, p.n));
    if (off > kYardWall || std::fabs(Dot(s.n, p.n)) < .99) continue;
    if (plan::SegmentsDistance(s.a, s.b, p.a, p.b) < kYardWall) return true;
  }
  return false;
}

View Farthest(const Level& l, P2 from, P2 dir) {
  // what it looks into, one after another
  View v;
  v.yaw = plan::YawOf(dir);
  const auto mark = [&](P2 q) { const int s = l.map.FloorAt(q); if (s < 0) return -3; const int kind = l.map.shapes[static_cast<size_t>(s)].kind; return kind == Doorway ? -3 : kind == Yard || kind == Out ? kYardRoom : l.roomOf[static_cast<size_t>(s)]; };
  P2 at = from + dir * .1;
  int room = mark(at);
  v.at = from + dir * 1.0;
  v.room = room;
  for (double t = .1; t < 400; t += .1) {
    const P2 q = from + dir * t;
    if (l.map.FloorAt(q) < 0) {
      // a pane?
      bool through = false;
      for (const Pane& p : l.panes) {
        const double by = Dot(dir, p.n);
        if (std::fabs(by) < .05) continue;
        const double far = Dot(p.a - q, p.n) / by;
        if (far < -.3 || far > .5) continue;
        const P2 e = plan::Unit(p.b - p.a), m = q + dir * far;
        const double a = Dot(m - p.a, e);
        if (a > .05 && a < plan::Length(p.b - p.a) - .05) through = true;
      }
      if (!through) return v;
      while (l.map.FloorAt(from + dir * t) < 0 && t < 400) t += .05;
      continue;
    }
    const int now = mark(q);
    if (now == -3 || now == room) continue;
    // far enough into it to stand there
    const P2 in = from + dir * (t + 1.0);
    if (mark(in) != now || l.map.Clear(in, .6) < .45) continue;
    room = now;
    v.at = in;
    v.room = now;
  }
  return v;
}

// ---------------------------------------------------------------------------------------------------- what hangs where

void Hung::Restart(const Level& l) {
  *this = Hung();
  on.assign(l.hooks.size(), -1);
  for (size_t k = 0; k < l.pictures.size(); ++k) if (l.pictures[k].home >= 0) on[static_cast<size_t>(l.pictures[k].home)] = static_cast<int>(k);
}

int Hung::HookOf(int picture) const {
  for (size_t k = 0; k < on.size(); ++k) if (on[k] == picture) return static_cast<int>(k);
  return -1;
}

int Hung::Reach(const Level& l, V3 eye, V3 dir) const {
  int best = -1;
  double least = kArm;
  for (size_t k = 0; k < l.hooks.size(); ++k) {
    const Hook& h = l.hooks[k];
    if (h.mural || (hand < 0 && on[k] < 0)) continue;
    const P2 e = P2{eye.x, eye.z} - h.at;
    const double s = Dot(e, h.n), by = -(dir.x * h.n.x + dir.z * h.n.z);
    if (s < .2 || s > kArm || by < .3) continue;
    const double t = s / by, y = eye.y + dir.y * t, a = Dot(e, Right(h.n)) + (dir.x * Right(h.n).x + dir.z * Right(h.n).z) * t;
    if (std::fabs(a) > kPicture.w / 2 + .12 || y < kPicture.y0 - .15 || y > kPicture.y1 + .2 || t > least + .6) continue;
    if (s < least) { least = s; best = static_cast<int>(k); }
  }
  return best;
}

bool Hung::Use(const Level& l, int hook) {
  if (hook < 0 || hook >= static_cast<int>(on.size()) || l.hooks[static_cast<size_t>(hook)].mural) return false;
  int& there = on[static_cast<size_t>(hook)];
  if (there < 0 && hand < 0) return false;
  std::swap(there, hand);
  if (there == l.Canvas()) alone = 0;
  if (hand >= 0) moved = true;
  ++turns;
  return true;
}

bool Hung::Step(const Level& l, double dt, bool seen) {
  const int h = HookOf(l.Canvas());
  if (h < 0 || !moved || seen || (h == l.pictures.back().home && !painted && turns == 0)) { alone = 0; return false; }
  const bool was = alone >= kAlone;
  alone += dt;
  if (was || alone < kAlone) return false;
  const Hook& o = l.hooks[static_cast<size_t>(h)];
  const View v = Farthest(l, o.at, o.n);
  const bool same = painted && plan::Length(v.at - canvas.at) < .01 && std::fabs(v.yaw - canvas.yaw) < 1e-6;
  canvas = v;
  painted = true;
  if (!same) ++turns;
  return !same;
}

int Hung::Enter(const Level& l, V3 eye, V3 dir, V3 going, P2* to, double* turn) const {
  const P2 d = plan::Unit({dir.x, dir.z});
  for (size_t k = 0; k < l.hooks.size(); ++k) {
    if (on[k] < 0 || Blank(l, on[k])) continue;
    const Hook& h = l.hooks[k];
    const Size& z = SizeOf(h.mural);
    const P2 e = P2{eye.x, eye.z} - h.at, right = Right(h.n * -1);
    const double s = Dot(e, h.n) - kDeep, a = Dot(e, right);
    if (s > z.Near() || s < .1 || std::fabs(a) > z.w * .36 || Dot(d, h.n) > -.8 || going.x * h.n.x + going.z * h.n.z > -.05) continue;
    const View& v = ViewOf(l, on[k]);
    const P2 f = plan::Facing(v.yaw);
    *to = v.at + f * (z.Near() - s) + Right(f) * a;
    *turn = v.yaw - plan::YawOf(h.n * -1);
    return static_cast<int>(k);
  }
  return -1;
}

double Hung::Beside(const Level& l, V3 eye, V3 dir, V3 going, P2* right) const {
  const P2 d = plan::Unit({dir.x, dir.z});
  for (size_t k = 0; k < l.hooks.size(); ++k) {
    if (on[k] < 0 || Blank(l, on[k])) continue;
    const Hook& h = l.hooks[k];
    const Size& z = SizeOf(h.mural);
    const P2 e = P2{eye.x, eye.z} - h.at;
    const double s = Dot(e, h.n) - kDeep, a = Dot(e, Right(h.n * -1));
    if (s > z.Near() + .9 || s < .1 || std::fabs(a) > z.w * .5 || Dot(d, h.n) > -.8 || going.x * h.n.x + going.z * h.n.z > -.3) continue;
    *right = Right(h.n * -1);
    return a;
  }
  return 0;
}

} // namespace museum
} // namespace yr
