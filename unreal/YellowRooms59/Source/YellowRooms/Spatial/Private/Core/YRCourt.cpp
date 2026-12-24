#include "Core/YRCourt.h"

#include "Core/YRRng.h"
#include "YRPlanFit.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>

namespace yr {
namespace court {

using kit::Kit;
using kit::kPi;
using kit::Lot;
using plan::P2;
using plan::Poly;

double HighOf(int kind) {
  switch (kind) {
    case Yard: case Stone: return kYardHigh;
    case Sill: return kHead;
    case Front: case Niche: return kNicheHigh;
    case Hall: case Folded: case Gate: return 2.55;
    case Doorway: return 2.1;
    default: return 2.6;
  }
}

namespace {

constexpr double kBand = kWall + kRoomDeep + kParting; // from the face of a yard's wall to the corridor behind its rooms
constexpr int kYards = 30, kTile = 5;                  // yards are laid in pieces of so many bays a side

/** The ground of a yard, in squares of one bay each. */
struct Plot {
  int nu = 0, nv = 0;
  std::vector<uint8_t> in;
  bool In(int i, int j) const { return i >= 0 && j >= 0 && i < nu && j < nv && in[static_cast<size_t>(j) * static_cast<size_t>(nu) + static_cast<size_t>(i)]; }
};

struct Builder {
  Level& L;
  Rng r;
  Kit K;
  kit::Fitter F;
  std::vector<Plot> plots;                // by yard
  std::vector<std::vector<int>> bayAt;    // by yard: four a square (-u, +u, -v, +v), -1 for none
  Builder(Level& level, int attempt) : L(level), r(Hash(level.seed, static_cast<uint32_t>(11 + attempt), 810)), K(level.map, r), F(K, level.seed) { F.apart = .1; }

  int AddZone(double turn) {
    L.zones.push_back({turn, r.Int(6)});
    return static_cast<int>(L.zones.size()) - 1;
  }
  plan::Shape& Shape(int k) { return L.map.shapes[static_cast<size_t>(k)]; }

  // ---------------------------------------------------------------- what lies between the yards
  void Rooms(const Lot& l, int zone) {
    const double most = r.Range(3.6, 5.8);
    K.Split(l, most, 2.0, .4, [&](const Lot& q) { const int kind = r.Chance(.93) ? Cell : Odd; K.AddRoom(q, kind, zone, HighOf(kind)); });
  }
  kit::Bands How() const {
    kit::Bands how;
    how.kind = Hall;
    how.height = HighOf(Hall);
    how.cor0 = 1.6;
    how.cor1 = 2.25;
    how.band0 = 3.6;
    how.band1 = 9;
    how.block0 = 5;
    how.block1 = 16;
    how.cross = .82;
    how.drop = .38;
    return how;
  }
  void Districts() {
    K.Split(Lot::Round({kWide / 2, kDeep / 2}, kWide - 4, kDeep - 4, 0), 56, 26, .2, [&](const Lot& l) {
      const int zone = AddZone(0);
      K.Divide(l, How(), zone, [&](const Lot& q) { Rooms(q, zone); });
    });
  }
  void Tangle(int count) {
    for (int k = 0; k < count; ++k) {
      const double w = r.Range(13, 32), d0 = r.Range(13, 32), by = r.Range(9, 40), turn = (r.Chance(.5) ? by : -by) * kPi / 180;
      const double d = d0 * .9, edge = std::hypot(w, d) / 2 + 3;
      const double x = r.Range(edge, kWide - edge), z = r.Range(edge, kDeep - edge);
      const Lot l = Lot::Round({x, z}, w, d, turn);
      K.Fill(l.Shape(), 0);
      const Lot in = l.Inset(kit::kHalfWall);
      const int zone = AddZone(turn), what = r.Int(10);
      if (what < 4) K.Split(in, 3.4, 1.9, .3, [&](const Lot& q) { const int kind = r.Chance(.85) ? Cell : Odd; K.AddRoom(q, kind, zone, HighOf(kind)); }); // from room to room
      else if (what < 7) {
        const double room = std::min(in.W(), in.D()), wall = r.Range(.35, 2.4);
        const Lot mid = K.Rings(in, room > 22 ? 3 : room > 14 ? 2 : 1, 1.4, wall, Hall, zone, HighOf(Hall));
        if (std::min(mid.W(), mid.D()) > 2.2) Rooms(mid, zone);
      } else K.Divide(in, How(), zone, [&](const Lot& q) { Rooms(q, zone); });
    }
  }
  void Avenues(int count) {
    for (int k = 0; k < count; ++k) {
      const double x = r.Range(50, kWide - 50), z = r.Range(50, kDeep - 50), a = r.Range(.2, 1.3), l = r.Range(70, 160);
      const double turn = r.Chance(.5) ? a : -a;
      K.Avenue(P2{x, z} - P2{std::cos(turn), std::sin(turn)} * (l / 2), turn, l, 1.7, Hall, AddZone(turn), HighOf(Hall));
    }
  }

  // ---------------------------------------------------------------- the yards
  P2 Square(int yard, double i, double j) const { // the corner of a square, in bays from the yard's own corner
    const Yard_& y = L.yards[static_cast<size_t>(yard)];
    const Plot& p = plots[static_cast<size_t>(yard)];
    const P2 e{std::cos(y.turn), std::sin(y.turn)};
    return y.at + e * ((i - p.nu / 2.0) * kPitch) + plan::Left(e) * ((j - p.nv / 2.0) * kPitch);
  }
  std::vector<Poly> held;
  void Yards() {
    const double large[4][2] = {{18, 14}, {14, 10}, {12, 13}, {10, 8}};
    std::vector<std::pair<P2, double>> placed;
    for (int k = 0; k < kYards; ++k) {
      Plot p;
      if (k < 4) { p.nu = static_cast<int>(large[k][0]); p.nv = static_cast<int>(large[k][1]); }
      else { p.nu = 3 + r.Int(5); p.nv = 3 + r.Int(5); }
      const double w = p.nu * kPitch, d = p.nv * kPitch, round = std::hypot(w, d) / 2 + kBand + kRing + .6;
      for (int t = 0; t < 500; ++t) {
        const double by = r.Range(6, 43);
        const int how = r.Int(4);
        const double turn = how == 0 ? 0 : (how == 1 ? by : how == 2 ? -by : by - 90) * kPi / 180;
        const double ex = (std::abs(std::cos(turn)) * w + std::abs(std::sin(turn)) * d) / 2 + kBand + kRing + 4, ez = (std::abs(std::sin(turn)) * w + std::abs(std::cos(turn)) * d) / 2 + kBand + kRing + 4;
        const double x = r.Range(ex, kWide - ex), z = r.Range(ez, kDeep - ez);
        bool ok = true;
        for (const auto& o : placed) ok = ok && plan::Length(o.first - P2{x, z}) > (o.second + round) * .93 + 2;
        if (!ok) continue;
        placed.push_back({{x, z}, round});
        Lay({x, z}, turn, p);
        break;
      }
    }
  }
  /** Two or three oblongs over one another, on the squares. */
  struct Oblong_ { int i0, j0, i1, j1; };
  std::vector<Oblong_> Parts(const Plot& p) {
    const int nu = p.nu, nv = p.nv;
    if (nu < 5 || nv < 5) {
      if (nu < 4 || nv < 4 || r.Chance(.5)) return {{0, 0, nu, nv}};
      return r.Chance(.5) ? std::vector<Oblong_>{{0, 0, nu, nv - 2}, {1, 0, nu - 1, nv}} : std::vector<Oblong_>{{0, 0, nu - 2, nv}, {0, 1, nu, nv}};
    }
    const int a = std::max(1, nv / 5), b = std::max(1, nv / 7), c = std::max(1, nu / 7), d = std::max(1, nu / 4), e = nu * 2 / 5, f = std::max(1, nu / 14);
    return {{0, a, nu, nv - b}, {c, 0, nu - d, nv}, {e, b, nu - f, nv - std::max(0, nv / 12)}};
  }
  void Lay(P2 at, double turn, Plot p) {
    const std::vector<Oblong_> parts = Parts(p);
    p.in.assign(static_cast<size_t>(p.nu) * static_cast<size_t>(p.nv), 0);
    for (const Oblong_& o : parts) for (int j = o.j0; j < o.j1; ++j) for (int i = o.i0; i < o.i1; ++i) p.in[static_cast<size_t>(j) * static_cast<size_t>(p.nu) + static_cast<size_t>(i)] = 1;
    const int id = static_cast<int>(L.yards.size()), zone = AddZone(turn);
    Yard_ y;
    y.at = at;
    y.turn = turn;
    y.zone = zone;
    L.yards.push_back(y);
    plots.push_back(p);
    const auto Grown = [&](const Oblong_& o, double by) {
      const double g = by / kPitch;
      return Poly{Square(id, o.i0 - g, o.j0 - g), Square(id, o.i1 + g, o.j0 - g), Square(id, o.i1 + g, o.j1 + g), Square(id, o.i0 - g, o.j1 + g)};
    };
    for (const Oblong_& o : parts) K.Fill(Grown(o, kBand + kRing + kParting), zone);
    for (const Oblong_& o : parts) K.Lay(Grown(o, kBand + kRing), Hall, zone, HighOf(Hall));
    for (const Oblong_& o : parts) K.Fill(Grown(o, kBand), zone);
    for (const Oblong_& o : parts) { K.kept.push_back(Grown(o, kWall + .02)); held.push_back(Grown(o, kBand + kRing + 3)); }
    for (const Oblong_& o : parts) { // for the lamps of the corridor
      const Poly q = Grown(o, kBand + kRing / 2);
      for (size_t s = 0; s < 4; ++s) K.ways.push_back({q[s], q[(s + 1) % 4], kRing, Hall, zone});
    }
    Bays(id, zone);
    // the ground, in pieces that make chunks of a fair size: a piece takes what its square and those beside it still have
    std::vector<uint8_t> left = p.in;
    const auto Left = [&](int i, int j) -> uint8_t& { return left[static_cast<size_t>(j) * static_cast<size_t>(p.nu) + static_cast<size_t>(i)]; };
    for (int j = 0; j < p.nv; ++j) for (int i = 0; i < p.nu; ++i) {
      if (!Left(i, j)) continue;
      int i1 = i + 1, j1 = j + 1;
      const int iEnd = std::min(p.nu, (i / kTile + 1) * kTile), jEnd = std::min(p.nv, (j / kTile + 1) * kTile);
      while (i1 < iEnd && Left(i1, j)) ++i1;
      for (; j1 < jEnd; ++j1) { bool all = true; for (int q = i; q < i1; ++q) all = all && Left(q, j1); if (!all) break; }
      for (int b = j; b < j1; ++b) for (int a = i; a < i1; ++a) Left(a, b) = 0;
      K.Lay({Square(id, i, j), Square(id, i1, j), Square(id, i1, j1), Square(id, i, j1)}, Yard, zone, kYardHigh);
    }
  }
  static constexpr int kDi[4] = {-1, 1, 0, 0}, kDj[4] = {0, 0, -1, 1};
  Poly Behind(const Bay& b, double from, double to, double wide) const { return plan::Strip(b.at - b.n * from, b.at - b.n * to, wide); }
  /** Every stretch of the walls, what is behind it, and the gates. */
  void Bays(int id, int zone) {
    const Plot& p = plots[static_cast<size_t>(id)];
    Yard_& y = L.yards[static_cast<size_t>(id)];
    const P2 e{std::cos(y.turn), std::sin(y.turn)}, f = plan::Left(e);
    std::vector<int> at(static_cast<size_t>(p.nu) * static_cast<size_t>(p.nv) * 4, -1);
    const auto At = [&](int i, int j, int s) -> int& { return at[(static_cast<size_t>(j) * static_cast<size_t>(p.nu) + static_cast<size_t>(i)) * 4 + static_cast<size_t>(s)]; };
    std::vector<std::array<int, 3>> where;
    for (int s = 0; s < 4; ++s) for (int j = 0; j < p.nv; ++j) for (int i = 0; i < p.nu; ++i) {
      if (!p.In(i, j) || p.In(i + kDi[s], j + kDj[s])) continue;
      Bay b;
      b.yard = id;
      b.n = (e * kDi[s] + f * kDj[s]) * -1;
      b.at = Square(id, i + .5 + kDi[s] * .5, j + .5 + kDj[s] * .5);
      b.look = Hash(L.seed, static_cast<uint32_t>(L.bays.size()), 811);
      At(i, j, s) = static_cast<int>(L.bays.size());
      y.bays.push_back(At(i, j, s));
      where.push_back({i, j, s});
      L.bays.push_back(b);
    }
    for (size_t k = 0; k < where.size(); ++k) {
      auto [i, j, s] = where[k];
      while (p.In(i - kDi[s], j - kDj[s])) { i -= kDi[s]; j -= kDj[s]; }
      L.bays[static_cast<size_t>(y.bays[k])].across = At(i, j, s ^ 1);
    }
    // which of them have room for one behind them: at a corner that points into the yard only one does
    std::vector<uint8_t> fits(where.size(), 0);
    std::vector<Poly> rooms;
    for (size_t k = 0; k < where.size(); ++k) {
      const Bay& b = L.bays[static_cast<size_t>(y.bays[k])];
      const Poly room = Behind(b, kWall, kBand, kPitch - kParting);
      bool ok = true;
      for (int j = 0; j < p.nv; ++j) for (int i = 0; i < p.nu; ++i) if (p.In(i, j)) {
        const double g = (kWall - .02) / kPitch;
        ok = ok && !plan::Meet(room, {Square(id, i - g, j - g), Square(id, i + 1 + g, j - g), Square(id, i + 1 + g, j + 1 + g), Square(id, i - g, j + 1 + g)});
      }
      for (const Poly& o : rooms) ok = ok && !plan::Meet(room, o, -kParting + .02);
      fits[k] = ok;
      if (ok) rooms.push_back(room);
    }
    // the gates, as far apart as they get
    const size_t want = std::max<size_t>(2, where.size() / 15);
    std::vector<size_t> fit;
    for (size_t k = 0; k < where.size(); ++k) if (fits[k]) fit.push_back(k);
    const auto BayOf = [&](size_t k) -> Bay& { return L.bays[static_cast<size_t>(y.bays[k])]; };
    for (size_t g = 0; g < want && !fit.empty(); ++g) {
      size_t best = 0;
      double most = -1;
      for (size_t k : fit) {
        double near = 60;
        for (int o : y.gates) near = std::min(near, plan::Length(L.bays[static_cast<size_t>(o)].at - BayOf(k).at));
        const double worth = near + r.Range(0, 9);
        if (BayOf(k).what != Pane::Gate && worth > most) { most = worth; best = k; }
      }
      BayOf(best).what = Pane::Gate;
      y.gates.push_back(y.bays[best]);
      K.Lay(Behind(BayOf(best), -.05, kBand + .05, kPaneW), Gate, zone, HighOf(Gate));
    }
    // the stages: at most two side by side, and across from each a window, not a gate
    const size_t acts = std::clamp<size_t>(where.size() / 5, 4, 14);
    for (int t = 0; t < 400 && y.stages.size() < acts; ++t) {
      const size_t k = fit[static_cast<size_t>(r.Int(static_cast<int>(fit.size())))];
      Bay& b = BayOf(k);
      if (b.what != Pane::Drawn || L.bays[static_cast<size_t>(b.across)].what == Pane::Gate) continue;
      int beside = 0;
      for (int o : y.stages) beside += plan::Length(L.bays[static_cast<size_t>(o)].at - b.at) < kPitch * 2.3;
      if (beside > (t > 200 ? 2 : 0)) continue;
      b.what = Pane::Stage;
      b.stage = static_cast<int>(L.stages.size());
      y.stages.push_back(b.stage);
      L.stages.push_back(y.bays[k]);
      K.kept.push_back(Behind(b, 0, kWall + kNicheDeep + .1, kNicheW + .1));
    }
    // and the rooms
    for (size_t k = 0; k < where.size(); ++k) {
      Bay& b = BayOf(k);
      if (!fits[k]) b.what = Pane::Blind;
      if (b.what != Pane::Drawn) continue;
      if (r.Chance(.28)) b.what = Pane::Through;
      kit::Room o;
      o.lot = Lot::Round(b.at - b.n * (kWall + kRoomDeep / 2), kRoomDeep, kPitch - kParting, std::atan2(b.n.z, b.n.x));
      o.kind = Front;
      o.zone = zone;
      b.room = o.shape = K.Lay(o.lot.Shape(), Front, zone, HighOf(Front));
      K.rooms.push_back(o);
    }
    for (size_t k = 0; k + 1 < where.size(); ++k) { // here and there two of them are one
      const Bay& a = BayOf(k);
      const Bay& b = BayOf(k + 1);
      if (a.room < 0 || b.room < 0 || plan::Length(a.at - b.at) > kPitch + .01 || !r.Chance(.2)) continue;
      const P2 m = (a.at + b.at) * .5 - a.n * kWall;
      K.Lay(plan::Strip(m, m - a.n * kRoomDeep, kParting + .1), Front, zone, HighOf(Front));
    }
    bayAt.push_back(std::move(at));
  }

  kit::Rule RuleOf(const kit::Space& a, const kit::Space& b) const {
    const auto Is = [&](int kind) { return a.kind == kind || b.kind == kind; };
    const auto Open = [](int kind) { return kind == Hall || kind == Yard || kind == Gate || kind == Stone; };
    kit::Rule o{2.6, .10, 1.1, 1.1}; // room to room
    if (Is(Folded)) return {.2, 1, 1.0, 1.2};
    if (Open(a.kind) && Open(b.kind)) o = {.6, .55, 1.2, 1.7};
    else if (Is(Front)) o = Open(a.kind) || Open(b.kind) ? kit::Rule{.5, .3, 1.16, 1.16} : kit::Rule{4, .12, 1.16, 1.16};
    else if (Open(a.kind) || Open(b.kind)) o = {1, .22, 1.1, 1.1};
    if (a.zone != b.zone) { o.cost *= 1.3; o.more *= .7; }
    return o;
  }

  // ---------------------------------------------------------------- which way it leads
  std::vector<uint8_t> can;
  std::vector<float> gone; // from the right yard
  P2 MiddleOf(int yard) const { // a square of it that is far from its walls
    const Plot& p = plots[static_cast<size_t>(yard)];
    int best = -1;
    P2 at;
    for (int j = 0; j < p.nv; ++j) for (int i = 0; i < p.nu; ++i) {
      if (!p.In(i, j)) continue;
      int room = 0;
      while (room < 8) { bool all = true; for (int s = 0; s < 4; ++s) all = all && p.In(i + kDi[s] * (room + 1), j + kDj[s] * (room + 1)); if (!all) break; ++room; }
      const int worth = room * 100 - std::abs(2 * i - p.nu + 1) - std::abs(2 * j - p.nv + 1);
      if (worth > best) { best = worth; at = Square(yard, i + .5, j + .5); }
    }
    return at;
  }
  bool Choose() {
    // nothing behind a window that nobody can get to
    for (Bay& b : L.bays) if (b.room >= 0 && K.Open(b.at - b.n * (kWall + kRoomDeep / 2)) < 0) { b.room = -1; b.what = Pane::Blind; }
    can = K.Passable();
    std::vector<int> order;
    for (size_t k = 0; k < L.yards.size(); ++k) if (L.yards[k].stages.size() >= 6 && L.yards[k].gates.size() >= 2) order.push_back(static_cast<int>(k));
    if (order.empty()) return false;
    L.right = order[static_cast<size_t>(r.Int(static_cast<int>(std::min<size_t>(order.size(), 6))))];
    L.scene = static_cast<Scene>(static_cast<int>(Scene::Tunnel) + r.Int(5));
    gone = K.Walk(MiddleOf(L.right), can, 700);
    std::vector<std::pair<double, int>> far;
    for (size_t k = 0; k < L.yards.size(); ++k) {
      Yard_& y = L.yards[k];
      const int c = K.NearCell(MiddleOf(static_cast<int>(k)), can);
      y.walk = c < 0 ? 1e9 : gone[static_cast<size_t>(c)];
      if (y.walk > 1e8) return false;
      if (static_cast<int>(k) != L.right) far.push_back({y.walk, static_cast<int>(k)});
      double least = 1e9;
      if (static_cast<int>(k) != L.right) for (int g : y.gates) {
        const Bay& b = L.bays[static_cast<size_t>(g)];
        const int q = K.NearCell(b.at - b.n * (kBand + kRing / 2), can);
        const double d = q < 0 ? 1e9 : gone[static_cast<size_t>(q)];
        if (d < least) { least = d; y.toward = g; }
      }
      if (static_cast<int>(k) != L.right && y.toward < 0) return false;
    }
    std::sort(far.begin(), far.end());
    for (size_t k = 0; k < far.size(); ++k) L.yards[static_cast<size_t>(far[k].second)].most = k < far.size() / 4 ? 2 : k < far.size() * 6 / 10 ? 1 : 0;
    L.yards[static_cast<size_t>(L.right)].most = 3;
    return true;
  }
  /** Squares from one to another, away from the walls and with few turns. */
  std::vector<std::array<int, 2>> Along(int yard, std::array<int, 2> a, std::array<int, 2> b) const {
    const Plot& p = plots[static_cast<size_t>(yard)];
    const size_t n = static_cast<size_t>(p.nu) * static_cast<size_t>(p.nv) * 5;
    std::vector<int> best(n, 1 << 28), from(n, -1);
    const auto Id = [&](int i, int j, int s) { return (j * p.nu + i) * 5 + s; };
    std::map<std::pair<int, int>, int> todo; // cost, node
    const int from0 = Id(a[0], a[1], 4);
    best[static_cast<size_t>(from0)] = 0;
    todo[{0, from0}] = from0;
    int end = -1;
    while (!todo.empty()) {
      const int c = todo.begin()->second, cost = todo.begin()->first.first;
      todo.erase(todo.begin());
      const int i = c / 5 % p.nu, j = c / 5 / p.nu, s = c % 5;
      if (i == b[0] && j == b[1]) { end = c; break; }
      for (int t = 0; t < 4; ++t) {
        const int x = i + kDi[t], y = j + kDj[t];
        if (!p.In(x, y)) continue;
        int walls = 0;
        for (int q = 0; q < 4; ++q) walls += !p.In(x + kDi[q], y + kDj[q]);
        const int now = cost + 10 + 4 * walls + (s != 4 && s != t ? 9 : 0), o = Id(x, y, t);
        if (now >= best[static_cast<size_t>(o)]) continue;
        todo.erase({best[static_cast<size_t>(o)], o});
        best[static_cast<size_t>(o)] = now;
        from[static_cast<size_t>(o)] = c;
        todo[{now, o}] = o;
      }
    }
    std::vector<std::array<int, 2>> out;
    for (; end >= 0; end = from[static_cast<size_t>(end)]) out.push_back({end / 5 % p.nu, end / 5 / p.nu});
    std::reverse(out.begin(), out.end());
    return out;
  }
  std::array<int, 2> SquareOf(int yard, P2 q) const {
    const Yard_& y = L.yards[static_cast<size_t>(yard)];
    const Plot& p = plots[static_cast<size_t>(yard)];
    const P2 e{std::cos(y.turn), std::sin(y.turn)}, d = q - y.at;
    return {static_cast<int>(std::floor(plan::Dot(d, e) / kPitch + p.nu / 2.0)), static_cast<int>(std::floor(plan::Dot(d, plan::Left(e)) / kPitch + p.nv / 2.0))};
  }
  static constexpr double kPathWide = 1.35;
  void PathFrom(int yard, int gate, std::array<int, 2> to, bool on, P2 last) {
    const Bay& b = L.bays[static_cast<size_t>(gate)];
    const std::vector<std::array<int, 2>> way = Along(yard, SquareOf(yard, b.at + b.n * .4), to);
    std::vector<P2> line{b.at};
    for (size_t k = 0; k < way.size(); ++k) {
      const bool turns = k == 0 || k + 1 == way.size() || way[k][0] - way[k - 1][0] != way[k + 1][0] - way[k][0] || way[k][1] - way[k - 1][1] != way[k + 1][1] - way[k][1];
      if (turns) line.push_back(Square(yard, way[k][0] + .5, way[k][1] + .5));
    }
    if (on) line.push_back(last);
    for (size_t k = 0; k + 1 < line.size(); ++k) {
      if (plan::Length(line[k + 1] - line[k]) < .1) continue;
      const P2 e = plan::Unit(line[k + 1] - line[k]);
      K.Lay(plan::Strip(line[k] - e * (k ? kPathWide / 2 : 0), line[k + 1] + e * (k + 2 < line.size() || !on ? kPathWide / 2 : 0), kPathWide), Stone, L.yards[static_cast<size_t>(yard)].zone, kYardHigh);
    }
  }
  /** In every yard the pale path leads from the gate furthest from the right yard to the one nearest it; there, from all of them to the middle. */
  void Paths() {
    for (int k = 0; k < static_cast<int>(L.yards.size()); ++k) {
      const Yard_& y = L.yards[static_cast<size_t>(k)];
      if (k == L.right) {
        const P2 m = MiddleOf(k);
        for (int g : y.gates) PathFrom(k, g, SquareOf(k, m), false, m);
        K.Lay(plan::Regular(m, 2.2, 16, y.turn), Stone, y.zone, kYardHigh);
        continue;
      }
      double most = -1;
      int back = -1;
      for (int g : y.gates) {
        const Bay& b = L.bays[static_cast<size_t>(g)];
        const int q = K.NearCell(b.at - b.n * (kBand + kRing / 2), can);
        const double d = q < 0 ? 0 : gone[static_cast<size_t>(q)];
        if (g != y.toward && d > most) { most = d; back = g; }
      }
      if (back < 0) continue;
      const Bay& to = L.bays[static_cast<size_t>(y.toward)];
      PathFrom(k, back, SquareOf(k, to.at + to.n * .4), true, to.at);
    }
  }

  // ---------------------------------------------------------------- lamps
  void Bulb(P2 q, double power, double apart, bool warm) {
    if (F.LampNear(q, apart) || L.map.Clear(q, 1) < .35) return;
    if (plan::Lamp* l = F.AddLamp(q, L.map.HeightAt(q) - .16, 0, power)) { l->zone = 1; l->warm = warm; }
  }
  void Lamps() {
    for (const kit::Room& o : K.rooms) {
      if (F.Walls(o.shape).empty() || Shape(o.shape).solid) continue;
      const double power = r.Range(.30, .62);
      const bool on = r.Chance(o.kind == Front ? .46 : .42), warm = r.Chance(.72);
      P2 at;
      if (on && F.MiddleOf(o, &at)) Bulb(at, power, 2.5, warm);
    }
    for (const kit::Way& w : K.ways) {
      const double l = plan::Length(w.b - w.a);
      const int n = std::max(1, static_cast<int>(l / 8));
      for (int k = 0; k < n; ++k) {
        const P2 q = w.a + (w.b - w.a) * ((k + .5) / n);
        const int s = L.map.FloorAt(q);
        const double power = r.Range(.24, .42);
        if (r.Chance(.60) && s >= 0 && Shape(s).kind == Hall) Bulb(q, power, 4.5, false);
      }
    }
    // a light behind a curtain, here and there; it gives a little to the yard
    for (Yard_& y : L.yards) {
      const int want = 3 + static_cast<int>(y.bays.size() / 9);
      for (int t = 0, k = 0; t < 200 && k < want; ++t) {
        const int id = y.bays[static_cast<size_t>(r.Int(static_cast<int>(y.bays.size())))];
        Bay& b = L.bays[static_cast<size_t>(id)];
        const int storey = r.Chance(.35) ? 0 : 1 + r.Int(kStoreys - 1);
        if (b.lit & 1 << storey || (storey == 0 && b.what != Pane::Drawn && b.what != Pane::Blind)) continue;
        b.lit |= 1 << storey;
        ++k;
        plan::Lamp* l = F.AddLamp(b.at + b.n * .16, storey * kStorey + (kSillHigh + kHead) / 2, std::atan2(b.n.z, b.n.x), r.Range(.22, .40), 0);
        if (!l) { b.lit &= ~(1 << storey); continue; }
        l->side = true;
        l->warm = true;
        l->zone = 2;
      }
    }
  }

  // ---------------------------------------------------------------- things
  bool Put(Thing kind, P2 at, double turn, double w, double d, double h, int shape, bool flat = false) { return F.Put(static_cast<int>(kind), at, turn, w, d, h, shape, flat); }
  bool Against(Thing kind, double w, double d, double h, int shape, bool corner = false) { return F.Against(static_cast<int>(kind), w, d, h, shape, nullptr, nullptr, corner); }
  /** A room somebody used, for one thing or another. One in eight or so was never used at all. */
  void Used(int s, const Lot& l, double least, int use) {
    const double area = l.W() * l.D();
    const bool more = area > 11;
    switch (use) {
      case 0: case 1: case 2: { // to sleep in
        Against(Thing::Bed, 1.95, .86, .9, s, true);
        if (more && r.Chance(.35)) Against(Thing::Bed, 1.95, .86, .9, s, true);
        if (r.Chance(.6)) Against(Thing::Nightstand, .44, .40, .58, s); else Against(Thing::Stool, .36, .36, .46, s);
        if (r.Chance(.6)) Against(Thing::Wardrobe, 1.1, .56, 1.95, s);
        if (more || r.Chance(.35)) Against(Thing::Dresser, .95, .46, .86, s);
        if (r.Chance(.35)) Against(Thing::Trunk, .86, .46, .44, s, true);
        if (least > 2.6 && r.Chance(.4)) Put(Thing::Rug, l.Mid(), l.turn, 1.6, 1.1, .01, s, true);
        break;
      }
      case 3: case 4: { // to sit in
        if (area > 9) Against(Thing::Sofa, 1.75, .84, .85, s);
        Against(Thing::Armchair, .82, .80, .92, s, true);
        Against(Thing::SideTable, .44, .44, .58, s, true);
        if (r.Chance(.6)) Against(Thing::Floorlamp, .36, .36, 1.58, s, true);
        Against(Thing::Shelf, .9, .3, 1.7, s);
        if (least > 2.6 && r.Chance(.6)) Put(Thing::Rug, l.Mid(), l.turn, 1.7, 1.2, .01, s, true);
        break;
      }
      case 5: case 6: { // to eat in
        if (least > 2.9 && Put(Thing::Table, l.Mid(), l.turn, 1.1, .7, .75, s)) { for (int e : {-1, 1}) Put(Thing::Chair, l.At((l.u0 + l.u1) / 2, (l.v0 + l.v1) / 2 + e * .75), l.turn + (e > 0 ? 0 : kPi), .46, .48, .88, s); }
        else { Against(Thing::Table, 1.1, .66, .75, s); Against(Thing::Chair, .46, .48, .88, s); }
        Against(Thing::Sideboard, 1.4, .44, .88, s);
        if (r.Chance(.5)) Against(Thing::Stove, .6, .5, 1.5, s, true);
        if (r.Chance(.5)) Against(Thing::Chair, .46, .48, .88, s);
        break;
      }
      case 7: case 8: { // to cook in
        Against(Thing::Stove, .6, .5, 1.5, s, true);
        Against(Thing::Sink, .56, .46, 1.35, s);
        Against(Thing::Table, 1.1, .66, .75, s);
        Against(Thing::Shelf, .9, .3, 1.7, s);
        if (more) Against(Thing::Stool, .36, .36, .46, s);
        if (r.Chance(.5)) Against(Thing::Crate, .6, .45, .4, s, true);
        break;
      }
      case 9: case 10: { // to wash in
        const bool tub = r.Chance(.6);
        if (tub) Against(Thing::Tub, 1.55, .72, .56, s, true);
        Against(Thing::Sink, .56, .46, 1.35, s);
        if (r.Chance(.6)) Against(Thing::Toilet, .42, .66, .80, s);
        Against(Thing::Basket, .46, .46, .60, s, true);
        if (r.Chance(.5)) Against(Thing::Shelf, .9, .3, 1.7, s);
        break;
      }
      case 11: case 12: { // to keep things in
        for (int k = 2 + r.Int(3); k > 0; --k) { const double w = r.Range(.42, .6), d = r.Range(.36, .46), h = r.Range(.3, 1.1); Against(Thing::Cartons, w, d, h, s, true); }
        for (int k = r.Int(4); k > 0; --k) Against(Thing::Crate, .6, .45, .4, s, true);
        Against(Thing::Shelf, .9, .3, 1.7, s);
        if (r.Chance(.5)) Against(Thing::Trunk, .86, .46, .44, s, true);
        if (r.Chance(.4)) Against(Thing::Screen, 1.4, .40, 1.72, s, true);
        break;
      }
      case 13: { // to wait in
        for (int k = 3 + static_cast<int>(area / 5); k > 0; --k) Against(Thing::Chair, .46, .48, .88, s);
        break;
      }
      case 14: { // to dress in
        for (int k = 0; k < 2; ++k) Against(Thing::Wardrobe, 1.1, .56, 1.95, s);
        Against(Thing::Dresser, .95, .46, .86, s);
        Against(Thing::Screen, 1.4, .40, 1.72, s, true);
        Against(Thing::Stool, .36, .36, .46, s);
        break;
      }
      default: break;
    }
  }
  void Furnish() {
    F.together = [](int kind) { return kind == Yard; };
    F.Hold(plan::Oblong({L.start.x, L.start.z}, 1.6, 1.6, 0));
    for (const Bay& b : L.bays) {
      F.Hold(Behind(b, -.02, -1.1, kPaneW + .3)); // one can step up to every window, from both sides
      if (b.room >= 0) F.Hold(Behind(b, kWall + .02, kWall + .95, kPaneW + .7));
    }
    // in some rooms somebody sat at the window
    for (const Bay& b : L.bays) {
      if (b.room < 0) continue;
      const double turn = std::atan2(b.n.z, b.n.x) - kPi / 2, off = r.Range(-.5, .5), back = r.Range(1.22, 1.7);
      const P2 e = plan::Left(b.n);
      const int what = r.Int(8);
      if (what < 3) Put(Thing::Chair, b.at - b.n * (kWall + back) + e * off, turn, .46, .48, .88, b.room);
      else if (what == 3) for (int k = 0; k < 2; ++k) Put(Thing::Chair, b.at - b.n * (kWall + 1.3) + e * ((off > 0 ? 1 : -1) * (.3 + k * .72)), turn, .46, .48, .88, b.room);
      else if (what == 4) Put(Thing::Rug, b.at - b.n * (kWall + 1.7), turn, 1.7, 1.2, .01, b.room, true);
    }
    for (const kit::Room& o : K.rooms) {
      if (F.Walls(o.shape).empty() || Shape(o.shape).solid) continue;
      const Lot& l = o.lot;
      const double least = std::min(l.W(), l.D());
      const int what = r.Int(9);
      if (o.kind == Odd) { // one thing too many of
        const int n = 3 + r.Int(6);
        for (int k = 0; k < n; ++k) {
          const double u = r.Range(.08, .92), v = r.Range(.08, .92), a = r.Range(0, 6.2);
          const P2 at = l.At(l.u0 + l.W() * u, l.v0 + l.D() * v);
          if (what < 4) Put(Thing::Chair, at, l.turn, .46, .48, .88, o.shape);
          else if (what < 6) Put(Thing::Stool, at, a, .36, .36, .46, o.shape);
          else if (what < 8) Against(Thing::Wardrobe, 1.1, .56, 1.95, o.shape);
          else Put(Thing::Crate, at, a, .6, .45, .4, o.shape);
        }
        continue;
      }
      Used(o.shape, l, least, r.Int(17));
    }
    for (size_t k = 0; k < L.yards.size(); ++k) {
      const Yard_& y = L.yards[k];
      const Plot& p = plots[k];
      const P2 m = MiddleOf(static_cast<int>(k));
      const auto On = [&](P2 q) { const int s = L.map.FloorAt(q); return s >= 0 && Shape(s).kind == Yard ? s : -1; };
      if (static_cast<int>(k) != L.right && y.bays.size() > 18) for (int t = 0; t < 20; ++t) {
        const double x = r.Range(-5, 5), z = r.Range(-5, 5);
        const P2 q = m + P2{x, z};
        const bool basin = r.Chance(.6);
        if (On(q) >= 0 && (basin ? Put(Thing::Basin, q, y.turn, 2.3, 2.3, 1.1, On(q)) : Put(Thing::Statue, q, y.turn, .94, .94, 2.16, On(q)))) break;
      }
      for (int t = 0, c = 0, lines = r.Int(3); t < 24 && c < lines; ++t) { // washing, and nobody who hung it out
        const double u = r.Range(1.8, p.nu - 1.8), v = r.Range(1.8, p.nv - 1.8), w = r.Range(2.6, 3.6);
        const P2 q = Square(static_cast<int>(k), u, v);
        const int s = On(q), way = r.Int(2);
        if (s >= 0) c += Put(Thing::Line, q, y.turn + way * kPi / 2, w, .30, 1.9, s);
      }
      const int n = static_cast<int>(y.bays.size() / 3) + 3;
      for (int t = 0, c = 0; t < 90 && c < n; ++t) {
        const double u = r.Range(.3, p.nu - .3), v = r.Range(.3, p.nv - .3);
        const P2 q = Square(static_cast<int>(k), u, v);
        const int s = On(q), kind = r.Int(13), way = r.Int(4);
        const double turn = y.turn + way * kPi / 2, big = r.Range(.8, 1.7);
        if (s < 0) continue;
        if (kind == 10) { // somebody has moved out here
          const int one = r.Int(5);
          c += one == 0 ? Put(Thing::Bed, q, turn, 1.95, .86, .9, s) : one == 1 ? Put(Thing::Wardrobe, q, turn, 1.1, .56, 1.95, s) : one == 2 ? Put(Thing::Armchair, q, turn, .82, .80, .92, s)
               : one == 3 ? Put(Thing::Trunk, q, turn, .86, .46, .44, s) : Put(Thing::Floorlamp, q, turn, .36, .36, 1.58, s);
          continue;
        }
        if (kind == 11) { // a table, laid for a few
          if (!Put(Thing::Table, q, turn, 1.1, .7, .75, s)) continue;
          ++c;
          const P2 e{-std::sin(turn), std::cos(turn)};
          for (double side : {-1.0, 1.0}) if (r.Chance(.7)) Put(Thing::Chair, q + e * (side * .75), turn + (side > 0 ? 0 : kPi), .46, .48, .88, s);
          continue;
        }
        c += kind < 3 ? Put(Thing::Bench, q, turn, 1.6, .5, .82, s) : kind < 5 ? Put(Thing::Urn, q, turn, .62, .62, .95, s) : kind < 6 ? Put(Thing::Post, q, turn, .3, .3, 3.1, s)
             : kind < 8 ? Put(Thing::Chair, q, turn, .46, .48, .88, s) : Put(Thing::Heap, q, turn, big, big * .8, .12, s, true);
      }
    }
  }

  // ---------------------------------------------------------------- where it begins
  State first;
  bool Start() {
    first = court::Begin(L);
    double best = 0;
    for (size_t k = 0; k < L.yards.size(); ++k) {
      const Yard_& y = L.yards[k];
      if (y.most > 0 || y.walk < 150 || y.walk > 410 || y.stages.size() < 4) continue;
      const Plot& p = plots[k];
      for (int j = 0; j < p.nv; ++j) for (int i = 0; i < p.nu; ++i) {
        if (!p.In(i, j)) continue;
        const P2 q = Square(static_cast<int>(k), i + .5, j + .5);
        if (K.NearCell(q, can) < 0) continue;
        for (int a = 0; a < 24; ++a) {
          const double yaw = a * kPi / 12;
          double worth = std::min(L.map.Ray(q, plan::Facing(yaw), 30), 18.0) * .06;
          int open = 0;
          for (int s : y.stages) {
            if (first.shows[static_cast<size_t>(s)].scene < 0) continue;
            const Bay& b = L.bays[static_cast<size_t>(L.stages[static_cast<size_t>(s)])];
            const P2 to = b.at + b.n * .1 - q;
            const double far = plan::Length(to), faces = -plan::Dot(to, b.n) / far;
            if (far > 3 && far < 13 && faces > .45 && plan::Dot(plan::Unit(to), plan::Facing(yaw)) > .86 && L.map.Sees(q, b.at + b.n * .1)) worth += faces * (1.4 - far * .05);
            if (far > 2 && far < 14.5 && faces > .25 && plan::Dot(plan::Unit(to), plan::Facing(yaw)) > .80 && L.map.Sees(q, b.at + b.n * .1)) ++open;
          }
          if (open >= 2) worth += 4; // one window alone is no pattern
          if (worth <= best) continue;
          best = worth;
          L.start = {q.x, q.z, yaw};
          L.walk = y.walk;
        }
      }
    }
    return best > 1.4;
  }

  // ---------------------------------------------------------------- the windows, last of all
  /** Until here the walls are whole: whoever measures a way finds none through a window. */
  void Windows() {
    L.stageLamp.assign(L.stages.size(), -1);
    for (Bay& b : L.bays) {
      if (b.what == Pane::Gate) continue;
      const bool deep = b.what == Pane::Through || b.what == Pane::Stage;
      const int zone = L.yards[static_cast<size_t>(b.yard)].zone;
      K.Lay(plan::Strip(b.at, b.at - b.n * (deep ? kWall : kReveal), kPaneW), Sill, zone, kHead);
      if (b.what != Pane::Stage) continue;
      const int s = K.Lay(Behind(b, kWall, kWall + kNicheDeep, kNicheW), Niche, zone, kNicheHigh);
      plan::Lamp l;
      const P2 q = b.at - b.n * (kWall + kNicheDeep * .42);
      l.x = q.x;
      l.z = q.z;
      l.y = kStageLamp;
      l.power = .34;
      l.zone = 3;
      l.warm = true;
      l.key = Hash(L.seed, static_cast<uint32_t>(b.stage), 812);
      l.shape = s;
      L.stageLamp[static_cast<size_t>(b.stage)] = static_cast<int>(L.map.lamps.size());
      L.map.lamps.push_back(l);
    }
  }
  void Sort() {
    for (const kit::Gap& g : F.Doorways()) {
      Opening o;
      o.a = g.a;
      o.b = g.b;
      o.n = g.n;
      o.w = g.w;
      o.h = HighOf(Doorway);
      const int a = K.Open(g.a - g.n * .3), b = K.Open(g.b + g.n * .3);
      o.from = a >= 0 ? Shape(a).kind : Hall;
      o.to = b >= 0 ? Shape(b).kind : Hall;
      L.openings.push_back(o);
    }
    L.dressing.assign(L.map.chunks.size(), {});
    for (size_t k = 0; k < L.openings.size(); ++k) {
      const Opening& o = L.openings[k];
      int s = K.Open(o.a - o.n * .3);
      if (s < 0) s = K.Open(o.b + o.n * .3);
      if (s >= 0) L.dressing[static_cast<size_t>(L.map.ChunkOf(s))].openings.push_back(static_cast<int>(k));
    }
    for (size_t k = 0; k < L.bays.size(); ++k) { const int s = L.map.FloorAt(L.bays[k].at + L.bays[k].n * .3); if (s >= 0) L.dressing[static_cast<size_t>(L.map.ChunkOf(s))].bays.push_back(static_cast<int>(k)); }
    for (const kit::Room& o : K.rooms) L.rooms += L.map.FloorAt(o.lot.Mid()) >= 0 && !Shape(o.shape).solid;
  }
};

} // namespace

static bool Try(Level& level, uint32_t seed, int attempt) {
  level = Level{};
  level.seed = seed;
  level.map.w = kWide;
  level.map.d = kDeep;
  Builder b(level, attempt);
  b.Districts();
  b.Tangle(44);
  b.Avenues(6);
  b.Yards();
  if (level.yards.size() < 20) return false;
  b.K.Folds(14, Hall, Folded, HighOf(Folded), [&](const Poly& p) { for (const Poly& o : b.held) if (plan::Meet(p, o)) return false; return true; });
  b.K.Join(Doorway, HighOf(Doorway), [&](const kit::Space& x, const kit::Space& y, const Kit&) { return b.RuleOf(x, y); });
  if (!b.Choose()) return false;
  b.Paths();
  level.map.Finish();
  b.F.Begin();
  b.Lamps();
  if (!b.Start()) return false;
  b.Furnish();
  const Yard_& right = level.yards[static_cast<size_t>(level.right)];
  std::vector<P2> need{{level.start.x, level.start.z}, b.MiddleOf(level.right)};
  for (int s : right.stages) { const Bay& w = level.bays[static_cast<size_t>(level.stages[static_cast<size_t>(s)])]; need.push_back(w.at + w.n * .8); }
  const size_t must = need.size();
  for (const Bay& w : level.bays) if (w.what != Pane::Gate) { need.push_back(w.at + w.n * .7); if (w.room >= 0) need.push_back(w.at - w.n * (kWall + .5)); }
  if (!b.F.ClearWays(need, must, static_cast<int>(Thing::Rug))) return false;
  b.Windows();
  level.map.Finish();
  level.map.Group();
  for (const plan::Shape& s : level.map.shapes) level.floor.push_back(s.solid ? 0 : s.kind == Sill ? kSillHigh : s.kind == Niche ? kNicheFloor : 0);
  b.Sort();
  return true;
}
bool Build(Level& level, uint32_t seed) {
  for (int k = 0; k < 5; ++k) if (Try(level, seed, k)) return true;
  return false;
}

uint32_t Print(const Level& level) {
  uint32_t h = Hash(level.seed, static_cast<uint32_t>(level.map.lamps.size()), static_cast<uint32_t>(level.stages.size()));
  for (const Bay& b : level.bays) h = Hash(h, static_cast<uint32_t>(std::lround(b.at.x * 20)), static_cast<uint32_t>(std::lround(b.at.z * 20)) * 8 + static_cast<uint32_t>(b.what));
  return Hash(h, static_cast<uint32_t>(level.right), static_cast<uint32_t>(level.scene));
}

// ------------------------------------------------------------------ which windows are open
bool Unlike(int scene, int a, int b) {
  if (a == b) return false;
  if (scene == static_cast<int>(Scene::Stairs)) return a + b != 3 || a * b != 0;                // a greenish can and a bluish one
  if (scene == static_cast<int>(Scene::Train)) return a % 2 != b % 2 || std::abs(a - b) != 4;     // seats of much the same shade, and the same side
  return true;
}

int State::Right(const Level& level) const {
  if (level.right < 0 || !stirred) return -1;
  const Show want{lead, kAll, HowOf(lead)};
  for (int s : level.yards[static_cast<size_t>(level.right)].stages) if (static_cast<size_t>(s) < shows.size() && shows[static_cast<size_t>(s)] == want) return s;
  return -1;
}

State Begin(const Level& level, const Deeds& deeds) {
  State s;
  s.shows.resize(level.stages.size());
  s.draws.assign(level.yards.size(), 0);
  s.seen.assign(level.yards.size(), 0);
  s.away.assign(level.yards.size(), 0);
  s.deeds = deeds;
  // behind the right window lies a place that can have been left in more than one way, if the player has been to any
  std::vector<int> can;
  for (int k = 0; k < kScenes; ++k) {
    int& how = s.deeds.how[static_cast<size_t>(k)];
    how = how < 0 ? -1 : how % kHows[k];
    if (how >= 0 && kHows[k] > 1) can.push_back(k);
  }
  Rng r(Hash(level.seed, static_cast<uint32_t>(can.size()), 819));
  s.lead = can.empty() ? static_cast<int>(level.scene) : can[static_cast<size_t>(r.Int(static_cast<int>(can.size())))];
  for (int k = 0; k < static_cast<int>(level.yards.size()); ++k) Draw(level, s, k);
  return s;
}

bool Stir(const Level& level, State& state) {
  if (state.stirred) return false;
  state.stirred = true;
  for (size_t k = 0; k < level.yards.size(); ++k) {
    Draw(level, state, static_cast<int>(k));
    state.seen[k] = 0;
    state.away[k] = 0;
  }
  return true;
}

void Draw(const Level& level, State& state, int yard) {
  const Yard_& y = level.yards[static_cast<size_t>(yard)];
  const size_t n = y.stages.size();
  if (n == 0) return;
  Rng r(Hash(level.seed, static_cast<uint32_t>(yard), 820 + state.draws[static_cast<size_t>(yard)]++));
  const int was = yard == level.right ? state.Right(level) : -1;
  std::vector<int> order = y.stages, scenes;
  for (size_t k = n; k > 1; --k) std::swap(order[k - 1], order[static_cast<size_t>(r.Int(static_cast<int>(k)))]);
  if (order[0] == was && n > 1) std::swap(order[0], order[1]); // the one that leads out goes to another window
  const size_t open = std::min(n, std::max<size_t>(3, n * 6 / 10));
  for (int k = 0; k < kScenes; ++k) scenes.push_back(k);
  for (size_t k = scenes.size(); k > 1; --k) std::swap(scenes[k - 1], scenes[static_cast<size_t>(r.Int(static_cast<int>(k)))]);
  if (yard == level.right) { // the scene that counts comes first, and three times over
    std::swap(*std::find(scenes.begin(), scenes.end(), state.lead), scenes[0]);
    scenes.insert(scenes.begin(), 2, state.lead);
  }
  for (size_t k = 0; k < n; ++k) {
    Show& s = state.shows[static_cast<size_t>(order[k])];
    s = Show{};
    if (k >= open) continue;
    s.scene = scenes[k % scenes.size()];
    s.how = state.HowOf(s.scene);
    const int bit = r.Int(3), few = r.Int(3);
    if (!state.stirred) continue; // as it was before anybody came
    if (y.most == 1) s.marks = k == 0 || few == 0 ? 1 << bit : 0;
    else if (y.most >= 2) s.marks = k < 3 || few == 0 ? kAll & ~(1 << bit) : few == 1 ? 1 << bit : 0;
  }
  if (yard != level.right || !state.stirred) return;
  Show& own = state.shows[static_cast<size_t>(order[0])];
  own.marks = kAll;
  const int ways = kHows[state.lead];
  if (ways < 2 || state.deeds.how[static_cast<size_t>(state.lead)] < 0 || open < 2) return; // beside it only one with something missing
  Show& other = state.shows[static_cast<size_t>(order[1])];
  other.marks = kAll; // the same, done by somebody else
  std::vector<int> can;
  for (int k = 0; k < ways; ++k) if (Unlike(state.lead, own.how, k)) can.push_back(k);
  other.how = can[static_cast<size_t>(r.Int(static_cast<int>(can.size())))];
}

bool InView(const Level& level, int stage, const Camera2D& cam) {
  const Bay& b = level.bays[static_cast<size_t>(level.stages[static_cast<size_t>(stage)])];
  const P2 eye{cam.x, cam.z};
  const double front = plan::Dot(eye - b.at, b.n);
  if (front < .05 || front > 45) return false;
  for (double t : {-.5, 0.0, .5}) {
    const P2 q = b.at + plan::Left(b.n) * (t * kPaneW) + b.n * .05, to = q - eye;
    if (plan::Length(to) > 45) continue;
    const double off = std::remainder(plan::YawOf(plan::Unit(to)) - cam.yaw, 2 * kPi);
    if (std::abs(off) < cam.hfov / 2 + .12 && level.map.Sees(eye, q)) return true;
  }
  return false;
}

std::vector<int> Watch(const Level& level, State& state, const Camera2D& cam, double seconds) {
  std::vector<int> changed;
  for (size_t k = 0; k < level.yards.size(); ++k) {
    const Yard_& y = level.yards[k];
    const bool near = plan::Length(y.at - P2{cam.x, cam.z}) < 75;
    if (!near && !state.seen[k]) continue;
    bool in = false;
    if (near) for (int s : y.stages) if (!in && state.shows[static_cast<size_t>(s)].scene >= 0) in = InView(level, s, cam);
    if (in) { state.seen[k] = 1; state.away[k] = 0; continue; }
    if (!state.seen[k]) continue;
    state.away[k] += seconds;
    if (state.away[k] < .7) continue;
    bool any = false; // a window that would open must not be looked at either
    for (int s : y.stages) any = any || InView(level, s, cam);
    if (any) continue;
    Draw(level, state, static_cast<int>(k));
    state.seen[k] = 0;
    state.away[k] = 0;
    changed.push_back(static_cast<int>(k));
  }
  return changed;
}

int AimedAt(const Level& level, const State& state, V3 eye, V3 look) {
  const P2 from{eye.x, eye.z}, way{look.x, look.z};
  int best = -1;
  double least = 2.0;
  for (size_t k = 0; k < level.stages.size(); ++k) {
    if (state.shows[k].scene < 0) continue;
    const Bay& b = level.bays[static_cast<size_t>(level.stages[k])];
    const double front = plan::Dot(from - b.at, b.n), to = -plan::Dot(way, b.n);
    if (front < .05 || front > 2 || to < .1) continue;
    const double t = front / to, y = eye.y + look.y * t, off = plan::Dot(from + way * t - b.at, plan::Left(b.n));
    if (t < least && std::abs(off) < kPaneW / 2 + .1 && y > kSillHigh - .1 && y < kHead + .1) { least = t; best = static_cast<int>(k); }
  }
  return best;
}

plan::Pose Across(const Level& level, int stage) {
  const Bay& b = level.bays[static_cast<size_t>(level.bays[static_cast<size_t>(level.stages[static_cast<size_t>(stage)])].across)];
  const P2 q = b.at + b.n * .75;
  return {q.x, q.z, plan::YawOf(b.n)};
}

} // namespace court
} // namespace yr
