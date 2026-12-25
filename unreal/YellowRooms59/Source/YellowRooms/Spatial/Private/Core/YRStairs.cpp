#include "Core/YRStairs.h"

#include "Core/YRRng.h"
#include "YRPlanFit.h"

#include <algorithm>
#include <cmath>
#include <queue>

namespace yr {
namespace stairs {

using kit::kPi;
using kit::Lot;
using plan::Poly;

namespace {

// what stands about: as in the pipe corridors (YRPipes.h: Thing)
enum Thing : int { Boiler, Tank, Pump, Cabinet, Shelf, Barrel, Crate, Workbench, Locker, Spool, Steps, Desk, Stool, Sacks, Trolley };

double HighOf(int kind) { return kind == Machine || kind == TankRoom ? 3.02 : kind == Hall ? 2.55 : 2.7; }

struct StoreyBuilder {
  Level& L;
  int storey;
  Storey& S;
  Rng r;
  kit::Kit K;
  kit::Fitter F;
  double step;               // of the lattice the corridors follow
  int n;
  P2 mid;
  std::vector<uint8_t> open;                 // nodes
  std::vector<uint8_t> across, along;        // used edges: from (i, j) to (i + 1, j), and to (i, j + 1)
  std::vector<float> dearU, dearV;

  StoreyBuilder(Level& level, int number, uint32_t seed)
      : L(level), storey(number), S(level.storeys[static_cast<size_t>(number)]), r(seed), K(S.map, r), F(K, seed), step(r.Range(5.6, 7.6)), n(static_cast<int>((kSize - 14) * 1.3 / step)), mid{kSize / 2, kSize / 2} {}

  size_t N(int i, int j) const { return static_cast<size_t>(j) * static_cast<size_t>(n) + static_cast<size_t>(i); }
  P2 Node(double i, double j) const {
    const double a = (i - (n - 1) / 2.0) * step, b = (j - (n - 1) / 2.0) * step;
    return mid + P2{std::cos(S.turn), std::sin(S.turn)} * a + P2{-std::sin(S.turn), std::cos(S.turn)} * b;
  }
  Lot Foot(const Well& w, double grow, bool door = false) const {
    Lot l = Lot::Round(w.at, 2 * (kHalfU + grow), 2 * (kHalfV + grow), w.turn);
    if (door) l.v0 -= 2.2;
    return l;
  }
  /** Ground that has to stay solid beside the well with the way out. */
  Poly Behind() const { const Well& w = L.wells[L.right]; return plan::Strip(w.At(kHalfU, -(kHalfV + kGapV) / 2), w.At(kHalfU + 7.5, -(kHalfV + kGapV) / 2), 2.4); }

  void Lattice() {
    open.assign(static_cast<size_t>(n) * static_cast<size_t>(n), 1);
    across.assign(open.size(), 0);
    along = across;
    dearU.assign(open.size(), 1);
    dearV = dearU;
    const Poly behind = Behind();
    for (int j = 0; j < n; ++j)
      for (int i = 0; i < n; ++i) {
        const P2 q = Node(i, j);
        bool ok = q.x > 5 && q.z > 5 && q.x < kSize - 5 && q.z < kSize - 5 && !plan::Inside(behind, q, 1.5);
        for (const Well& w : L.wells) ok = ok && !plan::Inside(Foot(w, 1.7).Shape(), q);
        open[N(i, j)] = ok;
        dearU[N(i, j)] = static_cast<float>(r.Range(.25, 4.2));
        dearV[N(i, j)] = static_cast<float>(r.Range(.25, 4.2));
      }
  }
  bool Through(P2 a, P2 b) const { // clear of every well?
    const Poly s = plan::Strip(a, b, 2.0);
    if (plan::Meet(s, Behind())) return false;
    for (const Well& w : L.wells) if (plan::Meet(s, Foot(w, .32).Shape())) return false;
    return true;
  }
  /** The node one comes to from the door of a well. */
  int Mouth(int well) const {
    const Well& w = L.wells[well];
    const P2 door = w.At(0, -kHalfV), out = w.V() * -1, from = door + out * 2.0;
    int best = -1;
    double least = 1e9;
    for (int j = 0; j < n; ++j)
      for (int i = 0; i < n; ++i) {
        if (!open[N(i, j)]) continue;
        const P2 q = Node(i, j), e = q - from;
        const double l = plan::Length(e);
        if (l > 11 || Dot(e, out) < .2 || l >= least || !Through(from, q)) continue;
        least = l;
        best = static_cast<int>(N(i, j));
      }
    return best;
  }
  /** Along the lattice, where it is cheap, with few turns, and gladly along what is there already. */
  bool Link(int from, int to) {
    struct At { double cost; int state; bool operator<(const At& o) const { return cost > o.cost; } };
    std::vector<double> cost(open.size() * 4, 1e18);
    std::vector<int> back(open.size() * 4, -1);
    std::priority_queue<At> todo;
    for (int d = 0; d < 4; ++d) { cost[static_cast<size_t>(from) * 4 + static_cast<size_t>(d)] = 0; todo.push({0, from * 4 + d}); }
    int end = -1;
    while (!todo.empty()) {
      const At a = todo.top();
      todo.pop();
      if (a.cost > cost[static_cast<size_t>(a.state)]) continue;
      const int node = a.state / 4, d0 = a.state % 4, i = node % n, j = node / n;
      if (node == to) { end = a.state; break; }
      for (int d = 0; d < 4; ++d) {
        const int x = i + (d == 0) - (d == 1), y = j + (d == 2) - (d == 3);
        if (x < 0 || y < 0 || x >= n || y >= n || !open[N(x, y)] || !Through(Node(i, j), Node(x, y))) continue;
        const size_t e = N(std::min(i, x), std::min(j, y));
        const bool used = d < 2 ? across[e] : along[e];
        const double c = a.cost + (used ? .25 : d < 2 ? dearU[e] : dearV[e]) + (d != d0 ? .25 : 0);
        const size_t s = N(x, y) * 4 + static_cast<size_t>(d);
        if (c < cost[s]) { cost[s] = c; back[s] = a.state; todo.push({c, static_cast<int>(s)}); }
      }
    }
    if (end < 0) return false;
    for (int s = end; back[static_cast<size_t>(s)] >= 0; s = back[static_cast<size_t>(s)]) {
      const int a = s / 4, b = back[static_cast<size_t>(s)] / 4;
      const size_t e = static_cast<size_t>(std::min(a, b));
      if (std::abs(a - b) == 1) across[e] = 1; else along[e] = 1;
    }
    return true;
  }
  bool Used(int i, int j, bool v) const { return i >= 0 && j >= 0 && i < n && j < n && (v ? along[N(i, j)] : across[N(i, j)]); }

  void Ways() {
    const double w = r.Range(1.7, 2.2);
    for (int v = 0; v < 2; ++v)
      for (int a = 0; a < n; ++a)
        for (int b = 0; b < n;) {
          const auto at = [&](int k) { return v ? Used(a, k, true) : Used(k, a, false); };
          if (!at(b)) { ++b; continue; }
          int e = b;
          while (e < n && at(e)) ++e;
          const P2 p = v ? Node(a, b) : Node(b, a), q = v ? Node(a, e) : Node(e, a);
          const P2 u = plan::Unit(q - p) * (w / 2);
          K.AddWay(p - u, q + u, w, Hall, 0, HighOf(Hall));
          S.runs.push_back({p - u, q + u, w});
          b = e;
        }
    halfWay = w / 2;
  }
  double halfWay = 1;

  void Rooms() {
    std::vector<uint8_t> taken(open.size(), 0);
    std::vector<int> cells;
    for (int j = 0; j + 1 < n; ++j)
      for (int i = 0; i + 1 < n; ++i)
        if (Used(i, j, false) || Used(i, j + 1, false) || Used(i, j, true) || Used(i + 1, j, true)) cells.push_back(static_cast<int>(N(i, j)));
    for (size_t k = cells.size(); k > 1; --k) std::swap(cells[k - 1], cells[static_cast<size_t>(r.Int(static_cast<int>(k)))]);
    static const int sizes[][2] = {{3, 2}, {2, 3}, {2, 2}, {2, 1}, {1, 2}, {1, 1}};
    for (int c : cells) {
      const int i0 = c % n, j0 = c / n;
      if (taken[static_cast<size_t>(c)] || r.Chance(.2)) continue;
      const int first = r.Chance(.16) ? 0 : r.Chance(.3) ? 2 : r.Chance(.5) ? 3 : 5;
      for (int s = first; s < 6; ++s) {
        const int a = sizes[s][0], b = sizes[s][1];
        bool ok = i0 + a < n && j0 + b < n;
        for (int j = j0; ok && j < j0 + b; ++j)
          for (int i = i0; ok && i < i0 + a; ++i) {
            ok = !taken[N(i, j)];
            if (i > i0) ok = ok && !Used(i, j, true);
            if (j > j0) ok = ok && !Used(i, j, false);
          }
        if (!ok) continue;
        Lot l = Lot::Round((Node(i0, j0) + Node(i0 + a, j0 + b)) * .5, a * step - 2 * halfWay, b * step - 2 * halfWay, S.turn);
        const Poly foot = l.Shape();
        for (const Well& w : L.wells) ok = ok && !plan::Meet(foot, Foot(w, .32).Shape());
        ok = ok && !plan::Meet(foot, Behind());
        for (P2 q : foot) ok = ok && q.x > 2 && q.z > 2 && q.x < kSize - 2 && q.z < kSize - 2;
        if (!ok) continue;
        for (int j = j0; j < j0 + b; ++j) for (int i = i0; i < i0 + a; ++i) taken[N(i, j)] = 1;
        const double size = l.W() * l.D();
        const int kind = size > 60 ? (r.Chance(S.theme == 1 ? .75 : S.theme == 2 ? .25 : .5) ? Machine : TankRoom) : size > 28 ? (r.Chance(.35) ? Machine : r.Chance(.6) ? Store : Lockers) : r.Chance(.5) ? Store : r.Chance(.45) ? Lockers : Odd;
        K.AddRoom(l, kind, 0, HighOf(kind));
        break;
      }
    }
  }

  bool Lay(uint32_t doors) {
    Lattice();
    // which of the wells it opens into, joined one after the other, and some ways more
    std::vector<int> in, mouth(kWells, -1);
    for (int w = 0; w < kWells; ++w) if ((doors >> w) & 1u) { in.push_back(w); mouth[static_cast<size_t>(w)] = Mouth(w); if (mouth[static_cast<size_t>(w)] < 0) return false; }
    std::vector<int> joined{in[0]};
    std::vector<std::pair<int, int>> links;
    while (joined.size() < in.size()) {
      double least = 1e9;
      int a = -1, b = -1;
      for (int p : joined) for (int q : in) {
        if (std::find(joined.begin(), joined.end(), q) != joined.end()) continue;
        const double d = plan::Length(L.wells[p].at - L.wells[q].at);
        if (d < least) { least = d; a = p; b = q; }
      }
      links.push_back({a, b});
      joined.push_back(b);
    }
    const int more = 1 + r.Int(3);
    for (int k = 0; k < more; ++k) {
      const int a = in[static_cast<size_t>(r.Int(static_cast<int>(in.size())))], b = in[static_cast<size_t>(r.Int(static_cast<int>(in.size())))];
      if (a != b && plan::Length(L.wells[a].at - L.wells[b].at) < 130) links.push_back({a, b});
    }
    for (const auto& l : links) {
      if (!Link(mouth[static_cast<size_t>(l.first)], mouth[static_cast<size_t>(l.second)])) return false;
      for (size_t k = 0; k < dearU.size(); ++k) { dearU[k] *= static_cast<float>(1 + .5 * across[k]); dearV[k] *= static_cast<float>(1 + .5 * along[k]); }
    }
    // ways off the ways, that come back to them somewhere else: it is a maze, and nowhere in it a dead end
    std::vector<int> used;
    const auto list = [&] { used.clear(); for (int j = 0; j < n; ++j) for (int i = 0; i < n; ++i) if (Used(i, j, false) || Used(i, j, true) || Used(i - 1, j, false) || Used(i, j - 1, true)) used.push_back(static_cast<int>(N(i, j))); };
    list();
    std::vector<int> depth(open.size(), 0);
    for (int k = 0, put = 0; k < 2600 && put < 46; ++k) {
      if (k % 60 == 59) list();
      int at = used[static_cast<size_t>(r.Int(static_cast<int>(used.size())))], dir = r.Int(4);
      if (depth[static_cast<size_t>(at)] > 2 || r.Chance(.2 * depth[static_cast<size_t>(at)])) continue;
      const int from = at, most = 4 + r.Int(9);
      std::vector<int> path{at};
      bool home = false;
      for (int t = 0; t < most && !home; ++t) {
        if (t && r.Chance(.42)) dir = (dir ^ 2) ^ r.Int(2);
        const int i = at % n, j = at / n, x = i + (dir == 0) - (dir == 1), y = j + (dir == 2) - (dir == 3);
        if (x < 0 || y < 0 || x >= n || y >= n || !open[N(x, y)] || !Through(Node(i, j), Node(x, y))) break;
        if (dir < 2 ? across[N(std::min(i, x), j)] : along[N(i, std::min(j, y))]) break;
        at = static_cast<int>(N(x, y));
        if (std::find(path.begin(), path.end(), at) != path.end()) break;
        path.push_back(at);
        home = Used(x, y, false) || Used(x, y, true) || Used(x - 1, y, false) || Used(x, y - 1, true);
      }
      if (!home || path.size() < 4) continue;
      for (size_t q = 0; q + 1 < path.size(); ++q) {
        const int a = std::min(path[q], path[q + 1]);
        if (std::abs(path[q] - path[q + 1]) == 1) across[static_cast<size_t>(a)] = 1; else along[static_cast<size_t>(a)] = 1;
        depth[static_cast<size_t>(path[q])] = std::max(depth[static_cast<size_t>(path[q])], depth[static_cast<size_t>(from)] + 1);
      }
      ++put;
    }
    Ways();
    Rooms();
    for (int w : in) {
      const Well& o = L.wells[w];
      const P2 door = o.At(0, -kHalfV), out = o.V() * -1, from = door + out * 2.0;
      const P2 to = Node(mouth[static_cast<size_t>(w)] % n, mouth[static_cast<size_t>(w)] / n);
      const Poly porch = plan::Strip(door + out * .3, from + out * .7, 2.0);
      K.Lay(porch, Hall, 0, HighOf(Hall));
      if (plan::Length(to - from) > .4) { K.AddWay(from, to, 1.9, Hall, 0, HighOf(Hall)); S.runs.push_back({from, to, 1.9}); }
      K.Lay(Lot::Round(o.at, 2 * kHalfU, 2 * kHalfV, o.turn).Part(-kHalfU, -kHalfV, kHalfU, -kGapV).Shape(), Landing, 0, 3.05);
      K.Lay(plan::Strip(door - out * .02, door + out * .32, kDoorWide), Doorway, 0, kDoorHigh);
      K.kept.push_back(Foot(o, .5, true).Shape());
    }
    for (int w = 0; w < kWells; ++w) if (!((doors >> w) & 1u)) K.kept.push_back(Foot(L.wells[w], .5).Shape());
    K.kept.push_back(Behind());
    K.Join(Doorway, kDoorHigh, [](const kit::Space& a, const kit::Space& b, const kit::Kit&) {
      if (a.kind == Landing || b.kind == Landing) return kit::Rule{-1, 0, 1, 1};
      const bool halls = a.kind == Hall || b.kind == Hall, big = a.kind == Machine || b.kind == Machine || a.kind == TankRoom || b.kind == TankRoom;
      if (halls) return big ? kit::Rule{.6, .5, 1.1, 1.7} : kit::Rule{1, .22, 1.0, 1.1};
      return kit::Rule{2, .16, 1.0, 1.1};
    });
    const std::vector<uint8_t> can = K.Passable();
    // all of its wells are one with each other
    const std::vector<float> walk = K.Walk(L.wells[in[0]].At(0, -kHalfV - .9), can, 1500);
    double far = 0;
    for (int w : in) {
      const int c = K.NearCell(L.wells[w].At(0, -kHalfV - .9), can);
      if (c < 0 || walk[static_cast<size_t>(c)] > 1400) return false;
      far = std::max(far, static_cast<double>(walk[static_cast<size_t>(c)]));
    }
    if (far < 40) return false;
    Furnish();
    std::vector<P2> need;
    for (int w : in) need.push_back(L.wells[w].At(0, -kHalfV - .9));
    if (!F.ClearWays(need, need.size(), -1)) return false;
    Lamps();
    Pipes();
    S.map.Group();
    S.pipesOf.resize(S.map.chunks.size());
    for (size_t k = 0; k < S.pipes.size(); ++k) {
      const P2 m = (S.pipes[k].a + S.pipes[k].b) * .5;
      const int s = S.map.FloorAt(m);
      if (s >= 0) S.pipesOf[static_cast<size_t>(S.map.ChunkOf(s))].push_back(static_cast<int>(k));
    }
    return true;
  }

  void Furnish() {
    F.Begin();
    for (const kit::Room& o : K.rooms) {
      if (r.Chance(.10)) continue; // now and then one is bare
      const Lot& l = o.lot;
      const double w = l.W(), d = l.D(), size = w * d;
      if (o.kind == Machine) {
        if (std::min(w, d) > 6.5) { // a row down the middle
          const bool alongU = w > d;
          const double len = alongU ? w : d;
          const int count = std::max(1, static_cast<int>((len - 3) / 3.6)), what = r.Chance(.5) ? Boiler : Pump;
          for (int k = 0; k < count; ++k) {
            const double t = (k + .5) / count;
            const P2 q = alongU ? l.At(l.u0 + 1.5 + (w - 3) * t, (l.v0 + l.v1) / 2) : l.At((l.u0 + l.u1) / 2, l.v0 + 1.5 + (d - 3) * t);
            if (what == Boiler) F.Put(Boiler, q, l.turn + (alongU ? kPi / 2 : 0), 1.7, 2.5, 2.1, o.shape);
            else F.Put(Pump, q, l.turn + (alongU ? 0 : kPi / 2), 1.9, .8, 1.0, o.shape);
          }
        } else for (int k = 0; k < 2; ++k) { const bool pump = r.Chance(.5); F.Against(pump ? Pump : Boiler, 1.7, pump ? .8 : 1.4, 1.5, o.shape); }
        for (int k = 0; k < 2 + static_cast<int>(size / 22); ++k) { const int t = r.Int(5); if (t == 0) F.Against(Cabinet, 1.0, .4, 1.9, o.shape); else if (t == 1) F.Against(Workbench, 1.8, .7, .9, o.shape); else if (t == 2) F.Against(Barrel, .6, .6, .9, o.shape, nullptr, nullptr, true); else if (t == 3) F.Against(Steps, .5, .8, 1.5, o.shape); else F.Against(Crate, .9, .7, .7, o.shape, nullptr, nullptr, true); }
      } else if (o.kind == TankRoom) {
        const double big = std::min(2.3, std::min(w, d) * .34);
        const int nu = std::max(1, static_cast<int>((w - 1.6) / (big + 1.3))), nv = std::max(1, static_cast<int>((d - 1.6) / (big + 1.3)));
        for (int i = 0; i < nu; ++i) for (int j = 0; j < nv; ++j) if (!r.Chance(.24)) F.Put(Tank, l.At(l.u0 + w * (i + .5) / nu, l.v0 + d * (j + .5) / nv), l.turn, big, big, r.Range(2.0, 2.5), o.shape);
        F.Against(Pump, 1.4, .7, .9, o.shape);
        F.Against(Barrel, .6, .6, .9, o.shape, nullptr, nullptr, true);
      } else if (o.kind == Store) {
        for (int k = 0; k < 2 + static_cast<int>(size / 9); ++k) {
          const int t = r.Int(8);
          if (t < 3) F.Against(Shelf, std::min(2.0, std::min(w, d) - 1.2), .5, 2.0, o.shape);
          else if (t == 3) F.Against(Sacks, 1.1, .7, .7, o.shape, nullptr, nullptr, true);
          else if (t == 4) F.Against(Spool, .9, .9, .8, o.shape, nullptr, nullptr, true);
          else if (t == 5) F.Against(Trolley, .6, 1.0, .95, o.shape);
          else if (t == 6) F.Against(Barrel, .6, .6, .9, o.shape, nullptr, nullptr, true);
          else F.Against(Crate, .9, .7, .8, o.shape, nullptr, nullptr, true);
        }
      } else if (o.kind == Lockers) {
        for (int k = 0; k < 2 + static_cast<int>(size / 14); ++k) F.Against(Locker, 1.5, .5, 1.85, o.shape);
        if (r.Chance(.7)) F.Against(Desk, 1.3, .7, .76, o.shape);
        F.Against(Stool, .4, .4, .5, o.shape);
        if (r.Chance(.4)) F.Against(Cabinet, .8, .4, 1.8, o.shape);
      } else if (r.Chance(.6)) {
        if (r.Chance(.5)) F.Against(Stool, .4, .4, .5, o.shape); else F.Against(Crate, .8, .6, .6, o.shape, nullptr, nullptr, true);
      }
    }
  }

  void Lamps() {
    for (const Run& w : S.runs) {
      const double l = plan::Length(w.b - w.a);
      const P2 e = plan::Unit(w.b - w.a);
      const int count = std::max(1, static_cast<int>(std::lround(l / 7.4)));
      for (int k = 0; k < count; ++k) {
        const P2 q = w.a + e * (l * (k + .5) / count);
        const int s = K.Open(q);
        if (s < 0 || S.map.shapes[static_cast<size_t>(s)].kind != Hall || F.LampNear(q, 4.0) || S.map.Clear(q, 1) < .5) continue;
        plan::Lamp* o = F.AddLamp(q, HighOf(Hall) - .10, std::atan2(e.z, e.x), r.Chance(.2) ? 0 : r.Range(.45, .95), .45);
        if (o) o->warm = r.Chance(.22);
      }
    }
    for (const kit::Room& o : K.rooms) {
      P2 at;
      if (!F.MiddleOf(o, &at)) continue;
      const bool big = o.kind == Machine || o.kind == TankRoom;
      if (big && std::max(o.lot.W(), o.lot.D()) > 9) {
        const bool alongU = o.lot.W() > o.lot.D();
        for (double t : {.25, .75}) {
          const P2 q = alongU ? o.lot.At(o.lot.u0 + o.lot.W() * t, (o.lot.v0 + o.lot.v1) / 2) : o.lot.At((o.lot.u0 + o.lot.u1) / 2, o.lot.v0 + o.lot.D() * t);
          plan::Lamp* p = F.AddLamp(q, HighOf(o.kind) - .14, o.lot.turn, r.Chance(.16) ? 0 : r.Range(2.2, 3.2), .45);
          if (p) p->warm = true;
        }
      } else {
        plan::Lamp* p = F.AddLamp(at, HighOf(o.kind) - .12, o.lot.turn, r.Chance(.28) ? 0 : r.Range(.4, .8), .4);
        if (p) p->warm = r.Chance(.5);
      }
    }
  }

  void Pipes() {
    for (const Run& w : S.runs) {
      if (plan::Length(w.b - w.a) < 4 || r.Chance(S.theme == 3 ? .7 : .25)) continue;
      const P2 e = plan::Unit(w.b - w.a), v = plan::Left(e);
      const double side = r.Chance(.5) ? 1 : -1;
      const int count = 1 + r.Int(4);
      double off = w.w / 2 - .06;
      for (int k = 0; k < count; ++k) {
        const double rad = r.Range(.022, .085);
        off -= rad + .03;
        const int look = r.Int(7);
        const double y = HighOf(Hall) - .10 - rad - (k == 1 ? .02 : 0);
        // in lengths, so that each belongs to one part of the map; and only where it hangs in the open
        const double l = plan::Length(w.b - w.a);
        const int parts = std::max(1, static_cast<int>(std::ceil(l / 6)));
        for (int p = 0; p < parts; ++p) {
          const P2 a = w.a + e * (l * p / parts) + v * (side * off), b = w.a + e * (l * (p + 1) / parts) + v * (side * off);
          bool ok = true;
          for (int q = 0; q <= 12; ++q) { const P2 at = a + (b - a) * (q / 12.0); const int s = S.map.FloorAt(at); ok = ok && s >= 0 && S.map.shapes[static_cast<size_t>(s)].height > y + rad; }
          if (ok) S.pipes.push_back({a, b, y, rad, look});
        }
        off -= rad;
      }
    }
  }
};

} // namespace

std::vector<Upright> WellSolids(const Well& w, int storey, bool flights) {
  std::vector<Upright> out;
  const auto box = [&](double u0, double v0, double u1, double v1, double y0, double y1) {
    const P2 m = w.At((u0 + u1) / 2, (v0 + v1) / 2);
    out.push_back({m.x, m.z, w.turn, (u1 - u0) / 2, (v1 - v0) / 2, y0, y1});
  };
  const double top = kHigh - .2;
  // the walls, from under this landing to under the next one
  box(-kHalfU - .3, -kHalfV - .3, -kHalfU, kHalfV + .3, -.2, top);
  box(kHalfU, -kHalfV - .3, kHalfU + .3, kHalfV + .3, -.2, top);
  box(-kHalfU, kHalfV, kHalfU, kHalfV + .3, -.2, top);
  if (w.Opens(storey)) {
    box(-kHalfU, -kHalfV - .3, -kDoorWide / 2, -kHalfV, -.2, top);
    box(kDoorWide / 2, -kHalfV - .3, kHalfU, -kHalfV, -.2, top);
    box(-kDoorWide / 2, -kHalfV - .3, kDoorWide / 2, -kHalfV, kDoorHigh, top);
    box(-kDoorWide / 2, -kHalfV - .3, kDoorWide / 2, -kHalfV, -.2, 0);
  } else box(-kHalfU, -kHalfV - .3, kHalfU, -kHalfV, -.2, top);
  // landings
  box(-kHalfU, -kHalfV, kHalfU, -kGapV, -.2, 0);
  box(-kHalfU, kGapV, kHalfU, kHalfV, kHigh / 2 - .2, kHigh / 2);
  // flights
  for (int k = 0; flights && k < kSteps; ++k) {
    const double y = (k + 1) * kRise, v = -kGapV + k * kTread;
    box(-kHalfU, v, -kGapU, v + kTread, y - kRise - .16, y);
    box(kGapU, -v - kTread, kHalfU, -v, kHigh / 2 + y - kRise - .16, kHigh / 2 + y);
    // rails beside the gap
    box(-kGapU - .05, v, -kGapU, v + kTread, y, y + kRail);
    box(kGapU, -v - kTread, kGapU + .05, -v, kHigh / 2 + y, kHigh / 2 + y + kRail);
  }
  box(-kGapU - .05, -kGapV - .05, kGapU + .05, -kGapV, 0, kRail);
  box(-kGapU - .05, kGapV, kGapU + .05, kGapV + .05, kHigh / 2, kHigh / 2 + kRail);
  if (w.Barred(storey)) box(-kHalfU, -kGapV - .04, -kGapU, -kGapV + .04, 0, 2.6);
  return out;
}

bool AllJoined(const Level& l, int cut, int well, int flight) {
  std::vector<int> up(static_cast<size_t>(kWells * kStoreys));
  for (size_t k = 0; k < up.size(); ++k) up[k] = static_cast<int>(k);
  const std::function<int(int)> root = [&](int k) { while (up[static_cast<size_t>(k)] != k) k = up[static_cast<size_t>(k)] = up[static_cast<size_t>(up[static_cast<size_t>(k)])]; return k; };
  const auto one = [&](int a, int b) { up[static_cast<size_t>(root(a))] = root(b); };
  for (int s = 0; s < kStoreys; ++s) {
    int first = -1;
    for (int w = 0; w < kWells; ++w) {
      if (l.wells[w].Opens(s)) { if (first < 0) first = w * kStoreys + s; else one(first, w * kStoreys + s); }
      if (!l.wells[w].Barred(s) && s != cut && !(w == well && s == flight)) one(w * kStoreys + s, w * kStoreys + Mod(s + 1));
    }
  }
  const int main = root(l.startWell * kStoreys + l.startStorey);
  for (int k = 0; k < kWells * kStoreys; ++k) if (root(k) != main) return false;
  return true;
}

bool Build(Level& out, uint32_t seed, const Each& each) {
  out = Level();
  out.seed = seed;
  Rng r(Hash(seed, 8, 800));
  for (int k = 0; k < kWells; ++k) {
    Well& w = out.wells[k];
    const double x = (k % 3 + .5) * kSize / 3, z = (k / 3 + .5) * kSize / 3, dx = r.Range(-15, 15), dz = r.Range(-15, 15);
    w.at = {x + dx, z + dz};
    const int quarter = r.Int(4);
    w.turn = quarter * kPi / 2 + r.Range(-.5, .5);
    w.paint = k;
    // the doors look into the building
    const P2 in = P2{kSize / 2, kSize / 2} - w.at;
    if (plan::Length(in) > 40 && Dot(w.V() * -1, in) < 0) w.turn += kPi;
  }
  // which wells each storey joins
  for (int s = 0; s < kStoreys; ++s) {
    const int count = 4 + r.Int(3);
    std::vector<int> in{r.Int(kWells)};
    for (int t = 0; t < 400 && static_cast<int>(in.size()) < count; ++t) {
      const int a = in[static_cast<size_t>(r.Int(static_cast<int>(in.size())))], b = r.Int(kWells);
      const int dx = std::abs(a % 3 - b % 3), dz = std::abs(a / 3 - b / 3);
      if (dx + dz != 1 && !(dx == 1 && dz == 1 && r.Chance(.3))) continue;
      if (std::find(in.begin(), in.end(), b) == in.end()) in.push_back(b);
    }
    for (int w : in) out.wells[w].doors |= 1u << s;
  }
  // every well opens often enough, and nowhere more than four storeys lie between two doors
  for (Well& w : out.wells) {
    int gap = 0;
    for (int s = 0; s < 2 * kStoreys; ++s) { gap = w.Opens(Mod(s)) ? 0 : gap + 1; if (gap > 4) { w.doors |= 1u << Mod(s); gap = 0; } }
  }
  out.startWell = r.Int(kWells);
  do out.right = r.Int(kWells); while (out.right == out.startWell || plan::Length(out.wells[out.right].at - out.wells[out.startWell].at) < 90);
  do out.startStorey = r.Int(kStoreys); while (!out.wells[out.startWell].Opens(out.startStorey));
  out.crook = r.Int(kStoreys);
  // gratings: never in the well one starts in, nor from five storeys below the bent rail to three above it
  for (int t = 0, put = 0; t < 4000 && put < 26; ++t) {
    const int w = r.Int(kWells), s = r.Int(kStoreys);
    Well& o = out.wells[w];
    const int from = Mod(s - out.crook + 5);
    if (w == out.startWell || o.Barred(s) || (w == out.right && from <= 8)) continue;
    o.barred |= 1u << s;
    bool ok = true;
    // between two gratings there are always at least two doors
    std::vector<int> bars;
    for (int k = 0; k < kStoreys; ++k) if (o.Barred(k)) bars.push_back(k);
    for (size_t k = 0; k < bars.size(); ++k) {
      const int a = bars[k], b = bars[(k + 1) % bars.size()], len = bars.size() == 1 ? kStoreys : Mod(b - a);
      int doors = 0;
      for (int q = 1; q <= len; ++q) doors += o.Opens(Mod(a + q));
      ok = ok && doors >= 2 && len >= 3;
    }
    for (int below = 0; ok && below <= 4; ++below) ok = AllJoined(out, Mod(out.crook - below - 1));
    if (ok) ++put; else o.barred &= ~(1u << s);
  }
  // bent rails: one that catches; and others that do not
  out.wells[out.right].bend[out.crook] = Bend::Into;
  for (int k = 0; k < 16; ++k) {
    const int w = r.Int(kWells), s = r.Int(kStoreys);
    Bend& b = out.wells[w].bend[s];
    const bool back = r.Chance(.6);
    if (b == Bend::None && !(w == out.right && std::min(Mod(s - out.crook), Mod(out.crook - s)) < 3)) b = back ? Bend::Back : Bend::Torn;
  }

  out.storeys.resize(kStoreys);
  std::vector<uint8_t> good(kStoreys, 0);
  each(kStoreys, [&](int s) {
    uint32_t doors = 0;
    for (int w = 0; w < kWells; ++w) if (out.wells[w].Opens(s)) doors |= 1u << w;
    for (uint32_t t = 0; t < 12 && !good[static_cast<size_t>(s)]; ++t) {
      Storey& o = out.storeys[static_cast<size_t>(s)];
      o = Storey();
      Rng q(Hash(seed, static_cast<uint32_t>(s), 801 + t));
      o.theme = q.Int(4);
      o.turn = q.Range(0, kPi / 2);
      o.map.w = o.map.d = kSize; // before the builder: its raster is made from it
      StoreyBuilder b(out, s, Hash(seed, static_cast<uint32_t>(s), 901 + t));
      good[static_cast<size_t>(s)] = b.Lay(doors);
    }
  });
  for (uint8_t g : good) if (!g) return false;
  out.chunks = static_cast<int>(out.storeys[0].map.chunks.size());

  // cans: in the rooms, on every storey; and where one begins there is one close by
  for (int s = 0; s < kStoreys; ++s) {
    const plan::Plan& m = out.storeys[static_cast<size_t>(s)].map;
    const bool first = s == out.startStorey;
    int put = 0;
    for (int t = 0; t < 6000 && put < (first ? 3 : 2); ++t) {
      P2 q{r.Range(3, kSize - 3), r.Range(3, kSize - 3)};
      if (first && put < 2) { const P2 o = out.wells[out.startWell].At(0, -kHalfV - 1.5); const double dx = r.Range(-24, 24), dz = r.Range(-24, 24); q = o + P2{dx, dz}; }
      const int f = m.FloorAt(q);
      if (f < 0) continue;
      const int kind = m.shapes[static_cast<size_t>(f)].kind;
      if (kind == Landing || kind == Doorway || (kind == Hall && !(first && put < 1)) || m.Clear(q, 1) < .3 || m.Clear(q, 1) > .8) continue;
      bool free = true;
      for (const plan::Prop& p : m.props) free = free && !(std::abs(p.x - q.x) + std::abs(p.z - q.z) < 4 && plan::Inside(p.Foot(.14), q));
      if (!free) continue;
      out.cans.push_back({s, q, static_cast<uint32_t>(r.Int(1 << 20))});
      ++put;
    }
  }
  return true;
}

uint64_t PrintOf(const Level& l) {
  uint64_t h = 1469598103934665603ull;
  const auto mix = [&](double v) { h = (h ^ static_cast<uint64_t>(static_cast<int64_t>(std::llround(v * 1000)))) * 1099511628211ull; };
  for (const Well& w : l.wells) { mix(w.at.x); mix(w.at.z); mix(w.turn); mix(w.doors); mix(w.barred); }
  for (const Storey& s : l.storeys) { mix(static_cast<double>(s.map.shapes.size())); mix(static_cast<double>(s.map.sides.size())); mix(static_cast<double>(s.map.props.size())); mix(s.turn); }
  mix(l.right); mix(l.crook); mix(static_cast<double>(l.cans.size()));
  return h;
}

} // namespace stairs
} // namespace yr
